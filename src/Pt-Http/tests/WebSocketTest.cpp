/* Copyright (C) 2015-2026 by Laurentiu-Gheorghe Crisan
   Copyright (C) 2026 by Marc Boris Duerner
   SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
*/

#include "Pt/Unit/Assertion.h"
#include "Pt/Unit/TestSuite.h"
#include "Pt/Unit/RegisterTest.h"
#include "Pt/Http/Server.h"
#include "Pt/Http/Servlet.h"
#include <Pt/Http/OriginValidator.h>
#include "Pt/Http/Service.h"
#include "Pt/Http/Responder.h"
#include "Pt/Http/Channel.h"
#include "Pt/Http/Stream.h"
#include "Pt/Http/WebSocket.h"
#include "Pt/Http/WebSocketMessage.h"
#include "Pt/Http/WebSocketService.h"
#include "Pt/Http/WebSocketSession.h"
#include "Pt/Http/WebSocketError.h"
#include "Pt/Http/Client.h"
#include "Pt/Http/HttpError.h"
#include "Pt/Http/Request.h"
#include "Pt/Http/Reply.h"
#include "Pt/Net/Endpoint.h"
#include "Pt/Net/TcpSocket.h"
#include "Pt/System/MainLoop.h"
#include "Pt/System/Mutex.h"
#include "Pt/System/IOError.h"
#include "Pt/System/Timer.h"
#include <Pt/System/Yield.h>
#include <Pt/System/Uri.h>
#ifdef PT_HTTP_WITH_SSL
#include <Pt/Ssl/Context.h>
#endif
#include <Pt/Base64Codec.h>
#include <Pt/TextStream.h>
#include "Sha1.h"

#include <iterator>
#include <set>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <string>

class DeclineResponder : public Pt::Http::Responder
{
    public:
        explicit DeclineResponder(Pt::Http::Service& s)
        : Pt::Http::Responder(s)
        {}

    protected:
        virtual void onBeginRequest(Pt::Http::Request&, Pt::Http::Reply&, Pt::System::EventLoop&)
        {
            setReady(false);
        }

        virtual void onReadRequest(Pt::Http::Request&, Pt::Http::Reply&, Pt::System::EventLoop&)
        {
            setReady(false);
        }

        virtual void onBeginReply(const Pt::Http::Request& request, Pt::Http::Reply& reply, Pt::System::EventLoop& loop)
        {
            onWriteReply(request, reply, loop);
        }

        virtual void onWriteReply(const Pt::Http::Request& request, Pt::Http::Reply& reply,
                                  Pt::System::EventLoop&)
        {
            if(request.header().has("X-Test-Status"))
            {
                reply.setStatus(200, "OK");
                setReady(true);
                return;
            }

            reply.setStatus(101, "Switching Protocols");
            reply.header().setUpgrade();
            reply.header().set("Upgrade", "websocket");
            const char* accept = request.header().get("X-Test-Accept");
            if(accept)
                reply.header().set("Sec-WebSocket-Accept", accept);
            setReady(true);
        }
};

typedef Pt::Http::BasicService<DeclineResponder> DeclineService;


class SilentResponder : public Pt::Http::Responder
{
    public:
        explicit SilentResponder(Pt::Http::Service& service)
        : Pt::Http::Responder(service)
        {}

    protected:
        virtual void onBeginRequest(Pt::Http::Request&, Pt::Http::Reply&,
                                    Pt::System::EventLoop&)
        {
            setReady(false);
        }

        virtual void onReadRequest(Pt::Http::Request&, Pt::Http::Reply&,
                                   Pt::System::EventLoop&)
        {
            setReady(false);
        }

        virtual void onBeginReply(const Pt::Http::Request&, Pt::Http::Reply&,
                                  Pt::System::EventLoop&)
        {}

        virtual void onWriteReply(const Pt::Http::Request&, Pt::Http::Reply&,
                                  Pt::System::EventLoop&)
        {}
};

typedef Pt::Http::BasicService<SilentResponder> SilentService;


class HandshakeObserver : public Pt::Connectable
{
    public:
        explicit HandshakeObserver(Pt::System::EventLoop& loop, bool throwOnReady = false)
        : _loop(&loop)
        , _throwOnReady(throwOnReady)
        , _count(0)
        {}

        std::size_t count() const
        { return _count; }

        void onConnected(Pt::Http::WebSocket&)
        {
            ++_count;
            if(_throwOnReady)
                throw std::runtime_error("connected slot failed");

            _loop->exit();
        }

        void onReply(Pt::Http::Client& client)
        {
            Pt::Http::MessageProgress progress = client.endReceive();
            if( ! progress.finished() )
            {
                client.beginReceive();
                return;
            }

            ++_count;
            _loop->exit();
        }

    private:
        Pt::System::EventLoop* _loop;
        bool _throwOnReady;
        std::size_t _count;
};


class ReconnectObserver : public Pt::Connectable
{
    public:
        explicit ReconnectObserver(Pt::System::EventLoop& loop)
        : _loop(&loop)
        , _inputs(0)
        , _connects(0)
        {}

        std::size_t inputs() const
        { return _inputs; }

        std::size_t connects() const
        { return _connects; }

        void onConnected(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            ++_connects;
            socket.beginReceive();
        }

        void onInputReady(Pt::Http::WebSocket& socket)
        {
            Pt::Http::WebSocketProgress progress = socket.endReceive();
            PT_UNIT_ASSERT(progress.finished());
            ++_inputs;

            std::string body;
            body.assign( std::istreambuf_iterator<char>( socket.incoming().body() ),
                         std::istreambuf_iterator<char>() );
            PT_UNIT_ASSERT_EQUALS(body, "feed");

            if(_inputs == 1)
            {
                socket.close();
                socket.beginConnect("/ws");
                return;
            }

            _loop->exit();
        }

    private:
        Pt::System::EventLoop* _loop;
        std::size_t _inputs;
        std::size_t _connects;
};


class RecordSession : public Pt::Http::WebSocketSession
{
    public:
        RecordSession(Pt::Http::WebSocketService& service,
                      Pt::Http::Stream& stream,
                      const Pt::Http::Reply& reply,
                      std::string& message,
                      Pt::Http::WebSocketMessage::Type& type,
                      bool& received,
                      bool& closedFlag,
                      Pt::System::EventLoop& exitLoop,
                      unsigned* closeCode = 0,
                      unsigned* pongs = 0)
        : Pt::Http::WebSocketSession(service, stream, reply)
        , _message(&message)
        , _type(&type)
        , _received(&received)
        , _closed(&closedFlag)
        , _exitLoop(&exitLoop)
        , _closeCode(closeCode)
        , _pongs(pongs)
        {
            inputReady() += Pt::slot(*this, &RecordSession::onInputReady);
            outputReady() += Pt::slot(*this, &RecordSession::onOutputReady);
            peerClosed() += Pt::slot(*this, &RecordSession::onClosed);
            if(_pongs)
                pong() += Pt::slot(*this, &RecordSession::onPong);
            beginReceive();
        }

    private:
        void onInputReady(Pt::Http::WebSocketSession&)
        {
            endReceive();

            _message->assign( std::istreambuf_iterator<char>( incoming().body() ),
                              std::istreambuf_iterator<char>() );
            *_type = incoming().type();
            *_received = true;
            _exitLoop->exit();
        }

        void onOutputReady(Pt::Http::WebSocketSession&)
        {
            endSend();
        }

        void onPong(Pt::Http::WebSocketSession&, const std::string&)
        {
            ++*_pongs;
        }

        void onClosed(Pt::Http::WebSocketSession&)
        {
            if(_closeCode)
                *_closeCode = closeCode();

            *_closed = true;
            close();
        }

    private:
        std::string* _message;
        Pt::Http::WebSocketMessage::Type* _type;
        bool* _received;
        bool* _closed;
        Pt::System::EventLoop* _exitLoop;
        unsigned* _closeCode;
        unsigned* _pongs;
};

class RecordService : public Pt::Http::WebSocketService
{
    public:
        RecordService(std::string& message,
                      Pt::Http::WebSocketMessage::Type& type,
                      bool& received,
                      bool& closed,
                      Pt::System::EventLoop& loop,
                      unsigned* closeCode = 0,
                      unsigned* pongs = 0,
                      bool exitOnRelease = true)
        : _message(&message)
        , _type(&type)
        , _received(&received)
        , _closed(&closed)
        , _loop(&loop)
        , _closeCode(closeCode)
        , _pongs(pongs)
        , _exitOnRelease(exitOnRelease)
        , _opened(0)
        , _released(0)
        {}

        Pt::Signal<>& sessionReleased()
        { return _sessionReleased; }

        std::size_t opened() const
        { return _opened; }

        std::size_t released() const
        { return _released; }

        std::size_t live() const
        { return _opened - _released; }

    protected:
        virtual Pt::Http::WebSocketSession* onUpgrade(Pt::Http::Stream& stream,
                                                         const Pt::Http::Request&,
                                                         const Pt::Http::Reply& reply)
        {
            ++_opened;
            return new RecordSession(*this, stream, reply,
                                     *_message, *_type, *_received, *_closed, *_loop,
                                     _closeCode, _pongs);
        }

        virtual void onReleaseChannel(Pt::Http::Channel* session)
        {
            ++_released;
            delete session;
            _sessionReleased.send();
            if(_exitOnRelease)
                _loop->exit();
        }

    private:
        std::string* _message;
        Pt::Http::WebSocketMessage::Type* _type;
        bool* _received;
        bool* _closed;
        Pt::System::EventLoop* _loop;
        unsigned* _closeCode;
        unsigned* _pongs;
        bool _exitOnRelease;
        std::size_t _opened;
        std::size_t _released;
        Pt::Signal<> _sessionReleased;
};

class CollectSession : public Pt::Http::WebSocketSession
{
    public:
        CollectSession(Pt::Http::WebSocketService& service,
                       Pt::Http::Stream& stream,
                       const Pt::Http::Reply& reply,
                       std::string& message,
                       Pt::Http::WebSocketMessage::Type& type,
                       bool& received,
                       Pt::System::EventLoop& exitLoop)
        : Pt::Http::WebSocketSession(service, stream, reply)
        , _message(&message)
        , _type(&type)
        , _received(&received)
        , _exitLoop(&exitLoop)
        {
            inputReady() += Pt::slot(*this, &CollectSession::onInputReady);
            outputReady() += Pt::slot(*this, &CollectSession::onOutputReady);
            beginReceive();
        }

    private:
        void onInputReady(Pt::Http::WebSocketSession&)
        {
            Pt::Http::WebSocketProgress progress = endReceive();
            PT_UNIT_ASSERT(progress.header() || progress.continuation());
            std::string chunk;
            chunk.assign( std::istreambuf_iterator<char>( incoming().body() ),
                          std::istreambuf_iterator<char>() );
            *_message += chunk;
            *_type = incoming().type();

            if( progress.finished() && chunk.empty() )
            {
                PT_UNIT_ASSERT(progress.header());
                PT_UNIT_ASSERT( ! progress.continuation() );
                PT_UNIT_ASSERT( ! progress.body() );
            }

            if( ! progress.finished() )
            {
                incoming().discard();
                beginReceive();
                return;
            }

            *_received = true;
            _exitLoop->exit();
        }

        void onOutputReady(Pt::Http::WebSocketSession&)
        {
            endSend();
        }

    private:
        std::string* _message;
        Pt::Http::WebSocketMessage::Type* _type;
        bool* _received;
        Pt::System::EventLoop* _exitLoop;
};

class CollectService : public Pt::Http::WebSocketService
{
    public:
        CollectService(std::string& message,
                       Pt::Http::WebSocketMessage::Type& type,
                       bool& received,
                       Pt::System::EventLoop& loop)
        : _message(&message)
        , _type(&type)
        , _received(&received)
        , _loop(&loop)
        {}

    protected:
        virtual Pt::Http::WebSocketSession* onUpgrade(Pt::Http::Stream& stream,
                                                         const Pt::Http::Request&,
                                                         const Pt::Http::Reply& reply)
        {
            return new CollectSession(*this, stream, reply,
                                      *_message, *_type, *_received, *_loop);
        }

        virtual void onReleaseChannel(Pt::Http::Channel* session)
        {
            delete session;
        }

    private:
        std::string* _message;
        Pt::Http::WebSocketMessage::Type* _type;
        bool* _received;
        Pt::System::EventLoop* _loop;
};

class PulseSession : public Pt::Http::WebSocketSession
{
    public:
        PulseSession(Pt::Http::WebSocketService& service,
                     Pt::Http::Stream& stream,
                     const Pt::Http::Reply& reply,
                     Pt::System::EventLoop& loop,
                     bool receive = true)
        : Pt::Http::WebSocketSession(service, stream, reply)
        , _sending(false)
        {
            inputReady() += Pt::slot(*this, &PulseSession::onInputReady);
            outputReady() += Pt::slot(*this, &PulseSession::onOutputReady);
            if(receive)
                beginReceive();
            outgoing().setType(Pt::Http::WebSocketMessage::Text);
            outgoing().body() << "x";
            beginSend();
            _sending = true;
            _timer.setActive(loop);
            _timer.timeout() += Pt::slot(*this, &PulseSession::onPulse);
            _timer.start(40);
        }

        ~PulseSession()
        {
            _timer.detach();
        }

    private:
        void onInputReady(Pt::Http::WebSocketSession&)
        {
            endReceive();
            incoming().clear();
            beginReceive();
        }

        void onOutputReady(Pt::Http::WebSocketSession&)
        {
            endSend();
            _sending = false;
        }

        void onPulse()
        {
            if(_sending)
                return;

            outgoing().setType(Pt::Http::WebSocketMessage::Text);
            outgoing().body() << "x";
            beginSend();
            _sending = true;
        }

    private:
        Pt::System::Timer _timer;
        bool _sending;
};

class PulseService : public Pt::Http::WebSocketService
{
    public:
        explicit PulseService(Pt::System::EventLoop& loop, bool receive = true)
        : _loop(&loop)
        , _receive(receive)
        {}

    protected:
        virtual Pt::Http::WebSocketSession* onUpgrade(Pt::Http::Stream& stream,
                                                         const Pt::Http::Request&,
                                                         const Pt::Http::Reply& reply)
        {
            return new PulseSession(*this, stream, reply, *_loop, _receive);
        }

        virtual void onReleaseChannel(Pt::Http::Channel* session)
        {
            delete session;
        }

    private:
        Pt::System::EventLoop* _loop;
        bool _receive;
};


class IdleSession : public Pt::Http::WebSocketSession
{
    public:
        IdleSession(Pt::Http::WebSocketService& service,
                    Pt::Http::Stream& stream,
                    const Pt::Http::Reply& reply,
                    Pt::System::EventLoop& exitLoop,
                    bool exitOnAccept)
        : Pt::Http::WebSocketSession(service, stream, reply)
        , _exitLoop(&exitLoop)
        {
            if(exitOnAccept)
                _exitLoop->exit();
        }

    private:
        Pt::System::EventLoop* _exitLoop;
};

class IdleService : public Pt::Http::WebSocketService
{
    public:
        IdleService(Pt::System::EventLoop& loop, bool exitOnAccept = true)
        : _loop(&loop)
        , _lastLoop(0)
        , _exitOnAccept(exitOnAccept)
        , _opened(0)
        , _released(0)
        {}

        std::size_t live() const
        { return _opened - _released; }

        std::size_t opened() const
        { return _opened; }

        Pt::System::EventLoop* lastLoop() const
        { return _lastLoop; }

    protected:
        virtual Pt::Http::WebSocketSession* onUpgrade(Pt::Http::Stream& stream,
                                                         const Pt::Http::Request&,
                                                         const Pt::Http::Reply& reply)
        {
            ++_opened;
            IdleSession* session = new IdleSession(*this, stream, reply, *_loop, _exitOnAccept);
            _lastLoop = session->loop();
            return session;
        }

        virtual void onReleaseChannel(Pt::Http::Channel* session)
        {
            ++_released;
            delete session;
        }

    private:
        Pt::System::EventLoop* _loop;
        Pt::System::EventLoop* _lastLoop;
        bool _exitOnAccept;
        std::size_t _opened;
        std::size_t _released;
};


class DeferredCloseSession : public Pt::Http::WebSocketSession
{
    public:
        DeferredCloseSession(Pt::Http::WebSocketService& service,
                             Pt::Http::Stream& stream,
                             const Pt::Http::Reply& reply,
                             std::string& message,
                             Pt::Http::WebSocketMessage::Type& type,
                             bool& received,
                             bool& closedFlag,
                             Pt::System::EventLoop& exitLoop,
                             bool pauseAfterReceive = false)
        : Pt::Http::WebSocketSession(service, stream, reply)
        , _message(&message)
        , _type(&type)
        , _received(&received)
        , _closed(&closedFlag)
        , _exitLoop(&exitLoop)
        , _pauseAfterReceive(pauseAfterReceive)
        {
            inputReady() += Pt::slot(*this, &DeferredCloseSession::onInputReady);
            outputReady() += Pt::slot(*this, &DeferredCloseSession::onOutputReady);
            peerClosed() += Pt::slot(*this, &DeferredCloseSession::onClosed);
        }

        void beginDeferredReceive()
        {
            beginReceive();
        }

    private:
        void onInputReady(Pt::Http::WebSocketSession&)
        {
            Pt::Http::WebSocketProgress progress = endReceive();
            _message->append( std::istreambuf_iterator<char>( incoming().body() ),
                              std::istreambuf_iterator<char>() );
            *_type = incoming().type();

            if( ! progress.finished() )
            {
                incoming().discard();
                beginReceive();
                return;
            }

            *_received = true;
            incoming().clear();
            if(_pauseAfterReceive)
                _pauseAfterReceive = false;
            else
                beginReceive();
        }

        void onOutputReady(Pt::Http::WebSocketSession&)
        {
            endSend();
        }

        void onClosed(Pt::Http::WebSocketSession&)
        {
            *_closed = true;
            _exitLoop->exit();
            close();
        }

    private:
        std::string* _message;
        Pt::Http::WebSocketMessage::Type* _type;
        bool* _received;
        bool* _closed;
        Pt::System::EventLoop* _exitLoop;
        bool _pauseAfterReceive;
};


class DeferredCloseService : public Pt::Http::WebSocketService
{
    public:
        DeferredCloseService(std::string& message,
                             Pt::Http::WebSocketMessage::Type& type,
                             bool& received,
                             bool& closed,
                             Pt::System::EventLoop& loop,
                             bool pauseAfterReceive = false)
        : _message(&message)
        , _type(&type)
        , _received(&received)
        , _closed(&closed)
        , _loop(&loop)
        , _session(0)
        , _receiveRequested(false)
        , _pauseAfterReceive(pauseAfterReceive)
        {}

        void beginDeferredReceive()
        {
            _receiveRequested = true;

            if(_session)
                _session->beginDeferredReceive();
        }

    protected:
        virtual Pt::Http::WebSocketSession* onUpgrade(Pt::Http::Stream& stream,
                                                         const Pt::Http::Request&,
                                                         const Pt::Http::Reply& reply)
        {
            _session = new DeferredCloseSession(*this, stream, reply,
                                                *_message, *_type, *_received, *_closed, *_loop,
                                                _pauseAfterReceive);

            if(_receiveRequested)
                _session->beginDeferredReceive();

            return _session;
        }

        virtual void onReleaseChannel(Pt::Http::Channel* session)
        {
            _session = 0;
            delete session;
        }

    private:
        std::string* _message;
        Pt::Http::WebSocketMessage::Type* _type;
        bool* _received;
        bool* _closed;
        Pt::System::EventLoop* _loop;
        DeferredCloseSession* _session;
        bool _receiveRequested;
        bool _pauseAfterReceive;
};


class PartialCloseSession : public Pt::Http::WebSocketSession
{
    public:
        PartialCloseSession(Pt::Http::WebSocketService& service,
                            Pt::Http::Stream& stream,
                            const Pt::Http::Reply& reply,
                            bool& partial,
                            bool& finished,
                            bool& closedFlag,
                            Pt::System::EventLoop& exitLoop)
        : Pt::Http::WebSocketSession(service, stream, reply)
        , _partial(&partial)
        , _finished(&finished)
        , _closed(&closedFlag)
        , _exitLoop(&exitLoop)
        {
            inputReady() += Pt::slot(*this, &PartialCloseSession::onInputReady);
            outputReady() += Pt::slot(*this, &PartialCloseSession::onOutputReady);
            peerClosed() += Pt::slot(*this, &PartialCloseSession::onClosed);
            beginReceive();
        }

    private:
        void onInputReady(Pt::Http::WebSocketSession&)
        {
            Pt::Http::WebSocketProgress progress = endReceive();
            if( ! progress.finished() )
            {
                *_partial = true;
                incoming().discard();
                beginReceive();
                return;
            }

            *_finished = true;
            incoming().clear();
            beginReceive();
        }

        void onOutputReady(Pt::Http::WebSocketSession&)
        {
            endSend();
        }

        void onClosed(Pt::Http::WebSocketSession&)
        {
            *_closed = true;
            _exitLoop->exit();
            close();
        }

    private:
        bool* _partial;
        bool* _finished;
        bool* _closed;
        Pt::System::EventLoop* _exitLoop;
};


class PartialCloseService : public Pt::Http::WebSocketService
{
    public:
        PartialCloseService(bool& partial,
                            bool& finished,
                            bool& closed,
                            Pt::System::EventLoop& loop)
        : _partial(&partial)
        , _finished(&finished)
        , _closed(&closed)
        , _loop(&loop)
        {}

    protected:
        virtual Pt::Http::WebSocketSession* onUpgrade(Pt::Http::Stream& stream,
                                                         const Pt::Http::Request&,
                                                         const Pt::Http::Reply& reply)
        {
            return new PartialCloseSession(*this, stream, reply,
                                           *_partial, *_finished, *_closed, *_loop);
        }

        virtual void onReleaseChannel(Pt::Http::Channel* session)
        {
            delete session;
        }

    private:
        bool* _partial;
        bool* _finished;
        bool* _closed;
        Pt::System::EventLoop* _loop;
};


class HandshakePolicyService : public Pt::Http::WebSocketService
{
    public:
        enum Decision
        {
            Accept,
            Unauthorized,
            NotFound,
            Unavailable,
            Untouched,
            Switching,
            Framed,
            Throw
        };

        explicit HandshakePolicyService(Decision decision)
        : _decision(decision)
        , _asked(0)
        , _follow(0)
        {}

        std::size_t asked() const
        { return _asked; }

        void follow(Pt::Http::WebSocket& socket)
        { _follow = &socket; }

    protected:
        virtual bool onHandshake(const Pt::Http::Request&, Pt::Http::Reply& reply)
        {
            ++_asked;

            if(_decision == Unauthorized)
            {
                reply.setStatus(Pt::Http::Reply::Unauthorized, "Unauthorized");
                reply.header().set("WWW-Authenticate", "Bearer");
                reply.header().setUpgrade();
                return false;
            }

            if(_decision == NotFound)
            {
                reply.setStatus(Pt::Http::Reply::NotFound, "Not Found");
                return false;
            }

            if(_decision == Unavailable)
            {
                reply.setStatus(Pt::Http::Reply::ServiceUnavailable, "Service Unavailable");
                reply.header().set("Retry-After", "120");
                reply.body() << "later";
                return false;
            }

            if(_decision == Untouched)
            {
                reply.header().set("WWW-Authenticate", "Bearer");
                reply.body() << "kept";
                return false;
            }

            if(_decision == Switching)
            {
                reply.setStatus(Pt::Http::Reply::SwitchingProtocols, "Switching Protocols");
                reply.header().set("Sec-WebSocket-Accept", "not-a-digest");
                reply.header().setUpgrade();
                return false;
            }

            if(_decision == Framed)
            {
                reply.header().set("Content-Length", "3");
                reply.header().add("Content-Length", "9");
                reply.header().set("Transfer-Encoding", "chunked");
                reply.setStatus(Pt::Http::Reply::Forbidden, "Forbidden");
                reply.body() << "no";
                return false;
            }

            if(_decision == Throw)
            {
                reply.setStatus(Pt::Http::Reply::NotFound, "Not Found");
                throw std::runtime_error("handshake failed");
            }

            return true;
        }

        virtual Pt::Http::WebSocketSession* onUpgrade(Pt::Http::Stream& stream,
                                                         const Pt::Http::Request&,
                                                         const Pt::Http::Reply& reply)
        {
            if(_follow)
            {
                Pt::Http::WebSocket* socket = _follow;
                _follow = 0;
                socket->beginConnect("/ws");
            }

            return new Pt::Http::WebSocketSession(*this, stream, reply);
        }

        virtual void onReleaseChannel(Pt::Http::Channel* session)
        {
            delete session;
        }

    private:
        Decision _decision;
        std::size_t _asked;
        Pt::Http::WebSocket* _follow;
};


class HandshakeHeaderSession : public Pt::Http::WebSocketSession
{
    public:
        HandshakeHeaderSession(Pt::Http::WebSocketService& service,
                               Pt::Http::Stream& stream,
                               const Pt::Http::Reply& reply,
                               std::string& message,
                               bool& received,
                               Pt::System::EventLoop& loop)
        : Pt::Http::WebSocketSession(service, stream, reply)
        , _message(&message)
        , _received(&received)
        , _loop(&loop)
        {
            inputReady() += Pt::slot(*this, &HandshakeHeaderSession::onInputReady);
            beginReceive();
        }

    private:
        void onInputReady(Pt::Http::WebSocketSession&)
        {
            endReceive();
            _message->assign( std::istreambuf_iterator<char>( incoming().body() ),
                              std::istreambuf_iterator<char>() );
            *_received = true;
            _loop->exit();
        }

    private:
        std::string* _message;
        bool* _received;
        Pt::System::EventLoop* _loop;
};


class HandshakeHeaderService : public Pt::Http::WebSocketService
{
    protected:
        virtual bool onHandshake(const Pt::Http::Request&, Pt::Http::Reply& reply)
        {
            reply.setStatus(Pt::Http::Reply::OK, "OK");
            reply.header().set("Set-Cookie", "session=1");
            reply.header().set("Content-Length", "4");
            reply.header().set("Transfer-Encoding", "chunked");
            reply.body() << "body";
            return true;
        }

        virtual Pt::Http::WebSocketSession* onUpgrade(Pt::Http::Stream& stream,
                                                         const Pt::Http::Request&,
                                                         const Pt::Http::Reply& reply)
        {
            return new HandshakeHeaderSession(*this, stream, reply,
                                              _message, _received, *_loop);
        }

        virtual void onReleaseChannel(Pt::Http::Channel* session)
        {
            delete session;
        }

    public:
        HandshakeHeaderService(std::string& message,
                               bool& received,
                               Pt::System::EventLoop& loop)
        : _message(message)
        , _received(received)
        , _loop(&loop)
        {}

    private:
        std::string& _message;
        bool& _received;
        Pt::System::EventLoop* _loop;
};


class NullService : public Pt::Http::WebSocketService
{
    protected:
        virtual Pt::Http::WebSocketSession* onUpgrade(Pt::Http::Stream&,
                                                         const Pt::Http::Request&,
                                                         const Pt::Http::Reply&)
        {
            return 0;
        }

        virtual void onReleaseChannel(Pt::Http::Channel*)
        {}
};

class ThrowSession : public Pt::Http::WebSocketSession
{
    public:
        ThrowSession(Pt::Http::WebSocketService& service,
                     Pt::Http::Stream& stream,
                     const Pt::Http::Reply& reply)
        : Pt::Http::WebSocketSession(service, stream, reply)
        {
            throw std::runtime_error("session construction failed");
        }
};

class ThrowService : public Pt::Http::WebSocketService
{
    protected:
        virtual Pt::Http::WebSocketSession* onUpgrade(Pt::Http::Stream& stream,
                                                         const Pt::Http::Request&,
                                                         const Pt::Http::Reply& reply)
        {
            return new ThrowSession(*this, stream, reply);
        }

        virtual void onReleaseChannel(Pt::Http::Channel* session)
        {
            delete session;
        }
};

class PushSession : public Pt::Http::WebSocketSession
{
    public:
        PushSession(Pt::Http::WebSocketService& service,
                    Pt::Http::Stream& stream,
                    const Pt::Http::Reply& reply)
        : Pt::Http::WebSocketSession(service, stream, reply)
        {
            outputReady() += Pt::slot(*this, &PushSession::onOutputReady);
            outgoing().setType(Pt::Http::WebSocketMessage::Text);
            outgoing().body() << "feed";
            beginSend();
        }

    private:
        void onOutputReady(Pt::Http::WebSocketSession&)
        {
            endSend();
        }
};

typedef Pt::Http::BasicWebSocketService<PushSession> PushService;


class LongPushSession : public Pt::Http::WebSocketSession
{
    public:
        LongPushSession(Pt::Http::WebSocketService& service,
                        Pt::Http::Stream& stream,
                        const Pt::Http::Reply& reply)
        : Pt::Http::WebSocketSession(service, stream, reply)
        {
            outputReady() += Pt::slot(*this, &LongPushSession::onOutputReady);
            outgoing().setType(Pt::Http::WebSocketMessage::Text);
            outgoing().body() << std::string(64, 'x');
            beginSend();
        }

    private:
        void onOutputReady(Pt::Http::WebSocketSession&)
        {
            endSend();
        }
};

typedef Pt::Http::BasicWebSocketService<LongPushSession> LongPushService;


class FeedSession : public Pt::Http::WebSocketSession
{
    public:
        FeedSession(Pt::Http::WebSocketService& service,
                    Pt::Http::Stream& stream,
                    const Pt::Http::Reply& reply)
        : Pt::Http::WebSocketSession(service, stream, reply)
        {
            inputReady() += Pt::slot(*this, &FeedSession::onInputReady);
            outputReady() += Pt::slot(*this, &FeedSession::onOutputReady);
            outgoing().setType(Pt::Http::WebSocketMessage::Text);
            outgoing().body() << "feed";
            beginSend();
            beginReceive();
        }

    private:
        void onInputReady(Pt::Http::WebSocketSession&)
        {
            endReceive();
        }

        void onOutputReady(Pt::Http::WebSocketSession&)
        {
            endSend();
        }
};

typedef Pt::Http::BasicWebSocketService<FeedSession> FeedService;


