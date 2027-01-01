/*
 * Copyright (C) 2006 - 2009 by Marc Boris Duerner
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * As a special exception, you may use this file as part of a free
 * software library without restriction. Specifically, if other files
 * instantiate templates or use macros or inline functions from this
 * file, or you compile this file and link it with other files to
 * produce an executable, this file does not by itself cause the
 * resulting executable to be covered by the GNU General Public
 * License. This exception does not however invalidate any other
 * reasons why the executable file might be covered by the GNU Library
 * General Public License.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 */

#include "Pt/Unit/Assertion.h"
#include "Pt/Unit/TestSuite.h"
#include "Pt/Unit/RegisterTest.h"
#include "Pt/Http/Server.h"
#include "Pt/Http/Client.h"
#include "Pt/Http/Authorizer.h"
#include "Pt/Http/Authenticator.h"
#include "Pt/Http/Request.h"
#include "Pt/Http/Reply.h"
#include "Pt/Http/Service.h"
#include "Pt/Http/Servlet.h"
#include <Pt/Http/Validator.h>
#include "Pt/Http/Responder.h"
#include "Pt/Net/TcpSocket.h"
#include "Pt/System/MainLoop.h"
#include "Pt/System/Timer.h"
#include "Pt/System/Logger.h"
#include <string>
#include <iterator>
#include <list>

#include <Pt/Ssl/Context.h>
#include <Pt/Ssl/CertificateStore.h>
#include "../../Pt-Ssl/tests/Pkcs12Data.h"

class EchoQueryResponder : public Pt::Http::Responder
{
    public:
        EchoQueryResponder(Pt::Http::Service& s)
        : Pt::Http::Responder(s)
        {}

        void onBeginRequest(Pt::Http::Request& request, Pt::Http::Reply& reply,
                            Pt::System::EventLoop& loop)
        {
            setReady(false);
        }

        void onReadRequest(Pt::Http::Request& request, Pt::Http::Reply& reply,
                             Pt::System::EventLoop& loop)
        {
            setReady(false);
        }

        void onBeginReply(const Pt::Http::Request& request, Pt::Http::Reply& reply,
                            Pt::System::EventLoop& loop)
        {
          return onWriteReply(request, reply, loop);
        }

        void onWriteReply(const Pt::Http::Request& request, Pt::Http::Reply& reply,
                            Pt::System::EventLoop& loop)
        {
            reply.body() << request.qparams();
            setReady(true);
        }
};

typedef Pt::Http::BasicService<EchoQueryResponder> EchoQueryService;

/*
class WebSocketResponder : public Pt::Http::Responder
{
    public:
        WebSocketResponder(WebSocketService& s)
            : Pt::Http::Responder(s)
        {}

        virtual void onBeginRequest(Pt::Http::Request& request, Pt::Http::Reply& reply, Pt::System::EventLoop& loop)
        {
        }

        virtual void onReadRequest(Pt::Http::Request& request, Pt::Http::Reply& reply, Pt::System::EventLoop& loop)
        {
        }

        virtual void onBeginReply(const Pt::Http::Request& request, Pt::Http::Reply& reply, Pt::System::EventLoop& loop)
        {
            onWriteReply(request, reply, loop);
        }

        virtual void onWriteReply(const Pt::Http::Request& request, Pt::Http::Reply& reply, Pt::System::EventLoop& loop)
        {
            reply.setStatus(101, "Switching Protocols");
            reply.header().setUpgrade();
            reply.header().set("Upgrade", "websocket");
            reply.header().set("Connection", "Upgrade");
            reply.header().set("Sec-WebSocket-Accept", "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=");
            reply.beginSend(true);
        }

*/

class Counter
{
    public:
        Counter()
        : _n(1)
        { }

        int count()
        {
            return _n++;
        }

    private:
        int _n;
};

class HelloResponder : public Pt::Http::Responder
                     , public Pt::Connectable
{
    public:
        HelloResponder(Pt::Http::Service& s, Counter& c)
        : Pt::Http::Responder(s)
        , _counter(c)
        {
        }

        virtual void onBeginRequest(Pt::Http::Request& request, Pt::Http::Reply& reply,
                                    Pt::System::EventLoop& loop)
        {
          _request = &request;
          _reply = &reply;
          _loop = &loop;

          return onReadRequest(request, reply, loop);
        }

        virtual void onReadRequest(Pt::Http::Request& request, Pt::Http::Reply& reply,
                                   Pt::System::EventLoop& loop)
        {
          _timer.setActive(loop);
          _timer.timeout() += Pt::slot(*this, &HelloResponder::onTimeout);
          _timer.start(200);

          //onTimeout();
        }

        void onTimeout()
        {
          _timer.stop();

          char body[64] = {};
          _request->body().readsome( body, sizeof(body) );

          setReady(false);
        }

        virtual void onBeginReply(const Pt::Http::Request& request, Pt::Http::Reply& reply,
                                  Pt::System::EventLoop& loop)
        {
          return onWriteReply(request, reply, loop);
        }

        virtual void onWriteReply(const Pt::Http::Request& request, Pt::Http::Reply& reply,
                                  Pt::System::EventLoop& loop)
        {
            _timer.timeout().disconnect();
            _timer.timeout() += Pt::slot(*this, &HelloResponder::onTimeout2);
            _timer.start(200);

            //onTimeout2();
        }

        void onTimeout2()
        {
          _timer.stop();
          _reply->body() << "Hello World #" << _counter.count();

          setReady(true);
        }

    private:
        Counter&                _counter;
        Pt::System::Timer       _timer;
        Pt::Http::Request*      _request;
        Pt::Http::Reply*        _reply;
        Pt::System::EventLoop*  _loop;
};


class HelloService : public Pt::Http::Service
{
    public:
        HelloService()
        {}

        virtual Pt::Http::Responder* onGetResponder(const Pt::Http::Request&)
        {
            return new HelloResponder(*this, _counter);
        }

        virtual void onReleaseResponder(Pt::Http::Responder* r)
        {
            delete r;
        }

    private:
        Counter _counter;
};


class ChunkedResponder : public Pt::Http::Responder
{
    public:
        ChunkedResponder(Pt::Http::Service& s)
        : Pt::Http::Responder(s)
        , _chunks(5)
        {}

