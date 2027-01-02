/*
 * Copyright (C) 2011-2027 by Marc Boris Duerner
 * SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
 */

#include "ServerImpl.h"

#include <Pt/SmartPtr.h>
#include <Pt/Http/Servlet.h>
#include <Pt/Http/Service.h>
#include <Pt/Http/Responder.h>
#include <Pt/Http/Authorizer.h>
#include <Pt/Http/HttpError.h>
#include <Pt/System/Logger.h>

#include <algorithm>
#include <limits>
#include <cassert>

PT_LOG_DEFINE("Pt.Http.Server")

namespace Pt {

namespace Http {

ServerSession::ServerSession(ServerImpl& server, Net::TcpServer& tcpServer)
: _server(server)
, _state(OnBeginRequest)
, _auth(0)
, _servlet(0)
, _responder(0)
, _channel(0)
, _conn(new Connection())
, _request(*_conn)
, _reply(*_conn)
, _isReply(false)
{
    _conn->accept(tcpServer);

    _request.inputReceived() += Pt::slot(*this, &ServerSession::onRequestReceived);
    _reply.outputSent() += Pt::slot(*this, &ServerSession::onReplySent);
}


ServerSession::~ServerSession()
{
    releaseResponder();

    if(_auth)
    {
        assert(_servlet);
        assert(_servlet->authorizer());
        _servlet->authorizer()->cancelAuthorization(_auth);
        _auth = 0;
        _servlet = 0;
    }

    delete _conn;
    _conn = 0;

    releaseChannel();
}


void ServerSession::releaseResponder()
{
    PT_LOG_TRACE("ServerSession::releaseResponder " << _responder);

    if( _responder )
    {
        assert(_servlet);
        _servlet->service()->releaseResponder(_responder);

        _responder = 0;

        if( ! _channel )
            _servlet = 0;
    }
}


void ServerSession::releaseChannel()
{
    PT_LOG_TRACE("ServerSession::releaseChannel " << _channel);
    if( _channel )
    {
        assert(_servlet);
        _servlet->service()->releaseChannel(_channel);
        _channel = 0;
        _servlet = 0;
    }
}


void ServerSession::beginServe(System::EventLoop& loop)
{
    PT_LOG_TRACE("ServerSession::beginServe");

    _conn->setActive(loop);

    _reply.clear();
    _request.clear();
    _request.beginReceive();
}


void ServerSession::onRequestReceived(Request& req)
{
    PT_LOG_TRACE("ServerSession::onRequestReceived");

    try
    {
        _requestProgress = _request.endReceive();

        if( _requestProgress.header() )
        {
            PT_LOG_DEBUG("received request header");

            assert(_servlet == 0);
            _servlet = _server.getServlet(_request);
            if( ! _servlet )
            {
                _reply.setStatus(Reply::NotFound, "Not found");
                _reply.beginSend();
                return;
            }

            if( ! _servlet->validate(_request, _reply) )
            {
                if( _reply.statusCode() < 300 )
                    _reply.setStatus(Reply::Forbidden, "Forbidden");

                if( ! _reply.isSending() )
                    _reply.beginSend(true);

                _servlet = 0;
                return;
            }

            Authorizer* authorizer = _servlet->authorizer();
            if( authorizer )
            {
                PT_LOG_DEBUG("authorization required");

                bool granted = false;
                _auth = authorizer->beginAuthorize(_request, _reply, granted);
                if(_auth)
                {
                    PT_LOG_DEBUG("authorization started");
                    _auth->beginAuthorize(_request, _reply);
                    _auth->finished() += Pt::slot(*this, &ServerSession::onAuthorization);
                    return;
                }

                if( ! granted )
                {
                    PT_LOG_DEBUG("access immediately denied");

                    if( ! _reply.isSending() )
                        _reply.beginSend(true);

                    _servlet = 0;
                    return;
                }

                PT_LOG_DEBUG("access immediately granted");
            }
        }

        onRequest(_requestProgress);
    }
    catch(const HttpError& e)
    {
        PT_LOG_WARN("EXCEPTION: " << e.what());

        replyError();
        _finished.send(*this);
    }
    catch(const System::IOError& e)
    {
        // this also catches keep-alive timeouts

        PT_LOG_WARN("EXCEPTION: " << e.what());
        _finished.send(*this);
    }
}


void ServerSession::onAuthorization(Authorization& auth)
{
    PT_LOG_TRACE("ServerSession::onAuthorization");

    try
    {
        bool granted = _servlet->authorizer()->endAuthorization(_auth);
        _auth = 0;

        if( ! granted )
        {
            PT_LOG_DEBUG("request not granted");

            if( ! _reply.isSending() )
                _reply.beginSend(true);

            _servlet = 0;
        }
        else
        {
            onRequest(_requestProgress);
        }
    }
    catch(const HttpError& e)
    {
        PT_LOG_WARN("EXCEPTION: " << e.what());

        replyError();
        _finished.send(*this);
    }
    catch(const System::IOError& e)
    {
        PT_LOG_WARN("EXCEPTION: " << e.what());
        _finished.send(*this);
    }
}


void ServerSession::onRequest(MessageProgress progress)
{
    PT_LOG_TRACE("ServerSession::onRequest");

    try
    {
        if( progress.header() )
        {
            PT_LOG_DEBUG("received request header");

            const MessageHeader& header = _request.header();
            const bool http11 = header.versionMajor() > 1
                || (header.versionMajor() == 1 && header.versionMinor() >= 1);

            if( http11 && ! header.has("Host") )
            {
                PT_LOG_WARN("missing Host field");
                throw HttpError("invalid HTTP message");
            }

            _state = OnBeginRequest;

            assert(_responder == 0);
            _responder = _servlet->service()->getResponder( _request );
            assert(_responder);

            _responder->setSession(*this);
            _responder->beginRequest( _request, _reply, *_conn->loop() );
            return;
        }

        if( progress.body() )
        {
            PT_LOG_DEBUG("received request body");

            _state = OnReadRequest;

            if( ! _responder )
            {
                // request was interrupted and remaining body will be ignored
                PT_LOG_DEBUG("ignoring request body");
                _request.discard();

                if( ! progress.finished() )
                {
                    PT_LOG_DEBUG("reading discarded request");
                    _request.beginReceive();
                }
                else
                {
                    _request.clear();
                }
            }
            else
            {
                _responder->readRequest( _request, _reply, *_conn->loop() );
                return;
            }
        }

        if( progress.finished() )
        {
            if( ! _conn->isConnected() )
            {
                PT_LOG_DEBUG("not connected anymore");
                _finished.send(*this);
                return;
            }

            if(_responder)
            {
                PT_LOG_DEBUG("request body finished, begin reply");

                _state = OnBeginReply;

                _responder->beginReply(_request, _reply, *_conn->loop());
                return;
            }

            // if there is no responder, the reply was finished before the request was
            // read completely. In this case the remaining request will be ignored
        }

        PT_LOG_DEBUG("continue reading request");
        _request.beginReceive();
    }
    catch(const HttpError& e)
    {
        PT_LOG_WARN("EXCEPTION: " << e.what());

        replyError();
        _finished.send(*this);
    }
    catch(const System::IOError& e)
    {
        PT_LOG_WARN("EXCEPTION: " << e.what());
        _finished.send(*this);
    }
}


void ServerSession::onReplySent(Reply& r)
{
    PT_LOG_TRACE("ServerSession::onReplySent");

    try
    {
        MessageProgress progress = _reply.endSend();

        if( ! progress.finished() )
        {
            PT_LOG_DEBUG("continue writing reply");
            bool finished = _reply.isFinished();
            _reply.beginSend(finished);
            return;
        }

        if( _reply.isFinished() )
        {
            PT_LOG_DEBUG("reply finished");

            if( r.statusCode() == Reply::SwitchingProtocols )
            {
                PT_LOG_DEBUG("upgrade connection");

                const char* upgradeHeader = _request.header().get("Upgrade");
                const std::string protocol = upgradeHeader ? upgradeHeader : "";

                _conn->setTimeout(Connection::WaitInfinite);
                _conn->setKeepAliveTimeout(Connection::WaitInfinite);

                Stream& stream = _conn->openStream(protocol);
                Service* service = _servlet ? _servlet->service() : 0;

                if(service)
                {
                    try
                    {
                        _channel = service->upgrade(stream, _request, _reply);
                    }
                    catch(const std::exception& e)
                    {
                        PT_LOG_WARN("upgrade failed (" << protocol << "): " << e.what());
                    }
                }

                releaseResponder();
                _reply.clear();
                _request.clear();

                if( ! _channel || ! _channel->isOpen() )
                {
                    if( ! _conn->streams().empty() )
                        _conn->closeStream( *_conn->streams().back() );
                    else
                        _conn->close();

                    releaseChannel();
                    _servlet = 0;

                    _finished.send(*this);
                    return;
                }

                _conn->closed() += Pt::slot(*this, &ServerSession::onClosed);
                return;
            }

            releaseResponder();

            _reply.clear();
            _request.clear();

            if( _conn == 0 || ! _conn->isConnected() )
            {
                PT_LOG_DEBUG("not connected anymore");
                _finished.send(*this);
                return;
            }

            _request.beginReceive();
            return;
        }

        // reply chunks are written while reading request
        //
        // TODO: is this still possible?
        //
        //  probably need setReady(Input|Output|Done) ?
        //
        //  - read part of request
        //  - write part of reply
        //  - switch back to read next part of request
        //  - switch back to write next part of reply

        // TODO: same as _request->isFinished()
        if( ! _requestProgress.finished() )
        {
            PT_LOG_DEBUG("continuing request");
            _request.beginReceive();
            return;
        }

        PT_LOG_DEBUG("continuing reply");
        _reply.discard();

        _state = OnWriteReply;

        assert(_responder);
        _responder->writeReply(_request, _reply, *_conn->loop());

    }
    catch(const System::IOError& e) // TODO: HttpError is also an IOError
    {
        PT_LOG_WARN("EXCEPTION: " << e.what());
        _finished.send(*this);
    }
}


void ServerSession::onClosed(Connection&)
{
    PT_LOG_TRACE("ServerSession::onClosed");
    _finished.send(*this);
}


void ServerSession::setFinished(bool isFinished)
{
    if(_state == OnBeginRequest || _state == OnReadRequest)
    {
        if(isFinished)
        {
            _request.discard();
            _reply.beginSend(true);
            return;
        }

        if( ! _request.isFinished() )
        {
            _request.beginReceive();
            return;
        }

        _state = OnBeginReply;
        _responder->beginReply( _request, _reply, *_conn->loop() );
        return;
    }

    if(_state == OnBeginReply || _state == OnWriteReply)
    {
        _reply.beginSend(isFinished);
        return;
    }
}


void ServerSession::replyError()
{
    _reply.clear();

    _reply.setStatus(Reply::BadRequest, "Bad Request");
    _reply.header().set("Content-Type", "text/plain");
    _reply.header().set("Connection", "close");
    _reply.body() << "Error 400: Bad Request.";

    _reply.beginSend(true);
}


ServerWorker::ServerWorker()
{
    _release.ready() += Pt::slot(*this, &ServerWorker::onRelease);
}


ServerWorker::~ServerWorker()
{
    clear();
}


void ServerWorker::setActive(System::EventLoop& loop)
{
    _release.setActive(loop);
}


void ServerWorker::serve(ServerSession* session)
{
    System::EventLoop* loop = _release.loop();
    if( ! loop )
    {
        delete session;
        throw std::logic_error("http server has no event loop");
    }

    _sessions.push_back(session);

    session->finished() += Pt::slot(*this, &ServerWorker::onSessionFinished);
    session->beginServe(*loop);
}


void ServerWorker::removeServlet(Servlet& servlet)
{
    std::vector<ServerSession*>::iterator it = _sessions.begin();
    while( it != _sessions.end() )
    {
        ServerSession* session = *it;
        if( session->servlet() == &servlet )
        {
            _closingSessions.push_back(session);
            it = _sessions.erase(it);
        }
        else
        {
            ++it;
        }
    }

    onRelease();
}


bool ServerWorker::isServletIdle(Servlet& servlet) const
{
    std::vector<ServerSession*>::const_iterator it;
    for( it = _sessions.begin(); it != _sessions.end(); ++it )
    {
        if( (*it)->servlet() == &servlet )
            return false;
    }

    for( it = _closingSessions.begin(); it != _closingSessions.end(); ++it )
    {
        if( (*it)->servlet() == &servlet )
            return false;
    }

    return true;
}


void ServerWorker::clear()
{
    _release.cancel();

    while( ! _sessions.empty() )
    {
        ServerSession* session = _sessions.back();
        _sessions.pop_back();
        delete session;
    }

    onRelease();
}


void ServerWorker::onSessionFinished(ServerSession& session)
{
    std::vector<ServerSession*>::iterator it =
        std::find(_sessions.begin(), _sessions.end(), &session);

    if( it == _sessions.end() )
        return;

    _closingSessions.reserve(_closingSessions.size() + 1);
    _closingSessions.push_back(&session);
    _sessions.erase(it);

    if( _release.loop() )
        _release.run();
}


void ServerWorker::onRelease()
{
    while( ! _closingSessions.empty() )
    {
        ServerSession* session = _closingSessions.back();
        _closingSessions.pop_back();
        delete session;
    }
}


ServerThread::Serve::Serve(ServerThread& thread)
: _thread(thread)
{
}


ServerThread::Serve::~Serve()
{
    cancel();
}


void ServerThread::Serve::push(ServerSession* session)
{
    System::MutexLock lock(_mutex);
    _sessions.push_back(session);
    lock.unlock();

    post();
}


void ServerThread::Serve::onCancel()
{
    System::MutexLock lock(_mutex);

    while( ! _sessions.empty() )
    {
        ServerSession* session = _sessions.front();
        _sessions.pop_front();
        lock.unlock();

        delete session;
        lock.lock();
    }
}


bool ServerThread::Serve::onRun()
{
    System::MutexLock lock(_mutex);

    while( ! _sessions.empty() )
    {
        ServerSession* session = _sessions.front();
        _sessions.pop_front();
        lock.unlock();

        _thread.onServe(session);
        lock.lock();
    }

    return true;
}


ServerThread::Invoke::Invoke(ServerThread& thread)
: _thread(thread)
, _method(0)
, _done(false)
{
}


ServerThread::Invoke::~Invoke()
{
    cancel();
}


void ServerThread::Invoke::run(Method method)
{
    System::MutexLock lock(_mutex);

    _method = method;
    _done = false;
    _exception = std::exception_ptr();
    lock.unlock();

    post();

    lock.lock();

    while( ! _done )
        _cond.wait(lock);

    _method = 0;

    std::exception_ptr ex = _exception;
    _exception = std::exception_ptr();
    lock.unlock();

    if(ex)
        std::rethrow_exception(ex);
}


void ServerThread::Invoke::onCancel()
{
    System::MutexLock lock(_mutex);

    if(_method && ! _done)
    {
        _done = true;
        _cond.signal();
    }
}


bool ServerThread::Invoke::onRun()
{
    System::MutexLock lock(_mutex);

    if( ! _method || _done )
        return true;

    Method method = _method;
    lock.unlock();

    std::exception_ptr ex;

    try
    {
        (_thread.*method)();
    }
    catch(...)
    {
        ex = std::current_exception();
    }

    lock.lock();

    _exception = ex;
    _done = true;
    _cond.signal();

    return true;
}


ServerThread::ServerThread()
: _serve(*this)
, _invoke(*this)
, _ssl(false)
, _servlet(0)
, _isServletIdle(false)
, _thread(_loop)
{
    _worker.setActive(_loop);
    _serve.setActive(_loop);
    _invoke.setActive(_loop);

    _thread.start();
}


ServerThread::~ServerThread()
{
    stop();
}


void ServerThread::setSecure(Ssl::Context& ctx)
{
    _sslctx.assign(ctx);
    _ssl = true;
}


void ServerThread::serve(ServerSession* session)
{
    _serve.push(session);
}


void ServerThread::stop()
{
    if( _thread.isJoinable() )
    {
        _invoke.run(&ServerThread::onStop);
        _thread.join();
    }

    _serve.cancel();
    _worker.clear();
}


void ServerThread::removeServlet(Servlet& servlet)
{
    _servlet = &servlet;
    _invoke.run(&ServerThread::onRemoveServlet);
}


bool ServerThread::isServletIdle(Servlet& servlet)
{
    _servlet = &servlet;
    _isServletIdle = false;
    _invoke.run(&ServerThread::onIsServletIdle);
    return _isServletIdle;
}


void ServerThread::onServe(ServerSession* session)
{
    if(_ssl)
        session->setSecure(_sslctx);

    _worker.serve(session);
}


void ServerThread::onRemoveServlet()
{
    _worker.removeServlet(*_servlet);
}


void ServerThread::onIsServletIdle()
{
    _isServletIdle = _worker.isServletIdle(*_servlet);
}


void ServerThread::onStop()
{
    _serve.cancel();
    _worker.clear();
    _loop.exit();
}


ServerImpl::ServerImpl()
: _sslctx(0)
, _useWorker(0)
, _maxThreads(1)
, _timeout(30000)
, _keepAliveTimeout(30000)
, _maxRequestSize( std::numeric_limits<std::size_t>::max() )
{
    _serverSocket.connectionPending() += Pt::slot(*this, &ServerImpl::onAccept);
}


ServerImpl::~ServerImpl()
{
    this->cancel();

    while( ! _servlets.empty() )
    {
        _servlets.front().servlet()->detach();
    }
}


void ServerImpl::listen(const Pt::Net::Endpoint& addr,
                        const Net::TcpServerOptions& opts)
{
    std::vector<ServerThread*>::iterator thread;
    for(thread = _serverThreads.begin(); thread != _serverThreads.end(); ++thread)
    {
        (*thread)->stop();
        delete *thread;
    }

    _serverThreads.clear();

    _serverSocket.listen(addr, opts);
    _serverSocket.beginAccept();

    for(std::size_t n = 1; n < _maxThreads; ++n)
    {
        ServerThread* st = new ServerThread();

        if(_sslctx)
            st->setSecure(*_sslctx);

        _serverThreads.push_back(st);
    }

    _useWorker = _serverThreads.size();
}


void ServerImpl::cancel()
{
    _serverSocket.cancel();

    std::vector<ServerThread*>::iterator threadIt;
    for(threadIt = _serverThreads.begin(); threadIt != _serverThreads.end(); ++threadIt)
    {
        (*threadIt)->stop();
        delete *threadIt;
    }

    _serverThreads.clear();

    _worker.clear();
}


void ServerImpl::addServlet(Servlet& servlet)
{
    System::WriteLock serviceLock(_serviceMutex);
    ServletListEntry entry(&servlet);
    _servlets.push_back(entry);
}


void ServerImpl::removeServlet(Servlet& servlet)
{
    // remove the servlet from the list, so no new connection can use it
    System::WriteLock serviceLock(_serviceMutex);

    ServletList::iterator it;
    for(it = _servlets.begin(); it != _servlets.end(); ++it)
    {
        if(it->servlet() == &servlet)
        {
            _servlets.erase(it);
            break;
        }
    }

    serviceLock.unlock();

    // close all sessions in this thread which use the servlet
    _worker.removeServlet(servlet);

    // close all sessions in the worker threads which use the servlet
    std::vector<ServerThread*>::iterator threadIt;
    for(threadIt = _serverThreads.begin(); threadIt != _serverThreads.end(); ++threadIt)
    {
        // returns when all sessions using the servlet are closed
        (*threadIt)->removeServlet(servlet);
    }

    //NOTE: in case of an exception, terminate the worker thread
}


void ServerImpl::shutdownServlet(Servlet& servlet, bool shutdown)
{
    System::WriteLock serviceLock(_serviceMutex);

    ServletList::iterator it;
    for(it = _servlets.begin(); it != _servlets.end(); ++it)
    {
        if(it->servlet() == &servlet)
        {
            it->setShutdown(shutdown);
            break;
        }
    }
}


bool ServerImpl::isServletIdle(Servlet& servlet)
{
    if( ! _worker.isServletIdle(servlet) )
        return false;

    std::vector<ServerThread*>::iterator thread;
    for(thread = _serverThreads.begin(); thread != _serverThreads.end(); ++thread)
    {
        if( ! (*thread)->isServletIdle(servlet) )
            return false;
    }

    return true;
}


Servlet* ServerImpl::getServlet(const Request& request)
{
    System::ReadLock serviceLock(_serviceMutex);

    for(ServletList::iterator it = _servlets.begin(); it != _servlets.end(); ++it)
    {
        if( it->isShutdown() )
            continue;

        if( ! it->servlet()->isMapped(request) )
            continue;

        PT_LOG_INFO("serving: " << request.url());
        return it->servlet();
    }

    PT_LOG_WARN("not found: " << request.url());
    return 0;
}


void ServerImpl::onAccept(Net::TcpServer& server)
{
    PT_LOG_TRACE("Server::onAccept");

    // TODO: we should only pass the TcpSocket to the worker thread so that
    // a ServerSession can be constructed with an event loop there

    Pt::AutoPtr<ServerSession> session( new ServerSession(*this, server) );

    PT_LOG_DEBUG("session timeouts: " << _timeout << ", " << _keepAliveTimeout);
    session->setTimeout(_timeout);
    session->setKeepAliveTimeout(_keepAliveTimeout);
    session->setMaxReadSize(_maxRequestSize);

    if( _useWorker < _serverThreads.size() ) // worker thread
    {
        _serverThreads[_useWorker]->serve( session.release() );
        ++_useWorker;
    }
    else // this thread
    {
        if(_sslctx)
            session->setSecure(*_sslctx);

        _worker.serve( session.release() );
        _useWorker = 0;
    }

    _serverSocket.beginAccept();
}

} // namespace Http

} // namespace Pt