class TwoFeedSession : public Pt::Http::WebSocketSession
{
    public:
        TwoFeedSession(Pt::Http::WebSocketService& service,
                       Pt::Http::Stream& stream,
                       const Pt::Http::Reply& reply)
        : Pt::Http::WebSocketSession(service, stream, reply)
        , _second(false)
        {
            outputReady() += Pt::slot(*this, &TwoFeedSession::onOutputReady);
            outgoing().setType(Pt::Http::WebSocketMessage::Text);
            outgoing().body() << "one";
            beginSend();
        }

    private:
        void onOutputReady(Pt::Http::WebSocketSession&)
        {
            Pt::Http::WebSocketProgress progress = endSend();
            if( ! progress.finished() )
            {
                beginSend();
                return;
            }

            if(_second)
                return;

            _second = true;
            outgoing().clear();
            outgoing().setType(Pt::Http::WebSocketMessage::Text);
            outgoing().body() << "two";
            beginSend();
        }

    private:
        bool _second;
};

typedef Pt::Http::BasicWebSocketService<TwoFeedSession> TwoFeedService;


class DataThenCloseSession : public Pt::Http::WebSocketSession
{
    public:
        DataThenCloseSession(Pt::Http::WebSocketService& service,
                             Pt::Http::Stream& stream,
                             const Pt::Http::Reply& reply)
        : Pt::Http::WebSocketSession(service, stream, reply)
        {
            outputReady() += Pt::slot(*this, &DataThenCloseSession::onOutputReady);
            shutdownReady() += Pt::slot(*this, &DataThenCloseSession::onShutdownReady);
            outgoing().setType(Pt::Http::WebSocketMessage::Text);
            outgoing().body() << "hello";
            beginSend();
        }

    private:
        void onOutputReady(Pt::Http::WebSocketSession&)
        {
            Pt::Http::WebSocketProgress progress = endSend();
            if( ! progress.finished() )
            {
                beginSend();
                return;
            }

            beginShutdown();
        }

        void onShutdownReady(Pt::Http::WebSocketSession&)
        {
            endShutdown();
        }
};

typedef Pt::Http::BasicWebSocketService<DataThenCloseSession> DataThenCloseService;


class TwoFeedThenCloseSession : public Pt::Http::WebSocketSession
{
    public:
        TwoFeedThenCloseSession(Pt::Http::WebSocketService& service,
                                Pt::Http::Stream& stream,
                                const Pt::Http::Reply& reply)
        : Pt::Http::WebSocketSession(service, stream, reply)
        , _second(false)
        {
            outputReady() += Pt::slot(*this, &TwoFeedThenCloseSession::onOutputReady);
            shutdownReady() += Pt::slot(*this, &TwoFeedThenCloseSession::onShutdownReady);
            outgoing().setType(Pt::Http::WebSocketMessage::Text);
            outgoing().body() << "one";
            beginSend();
        }

    private:
        void onOutputReady(Pt::Http::WebSocketSession&)
        {
            Pt::Http::WebSocketProgress progress = endSend();
            if( ! progress.finished() )
            {
                beginSend();
                return;
            }

            if( ! _second )
            {
                _second = true;
                outgoing().clear();
                outgoing().setType(Pt::Http::WebSocketMessage::Text);
                outgoing().body() << "two";
                beginSend();
                return;
            }

            beginShutdown();
        }

        void onShutdownReady(Pt::Http::WebSocketSession&)
        {
            endShutdown();
        }

    private:
        bool _second;
};

typedef Pt::Http::BasicWebSocketService<TwoFeedThenCloseSession> TwoFeedThenCloseService;


class PongSession : public Pt::Http::WebSocketSession
{
    public:
        PongSession(Pt::Http::WebSocketService& service,
                    Pt::Http::Stream& stream,
                    const Pt::Http::Reply& reply,
                    bool& pongFlag,
                    bool& pingReadyFlag,
                    bool& inputReadyFlag,
                    std::string& payload,
                    Pt::System::EventLoop& exitLoop)
        : Pt::Http::WebSocketSession(service, stream, reply)
        , _pong(&pongFlag)
        , _pingReady(&pingReadyFlag)
        , _inputReady(&inputReadyFlag)
        , _payload(&payload)
        , _exitLoop(&exitLoop)
        {
            inputReady() += Pt::slot(*this, &PongSession::onInputReady);
            pingReady() += Pt::slot(*this, &PongSession::onPingReady);
            pong() += Pt::slot(*this, &PongSession::onPong);
            beginPing("session-ping", 12);
            beginReceive();
        }

    private:
        void onInputReady(Pt::Http::WebSocketSession&)
        {
            *_inputReady = true;
            _exitLoop->exit();
        }

        void onPingReady(Pt::Http::WebSocketSession&)
        {
            endPing();
            *_pingReady = true;
            finish();
        }

        void onPong(Pt::Http::WebSocketSession&, const std::string& payload)
        {
            *_payload = payload;
            *_pong = true;
            finish();
        }

    private:
        void finish()
        {
            if(*_pong && *_pingReady)
                _exitLoop->exit();
        }

    private:
        bool* _pong;
        bool* _pingReady;
        bool* _inputReady;
        std::string* _payload;
        Pt::System::EventLoop* _exitLoop;
};


class PongService : public Pt::Http::WebSocketService
{
    public:
        PongService(bool& pong,
                    bool& pingReady,
                    bool& inputReady,
                    std::string& payload,
                    Pt::System::EventLoop& loop)
        : _pong(&pong)
        , _pingReady(&pingReady)
        , _inputReady(&inputReady)
        , _payload(&payload)
        , _loop(&loop)
        {}

    protected:
        virtual Pt::Http::WebSocketSession* onUpgrade(Pt::Http::Stream& stream,
                                                         const Pt::Http::Request&,
                                                         const Pt::Http::Reply& reply)
        {
            return new PongSession(*this, stream, reply, *_pong, *_pingReady, *_inputReady,
                                   *_payload, *_loop);
        }

        virtual void onReleaseChannel(Pt::Http::Channel* session)
        {
            delete session;
        }

    private:
        bool* _pong;
        bool* _pingReady;
        bool* _inputReady;
        std::string* _payload;
        Pt::System::EventLoop* _loop;
};


class ShutdownSession : public Pt::Http::WebSocketSession
{
    public:
        ShutdownSession(Pt::Http::WebSocketService& service,
                        Pt::Http::Stream& stream,
                        const Pt::Http::Reply& reply,
                        bool& shutdownReadyFlag,
                        bool& closedFlag)
        : Pt::Http::WebSocketSession(service, stream, reply)
        , _shutdownReady(&shutdownReadyFlag)
        , _closed(&closedFlag)
        {
            shutdownReady() += Pt::slot(*this, &ShutdownSession::onShutdownReady);
            beginShutdown();
        }

    private:
        void onShutdownReady(Pt::Http::WebSocketSession&)
        {
            endShutdown();
            *_shutdownReady = true;
            *_closed = true;
        }

    private:
        bool* _shutdownReady;
        bool* _closed;
};


class ShutdownService : public Pt::Http::WebSocketService
{
    public:
        ShutdownService(bool& shutdownReady,
                        bool& closed,
                        Pt::System::EventLoop& loop,
                        bool exitOnRelease = true)
        : _shutdownReady(&shutdownReady)
        , _closed(&closed)
        , _loop(&loop)
        , _exitOnRelease(exitOnRelease)
        {}

    protected:
        virtual Pt::Http::WebSocketSession* onUpgrade(Pt::Http::Stream& stream,
                                                         const Pt::Http::Request&,
                                                         const Pt::Http::Reply& reply)
        {
            return new ShutdownSession(*this, stream, reply, *_shutdownReady, *_closed);
        }

        virtual void onReleaseChannel(Pt::Http::Channel* session)
        {
            delete session;
            if(_exitOnRelease)
                _loop->exit();
        }

    private:
        bool* _shutdownReady;
        bool* _closed;
        Pt::System::EventLoop* _loop;
        bool _exitOnRelease;
};


class PeerCloseSession : public Pt::Http::WebSocketSession
{
    public:
        PeerCloseSession(Pt::Http::WebSocketService& service,
                         Pt::Http::Stream& stream,
                         const Pt::Http::Reply& reply,
                         unsigned code,
                         const std::string& reason)
        : Pt::Http::WebSocketSession(service, stream, reply)
        {
            shutdownReady() += Pt::slot(*this, &PeerCloseSession::onShutdownReady);
            beginShutdown(code, reason);
        }

    private:
        void onShutdownReady(Pt::Http::WebSocketSession&)
        {
            endShutdown();
        }
};


class PeerCloseService : public Pt::Http::WebSocketService
{
    public:
        PeerCloseService(unsigned code, const std::string& reason)
        : _code(code)
        , _reason(reason)
        {}

    protected:
        virtual Pt::Http::WebSocketSession* onUpgrade(Pt::Http::Stream& stream,
                                                         const Pt::Http::Request&,
                                                         const Pt::Http::Reply& reply)
        {
            return new PeerCloseSession(*this, stream, reply, _code, _reason);
        }

        virtual void onReleaseChannel(Pt::Http::Channel* session)
        {
            delete session;
        }

    private:
        unsigned _code;
        std::string _reason;
};


class ProtocolSession : public Pt::Http::WebSocketSession
{
    public:
        ProtocolSession(Pt::Http::WebSocketService& service,
                        Pt::Http::Stream& stream,
                        const Pt::Http::Reply& reply,
                        std::string& selected,
                        std::string& offered,
                        std::string& copied,
                        bool& handshake,
                        bool& upgraded,
                        Pt::System::EventLoop& exitLoop)
        : Pt::Http::WebSocketSession(service, stream, reply)
        , _selected(&selected)
        , _handshake(&handshake)
        , _upgraded(&upgraded)
        , _exitLoop(&exitLoop)
        {
            *_selected = protocol();
            *_upgraded = true;
            if(*_handshake)
                _exitLoop->exit();
        }

        const std::string& copiedHeader() const
        { return _copied; }

    private:
        std::string* _selected;
        bool* _handshake;
        bool* _upgraded;
        Pt::System::EventLoop* _exitLoop;
        std::string _copied;
};

class ProtocolService : public Pt::Http::WebSocketService
{
    public:
        ProtocolService(std::string& selected,
                        std::string& offered,
                        std::string& copied,
                        bool& handshake,
                        bool& upgraded,
                        Pt::System::EventLoop& loop)
        : _selected(&selected)
        , _offered(&offered)
        , _copied(&copied)
        , _handshake(&handshake)
        , _upgraded(&upgraded)
        , _loop(&loop)
        , _opened(0)
        {}

        std::size_t opened() const
        { return _opened; }

    protected:
        virtual Pt::Http::WebSocketSession* onUpgrade(Pt::Http::Stream& stream,
                                                         const Pt::Http::Request& request,
                                                         const Pt::Http::Reply& reply)
        {
            ++_opened;
            const char* field = request.header().get("Sec-WebSocket-Protocol");
            *_offered = field ? field : "";
            const char* origin = request.header().get("Origin");
            *_copied = origin ? origin : "";
            ProtocolSession* session = new ProtocolSession(*this, stream, reply,
                                                           *_selected, *_offered, *_copied,
                                                           *_handshake, *_upgraded, *_loop);
            return session;
        }

        virtual void onReleaseChannel(Pt::Http::Channel* session)
        {
            delete session;
        }

    private:
        std::string* _selected;
        std::string* _offered;
        std::string* _copied;
        bool* _handshake;
        bool* _upgraded;
        Pt::System::EventLoop* _loop;
        std::size_t _opened;
};

class AcceptResponder : public DeclineResponder
{
    public:
        explicit AcceptResponder(Pt::Http::WebSocketService& service)
        : DeclineResponder(service)
        {}

    protected:
        virtual void onWriteReply(const Pt::Http::Request& request, Pt::Http::Reply& reply,
                                  Pt::System::EventLoop&)
        {
            reply.setStatus(101, "Switching Protocols");
            reply.header().setUpgrade();
            reply.header().set("Upgrade", "websocket");
            std::string challenge(request.header().get("Sec-WebSocket-Key"));
            challenge += "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
            Pt::Http::Sha1 sha1(challenge.data(), challenge.size());
            const std::vector<uint8_t>& digest = sha1.calc();
            std::ostringstream encoded;
            Pt::BasicTextOStream<char, char> base64(encoded, new Pt::Base64Codec());
            base64.write(reinterpret_cast<const char*>(digest.data()), digest.size());
            base64.flush();
            std::string accept = encoded.str();

            const char* field = request.header().get("X-Test-Reply");
            const std::string mode = field ? field : "";
            if(mode == "missing")
            {
                setReady(true);
                return;
            }
            if(mode == "case")
            {
                for(std::size_t index = 0; index < accept.size(); ++index)
                {
                    if(accept[index] >= 'A' && accept[index] <= 'Z')
                    {
                        accept[index] += 'a' - 'A';
                        break;
                    }
                    if(accept[index] >= 'a' && accept[index] <= 'z')
                    {
                        accept[index] -= 'a' - 'A';
                        break;
                    }
                }
            }
            else if(mode == "ows")
                accept = " \t" + accept + "\t ";
            else if(mode == "list")
                accept += ", " + accept;
            else if(mode == "upgrade-other")
                reply.header().set("Upgrade", "h2c");
            else if(mode == "upgrade-missing")
                reply.header().remove("Upgrade");
            else if(mode == "connection-missing")
                reply.header().remove("Connection");
            else if(mode == "extensions")
                reply.header().set("Sec-WebSocket-Extensions", "permessage-deflate");
            else if(mode == "extensions-empty")
                reply.header().set("Sec-WebSocket-Extensions", "");
            else if(mode == "status")
            {
                reply.setStatus(503, "Service Unavailable");
                reply.header().set("Retry-After", "120");
                reply.header().set("Set-Cookie", "retry=1");
                setReady(true);
                return;
            }
            else if(mode == "redirect")
            {
                reply.setStatus(301, "Moved Permanently");
                reply.header().set("Location", "/redirected");
                setReady(true);
                return;
            }

            reply.header().set("Sec-WebSocket-Accept", accept.c_str());
            setReady(true);
        }
};


class AcceptService : public ProtocolService
{
    public:
        using ProtocolService::ProtocolService;

    protected:
        virtual Pt::Http::Responder* onGetResponder(const Pt::Http::Request&)
        {
            return new AcceptResponder(*this);
        }

        virtual Pt::Http::WebSocketSession* onUpgrade(Pt::Http::Stream& stream,
                                                        const Pt::Http::Request& request,
                                                        const Pt::Http::Reply& reply)
        {
            if(request.header().has("X-Custom"))
            {
                PT_UNIT_ASSERT(request.header().isSet("Authorization", "Bearer test"));
                PT_UNIT_ASSERT(request.header().isSet("Cookie", "session=test"));
                PT_UNIT_ASSERT_EQUALS(request.method(), "GET");
                PT_UNIT_ASSERT(request.qparams().empty());
                PT_UNIT_ASSERT_EQUALS(request.available(), static_cast<std::size_t>(0));

                std::size_t count = 0;
                for(Pt::Http::MessageHeader::FieldIterator field = request.header().begin();
                    field != request.header().end(); ++field)
                {
                    if(std::string(field->name()) == "X-Custom")
                    {
                        const std::string expected = count == 0 ? "first" : "second";
                        PT_UNIT_ASSERT_EQUALS(std::string(field->value()), expected);
                        ++count;
                    }
                }
                PT_UNIT_ASSERT_EQUALS(count, static_cast<std::size_t>(2));
            }

            return ProtocolService::onUpgrade(stream, request, reply);
        }
};


class FailSession : public Pt::Http::WebSocketSession
{
    public:
        FailSession(Pt::Http::WebSocketService& service,
                    Pt::Http::Stream& stream,
                    const Pt::Http::Reply& reply,
                    bool& failed,
                    bool& closedFlag,
                    unsigned& code,
                    Pt::System::EventLoop& exitLoop)
        : Pt::Http::WebSocketSession(service, stream, reply)
        , _failed(&failed)
        , _closed(&closedFlag)
        , _code(&code)
        , _exitLoop(&exitLoop)
        {
            inputReady() += Pt::slot(*this, &FailSession::onInputReady);
            beginReceive();
        }

    private:
        void onInputReady(Pt::Http::WebSocketSession&)
        {
            try
            {
                endReceive();
            }
            catch(const std::exception&)
            {
                *_failed = true;
                *_code = closeCode();
                *_closed = true;
                _exitLoop->exit();
                close();
            }
        }

    private:
        bool* _failed;
        bool* _closed;
        unsigned* _code;
        Pt::System::EventLoop* _exitLoop;
};


class FailService : public Pt::Http::WebSocketService
{
    public:
        FailService(bool& failed,
                    bool& closed,
                    unsigned& code,
                    Pt::System::EventLoop& loop)
        : _failed(&failed)
        , _closed(&closed)
        , _code(&code)
        , _loop(&loop)
        {}

    protected:
        virtual Pt::Http::WebSocketSession* onUpgrade(Pt::Http::Stream& stream,
                                                         const Pt::Http::Request&,
                                                         const Pt::Http::Reply& reply)
        {
            return new FailSession(*this, stream, reply,
                                   *_failed, *_closed, *_code, *_loop);
        }

        virtual void onReleaseChannel(Pt::Http::Channel* session)
        {
            delete session;
        }

    private:
        bool* _failed;
        bool* _closed;
        unsigned* _code;
        Pt::System::EventLoop* _loop;
};


class CloseNowSession : public Pt::Http::WebSocketSession
{
    public:
        CloseNowSession(Pt::Http::WebSocketService& service,
                        Pt::Http::Stream& stream,
                        const Pt::Http::Reply& reply)
        : Pt::Http::WebSocketSession(service, stream, reply)
        {
            close();
        }
};

class CloseNowService : public Pt::Http::WebSocketService
{
    protected:
        virtual Pt::Http::WebSocketSession* onUpgrade(Pt::Http::Stream& stream,
                                                         const Pt::Http::Request&,
                                                         const Pt::Http::Reply& reply)
        {
            return new CloseNowSession(*this, stream, reply);
        }

        virtual void onReleaseChannel(Pt::Http::Channel* session)
        {
            delete session;
        }
};


class DropTcpSession : public Pt::Http::WebSocketSession
{
    public:
        DropTcpSession(Pt::Http::WebSocketService& service,
                       Pt::Http::Stream& stream,
                       const Pt::Http::Reply& reply,
                       Pt::System::EventLoop& loop)
        : Pt::Http::WebSocketSession(service, stream, reply)
        {
            _drop.setActive(loop);
            _drop.timeout() += Pt::slot(*this, &DropTcpSession::onDrop);
            _drop.start(50);
        }

        ~DropTcpSession()
        {
            _drop.detach();
        }

    private:
        void onDrop()
        {
            close();
        }

        Pt::System::Timer _drop;
};

class DropTcpService : public Pt::Http::WebSocketService
{
    public:
        explicit DropTcpService(Pt::System::EventLoop& loop)
        : _loop(&loop)
        {}

    protected:
        virtual Pt::Http::WebSocketSession* onUpgrade(Pt::Http::Stream& stream,
                                                         const Pt::Http::Request&,
                                                         const Pt::Http::Reply& reply)
        {
            return new DropTcpSession(*this, stream, reply, *_loop);
        }

        virtual void onReleaseChannel(Pt::Http::Channel* session)
        {
            delete session;
        }

    private:
        Pt::System::EventLoop* _loop;
};


class OversizedSendSession : public Pt::Http::WebSocketSession
{
    public:
        OversizedSendSession(Pt::Http::WebSocketService& service,
                             Pt::Http::Stream& stream,
                             const Pt::Http::Reply& reply,
                             Pt::System::EventLoop& loop)
        : Pt::Http::WebSocketSession(service, stream, reply)
        {
            outputReady() += Pt::slot(*this, &OversizedSendSession::onOutputReady);
            _send.setActive(loop);
            _send.timeout() += Pt::slot(*this, &OversizedSendSession::onSend);
            _send.start(50);
        }

        ~OversizedSendSession()
        {
            _send.detach();
        }

    private:
        void onSend()
        {
            outgoing().setType(Pt::Http::WebSocketMessage::Text);
            outgoing().body() << std::string(64, 'x');
            beginSend();
        }

        void onOutputReady(Pt::Http::WebSocketSession&)
        {
            endSend();
        }

        Pt::System::Timer _send;
};

class InvalidUtf8SendSession : public Pt::Http::WebSocketSession
{
    public:
        InvalidUtf8SendSession(Pt::Http::WebSocketService& service,
                               Pt::Http::Stream& stream,
                               const Pt::Http::Reply& reply,
                               Pt::System::EventLoop& loop)
        : Pt::Http::WebSocketSession(service, stream, reply)
        {
            outputReady() += Pt::slot(*this, &InvalidUtf8SendSession::onOutputReady);
            _send.setActive(loop);
            _send.timeout() += Pt::slot(*this, &InvalidUtf8SendSession::onSend);
            _send.start(50);
        }

        ~InvalidUtf8SendSession()
        {
            _send.detach();
        }

    private:
        void onSend()
        {
            outgoing().setType(Pt::Http::WebSocketMessage::Text);
            const char bad = '\xff';
            outgoing().body().write(&bad, 1);
            beginSend();
        }

        void onOutputReady(Pt::Http::WebSocketSession&)
        {
            endSend();
        }

        Pt::System::Timer _send;
};

class InvalidUtf8SendService : public Pt::Http::WebSocketService
{
    public:
        explicit InvalidUtf8SendService(Pt::System::EventLoop& loop)
        : _loop(&loop)
        {}

    protected:
        virtual Pt::Http::WebSocketSession* onUpgrade(Pt::Http::Stream& stream,
                                                         const Pt::Http::Request&,
                                                         const Pt::Http::Reply& reply)
        {
            return new InvalidUtf8SendSession(*this, stream, reply, *_loop);
        }

        virtual void onReleaseChannel(Pt::Http::Channel* session)
        {
            delete session;
        }

    private:
        Pt::System::EventLoop* _loop;
};


class OversizedSendService : public Pt::Http::WebSocketService
{
    public:
        explicit OversizedSendService(Pt::System::EventLoop& loop)
        : _loop(&loop)
        {}

    protected:
        virtual Pt::Http::WebSocketSession* onUpgrade(Pt::Http::Stream& stream,
                                                         const Pt::Http::Request&,
                                                         const Pt::Http::Reply& reply)
        {
            return new OversizedSendSession(*this, stream, reply, *_loop);
        }

        virtual void onReleaseChannel(Pt::Http::Channel* session)
        {
            delete session;
        }

    private:
        Pt::System::EventLoop* _loop;
};


class ReceiveSession : public Pt::Http::WebSocketSession
{
    public:
        ReceiveSession(Pt::Http::WebSocketService& service,
                       Pt::Http::Stream& stream,
                       const Pt::Http::Reply& reply)
        : Pt::Http::WebSocketSession(service, stream, reply)
        {
            inputReady() += Pt::slot(*this, &ReceiveSession::onInputReady);
            outputReady() += Pt::slot(*this, &ReceiveSession::onOutputReady);
            beginReceive();
        }

    private:
        void onInputReady(Pt::Http::WebSocketSession&)
        {
            endReceive();
            incoming().clear();
            beginReceive();
        }

        void onOutputReady(Pt::Http::WebSocketSession&)
        {
            endSend();
        }
};

class ReceiveService : public Pt::Http::WebSocketService
{
    public:
        ReceiveService()
        : _opened(0)
        , _released(0)
        {}

        std::size_t live() const
        { return _opened - _released; }

        Pt::Signal<>& sessionReleased()
        { return _sessionReleased; }

    protected:
        virtual Pt::Http::WebSocketSession* onUpgrade(Pt::Http::Stream& stream,
                                                         const Pt::Http::Request&,
                                                         const Pt::Http::Reply& reply)
        {
            ++_opened;
            return new ReceiveSession(*this, stream, reply);
        }

        virtual void onReleaseChannel(Pt::Http::Channel* session)
        {
            ++_released;
            delete session;
            _sessionReleased.send();
        }

    private:
        std::size_t _opened;
        std::size_t _released;
        Pt::Signal<> _sessionReleased;
};


class ReadyExceptionService : public Pt::Http::WebSocketService
{
    public:
        explicit ReadyExceptionService(Pt::System::EventLoop& loop)
        : _loop(&loop)
        , _opened(0)
        , _released(0)
        {}

        std::size_t live() const
        { return _opened - _released; }

    protected:
        virtual Pt::Http::WebSocketSession* onUpgrade(Pt::Http::Stream& stream,
                                                         const Pt::Http::Request&,
                                                         const Pt::Http::Reply& reply)
        {
            ++_opened;
            return new ReceiveSession(*this, stream, reply);
        }

        virtual void onReleaseChannel(Pt::Http::Channel* session)
        {
            ++_released;
            delete session;
            _loop->exit();
        }

    private:
        Pt::System::EventLoop* _loop;
        std::size_t _opened;
        std::size_t _released;
};


class ServerCancelService : public Pt::Http::WebSocketService
{
    public:
        ServerCancelService(Pt::System::EventLoop& loop, Pt::Http::Server& server)
        : _loop(&loop)
        , _server(&server)
        , _opened(0)
        , _released(0)
        {
            _cancel.ready() += Pt::slot(*this, &ServerCancelService::onCancel);
            _cancel.setActive(loop);
        }

        std::size_t opened() const
        { return _opened; }

        std::size_t live() const
        { return _opened - _released; }

    protected:
        virtual Pt::Http::WebSocketSession* onUpgrade(Pt::Http::Stream& stream,
                                                         const Pt::Http::Request&,
                                                         const Pt::Http::Reply& reply)
        {
            ++_opened;
            _cancel.run();
            return new IdleSession(*this, stream, reply, *_loop, false);
        }

        virtual void onReleaseChannel(Pt::Http::Channel* session)
        {
            ++_released;
            delete session;
            _loop->exit();
        }

    private:
        void onCancel()
        {
            _server->cancel();
        }

    private:
        Pt::System::EventLoop* _loop;
        Pt::Http::Server* _server;
        Pt::System::Yield _cancel;
        std::size_t _opened;
        std::size_t _released;
};


class CloseFromReceiveSession : public Pt::Http::WebSocketSession
{
    public:
        CloseFromReceiveSession(Pt::Http::WebSocketService& service,
                                Pt::Http::Stream& stream,
                                const Pt::Http::Reply& reply)
        : Pt::Http::WebSocketSession(service, stream, reply)
        {
            inputReady() += Pt::slot(*this, &CloseFromReceiveSession::onInputReady);
            beginReceive();
        }

    private:
        void onInputReady(Pt::Http::WebSocketSession&)
        {
            endReceive();
            close();
        }
};

class CloseFromReceiveService : public Pt::Http::WebSocketService
{
    public:
        explicit CloseFromReceiveService(Pt::System::EventLoop& loop)
        : _loop(&loop)
        , _opened(0)
        , _released(0)
        {}

        std::size_t live() const
        { return _opened - _released; }

    protected:
        virtual Pt::Http::WebSocketSession* onUpgrade(Pt::Http::Stream& stream,
                                                         const Pt::Http::Request&,
                                                         const Pt::Http::Reply& reply)
        {
            ++_opened;
            return new CloseFromReceiveSession(*this, stream, reply);
        }

        virtual void onReleaseChannel(Pt::Http::Channel* session)
        {
            ++_released;
            delete session;
            _loop->exit();
        }

    private:
        Pt::System::EventLoop* _loop;
        std::size_t _opened;
        std::size_t _released;
};


class CloseFromPongSession : public Pt::Http::WebSocketSession
{
    public:
        CloseFromPongSession(Pt::Http::WebSocketService& service,
                             Pt::Http::Stream& stream,
                             const Pt::Http::Reply& reply)
        : Pt::Http::WebSocketSession(service, stream, reply)
        {
            pong() += Pt::slot(*this, &CloseFromPongSession::onPong);
            beginPing();
            beginReceive();
        }

    private:
        void onPong(Pt::Http::WebSocketSession&, const std::string&)
        {
            close();
        }
};

class CloseFromPongService : public Pt::Http::WebSocketService
{
    public:
        explicit CloseFromPongService(Pt::System::EventLoop& loop)
        : _loop(&loop)
        , _opened(0)
        , _released(0)
        {}

        std::size_t live() const
        { return _opened - _released; }

    protected:
        virtual Pt::Http::WebSocketSession* onUpgrade(Pt::Http::Stream& stream,
                                                         const Pt::Http::Request&,
                                                         const Pt::Http::Reply& reply)
        {
            ++_opened;
            return new CloseFromPongSession(*this, stream, reply);
        }

        virtual void onReleaseChannel(Pt::Http::Channel* session)
        {
            ++_released;
            delete session;
            _loop->exit();
        }

    private:
        Pt::System::EventLoop* _loop;
        std::size_t _opened;
        std::size_t _released;
};


class CloseFromShutdownSession : public Pt::Http::WebSocketSession
{
    public:
        CloseFromShutdownSession(Pt::Http::WebSocketService& service,
                                 Pt::Http::Stream& stream,
                                 const Pt::Http::Reply& reply)
        : Pt::Http::WebSocketSession(service, stream, reply)
        {
            shutdownReady() += Pt::slot(*this, &CloseFromShutdownSession::onShutdownReady);
            beginShutdown();
        }

    private:
        void onShutdownReady(Pt::Http::WebSocketSession&)
        {
            endShutdown();
            close();
            close();
        }
};

class CloseFromShutdownService : public Pt::Http::WebSocketService
{
    public:
        explicit CloseFromShutdownService(Pt::System::EventLoop& loop)
        : _loop(&loop)
        , _opened(0)
        , _released(0)
        {}

        std::size_t live() const
        { return _opened - _released; }

    protected:
        virtual Pt::Http::WebSocketSession* onUpgrade(Pt::Http::Stream& stream,
                                                         const Pt::Http::Request&,
                                                         const Pt::Http::Reply& reply)
        {
            ++_opened;
            return new CloseFromShutdownSession(*this, stream, reply);
        }

        virtual void onReleaseChannel(Pt::Http::Channel* session)
        {
            ++_released;
            delete session;
            _loop->exit();
        }

    private:
        Pt::System::EventLoop* _loop;
        std::size_t _opened;
        std::size_t _released;
};


class CloseFromClosedSession : public Pt::Http::WebSocketSession
{
    public:
        CloseFromClosedSession(Pt::Http::WebSocketService& service,
                               Pt::Http::Stream& stream,
                               const Pt::Http::Reply& reply)
        : Pt::Http::WebSocketSession(service, stream, reply)
        {
            peerClosed() += Pt::slot(*this, &CloseFromClosedSession::onClosed);
            beginReceive();
        }