        virtual void onBeginRequest(Pt::Http::Request& request, Pt::Http::Reply& reply,
                                    Pt::System::EventLoop& loop)
        {
            _chunks = 5;
            setReady(false);
        }

        virtual void onReadRequest(Pt::Http::Request& request, Pt::Http::Reply& reply,
                                   Pt::System::EventLoop& loop)
        {
            setReady(false);
        }

        virtual void onBeginReply(const Pt::Http::Request& request, Pt::Http::Reply& reply,
                                  Pt::System::EventLoop& loop)
        {
            return onWriteReply(request, reply, loop);
        }

        virtual void onWriteReply(const Pt::Http::Request& request, Pt::Http::Reply& reply,
                                  Pt::System::EventLoop& loop)
        {
            reply.body() << "Chunk" << _chunks--;

            bool isDone = _chunks == 0;
            setReady(isDone);
        }

    private:
        unsigned _chunks;
};

typedef Pt::Http::BasicService<ChunkedResponder> ChunkedService;


class ServerTest : public Pt::Unit::TestSuite
                 , public Pt::Connectable
{
    public:
        ServerTest()
        : Pt::Unit::TestSuite("ServerTest")
        , _loop(0)
        , _mixedSocket(0)
        , _workerReplies(0)
        , _authent("test-realm")
        {
            Pt::System::Logger::setLogLevel("Pt", Pt::System::Error);

            _authent.setUser( Pt::Http::Credential("testo", "testpwd") );

            registerMethod( "NotFound", *this, &ServerTest::NotFound);
#ifdef PT_HTTP_WITH_SSL
            registerMethod( "NotFoundHttps", *this, &ServerTest::NotFoundHttps);
#endif
            registerMethod( "BasicAuthentication", *this, &ServerTest::BasicAuthentication);
            registerMethod( "ReplyWithBody", *this, &ServerTest::ReplyWithBody);
            registerMethod( "ChunkedReply", *this, &ServerTest::ChunkedReply);
            registerMethod( "PipelinedRequests", *this,  &ServerTest::PipelinedRequests);
            registerMethod( "MaxRequestSize", *this, &ServerTest::MaxRequestSize);
            registerMethod( "MixedBodyFraming", *this, &ServerTest::MixedBodyFraming);
            registerMethod( "QueryString", *this, &ServerTest::QueryString);
            registerMethod( "HostHttp10", *this, &ServerTest::HostHttp10);
            registerMethod( "HostPresent", *this, &ServerTest::HostPresent);
            registerMethod( "HostMissing", *this, &ServerTest::HostMissing);
            registerMethod( "HostEmpty", *this, &ServerTest::HostEmpty);
            registerMethod( "HostDuplicate", *this, &ServerTest::HostDuplicate);
            registerMethod( "WorkerThreads", *this, &ServerTest::WorkerThreads);
        }

        ~ServerTest()
        {
            delete _mixedSocket;
            delete _loop;
        }

        void setUp()
        {
            _reply.clear();
            _workerReplies = 0;

            _chunks.clear();
            _chunks.push_back("ChunkA");
            _chunks.push_back("ChunkB");
            _chunks.push_back("ChunkC");
            _chunks.push_back("ChunkD");
            _chunks.push_back("ChunkE");

            _loop = new Pt::System::MainLoop();
            _mixedSocket = new Pt::Net::TcpSocket();

            _exitTimer.setActive(*_loop);
//            _exitTimer.start(10000);
            _exitTimer.timeout() += Pt::slot(*_loop, &Pt::System::EventLoop::exit);
        }

        void tearDown()
        {
            delete _mixedSocket;
            _mixedSocket = 0;

            delete _loop;
            _loop = 0;
        }

        void MaxRequestSize()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8001);
            HelloService service;

            Pt::Http::Server server(*_loop, ep);
            server.setMaxRequestSize(5);

            Pt::Http::MapUrl mapurl("/test", service);
            server.addServlet(mapurl);

            Pt::Http::Client client(*_loop);
            client.setHost(ep);
            client.replyReceived() += Pt::slot(*this, &ServerTest::onMaxRequestSizeReply);
            client.request().setUrl("/test");
            client.request().body() << "Hello World";
            client.beginReceive();

            _loop->run();
            PT_UNIT_ASSERT_EQUALS(client.reply().statusCode(), 400);
        }

        void HostHttp10()
        {
            Pt::Http::Server server(*_loop, Pt::Net::Endpoint("127.0.0.1", 8001));
            HelloService service;
            Pt::Http::MapUrl mapurl("/test", service);
            server.addServlet(mapurl);

            beginHostRequest("GET /test HTTP/1.0\r\n\r\n");
            _loop->run();
            PT_UNIT_ASSERT(_mixedReply.find("200") != std::string::npos);
        }

        void HostPresent()
        {
            Pt::Http::Server server(*_loop, Pt::Net::Endpoint("127.0.0.1", 8001));
            HelloService service;
            Pt::Http::MapUrl mapurl("/test", service);
            server.addServlet(mapurl);

            beginHostRequest("GET /test HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
            _loop->run();
            PT_UNIT_ASSERT(_mixedReply.find("200") != std::string::npos);
        }

        void HostMissing()
        {
            Pt::Http::Server server(*_loop, Pt::Net::Endpoint("127.0.0.1", 8001));
            HelloService service;
            Pt::Http::MapUrl mapurl("/test", service);
            server.addServlet(mapurl);

            beginHostRequest("GET /test HTTP/1.1\r\n\r\n");
            _loop->run();
            PT_UNIT_ASSERT(_mixedReply.find("400") != std::string::npos);
        }

        void HostEmpty()
        {
            Pt::Http::Server server(*_loop, Pt::Net::Endpoint("127.0.0.1", 8001));
            HelloService service;
            Pt::Http::MapUrl mapurl("/test", service);
            server.addServlet(mapurl);

            beginHostRequest("GET /test HTTP/1.1\r\nHost:\r\n\r\n");
            _loop->run();
            PT_UNIT_ASSERT(_mixedReply.find("400") != std::string::npos);
        }

        void HostDuplicate()
        {
            Pt::Http::Server server(*_loop, Pt::Net::Endpoint("127.0.0.1", 8001));
            HelloService service;
            Pt::Http::MapUrl mapurl("/test", service);
            server.addServlet(mapurl);

            beginHostRequest("GET /test HTTP/1.1\r\nHost: a\r\nHost: b\r\n\r\n");
            _loop->run();
            PT_UNIT_ASSERT(_mixedReply.find("400") != std::string::npos);
        }

        void beginHostRequest(const std::string& request)
        {
            _mixedRequest = request;
            _mixedWritten = 0;
            _mixedReply.clear();
            _mixedSocket->connected() += Pt::slot(*this, &ServerTest::onHostConnected);
            _mixedSocket->setActive(*_loop);
            _mixedSocket->beginConnect(Pt::Net::Endpoint("127.0.0.1", 8001));
        }

        void onHostConnected(Pt::Net::TcpSocket& socket)
        {
            socket.endConnect();
            socket.outputReady() += Pt::slot(*this, &ServerTest::onHostWritten);
            socket.beginWrite(_mixedRequest.data() + _mixedWritten,
                              _mixedRequest.size() - _mixedWritten);
        }

        void onHostWritten(Pt::System::IODevice& device)
        {
            _mixedWritten += device.endWrite();
            if(_mixedWritten < _mixedRequest.size())
            {
                device.beginWrite(_mixedRequest.data() + _mixedWritten,
                                  _mixedRequest.size() - _mixedWritten);
                return;
            }

            device.inputReady() += Pt::slot(*this, &ServerTest::onHostRead);
            device.beginRead(_mixedBuffer, sizeof(_mixedBuffer));
        }

        void onHostRead(Pt::System::IODevice& device)
        {
            const std::size_t n = device.endRead();
            if(n == 0)
            {
                _loop->exit();
                return;
            }

            _mixedReply.append(_mixedBuffer, n);
            if(_mixedReply.find("\r\n\r\n") != std::string::npos)
            {
                _loop->exit();
                return;
            }

            device.beginRead(_mixedBuffer, sizeof(_mixedBuffer));
        }

        void MixedBodyFraming()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8001);
            HelloService service;

            Pt::Http::Server server(*_loop, ep);
            Pt::Http::MapUrl mapurl("/test", service);
            server.addServlet(mapurl);

            _mixedSocket->connected() += Pt::slot(*this, &ServerTest::onMixedConnected);
            _mixedSocket->setActive(*_loop);
            _mixedSocket->beginConnect(ep);

            _loop->run();

            PT_UNIT_ASSERT(_mixedReply.find("400") != std::string::npos);
            PT_UNIT_ASSERT(_mixedReply.find("Connection: close") != std::string::npos);
        }

        void onMixedConnected(Pt::Net::TcpSocket& socket)
        {
            socket.endConnect();

            _mixedRequest =
                "POST /test HTTP/1.1\r\n"
                "Host: 127.0.0.1\r\n"
                "Content-Length: 5\r\n"
                "Transfer-Encoding: chunked\r\n"
                "\r\n"
                "0\r\n"
                "\r\n";
            _mixedWritten = 0;
            _mixedReply.clear();

            socket.outputReady() += Pt::slot(*this, &ServerTest::onMixedWritten);
            socket.beginWrite(_mixedRequest.data() + _mixedWritten,
                              _mixedRequest.size() - _mixedWritten);
        }

        void onMixedWritten(Pt::System::IODevice& device)
        {
            _mixedWritten += device.endWrite();
            if(_mixedWritten < _mixedRequest.size())
            {
                device.beginWrite(_mixedRequest.data() + _mixedWritten,
                                  _mixedRequest.size() - _mixedWritten);
                return;
            }

            device.inputReady() += Pt::slot(*this, &ServerTest::onMixedRead);
            device.beginRead(_mixedBuffer, sizeof(_mixedBuffer));
        }

        void onMixedRead(Pt::System::IODevice& device)
        {
            const std::size_t n = device.endRead();
            if(n == 0)
            {
                _loop->exit();
                return;
            }

            _mixedReply.append(_mixedBuffer, n);
            if(_mixedReply.find("\r\n\r\n") != std::string::npos)
            {
                _loop->exit();
                return;
            }

            device.beginRead(_mixedBuffer, sizeof(_mixedBuffer));
        }

        void onMaxRequestSizeReply(Pt::Http::Client& client)
        {
            Pt::Http::MessageProgress progress = client.endReceive();

            if( progress.finished() )
            {
                _loop->exit();
                return;
            }

            client.beginReceive();
        }

        void PipelinedRequests()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8001);

            HelloService service;
            Pt::Http::MapUrl mapurl("/test", service);

            Pt::Http::Server server(*_loop, ep);
            server.addServlet(mapurl);
            server.setKeepAliveTimeout(999999);
            server.setTimeout(999999);


            Pt::Http::Client client(*_loop);
            client.setHost(ep);
            client.requestSent() += Pt::slot(*this, &ServerTest::onPipelinedSent);
            client.replyReceived() += Pt::slot(*this, &ServerTest::onPipelinedReceived);
            client.request().header().setKeepAlive();
            client.request().setUrl("/test");
            client.request().header().set("foo", "bar");
            PT_UNIT_ASSERT(client.request().header().has("foo") );
            client.beginSend(true);

            _loop->run();
            PT_UNIT_ASSERT_EQUALS(client.reply().statusCode(), 200);
            PT_UNIT_ASSERT_EQUALS(_reply, "Hello World #1Hello World #2");
        }

        void onPipelinedSent(Pt::Http::Client& client)
        {
            Pt::Http::MessageProgress progress = client.endSend();
            if( ! progress.finished() )
            {
                client.beginSend(true);
                return;
            }

            if( ! client.request().header().has("foo2") )
            {
                client.request().header().set("foo2", "bar2");
                client.beginSend(true);
                return;
            }

            client.beginReceive();
        }

        void onPipelinedReceived(Pt::Http::Client& client)
        {
            Pt::Http::MessageProgress progress = client.endReceive();

            if( progress.header() )
            {
                PT_UNIT_ASSERT_EQUALS(client.reply().statusCode(), 200);
            }

            if(progress.body())
            {
                while ( client.reply().body().rdbuf()->in_avail() )
                {
                    _reply += client.reply().body().get();
                }
            }

            if( progress.finished() )
            {
                if( _reply == "Hello World #1Hello World #2")
                {
                    _loop->exit();
                    return;
                }
            }

            client.beginReceive();
        }

        void NotFound()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8001);

            Pt::Http::Server server(*_loop, ep);

            Pt::Http::Client client(*_loop);
            client.setHost(ep);
            client.replyReceived() += Pt::slot(*this, &ServerTest::onNotFoundReceived);
            client.request().setUrl("/index.html");
            client.request().header().set("foo", "bar");
            client.beginReceive();

            _loop->run();
        }

        void onNotFoundReceived(Pt::Http::Client& client)
        {
            Pt::Http::MessageProgress progress = client.endReceive();

            if( progress.header() )
            {
                PT_UNIT_ASSERT_EQUALS(client.reply().statusCode(), 404);
            }

            if( progress.body() )
                while ( client.reply().body().rdbuf()->in_avail() )
                    _reply += client.reply().body().get();

            if( progress.finished() )
            {
                PT_UNIT_ASSERT_EQUALS(client.reply().statusCode(), 404);
                _loop->exit();
                return;
            }

            client.beginReceive();
        }

        void NotFoundHttps()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8001);

            Pt::Ssl::Context serverCtx;
            setupSslServerContext(serverCtx);

            // NOTE: enable this to cause a server side handshake failure
            //serverCtx.setProtocol(Pt::Ssl::TLSv1);

            // start HTTP server
            Pt::Http::Server server(*_loop);
            server.setSecure(serverCtx);
            server.listen(ep);

            Pt::Ssl::Context clientContext;
            setupSslClientContext(clientContext);

            // start HTTP client
            Pt::Http::Client client(*_loop);
            client.setHost(ep);
            client.setSecure(clientContext);
            client.replyReceived() += Pt::slot(*this, &ServerTest::onNotFoundReceived);
            client.request().setUrl("/index.html");
            client.request().header().set("foo", "bar");
            client.beginReceive();

            _loop->run();

            PT_UNIT_ASSERT_EQUALS(client.reply().statusCode(), 404);
        }

        static void setupSslClientContext(Pt::Ssl::Context& ctx)
        {
            Pt::Ssl::CertificateStore store;
            store.loadPkcs12(reinterpret_cast<const char*>(clientPkcs12), sizeof(clientPkcs12), "123");
            store.loadPkcs12(reinterpret_cast<const char*>(caPkcs12), sizeof(caPkcs12), "123");

            ctx.setVerifyMode(Pt::Ssl::TryVerify);

            const Pt::Ssl::Certificate* clientCert = store.findCertificate("Atlantis Mainframe");
            PT_UNIT_ASSERT( clientCert);
            ctx.setIdentity( *clientCert );

            const Pt::Ssl::Certificate* clientCA = store.findCertificate("SGC Certificate Authority");
            PT_UNIT_ASSERT( clientCA);
            ctx.addCACertificate(*clientCA);
        }

        static void setupSslServerContext(Pt::Ssl::Context& ctx)
        {
            Pt::Ssl::CertificateStore store;
            store.loadPkcs12(reinterpret_cast<const char*>(serverPkcs12), sizeof(serverPkcs12), "123");
            store.loadPkcs12(reinterpret_cast<const char*>(caPkcs12), sizeof(caPkcs12), "123");

            ctx.setVerifyMode(Pt::Ssl::AlwaysVerify);

            const Pt::Ssl::Certificate* servCert = store.findCertificate("SGC Mainframe");
            PT_UNIT_ASSERT( servCert );
            ctx.setIdentity( *servCert );

            const Pt::Ssl::Certificate* servCA = store.findCertificate("SGC Certificate Authority");
            PT_UNIT_ASSERT( servCA );
            ctx.addCACertificate(*servCA);
        }

        void BasicAuthentication()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8001);

            Pt::Http::Server server(*_loop, ep);

            HelloService service;
            Pt::Http::MapUrl mapurl("/test", service, _authent);
            server.addServlet(mapurl);

            Pt::Http::Client client(*_loop);
            client.setHost(ep);
            client.replyReceived() += Pt::slot(*this, &ServerTest::onBasicAuthenticationReceived);
            client.request().setUrl("/test");
            client.beginReceive();

            _loop->run();
            PT_UNIT_ASSERT_EQUALS(client.reply().statusCode(), 200);
            PT_UNIT_ASSERT_EQUALS(_reply, "Authorization Required Hello World #1");
        }

        void onBasicAuthenticationReceived(Pt::Http::Client& client)
        {
            Pt::Http::MessageProgress progress = client.endReceive();

            if( progress.header() )
            {
                if( client.reply().statusCode() == Pt::Http::Reply::Unauthorized)
                {
                    PT_UNIT_ASSERT(client.reply().header().has("WWW-Authenticate"));

                    Pt::Http::Authenticator auth;
                    auth.setCredential("test-realm", Pt::Http::Credential("testo", "testpwd"));
                    bool authOk = auth.authenticate(client.request(), client.reply());
                    PT_UNIT_ASSERT(authOk);

                    _reply += client.reply().statusText();
                    _reply += ' ';
                }
            }

            if( progress.body() )
                while ( client.reply().body().rdbuf()->in_avail() )
                    _reply += client.reply().body().get();

            if( progress.finished() )
            {
                if( client.reply().statusCode() == 200 )
                {
                    _loop->exit();
                    return;
                }

                PT_UNIT_ASSERT_EQUALS(_reply, "Authorization Required ");
            }

            client.beginReceive();
        }

        void ReplyWithBody()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8001);

            HelloService service;
            Pt::Http::Server server(*_loop, ep);

            Pt::Http::MapUrl mapurl("/test", service);
            server.addServlet(mapurl);

            Pt::Http::Client client(*_loop);
            client.setHost(ep);
            client.replyReceived() += Pt::slot(*this, &ServerTest::onHelloReceived);
            client.request().setUrl("/test");
            client.request().header().set("foo", "bar");
            client.request().header().set("Content-Length", "9");
            client.request().header().set("Transfer-Encoding", "chunked");
            client.request().body() << "Hello";
            client.beginReceive();

            _loop->run();
            PT_UNIT_ASSERT_EQUALS(client.reply().statusCode(), 200);
            PT_UNIT_ASSERT_EQUALS(_reply, "Hello World #1");
        }

        void onHelloReceived(Pt::Http::Client& client)
        {
            Pt::Http::MessageProgress progress = client.endReceive();

            if( progress.header() )
            {
                PT_UNIT_ASSERT_EQUALS(client.reply().statusCode(), 200);
                PT_UNIT_ASSERT_EQUALS(client.reply().header().contentLength(),
                                      static_cast<std::size_t>(14));
                PT_UNIT_ASSERT( ! client.reply().header().has("Transfer-Encoding") );
            }

            if( progress.body() )
                while ( client.reply().body().rdbuf()->in_avail() )
                    _reply += client.reply().body().get();

            if( progress.finished() )
            {
                _loop->exit();
                return;
            }

            client.beginReceive();
        }

        void QueryString()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8001);

            EchoQueryService service;

            Pt::Http::Server server(*_loop, ep);

            Pt::Http::MapUrl mapurl("/test", service);
            server.addServlet(mapurl);

            Pt::Http::Client client(*_loop);
            client.setHost(ep);
            client.replyReceived() += Pt::slot(*this, &ServerTest::onQueryStringReceived);
            client.request().setUrl("/test");
            client.request().setQParams("a=4&b=Hello");
            client.beginReceive();

            _loop->run();
            PT_UNIT_ASSERT_EQUALS(client.reply().statusCode(), 200);
            PT_UNIT_ASSERT_EQUALS(_reply, "a=4&b=Hello");
        }

        void onQueryStringReceived(Pt::Http::Client& client)
        {
            Pt::Http::MessageProgress progress = client.endReceive();

            if( progress.header() )
            {
                PT_UNIT_ASSERT_EQUALS(client.reply().statusCode(), 200);
            }

            if( progress.body() )
                while ( client.reply().body().rdbuf()->in_avail() )
                    _reply += client.reply().body().get();

            if( progress.finished() )
            {
                _loop->exit();
                return;
            }

            client.beginReceive();
        }

        void ChunkedReply()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8001);

            Pt::Http::Server server(*_loop, ep);

            ChunkedService service;
            Pt::Http::MapUrl servlet("/test", service);
            server.addServlet(servlet);

            Pt::Http::Client client(*_loop);
            client.setHost(ep);
            client.requestSent() += Pt::slot(*this, &ServerTest::onChunkedSent);
            client.replyReceived() += Pt::slot(*this, &ServerTest::onChunkedReceived);
            client.request().setUrl("/test");

            client.request().body() << _chunks.front();
            _chunks.erase( _chunks.begin() );
            client.beginSend(false);

            _loop->run();

            PT_UNIT_ASSERT_EQUALS(client.reply().statusCode(), 200);
            PT_UNIT_ASSERT_EQUALS(_reply, "Chunk5Chunk4Chunk3Chunk2Chunk1");
        }

        void onChunkedSent(Pt::Http::Client& client)
        {
            Pt::Http::MessageProgress progress = client.endSend();
            if( ! progress.finished() )
            {
                client.beginSend(false);
                return;
            }

            if( ! _chunks.empty() )
            {
                client.request().body() << _chunks.front();
                _chunks.erase( _chunks.begin() );
                client.beginSend(false);
                return;
            }

            client.beginReceive();
        }

        void onChunkedReceived(Pt::Http::Client& client)
        {
            Pt::Http::MessageProgress progress = client.endReceive();

            if( progress.header() )
            {
                PT_UNIT_ASSERT_EQUALS(client.reply().statusCode(), 200);
            }

            if( progress.body() )
                while ( client.reply().body().rdbuf()->in_avail() )
                    _reply += client.reply().body().get();

            if( progress.finished() )
            {
                _loop->exit();
                return;
            }

            client.beginReceive();
        }

        void WorkerThreads()
        {
            Pt::Net::Endpoint ep("127.0.0.1", 8001);

            EchoQueryService service;
            Pt::Http::MapUrl mapurl("/test", service);

            Pt::Http::Server server(*_loop);
            server.setMaxThreads(2);
            server.listen(ep);
            server.addServlet(mapurl);

            Pt::Http::Client client1(*_loop);
            client1.setHost(ep);
            client1.replyReceived() += Pt::slot(*this, &ServerTest::onWorkerReply);
            client1.request().header().set("Connection", "close");
            client1.request().setUrl("/test");
            client1.request().setQParams("ok");
            client1.beginReceive();

            Pt::Http::Client client2(*_loop);
            client2.setHost(ep);
            client2.replyReceived() += Pt::slot(*this, &ServerTest::onWorkerReply);
            client2.request().header().set("Connection", "close");
            client2.request().setUrl("/test");
            client2.request().setQParams("ok");
            client2.beginReceive();

            _loop->run();

            PT_UNIT_ASSERT_EQUALS(client1.reply().statusCode(), 200);
            PT_UNIT_ASSERT_EQUALS(client2.reply().statusCode(), 200);
            PT_UNIT_ASSERT_EQUALS(_reply, "okok");

            server.removeServlet(mapurl);
            PT_UNIT_ASSERT( server.isServletIdle(mapurl) );
            server.cancel();
        }

        void onWorkerReply(Pt::Http::Client& client)
        {
            Pt::Http::MessageProgress progress = client.endReceive();

            if( progress.header() )
            {
                PT_UNIT_ASSERT_EQUALS(client.reply().statusCode(), 200);
            }

            if( progress.body() )
            {
                while( client.reply().body().rdbuf()->in_avail() )
                    _reply += client.reply().body().get();
            }

            if( progress.finished() )
            {
                if(++_workerReplies == 2)
                    _loop->exit();
                return;
            }

            client.beginReceive();
        }

    private:
        Pt::System::Timer _exitTimer;
        Pt::System::MainLoop* _loop;
        Pt::Net::TcpSocket* _mixedSocket;
        std::string _mixedRequest;
        std::size_t _mixedWritten;
        std::string _mixedReply;
        char _mixedBuffer[256];
        std::string _reply;
        std::size_t _workerReplies;
        std::vector<std::string> _chunks;
        Pt::Http::BasicUserListAuthorizer _authent;
};

