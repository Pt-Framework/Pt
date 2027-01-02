/*
 * Copyright (C) 2011-2027 by Marc Boris Duerner
 * SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
 */

#ifndef Pt_Http_ServerImpl_h
#define Pt_Http_ServerImpl_h

#include "Connection.h"

#include <Pt/Http/Api.h>
#include <Pt/Http/Request.h>
#include <Pt/Http/Reply.h>
#include <Pt/Http/Server.h>
#include <Pt/Http/Service.h>
#include <Pt/Http/Stream.h>
#include <Pt/Ssl/Context.h>
#include <Pt/Net/TcpServer.h>
#include <Pt/System/MainLoop.h>
#include <Pt/System/Selectable.h>
#include <Pt/System/Yield.h>
#include <Pt/System/Thread.h>
#include <Pt/System/Mutex.h>
#include <Pt/System/Condition.h>
#include <Pt/Connectable.h>
#include <Pt/Signal.h>

#include <exception>
#include <vector>
#include <deque>
#include <string>
#include <cstddef>
#include <cassert>

namespace Pt {

namespace Http {

class Authorization;
class Channel;
class Responder;
class Servlet;
class ServerImpl;
class ServerSession;
class ServerThread;
class ServerWorker;

class ServerSession : public Pt::Connectable
{
    enum State
    {
        OnBeginRequest,
        OnReadRequest,
        OnBeginReply,
        OnWriteReply
    };

    public:
        ServerSession(ServerImpl& server, Net::TcpServer& tcpServer);

        ~ServerSession();

        void setSecure(Ssl::Context& ctx)
        { _conn->setSecure(ctx); }

        void setTimeout(std::size_t timeout)
        { _conn->setTimeout(timeout); }

        void setKeepAliveTimeout(std::size_t timeout)
        { _conn->setKeepAliveTimeout(timeout); }

        void setMaxReadSize(std::size_t maxSize)
        { _conn->setMaxReadSize(maxSize); }

        void beginServe(System::EventLoop& loop);

        Signal<ServerSession&>& finished()
        { return _finished; }

        Servlet* servlet() const
        { return _servlet; }

        ServerImpl& server()
        { return _server; }

        void setFinished(bool isDone);

    protected:
        void releaseResponder();

        void releaseChannel();

        void onRequestReceived(Request& req);

        void onAuthorization(Authorization& auth);

        void onRequest(MessageProgress progress);

        void onReplySent(Reply& r);

        void onClosed(Connection& conn);

        void replyError();

    private:
        ServerImpl& _server;
        State       _state;
        Authorization* _auth;
        Servlet* _servlet;
        Responder* _responder;
        Channel* _channel;
        Connection* _conn;
        Request _request;
        Reply _reply;
        bool _isReply;
        MessageProgress _requestProgress;
        Signal<ServerSession&> _finished;
};

class ServerWorker : public Pt::Connectable
{
    public:
        ServerWorker();

        ~ServerWorker();

        void setActive(System::EventLoop& loop);

        void serve(ServerSession* session);

        void removeServlet(Servlet& servlet);

        bool isServletIdle(Servlet& servlet) const;

        void clear();

    private:
        void onSessionFinished(ServerSession& session);

        void onRelease();

    private:
        System::Yield _release;
        std::vector<ServerSession*> _sessions;
        std::vector<ServerSession*> _closingSessions;
};

class ServerThread : private NonCopyable
{
    public:
        ServerThread();

        ~ServerThread();

        void setSecure(Ssl::Context& ctx);

        void serve(ServerSession* session);

        void stop();

        void removeServlet(Servlet& servlet);

        bool isServletIdle(Servlet& servlet);

    private:
        class Serve : private Pt::System::Selectable
        {
            public:
                explicit Serve(ServerThread& thread);

                ~Serve();

                void setActive(Pt::System::EventLoop& loop)
                { Selectable::setActive(loop); }

                void cancel()
                { Selectable::cancel(); }

                void push(ServerSession* session);

            protected:
                virtual void onCancel();

                virtual bool onRun();

            private:
                ServerThread& _thread;
                System::Mutex _mutex;
                std::deque<ServerSession*> _sessions;
        };

        class Invoke : private Pt::System::Selectable
        {
            public:
                typedef void (ServerThread::*Method)();

                explicit Invoke(ServerThread& thread);

                ~Invoke();

                void setActive(Pt::System::EventLoop& loop)
                { Selectable::setActive(loop); }

                void run(Method method);

            protected:
                virtual void onCancel();

                virtual bool onRun();

            private:
                ServerThread& _thread;
                System::Mutex _mutex;
                System::Condition _cond;
                Method _method;
                bool _done;
                std::exception_ptr _exception;
        };

        void onServe(ServerSession* session);

        void onRemoveServlet();

        void onIsServletIdle();

        void onStop();

    private:
        Pt::System::MainLoop _loop;
        ServerWorker _worker;
        Serve _serve;
        Invoke _invoke;

        bool _ssl;
        Ssl::Context _sslctx;

        Servlet* _servlet;
        bool _isServletIdle;

        Pt::System::AttachedThread _thread;
};

class ServerImpl : public Connectable
                 , private NonCopyable
{
    public:
        ServerImpl();

        ~ServerImpl();

        System::EventLoop* loop()
        { return _serverSocket.loop(); }

        void setActive(System::EventLoop& eventLoop)
        {
            _serverSocket.setActive(eventLoop);
            _worker.setActive(eventLoop);
        }

        std::size_t timeout() const
        { return _timeout; }

        void setTimeout(std::size_t ms)
        { _timeout = ms; }

        void setSecure(Ssl::Context& ctx)
        { _sslctx = &ctx; }

        std::size_t maxThreads() const
        { return _maxThreads; }

        void setMaxThreads(std::size_t m)
        { _maxThreads = m; }

        std::size_t keepAliveTimeout() const
        { return _keepAliveTimeout; }

        void setKeepAliveTimeout(std::size_t ms)
        { _keepAliveTimeout = ms; }

        std::size_t maxRequestSize() const
        { return _maxRequestSize; }

        void setMaxRequestSize(std::size_t maxSize)
        { _maxRequestSize = maxSize; }

        void listen(const Pt::Net::Endpoint& addr, const Net::TcpServerOptions& opts);

        void cancel();

        void addServlet(Servlet& servlet);

        void removeServlet(Servlet& servlet);

        void shutdownServlet(Servlet& servlet, bool shutdown);

        bool isServletIdle(Servlet& servlet);

        Servlet* getServlet(const Request& request);

    private:
        void onAccept(Net::TcpServer& server);

    private:
        struct ServletListEntry
        {
            explicit ServletListEntry(Servlet* srv)
            : _servlet(srv)
            , _shutdown(false)
            {}

            Servlet* servlet()
            { return _servlet; }

            bool isShutdown() const
            { return _shutdown; }

            void setShutdown(bool shutdown)
            { _shutdown = shutdown; }

            Servlet* _servlet;
            bool _shutdown;
        };

        Net::TcpServer _serverSocket;
        ServerWorker _worker;
        Ssl::Context* _sslctx;
        std::vector<ServerThread*> _serverThreads;
        std::size_t _useWorker;
        std::size_t _maxThreads;
        std::size_t _timeout;
        std::size_t _keepAliveTimeout;
        std::size_t _maxRequestSize;
        System::ReadWriteMutex _serviceMutex;
        typedef std::vector<ServletListEntry> ServletList;
        ServletList _servlets;
};

} // namespace Http

} // namespace Pt

#endif