    private:
        void onClosed(Pt::Http::WebSocketSession&)
        {
            close();
        }
};

class CloseFromClosedService : public Pt::Http::WebSocketService
{
    public:
        explicit CloseFromClosedService(Pt::System::EventLoop& loop)
        : _loop(&loop)
        , _opened(0)
        , _released(0)
        {}

        std::size_t live() const
        { return _opened - _released; }

    protected:
        virtual Pt::Http::WebSocketSession* onUpgrade(Pt::Http::Stream& stream,
                                                         const Pt::Http::Request&,
                                                         const Pt::Http::Reply& reply)
        {
            ++_opened;
            return new CloseFromClosedSession(*this, stream, reply);
        }

        virtual void onReleaseChannel(Pt::Http::Channel* session)
        {
            ++_released;
            delete session;
            _loop->exit();
        }

    private:
        Pt::System::EventLoop* _loop;
        std::size_t _opened;
        std::size_t _released;
};


class CloseTwiceSession : public Pt::Http::WebSocketSession
{
    public:
        CloseTwiceSession(Pt::Http::WebSocketService& service,
                          Pt::Http::Stream& stream,
                          const Pt::Http::Reply& reply)
        : Pt::Http::WebSocketSession(service, stream, reply)
        {
            inputReady() += Pt::slot(*this, &CloseTwiceSession::onInputReady);
            beginReceive();
        }

    private:
        void onInputReady(Pt::Http::WebSocketSession&)
        {
            endReceive();
            close();
            close();
        }
};

class CloseTwiceService : public Pt::Http::WebSocketService
{
    public:
        explicit CloseTwiceService(Pt::System::EventLoop& loop)
        : _loop(&loop)
        , _opened(0)
        , _released(0)
        {}

        std::size_t live() const
        { return _opened - _released; }

    protected:
        virtual Pt::Http::WebSocketSession* onUpgrade(Pt::Http::Stream& stream,
                                                         const Pt::Http::Request&,
                                                         const Pt::Http::Reply& reply)
        {
            ++_opened;
            return new CloseTwiceSession(*this, stream, reply);
        }

        virtual void onReleaseChannel(Pt::Http::Channel* session)
        {
            ++_released;
            delete session;
            _loop->exit();
        }

    private:
        Pt::System::EventLoop* _loop;
        std::size_t _opened;
        std::size_t _released;
};


class DestroyOnReceive : public Pt::Connectable
{
    public:
        DestroyOnReceive(Pt::Http::WebSocket*& socket,
                         Pt::System::EventLoop& loop,
                         bool& received)
        : _socket(&socket)
        , _loop(&loop)
        , _received(&received)
        {}

        void onConnected(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.beginReceive();
        }

        void onInputReady(Pt::Http::WebSocket& socket)
        {
            socket.endReceive();
            *_received = true;
            delete *_socket;
            *_socket = 0;
            _loop->exit();
        }

    private:
        Pt::Http::WebSocket** _socket;
        Pt::System::EventLoop* _loop;
        bool* _received;
};

class ReceiveTimeoutObserver : public Pt::Connectable
{
    public:
        ReceiveTimeoutObserver(Pt::Http::WebSocket& socket,
                               Pt::System::EventLoop& loop,
                               bool manualPing)
        : _socket(&socket)
        , _loop(&loop)
        , _manualPing(manualPing)
        , _resumed(false)
        , _observed(false)
        , _closed(0)
        , _pingReady(false)
        {
            _timer.setActive(loop);
            _timer.timeout() += Pt::slot(*this, &ReceiveTimeoutObserver::onWait);
            socket.connected() += Pt::slot(*this, &ReceiveTimeoutObserver::onConnected);
            socket.inputReady() += Pt::slot(*this, &ReceiveTimeoutObserver::onInputReady);
            socket.pingReady() += Pt::slot(*this, &ReceiveTimeoutObserver::onPingReady);
            socket.peerClosed() += Pt::slot(*this, &ReceiveTimeoutObserver::onClosed);
        }

        bool observed() const
        { return _observed; }

        unsigned closed() const
        { return _closed; }

        bool pingReady() const
        { return _pingReady; }

    private:
        void onConnected(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.beginReceive();
        }

        void onInputReady(Pt::Http::WebSocket& socket)
        {
            Pt::Http::WebSocketProgress progress = socket.endReceive();
            socket.incoming().clear();
            if( ! progress.finished() )
            {
                socket.beginReceive();
                return;
            }

            if(_manualPing)
                socket.beginPing();

            _timer.start(600);
        }

        void onPingReady(Pt::Http::WebSocket& socket)
        {
            socket.endPing();
            _pingReady = true;
        }

        void onWait()
        {
            _timer.stop();
            if( ! _resumed )
            {
                _socket->setPingInterval(0);
                _socket->beginReceive();
                _resumed = true;
                _timer.start(500);
                return;
            }

            _observed = true;
        }

        void onClosed(Pt::Http::WebSocket& socket)
        {
            PT_UNIT_ASSERT_EQUALS(socket.closeCode(), 1006u);
            ++_closed;
            socket.close();
            _loop->exit();
        }

    private:
        Pt::Http::WebSocket* _socket;
        Pt::System::EventLoop* _loop;
        Pt::System::Timer _timer;
        bool _manualPing;
        bool _resumed;
        bool _observed;
        unsigned _closed;
        bool _pingReady;
};


class MtEchoService;

class MtEchoSession : public Pt::Http::WebSocketSession
{
    public:
        MtEchoSession(MtEchoService& service,
                      Pt::Http::Stream& stream,
                      const Pt::Http::Reply& reply);

    private:
        void onInputReady(Pt::Http::WebSocketSession&);

        void onOutputReady(Pt::Http::WebSocketSession&);

        void onReleased(Pt::Http::WebSocketSession&);

    private:
        MtEchoService* _mtService;
        std::thread::id _acceptThread;
};

class MtEchoService : public Pt::Http::WebSocketService
{
    public:
        MtEchoService()
        : _opened(0)
        , _released(0)
        , _releasedSignals(0)
        , _wrongThread(0)
        , _targetReleased(0)
        , _notifyReleased(0)
        {}

        void setReleaseNotify(std::size_t target, Pt::System::Yield& yield)
        {
            Pt::System::MutexLock lock(_mtMutex);
            _targetReleased = target;
            _notifyReleased = &yield;
        }

        std::size_t opened() const
        {
            Pt::System::MutexLock lock(_mtMutex);
            return _opened;
        }

        std::size_t live() const
        {
            Pt::System::MutexLock lock(_mtMutex);
            return _opened - _released;
        }

        std::size_t releasedSignals() const
        {
            Pt::System::MutexLock lock(_mtMutex);
            return _releasedSignals;
        }

        std::size_t wrongThread() const
        {
            Pt::System::MutexLock lock(_mtMutex);
            return _wrongThread;
        }

        std::size_t distinctLoopCount() const
        {
            Pt::System::MutexLock lock(_mtMutex);
            return _loops.size();
        }

        void recordReleasedSignal(bool sameThread)
        {
            Pt::System::MutexLock lock(_mtMutex);
            ++_releasedSignals;
            if( ! sameThread )
                ++_wrongThread;
        }

    protected:
        virtual Pt::Http::WebSocketSession* onUpgrade(Pt::Http::Stream& stream,
                                                         const Pt::Http::Request&,
                                                         const Pt::Http::Reply& reply)
        {
            MtEchoSession* session = new MtEchoSession(*this, stream, reply);

            Pt::System::MutexLock lock(_mtMutex);
            ++_opened;
            if( session->loop() )
                _loops.insert( session->loop() );

            return session;
        }

        virtual void onReleaseChannel(Pt::Http::Channel* session)
        {
            delete session;

            Pt::System::Yield* notify = 0;
            {
                Pt::System::MutexLock lock(_mtMutex);
                ++_released;
                if(_notifyReleased && _released == _targetReleased)
                    notify = _notifyReleased;
            }

            if(notify)
                notify->run();
        }

    private:
        mutable Pt::System::Mutex _mtMutex;
        std::size_t _opened;
        std::size_t _released;
        std::size_t _releasedSignals;
        std::size_t _wrongThread;
        std::set<Pt::System::EventLoop*> _loops;
        std::size_t _targetReleased;
        Pt::System::Yield* _notifyReleased;
};

MtEchoSession::MtEchoSession(MtEchoService& service,
                             Pt::Http::Stream& stream,
                             const Pt::Http::Reply& reply)
: Pt::Http::WebSocketSession(service, stream, reply)
, _mtService(&service)
, _acceptThread( std::this_thread::get_id() )
{
    inputReady() += Pt::slot(*this, &MtEchoSession::onInputReady);
    outputReady() += Pt::slot(*this, &MtEchoSession::onOutputReady);
    closed() += Pt::slot(*this, &MtEchoSession::onReleased);
    beginReceive();
}

void MtEchoSession::onInputReady(Pt::Http::WebSocketSession&)
{
    Pt::Http::WebSocketProgress progress = endReceive();
    if( ! progress.finished() )
    {
        beginReceive();
        return;
    }

    std::ostringstream os;
    os << incoming().body().rdbuf();
    incoming().clear();

    outgoing().setType(Pt::Http::WebSocketMessage::Text);
    outgoing().body() << os.str();
    beginSend(true);
    beginReceive();
}

void MtEchoSession::onOutputReady(Pt::Http::WebSocketSession&)
{
    Pt::Http::WebSocketProgress progress = endSend();
    if( ! progress.finished() )
        beginSend(true);
}

void MtEchoSession::onReleased(Pt::Http::WebSocketSession&)
{
    _mtService->recordReleasedSignal(std::this_thread::get_id() == _acceptThread);
}


class MtClient : public Pt::Connectable
{
    public:
        MtClient(Pt::System::EventLoop& loop,
                 const Pt::Net::Endpoint& ep,
                 const std::string& payload,
                 bool closeAfterEcho)
        : _http(loop, ep)
        , _socket(_http)
        , _payload(payload)
        , _closeAfterEcho(closeAfterEcho)
        , _echoed(false)
        {
            _socket.connected() += Pt::slot(*this, &MtClient::onConnected);
            _socket.outputReady() += Pt::slot(*this, &MtClient::onOutputReady);
            _socket.inputReady() += Pt::slot(*this, &MtClient::onInputReady);
            _socket.shutdownReady() += Pt::slot(*this, &MtClient::onShutdownReady);
        }

        void start()
        {
            _socket.beginConnect("/ws");
        }

        bool echoed() const
        { return _echoed; }

        const std::string& reply() const
        { return _reply; }

        Pt::Signal<MtClient&>& done()
        { return _done; }

    private:
        void onConnected(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.outgoing().setType(Pt::Http::WebSocketMessage::Text);
            socket.outgoing().body() << _payload;
            socket.beginSend(true);
            socket.beginReceive();
        }

        void onOutputReady(Pt::Http::WebSocket& socket)
        {
            Pt::Http::WebSocketProgress progress = socket.endSend();
            if( ! progress.finished() )
                socket.beginSend(true);
        }

        void onInputReady(Pt::Http::WebSocket& socket)
        {
            Pt::Http::WebSocketProgress progress = socket.endReceive();
            if( ! progress.finished() )
            {
                socket.beginReceive();
                return;
            }

            std::ostringstream os;
            os << socket.incoming().body().rdbuf();
            socket.incoming().clear();
            _reply = os.str();
            _echoed = (_reply == _payload);

            if(_closeAfterEcho)
                socket.beginShutdown(1000);
            else
                _done.send(*this);
        }

        void onShutdownReady(Pt::Http::WebSocket& socket)
        {
            socket.endShutdown();
            socket.close();
            _done.send(*this);
        }

    private:
        Pt::Http::Client _http;
        Pt::Http::WebSocket _socket;
        std::string _payload;
        std::string _reply;
        bool _closeAfterEcho;
        bool _echoed;
        Pt::Signal<MtClient&> _done;
};


class MtMultiRunner : public Pt::Connectable
{
    public:
        MtMultiRunner(Pt::System::EventLoop& loop,
                      std::size_t expectedClients,
                      bool waitServerRelease)
        : _loop(&loop)
        , _expectedClients(expectedClients)
        , _doneClients(0)
        , _waitServerRelease(waitServerRelease)
        , _serverReleased(false)
        {
            _releaseYield.ready() += Pt::slot(*this, &MtMultiRunner::onServerReleased);
            _releaseYield.setActive(loop);
        }

        ~MtMultiRunner()
        {
            _releaseYield.detach();
        }

        Pt::System::Yield& releaseYield()
        { return _releaseYield; }

        void onClientDone(MtClient&)
        {
            ++_doneClients;
            checkExit();
        }

    private:
        void onServerReleased()
        {
            _serverReleased = true;
            checkExit();
        }

        void checkExit()
        {
            if(_doneClients < _expectedClients)
                return;

            if(_waitServerRelease && ! _serverReleased)
                return;

            _loop->exit();
        }

    private:
        Pt::System::EventLoop* _loop;
        Pt::System::Yield _releaseYield;
        std::size_t _expectedClients;
        std::size_t _doneClients;
        bool _waitServerRelease;
        bool _serverReleased;
};


class RawUpgradeService;

class RawEchoChannel : public Pt::Http::Channel
                     , public Pt::Connectable
{
    public:
        RawEchoChannel(RawUpgradeService& service, Pt::Http::Stream& stream);

    protected:
        virtual void onCloseStream() final;

    private:
        void onInput();

        void onOutput();

    private:
        RawUpgradeService* _service;
        std::thread::id _acceptThread;
};

class RawUpgradeResponder : public Pt::Http::Responder
{
    public:
        explicit RawUpgradeResponder(Pt::Http::Service& s)
        : Pt::Http::Responder(s)
        {}

    protected:
        virtual void onBeginRequest(Pt::Http::Request&, Pt::Http::Reply&,
                                    Pt::System::EventLoop&)
        {
            setReady(false);
        }

        virtual void onReadRequest(Pt::Http::Request&, Pt::Http::Reply&,
                                   Pt::System::EventLoop&)
        {
            setReady(false);
        }

        virtual void onBeginReply(const Pt::Http::Request&, Pt::Http::Reply& reply,
                                  Pt::System::EventLoop&)
        {
            reply.setStatus(Pt::Http::Reply::SwitchingProtocols, "Switching Protocols");
            reply.header().setUpgrade();
            reply.header().set("Upgrade", "echo");
            setReady(true);
        }

        virtual void onWriteReply(const Pt::Http::Request&, Pt::Http::Reply&,
                                  Pt::System::EventLoop&)
        {}
};

class RawUpgradeService : public Pt::Http::Service
{
    public:
        RawUpgradeService()
        : _opened(0)
        , _closed(0)
        , _released(0)
        , _wrongThread(0)
        {}

        std::size_t opened() const
        {
            Pt::System::MutexLock lock(_mutex);
            return _opened;
        }

        std::size_t live() const
        {
            Pt::System::MutexLock lock(_mutex);
            return _opened - _released;
        }

        std::size_t closed() const
        {
            Pt::System::MutexLock lock(_mutex);
            return _closed;
        }

        std::size_t wrongThread() const
        {
            Pt::System::MutexLock lock(_mutex);
            return _wrongThread;
        }

        std::size_t distinctLoopCount() const
        {
            Pt::System::MutexLock lock(_mutex);
            return _loops.size();
        }

        void recordClose(bool sameThread)
        {
            Pt::System::MutexLock lock(_mutex);
            ++_closed;
            if( ! sameThread )
                ++_wrongThread;
        }

    protected:
        virtual Pt::Http::Responder* onGetResponder(const Pt::Http::Request&)
        {
            return new RawUpgradeResponder(*this);
        }

        virtual void onReleaseResponder(Pt::Http::Responder* responder)
        {
            delete responder;
        }

        virtual Pt::Http::Channel* onUpgrade(Pt::Http::Stream& stream,
                                             const Pt::Http::Request&,
                                             const Pt::Http::Reply&)
        {
            RawEchoChannel* ch = new RawEchoChannel(*this, stream);
            Pt::System::MutexLock lock(_mutex);
            ++_opened;
            if( stream.loop() )
                _loops.insert( stream.loop() );

            return ch;
        }

        virtual void onReleaseChannel(Pt::Http::Channel* channel)
        {
            delete channel;
            Pt::System::MutexLock lock(_mutex);
            ++_released;
        }

    private:
        mutable Pt::System::Mutex _mutex;
        std::size_t _opened;
        std::size_t _closed;
        std::size_t _released;
        std::size_t _wrongThread;
        std::set<Pt::System::EventLoop*> _loops;
};

RawEchoChannel::RawEchoChannel(RawUpgradeService& service, Pt::Http::Stream& stream)
: Pt::Http::Channel(stream)
, _service(&service)
, _acceptThread( std::this_thread::get_id() )
{
    stream.inputReady() += Pt::slot(*this, &RawEchoChannel::onInput);
    stream.outputReady() += Pt::slot(*this, &RawEchoChannel::onOutput);
    stream.beginInput();
}

void RawEchoChannel::onCloseStream()
{
    const bool closedOnSameThread = ( ! isOpen() )
        && (std::this_thread::get_id() == _acceptThread);
    _service->recordClose(closedOnSameThread);
}

void RawEchoChannel::onInput()
{
    Pt::Http::Stream* s = stream();
    if( ! s )
        return;

    try
    {
        s->endInput();
    }
    catch(const Pt::System::IOError&)
    {
        close();
        return;
    }

    std::streambuf* sb = s->buffer();
    std::streamsize avail = sb ? sb->in_avail() : 0;
    if(avail <= 0)
    {
        close();
        return;
    }

    char buf[128];
    std::streamsize toRead = avail < static_cast<std::streamsize>(sizeof(buf))
                           ? avail
                           : static_cast<std::streamsize>(sizeof(buf));
    std::streamsize n = sb->sgetn(buf, toRead);
    if(n > 0)
    {
        sb->sputn(buf, n);
        s->beginOutput();
    }
}

void RawEchoChannel::onOutput()
{
    Pt::Http::Stream* s = stream();
    if( ! s )
        return;

    try
    {
        s->endOutput();
        s->beginInput();
    }
    catch(const Pt::System::IOError&)
    {
        close();
    }
}


class RawUpgradeClient : public Pt::Connectable
{
    public:
        RawUpgradeClient(Pt::System::EventLoop& loop,
                         const Pt::Net::Endpoint& ep,
                         const std::string& payload)
        : _socket(loop)
        , _ep(ep)
        , _payload(payload)
        , _upgraded(false)
        , _echoed(false)
        {
            _socket.connected() += Pt::slot(*this, &RawUpgradeClient::onConnected);
            _socket.outputReady() += Pt::slot(*this, &RawUpgradeClient::onOutput);
            _socket.inputReady() += Pt::slot(*this, &RawUpgradeClient::onInput);
        }

        void start()
        {
            _socket.beginConnect(_ep);
        }

        bool echoed() const
        { return _echoed; }

        Pt::Signal<RawUpgradeClient&>& done()
        { return _done; }

    private:
        void onConnected(Pt::Net::TcpSocket& sock)
        {
            sock.endConnect();
            _out = "GET /raw HTTP/1.1\r\n"
                   "Host: 127.0.0.1\r\n"
                   "Connection: Upgrade\r\n"
                   "Upgrade: echo\r\n\r\n";
            _socket.beginWrite(_out.data(), _out.size());
        }

        void onOutput(Pt::System::IODevice& dev)
        {
            dev.endWrite();
            _socket.beginRead(_buf, sizeof(_buf));
        }

        void onInput(Pt::System::IODevice& dev)
        {
            std::size_t n = dev.endRead();
            if(n == 0)
                return;

            _in.append(_buf, n);

            if( ! _upgraded )
            {
                std::size_t pos = _in.find("\r\n\r\n");
                if(pos == std::string::npos)
                {
                    _socket.beginRead(_buf, sizeof(_buf));
                    return;
                }

                if(_in.find("101") != std::string::npos)
                {
                    _upgraded = true;
                    _in.erase(0, pos + 4);
                    _socket.beginWrite(_payload.data(), _payload.size());
                }
                return;
            }

            if(_in.size() >= _payload.size())
            {
                _echoed = (_in == _payload);
                _done.send(*this);
                return;
            }

            _socket.beginRead(_buf, sizeof(_buf));
        }

    private:
        Pt::Net::TcpSocket _socket;
        Pt::Net::Endpoint _ep;
        std::string _payload;
        std::string _out;
        std::string _in;
        char _buf[256];
        bool _upgraded;
        bool _echoed;
        Pt::Signal<RawUpgradeClient&> _done;
};


class RawUpgradeRunner : public Pt::Connectable
{
    public:
        RawUpgradeRunner(Pt::System::EventLoop& loop, std::size_t expected)
        : _loop(&loop)
        , _expected(expected)
        , _doneCount(0)
        {}

        void onClientDone(RawUpgradeClient&)
        {
            ++_doneCount;
            if(_doneCount >= _expected)
                _loop->exit();
        }

    private:
        Pt::System::EventLoop* _loop;
        std::size_t _expected;
        std::size_t _doneCount;
};