Pt::Unit::RegisterTest<ServerTest> register_HttpServerTest;

namespace Pt {

namespace Http {

class RecordingValidator : public Validator
{
    public:
        RecordingValidator(std::string& calls, char name, bool accepted = true,
                           unsigned status = 403)
        : _calls(calls)
        , _name(name)
        , _accepted(accepted)
        , _status(status)
        {}

        void setAccepted(bool accepted)
        { _accepted = accepted; }

    protected:
        bool onValidate(const Request& /*request*/, Reply& reply) override
        {
            _calls += _name;
            if( ! _accepted )
            {
                if(_status != 0)
                    reply.setStatus(_status, "Rejected");

                if(_status >= 300 && _status < 400)
                    reply.header().set("Location", "https://example.test/validate");

                reply.header().set("X-Validation", "rejected");
                reply.body() << "validator rejected";
            }

            return _accepted;
        }

    private:
        std::string& _calls;
        char _name;
        bool _accepted;
        unsigned _status;
};


class RecordingAuthorization : public Authorization
                             , public Connectable
{
    public:
        RecordingAuthorization(std::string& calls, System::MainLoop& loop,
                               bool granted, bool pending)
        : _calls(calls)
        , _loop(loop)
        , _granted(granted)
        , _pending(pending)
        {
            _timer.setActive(loop);
            _timer.timeout() += slot(*this, &RecordingAuthorization::onTimeout);
        }

    protected:
        void onBeginAuthorize(const Request&, Reply&) override
        {
            _calls += 'I';
            if(_pending)
                _loop.exit();
            else
                _timer.start(1);
        }

        bool onEndAuthorize() override
        {
            _calls += 'E';
            return _granted;
        }

    private:
        void onTimeout()
        {
            _timer.stop();
            setReady();
        }

        std::string& _calls;
        System::MainLoop& _loop;
        bool _granted;
        bool _pending;
        System::Timer _timer;
};


class RecordingAuthorizer : public Authorizer
{
    public:
        RecordingAuthorizer(std::string& calls, System::MainLoop& loop,
                            bool granted, bool asynchronous = false, bool pending = false)
        : Authorizer("validation-test")
        , _calls(calls)
        , _loop(loop)
        , _granted(granted)
        , _asynchronous(asynchronous)
        , _pending(pending)
        , _released(0)
        {}

