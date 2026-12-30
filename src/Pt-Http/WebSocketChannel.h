/* Copyright (C) 2015 by Laurentiu-Gheorghe Crisan
   Copyright (C) 2026 by Marc Boris Duerner
   SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
*/

#ifndef PT_HTTP_WEBSOCKETCHANNEL_H
#define PT_HTTP_WEBSOCKETCHANNEL_H

#include <Pt/Http/Channel.h>
#include <Pt/Http/WebSocketMessage.h>
#include "WebSocketBuffer.h"
#include <Pt/Connectable.h>
#include <Pt/IOError.h>
#include <Pt/Signal.h>
#include <Pt/System/Timer.h>
#include <Pt/System/Random.h>
#include <exception>
#include <string>
#include <cstddef>

namespace Pt {

namespace Http {

class Stream;

/** @internal Message engine of one upgraded HTTP stream.
*/
class WebSocketChannel : public Channel
                       , public Connectable
{
    public:
        WebSocketChannel();

        ~WebSocketChannel();

        static std::string getAcceptKey(const std::string& key);

        std::string createKey();

        void setMaxMessageSize(std::size_t maxSize);

        void setIdleTimeout(std::size_t ms);

        void setPingInterval(std::size_t ms);

        void setPingTimeout(std::size_t ms);

        void setCloseTimeout(std::size_t ms);

        void open(Stream& stream, bool clientMask);

        WebSocketMessage& incoming()
        { return _receive.message(); }

        WebSocketMessage& outgoing()
        { return _send.message(); }

        void beginSend(bool finished);

        WebSocketProgress endSend();

        void beginReceive();

        WebSocketProgress endReceive();

        void beginPing(const char* payload, std::size_t n);

        void endPing();

        void beginShutdown(unsigned code, const std::string& reason);

        void endShutdown();

        unsigned closeCode() const
        { return _close.closeCode(); }

        const std::string& closeReason() const
        { return _close.closeReason(); }

        Signal<>& inputReady()
        { return _receive.ready(); }

        Signal<>& outputReady()
        { return _send.ready(); }

        Signal<const std::string&>& pong()
        { return _pongReceived; }

        Signal<>& pingReady()
        { return _ping.ready(); }

        Signal<>& shutdownReady()
        { return _close.ready(); }

        Signal<>& peerClosed()
        { return _close.peerClosed(); }

        Signal<>& released()
        { return _released; }

    protected:
        virtual void onClose();

        virtual void onRelease();

    private:
        class Sentry;

        class Timeout
        {
            public:
                Timeout(std::size_t ms = 0)
                : _ms(ms)
                { }

                void setDuration(std::size_t ms)
                { _ms = ms; }

                std::size_t duration() const
                { return _ms; }

                void setActive(System::EventLoop& loop)
                { _timer.setActive(loop); }

                void detach()
                { _timer.detach(); }

                void start()
                {
                    _timer.stop();
                    if(_ms != 0)
                        _timer.start(_ms);
                }

                void stop()
                { _timer.stop(); }

                bool isStarted() const
                { return _timer.isStarted(); }

                Signal<>& timeout()
                { return _timer.timeout(); }

            private:
                System::Timer _timer;
                std::size_t   _ms;
        };

        class Operation
        {
            public:
                Operation()
                : _state(Closed)
                , _stopped(false)
                { }

                virtual ~Operation()
                { }

                bool isIdle() const
                { return _state == Idle; }

                bool isPending() const
                { return _state == Pending; }

                bool isReady() const
                { return _state == Ready; }

                bool isClosed() const
                { return _state == Closed; }

                bool isStopped() const
                { return _stopped; }

                Signal<>& ready()
                { return _ready; }

                void open()
                {
                    _state = Idle;
                    _stopped = false;
                    _error = std::exception_ptr();
                }

                void stop()
                {
                    _stopped = true;
                }

                void close()
                {
                    _state = Closed;
                    _stopped = false;
                    _error = std::exception_ptr();
                }

                void begin()
                {
                    _state = Pending;
                    _error = std::exception_ptr();
                }

                void setFinished()
                {
                    if(_state != Pending)
                        return;

                    _state = Ready;
                }

                void setFailed(std::exception_ptr error)
                {
                    if(_state != Pending)
                        return;

                    _error = error;
                    _state = Ready;
                }

                void notify()
                {
                    _ready.send();
                }

                void end()
                {
                    _state = Idle;

                    if(_error)
                    {
                        std::exception_ptr error = _error;
                        _error = std::exception_ptr();
                        std::rethrow_exception(error);
                    }
                }

            private:
                enum State
                {
                    Closed,
                    Idle,
                    Pending,
                    Ready
                };

                Signal<>           _ready;
                State              _state;
                bool               _stopped;
                std::exception_ptr _error;
        };

        class Output : public Operation
        {
            public:
                const Frame& frame() const
                { return _frame; }

                void write(std::streambuf& sb, bool masking,
                           System::Random& random) const;

                virtual void onSent();

                virtual void onFailed(std::exception_ptr error);

            protected:
                Frame _frame;
        };

        class Input : public Operation
        {
            public:
                bool wantsInput() const
                { return ! isStopped() && ! isClosed() && isPending(); }

                virtual void onFrame(const Frame& frame) = 0;

                virtual void onFailed(std::exception_ptr error);
        };

        class Receive : public Input
        {
            public:
                explicit Receive(WebSocketChannel& channel);

                WebSocketMessage& message()
                { return _message; }

                void open(WebSocketBuffer& wsbuf);

                void close();

                void begin();

                WebSocketProgress end();

                void stop();

                virtual void onFrame(const Frame& frame);

            private:
                WebSocketChannel& _channel;
                WebSocketBuffer*  _wsbuf;
                WebSocketMessage  _message;
                WebSocketProgress _progress;
        };

        class CloseHandshake;

        class CloseInput : public Input
        {
            public:
                explicit CloseInput(CloseHandshake& handshake);

                virtual void onFrame(const Frame& frame);

                virtual void onFailed(std::exception_ptr error);

            private:
                CloseHandshake& _handshake;
        };

        class CloseOutput : public Output
        {
            public:
                explicit CloseOutput(CloseHandshake& handshake);

                bool isSent() const
                { return _sent; }

                void open();

                void close();

                void set(unsigned code, const char* reason, std::size_t len);

                virtual void onSent();

                virtual void onFailed(std::exception_ptr error);

            private:
                CloseHandshake& _handshake;
                bool            _sent;
                char            _buf[Frame::MaxControlPayload];
        };

        class CloseHandshake : public Operation
                             , public Connectable
        {
            public:
                explicit CloseHandshake(WebSocketChannel& channel);

                unsigned closeCode() const
                { return _closeCode; }

                const std::string& closeReason() const
                { return _closeReason; }

                Signal<>& peerClosed()
                { return _peerClosed; }

                void setCloseTimeout(std::size_t ms);

                void attach(System::EventLoop& loop);

                void open();

                void close();

                void begin();

                void end();

                void onPeerClose(const Frame& frame);

                void onCloseSent();

                void onCloseFailed(std::exception_ptr error);

                void onProtocolError(bool receiveFailed,
                                     std::exception_ptr error,
                                     unsigned code);

                void onInputError(std::exception_ptr error);

                void onOutputError();

                void onAbort();

            private:
                enum State
                {
                    Open,       // exchanging messages
                    CloseSent,  // local close handshake, still reading
                    Finish,     // protocol over, last close may still write
                    Done,       // handshake complete, stream still bound
                    Closed      // stream unbound
                };

                void setCloseCode(unsigned code, const char* reason = 0,
                                  std::size_t reasonLen = 0);

                bool finish(unsigned code, const char* reason,
                            std::size_t reasonLen, bool keepClose);

                void complete();

            private:
                WebSocketChannel&  _channel;
                State              _state;
                unsigned           _closeCode;
                std::string        _closeReason;
                Timeout            _closeTimeout;
                std::exception_ptr _shutdownError;
                Signal<>           _peerClosed;
        };

        class Send : public Output
        {
            public:
                explicit Send(WebSocketChannel& channel);

                WebSocketMessage& message()
                { return _message; }

                void open();

                void close();

                void begin(bool finished);

                WebSocketProgress end();

                virtual void onSent();

            private:
                WebSocketChannel& _channel;
                WebSocketMessage  _message;
                WebSocketProgress _progress;
                bool              _inMessage;
                bool              _frameFin;
                std::size_t       _frameSize;
        };

        class PingInput : public Input
        {
            public:
                explicit PingInput(WebSocketChannel& channel);

                virtual void onFrame(const Frame& frame);

            private:
                WebSocketChannel& _channel;
        };

        class PongInput : public Input
        {
            public:
                explicit PongInput(WebSocketChannel& channel);

                virtual void onFrame(const Frame& frame);

            private:
                WebSocketChannel& _channel;
        };

        class Ping : public Output
        {
            public:
                explicit Ping(WebSocketChannel& channel);

                void begin(const char* payload, std::size_t n);

                void end();

            private:
                WebSocketChannel& _channel;
                char              _buf[Frame::MaxControlPayload];
        };

        class AutoPing : public Output
        {
            public:
                AutoPing();

                virtual void onSent();

                virtual void onFailed(std::exception_ptr error);
        };

        class Pong : public Output
        {
            public:
                void set(const char* data, std::size_t n);

                virtual void onSent();

                virtual void onFailed(std::exception_ptr error);

            private:
                char _buf[Frame::MaxControlPayload];
        };

        class KeepAlive : public Connectable
        {
            public:
                explicit KeepAlive(WebSocketChannel& channel);

                void attach(System::EventLoop& loop);

                void start();

                void stop();

                void close();

                void setIdleTimeout(std::size_t ms);

                void setPingInterval(std::size_t ms);

                void setPingTimeout(std::size_t ms);

                void onActivity();

                void onReceiveStarted();

                void onPingStarted();

                void onPong();

            private:
                void onPingDelay();

                void onExpired();

            private:
                WebSocketChannel& _channel;
                bool              _active;
                Timeout           _idleTimeout;
                Timeout           _pingDelay;
                Timeout           _pingTimeout;
        };

    private:
        std::exception_ptr inputFailure() const
        { return _inputFailure; }

        Input* activeInput();

        void beginInput();

        void onInput();

        void onInputFrame(const Frame& frame);

        void onInputError(std::exception_ptr error);

        std::exception_ptr outputFailure() const
        { return _outputFailure; }

        void beginOutput(Output& out);

        void onOutput();

        void onOutputError(Output* failed, std::exception_ptr error);

        void onDataReceived();

        void onPingReceived(const Frame& frame);

        void onPongReceived(const std::string& payload);

        bool onAutoPing();

        void onAbort();

        bool onSendClose(unsigned code);

        bool onCloseFinished(bool keepClose);

    private:
        static const std::size_t MaxOpcodes = 16;
        static const std::size_t MaxOutputSlots = 5;

        Sentry*                    _sentry;
        bool                       _clientMask;
        System::Random             _random;

        WebSocketBuffer            _wsbuf;
        std::size_t                _maxMessageSize;
        Input*                     _inputs[MaxOpcodes];
        bool                       _inputPending;
        std::exception_ptr         _inputFailure;

        Output*                    _activeOutput;
        Output*                    _outputQueue[MaxOutputSlots];
        std::size_t                _outputCount;
        std::exception_ptr         _outputFailure;

        KeepAlive                  _keepAlive;
        CloseHandshake             _close;
        Receive                    _receive;
        Send                       _send;
        Ping                       _ping;
        AutoPing                   _autoPing;
        Pong                       _pong;
        PingInput                  _pingIn;
        PongInput                  _pongIn;
        CloseInput                 _closeIn;
        CloseOutput                _closeOut;
        Signal<const std::string&> _pongReceived;
        Signal<>                   _released;
};

} // namespace Http

} // namespace Pt

#endif