class WebSocketTest : public Pt::Unit::TestSuite
                    , public Pt::Connectable
{
    public:
        WebSocketTest()
        : Pt::Unit::TestSuite("Pt::Http::WebSocketTest")
        , _loop(0)
        , _received(false)
        , _declined(false)
        , _closed(false)
        , _partial(false)
        , _finished(false)
        , _sendOpened(false)
        , _pong(false)
        , _inputReady(false)
        , _pingReady(false)
        , _shutdownReady(false)
        , _handshake(false)
        , _upgraded(false)
        , _rejected(false)
        , _status(0)
        , _type(Pt::Http::WebSocketMessage::Unknown)
        , _limitSocket(0)
        , _limitClient(0)
        , _keepalivePeer(0)
        , _deferredCloseService(0)
        , _ioWait(0)
        {
            _waitTimer.timeout() += Pt::slot(*this, &WebSocketTest::onHttpTimeoutWait);
            _deferTimer.timeout() += Pt::slot(*this, &WebSocketTest::onDeferredWait);

            registerMethod("ServiceDefaults", *this, &WebSocketTest::ServiceDefaults);
            registerMethod("ServiceKeepaliveWithoutTimeout", *this,
                           &WebSocketTest::ServiceKeepaliveWithoutTimeout);
            registerMethod("ServiceKeepaliveNoPong", *this,
                           &WebSocketTest::ServiceKeepaliveNoPong);
            registerMethod("ServiceKeepaliveSendOnly", *this,
                           &WebSocketTest::ServiceKeepaliveSendOnly);
            registerMethod("ServiceKeepaliveReceivePause", *this,
                           &WebSocketTest::ServiceKeepaliveReceivePause);
            registerMethod("ServiceKeepalivePong", *this,
                           &WebSocketTest::ServiceKeepalivePong);
            registerMethod("Text", *this, &WebSocketTest::Text);
            registerMethod("Accepted", *this, &WebSocketTest::Accepted);
            registerMethod("Scope", *this, &WebSocketTest::Scope);
            registerMethod("SessionLoop", *this, &WebSocketTest::SessionLoop);
            registerMethod("DetachReleases", *this, &WebSocketTest::DetachReleases);
            registerMethod("MultiThreadSessions", *this, &WebSocketTest::MultiThreadSessions);
            registerMethod("MultiThreadRemoveServlet", *this,
                           &WebSocketTest::MultiThreadRemoveServlet);
            registerMethod("MultiThreadServerCancel", *this,
                           &WebSocketTest::MultiThreadServerCancel);
            registerMethod("MultiThreadCustomChannelUpgrade", *this,
                           &WebSocketTest::MultiThreadCustomChannelUpgrade);
            registerMethod("PeerClose", *this, &WebSocketTest::PeerClose);
            registerMethod("AutoRelease", *this, &WebSocketTest::AutoRelease);
            registerMethod("DataBeforeClose", *this, &WebSocketTest::DataBeforeClose);
            registerMethod("ClosePartialReceive", *this, &WebSocketTest::ClosePartialReceive);
            registerMethod("Decline", *this, &WebSocketTest::Decline);
            registerMethod("NullSession", *this, &WebSocketTest::NullSession);
            registerMethod("ConstructFails", *this, &WebSocketTest::ConstructFails);
            registerMethod("Push", *this, &WebSocketTest::Push);
            registerMethod("UnreadIncoming", *this, &WebSocketTest::UnreadIncoming);
            registerMethod("DeferredReceive", *this, &WebSocketTest::DeferredReceive);
            registerMethod("UnreadBeforeClose", *this, &WebSocketTest::UnreadBeforeClose);
            registerMethod("DeferredReceiveClose", *this, &WebSocketTest::DeferredReceiveClose);
            registerMethod("Pong", *this, &WebSocketTest::Pong);
            registerMethod("SessionPong", *this, &WebSocketTest::SessionPong);
            registerMethod("SessionShutdown", *this, &WebSocketTest::SessionShutdown);
            registerMethod("PingPayload", *this, &WebSocketTest::PingPayload);
            registerMethod("Limit", *this, &WebSocketTest::Limit);
            registerMethod("Binary", *this, &WebSocketTest::Binary);
            registerMethod("Empty", *this, &WebSocketTest::Empty);
            registerMethod("Large", *this, &WebSocketTest::Large);
            registerMethod("CloseHandshake", *this, &WebSocketTest::CloseHandshake);
            registerMethod("CloseHandshakePeerCode", *this, &WebSocketTest::CloseHandshakePeerCode);
            registerMethod("Close", *this, &WebSocketTest::Close);
            registerMethod("CloseReceive", *this, &WebSocketTest::CloseReceive);
            registerMethod("CloseFromReceive", *this, &WebSocketTest::CloseFromReceive);
            registerMethod("DestroyFromReceive", *this, &WebSocketTest::DestroyFromReceive);
            registerMethod("DestroyFromKeepaliveTimeout", *this,
                           &WebSocketTest::DestroyFromKeepaliveTimeout);
            registerMethod("CloseFromPong", *this, &WebSocketTest::CloseFromPong);
            registerMethod("CloseFromShutdown", *this, &WebSocketTest::CloseFromShutdown);
            registerMethod("CloseFromClosed", *this, &WebSocketTest::CloseFromClosed);
            registerMethod("CloseTwice", *this, &WebSocketTest::CloseTwice);
            registerMethod("CloseDestructor", *this, &WebSocketTest::CloseDestructor);
            registerMethod("CloseNoFrame", *this, &WebSocketTest::CloseNoFrame);
            registerMethod("BeginTwice", *this, &WebSocketTest::BeginTwice);
            registerMethod("EndBeforeReady", *this, &WebSocketTest::EndBeforeReady);
            registerMethod("CloseCodes", *this, &WebSocketTest::CloseCodes);
            registerMethod("HandshakeControl", *this, &WebSocketTest::HandshakeControl);
            registerMethod("HandshakeTimeout", *this, &WebSocketTest::HandshakeTimeout);
            registerMethod("HandshakePending", *this, &WebSocketTest::HandshakePending);
            registerMethod("ConnectedThrows", *this, &WebSocketTest::ConnectedThrows);
            registerMethod("FailedConnectedThrows", *this, &WebSocketTest::FailedConnectedThrows);
            registerMethod("SecureState", *this, &WebSocketTest::SecureState);
            registerMethod("ConnectWssPlain", *this, &WebSocketTest::ConnectWssPlain);
#ifdef PT_HTTP_WITH_SSL
            registerMethod("ConnectWsSecure", *this, &WebSocketTest::ConnectWsSecure);
#endif
            registerMethod("ConnectInvalidScheme", *this, &WebSocketTest::ConnectInvalidScheme);
            registerMethod("ConnectMissingScheme", *this, &WebSocketTest::ConnectMissingScheme);
            registerMethod("ConnectSchemeRetry", *this, &WebSocketTest::ConnectSchemeRetry);
            registerMethod("ConnectUrl", *this, &WebSocketTest::ConnectUrl);
            registerMethod("ConnectMalformedUrl", *this, &WebSocketTest::ConnectMalformedUrl);
            registerMethod("HandshakeRetry", *this, &WebSocketTest::HandshakeRetry);
            registerMethod("HandshakeReconnect", *this, &WebSocketTest::HandshakeReconnect);
            registerMethod("ConnectWhileOpen", *this, &WebSocketTest::ConnectWhileOpen);
            registerMethod("ProtocolClear", *this, &WebSocketTest::ProtocolClear);
            registerMethod("Protocol", *this, &WebSocketTest::Protocol);
            registerMethod("ProtocolNone", *this, &WebSocketTest::ProtocolNone);
            registerMethod("ProtocolRequired", *this, &WebSocketTest::ProtocolRequired);
            registerMethod("ProtocolRejected", *this, &WebSocketTest::ProtocolRejected);
            registerMethod("ProtocolHeader", *this, &WebSocketTest::ProtocolHeader);
            registerMethod("HandshakeHeaders", *this, &WebSocketTest::HandshakeHeaders);
            registerMethod("HandshakeKey", *this, &WebSocketTest::HandshakeKey);
            registerMethod("AcceptMissing", *this, &WebSocketTest::AcceptMissing);
            registerMethod("AcceptEmpty", *this, &WebSocketTest::AcceptEmpty);
            registerMethod("AcceptWrong", *this, &WebSocketTest::AcceptWrong);
            registerMethod("AcceptCase", *this, &WebSocketTest::AcceptCase);
            registerMethod("AcceptWhitespace", *this, &WebSocketTest::AcceptWhitespace);
            registerMethod("AcceptList", *this, &WebSocketTest::AcceptList);
            registerMethod("AcceptRetry", *this, &WebSocketTest::AcceptRetry);
            registerMethod("AcceptVector", *this, &WebSocketTest::AcceptVector);
            registerMethod("HandshakeKeyMissing", *this, &WebSocketTest::HandshakeKeyMissing);
            registerMethod("HandshakeKeyInvalid", *this, &WebSocketTest::HandshakeKeyInvalid);
            registerMethod("HandshakeVersionMissing", *this, &WebSocketTest::HandshakeVersionMissing);
            registerMethod("HandshakeVersionOther", *this, &WebSocketTest::HandshakeVersionOther);
            registerMethod("HandshakeMethodOther", *this, &WebSocketTest::HandshakeMethodOther);
            registerMethod("HandshakeVersionOld", *this, &WebSocketTest::HandshakeVersionOld);
            registerMethod("HandshakeNoUpgrade", *this, &WebSocketTest::HandshakeNoUpgrade);
            registerMethod("HandshakeNoUpgradeKeepAlive", *this, &WebSocketTest::HandshakeNoUpgradeKeepAlive);
            registerMethod("HandshakeConnectionOnly", *this, &WebSocketTest::HandshakeConnectionOnly);
            registerMethod("HandshakeUpgradeOnly", *this, &WebSocketTest::HandshakeUpgradeOnly);
            registerMethod("HandshakeUpgradeProtocol", *this, &WebSocketTest::HandshakeUpgradeProtocol);
            registerMethod("OriginAccepted", *this, &WebSocketTest::OriginAccepted);
            registerMethod("OriginSameHost", *this, &WebSocketTest::OriginSameHost);
            registerMethod("OriginHttpHost", *this, &WebSocketTest::OriginHttpHost);
            registerMethod("OriginOtherHost", *this, &WebSocketTest::OriginOtherHost);
            registerMethod("OriginRejected", *this, &WebSocketTest::OriginRejected);
            registerMethod("OriginMissing", *this, &WebSocketTest::OriginMissing);
            registerMethod("OriginUnchecked", *this, &WebSocketTest::OriginUnchecked);
            registerMethod("OriginNullRejected", *this, &WebSocketTest::OriginNullRejected);
            registerMethod("OriginNullAccepted", *this, &WebSocketTest::OriginNullAccepted);
            registerMethod("OriginEmpty", *this, &WebSocketTest::OriginEmpty);
            registerMethod("OriginMultiple", *this, &WebSocketTest::OriginMultiple);
            registerMethod("OriginMissingAllowed", *this, &WebSocketTest::OriginMissingAllowed);
            registerMethod("OriginWithoutValidator", *this, &WebSocketTest::OriginWithoutValidator);
            registerMethod("OriginBeforeHandshake", *this, &WebSocketTest::OriginBeforeHandshake);
            registerMethod("HandshakeStatus", *this, &WebSocketTest::HandshakeStatus);
            registerMethod("HandshakeUpgradeOther", *this, &WebSocketTest::HandshakeUpgradeOther);
            registerMethod("HandshakeUpgradeMissing", *this, &WebSocketTest::HandshakeUpgradeMissing);
            registerMethod("HandshakeConnectionMissing", *this, &WebSocketTest::HandshakeConnectionMissing);
            registerMethod("HandshakeExtensions", *this, &WebSocketTest::HandshakeExtensions);
            registerMethod("HandshakeExtensionsEmpty", *this, &WebSocketTest::HandshakeExtensionsEmpty);
            registerMethod("HandshakeExtensionsRequested", *this, &WebSocketTest::HandshakeExtensionsRequested);
            registerMethod("HandshakeExtensionsEchoed", *this, &WebSocketTest::HandshakeExtensionsEchoed);
            registerMethod("HandshakeReply", *this, &WebSocketTest::HandshakeReply);
            registerMethod("HandshakeRedirect", *this, &WebSocketTest::HandshakeRedirect);
            registerMethod("HandshakeReplyUnfinished", *this, &WebSocketTest::HandshakeReplyUnfinished);
            registerMethod("EndAfterClosed", *this, &WebSocketTest::EndAfterClosed);
            registerMethod("PingAfterShutdown", *this, &WebSocketTest::PingAfterShutdown);
            registerMethod("IdleBeforeConnect", *this, &WebSocketTest::IdleBeforeConnect);
            registerMethod("IdleResetByReceive", *this, &WebSocketTest::IdleResetByReceive);
            registerMethod("HttpTimeoutAfterUpgrade", *this, &WebSocketTest::HttpTimeoutAfterUpgrade);
            registerMethod("IdleNotResetBySend", *this, &WebSocketTest::IdleNotResetBySend);
            registerMethod("PingTimeoutNoReply", *this, &WebSocketTest::PingTimeoutNoReply);
            registerMethod("PingTimeoutResetByReceive", *this,
                           &WebSocketTest::PingTimeoutResetByReceive);
            registerMethod("PingIntervalTimeoutResetByReceive", *this,
                           &WebSocketTest::PingIntervalTimeoutResetByReceive);
            registerMethod("PingTimeoutNotStartedByReceive", *this,
                           &WebSocketTest::PingTimeoutNotStartedByReceive);
            registerMethod("PingTimeoutClearedByPong", *this, &WebSocketTest::PingTimeoutClearedByPong);
            registerMethod("CloseTimeoutNoReply", *this, &WebSocketTest::CloseTimeoutNoReply);
            registerMethod("CloseTimeoutHandshake", *this, &WebSocketTest::CloseTimeoutHandshake);
            registerMethod("ReceiveDuringShutdown", *this, &WebSocketTest::ReceiveDuringShutdown);
            registerMethod("ReceiveKeepsCloseTimeout", *this,
                           &WebSocketTest::ReceiveKeepsCloseTimeout);
            registerMethod("ProtocolFailure", *this, &WebSocketTest::ProtocolFailure);
            registerMethod("ProtocolFailureDuringShutdown", *this, &WebSocketTest::ProtocolFailureDuringShutdown);
            registerMethod("ProtocolFailureDuringShutdownUtf8", *this, &WebSocketTest::ProtocolFailureDuringShutdownUtf8);
            registerMethod("ProtocolFailureReceiveDuringShutdown", *this, &WebSocketTest::ProtocolFailureReceiveDuringShutdown);
            registerMethod("ReadyExceptionReleases", *this, &WebSocketTest::ReadyExceptionReleases);
            registerMethod("IdleTimeoutTwice", *this, &WebSocketTest::IdleTimeoutTwice);
            registerMethod("PingIntervalPong", *this, &WebSocketTest::PingIntervalPong);
            registerMethod("PingIntervalTimeoutNoReply", *this, &WebSocketTest::PingIntervalTimeoutNoReply);
            registerMethod("PingIntervalWithoutReceive", *this, &WebSocketTest::PingIntervalWithoutReceive);
            registerMethod("PingIntervalDeferredReceive", *this,
                           &WebSocketTest::PingIntervalDeferredReceive);
            registerMethod("PingIntervalResetByInbound", *this, &WebSocketTest::PingIntervalResetByInbound);
            registerMethod("PingIntervalYieldsToBeginPing", *this, &WebSocketTest::PingIntervalYieldsToBeginPing);
            registerMethod("InputReadyThrows", *this, &WebSocketTest::InputReadyThrows);
            registerMethod("OutputReadyThrows", *this, &WebSocketTest::OutputReadyThrows);
            registerMethod("ReceiveErrorLeavesLoop", *this, &WebSocketTest::ReceiveErrorLeavesLoop);
            registerMethod("ShutdownWriteError", *this, &WebSocketTest::ShutdownWriteError);
            registerMethod("DeferredReceiveOneSignal", *this, &WebSocketTest::DeferredReceiveOneSignal);
            registerMethod("PeerCloseClosedOnce", *this, &WebSocketTest::PeerCloseClosedOnce);
            registerMethod("ServerCancelReleases", *this, &WebSocketTest::ServerCancelReleases);
            registerMethod("LimitNullSessionReleases", *this, &WebSocketTest::LimitNullSessionReleases);
            registerMethod("LimitConstructFailsReleases", *this, &WebSocketTest::LimitConstructFailsReleases);
            registerMethod("LimitInvalidHandshake", *this, &WebSocketTest::LimitInvalidHandshake);
            registerMethod("HandshakeUnauthorized", *this, &WebSocketTest::HandshakeUnauthorized);
            registerMethod("HandshakeNotFound", *this, &WebSocketTest::HandshakeNotFound);
            registerMethod("HandshakeUnavailable", *this, &WebSocketTest::HandshakeUnavailable);
            registerMethod("HandshakeUntouched", *this, &WebSocketTest::HandshakeUntouched);
            registerMethod("HandshakeSwitching", *this, &WebSocketTest::HandshakeSwitching);
            registerMethod("HandshakeCookie", *this, &WebSocketTest::HandshakeCookie);
            registerMethod("HandshakeFraming", *this, &WebSocketTest::HandshakeFraming);
            registerMethod("HandshakeLimitSkips", *this, &WebSocketTest::HandshakeLimitSkips);
            registerMethod("HandshakeThrows", *this, &WebSocketTest::HandshakeThrows);
        }

        void setUp()
        {
            _loop = new Pt::System::MainLoop();
            _received = false;
            _declined = false;
            _closed = false;
            _partial = false;
            _finished = false;
            _sendOpened = false;
            _pong = false;
            _inputReady = false;
            _pingReady = false;
            _shutdownReady = false;
            _handshake = false;
            _upgraded = false;
            _rejected = false;
            _status = 0;
            _limitSocket = 0;
            _limitClient = 0;
            _keepalivePeer = 0;
            _deferredCloseService = 0;
            _ioWait = 0;
            _message.clear();
            _offered.clear();
            _copied.clear();
            _type = Pt::Http::WebSocketMessage::Unknown;

            _exitTimer.setActive(*_loop);
            _exitTimer.timeout() += Pt::slot(*_loop, &Pt::System::EventLoop::exit);
            _exitTimer.start(10000);
        }

        void tearDown()
        {
            _exitTimer.detach();
            _waitTimer.detach();
            _deferTimer.detach();
            delete _loop;
            _loop = 0;
        }

    protected:
        void ServiceDefaults()
        {
            IdleService service(*_loop, false);
            PT_UNIT_ASSERT_EQUALS(service.maxSockets(), static_cast<std::size_t>(1024));
            PT_UNIT_ASSERT_EQUALS(service.idleTimeout(), static_cast<std::size_t>(0));
            PT_UNIT_ASSERT_EQUALS(service.pingInterval(), static_cast<std::size_t>(30000));
            PT_UNIT_ASSERT_EQUALS(service.pingTimeout(), static_cast<std::size_t>(0));
            PT_UNIT_ASSERT_EQUALS(service.closeTimeout(), static_cast<std::size_t>(10000));
            PT_UNIT_ASSERT_EQUALS(service.maxMessageSize(), static_cast<std::size_t>(1024 * 1024));
        }

    protected:
        void ServiceKeepaliveWithoutTimeout()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8320);
            Pt::Http::Server server(*_loop, ep);
            IdleService service(*_loop, false);
            service.setPingInterval(50);
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Net::TcpSocket peer(*_loop);
            peer.connected() += Pt::slot(*this, &WebSocketTest::onRawConnected);
            peer.outputReady() += Pt::slot(*this, &WebSocketTest::onRawWritten);
            peer.inputReady() += Pt::slot(*this, &WebSocketTest::onServiceKeepaliveInput);
            _ioWait = &_waitTimer;
            peer.beginConnect(ep);

            _loop->run();

            PT_UNIT_ASSERT(_handshake);
            PT_UNIT_ASSERT(_status >= 2);
            PT_UNIT_ASSERT(_finished);
            PT_UNIT_ASSERT( ! _declined );
            PT_UNIT_ASSERT_EQUALS(service.live(), static_cast<std::size_t>(1));
            PT_UNIT_ASSERT_EQUALS(service.socketCount(), static_cast<std::size_t>(1));
            _ioWait = 0;
        }

        void ServiceKeepaliveNoPong()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8321);
            Pt::Http::Server server(*_loop, ep);
            unsigned closeCode = 0;
            RecordService service(_message, _type, _received, _closed, *_loop, &closeCode);
            service.setPingInterval(50);
            service.setPingTimeout(200);
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Net::TcpSocket peer(*_loop);
            peer.connected() += Pt::slot(*this, &WebSocketTest::onRawConnected);
            peer.outputReady() += Pt::slot(*this, &WebSocketTest::onRawWritten);
            peer.inputReady() += Pt::slot(*this, &WebSocketTest::onServiceKeepaliveInput);
            peer.beginConnect(ep);

            _loop->run();

            PT_UNIT_ASSERT(_handshake);
            PT_UNIT_ASSERT_EQUALS(_status, 1u);
            PT_UNIT_ASSERT(_closed);
            PT_UNIT_ASSERT_EQUALS(closeCode, 1006u);
            PT_UNIT_ASSERT_EQUALS(service.released(), static_cast<std::size_t>(1));
            PT_UNIT_ASSERT_EQUALS(service.socketCount(), static_cast<std::size_t>(0));
        }

        void ServiceKeepaliveSendOnly()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8322);
            Pt::Http::Server server(*_loop, ep);
            PulseService service(*_loop, false);
            service.setPingInterval(50);
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Net::TcpSocket peer(*_loop);
            peer.connected() += Pt::slot(*this, &WebSocketTest::onRawConnected);
            peer.outputReady() += Pt::slot(*this, &WebSocketTest::onRawWritten);
            peer.inputReady() += Pt::slot(*this, &WebSocketTest::onServiceKeepaliveInput);
            _ioWait = &_waitTimer;
            peer.beginConnect(ep);

            _loop->run();

            PT_UNIT_ASSERT(_handshake);
            PT_UNIT_ASSERT(_finished);
            PT_UNIT_ASSERT( ! _declined );
            PT_UNIT_ASSERT(_received);
            PT_UNIT_ASSERT( ! _message.empty() );
            PT_UNIT_ASSERT(_status >= 2);
            PT_UNIT_ASSERT_EQUALS(service.socketCount(), static_cast<std::size_t>(1));
            _ioWait = 0;
        }

        void ServiceKeepalivePong()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8323);
            Pt::Http::Server server(*_loop, ep);
            unsigned pongs = 0;
            RecordService service(_message, _type, _received, _closed, *_loop, 0, &pongs);
            service.setPingInterval(50);
            service.setPingTimeout(200);
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onServiceKeepaliveConnected);
            socket.peerClosed() += Pt::slot(*this, &WebSocketTest::onHttpTimeoutClosed);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_finished);
            PT_UNIT_ASSERT( ! _closed );
            PT_UNIT_ASSERT( ! _received );
            PT_UNIT_ASSERT(pongs >= 2);
            PT_UNIT_ASSERT_EQUALS(service.live(), static_cast<std::size_t>(1));
            PT_UNIT_ASSERT_EQUALS(service.socketCount(), static_cast<std::size_t>(1));
        }

        void ServiceKeepaliveReceivePause()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8324);
            Pt::Http::Server server(*_loop, ep);
            DeferredCloseService service(_message, _type, _received, _closed, *_loop, true);
            service.setPingInterval(50);
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Net::TcpSocket peer(*_loop);
            Pt::System::Timer wait;
            wait.timeout() += Pt::slot(*this, &WebSocketTest::onServiceKeepaliveResume);
            _ioWait = &wait;
            _deferredCloseService = &service;
            _keepalivePeer = &peer;
            peer.connected() += Pt::slot(*this, &WebSocketTest::onRawConnected);
            peer.outputReady() += Pt::slot(*this, &WebSocketTest::onServiceKeepaliveWritten);
            peer.inputReady() += Pt::slot(*this, &WebSocketTest::onServiceKeepaliveInput);
            peer.beginConnect(ep);

            _loop->run();

            PT_UNIT_ASSERT(_handshake);
            PT_UNIT_ASSERT(_finished);
            PT_UNIT_ASSERT( ! _closed );
            PT_UNIT_ASSERT( ! _declined );
            PT_UNIT_ASSERT(_received);
            PT_UNIT_ASSERT_EQUALS(_message, "second");
            PT_UNIT_ASSERT_EQUALS(_type, Pt::Http::WebSocketMessage::Text);
            PT_UNIT_ASSERT(_status >= 2);
            PT_UNIT_ASSERT_EQUALS(service.socketCount(), static_cast<std::size_t>(1));
            _keepalivePeer = 0;
            _deferredCloseService = 0;
            _ioWait = 0;
        }

        void onServiceKeepaliveConnected(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.beginReceive();
            _waitTimer.setActive(*_loop);
            _waitTimer.start(400);
        }

        void onServiceKeepaliveWritten(Pt::System::IODevice& device)
        {
            device.endWrite();
            if( ! _handshake )
                device.beginRead(_raw, sizeof(_raw));
        }

        void onServiceKeepaliveResume()
        {
            _ioWait->stop();
            PT_UNIT_ASSERT(_received);
            PT_UNIT_ASSERT( ! _closed );
            PT_UNIT_ASSERT( ! _declined );
            PT_UNIT_ASSERT_EQUALS(_message, "first");
            PT_UNIT_ASSERT_EQUALS(_type, Pt::Http::WebSocketMessage::Text);
            PT_UNIT_ASSERT(_status >= 2);
            PT_UNIT_ASSERT_EQUALS(_deferredCloseService->socketCount(),
                                  static_cast<std::size_t>(1));
            _received = false;
            _status = 0;
            _message.clear();
            _deferredCloseService->beginDeferredReceive();
            static const char frame[] = "\x81\x86\0\0\0\0second";
            _keepalivePeer->beginWrite(frame, sizeof(frame) - 1);
            _ioWait = 0;
            _waitTimer.setActive(*_loop);
            _waitTimer.start(300);
        }

        void onServiceKeepaliveInput(Pt::System::IODevice& device)
        {
            const std::size_t count = device.endRead();
            if(count == 0)
            {
                _declined = true;
                return;
            }

            _copied.append(_raw, count);
            if( ! _handshake )
            {
                const std::size_t end = _copied.find("\r\n\r\n");
                if(end == std::string::npos)
                {
                    device.beginRead(_raw, sizeof(_raw));
                    return;
                }

                PT_UNIT_ASSERT_EQUALS(_copied.find("HTTP/1.1 101 "), static_cast<std::size_t>(0));
                _copied.erase(0, end + 4);
                _handshake = true;

                if(_keepalivePeer)
                {
                    _deferredCloseService->beginDeferredReceive();
                    static const char frame[] = "\x81\x85\0\0\0\0first";
                    device.beginWrite(frame, sizeof(frame) - 1);
                    _ioWait->setActive(*_loop);
                    _ioWait->start(300);
                }
            }

            while(_copied.size() >= 2)
            {
                const unsigned char length = static_cast<unsigned char>(_copied[1]);
                PT_UNIT_ASSERT(length <= 125u);
                if(_copied.size() < 2u + length)
                    break;

                if(static_cast<unsigned char>(_copied[0]) == 0x81u)
                {
                    _message.append(_copied, 2, length);
                    _received = true;
                    _copied.erase(0, 2u + length);
                    continue;
                }

                PT_UNIT_ASSERT_EQUALS(static_cast<unsigned char>(_copied[0]), 0x89u);
                PT_UNIT_ASSERT_EQUALS(length, 0u);
                _copied.erase(0, 2);
                ++_status;
                if(_status == 1 && _ioWait && ! _keepalivePeer)
                {
                    _ioWait->setActive(*_loop);
                    _ioWait->start(300);
                }
            }

            device.beginRead(_raw, sizeof(_raw));
        }

    protected:
        void Text()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8011);

            Pt::Http::Server server(*_loop, ep);
            RecordService service(_message, _type, _received, _closed, *_loop);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnected);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_received);
            PT_UNIT_ASSERT_EQUALS(_message, "hello");
            PT_UNIT_ASSERT_EQUALS(_type, Pt::Http::WebSocketMessage::Text);
        }

        void onConnected(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.outgoing().setType(Pt::Http::WebSocketMessage::Text);
            socket.outgoing().body() << "hello";
            socket.beginSend();
        }

    protected:
    protected:
        void Accepted()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8012);

            Pt::Http::Server server(*_loop, ep);
            IdleService service(*_loop);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedIdle);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT_EQUALS(service.socketCount(), static_cast<std::size_t>(1));
        }

        void onConnectedIdle(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
        }

    protected:
        void Scope()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8032);

            Pt::Http::Server server(*_loop, ep);
            IdleService service(*_loop);
            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);

            {
                Pt::Http::MapUrl mapUrl("/ws", service);
                server.addServlet(mapUrl);

                socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedIdle);
                socket.beginConnect("/ws");

                _loop->run();

                PT_UNIT_ASSERT_EQUALS(service.socketCount(), static_cast<std::size_t>(1));
                PT_UNIT_ASSERT_EQUALS(service.live(), static_cast<std::size_t>(1));
            }

            PT_UNIT_ASSERT_EQUALS(service.live(), static_cast<std::size_t>(0));
        }

    protected:
        void SessionLoop()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8202);

            Pt::Http::Server server(*_loop, ep);
            IdleService service(*_loop, false);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);
            PT_UNIT_ASSERT( mapUrl.isIdle() );

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            PT_UNIT_ASSERT( ! socket.isOpen() );
            socket.connected() += Pt::slot(*this, &WebSocketTest::onSessionLoopConnected);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT( socket.isOpen() );
            PT_UNIT_ASSERT(service.lastLoop() == _loop);
            PT_UNIT_ASSERT_EQUALS(service.socketCount(), static_cast<std::size_t>(1));
            PT_UNIT_ASSERT( ! mapUrl.isIdle() );

            socket.close();
            PT_UNIT_ASSERT( ! socket.isOpen() );

            mapUrl.detach();
            PT_UNIT_ASSERT( mapUrl.isIdle() );
            PT_UNIT_ASSERT_EQUALS(service.socketCount(), static_cast<std::size_t>(0));
        }

        void onSessionLoopConnected(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            _loop->exit();
        }

        void DetachReleases()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8203);

            Pt::Http::Server server(*_loop, ep);
            IdleService service(*_loop);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedIdle);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT_EQUALS(service.socketCount(), static_cast<std::size_t>(1));
            PT_UNIT_ASSERT( ! mapUrl.isIdle() );

            mapUrl.detach();

            PT_UNIT_ASSERT( mapUrl.isIdle() );
            PT_UNIT_ASSERT_EQUALS(service.socketCount(), static_cast<std::size_t>(0));
            PT_UNIT_ASSERT_EQUALS(service.live(), static_cast<std::size_t>(0));
        }

    protected:
        void PeerClose()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8013);

            Pt::Http::Server server(*_loop, ep);
            RecordService service(_message, _type, _received, _closed, *_loop, 0, 0, false);
            _peerReleased = false;
            service.sessionReleased() += Pt::slot(*this, &WebSocketTest::onPeerCloseReleased);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedClose);
            socket.shutdownReady() += Pt::slot(*this, &WebSocketTest::onPeerCloseShutdownReady);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_closed);
            PT_UNIT_ASSERT(_shutdownReady);
            PT_UNIT_ASSERT_EQUALS(service.live(), static_cast<std::size_t>(0));
            PT_UNIT_ASSERT_EQUALS(service.socketCount(), static_cast<std::size_t>(0));
        }

        void onPeerCloseReleased()
        {
            _peerReleased = true;
            if(_shutdownReady)
                _loop->exit();
        }

        void onPeerCloseShutdownReady(Pt::Http::WebSocket& socket)
        {
            socket.endShutdown();
            socket.close();
            _shutdownReady = true;
            if(_peerReleased)
                _loop->exit();
        }

        void AutoRelease()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8059);

            Pt::Http::Server server(*_loop, ep);
            ReceiveService service;
            service.sessionReleased() += Pt::slot(*this, &WebSocketTest::onAutoReleaseSession);

            {
                Pt::Http::MapUrl mapUrl("/ws", service);
                server.addServlet(mapUrl);

                Pt::Http::Client http(*_loop, ep);
                Pt::Http::WebSocket socket(http);
                socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedClose);
                socket.shutdownReady() += Pt::slot(*this, &WebSocketTest::onAutoReleaseShutdownWait);
                socket.beginConnect("/ws");

                _loop->run();

                PT_UNIT_ASSERT(_shutdownReady);
                PT_UNIT_ASSERT(_closed);
                PT_UNIT_ASSERT_EQUALS(service.socketCount(), static_cast<std::size_t>(0));
            }

            PT_UNIT_ASSERT_EQUALS(service.live(), static_cast<std::size_t>(0));
        }

        void onAutoReleaseShutdownWait(Pt::Http::WebSocket& socket)
        {
            socket.endShutdown();
            socket.close();
            _shutdownReady = true;
            if(_closed)
                _loop->exit();
        }

        void onAutoReleaseSession()
        {
            _closed = true;
            if(_shutdownReady)
                _loop->exit();
        }

        void onAutoReleaseShutdown(Pt::Http::WebSocket& socket)
        {
            socket.endShutdown();
            socket.close();
            _shutdownReady = true;
            _loop->exit();
        }

        void onConnectedClose(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.beginShutdown();
        }

        void onShutdownReady(Pt::Http::WebSocket& socket)
        {
            socket.endShutdown();
            socket.close();
            _shutdownReady = true;
        }

    protected:
        void DataBeforeClose()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8036);

            Pt::Http::Server server(*_loop, ep);
            DeferredCloseService service(_message, _type, _received, _closed, *_loop);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedDataBeforeClose);
            socket.outputReady() += Pt::slot(*this, &WebSocketTest::onDataBeforeCloseOutput);
            socket.shutdownReady() += Pt::slot(*this, &WebSocketTest::onDataBeforeCloseShutdown);
            _deferredCloseService = &service;
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_closed);
            PT_UNIT_ASSERT(_received);
            PT_UNIT_ASSERT_EQUALS(_message, "ignored");
            PT_UNIT_ASSERT_EQUALS(_type, Pt::Http::WebSocketMessage::Text);
            _deferredCloseService = 0;
        }

        void onConnectedDataBeforeClose(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.outgoing().setType(Pt::Http::WebSocketMessage::Text);
            socket.outgoing().body() << "ignored";
            socket.beginSend();
        }

        void onDataBeforeCloseOutput(Pt::Http::WebSocket& socket)
        {
            Pt::Http::WebSocketProgress progress = socket.endSend();
            if( ! progress.finished() )
            {
                socket.beginSend();
                return;
            }

            socket.beginShutdown();
            _deferredCloseService->beginDeferredReceive();
        }

        void onDataBeforeCloseShutdown(Pt::Http::WebSocket& socket)
        {
            socket.endShutdown();
            socket.close();
            _closed = true;
            _loop->exit();
        }

    protected:
        void ClosePartialReceive()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8037);

            Pt::Http::Server server(*_loop, ep);
            PartialCloseService service(_partial, _finished, _closed, *_loop);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedPartialClose);
            socket.outputReady() += Pt::slot(*this, &WebSocketTest::onPartialCloseOutput);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_partial);
            PT_UNIT_ASSERT(! _finished);
            PT_UNIT_ASSERT(_closed);
        }

        void onConnectedPartialClose(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.outgoing().setType(Pt::Http::WebSocketMessage::Text);
            socket.outgoing().body() << std::string(5000, 'a');
            socket.beginSend();
        }

        void onPartialCloseOutput(Pt::Http::WebSocket& socket)
        {
            Pt::Http::WebSocketProgress progress = socket.endSend();
            if( ! progress.finished() )
                socket.beginShutdown();
        }

    protected:
        void Decline()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8014);

            Pt::Http::Server server(*_loop, ep);
            DeclineService service;

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client client(*_loop, ep);
            Pt::Http::WebSocket socket(client);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedProtocolFailed);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_declined);
        }

        void onDeclineConnected(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.peerClosed() += Pt::slot(*this, &WebSocketTest::onDeclineClosed);
            socket.beginReceive();
        }

        void onDeclineClosed(Pt::Http::WebSocket& socket)
        {
            socket.close();
            _declined = true;
            _loop->exit();
        }

    protected:
        void NullSession()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8015);

            Pt::Http::Server server(*_loop, ep);
            NullService service;

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client client(*_loop, ep);
            Pt::Http::WebSocket socket(client);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onDeclineConnected);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_declined);
        }

    protected:
        void ConstructFails()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8016);

            Pt::Http::Server server(*_loop, ep);
            ThrowService service;

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client client(*_loop, ep);
            Pt::Http::WebSocket socket(client);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onDeclineConnected);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_declined);
        }

    protected:
        void Push()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8017);

            Pt::Http::Server server(*_loop, ep);
            PushService service;

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client client(*_loop, ep);
            Pt::Http::WebSocket socket(client);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onPushConnected);
            socket.inputReady() += Pt::slot(*this, &WebSocketTest::onPushInput);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_received);
            PT_UNIT_ASSERT_EQUALS(_message, "feed");
            PT_UNIT_ASSERT_EQUALS(_type, Pt::Http::WebSocketMessage::Text);
        }

        void onPushConnected(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.beginReceive();
        }

        void onPushInput(Pt::Http::WebSocket& socket)
        {
            socket.endReceive();
            _message.assign( std::istreambuf_iterator<char>( socket.incoming().body() ),
                             std::istreambuf_iterator<char>() );
            _type = socket.incoming().type();
            _received = true;
            _loop->exit();
        }

    protected:
        void UnreadIncoming()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8061);

            Pt::Http::Server server(*_loop, ep);
            PushService service;

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client client(*_loop, ep);
            Pt::Http::WebSocket socket(client);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onPushConnected);
            socket.inputReady() += Pt::slot(*this, &WebSocketTest::onUnreadIncomingInput);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_received);
            _message.assign( std::istreambuf_iterator<char>( socket.incoming().body() ),
                             std::istreambuf_iterator<char>() );
            PT_UNIT_ASSERT_EQUALS(_message, "feed");
            PT_UNIT_ASSERT_EQUALS(socket.incoming().type(),
                                  Pt::Http::WebSocketMessage::Text);
        }

        void onUnreadIncomingInput(Pt::Http::WebSocket& socket)
        {
            socket.endReceive();
            _received = true;
            _loop->exit();
        }

    protected:
        void DeferredReceive()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8062);

            Pt::Http::Server server(*_loop, ep);
            TwoFeedService service;

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client client(*_loop, ep);
            Pt::Http::WebSocket socket(client);
            _limitSocket = &socket;
            socket.connected() += Pt::slot(*this, &WebSocketTest::onDeferredReceiveConnected);
            socket.inputReady() += Pt::slot(*this, &WebSocketTest::onDeferredReceiveInput);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_received);
            PT_UNIT_ASSERT(_finished);
            PT_UNIT_ASSERT_EQUALS(_message, "onetwo");
            _limitSocket = 0;
        }

        void onDeferredReceiveConnected(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            _deferTimer.setActive(*_loop);
            _deferTimer.start(100);
        }

        void onDeferredReceiveInput(Pt::Http::WebSocket& socket)
        {
            socket.endReceive();
            _message.append( std::istreambuf_iterator<char>( socket.incoming().body() ),
                             std::istreambuf_iterator<char>() );
            socket.incoming().clear();

            if( ! _received )
            {
                _received = true;
                _deferTimer.start(10);
                return;
            }

            _finished = true;
            _loop->exit();
        }

    protected:
        void UnreadBeforeClose()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8063);

            Pt::Http::Server server(*_loop, ep);
            DataThenCloseService service;

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client client(*_loop, ep);
            Pt::Http::WebSocket socket(client);
            _limitSocket = &socket;
            socket.connected() += Pt::slot(*this, &WebSocketTest::onDeferredReceiveConnected);
            socket.inputReady() += Pt::slot(*this, &WebSocketTest::onUnreadBeforeCloseInput);
            socket.peerClosed() += Pt::slot(*this, &WebSocketTest::onUnreadBeforeCloseClosed);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_received);
            PT_UNIT_ASSERT(_closed);
            PT_UNIT_ASSERT_EQUALS(_message, "hello");
            PT_UNIT_ASSERT_EQUALS(_type, Pt::Http::WebSocketMessage::Text);
            _limitSocket = 0;
        }

        void onUnreadBeforeCloseInput(Pt::Http::WebSocket& socket)
        {
            socket.endReceive();
            _received = true;
            _deferTimer.start(10);
        }

        void onUnreadBeforeCloseClosed(Pt::Http::WebSocket& socket)
        {
            socket.close();
            _closed = true;
            _loop->exit();
        }

    protected:
        void DeferredReceiveClose()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8064);

            Pt::Http::Server server(*_loop, ep);
            TwoFeedThenCloseService service;

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client client(*_loop, ep);
            Pt::Http::WebSocket socket(client);
            _limitSocket = &socket;
            _partial = true;
            socket.connected() += Pt::slot(*this, &WebSocketTest::onDeferredReceiveConnected);
            socket.inputReady() += Pt::slot(*this, &WebSocketTest::onDeferredReceiveCloseInput);
            socket.peerClosed() += Pt::slot(*this, &WebSocketTest::onUnreadBeforeCloseClosed);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_received);
            PT_UNIT_ASSERT(_finished);
            PT_UNIT_ASSERT(_closed);
            PT_UNIT_ASSERT_EQUALS(_copied, "one");
            PT_UNIT_ASSERT_EQUALS(_message, "two");
            _limitSocket = 0;
        }

        void onDeferredReceiveCloseInput(Pt::Http::WebSocket& socket)
        {
            socket.endReceive();

            if( ! _received )
                _received = true;
            else
                _finished = true;

            _deferTimer.start(10);
        }

        void onDeferredWait()
        {
            _deferTimer.stop();

            if( ! _limitSocket )
                return;

            if(_received)
            {
                Pt::Http::WebSocketMessage& incoming = _limitSocket->incoming();
                if( incoming.available() > 0 )
                {
                    std::string body;
                    body.assign( std::istreambuf_iterator<char>( incoming.body() ),
                                 std::istreambuf_iterator<char>() );
                    _type = incoming.type();
                    incoming.clear();

                    if(_partial && _copied.empty())
                        _copied = body;
                    else
                        _message = body;
                }

                if( ! _closed )
                    _limitSocket->beginReceive();

                return;
            }

            _limitSocket->beginReceive();
        }

    protected:
        void Pong()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8039);

            Pt::Http::Server server(*_loop, ep);
            RecordService service(_message, _type, _received, _closed, *_loop);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedPong);
            socket.inputReady() += Pt::slot(*this, &WebSocketTest::onUnexpectedInput);
            socket.pingReady() += Pt::slot(*this, &WebSocketTest::onPingReady);
            socket.pong() += Pt::slot(*this, &WebSocketTest::onPong);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_pong);
            PT_UNIT_ASSERT(_pingReady);
            PT_UNIT_ASSERT(!_inputReady);
            PT_UNIT_ASSERT_EQUALS(_message, std::string("client\0ping", 11));
        }

        void onConnectedPong(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.beginPing("client\0ping", 11);
            socket.beginReceive();
        }

        void onPong(Pt::Http::WebSocket&, const std::string& payload)
        {
            _message = payload;
            _pong = true;
            if(_pingReady)
                _loop->exit();
        }

        void onPingReady(Pt::Http::WebSocket& socket)
        {
            socket.endPing();
            _pingReady = true;
            if(_pong)
                _loop->exit();
        }

        void onUnexpectedInput(Pt::Http::WebSocket&)
        {
            _inputReady = true;
            _loop->exit();
        }

    protected:
        void PingPayload()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8041);

            Pt::Http::Server server(*_loop, ep);
            IdleService service(*_loop, false);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedPingPayload);
            socket.beginConnect("/ws");

            _loop->run();
        }

        void onConnectedPingPayload(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            PT_UNIT_ASSERT_THROW(socket.beginPing(0, 1), std::invalid_argument);
            _loop->exit();
        }

    protected:
        void SessionPong()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8040);

            Pt::Http::Server server(*_loop, ep);
            PongService service(_pong, _pingReady, _inputReady, _message, *_loop);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedSessionPong);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_pong);
            PT_UNIT_ASSERT(_pingReady);
            PT_UNIT_ASSERT(!_inputReady);
            PT_UNIT_ASSERT_EQUALS(_message, "session-ping");
        }

        void onConnectedSessionPong(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.beginReceive();
        }

    protected:
        void SessionShutdown()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8042);

            Pt::Http::Server server(*_loop, ep);
            ShutdownService service(_shutdownReady, _closed, *_loop);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedSessionShutdown);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_shutdownReady);
            PT_UNIT_ASSERT(_closed);
            PT_UNIT_ASSERT_EQUALS(service.socketCount(), static_cast<std::size_t>(0));
        }

        void onConnectedSessionShutdown(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.beginReceive();
        }

    protected:
        void Limit()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8018);

            Pt::Http::Server server(*_loop, ep);
            IdleService service(*_loop, false);
            service.setMaxSockets(1);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client first(*_loop, ep);
            Pt::Http::WebSocket socket(first);

            Pt::Http::Client second(*_loop, ep);
            Pt::Http::WebSocket rejected(second);
            _limitSocket = &rejected;
            _limitClient = &second;

            socket.connected() += Pt::slot(*this, &WebSocketTest::onLimitConnected);
            rejected.connected() += Pt::slot(*this, &WebSocketTest::onLimitRejected);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT_EQUALS(_status, 503u);
            PT_UNIT_ASSERT_EQUALS(service.socketCount(), static_cast<std::size_t>(1));
            _limitSocket = 0;
            _limitClient = 0;
        }

        void onLimitConnected(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            _limitSocket->beginConnect("/ws");
        }

        void onLimitRejected(Pt::Http::WebSocket& socket)
        {
            PT_UNIT_ASSERT_THROW(socket.endConnect(), std::exception);

            if(_limitClient)
                _status = _limitClient->reply().statusCode();

            _loop->exit();
        }

    protected:
        void LimitNullSessionReleases()
        {
            checkLimitReleases<NullService>(8301);
        }

        void LimitConstructFailsReleases()
        {
            checkLimitReleases<ThrowService>(8302);
        }

        // A handshake whose session is declined or fails to construct
        // must give its place back, so the next handshake is accepted.
        template <typename ServiceT>
        void checkLimitReleases(unsigned short port)
        {
            Pt::Net::Endpoint ep("127.0.0.1", port);

            Pt::Http::Server server(*_loop, ep);
            ServiceT service;
            service.setMaxSockets(1);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client first(*_loop, ep);
            Pt::Http::WebSocket socket(first);

            Pt::Http::Client second(*_loop, ep);
            Pt::Http::WebSocket again(second);
            _limitSocket = &again;
            _limitClient = &second;

            socket.connected() += Pt::slot(*this, &WebSocketTest::onSlotFirstConnected);
            again.connected() += Pt::slot(*this, &WebSocketTest::onSlotSecondConnected);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT_EQUALS(_status, 101u);
            _limitSocket = 0;
            _limitClient = 0;
        }

        void onSlotFirstConnected(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.peerClosed() += Pt::slot(*this, &WebSocketTest::onSlotFirstClosed);
            socket.beginReceive();
        }

        void onSlotFirstClosed(Pt::Http::WebSocket& socket)
        {
            socket.close();
            _limitSocket->beginConnect("/ws");
        }

        void onSlotSecondConnected(Pt::Http::WebSocket& socket)
        {
            try
            {
                socket.endConnect();
            }
            catch(const std::exception&)
            {}

            _status = _limitClient->reply().statusCode();
            _loop->exit();
        }

        void HandshakeUnauthorized()
        {
            checkHandshakeDecision(8311, HandshakePolicyService::Unauthorized, 401u);
            PT_UNIT_ASSERT_EQUALS(_copied, "Bearer");
            PT_UNIT_ASSERT(_message.empty());
            PT_UNIT_ASSERT( ! _handshake );
        }

        void HandshakeNotFound()
        {
            checkHandshakeDecision(8312, HandshakePolicyService::NotFound, 404u);
        }

        void HandshakeUnavailable()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8313);
            Pt::Http::Server server(*_loop, ep);
            HandshakePolicyService service(HandshakePolicyService::Unavailable);
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            _limitClient = &http;
            socket.connected() += Pt::slot(*this, &WebSocketTest::onHandshakeDeclined);
            socket.beginConnect("/ws");
            _loop->run();

            PT_UNIT_ASSERT_EQUALS(_status, 503u);
            PT_UNIT_ASSERT_EQUALS(_copied, "120");
            PT_UNIT_ASSERT_EQUALS(_message, "later");
            PT_UNIT_ASSERT_EQUALS(service.asked(), static_cast<std::size_t>(1));
            PT_UNIT_ASSERT_EQUALS(service.socketCount(), static_cast<std::size_t>(0));
            _limitClient = 0;
        }

        void HandshakeUntouched()
        {
            checkHandshakeDecision(8314, HandshakePolicyService::Untouched, 500u);
            PT_UNIT_ASSERT(_copied.empty());
            PT_UNIT_ASSERT(_message.empty());
        }

        void HandshakeSwitching()
        {
            checkHandshakeDecision(8315, HandshakePolicyService::Switching, 500u);
            PT_UNIT_ASSERT(_copied.empty());
            PT_UNIT_ASSERT( ! _handshake );
        }

        void HandshakeCookie()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8316);
            Pt::Http::Server server(*_loop, ep);
            HandshakeHeaderService service(_message, _received, *_loop);
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            _limitClient = &http;
            _limitSocket = &socket;
            socket.connected() += Pt::slot(*this, &WebSocketTest::onHandshakeCookie);
            socket.beginConnect("/ws");
            _loop->run();

            PT_UNIT_ASSERT_EQUALS(_status, 101u);
            PT_UNIT_ASSERT_EQUALS(_copied, "session=1");
            PT_UNIT_ASSERT(_received);
            PT_UNIT_ASSERT_EQUALS(_message, "frame");
            _limitClient = 0;
            _limitSocket = 0;
        }

        void HandshakeFraming()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8317);
            Pt::Http::Server server(*_loop, ep);
            HandshakePolicyService service(HandshakePolicyService::Framed);
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Net::TcpSocket raw(*_loop);
            raw.connected() += Pt::slot(*this, &WebSocketTest::onRawConnected);
            raw.outputReady() += Pt::slot(*this, &WebSocketTest::onRawWritten);
            raw.inputReady() += Pt::slot(*this, &WebSocketTest::onRawInput);
            raw.beginConnect(ep);
            _loop->run();

            PT_UNIT_ASSERT(_received);
            const std::string::size_type headerEnd = _message.find("\r\n\r\n");
            PT_UNIT_ASSERT(headerEnd != std::string::npos);
            const std::string header = _message.substr(0, headerEnd);
            PT_UNIT_ASSERT_EQUALS(countHeader(header, "Content-Length"), static_cast<std::size_t>(1));
            PT_UNIT_ASSERT_EQUALS(countHeader(header, "Transfer-Encoding"), static_cast<std::size_t>(0));
            PT_UNIT_ASSERT(header.find("Content-Length: 2\r\n") != std::string::npos);
            PT_UNIT_ASSERT_EQUALS(_message.substr(headerEnd + 4), "no");
        }

        void HandshakeLimitSkips()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8318);
            Pt::Http::Server server(*_loop, ep);
            HandshakePolicyService service(HandshakePolicyService::Accept);
            service.setMaxSockets(1);
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client first(*_loop, ep);
            Pt::Http::WebSocket held(first);
            Pt::Http::Client second(*_loop, ep);
            Pt::Http::WebSocket rejected(second);
            _limitClient = &second;
            service.follow(rejected);
            held.connected() += Pt::slot(*this, &WebSocketTest::onConnectedIdle);
            rejected.connected() += Pt::slot(*this, &WebSocketTest::onHandshakeDeclined);
            held.beginConnect("/ws");
            _loop->run();

            PT_UNIT_ASSERT_EQUALS(_status, 503u);
            PT_UNIT_ASSERT_EQUALS(service.asked(), static_cast<std::size_t>(1));
            PT_UNIT_ASSERT_EQUALS(service.socketCount(), static_cast<std::size_t>(1));
            _limitClient = 0;
        }

        void HandshakeThrows()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8319);
            Pt::Http::Server server(*_loop, ep);
            HandshakePolicyService service(HandshakePolicyService::Throw);
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.beginConnect("/ws");
            PT_UNIT_ASSERT_THROW(_loop->run(), std::runtime_error);

            PT_UNIT_ASSERT_EQUALS(service.asked(), static_cast<std::size_t>(1));
            PT_UNIT_ASSERT_EQUALS(service.socketCount(), static_cast<std::size_t>(0));
        }

        void checkHandshakeDecision(unsigned short port,
                                    HandshakePolicyService::Decision decision,
                                    unsigned status)
        {
            Pt::Net::Endpoint ep("127.0.0.1", port);
            Pt::Http::Server server(*_loop, ep);
            HandshakePolicyService service(decision);
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            _limitClient = &http;
            socket.connected() += Pt::slot(*this, &WebSocketTest::onHandshakeDeclined);
            socket.beginConnect("/ws");
            _loop->run();

            PT_UNIT_ASSERT_EQUALS(_status, status);
            PT_UNIT_ASSERT_EQUALS(service.socketCount(), static_cast<std::size_t>(0));
            PT_UNIT_ASSERT_EQUALS(service.asked(), static_cast<std::size_t>(1));
            socket.outgoing().setType(Pt::Http::WebSocketMessage::Text);
            socket.outgoing().body() << "not sent";
            PT_UNIT_ASSERT_THROW(socket.beginSend(), std::logic_error);
            PT_UNIT_ASSERT_THROW(socket.beginReceive(), std::logic_error);
            _limitClient = 0;
        }

        void onHandshakeDeclined(Pt::Http::WebSocket& socket)
        {
            PT_UNIT_ASSERT_THROW(socket.endConnect(), Pt::Http::HttpError);
            if( ! _limitClient )
                return;

            Pt::Http::Reply& reply = _limitClient->reply();
            _status = reply.statusCode();
            const char* authenticate = reply.header().get("WWW-Authenticate");
            const char* retryAfter = reply.header().get("Retry-After");
            const char* accept = reply.header().get("Sec-WebSocket-Accept");
            if(authenticate)
                _copied = authenticate;
            else if(retryAfter)
                _copied = retryAfter;

            _handshake = accept != 0
                      || reply.header().contains("Connection", "upgrade");
            _message.assign( std::istreambuf_iterator<char>( reply.body() ),
                             std::istreambuf_iterator<char>() );
            _loop->exit();
        }

        void onHandshakeThrown(Pt::Http::WebSocket& socket)
        {
            PT_UNIT_ASSERT_THROW(socket.endConnect(), std::exception);
            if(_limitClient)
                PT_UNIT_ASSERT(_limitClient->reply().statusCode() != 404u);

            _declined = true;
            _loop->exit();
        }

        void onHandshakeCookie(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            _status = _limitClient->reply().statusCode();
            const char* cookie = _limitClient->reply().header().get("Set-Cookie");
            if(cookie)
                _copied = cookie;

            _message.clear();
            socket.inputReady() += Pt::slot(*this, &WebSocketTest::onHandshakeFrame);
            socket.outputReady() += Pt::slot(*this, &WebSocketTest::onHandshakeFrameSent);
            socket.outgoing().setType(Pt::Http::WebSocketMessage::Text);
            socket.outgoing().body() << "frame";
            socket.beginSend();
        }

        void onHandshakeFrameSent(Pt::Http::WebSocket& socket)
        {
            socket.endSend();
        }

        void onHandshakeFrame(Pt::Http::WebSocket& socket)
        {
            socket.endReceive();
            _message.assign( std::istreambuf_iterator<char>( socket.incoming().body() ),
                             std::istreambuf_iterator<char>() );
            _received = true;
            _loop->exit();
        }

        void onHandshakeAccepted(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            _received = true;
            _loop->exit();
        }

        void onRawConnected(Pt::Net::TcpSocket& socket)
        {
            socket.endConnect();
            const char request[] =
                "GET /ws HTTP/1.1\r\n"
                "Host: 127.0.0.1\r\n"
                "Connection: Upgrade\r\n"
                "Upgrade: websocket\r\n"
                "Sec-WebSocket-Version: 13\r\n"
                "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
                "\r\n";
            socket.beginWrite(request, sizeof(request) - 1);
        }

        void onRawWritten(Pt::System::IODevice& device)
        {
            device.endWrite();
            device.beginRead(_raw, sizeof(_raw));
        }

        void onRawInput(Pt::System::IODevice& device)
        {
            const std::size_t n = device.endRead();
            _message.append(_raw, n);
            if( _message.find("\r\n\r\n") == std::string::npos
                || _message.size() < _message.find("\r\n\r\n") + 6 )
            {
                device.beginRead(_raw, sizeof(_raw));
                return;
            }

            _received = true;
            _loop->exit();
        }

        static std::size_t countHeader(const std::string& header, const char* name)
        {
            const std::string field = std::string(name) + ":";
            std::size_t count = 0;
            std::string::size_type at = 0;
            while( (at = header.find(field, at)) != std::string::npos )
            {
                ++count;
                at += field.size();
            }
            return count;
        }

        // An invalid handshake is declined before it takes a place from the limit.
        void LimitInvalidHandshake()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8303);

            Pt::Http::Server server(*_loop, ep);
            IdleService service(*_loop, false);
            service.setMaxSockets(1);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client first(*_loop, ep);
            Pt::Http::WebSocket socket(first);

            Pt::Http::Client invalid(*_loop, ep);
            HandshakeObserver observer(*_loop);
            invalid.replyReceived() += Pt::slot(observer, &HandshakeObserver::onReply);
            invalid.request().setUrl("/ws");
            invalid.request().header().setUpgrade();
            invalid.request().header().set("Upgrade", "websocket");
            invalid.request().header().set("Sec-WebSocket-Version", "13");
            _limitClient = &invalid;

            socket.connected() += Pt::slot(*this, &WebSocketTest::onInvalidFirstConnected);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT_EQUALS(observer.count(), static_cast<std::size_t>(1));
            PT_UNIT_ASSERT_EQUALS(invalid.reply().statusCode(), 400u);
            PT_UNIT_ASSERT_EQUALS(service.socketCount(), static_cast<std::size_t>(1));
            _limitClient = 0;
        }

        void onInvalidFirstConnected(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            _limitClient->beginReceive();
        }

    protected:
        void Binary()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8019);

            Pt::Http::Server server(*_loop, ep);
            RecordService service(_message, _type, _received, _closed, *_loop);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedBinary);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_received);
            PT_UNIT_ASSERT_EQUALS(_message, std::string("\x00\x01\x02", 3));
            PT_UNIT_ASSERT_EQUALS(_type, Pt::Http::WebSocketMessage::Binary);
        }

        void onConnectedBinary(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.outgoing().setType(Pt::Http::WebSocketMessage::Binary);
            socket.outgoing().body().write("\x00\x01\x02", 3);
            socket.beginSend();
        }

    protected:
        void Empty()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8020);

            Pt::Http::Server server(*_loop, ep);
            CollectService service(_message, _type, _received, *_loop);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedEmpty);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_received);
            PT_UNIT_ASSERT(_message.empty());
            PT_UNIT_ASSERT_EQUALS(_type, Pt::Http::WebSocketMessage::Text);
        }

        void onConnectedEmpty(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.outgoing().setType(Pt::Http::WebSocketMessage::Text);
            socket.beginSend();
        }

    protected:
        void Large()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8021);

            Pt::Http::Server server(*_loop, ep);
            CollectService service(_message, _type, _received, *_loop);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            _limitSocket = &socket;
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedLarge);
            socket.outputReady() += Pt::slot(*this, &WebSocketTest::onLargeOutput);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_received);
            PT_UNIT_ASSERT_EQUALS(_message.size(), static_cast<std::size_t>(5000));
            PT_UNIT_ASSERT_EQUALS(_type, Pt::Http::WebSocketMessage::Text);
            _limitSocket = 0;
        }

        void onConnectedLarge(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.outgoing().setType(Pt::Http::WebSocketMessage::Text);
            socket.outgoing().body() << std::string(5000, 'a');
            socket.beginSend();
        }

        void onLargeOutput(Pt::Http::WebSocket& socket)
        {
            Pt::Http::WebSocketProgress progress = socket.endSend();
            if( ! _sendOpened )
            {
                PT_UNIT_ASSERT(progress.header());
                PT_UNIT_ASSERT( ! progress.continuation() );
                _sendOpened = true;
            }
            else
            {
                PT_UNIT_ASSERT(progress.continuation());
                PT_UNIT_ASSERT( ! progress.header() );
            }
            if( ! progress.finished() )
                socket.beginSend();
        }

    protected:
        void CloseHandshake()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8022);

            Pt::Http::Server server(*_loop, ep);
            RecordService service(_message, _type, _received, _closed, *_loop);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedCloseCode);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_closed);
        }

        void onConnectedCloseCode(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.beginShutdown(1000, "bye");
        }

    protected:
        void CloseHandshakePeerCode()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8130);

            Pt::Http::Server server(*_loop, ep);
            PeerCloseService service(1001, "going away");

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedPeerCode);
            socket.shutdownReady() += Pt::slot(*this, &WebSocketTest::onPeerCodeShutdownReady);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_shutdownReady);
            PT_UNIT_ASSERT_EQUALS(_status, 1001u);
            PT_UNIT_ASSERT_EQUALS(_message, std::string("going away"));
        }

        void onConnectedPeerCode(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.beginShutdown(1000, "done");
            PT_UNIT_ASSERT_EQUALS(socket.closeCode(), 0u);
            PT_UNIT_ASSERT(socket.closeReason().empty());
        }

        void onPeerCodeShutdownReady(Pt::Http::WebSocket& socket)
        {
            socket.endShutdown();
            _status = socket.closeCode();
            _message = socket.closeReason();
            socket.close();
            _shutdownReady = true;
            _loop->exit();
        }

    protected:
        void Close()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8031);

            Pt::Http::Server server(*_loop, ep);
            IdleService service(*_loop, false);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedAbort);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(!_declined);
        }

        void onConnectedAbort(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.close();
            PT_UNIT_ASSERT_EQUALS(socket.closeCode(), 1006u);
            PT_UNIT_ASSERT(socket.closeReason().empty());
            PT_UNIT_ASSERT_THROW(socket.beginSend(), std::logic_error);
            PT_UNIT_ASSERT_THROW(socket.beginReceive(), std::logic_error);
            PT_UNIT_ASSERT_THROW(socket.beginPing(), std::logic_error);
            PT_UNIT_ASSERT_THROW(socket.beginShutdown(), std::logic_error);
            socket.close();
            _loop->exit();
        }

    protected:
        void CloseReceive()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8032);

            Pt::Http::Server server(*_loop, ep);
            IdleService service(*_loop, false);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedCloseReceive);
            socket.beginConnect("/ws");

            _loop->run();
        }

        void onConnectedCloseReceive(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.beginReceive();
            socket.close();
            PT_UNIT_ASSERT_THROW(socket.beginReceive(), std::logic_error);
            PT_UNIT_ASSERT_EQUALS(socket.closeCode(), 1006u);
            _loop->exit();
        }

    protected:
        void CloseFromReceive()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8065);

            Pt::Http::Server server(*_loop, ep);
            CloseFromReceiveService service(*_loop);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnected);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT_EQUALS(service.live(), static_cast<std::size_t>(0));
            PT_UNIT_ASSERT_EQUALS(service.socketCount(), static_cast<std::size_t>(0));
        }

        void DestroyFromReceive()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8066);

            Pt::Http::Server server(*_loop, ep);
            PushService service;

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket* socket = new Pt::Http::WebSocket(http);
            DestroyOnReceive destroy(socket, *_loop, _received);
            socket->connected() += Pt::slot(destroy, &DestroyOnReceive::onConnected);
            socket->inputReady() += Pt::slot(destroy, &DestroyOnReceive::onInputReady);
            socket->beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_received);
            PT_UNIT_ASSERT(socket == 0);
        }

        void CloseFromPong()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8067);

            Pt::Http::Server server(*_loop, ep);
            CloseFromPongService service(*_loop);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedSessionPong);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT_EQUALS(service.live(), static_cast<std::size_t>(0));
            PT_UNIT_ASSERT_EQUALS(service.socketCount(), static_cast<std::size_t>(0));
        }

        void CloseFromShutdown()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8110);

            Pt::Http::Server server(*_loop, ep);
            CloseFromShutdownService service(*_loop);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedSessionShutdown);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT_EQUALS(service.live(), static_cast<std::size_t>(0));
            PT_UNIT_ASSERT_EQUALS(service.socketCount(), static_cast<std::size_t>(0));
        }

        void CloseFromClosed()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8111);

            Pt::Http::Server server(*_loop, ep);
            CloseFromClosedService service(*_loop);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedClose);
            socket.shutdownReady() += Pt::slot(*this, &WebSocketTest::onShutdownReady);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT_EQUALS(service.live(), static_cast<std::size_t>(0));
            PT_UNIT_ASSERT_EQUALS(service.socketCount(), static_cast<std::size_t>(0));
        }

        void CloseTwice()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8112);

            Pt::Http::Server server(*_loop, ep);
            CloseTwiceService service(*_loop);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnected);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT_EQUALS(service.live(), static_cast<std::size_t>(0));
            PT_UNIT_ASSERT_EQUALS(service.socketCount(), static_cast<std::size_t>(0));
        }

    protected:
        void CloseDestructor()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8033);

            Pt::Http::Server server(*_loop, ep);
            IdleService service(*_loop, false);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            {
                Pt::Http::WebSocket socket(http);
                socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedCloseDtor);
                socket.beginConnect("/ws");
                _loop->run();
            }

            PT_UNIT_ASSERT(!_declined);
        }

        void onConnectedCloseDtor(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            _loop->exit();
        }

    protected:
        void CloseNoFrame()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8034);

            Pt::Http::Server server(*_loop, ep);
            RecordService service(_message, _type, _received, _closed, *_loop, &_status);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedCloseNoFrame);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_closed);
            PT_UNIT_ASSERT_EQUALS(_status, 1006u);
            PT_UNIT_ASSERT_EQUALS(socket.closeCode(), 1006u);
        }

        void onConnectedCloseNoFrame(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.close();
        }

    protected:
        void BeginTwice()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8023);

            Pt::Http::Server server(*_loop, ep);
            IdleService service(*_loop, false);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedBeginTwice);
            socket.beginConnect("/ws");

            _loop->run();
        }

        void onConnectedBeginTwice(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.beginReceive();
            PT_UNIT_ASSERT_THROW(socket.beginReceive(), std::logic_error);
            socket.beginShutdown();
            PT_UNIT_ASSERT_THROW(socket.beginShutdown(), std::logic_error);
            _loop->exit();
        }

    protected:
        void EndBeforeReady()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8038);

            Pt::Http::Server server(*_loop, ep);
            IdleService service(*_loop, false);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedEndBeforeReady);
            socket.beginConnect("/ws");

            _loop->run();
        }

        void onConnectedEndBeforeReady(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.outgoing().setType(Pt::Http::WebSocketMessage::Text);
            socket.outgoing().body() << "pending";
            socket.beginSend();
            socket.beginReceive();
            PT_UNIT_ASSERT_THROW(socket.endSend(), std::logic_error);
            PT_UNIT_ASSERT_THROW(socket.endReceive(), std::logic_error);
            _loop->exit();
        }

    protected:
        void CloseCodes()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8024);

            Pt::Http::Server server(*_loop, ep);
            IdleService service(*_loop, false);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedCloseCodes);
            socket.beginConnect("/ws");

            _loop->run();
        }

        void onConnectedCloseCodes(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.outgoing().setType(Pt::Http::WebSocketMessage::Text);
            socket.outgoing().body() << "x";
            socket.beginSend();
            PT_UNIT_ASSERT_THROW(socket.beginSend(), std::logic_error);
            PT_UNIT_ASSERT_THROW(socket.beginShutdown(1005), std::invalid_argument);
            PT_UNIT_ASSERT_THROW(socket.beginShutdown(1006), std::invalid_argument);
            PT_UNIT_ASSERT_THROW(socket.beginShutdown(1015), std::invalid_argument);
            PT_UNIT_ASSERT_THROW(socket.beginShutdown(0), std::invalid_argument);
            PT_UNIT_ASSERT_THROW(socket.beginShutdown(999), std::invalid_argument);
            PT_UNIT_ASSERT_THROW(socket.beginShutdown(1004), std::invalid_argument);
            PT_UNIT_ASSERT_THROW(socket.beginShutdown(1016), std::invalid_argument);
            PT_UNIT_ASSERT_THROW(socket.beginShutdown(2999), std::invalid_argument);
            PT_UNIT_ASSERT_THROW(socket.beginShutdown(5000), std::invalid_argument);
            socket.beginShutdown(4999);
            PT_UNIT_ASSERT_EQUALS(socket.closeCode(), 0u);
            PT_UNIT_ASSERT_THROW(socket.beginShutdown(), std::logic_error);
            socket.beginReceive();
            _loop->exit();
        }

    protected:
        void Protocol()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8026);

            Pt::Http::Server server(*_loop, ep);
            ProtocolService service(_message, _offered, _copied, _handshake, _upgraded, *_loop);
            service.addProtocol("superchat");
            service.addProtocol("chat");

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.addProtocol("chat");
            socket.addProtocol("superchat");
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedProtocol);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT_EQUALS(socket.protocol(), "chat");
            PT_UNIT_ASSERT_EQUALS(_message, "chat");
            PT_UNIT_ASSERT_EQUALS(_offered, "chat, superchat");
            PT_UNIT_ASSERT_EQUALS(service.opened(), static_cast<std::size_t>(1));
        }

        void onConnectedProtocol(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            _handshake = true;
            if(_upgraded)
                _loop->exit();
        }

    protected:
        void ProtocolNone()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8027);

            Pt::Http::Server server(*_loop, ep);
            ProtocolService service(_message, _offered, _copied, _handshake, _upgraded, *_loop);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.addProtocol("chat");
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedProtocol);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(socket.protocol().empty());
            PT_UNIT_ASSERT(_message.empty());
            PT_UNIT_ASSERT_EQUALS(service.opened(), static_cast<std::size_t>(1));
        }

    protected:
        void ProtocolRequired()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8028);

            Pt::Http::Server server(*_loop, ep);
            ProtocolService service(_message, _offered, _copied, _handshake, _upgraded, *_loop);
            service.addProtocol("chat");

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedProtocolFailed);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_declined);
            PT_UNIT_ASSERT_EQUALS(service.opened(), static_cast<std::size_t>(0));
        }

    protected:
        void ProtocolRejected()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8029);

            Pt::Http::Server server(*_loop, ep);
            ProtocolService service(_message, _offered, _copied, _handshake, _upgraded, *_loop);
            service.addProtocol("chat");

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.addProtocol("other");
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedProtocolFailed);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_declined);
            PT_UNIT_ASSERT_EQUALS(service.opened(), static_cast<std::size_t>(0));
        }

        void onConnectedProtocolFailed(Pt::Http::WebSocket& socket)
        {
            PT_UNIT_ASSERT_THROW(socket.endConnect(), Pt::Http::HttpError);
            _declined = true;
            _loop->exit();
        }

    protected:
        void AcceptMissing()
        {
            checkAcceptFailure(0, false);
        }

        void AcceptEmpty()
        {
            checkAcceptFailure("", false);
        }

        void AcceptWrong()
        {
            checkAcceptFailure("s3pPLMBiTxaQ9kYGzzhZRbK+xOo=", false);
        }

        void HandshakeStatus()
        {
            checkAcceptFailure("s3pPLMBiTxaQ9kYGzzhZRbK+xOo=", true);
        }

        void checkAcceptFailure(const char* accept, bool wrongStatus)
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8181);
            Pt::Http::Server server(*_loop, ep);
            DeclineService service;
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            if(accept)
                socket.header().set("X-Test-Accept", accept);
            if(wrongStatus)
                socket.header().set("X-Test-Status", "200");

            HandshakeObserver observer(*_loop);
            socket.connected() += Pt::slot(observer, &HandshakeObserver::onConnected);
            socket.beginConnect("/ws");
            _loop->run();

            PT_UNIT_ASSERT_EQUALS(observer.count(), static_cast<std::size_t>(1));
            PT_UNIT_ASSERT_THROW(socket.endConnect(), Pt::Http::HttpError);
            PT_UNIT_ASSERT_THROW(socket.endConnect(), Pt::Http::HttpError);
            socket.outgoing().setType(Pt::Http::WebSocketMessage::Text);
            socket.outgoing().body() << "not sent";
            PT_UNIT_ASSERT_THROW(socket.beginSend(), std::logic_error);
            PT_UNIT_ASSERT_THROW(socket.beginReceive(), std::logic_error);
        }

        void SecureState()
        {
#ifdef PT_HTTP_WITH_SSL
            Pt::Ssl::Context context;
#endif
            Pt::Http::Client http;
            const Pt::Http::Client& constHttp = http;
            PT_UNIT_ASSERT( ! constHttp.isSecure() );
#ifdef PT_HTTP_WITH_SSL
            http.setSecure(context);
            PT_UNIT_ASSERT( constHttp.isSecure() );
#endif
        }

        void ConnectWssPlain()
        {
            Pt::Http::Client http;
            Pt::Http::WebSocket socket(http);
            const char* urls[] = { "wss://host/chat", "WSS://host/chat" };
            for(const char* url : urls)
            {
                try
                {
                    socket.beginConnect(url);
                    PT_UNIT_FAIL("Expected a WebSocket URL scheme mismatch");
                }
                catch(const std::invalid_argument&)
                {
                    PT_UNIT_FAIL("Expected a TLS mismatch, not an invalid scheme");
                }
                catch(const std::logic_error& error)
                {
                    PT_UNIT_ASSERT_EQUALS(std::string(error.what()),
                        "Invalid WebSocket scheme");
                }
            }
        }