        unsigned released() const
        { return _released; }

    protected:
        Authorization* onBeginAuthorize(const Request&, Reply& reply, bool& granted) override
        {
            _calls += 'H';
            if( ! _granted )
            {
                reply.setStatus(Reply::Unauthorized, "Unauthorized");
                reply.header().set("WWW-Authenticate", "Basic realm=\"validation-test\"");
            }

            if(_asynchronous)
                return new RecordingAuthorization(_calls, _loop, _granted, _pending);

            granted = _granted;
            return 0;
        }

        void onReleaseAuthorization(Authorization* auth) override
        {
            ++_released;
            _calls += 'C';
            delete auth;
        }

    private:
        std::string& _calls;
        System::MainLoop& _loop;
        bool _granted;
        bool _asynchronous;
        bool _pending;
        unsigned _released;
};


class RecordingService : public EchoQueryService
{
    public:
        explicit RecordingService(std::string& calls)
        : _calls(calls)
        , _created(0)
        , _released(0)
        {}

        unsigned created() const
        { return _created; }

        unsigned released() const
        { return _released; }

    protected:
        Responder* onGetResponder(const Request& request) override
        {
            _calls += 'S';
            ++_created;
            return EchoQueryService::onGetResponder(request);
        }

        void onReleaseResponder(Responder* responder) override
        {
            ++_released;
            EchoQueryService::onReleaseResponder(responder);
        }