#ifdef PT_HTTP_WITH_SSL
        void ConnectWsSecure()
        {
            Pt::Ssl::Context context;
            Pt::Http::Client http;
            http.setSecure(context);
            Pt::Http::WebSocket socket(http);
            const char* urls[] = { "ws://host/chat", "Ws://host/chat" };
            for(const char* url : urls)
            {
                try
                {
                    socket.beginConnect(url);
                    PT_UNIT_FAIL("Expected a WebSocket URL scheme mismatch");
                }
                catch(const std::invalid_argument&)
                {
                    PT_UNIT_FAIL("Expected a TLS mismatch, not an invalid scheme");
                }
                catch(const std::logic_error& error)
                {
                    PT_UNIT_ASSERT_EQUALS(std::string(error.what()),
                        "Invalid WebSocket scheme");
                }
            }
        }
#endif

        void ConnectInvalidScheme()
        {
            Pt::Http::Client http;
            Pt::Http::WebSocket socket(http);
            const char* urls[] =
            {
                "http://host/chat", "https://host/chat", "ftp://host/chat"
            };
            for(const char* url : urls)
            {
                PT_UNIT_ASSERT_THROW(socket.beginConnect(url), std::invalid_argument);
            }
        }

        void ConnectMissingScheme()
        {
            Pt::Http::Client http;
            Pt::Http::WebSocket socket(http);
            const char* urls[] =
            {
                "chat", "host/chat", "://host/chat", "chat?next=ws://host", "chat/path:tail"
            };
            for(const char* url : urls)
            {
                PT_UNIT_ASSERT_THROW(socket.beginConnect(url), Pt::System::InvalidUri);
            }
        }

        void ConnectSchemeRetry()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8332);
            Pt::Http::Server server(*_loop, ep);
            ProtocolService service(_message, _offered, _copied, _handshake, _upgraded, *_loop);
            Pt::Http::MapUrl mapUrl("/chat", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            HandshakeObserver observer(*_loop);
            socket.connected() += Pt::slot(observer, &HandshakeObserver::onConnected);

            Pt::Http::Request& request = http.request();
            request.setMethod("POST");
            request.setUrl("/original");
            request.setQParams("old=query");
            request.body() << "old body";
            const std::size_t pending = request.pending();
            request.header().set("Authorization", "Bearer test");
            request.header().set("Origin", "https://original.test");
            request.header().set("Sec-WebSocket-Key", "old-key");

            PT_UNIT_ASSERT_THROW(socket.beginConnect("wss://host/chat", "https://new.test"),
                                 std::logic_error);
            PT_UNIT_ASSERT_THROW(socket.beginConnect("http://host/chat"), std::invalid_argument);
            PT_UNIT_ASSERT_THROW(socket.beginConnect("ftp://host/chat"), std::invalid_argument);
            PT_UNIT_ASSERT_THROW(socket.beginConnect("host/chat"), Pt::System::InvalidUri);
            PT_UNIT_ASSERT_EQUALS(request.method(), "POST");
            PT_UNIT_ASSERT_EQUALS(request.url(), "/original");
            PT_UNIT_ASSERT_EQUALS(request.qparams(), "old=query");
            PT_UNIT_ASSERT_EQUALS(request.pending(), pending);
            PT_UNIT_ASSERT(request.header().isSet("Authorization", "Bearer test"));
            PT_UNIT_ASSERT(request.header().isSet("Origin", "https://original.test"));
            PT_UNIT_ASSERT(request.header().isSet("Sec-WebSocket-Key", "old-key"));
            PT_UNIT_ASSERT( ! request.header().has("Upgrade") );
            PT_UNIT_ASSERT_EQUALS(observer.count(), static_cast<std::size_t>(0));

            socket.beginConnect("ws://host/chat?x=1");
            _loop->run();

            PT_UNIT_ASSERT_EQUALS(observer.count(), static_cast<std::size_t>(1));
            socket.endConnect();
        }

        void ConnectUrl()
        {
            struct UrlCase
            {
                const char* url;
                const char* path;
            };
            const UrlCase cases[] =
            {
                { "", "/" },
                { "/chat", "/chat" },
                { "/chat?x=1", "/chat?x=1" },
                { "ws://host", "/" },
                { "ws://host/chat?x=1", "/chat?x=1" },
                { "Ws://host/chat?x=1", "/chat?x=1" }
            };
            const std::size_t total = sizeof(cases) / sizeof(cases[0]);

            struct Observer : public Pt::Connectable
            {
                Pt::System::EventLoop* loop;
                Pt::Http::Client* http;
                const UrlCase* cases;
                std::size_t total;
                std::size_t index;

                void begin(Pt::Http::WebSocket& ws)
                {
                    http->request().setQParams("old=query");
                    ws.beginConnect(cases[index].url);
                    PT_UNIT_ASSERT_EQUALS(http->request().url(), cases[index].path);
                    PT_UNIT_ASSERT(http->request().qparams().empty());
                }

                void onConnected(Pt::Http::WebSocket& ws)
                {
                    ws.endConnect();
                    ++index;

                    if(index < total)
                    {
                        ws.close();
                        begin(ws);
                        return;
                    }

                    loop->exit();
                }
            };

            Pt::Net::Endpoint ep("127.0.0.1", 8333);
            Pt::Http::Server server(*_loop, ep);
            ProtocolService service(_message, _offered, _copied, _handshake, _upgraded, *_loop);
            Pt::Http::MapUrl rootUrl("/", service);
            Pt::Http::MapUrl chatUrl("/chat", service);
            server.addServlet(rootUrl);
            server.addServlet(chatUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            Observer observer;
            observer.loop = _loop;
            observer.http = &http;
            observer.cases = cases;
            observer.total = total;
            observer.index = 0;

            socket.connected() += Pt::slot(observer, &Observer::onConnected);
            observer.begin(socket);

            _loop->run();

            PT_UNIT_ASSERT_EQUALS(observer.index, total);
        }

        void ConnectMalformedUrl()
        {
            Pt::Http::Client http;
            Pt::Http::WebSocket socket(http);
            const char* urls[] =
            {
                "ws:/host/chat", "ws://host:invalid/chat", "ws://host/%GG"
            };
            for(const char* url : urls)
            {
                PT_UNIT_ASSERT_THROW(socket.beginConnect(url), Pt::System::InvalidUri);
            }
        }

        void HandshakeHeaders()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8180);
            Pt::Http::Server server(*_loop, ep);
            AcceptService service(_message, _offered, _copied, _handshake, _upgraded, *_loop);
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            const Pt::Http::WebSocket& constSocket = socket;
            PT_UNIT_ASSERT(&socket.header() == &http.request().header());
            PT_UNIT_ASSERT(&constSocket.header() == &http.request().header());

            Pt::Http::Request& request = http.request();
            request.setMethod("POST");
            request.setQParams("old=query");
            request.body() << "old body";
            request.body().setstate(std::ios::failbit);
            socket.header().set("Authorization", "Bearer test");
            socket.header().set("Cookie", "session=test");
            socket.header().add("X-Custom", "first");
            socket.header().add("X-Custom", "second");
            socket.header().set("Origin", "https://header.test");
            socket.header().set("Sec-WebSocket-Version", "12");
            socket.header().set("Sec-WebSocket-Key", "old-key");
            socket.header().set("Sec-WebSocket-Protocol", "unoffered");
            socket.header().set("Content-Length", "8");
            socket.header().set("Transfer-Encoding", "chunked");
            socket.header().set("Trailer", "X-Trailer");
            socket.addProtocol("chat");
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedProtocol);
            socket.beginConnect("/ws");

            PT_UNIT_ASSERT_EQUALS(request.method(), "GET");
            PT_UNIT_ASSERT(request.qparams().empty());
            PT_UNIT_ASSERT_EQUALS(request.pending(), static_cast<std::size_t>(0));
            PT_UNIT_ASSERT(request.body().good());
            PT_UNIT_ASSERT(socket.header().isSet("Authorization", "Bearer test"));
            PT_UNIT_ASSERT(socket.header().isSet("Cookie", "session=test"));
            PT_UNIT_ASSERT(socket.header().isSet("Sec-WebSocket-Version", "13"));
            PT_UNIT_ASSERT( ! socket.header().isSet("Sec-WebSocket-Key", "old-key") );
            PT_UNIT_ASSERT(socket.header().isSet("Sec-WebSocket-Protocol", "chat"));
            PT_UNIT_ASSERT( ! socket.header().has("Trailer") );

            std::size_t customFields = 0;
            for(Pt::Http::MessageHeader::FieldIterator field = socket.header().begin();
                field != socket.header().end(); ++field)
            {
                if(std::string(field->name()) == "X-Custom")
                {
                    const std::string expected = customFields == 0 ? "first" : "second";
                    PT_UNIT_ASSERT_EQUALS(std::string(field->value()), expected);
                    ++customFields;
                }
            }
            PT_UNIT_ASSERT_EQUALS(customFields, static_cast<std::size_t>(2));

            _loop->run();

            PT_UNIT_ASSERT(_handshake);
            PT_UNIT_ASSERT(_upgraded);
            socket.endConnect();
            PT_UNIT_ASSERT_EQUALS(_copied, "https://header.test");
            PT_UNIT_ASSERT_EQUALS(_offered, "chat");
        }

        void HandshakeKey()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8190);
            Pt::Http::Server server(*_loop, ep);
            ProtocolService service(_message, _offered, _copied, _handshake, _upgraded, *_loop);
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http1(*_loop, ep);
            Pt::Http::WebSocket socket1(http1);
            socket1.beginConnect("/ws");

            const char* field1 = socket1.header().get("Sec-WebSocket-Key");
            PT_UNIT_ASSERT(field1 != 0);
            const std::string key1(field1);
            PT_UNIT_ASSERT(isHandshakeNonce(key1));

            Pt::Http::Client http2(*_loop, ep);
            Pt::Http::WebSocket socket2(http2);
            socket2.beginConnect("/ws");

            const char* field2 = socket2.header().get("Sec-WebSocket-Key");
            PT_UNIT_ASSERT(field2 != 0);
            const std::string key2(field2);
            PT_UNIT_ASSERT(isHandshakeNonce(key2));
            PT_UNIT_ASSERT(key1 != key2);
        }

        static bool isHandshakeNonce(const std::string& key)
        {
            if(key.size() != 24)
                return false;

            std::istringstream in(key);
            Pt::BasicTextIStream<char, char> decoder(in, new Pt::Base64Codec());
            char decoded[17];
            decoder.read(decoded, 17);
            return decoder.gcount() == 16;
        }

        void ProtocolHeader()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8030);

            Pt::Http::Server server(*_loop, ep);
            ProtocolService service(_message, _offered, _copied, _handshake, _upgraded, *_loop);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedProtocol);
            socket.header().set("Origin", "https://header.test");
            socket.beginConnect("/ws", "https://example.test");

            _loop->run();

            PT_UNIT_ASSERT_EQUALS(_copied, "https://example.test");
            PT_UNIT_ASSERT_EQUALS(service.opened(), static_cast<std::size_t>(1));
        }

    protected:
        void EndAfterClosed()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8035);

            Pt::Http::Server server(*_loop, ep);
            CloseNowService service;

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedEndAfterClosed);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_closed);
            PT_UNIT_ASSERT_EQUALS(service.socketCount(), static_cast<std::size_t>(0));
        }

        void onConnectedEndAfterClosed(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.peerClosed() += Pt::slot(*this, &WebSocketTest::onClientEndAfterClosed);
            socket.beginReceive();
        }

        void onClientEndAfterClosed(Pt::Http::WebSocket& socket)
        {
            PT_UNIT_ASSERT_THROW(socket.endSend(), std::logic_error);
            PT_UNIT_ASSERT_THROW(socket.endReceive(), std::logic_error);
            PT_UNIT_ASSERT_THROW(socket.beginReceive(), std::logic_error);
            socket.close();
            _closed = true;
            _loop->exit();
        }

    protected:
        void AcceptCase()
        {
            checkAcceptVariant("case", false);
        }

        void AcceptWhitespace()
        {
            checkAcceptVariant("ows", true);
        }

        void AcceptList()
        {
            checkAcceptVariant("list", false);
        }

        void checkAcceptVariant(const char* mode, bool success)
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8182);
            Pt::Http::Server server(*_loop, ep);
            AcceptService service(_message, _offered, _copied, _handshake, _upgraded, *_loop);
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.header().set("X-Test-Reply", mode);
            HandshakeObserver observer(*_loop);
            socket.connected() += Pt::slot(observer, &HandshakeObserver::onConnected);
            socket.beginConnect("/ws");
            _loop->run();

            PT_UNIT_ASSERT_EQUALS(observer.count(), static_cast<std::size_t>(1));
            if(success)
                socket.endConnect();
            else
            {
                PT_UNIT_ASSERT_THROW(socket.endConnect(), Pt::Http::HttpError);
                PT_UNIT_ASSERT_THROW(socket.beginReceive(), std::logic_error);
            }
        }

        void HandshakeUpgradeOther()
        {
            checkReplyRejected("upgrade-other", 8185, false);
        }

        void HandshakeUpgradeMissing()
        {
            checkReplyRejected("upgrade-missing", 8186, false);
        }

        void HandshakeConnectionMissing()
        {
            checkReplyRejected("connection-missing", 8187, false);
        }

        void HandshakeExtensions()
        {
            checkReplyRejected("extensions", 8188, false);
        }

        void HandshakeExtensionsEmpty()
        {
            checkReplyRejected("extensions-empty", 8189, false);
        }

        void HandshakeExtensionsRequested()
        {
            checkReplyRejected("", 8191, true);
        }

        void HandshakeExtensionsEchoed()
        {
            checkReplyRejected("extensions", 8192, true);
        }

        void checkReplyRejected(const char* mode, unsigned short port, bool requested)
        {
            Pt::Net::Endpoint ep("127.0.0.1", port);
            Pt::Http::Server server(*_loop, ep);
            AcceptService service(_message, _offered, _copied, _handshake, _upgraded, *_loop);
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            if(*mode)
                socket.header().set("X-Test-Reply", mode);
            if(requested)
                socket.header().set("Sec-WebSocket-Extensions", "permessage-deflate");

            HandshakeObserver observer(*_loop);
            socket.connected() += Pt::slot(observer, &HandshakeObserver::onConnected);
            socket.beginConnect("/ws");
            _loop->run();

            PT_UNIT_ASSERT_EQUALS(observer.count(), static_cast<std::size_t>(1));
            if(*mode)
            {
                PT_UNIT_ASSERT_THROW(socket.endConnect(), Pt::Http::HttpError);
                PT_UNIT_ASSERT_THROW(socket.beginReceive(), std::logic_error);
            }
            else
            {
                // an extension in the request is not a reply extension
                socket.endConnect();
            }
        }

        void HandshakeReply()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8193);
            Pt::Http::Server server(*_loop, ep);
            AcceptService service(_message, _offered, _copied, _handshake, _upgraded, *_loop);
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.header().set("X-Test-Reply", "status");
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedReply);
            socket.beginConnect("/ws");
            _loop->run();

            PT_UNIT_ASSERT_EQUALS(_status, 503u);
            PT_UNIT_ASSERT_EQUALS(_message, "120");
            PT_UNIT_ASSERT_EQUALS(_offered, "retry=1");
            PT_UNIT_ASSERT_THROW(socket.endConnect(), Pt::Http::HttpError);
            PT_UNIT_ASSERT_THROW(socket.endConnect(), Pt::Http::HttpError);
            PT_UNIT_ASSERT_EQUALS(socket.reply().statusCode(), 503u);
            PT_UNIT_ASSERT(socket.reply().header().isSet("Retry-After", "120"));
            PT_UNIT_ASSERT(socket.reply().header().isSet("Set-Cookie", "retry=1"));
        }

        void HandshakeRedirect()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8334);
            Pt::Http::Server server(*_loop, ep);
            AcceptService service(_message, _offered, _copied, _handshake, _upgraded, *_loop);
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.header().set("X-Test-Reply", "redirect");
            HandshakeObserver observer(*_loop);
            socket.connected() += Pt::slot(observer, &HandshakeObserver::onConnected);
            socket.beginConnect("/ws");
            _loop->run();

            PT_UNIT_ASSERT_EQUALS(observer.count(), static_cast<std::size_t>(1));
            PT_UNIT_ASSERT_THROW(socket.endConnect(), Pt::Http::HttpError);
            PT_UNIT_ASSERT_THROW(socket.endConnect(), Pt::Http::HttpError);
            PT_UNIT_ASSERT_EQUALS(socket.reply().statusCode(), 301u);
            PT_UNIT_ASSERT(socket.reply().header().isSet("Location", "/redirected"));
        }

        void onConnectedReply(Pt::Http::WebSocket& socket)
        {
            const Pt::Http::Reply& reply = socket.reply();
            const char* retry = reply.header().get("Retry-After");
            const char* cookie = reply.header().get("Set-Cookie");
            _status = reply.statusCode();
            _message = retry ? retry : "";
            _offered = cookie ? cookie : "";
            _loop->exit();
        }

        void HandshakeReplyUnfinished()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8194);
            Pt::Http::Server server(*_loop, ep);
            SilentService service;
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            http.setTimeout(100);
            Pt::Http::WebSocket socket(http);
            HandshakeObserver observer(*_loop);
            socket.connected() += Pt::slot(observer, &HandshakeObserver::onConnected);
            socket.beginConnect("/ws");
            _loop->run();

            PT_UNIT_ASSERT_EQUALS(observer.count(), static_cast<std::size_t>(1));
            assertHandshakeTimeout(socket);

            // no reply was finished, so this is the default reply of the client
            PT_UNIT_ASSERT_EQUALS(socket.reply().statusCode(), 200u);
            PT_UNIT_ASSERT(socket.reply().header().begin() == socket.reply().header().end());
        }

        void AcceptRetry()
        {
            struct Observer : public Pt::Connectable
            {
                Pt::System::EventLoop* loop;
                Pt::Http::Client* http;
                std::size_t attempts;

                void onConnected(Pt::Http::WebSocket& ws)
                {
                    if(++attempts == 1)
                    {
                        PT_UNIT_ASSERT_THROW(ws.endConnect(), Pt::Http::HttpError);
                        http->close();
                        ws.header().remove("X-Test-Reply");
                        ws.beginConnect("/ws");
                        return;
                    }

                    ws.endConnect();
                    loop->exit();
                }
            };

            Pt::Net::Endpoint ep("127.0.0.1", 8183);
            Pt::Http::Server server(*_loop, ep);
            AcceptService service(_message, _offered, _copied, _handshake, _upgraded, *_loop);
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            Observer observer;
            observer.loop = _loop;
            observer.http = &http;
            observer.attempts = 0;

            socket.connected() += Pt::slot(observer, &Observer::onConnected);
            socket.header().set("X-Test-Reply", "missing");
            socket.beginConnect("/ws");
            _loop->run();

            PT_UNIT_ASSERT_EQUALS(observer.attempts, static_cast<std::size_t>(2));
        }

        void AcceptVector()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8184);
            Pt::Http::Server server(*_loop, ep);
            ProtocolService service(_message, _offered, _copied, _handshake, _upgraded, *_loop);
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            HandshakeObserver observer(*_loop);
            http.replyReceived() += Pt::slot(observer, &HandshakeObserver::onReply);
            http.request().setUrl("/ws");
            http.request().header().setUpgrade();
            http.request().header().set("Upgrade", "websocket");
            http.request().header().set("Sec-WebSocket-Version", "13");
            http.request().header().set("Sec-WebSocket-Key", "dGhlIHNhbXBsZSBub25jZQ==");
            http.beginReceive();
            _loop->run();

            PT_UNIT_ASSERT_EQUALS(observer.count(), static_cast<std::size_t>(1));
            PT_UNIT_ASSERT_EQUALS(http.reply().statusCode(), 101u);
            const char* accept = http.reply().header().get("Sec-WebSocket-Accept");
            PT_UNIT_ASSERT(accept != 0);
            PT_UNIT_ASSERT_EQUALS(std::string(accept), "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=");
        }

        void HandshakeKeyMissing()
        {
            checkHandshakeDecline(8185, "13", 0, 400u, false);
        }

        void HandshakeKeyInvalid()
        {
            checkHandshakeDecline(8186, "13", "YQ==", 400u, false);
        }

        void HandshakeVersionMissing()
        {
            checkHandshakeDecline(8187, 0, "dGhlIHNhbXBsZSBub25jZQ==", 426u, true);
        }

        void HandshakeVersionOther()
        {
            checkHandshakeDecline(8188, "12", "dGhlIHNhbXBsZSBub25jZQ==", 426u, true);
        }

        void HandshakeMethodOther()
        {
            checkUpgradeDecline(8195, "POST", 1, "upgrade", "websocket", 405u);
        }

        void HandshakeVersionOld()
        {
            checkUpgradeDecline(8196, "GET", 0, "upgrade", "websocket", 400u);
        }

        void HandshakeNoUpgrade()
        {
            checkUpgradeDecline(8197, "GET", 1, 0, 0, 426u);
        }

        void HandshakeNoUpgradeKeepAlive()
        {
            checkUpgradeDecline(8198, "GET", 1, "keep-alive", 0, 426u);
        }

        void HandshakeConnectionOnly()
        {
            checkUpgradeDecline(8199, "GET", 1, "upgrade", 0, 400u);
        }

        void HandshakeUpgradeOnly()
        {
            checkUpgradeDecline(8200, "GET", 1, "keep-alive", "websocket", 400u);
        }

        void HandshakeUpgradeProtocol()
        {
            checkUpgradeDecline(8201, "GET", 1, "upgrade", "h2c", 400u);
        }

        // Sends a request that is valid except for method, version, Connection and Upgrade.
        void checkUpgradeDecline(unsigned short port,
                                 const char* method,
                                 unsigned versionMinor,
                                 const char* connection,
                                 const char* upgrade,
                                 unsigned expectedStatus)
        {
            Pt::Net::Endpoint ep("127.0.0.1", port);
            Pt::Http::Server server(*_loop, ep);
            ProtocolService service(_message, _offered, _copied, _handshake, _upgraded, *_loop);
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            HandshakeObserver observer(*_loop);
            http.replyReceived() += Pt::slot(observer, &HandshakeObserver::onReply);
            http.request().setUrl("/ws");
            http.request().setMethod(method);
            http.request().header().setVersion(1, versionMinor);
            if(connection)
                http.request().header().set("Connection", connection);
            if(upgrade)
                http.request().header().set("Upgrade", upgrade);
            http.request().header().set("Sec-WebSocket-Version", "13");
            http.request().header().set("Sec-WebSocket-Key", "dGhlIHNhbXBsZSBub25jZQ==");
            http.beginReceive();
            _loop->run();

            PT_UNIT_ASSERT_EQUALS(observer.count(), static_cast<std::size_t>(1));
            PT_UNIT_ASSERT_EQUALS(http.reply().statusCode(), expectedStatus);
            PT_UNIT_ASSERT_EQUALS(service.opened(), static_cast<std::size_t>(0));

            const Pt::Http::MessageHeader& header = http.reply().header();
            PT_UNIT_ASSERT(header.contains("Connection", "close"));
            if(expectedStatus == Pt::Http::Reply::MethodNotAllowed)
                PT_UNIT_ASSERT(header.isSet("Allow", "GET"));

            if(expectedStatus == Pt::Http::Reply::UpgradeRequired)
            {
                PT_UNIT_ASSERT(header.isSet("Upgrade", "websocket"));
                PT_UNIT_ASSERT(header.contains("Connection", "upgrade"));
            }
        }

        void checkHandshakeDecline(unsigned short port,
                                   const char* version,
                                   const char* key,
                                   unsigned expectedStatus,
                                   bool expectVersionHeader)
        {
            Pt::Net::Endpoint ep("127.0.0.1", port);
            Pt::Http::Server server(*_loop, ep);
            ProtocolService service(_message, _offered, _copied, _handshake, _upgraded, *_loop);
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            HandshakeObserver observer(*_loop);
            http.replyReceived() += Pt::slot(observer, &HandshakeObserver::onReply);
            http.request().setUrl("/ws");
            http.request().header().setUpgrade();
            http.request().header().set("Upgrade", "websocket");
            if(version)
                http.request().header().set("Sec-WebSocket-Version", version);
            if(key)
                http.request().header().set("Sec-WebSocket-Key", key);
            http.beginReceive();
            _loop->run();

            PT_UNIT_ASSERT_EQUALS(observer.count(), static_cast<std::size_t>(1));
            PT_UNIT_ASSERT_EQUALS(http.reply().statusCode(), expectedStatus);
            PT_UNIT_ASSERT_EQUALS(service.opened(), static_cast<std::size_t>(0));
            PT_UNIT_ASSERT(http.reply().header().contains("Connection", "close"));
            if(expectVersionHeader)
                PT_UNIT_ASSERT(http.reply().header().isSet("Sec-WebSocket-Version", "13"));
        }

        void checkOrigin(unsigned short port,
                         const char* accepted,
                         const char* origin,
                         bool sendOrigin,
                         unsigned expectedStatus,
                         bool required = true,
                         bool multiple = false,
                         bool attach = true,
                         bool sameOrigin = true,
                         const char* host = "example.test")
        {
            Pt::System::MainLoop loop;
            Pt::System::Timer exitTimer;
            exitTimer.setActive(loop);
            exitTimer.timeout() += Pt::slot(loop, &Pt::System::EventLoop::exit);
            exitTimer.start(10000);

            _upgraded = false;

            Pt::Net::Endpoint ep("127.0.0.1", port);
            Pt::Http::Server server(loop, ep);
            ProtocolService service(_message, _offered, _copied, _handshake, _upgraded, loop);
            Pt::Http::OriginValidator validator;
            if(accepted)
                validator.addOrigin(accepted);
            if( ! required )
                validator.setRequired(false);
            if( ! sameOrigin )
                validator.setSameOrigin(false);
            std::vector<Pt::Http::Validator*> validators;
            if(attach)
                validators.push_back(&validator);
            Pt::Http::MapUrl mapUrl("/ws", service, validators.begin(), validators.end());
            server.addServlet(mapUrl);

            Pt::Http::Client http(loop, ep);
            HandshakeObserver observer(loop);
            http.replyReceived() += Pt::slot(observer, &HandshakeObserver::onReply);
            http.request().setUrl("/ws");
            http.request().header().set("Host", host);
            http.request().header().setUpgrade();
            http.request().header().set("Upgrade", "websocket");
            http.request().header().set("Sec-WebSocket-Version", "13");
            http.request().header().set("Sec-WebSocket-Key", "dGhlIHNhbXBsZSBub25jZQ==");
            if(sendOrigin)
                http.request().header().add("Origin", origin ? origin : "");
            if(multiple)
                http.request().header().add("oRiGiN", "https://other.test");
            http.beginReceive();
            loop.run();

            PT_UNIT_ASSERT_EQUALS(observer.count(), static_cast<std::size_t>(1));
            PT_UNIT_ASSERT_EQUALS(http.reply().statusCode(), expectedStatus);
            if(expectedStatus != 101u)
            {
                PT_UNIT_ASSERT_EQUALS(service.opened(), static_cast<std::size_t>(0));
                PT_UNIT_ASSERT( ! _upgraded );
            }
        }

        void OriginAccepted()
        {
            checkOrigin(8210, "https://example.test", "HTTPS://example.test",
                        true, 101u, true, false, true, true, "other.test");
        }

        void OriginSameHost()
        {
            checkOrigin(8331, 0, "https://example.test", true, 101u);
        }

        void OriginHttpHost()
        {
            checkOrigin(8331, 0, "http://example.test", true, 101u);
        }

        void OriginOtherHost()
        {
            checkOrigin(8331, 0, "https://other.test", true, 403u);
        }

        void OriginRejected()
        {
            checkOrigin(8211, "https://example.test", "https://other.test", true, 403u);
        }

        void OriginMissing()
        {
            checkOrigin(8212, "https://example.test", 0, false, 403u);
            checkOrigin(8212, 0, 0, false, 403u);
        }

        void OriginUnchecked()
        {
            checkOrigin(8213, 0, "https://any.test", true, 101u,
                        true, false, true, false);
        }

        void OriginNullRejected()
        {
            checkOrigin(8215, "https://example.test", "null", true, 403u);
        }

        void OriginNullAccepted()
        {
            checkOrigin(8216, "null", "null", true, 101u);
        }

        void OriginEmpty()
        {
            checkOrigin(8331, 0, "", true, 400u);
            checkOrigin(8331, "https://example.test", "", true, 400u);
            checkOrigin(8331, 0, "", true, 400u, true, false, true, false);
            checkOrigin(8331, "https://example.test", "", true, 400u,
                        false, false, true, false);
        }

        void OriginMultiple()
        {
            checkOrigin(8331, "https://example.test", "https://example.test",
                        true, 400u, true, true);
            checkOrigin(8331, 0, "https://example.test", true, 400u, true, true);
            checkOrigin(8331, 0, "https://example.test", true, 400u,
                        true, true, true, false);
            checkOrigin(8331, "https://example.test", "https://example.test",
                        true, 400u, false, true, true, false);
        }

        void OriginMissingAllowed()
        {
            checkOrigin(8331, "https://example.test", 0, false, 101u, false);
            checkOrigin(8331, 0, 0, false, 101u, false);
        }

        void OriginWithoutValidator()
        {
            checkOrigin(8331, "https://example.test", "", true, 101u, true, false, false);
        }

        void OriginBeforeHandshake()
        {
            const Pt::Net::Endpoint ep("127.0.0.1", 8331);
            HandshakePolicyService service(HandshakePolicyService::Unavailable);
            Pt::Http::OriginValidator validator;
            validator.addOrigin("https://example.test");
            Pt::Http::Validator* validators[] = {&validator};
            Pt::Http::MapUrl mapping("/ws", service,
                                    std::begin(validators), std::end(validators));
            Pt::Http::Server server(*_loop, ep);
            server.addServlet(mapping);
            Pt::Http::Client http(*_loop, ep);
            HandshakeObserver observer(*_loop);
            http.replyReceived() += Pt::slot(observer, &HandshakeObserver::onReply);
            http.request().setUrl("/ws");
            http.request().header().setUpgrade();
            http.request().header().set("Upgrade", "websocket");
            http.request().header().set("Sec-WebSocket-Version", "13");
            http.request().header().set("Sec-WebSocket-Key", "dGhlIHNhbXBsZSBub25jZQ==");
            http.request().header().set("Origin", "https://other.test");
            http.beginReceive();
            _loop->run();
            PT_UNIT_ASSERT_EQUALS(http.reply().statusCode(), 403u);
            PT_UNIT_ASSERT_EQUALS(service.asked(), std::size_t(0));
            PT_UNIT_ASSERT_EQUALS(service.socketCount(), std::size_t(0));
        }

        void HandshakeControl()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8025);
            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            PT_UNIT_ASSERT_THROW(socket.beginPing(), std::logic_error);
            PT_UNIT_ASSERT_THROW(socket.beginShutdown(), std::logic_error);
        }

    protected:
        void HandshakeTimeout()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8101);
            Pt::Http::Server server(*_loop, ep);
            SilentService service;
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            http.setTimeout(100);
            Pt::Http::WebSocket socket(http);
            HandshakeObserver observer(*_loop);
            socket.connected() += Pt::slot(observer, &HandshakeObserver::onConnected);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT_EQUALS(observer.count(), static_cast<std::size_t>(1));
            assertHandshakeTimeout(socket);
            assertHandshakeTimeout(socket);
        }

        void assertHandshakeTimeout(Pt::Http::WebSocket& socket)
        {
            bool timedOut = false;
            try
            {
                socket.endConnect();
            }
            catch(const Pt::Http::HttpError&)
            {
                throw;
            }
            catch(const Pt::System::IOError& error)
            {
                const Pt::System::IOError expected("timeout");
                PT_UNIT_ASSERT_EQUALS(std::string(error.what()), std::string(expected.what()));
                timedOut = true;
            }

            PT_UNIT_ASSERT(timedOut);
        }

    protected:
        void HandshakePending()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8102);
            Pt::Http::Server server(*_loop, ep);
            IdleService service(*_loop, false);
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            HandshakeObserver observer(*_loop);
            socket.connected() += Pt::slot(observer, &HandshakeObserver::onConnected);
            socket.beginConnect("/ws");
            PT_UNIT_ASSERT_THROW(socket.beginConnect("/ws"), std::logic_error);
            PT_UNIT_ASSERT_THROW(socket.endConnect(), std::logic_error);
            PT_UNIT_ASSERT_EQUALS(observer.count(), static_cast<std::size_t>(0));

            _loop->run();

            PT_UNIT_ASSERT_EQUALS(observer.count(), static_cast<std::size_t>(1));
            socket.endConnect();
        }

    protected:
        void ConnectedThrows()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8103);
            Pt::Http::Server server(*_loop, ep);
            IdleService service(*_loop, false);
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            HandshakeObserver observer(*_loop, true);
            socket.connected() += Pt::slot(observer, &HandshakeObserver::onConnected);
            socket.beginConnect("/ws");

            assertConnectedThrows();

            PT_UNIT_ASSERT_EQUALS(observer.count(), static_cast<std::size_t>(1));
            socket.endConnect();
        }

        void assertConnectedThrows()
        {
            bool thrown = false;
            try
            {
                _loop->run();
            }
            catch(const std::runtime_error& error)
            {
                PT_UNIT_ASSERT_EQUALS(std::string(error.what()), "connected slot failed");
                thrown = true;
            }

            PT_UNIT_ASSERT(thrown);
        }

    protected:
        void FailedConnectedThrows()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8104);
            Pt::Http::Server server(*_loop, ep);
            SilentService service;
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            http.setTimeout(100);
            Pt::Http::WebSocket socket(http);
            HandshakeObserver observer(*_loop, true);
            socket.connected() += Pt::slot(observer, &HandshakeObserver::onConnected);
            socket.beginConnect("/ws");

            assertConnectedThrows();

            PT_UNIT_ASSERT_EQUALS(observer.count(), static_cast<std::size_t>(1));
            assertHandshakeTimeout(socket);
        }

    protected:
        void HandshakeRetry()
        {
            struct Observer : public Pt::Connectable
            {
                Pt::System::EventLoop* loop;
                Pt::Http::Client* http;
                std::size_t attempts;

                void onConnected(Pt::Http::WebSocket& ws)
                {
                    if(++attempts == 1)
                    {
                        PT_UNIT_ASSERT_THROW(ws.endConnect(), Pt::Http::HttpError);
                        http->close();
                        ws.addProtocol("chat");
                        ws.beginConnect("/ws");
                        return;
                    }

                    ws.endConnect();
                    loop->exit();
                }
            };

            Pt::Net::Endpoint ep("127.0.0.1", 8105);
            Pt::Http::Server server(*_loop, ep);
            ProtocolService service(_message, _offered, _copied, _handshake, _upgraded, *_loop);
            service.addProtocol("chat");
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.addProtocol("other");
            Observer observer;
            observer.loop = _loop;
            observer.http = &http;
            observer.attempts = 0;

            socket.connected() += Pt::slot(observer, &Observer::onConnected);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT_EQUALS(observer.attempts, static_cast<std::size_t>(2));
            PT_UNIT_ASSERT_EQUALS(socket.protocol(), "chat");
        }

    protected:
        void HandshakeReconnect()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8118);
            Pt::Http::Server server(*_loop, ep);
            PushService service;
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            ReconnectObserver observer(*_loop);
            socket.connected() += Pt::slot(observer, &ReconnectObserver::onConnected);
            socket.inputReady() += Pt::slot(observer, &ReconnectObserver::onInputReady);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT_EQUALS(observer.connects(), static_cast<std::size_t>(2));
            PT_UNIT_ASSERT_EQUALS(observer.inputs(), static_cast<std::size_t>(2));
        }

    protected:
        void ConnectWhileOpen()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8119);
            Pt::Http::Server server(*_loop, ep);
            IdleService service(*_loop, false);
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            HandshakeObserver observer(*_loop);
            socket.connected() += Pt::slot(observer, &HandshakeObserver::onConnected);
            socket.beginConnect("/ws");

            _loop->run();

            socket.endConnect();
            PT_UNIT_ASSERT_THROW(socket.beginConnect("/ws"), std::logic_error);
        }

    protected:
        void ProtocolClear()
        {
            struct Observer : public Pt::Connectable
            {
                Pt::System::EventLoop* loop;
                Pt::Http::Client* http;
                std::size_t attempts;

                void onConnected(Pt::Http::WebSocket& ws)
                {
                    if(++attempts == 1)
                    {
                        PT_UNIT_ASSERT_THROW(ws.endConnect(), Pt::Http::HttpError);
                        http->close();
                        ws.clearProtocols();
                        ws.addProtocol("chat");
                        ws.beginConnect("/ws");
                        return;
                    }

                    ws.endConnect();
                    loop->exit();
                }
            };

            Pt::Net::Endpoint ep("127.0.0.1", 8120);
            Pt::Http::Server server(*_loop, ep);
            ProtocolService service(_message, _offered, _copied, _handshake, _upgraded, *_loop);
            service.addProtocol("chat");
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.addProtocol("other");
            Observer observer;
            observer.loop = _loop;
            observer.http = &http;
            observer.attempts = 0;

            socket.connected() += Pt::slot(observer, &Observer::onConnected);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT_EQUALS(observer.attempts, static_cast<std::size_t>(2));
            PT_UNIT_ASSERT_EQUALS(socket.protocol(), "chat");
        }

    protected:
        void PingAfterShutdown()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8043);

            Pt::Http::Server server(*_loop, ep);
            IdleService service(*_loop, false);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedPingAfterShutdown);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_rejected);
        }

        void onConnectedPingAfterShutdown(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.beginShutdown();

            try
            {
                socket.beginPing();
            }
            catch(const std::logic_error&)
            {
                _rejected = true;
            }

            _loop->exit();
        }

    protected:
        void IdleBeforeConnect()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8044);

            Pt::Http::Server server(*_loop, ep);
            IdleService service(*_loop, false);
            service.setPingInterval(0);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.setIdleTimeout(200);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedIdleReceive);
            socket.peerClosed() += Pt::slot(*this, &WebSocketTest::onIdleClosed);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_closed);
        }

        void onConnectedIdleReceive(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.beginReceive();
        }

        void onIdleClosed(Pt::Http::WebSocket& socket)
        {
            PT_UNIT_ASSERT_THROW(socket.beginReceive(), std::logic_error);
            socket.close();
            _closed = true;
            _loop->exit();
        }

    protected:
        void IdleResetByReceive()
        {
            checkReceiveTimeout(800, 0, 0);
        }

        void PingTimeoutResetByReceive()
        {
            checkReceiveTimeout(0, 0, 800);
        }

        void PingIntervalTimeoutResetByReceive()
        {
            checkReceiveTimeout(0, 100, 800);
        }

        void checkReceiveTimeout(std::size_t idleTimeout,
                                 std::size_t pingInterval,
                                 std::size_t pingTimeout)
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8220);
            Pt::Http::Server server(*_loop, ep);
            PushService service;
            service.setPingInterval(0);
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.setIdleTimeout(idleTimeout);
            socket.setPingInterval(pingInterval);
            socket.setPingTimeout(pingTimeout);
            const bool manualPing = pingTimeout != 0 && pingInterval == 0;
            ReceiveTimeoutObserver observer(socket, *_loop, manualPing);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(observer.observed());
            PT_UNIT_ASSERT_EQUALS(observer.closed(), 1u);
            PT_UNIT_ASSERT_EQUALS(observer.pingReady(), manualPing);
        }

        void PingTimeoutNotStartedByReceive()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8221);
            Pt::Http::Server server(*_loop, ep);
            IdleService service(*_loop, false);
            service.setPingInterval(0);
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            _limitSocket = &socket;
            socket.setPingTimeout(50);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedHttpTimeout);
            socket.peerClosed() += Pt::slot(*this, &WebSocketTest::onHttpTimeoutClosed);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT( ! _closed );
            PT_UNIT_ASSERT(_finished);
            _limitSocket = 0;
        }

    protected:
        void HttpTimeoutAfterUpgrade()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8048);

            Pt::Http::Server server(*_loop, ep);
            IdleService service(*_loop, false);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            http.setTimeout(50);
            Pt::Http::WebSocket socket(http);
            _limitSocket = &socket;
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedHttpTimeout);
            socket.peerClosed() += Pt::slot(*this, &WebSocketTest::onHttpTimeoutClosed);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(!_closed);
            PT_UNIT_ASSERT(_finished);
            _limitSocket = 0;
        }

        void onConnectedHttpTimeout(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.beginReceive();
            _waitTimer.setActive(*_loop);
            _waitTimer.start(200);
        }

        void onHttpTimeoutWait()
        {
            if(_limitSocket)
                _limitSocket->close();

            _finished = true;
            _loop->exit();
        }

        void onHttpTimeoutClosed(Pt::Http::WebSocket& socket)
        {
            _closed = true;
            socket.close();
            _loop->exit();
        }

    protected:
        void IdleNotResetBySend()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8049);

            Pt::Http::Server server(*_loop, ep);
            IdleService service(*_loop, false);
            service.setPingInterval(0);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            Pt::System::Timer sendTimer;
            sendTimer.timeout() += Pt::slot(*this, &WebSocketTest::onIdleSendAgain);
            _ioWait = &sendTimer;
            _limitSocket = &socket;
            socket.setIdleTimeout(200);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedIdleSend);
            socket.outputReady() += Pt::slot(*this, &WebSocketTest::onIdleSendOutput);
            socket.peerClosed() += Pt::slot(*this, &WebSocketTest::onIdleClosed);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_closed);
            PT_UNIT_ASSERT_EQUALS(socket.closeCode(), 1006u);
            PT_UNIT_ASSERT( ! _finished );
            PT_UNIT_ASSERT(_status >= 2);
            _limitSocket = 0;
            _ioWait = 0;
        }

        void onConnectedIdleSend(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            _ioWait->setActive(*_loop);
            _ioWait->start(60);
            _waitTimer.setActive(*_loop);
            _waitTimer.start(400);
            onIdleSendAgain();
        }

        void onIdleSendAgain()
        {
            if(_sendOpened)
                return;

            Pt::Http::WebSocket& socket = *_limitSocket;
            socket.outgoing().clear();
            socket.outgoing().setType(Pt::Http::WebSocketMessage::Text);
            socket.outgoing().body() << "x";
            socket.beginSend();
            _sendOpened = true;
            ++_status;
        }

        void onIdleSendOutput(Pt::Http::WebSocket& socket)
        {
            socket.endSend();
            _sendOpened = false;
        }

    protected:
        void PingTimeoutNoReply()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8050);

            Pt::Http::Server server(*_loop, ep);
            IdleService service(*_loop, false);
            service.setPingInterval(0);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.setPingTimeout(200);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedPingTimeout);
            socket.pingReady() += Pt::slot(*this, &WebSocketTest::onPingTimeoutReady);
            socket.peerClosed() += Pt::slot(*this, &WebSocketTest::onIdleClosed);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_closed);
        }

        void onConnectedPingTimeout(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.beginPing();
        }

        void onPingTimeoutReady(Pt::Http::WebSocket& socket)
        {
            socket.endPing();
        }

    protected:
        void PingTimeoutClearedByPong()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8051);

            Pt::Http::Server server(*_loop, ep);
            bool serverClosed = false;
            RecordService service(_message, _type, _received, serverClosed, *_loop);
            service.setPingInterval(0);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            _limitSocket = &socket;
            socket.setPingTimeout(50);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedPingPongWait);
            socket.pingReady() += Pt::slot(*this, &WebSocketTest::onPingTimeoutReady);
            socket.peerClosed() += Pt::slot(*this, &WebSocketTest::onHttpTimeoutClosed);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(!_closed);
            PT_UNIT_ASSERT(_finished);
            _limitSocket = 0;
        }

        void onConnectedPingPongWait(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.beginReceive();
            socket.beginPing();
            _waitTimer.setActive(*_loop);
            _waitTimer.start(200);
        }

    protected:
        void CloseTimeoutNoReply()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8052);

            Pt::Http::Server server(*_loop, ep);
            IdleService service(*_loop, false);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.setCloseTimeout(200);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedCloseTimeout);
            socket.shutdownReady() += Pt::slot(*this, &WebSocketTest::onCloseTimeoutFailed);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_rejected);
            PT_UNIT_ASSERT_EQUALS(socket.closeCode(), 1006u);
            PT_UNIT_ASSERT(socket.closeReason().empty());
        }

        void onConnectedCloseTimeout(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.beginShutdown();
        }

        void onCloseTimeoutFailed(Pt::Http::WebSocket& socket)
        {
            try
            {
                socket.endShutdown();
            }
            catch(const std::exception&)
            {
                _rejected = true;
            }

            socket.close();
            _loop->exit();
        }

    protected:
        void ReceiveKeepsCloseTimeout()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8223);
            Pt::Http::Server server(*_loop, ep);
            IdleService service(*_loop, false);
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            Pt::System::Timer wait;
            wait.timeout() += Pt::slot(*this, &WebSocketTest::onShutdownReceiveWait);
            _ioWait = &wait;
            _limitSocket = &socket;
            socket.setIdleTimeout(200);
            socket.setPingInterval(50);
            socket.setPingTimeout(200);
            socket.setCloseTimeout(800);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onShutdownReceiveConnected);
            socket.shutdownReady() += Pt::slot(*this, &WebSocketTest::onCloseTimeoutFailed);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_finished);
            PT_UNIT_ASSERT(_rejected);
            PT_UNIT_ASSERT_EQUALS(socket.closeCode(), 1006u);
            _limitSocket = 0;
            _ioWait = 0;
        }

        void onShutdownReceiveConnected(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.beginShutdown();
            _ioWait->setActive(*_loop);
            _ioWait->start(300);
        }

        void onShutdownReceiveWait()
        {
            _ioWait->stop();
            if(_status == 0)
            {
                _limitSocket->beginReceive();
                ++_status;
                _ioWait->start(350);
                return;
            }

            if(_status == 1)
            {
                _finished = true;
                ++_status;
                _ioWait->start(350);
                return;
            }

            _loop->exit();
        }

    protected:
        void CloseTimeoutHandshake()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8053);

            Pt::Http::Server server(*_loop, ep);
            ReceiveService service;

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.setCloseTimeout(200);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedCloseTimeout);
            socket.shutdownReady() += Pt::slot(*this, &WebSocketTest::onAutoReleaseShutdown);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_shutdownReady);
        }

    protected:
        void ReceiveDuringShutdown()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8046);

            Pt::Http::Server server(*_loop, ep);
            FeedService service;

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedReceiveDuringShutdown);
            socket.inputReady() += Pt::slot(*this, &WebSocketTest::onReceiveDuringShutdownInput);
            socket.shutdownReady() += Pt::slot(*this, &WebSocketTest::onReceiveDuringShutdownReady);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_received);
            PT_UNIT_ASSERT_EQUALS(_message, "feed");
            PT_UNIT_ASSERT(_shutdownReady);
        }

        void onConnectedReceiveDuringShutdown(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.beginReceive();
            socket.beginShutdown();
        }

        void onReceiveDuringShutdownInput(Pt::Http::WebSocket& socket)
        {
            Pt::Http::WebSocketProgress progress = socket.endReceive();
            _message.append( std::istreambuf_iterator<char>( socket.incoming().body() ),
                             std::istreambuf_iterator<char>() );

            if( ! progress.finished() )
            {
                socket.beginReceive();
                return;
            }

            _received = true;
        }

        void onReceiveDuringShutdownReady(Pt::Http::WebSocket& socket)
        {
            socket.endShutdown();
            socket.close();
            _shutdownReady = true;
            _loop->exit();
        }

    protected:
        void ProtocolFailure()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8047);

            Pt::Http::Server server(*_loop, ep);
            FailService service(_rejected, _closed, _status, *_loop);
            service.setMaxMessageSize(16);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedProtocolFailure);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_rejected);
            PT_UNIT_ASSERT(_closed);
            PT_UNIT_ASSERT_EQUALS(_status, 1009u);
        }

        void onConnectedProtocolFailure(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.outgoing().setType(Pt::Http::WebSocketMessage::Text);
            socket.outgoing().body() << std::string(64, 'x');
            socket.beginSend();
        }

    protected:
        void ProtocolFailureDuringShutdown()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8115);

            Pt::Http::Server server(*_loop, ep);
            OversizedSendService service(*_loop);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.setMaxMessageSize(16);
            socket.setCloseTimeout(0);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedProtocolFailureDuringShutdown);
            socket.shutdownReady() += Pt::slot(*this, &WebSocketTest::onProtocolFailureDuringShutdownReady);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_rejected);
            PT_UNIT_ASSERT(_shutdownReady);
            PT_UNIT_ASSERT_EQUALS(_status, 1009u);
        }

        void onConnectedProtocolFailureDuringShutdown(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.beginShutdown();
        }

        void onProtocolFailureDuringShutdownReady(Pt::Http::WebSocket& socket)
        {
            try
            {
                socket.endShutdown();
            }
            catch(const Pt::Http::WebSocketError& e)
            {
                _rejected = true;
                _status = e.code();
            }

            PT_UNIT_ASSERT_EQUALS(socket.closeCode(), 1006u);
            socket.close();
            _shutdownReady = true;
            _loop->exit();
        }

    protected:
        void ProtocolFailureDuringShutdownUtf8()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8117);

            Pt::Http::Server server(*_loop, ep);
            InvalidUtf8SendService service(*_loop);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.setCloseTimeout(0);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedProtocolFailureDuringShutdown);
            socket.shutdownReady() += Pt::slot(*this, &WebSocketTest::onProtocolFailureDuringShutdownReady);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_rejected);
            PT_UNIT_ASSERT(_shutdownReady);
            PT_UNIT_ASSERT_EQUALS(_status, 1007u);
        }

    protected:
        void ProtocolFailureReceiveDuringShutdown()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8116);

            Pt::Http::Server server(*_loop, ep);
            OversizedSendService service(*_loop);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.setMaxMessageSize(16);
            socket.setCloseTimeout(200);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedProtocolFailureReceiveDuringShutdown);
            socket.inputReady() += Pt::slot(*this, &WebSocketTest::onProtocolFailureReceiveDuringShutdownInput);
            socket.shutdownReady() += Pt::slot(*this, &WebSocketTest::onProtocolFailureDuringShutdownReady);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_rejected);
            PT_UNIT_ASSERT(_shutdownReady);
            PT_UNIT_ASSERT( ! _received );
            PT_UNIT_ASSERT_EQUALS(_status, 1009u);
        }

        void onConnectedProtocolFailureReceiveDuringShutdown(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.beginReceive();
            socket.beginShutdown();
        }

        void onProtocolFailureReceiveDuringShutdownInput(Pt::Http::WebSocket& socket)
        {
            socket.endReceive();
            _received = true;
        }

    protected:
        void ReadyExceptionReleases()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8060);

            Pt::Http::Server server(*_loop, ep);
            ReadyExceptionService service(*_loop);
            service.setMaxMessageSize(16);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedProtocolFailure);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT_EQUALS(service.live(), static_cast<std::size_t>(0));
            PT_UNIT_ASSERT_EQUALS(service.socketCount(), static_cast<std::size_t>(0));
        }

    protected:
        void ServerCancelReleases()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8046);

            Pt::Http::Server server(*_loop, ep);
            ServerCancelService service(*_loop, server);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT_EQUALS(service.opened(), static_cast<std::size_t>(1));
            PT_UNIT_ASSERT_EQUALS(service.live(), static_cast<std::size_t>(0));
            PT_UNIT_ASSERT_EQUALS(service.socketCount(), static_cast<std::size_t>(0));
            PT_UNIT_ASSERT_EQUALS(service.socketCount(), static_cast<std::size_t>(0));
        }

    protected:
        void IdleTimeoutTwice()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8045);

            Pt::Http::Server server(*_loop, ep);
            IdleService service(*_loop, false);
            service.setPingInterval(0);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedIdleTwice);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_finished);
        }

        void onConnectedIdleTwice(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();

            try
            {
                socket.setIdleTimeout(1000);
                socket.setIdleTimeout(2000);
                _finished = true;
            }
            catch(const std::exception&)
            {
            }

            _loop->exit();
        }

    protected:
        void PingIntervalPong()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8054);

            Pt::Http::Server server(*_loop, ep);
            RecordService service(_message, _type, _received, _closed, *_loop);
            service.setPingInterval(0);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.setPingInterval(50);
            socket.setPingTimeout(200);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedIntervalReceive);
            socket.pong() += Pt::slot(*this, &WebSocketTest::onIntervalPong);
            socket.pingReady() += Pt::slot(*this, &WebSocketTest::onIntervalPingReady);
            socket.peerClosed() += Pt::slot(*this, &WebSocketTest::onHttpTimeoutClosed);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_pong);
            PT_UNIT_ASSERT(!_pingReady);
            PT_UNIT_ASSERT(!_closed);
            PT_UNIT_ASSERT(_finished);
        }

        void onConnectedIntervalReceive(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.beginReceive();
        }

        void onIntervalPong(Pt::Http::WebSocket&, const std::string&)
        {
            if(_pong)
                return;

            _pong = true;
            _waitTimer.setActive(*_loop);
            _waitTimer.start(100);
        }

        void onIntervalPingReady(Pt::Http::WebSocket& socket)
        {
            socket.endPing();
            _pingReady = true;
        }

    protected:
        void PingIntervalTimeoutNoReply()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8055);

            Pt::Http::Server server(*_loop, ep);
            IdleService service(*_loop, false);
            service.setPingInterval(0);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.setPingInterval(50);
            socket.setPingTimeout(200);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedIntervalReceive);
            socket.peerClosed() += Pt::slot(*this, &WebSocketTest::onIdleClosed);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_closed);
            PT_UNIT_ASSERT_EQUALS(socket.closeCode(), 1006u);
        }

    protected:
        void PingIntervalWithoutReceive()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8056);

            Pt::Http::Server server(*_loop, ep);
            IdleService service(*_loop, false);
            service.setPingInterval(0);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.setPingInterval(50);
            socket.setPingTimeout(50);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedIntervalNoReceive);
            socket.pingReady() += Pt::slot(*this, &WebSocketTest::onIntervalPingReady);
            socket.peerClosed() += Pt::slot(*this, &WebSocketTest::onHttpTimeoutClosed);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_closed);
            PT_UNIT_ASSERT_EQUALS(socket.closeCode(), 1006u);
            PT_UNIT_ASSERT( ! _finished );
            PT_UNIT_ASSERT( ! _pingReady );
        }

        void onConnectedIntervalNoReceive(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            _waitTimer.setActive(*_loop);
            _waitTimer.start(200);
        }

    protected:
        void DestroyFromKeepaliveTimeout()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8224);
            Pt::Http::Server server(*_loop, ep);
            IdleService service(*_loop, false);
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            _limitSocket = new Pt::Http::WebSocket(http);
            _limitSocket->setPingInterval(50);
            _limitSocket->setPingTimeout(50);
            _limitSocket->connected() +=
                Pt::slot(*this, &WebSocketTest::onConnectedIntervalNoReceive);
            _limitSocket->peerClosed() += Pt::slot(*this, &WebSocketTest::onDestroyKeepaliveClosed);
            _limitSocket->pingReady() += Pt::slot(*this, &WebSocketTest::onIntervalPingReady);
            _limitSocket->beginConnect("/ws");

            _loop->run();

            const bool destroyed = _limitSocket == 0;
            delete _limitSocket;
            _limitSocket = 0;
            PT_UNIT_ASSERT(destroyed);
            PT_UNIT_ASSERT_EQUALS(_status, 1u);
            PT_UNIT_ASSERT(_finished);
            PT_UNIT_ASSERT( ! _pingReady );
        }

        void onDestroyKeepaliveClosed(Pt::Http::WebSocket& socket)
        {
            PT_UNIT_ASSERT_EQUALS(socket.closeCode(), 1006u);
            ++_status;
            delete _limitSocket;
            _limitSocket = 0;
        }

    protected:
        void PingIntervalDeferredReceive()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8222);
            Pt::Http::Server server(*_loop, ep);
            bool serverClosed = false;
            RecordService service(_message, _type, _received, serverClosed, *_loop);
            service.setPingInterval(0);
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            Pt::System::Timer wait;
            wait.timeout() += Pt::slot(*this, &WebSocketTest::onDeferredIntervalWait);
            _ioWait = &wait;
            _limitSocket = &socket;
            socket.setPingInterval(100);
            socket.setPingTimeout(800);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onDeferredIntervalConnected);
            socket.inputReady() += Pt::slot(*this, &WebSocketTest::onDeferredIntervalInput);
            socket.pong() += Pt::slot(*this, &WebSocketTest::onDeferredIntervalPong);
            socket.pingReady() += Pt::slot(*this, &WebSocketTest::onIntervalPingReady);
            socket.peerClosed() += Pt::slot(*this, &WebSocketTest::onHttpTimeoutClosed);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_pong);
            PT_UNIT_ASSERT(_finished);
            PT_UNIT_ASSERT( ! _closed );
            PT_UNIT_ASSERT( ! _inputReady );
            PT_UNIT_ASSERT( ! _pingReady );
            _limitSocket = 0;
            _ioWait = 0;
        }

        void onDeferredIntervalConnected(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            _ioWait->setActive(*_loop);
            _ioWait->start(300);
        }

        void onDeferredIntervalWait()
        {
            _ioWait->stop();
            PT_UNIT_ASSERT( ! _pong );
            PT_UNIT_ASSERT( ! _inputReady );
            PT_UNIT_ASSERT( ! _pingReady );
            _limitSocket->setPingInterval(0);
            _limitSocket->beginReceive();
            _waitTimer.setActive(*_loop);
            _waitTimer.start(1000);
        }

        void onDeferredIntervalInput(Pt::Http::WebSocket& socket)
        {
            socket.endReceive();
            _inputReady = true;
        }

        void onDeferredIntervalPong(Pt::Http::WebSocket&, const std::string& payload)
        {
            PT_UNIT_ASSERT(payload.empty());
            _pong = true;
        }

    protected:
        void PingIntervalResetByInbound()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8057);

            Pt::Http::Server server(*_loop, ep);
            PulseService service(*_loop);
            service.setPingInterval(0);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.setPingInterval(80);
            socket.setPingTimeout(200);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedIntervalPulse);
            socket.inputReady() += Pt::slot(*this, &WebSocketTest::onIntervalPulseInput);
            socket.pong() += Pt::slot(*this, &WebSocketTest::onIntervalPulsePong);
            socket.peerClosed() += Pt::slot(*this, &WebSocketTest::onHttpTimeoutClosed);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(!_pong);
            PT_UNIT_ASSERT(!_closed);
            PT_UNIT_ASSERT(_finished);
        }

        void onConnectedIntervalPulse(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.beginReceive();
            _waitTimer.setActive(*_loop);
            _waitTimer.start(250);
        }

        void onIntervalPulseInput(Pt::Http::WebSocket& socket)
        {
            socket.endReceive();
            socket.incoming().clear();
            socket.beginReceive();
        }

        void onIntervalPulsePong(Pt::Http::WebSocket&, const std::string&)
        {
            _pong = true;
            _loop->exit();
        }

    protected:
        void PingIntervalYieldsToBeginPing()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8058);

            Pt::Http::Server server(*_loop, ep);
            RecordService service(_message, _type, _received, _closed, *_loop);

            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.setPingInterval(50);
            socket.setPingTimeout(200);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnectedIntervalYield);
            socket.pingReady() += Pt::slot(*this, &WebSocketTest::onPingReady);
            socket.pong() += Pt::slot(*this, &WebSocketTest::onIntervalYieldPong);
            socket.peerClosed() += Pt::slot(*this, &WebSocketTest::onHttpTimeoutClosed);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_pong);
            PT_UNIT_ASSERT(_pingReady);
            PT_UNIT_ASSERT_EQUALS(_message, std::string("user"));
            PT_UNIT_ASSERT(!_closed);
        }

        void onConnectedIntervalYield(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.beginReceive();
            socket.beginPing("user", 4);
        }

        void onIntervalYieldPong(Pt::Http::WebSocket&, const std::string& payload)
        {
            if(payload != "user")
                return;

            _message = payload;
            _pong = true;
            if(_pingReady)
                _loop->exit();
        }

    protected:
        void InputReadyThrows()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8106);

            Pt::Http::Server server(*_loop, ep);
            PushService service;
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onPushConnected);
            socket.inputReady() += Pt::slot(*this, &WebSocketTest::onInputReadyThrows);
            socket.beginConnect("/ws");

            bool thrown = false;
            try
            {
                _loop->run();
            }
            catch(const std::runtime_error& error)
            {
                PT_UNIT_ASSERT_EQUALS(std::string(error.what()), "input ready slot failed");
                thrown = true;
            }

            PT_UNIT_ASSERT(thrown);
            PT_UNIT_ASSERT_EQUALS(socket.closeCode(), 0u);
            socket.beginReceive();
        }

        void onInputReadyThrows(Pt::Http::WebSocket& socket)
        {
            socket.endReceive();
            throw std::runtime_error("input ready slot failed");
        }

    protected:
        void OutputReadyThrows()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8107);

            Pt::Http::Server server(*_loop, ep);
            IdleService service(*_loop, false);
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onConnected);
            socket.outputReady() += Pt::slot(*this, &WebSocketTest::onOutputReadyThrows);
            socket.beginConnect("/ws");

            bool thrown = false;
            try
            {
                _loop->run();
            }
            catch(const std::runtime_error& error)
            {
                PT_UNIT_ASSERT_EQUALS(std::string(error.what()), "output ready slot failed");
                thrown = true;
            }

            PT_UNIT_ASSERT(thrown);
            PT_UNIT_ASSERT_EQUALS(socket.closeCode(), 0u);
            socket.beginPing();
        }

        void onOutputReadyThrows(Pt::Http::WebSocket& socket)
        {
            socket.endSend();
            throw std::runtime_error("output ready slot failed");
        }

    protected:
        void ReceiveErrorLeavesLoop()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8108);

            Pt::Http::Server server(*_loop, ep);
            LongPushService service;
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.setMaxMessageSize(16);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onPushConnected);
            socket.inputReady() += Pt::slot(*this, &WebSocketTest::onReceiveErrorInput);
            socket.beginConnect("/ws");

            bool thrown = false;
            try
            {
                _loop->run();
            }
            catch(const Pt::Http::WebSocketError&)
            {
                thrown = true;
            }
            catch(const Pt::System::IOError&)
            {
                thrown = true;
            }

            PT_UNIT_ASSERT(thrown);
        }

        void onReceiveErrorInput(Pt::Http::WebSocket& socket)
        {
            socket.endReceive();
        }

    protected:
        void ShutdownWriteError()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8112);

            Pt::Http::Server server(*_loop, ep);
            DropTcpService service(*_loop);
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            Pt::System::Timer wait;
            wait.timeout() += Pt::slot(*this, &WebSocketTest::onShutdownWriteWait);
            _ioWait = &wait;
            _limitSocket = &socket;
            socket.connected() += Pt::slot(*this, &WebSocketTest::onDeadPeerConnected);
            socket.shutdownReady() += Pt::slot(*this, &WebSocketTest::onShutdownWriteReady);
            socket.peerClosed() += Pt::slot(*this, &WebSocketTest::onDeadPeerClosed);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT(_rejected);
            _limitSocket = 0;
            _ioWait = 0;
        }

        void onDeadPeerConnected(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            _ioWait->setActive(*_loop);
            _ioWait->start(200);
        }

        void onShutdownWriteWait()
        {
            _ioWait->stop();
            Pt::Http::WebSocket& socket = *_limitSocket;
            try
            {
                socket.beginShutdown();
            }
            catch(const Pt::System::IOError&)
            {
                _rejected = true;
                PT_UNIT_ASSERT_THROW(socket.beginSend(), Pt::System::IOError);
                _loop->exit();
            }
        }

        void onShutdownWriteReady(Pt::Http::WebSocket& socket)
        {
            try
            {
                socket.endShutdown();
            }
            catch(const Pt::System::IOError&)
            {
                _rejected = true;
            }

            _loop->exit();
        }

        void onDeadPeerClosed(Pt::Http::WebSocket&)
        {
            _closed = true;
            _loop->exit();
        }

    protected:
        void DeferredReceiveOneSignal()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8113);

            Pt::Http::Server server(*_loop, ep);
            PushService service;
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            Pt::System::Timer wait;
            wait.timeout() += Pt::slot(*this, &WebSocketTest::onDeferredOneWait);
            _ioWait = &wait;
            socket.connected() += Pt::slot(*this, &WebSocketTest::onDeferredOneConnected);
            socket.inputReady() += Pt::slot(*this, &WebSocketTest::onDeferredOneInput);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT_EQUALS(_status, 1u);
            _ioWait = 0;
        }

        void onDeferredOneConnected(Pt::Http::WebSocket& socket)
        {
            socket.endConnect();
            socket.beginReceive();
            socket.beginShutdown();
        }

        void onDeferredOneInput(Pt::Http::WebSocket&)
        {
            ++_status;
            if(_status == 1 && _ioWait)
            {
                _ioWait->setActive(*_loop);
                _ioWait->start(150);
            }
        }

        void onDeferredOneWait()
        {
            _ioWait->stop();
            _loop->exit();
        }

    protected:
        void PeerCloseClosedOnce()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8114);

            Pt::Http::Server server(*_loop, ep);
            ShutdownService service(_shutdownReady, _closed, *_loop, false);
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            Pt::Http::Client http(*_loop, ep);
            Pt::Http::WebSocket socket(http);
            socket.connected() += Pt::slot(*this, &WebSocketTest::onPushConnected);
            socket.peerClosed() += Pt::slot(*this, &WebSocketTest::onPeerCloseOnce);
            socket.beginConnect("/ws");

            _loop->run();

            PT_UNIT_ASSERT_EQUALS(_status, 1u);
            PT_UNIT_ASSERT(_closed);
        }

        void onPeerCloseOnce(Pt::Http::WebSocket&)
        {
            ++_status;
            _closed = true;
            _loop->exit();
        }

    protected:
        void MultiThreadSessions()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8340);

            Pt::Http::Server server(*_loop);
            server.setMaxThreads(4);
            server.listen(ep);

            MtEchoService service;
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            MtMultiRunner runner(*_loop, 4, true);
            service.setReleaseNotify(4, runner.releaseYield());

            MtClient c0(*_loop, ep, "msg-0", true);
            MtClient c1(*_loop, ep, "msg-1", true);
            MtClient c2(*_loop, ep, "msg-2", true);
            MtClient c3(*_loop, ep, "msg-3", true);

            c0.done() += Pt::slot(runner, &MtMultiRunner::onClientDone);
            c1.done() += Pt::slot(runner, &MtMultiRunner::onClientDone);
            c2.done() += Pt::slot(runner, &MtMultiRunner::onClientDone);
            c3.done() += Pt::slot(runner, &MtMultiRunner::onClientDone);

            c0.start();
            c1.start();
            c2.start();
            c3.start();

            _loop->run();

            PT_UNIT_ASSERT( c0.echoed() );
            PT_UNIT_ASSERT( c1.echoed() );
            PT_UNIT_ASSERT( c2.echoed() );
            PT_UNIT_ASSERT( c3.echoed() );
            PT_UNIT_ASSERT( mapUrl.isIdle() );
            PT_UNIT_ASSERT_EQUALS(service.opened(), static_cast<std::size_t>(4));
            PT_UNIT_ASSERT_EQUALS(service.live(), static_cast<std::size_t>(0));
            PT_UNIT_ASSERT_EQUALS(service.socketCount(), static_cast<std::size_t>(0));
            PT_UNIT_ASSERT_EQUALS(service.releasedSignals(), static_cast<std::size_t>(4));
            PT_UNIT_ASSERT_EQUALS(service.wrongThread(), static_cast<std::size_t>(0));
            PT_UNIT_ASSERT(service.distinctLoopCount() >= 2);
        }

        void MultiThreadRemoveServlet()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8341);

            Pt::Http::Server server(*_loop);
            server.setMaxThreads(3);
            server.listen(ep);

            MtEchoService service;
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            MtMultiRunner runner(*_loop, 3, false);

            MtClient c0(*_loop, ep, "live-0", false);
            MtClient c1(*_loop, ep, "live-1", false);
            MtClient c2(*_loop, ep, "live-2", false);

            c0.done() += Pt::slot(runner, &MtMultiRunner::onClientDone);
            c1.done() += Pt::slot(runner, &MtMultiRunner::onClientDone);
            c2.done() += Pt::slot(runner, &MtMultiRunner::onClientDone);

            c0.start();
            c1.start();
            c2.start();

            _loop->run();

            PT_UNIT_ASSERT( c0.echoed() );
            PT_UNIT_ASSERT( c1.echoed() );
            PT_UNIT_ASSERT( c2.echoed() );
            PT_UNIT_ASSERT_EQUALS(service.socketCount(), static_cast<std::size_t>(3));
            PT_UNIT_ASSERT( ! mapUrl.isIdle() );
            PT_UNIT_ASSERT(service.distinctLoopCount() >= 2);

            server.removeServlet(mapUrl);

            PT_UNIT_ASSERT( mapUrl.isIdle() );
            PT_UNIT_ASSERT_EQUALS(service.socketCount(), static_cast<std::size_t>(0));
            PT_UNIT_ASSERT_EQUALS(service.live(), static_cast<std::size_t>(0));
            PT_UNIT_ASSERT_EQUALS(service.releasedSignals(), static_cast<std::size_t>(3));
            PT_UNIT_ASSERT_EQUALS(service.wrongThread(), static_cast<std::size_t>(0));
        }

        void MultiThreadServerCancel()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8342);

            Pt::Http::Server server(*_loop);
            server.setMaxThreads(3);
            server.listen(ep);

            MtEchoService service;
            Pt::Http::MapUrl mapUrl("/ws", service);
            server.addServlet(mapUrl);

            MtMultiRunner runner(*_loop, 3, false);

            MtClient c0(*_loop, ep, "cancel-0", false);
            MtClient c1(*_loop, ep, "cancel-1", false);
            MtClient c2(*_loop, ep, "cancel-2", false);

            c0.done() += Pt::slot(runner, &MtMultiRunner::onClientDone);
            c1.done() += Pt::slot(runner, &MtMultiRunner::onClientDone);
            c2.done() += Pt::slot(runner, &MtMultiRunner::onClientDone);

            c0.start();
            c1.start();
            c2.start();

            _loop->run();

            PT_UNIT_ASSERT( c0.echoed() );
            PT_UNIT_ASSERT( c1.echoed() );
            PT_UNIT_ASSERT( c2.echoed() );
            PT_UNIT_ASSERT_EQUALS(service.socketCount(), static_cast<std::size_t>(3));
            PT_UNIT_ASSERT(service.distinctLoopCount() >= 2);

            server.cancel();

            PT_UNIT_ASSERT_EQUALS(service.socketCount(), static_cast<std::size_t>(0));
            PT_UNIT_ASSERT_EQUALS(service.live(), static_cast<std::size_t>(0));
            PT_UNIT_ASSERT_EQUALS(service.releasedSignals(), static_cast<std::size_t>(3));
            PT_UNIT_ASSERT_EQUALS(service.wrongThread(), static_cast<std::size_t>(0));
        }

        void MultiThreadCustomChannelUpgrade()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8343);

            Pt::Http::Server server(*_loop);
            server.setMaxThreads(2);
            server.listen(ep);

            RawUpgradeService service;
            Pt::Http::MapUrl mapUrl("/raw", service);
            server.addServlet(mapUrl);

            RawUpgradeRunner runner(*_loop, 2);

            RawUpgradeClient c0(*_loop, ep, "raw-0");
            RawUpgradeClient c1(*_loop, ep, "raw-1");

            c0.done() += Pt::slot(runner, &RawUpgradeRunner::onClientDone);
            c1.done() += Pt::slot(runner, &RawUpgradeRunner::onClientDone);

            c0.start();
            c1.start();

            _loop->run();

            PT_UNIT_ASSERT( c0.echoed() );
            PT_UNIT_ASSERT( c1.echoed() );
            PT_UNIT_ASSERT_EQUALS(service.opened(), static_cast<std::size_t>(2));
            PT_UNIT_ASSERT_EQUALS(service.live(), static_cast<std::size_t>(2));
            PT_UNIT_ASSERT_EQUALS(service.distinctLoopCount(), static_cast<std::size_t>(2));
            PT_UNIT_ASSERT( ! mapUrl.isIdle() );

            server.removeServlet(mapUrl);

            PT_UNIT_ASSERT( mapUrl.isIdle() );
            PT_UNIT_ASSERT_EQUALS(service.live(), static_cast<std::size_t>(0));
            PT_UNIT_ASSERT_EQUALS(service.closed(), static_cast<std::size_t>(2));
            PT_UNIT_ASSERT_EQUALS(service.wrongThread(), static_cast<std::size_t>(0));
        }

    private:
        Pt::System::MainLoop* _loop;
        Pt::System::Timer _exitTimer;
        Pt::System::Timer _waitTimer;
        Pt::System::Timer _deferTimer;
        std::string _message;
        std::string _offered;
        std::string _copied;
        bool _received;
        bool _declined;
        bool _closed;
        bool _partial;
        bool _finished;
        bool _sendOpened;
        bool _pong;
        bool _inputReady;
        bool _pingReady;
        bool _shutdownReady;
        bool _peerReleased;
        bool _handshake;
        bool _upgraded;
        bool _rejected;
        unsigned _status;
        Pt::Http::WebSocketMessage::Type _type;
        Pt::Http::WebSocket* _limitSocket;
        Pt::Http::Client* _limitClient;
        Pt::Net::TcpSocket* _keepalivePeer;
        char _raw[512];
        DeferredCloseService* _deferredCloseService;
        Pt::System::Timer* _ioWait;
};

Pt::Unit::RegisterTest<WebSocketTest> register_HttpWebSocketTest;

namespace Pt {

namespace Http {

class OriginValidatorTest : public Unit::TestSuite
{
    public:
        OriginValidatorTest()
        : Unit::TestSuite("Pt::Http::OriginValidatorTest")
        {
            registerMethod("EmptyList", *this, &OriginValidatorTest::EmptyList);
            registerMethod("MatchingOrigin", *this, &OriginValidatorTest::MatchingOrigin);
            registerMethod("UnmatchedOrigin", *this, &OriginValidatorTest::UnmatchedOrigin);
            registerMethod("EmptyOrigin", *this, &OriginValidatorTest::EmptyOrigin);
            registerMethod("Required", *this, &OriginValidatorTest::Required);
            registerMethod("MultipleHeaders", *this, &OriginValidatorTest::MultipleHeaders);
            registerMethod("NullOrigin", *this, &OriginValidatorTest::NullOrigin);
            registerMethod("Origins", *this, &OriginValidatorTest::Origins);
            registerMethod("Defaults", *this, &OriginValidatorTest::Defaults);
            registerMethod("SameOrigin", *this, &OriginValidatorTest::SameOrigin);
            registerMethod("MalformedOrigin", *this, &OriginValidatorTest::MalformedOrigin);
            registerMethod("HostFields", *this, &OriginValidatorTest::HostFields);
            registerMethod("Policy", *this, &OriginValidatorTest::Policy);
        }