    private:
        std::string& _calls;
        unsigned _created;
        unsigned _released;
};


class ValidationExchange : public Connectable
{
    public:
        ValidationExchange(System::MainLoop& loop, const Net::Endpoint& ep,
                           RecordingValidator* repeat = 0, bool requestBody = false)
        : _loop(loop)
        , _client(loop, ep)
        , _repeat(repeat)
        , _timedOut(false)
        {
            _client.request().setUrl("/validate");
            _client.request().setQParams("served");
            _client.request().header().setKeepAlive();
            if(requestBody)
                _client.request().body() << "request body";

            _client.replyReceived() += slot(*this, &ValidationExchange::onReply);
            _timer.setActive(loop);
            _timer.timeout() += slot(*this, &ValidationExchange::onTimeout);
        }

        void run()
        {
            _timer.start(5000);
            _client.beginReceive();
            _loop.run();
            _timer.stop();
            PT_UNIT_ASSERT( ! _timedOut );
        }

        Client& client()
        { return _client; }

        const std::vector<unsigned>& statuses() const
        { return _statuses; }

        const std::vector<std::string>& bodies() const
        { return _bodies; }

    private:
        void onReply(Client& client)
        {
            const MessageProgress progress = client.endReceive();
            if(progress.body())
            {
                while( client.reply().body().rdbuf()->in_avail() )
                    _body += client.reply().body().get();
            }

            if(progress.finished())
            {
                _statuses.push_back(client.reply().statusCode());
                _bodies.push_back(_body);
                _body.clear();
                if(_repeat && _statuses.size() == 1)
                {
                    _repeat->setAccepted(true);
                    client.beginReceive();
                    return;
                }

                _loop.exit();
                return;
            }

            client.beginReceive();
        }

        void onTimeout()
        {
            _timedOut = true;
            _loop.exit();
        }

        System::MainLoop& _loop;
        Client _client;
        RecordingValidator* _repeat;
        bool _timedOut;
        System::Timer _timer;
        std::string _body;
        std::vector<unsigned> _statuses;
        std::vector<std::string> _bodies;
};


class ServletTest : public Unit::TestSuite
{
    public:
        ServletTest()
        : Unit::TestSuite("Pt::Http::ServletTest")
        {
            registerMethod("NoValidators", *this, &ServletTest::NoValidators);
            registerMethod("IteratorRange", *this, &ServletTest::IteratorRange);
            registerMethod("RangeWithAuthorizer", *this, &ServletTest::RangeWithAuthorizer);
            registerMethod("RangeCopy", *this, &ServletTest::RangeCopy);
            registerMethod("EmptyRange", *this, &ServletTest::EmptyRange);
            registerMethod("NullValidator", *this, &ServletTest::NullValidator);
            registerMethod("ValidationOrder", *this, &ServletTest::ValidationOrder);
            registerMethod("FirstRejection", *this, &ServletTest::FirstRejection);
            registerMethod("RejectedReply", *this, &ServletTest::RejectedReply);
            registerMethod("RedirectReply", *this, &ServletTest::RedirectReply);
            registerMethod("FallbackStatus", *this, &ServletTest::FallbackStatus);
            registerMethod("BeforeAuthorizer", *this, &ServletTest::BeforeAuthorizer);
            registerMethod("AuthorizerDenied", *this, &ServletTest::AuthorizerDenied);
            registerMethod("AsyncAuthorization", *this, &ServletTest::AsyncAuthorization);
            registerMethod("CancelAuthorization", *this, &ServletTest::CancelAuthorization);
            registerMethod("KeepAlive", *this, &ServletTest::KeepAlive);
            registerMethod("RejectedRequestBody", *this, &ServletTest::RejectedRequestBody);
        }