        void EmptyList()
        {
            OriginValidator validator;
            validator.setSameOrigin(false);
            checkOrigin(validator, 0, true);
            checkOrigin(validator, "https://any.test", true);
            checkOrigin(validator, "null", true);
            validator.setRequired(false);
            checkOrigin(validator, 0, true);
        }

        void MatchingOrigin()
        {
            OriginValidator validator;
            validator.addOrigin("https://first.test");
            validator.addOrigin("https://example.test");
            checkOrigin(validator, "https://first.test", true);
            checkOrigin(validator, "https://example.test", true);
            checkOrigin(validator, "HTTPS://EXAMPLE.TEST", true);
        }

        void UnmatchedOrigin()
        {
            OriginValidator validator;
            validator.addOrigin("https://example.test");
            checkOrigin(validator, "https://other.test", false, 403);
            checkOrigin(validator, "https://example.test/path", false, 403);
            checkOrigin(validator, "https://example.test, https://other.test", false, 403);
            validator.setRequired(false);
            checkOrigin(validator, "https://other.test", false, 403);
        }

        void EmptyOrigin()
        {
            const bool flags[] = {true, false};
            for(bool sameOrigin : flags)
            {
                for(bool required : flags)
                {
                    OriginValidator validator;
                    validator.setSameOrigin(sameOrigin);
                    validator.setRequired(required);
                    checkOrigin(validator, "", false, 400, "example.test");
                    validator.addOrigin("https://example.test");
                    checkOrigin(validator, "", false, 400, "example.test");
                }
            }
        }