        void NoValidators()
        {
            System::MainLoop loop;
            Client client(loop);
            EchoQueryService service;
            const MapAny servlet(service);
            PT_UNIT_ASSERT(servlet.validate(client.request(), client.reply()));
            PT_UNIT_ASSERT_EQUALS(client.reply().statusCode(), 200u);
        }

        void ValidationOrder()
        {
            System::MainLoop loop;
            Client client(loop);
            EchoQueryService service;
            std::string calls;
            RecordingValidator first(calls, 'A');
            RecordingValidator second(calls, 'B');
            Validator* validators[] = {&first, &second};
            const MapAny servlet(service, std::begin(validators), std::end(validators));
            PT_UNIT_ASSERT(servlet.validate(client.request(), client.reply()));
            PT_UNIT_ASSERT_EQUALS(calls, "AB");
        }

        void IteratorRange()
        {
            System::MainLoop loop;
            Client client(loop);
            EchoQueryService service;
            std::string calls;
            RecordingValidator first(calls, 'A');
            RecordingValidator second(calls, 'B');
            RecordingValidator* validators[] = {&first, &second, &first};
            const MapAny servlet(service, std::begin(validators), std::end(validators));
            PT_UNIT_ASSERT(servlet.validate(client.request(), client.reply()));
            PT_UNIT_ASSERT_EQUALS(calls, "AB");
            calls.clear();
            MapUrl mapping("/validate", service, std::begin(validators), std::end(validators));
            client.request().setUrl("/validate");
            PT_UNIT_ASSERT(mapping.isMapped(client.request()));
            PT_UNIT_ASSERT(mapping.validate(client.request(), client.reply()));
            PT_UNIT_ASSERT_EQUALS(calls, "AB");
        }

        void RangeWithAuthorizer()
        {
            System::MainLoop loop;
            Client client(loop);
            EchoQueryService service;
            std::string calls;
            RecordingValidator first(calls, 'A');
            RecordingValidator second(calls, 'B');
            RecordingAuthorizer authorizer(calls, loop, true);
            const std::list<Validator*> validators = {&first, &second, &first};
            MapAny servlet(service, authorizer, validators.begin(), validators.end());
            PT_UNIT_ASSERT(servlet.authorizer() == &authorizer);
            PT_UNIT_ASSERT(servlet.validate(client.request(), client.reply()));
            PT_UNIT_ASSERT_EQUALS(calls, "AB");
            calls.clear();
            MapUrl mapping("/validate", service, authorizer, validators.begin(), validators.end());
            PT_UNIT_ASSERT(mapping.authorizer() == &authorizer);
            PT_UNIT_ASSERT(mapping.validate(client.request(), client.reply()));
            PT_UNIT_ASSERT_EQUALS(calls, "AB");
        }

        void RangeCopy()
        {
            System::MainLoop loop;
            Client client(loop);
            EchoQueryService service;
            std::string calls;
            RecordingValidator validator(calls, 'A');
            std::vector<Validator*> validators = {&validator};
            const MapAny servlet(service, validators.begin(), validators.end());
            validators.clear();
            PT_UNIT_ASSERT(servlet.validate(client.request(), client.reply()));
            PT_UNIT_ASSERT_EQUALS(calls, "A");
        }

        void EmptyRange()
        {
            System::MainLoop loop;
            Client client(loop);
            EchoQueryService service;
            const std::vector<Validator*> validators;
            const MapAny servlet(service, validators.begin(), validators.end());
            PT_UNIT_ASSERT(servlet.validate(client.request(), client.reply()));
            PT_UNIT_ASSERT_EQUALS(client.reply().statusCode(), 200u);
        }

        void NullValidator()
        {
            System::MainLoop loop;
            EchoQueryService service;
            std::string calls;
            RecordingValidator validator(calls, 'A');
            RecordingAuthorizer authorizer(calls, loop, true);
            Validator* validators[] = {&validator, 0};
            PT_UNIT_ASSERT_THROW(
                MapAny(service, std::begin(validators), std::end(validators)),
                std::invalid_argument);
            PT_UNIT_ASSERT_THROW(
                MapUrl("/validate", service, authorizer,
                       std::begin(validators), std::end(validators)),
                std::invalid_argument);
            PT_UNIT_ASSERT(calls.empty());
        }

        void FirstRejection()
        {
            System::MainLoop loop;
            Client client(loop);
            EchoQueryService service;
            std::string calls;
            RecordingValidator first(calls, 'A', false);
            RecordingValidator second(calls, 'B');
            Validator* validators[] = {&first, &second};
            const MapAny servlet(service, std::begin(validators), std::end(validators));
            PT_UNIT_ASSERT( ! servlet.validate(client.request(), client.reply()) );
            PT_UNIT_ASSERT_EQUALS(calls, "A");
            PT_UNIT_ASSERT_EQUALS(client.reply().statusCode(), 403u);
        }