        void Required()
        {
            OriginValidator validator;
            PT_UNIT_ASSERT(validator.isRequired());
            validator.addOrigin("https://example.test");
            checkOrigin(validator, 0, false, 403);
            validator.setRequired(false);
            PT_UNIT_ASSERT( ! validator.isRequired() );
            checkOrigin(validator, 0, true);
            validator.setRequired(true);
            PT_UNIT_ASSERT(validator.isRequired());
            checkOrigin(validator, 0, false, 403);
        }

        void MultipleHeaders()
        {
            const bool flags[] = {true, false};
            for(bool sameOrigin : flags)
            {
                for(bool required : flags)
                {
                    OriginValidator validator;
                    validator.setSameOrigin(sameOrigin);
                    validator.setRequired(required);
                    checkMultiple(validator, "https://example.test");
                    checkMultiple(validator, "https://other.test");
                    checkMultiple(validator, "");
                    validator.addOrigin("https://example.test");
                    checkMultiple(validator, "https://example.test");
                    checkMultiple(validator, "https://other.test");
                }
            }
        }

        void NullOrigin()
        {
            OriginValidator validator;
            validator.addOrigin("https://example.test");
            checkOrigin(validator, "null", false, 403);
            validator.setRequired(false);
            checkOrigin(validator, "null", false, 403);
            validator.addOrigin("null");
            checkOrigin(validator, "null", true);
        }

        void Origins()
        {
            OriginValidator validator;
            PT_UNIT_ASSERT_THROW(validator.addOrigin(""), std::invalid_argument);
            validator.addOrigin("https://example.test");
            std::vector<std::string> snapshot = validator.origins();
            PT_UNIT_ASSERT_EQUALS(snapshot.size(), std::size_t(1));
            PT_UNIT_ASSERT_EQUALS(snapshot[0], "https://example.test");
            snapshot[0] = "https://changed.test";
            checkOrigin(validator, "https://example.test", true);
            validator.clearOrigins();
            PT_UNIT_ASSERT(validator.origins().empty());
            PT_UNIT_ASSERT_EQUALS(snapshot.size(), std::size_t(1));
            checkOrigin(validator, 0, false, 403);
            checkOrigin(validator, "https://other.test", false, 403, "example.test");
            checkOrigin(validator, "https://example.test", true, 202, "example.test");
            validator.setSameOrigin(false);
            checkOrigin(validator, 0, true);
            checkOrigin(validator, "https://other.test", true);
        }

        void Defaults()
        {
            OriginValidator validator;
            PT_UNIT_ASSERT(validator.isSameOrigin());
            PT_UNIT_ASSERT(validator.isRequired());
            PT_UNIT_ASSERT(validator.origins().empty());
            checkOrigin(validator, "https://example.test", true, 202, "example.test");
            checkOrigin(validator, "https://other.test", false, 403, "example.test");
            checkOrigin(validator, 0, false, 403, "example.test");
            validator.setRequired(false);
            checkOrigin(validator, 0, true, 202, "example.test");
            checkOrigin(validator, "https://other.test", false, 403, "example.test");
        }

        void SameOrigin()
        {
            struct Match
            {
                const char* origin;
                const char* host;
                bool accepted;
            };
            const Match matches[] = {
                {"https://example.test", "example.test", true},
                {"http://example.test", "example.test", true},
                {"http://example.test:8080", "example.test:8080", true},
                {"https://example.test", "example.test:443", true},
                {"http://example.test", "example.test:80", true},
                {"https://EXAMPLE.test", "example.test", true},
                {"HTTPS://example.test", "EXAMPLE.test", true},
                {"https://example.test:443", "example.test", true},
                {"http://example.test:80", "example.test", true},
                {"ws://example.test", "example.test", true},
                {"WS://example.test", "example.test:80", true},
                {"wss://example.test", "example.test", true},
                {"WSS://example.test", "example.test:443", true},
                {"https://other.test", "example.test", false},
                {"https://example.test:8443", "example.test", false},
                {"http://example.test:8080", "example.test", false},
                {"http://example.test:8080", "example.test:8081", false},
                {"http://example.test", "example.test:443", false},
                {"https://example.test", "example.test:80", false},
                {"https://example.test.evil.test", "example.test", false},
                {"https://evilexample.test", "example.test", false},
                {"https://[::1]", "[::1]", true},
                {"https://[::1]", "[::1]:443", true},
                {"http://[::1]:8080", "[::1]:8080", true},
                {"http://[::1]:8080", "[::1]:8081", false},
                {"http://[::2]:8080", "[::1]:8080", false},
                {"https://[2001:DB8::1]", "[2001:db8::1]", true},
                {"https://[::1]", "[::2]", false},
                {"https://[::1]:8443", "[::1]", false},
                {"https://[::1]", "[0:0:0:0:0:0:0:1]", false},
                {"https://example.test:0", "example.test:0", true},
                {"https://example.test:65535", "example.test:65535", true},
                {"https://example.test:00443", "example.test:443", true},
                {"https://example.test:65979", "example.test:443", false}
            };
            for(const Match& match : matches)
            {
                OriginValidator validator;
                const unsigned status = match.accepted ? 202u : 403u;
                checkOrigin(validator, match.origin, match.accepted, status, match.host);
            }
        }

        void MalformedOrigin()
        {
            const char* origins[] = {
                "null", "ftp://example.test", "example.test", "https:/example.test",
                "https://", "https://example.test/", "https://example.test/path",
                "https://example.test?query", "https://example.test?",
                "https://example.test#fragment", "https://example.test#",
                "https://user@example.test", "https://@example.test",
                "https://example.test:", "https://example.test:+443",
                "https://example.test:443x", "https://example.test:65536",
                "https://[::1", "https://[gg::1]", "https://example.test other.test"
            };
            for(const char* origin : origins)
            {
                OriginValidator validator;
                checkOrigin(validator, origin, false, 403, "example.test");
                validator.addOrigin(origin);
                checkOrigin(validator, origin, true, 202, "example.test");
            }
        }

        void HostFields()
        {
            const char* hosts[] = {
                0, "", "example.test:", "example.test:443x", "example.test:65536",
                "example.test/path", "example.test?", "example.test#",
                "user@example.test", "example.test other.test", "[::1"
            };
            for(const char* host : hosts)
            {
                OriginValidator validator;
                checkOrigin(validator, "https://example.test", false, 403, host);
                validator.addOrigin("HTTPS://EXAMPLE.TEST");
                checkOrigin(validator, "https://example.test", true, 202, host);
            }

            OriginValidator validator;
            checkOrigin(validator, "https://example.test", false, 403,
                        "example.test", "example.test");
            checkOrigin(validator, "https://example.test", false, 403,
                        "example.test", "other.test");
            checkOrigin(validator, "https://example.test", false, 403,
                        0, 0, "example.test");
            checkOrigin(validator, "https://example.test", false, 403,
                        "internal.test", 0, "example.test");
            validator.addOrigin("https://example.test");
            checkOrigin(validator, "https://example.test", true, 202,
                        "example.test", "other.test");
            checkOrigin(validator, "https://example.test", true, 202,
                        "internal.test", 0, "example.test");
        }

        void Policy()
        {
            OriginValidator validator;
            validator.addOrigin("https://other.test");
            checkOrigin(validator, "https://example.test", true, 202, "example.test");
            checkOrigin(validator, "HTTPS://OTHER.TEST", true, 202, "example.test");
            validator.setSameOrigin(false);
            PT_UNIT_ASSERT( ! validator.isSameOrigin() );
            checkOrigin(validator, "https://example.test", false, 403, "example.test");
            checkOrigin(validator, "https://other.test", true, 202, "example.test");
            checkOrigin(validator, 0, false, 403, "example.test");
            validator.setRequired(false);
            checkOrigin(validator, 0, true, 202, "example.test");
            checkOrigin(validator, "https://example.test", false, 403, "example.test");
            validator.setRequired(true);
            validator.clearOrigins();
            checkOrigin(validator, 0, true, 202, "example.test");
            checkOrigin(validator, "null", true, 202, "example.test");
            checkOrigin(validator, "invalid origin", true, 202, "example.test");
            validator.setSameOrigin(true);
            PT_UNIT_ASSERT(validator.isSameOrigin());
            checkOrigin(validator, 0, false, 403, "example.test");
            checkOrigin(validator, "https://example.test", true, 202, "example.test");
            validator.addOrigin("https://example.test:8443");
            checkOrigin(validator, "https://example.test:8443", true, 202, "example.test");
        }

    private:
        void checkOrigin(OriginValidator& validator, const char* origin,
                         bool accepted, unsigned status = 202, const char* host = 0,
                         const char* secondHost = 0, const char* forwardedHost = 0)
        {
            System::MainLoop loop;
            Client client(loop);
            if(origin)
                client.request().header().add("Origin", origin);
            if(host)
                client.request().header().add("hOsT", host);
            if(secondHost)
                client.request().header().add("Host", secondHost);
            if(forwardedHost)
                client.request().header().add("X-Forwarded-Host", forwardedHost);

            client.reply().setStatus(202, "Accepted");
            client.reply().header().set("X-Test", "retained");
            client.reply().body() << "retained";
            PT_UNIT_ASSERT_EQUALS(validator.validate(client.request(), client.reply()), accepted);
            PT_UNIT_ASSERT_EQUALS(client.reply().statusCode(), status);
            PT_UNIT_ASSERT(client.reply().header().isSet("X-Test", "retained"));
            std::string body;
            client.reply().body() >> body;
            PT_UNIT_ASSERT_EQUALS(body, "retained");
        }

        void checkMultiple(OriginValidator& validator, const char* second)
        {
            System::MainLoop loop;
            Client client(loop);
            client.request().header().add("Origin", "https://example.test");
            client.request().header().add("oRiGiN", second);
            client.request().header().add("Host", "example.test");
            PT_UNIT_ASSERT( ! validator.validate(client.request(), client.reply()) );
            PT_UNIT_ASSERT_EQUALS(client.reply().statusCode(), 400u);
        }
};

Unit::RegisterTest<OriginValidatorTest> registerOriginValidatorTest;

} // namespace Http

} // namespace Pt