        void RejectedReply()
        {
            checkExchange(false, 400, true);
            checkExchange(false, 401, true);
            checkExchange(false, 403, true);
            checkExchange(false, 500, true);
        }

        void FallbackStatus()
        {
            checkExchange(false, 0, true);
            checkExchange(false, 101, true);
            checkExchange(false, 202, true);
        }

        void RedirectReply()
        {
            checkExchange(false, 301, true);
            checkExchange(false, 302, true);
            checkExchange(false, 307, true);
            checkExchange(false, 308, true);
        }

        void BeforeAuthorizer()
        {
            checkExchange(true, 403, true);
            checkExchange(false, 403, false);
        }

        void AuthorizerDenied()
        {
            checkExchange(true, 403, false);
        }

        void AsyncAuthorization()
        {
            checkExchange(true, 403, true, true);
            checkExchange(true, 403, false, true);
            checkExchange(false, 403, true, true);
        }

        void CancelAuthorization()
        {
            System::MainLoop loop;
            const Net::Endpoint ep("127.0.0.1", 8330);
            std::string calls;
            RecordingValidator validator(calls, 'A');
            RecordingAuthorizer authorizer(calls, loop, true, true, true);
            RecordingService service(calls);
            Validator* validators[] = {&validator};
            MapUrl servlet("/validate", service, authorizer,
                           std::begin(validators), std::end(validators));
            Server server(loop, ep);
            server.addServlet(servlet);
            ValidationExchange exchange(loop, ep);
            exchange.run();
            PT_UNIT_ASSERT_EQUALS(calls, "AHI");
            server.cancel();
            PT_UNIT_ASSERT_EQUALS(calls, "AHIC");
            PT_UNIT_ASSERT_EQUALS(authorizer.released(), 1u);
            PT_UNIT_ASSERT_EQUALS(service.created(), 0u);
        }

        void KeepAlive()
        {
            System::MainLoop loop;
            const Net::Endpoint ep("127.0.0.1", 8330);
            std::string calls;
            RecordingValidator validator(calls, 'A', false);
            RecordingAuthorizer authorizer(calls, loop, true);
            RecordingService service(calls);
            Validator* validators[] = {&validator};
            MapUrl servlet("/validate", service, authorizer,
                           std::begin(validators), std::end(validators));
            Server server(loop, ep);
            server.addServlet(servlet);
            ValidationExchange exchange(loop, ep, &validator);
            exchange.run();
            PT_UNIT_ASSERT_EQUALS(exchange.statuses().size(), std::size_t(2));
            PT_UNIT_ASSERT_EQUALS(exchange.statuses()[0], 403u);
            PT_UNIT_ASSERT_EQUALS(exchange.statuses()[1], 200u);
            PT_UNIT_ASSERT_EQUALS(exchange.bodies()[0], "validator rejected");
            PT_UNIT_ASSERT_EQUALS(exchange.bodies()[1], "served");
            PT_UNIT_ASSERT_EQUALS(calls, "AAHS");
            server.cancel();
            PT_UNIT_ASSERT_EQUALS(service.created(), 1u);
            PT_UNIT_ASSERT_EQUALS(service.released(), 1u);
        }

        void RejectedRequestBody()
        {
            checkExchange(false, 403, true, false, true);
        }

    private:
        void checkExchange(bool accepted, unsigned status, bool granted,
                           bool asynchronous = false, bool requestBody = false)
        {
            System::MainLoop loop;
            const Net::Endpoint ep("127.0.0.1", 8330);
            std::string calls;
            RecordingValidator first(calls, 'A', accepted, status);
            RecordingValidator second(calls, 'B');
            RecordingAuthorizer authorizer(calls, loop, granted, asynchronous);
            RecordingService service(calls);
            Validator* validators[] = {&first, &second};
            MapUrl servlet("/validate", service, authorizer,
                           std::begin(validators), std::end(validators));
            Server server(loop, ep);
            server.addServlet(servlet);
            ValidationExchange exchange(loop, ep, 0, requestBody);
            exchange.run();
            PT_UNIT_ASSERT_EQUALS(exchange.statuses().size(), std::size_t(1));
            server.cancel();

            if( ! accepted )
            {
                const unsigned expected = status < 300 ? 403 : status;
                PT_UNIT_ASSERT_EQUALS(exchange.statuses()[0], expected);
                PT_UNIT_ASSERT_EQUALS(exchange.bodies()[0], "validator rejected");
                const Reply& reply = exchange.client().reply();
                const std::string reason = status < 300 ? "Forbidden" : "Rejected";
                PT_UNIT_ASSERT_EQUALS(reply.statusText(), reason);
                PT_UNIT_ASSERT(reply.header().isSet("X-Validation", "rejected"));
                PT_UNIT_ASSERT( ! reply.header().has("WWW-Authenticate") );
                if(status >= 300 && status < 400)
                {
                    PT_UNIT_ASSERT(reply.header().isSet("Location",
                                                       "https://example.test/validate"));
                }

                PT_UNIT_ASSERT_EQUALS(calls, "A");
                PT_UNIT_ASSERT_EQUALS(service.created(), 0u);
                PT_UNIT_ASSERT_EQUALS(service.released(), 0u);
                PT_UNIT_ASSERT_EQUALS(authorizer.released(), 0u);
                return;
            }

            const unsigned expected = granted ? 200 : 401;
            PT_UNIT_ASSERT_EQUALS(exchange.statuses()[0], expected);
            std::string expectedCalls = asynchronous ? "ABHIEC" : "ABH";
            if(granted)
                expectedCalls += 'S';

            PT_UNIT_ASSERT_EQUALS(calls, expectedCalls);
            const unsigned expectedResponders = granted ? 1 : 0;
            PT_UNIT_ASSERT_EQUALS(service.created(), expectedResponders);
            PT_UNIT_ASSERT_EQUALS(service.released(), expectedResponders);
            const unsigned expectedAuthorizations = asynchronous ? 1 : 0;
            PT_UNIT_ASSERT_EQUALS(authorizer.released(), expectedAuthorizations);
        }
};

Unit::RegisterTest<ServletTest> registerServletTest;

} // namespace Http

} // namespace Pt
