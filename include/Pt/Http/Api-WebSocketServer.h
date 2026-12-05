/* Copyright (C) 2026 by Marc Boris Duerner
   SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
*/

#ifndef PT_HTTP_API_WEBSOCKETSERVER_H
#define PT_HTTP_API_WEBSOCKETSERVER_H

/** @addtogroup Pt-Http-WebSocket-Server

    @brief Accept an upgrade and keep application state on the
    session.

    A server WebSocket is an HTTP service that answers the handshake
    and a session object that lasts for the life of the upgraded
    stream. The HTTP server still owns the connection. The service
    is the factory. The service owns the endpoint policy and the
    allocator. %WebSocketServlet owns the live sessions. On
    destruction it releases remaining sessions
    while the factory is still fully constructed. Derive the
    session to keep the state that must survive from one message to
    the next: a subscription, a cursor, a user, or a reference into
    the application domain.

    The example is one session type. The constructor connects the
    ready signals and starts the receive. The input slot reads the
    payload. The mapping servlet and the session owner are different
    objects.

    @code
    class EchoSession : public Pt::Http::WebSocketSession
    {
        public:
            EchoSession(Pt::Http::WebSocketService& service,
                        Pt::Http::Stream& stream,
                        const Pt::Http::Reply& reply)
            : Pt::Http::WebSocketSession(service, stream, reply)
            {
                inputReady() += Pt::slot(*this, &EchoSession::onInputReady);
                outputReady() += Pt::slot(*this, &EchoSession::onOutputReady);
                beginReceive();
            }

        private:
            void onInputReady(Pt::Http::WebSocketSession&)
            {
                Pt::Http::WebSocketProgress progress = endReceive();
                if( ! progress.finished() )
                {
                    incoming().discard();
                    beginReceive();
                    return;
                }

                incoming().clear();
                beginReceive();
            }

            void onOutputReady(Pt::Http::WebSocketSession&)
            {
                endSend();
            }
    };

    typedef Pt::Http::BasicWebSocketService<EchoSession> EchoService;

    EchoService service;
    service.setMaxSockets(100);
    service.setIdleTimeout(60000);
    service.setMaxMessageSize(1 << 20);
    Pt::Http::OriginValidator origin;
    origin.addOrigin("https://example.test");
    Pt::Http::WebSocketServlet sockets(service);
    Pt::Http::Validator* validators[] = {&origin};
    Pt::Http::MapUrl mapUrl("/ws", service, validators, validators + 1);
    server.addServlet(mapUrl);
    @endcode

    %WebSocketService is an HTTP %Service, mapped with a %Servlet
    like any other service. Its handshake responder answers a
    WebSocket Upgrade request with 101 Switching Protocols, with
    405 and Allow: GET when the method is not GET, with 400 when the
    HTTP version is below 1.1, with 426 when the request neither lists
    upgrade in Connection nor has an Upgrade value, with 400 when only
    one of the two is present or Upgrade does not list websocket, with
    503 when no %WebSocketServlet is attached or the accepted-session
    limit is already reached, with 400 when Sec-WebSocket-Key is
    missing or invalid, with 426 and Sec-WebSocket-Version: 13 when
    Sec-WebSocket-Version is not 13.
    After those checks, and after a place has been taken from
    the session limit, %onHandshake() may reject the opening request.
    A false return sends the reply the service described, closes the
    connection, and opens no stream. A status below 300 on that reply
    is sent as 500. A missing servlet or a reached session limit is
    still 503 and does not call %onHandshake(). The responder is not
    the session.
    %addProtocol() names one
    Sec-WebSocket-Protocol value this endpoint accepts. Several calls
    name several accepted values. An empty list accepts
    the upgrade and selects no name. A non-empty list selects the
    first offered name that is also accepted, and a request that
    offers none of them is answered with 400.

    Origin protection belongs to an %OriginValidator passed in the
    HTTP mapping servlet's constructor range, not to this service
    or the %WebSocketServlet that owns sessions. The example registers
    the constructed mapping with %Server::addServlet(). Validators run before
    authorization and before the handshake responder exists, so their
    rejection takes no session place and never calls %onHandshake().
    They send an ordinary HTTP rejection reply without requiring the
    connection-close policy of the handshake responder. Without such
    a validator, the service does not check Origin.

    %OriginValidator::addOrigin() names one accepted value. Matching
    uses the whole stored value and ignores ASCII case. A non-empty
    list rejects an unmatched value with 403, including literal null
    unless explicitly listed. A missing header is also 403 unless
    %OriginValidator::setRequired(false) permits it. The default
    required setting is true. An empty list disables list matching and
    accepts a missing header regardless of that setting. Empty or
    multiple Origin fields are always 400 when the validator is used.

    %setMaxSockets(),
    %setIdleTimeout(), %setPingInterval(), %setPingTimeout(),
    %setCloseTimeout() and %setMaxMessageSize() are endpoint policy
    of the %WebSocketService.
    The handshake takes a place from the session limit only after the
    field checks have passed, so an invalid handshake never takes a
    place and is answered with its own status. %onHandshake() runs
    after that place is taken. A rejection there holds the place until
    the responder is released. The limit covers %socketCount() and the
    handshakes that hold a place. A place stays taken until the server
    releases the responder, which is after it has handed over the
    stream. %socketCount() is the number of sessions %getSession()
    returned and %releaseSession() has not yet released. A missing
    servlet is
    still 503 when %maxSockets() is zero. The session base copies the
    idle, ping-interval, ping and close timeouts and the data-message
    limit onto the connection before the derived constructor runs.
    It also copies the single
    Sec-WebSocket-Protocol name from the opening reply, or leaves
    that name empty when the reply selected none.

    After a finished 101 the HTTP server keeps the connection and
    delivers the upgraded stream to this service. The service asks
    the attached %WebSocketServlet to accept it. The servlet calls
    %getSession() with the stream, the opening request, and the
    opening reply, and retains a non-null
    result as a live session. %getSession() calls %onGetSession() and
    counts that result. A null return is not counted. Both messages
    are valid for that call.
    The session binds the stream in its constructor, which accepts the
    upgrade. It reads the selected subprotocol from the reply and does
    not store the reply. A null session leaves the stream unbound, and
    the HTTP server closes it. No attached servlet is a 503 from the
    handshake. A server does not mask the frames it writes.

    %WebSocketSession exposes %incoming(), %outgoing(),
    %beginSend(), %endSend(), %beginReceive() and %endReceive()
    directly, and the same ready signals as %WebSocket.
    %inputReady() runs when data bytes were received.
    %outputReady() runs when data bytes were sent. A ping or a pong
    does not emit those signals. %peerClosed() runs when the engine
    has ended the protocol and no local shutdown is outstanding.
    After that signal returns the session closes. Closing the
    stream ends the bind. %released() runs when that bind has ended.
    The stream is gone. After that signal returns, the servlet
    releases the session. An %IOError from %inputReady(),
    %outputReady(), %pingReady() or %shutdownReady() closes the
    session and does not reach the event loop. %peerClosed(),
    %released() and %pong() are notifications. Those slots do
    not throw. After %shutdownReady()
    returns the
    session closes. The session does not own the stream or the
    connection.

    %WebSocketServlet owns the live sessions of one service. The
    service owns the endpoint policy and the allocator. Construct the
    servlet with the service and destroy it before the
    service. The destructor releases every session it still owns
    while the derived service is fully constructed. The derived
    service destructor has not run yet, so
    the virtual release call and the allocator are still there.
    Constructing a second servlet for the same service throws
    %std::logic_error.

    %BasicWebSocketService is this factory for one session type.
    Derive %WebSocketService when the session type depends on the
    upgrade, or when the session constructor needs more than the
    service, the stream, and the opening reply.

    @code
    Pt::Http::WebSocketSession* ChatService::onGetSession(
        Pt::Http::Stream& stream,
        const Pt::Http::Request& request,
        const Pt::Http::Reply& reply)
    {
        const char* user = request.header().get("X-User");
        return new ChatSession(*this, stream, reply, _rooms,
                               user ? user : "");
    }

    void ChatService::onReleaseSession(Pt::Http::WebSocketSession* session)
    {
        delete session;
    }
    @endcode

    %getSession() calls %onGetSession() and counts a non-null session.
    %releaseSession() calls %onReleaseSession() and drops that count.
    %onGetSession() creates the session and %onReleaseSession()
    destroys it. The request argument is the opening request. The
    reply argument is the opening reply. Both are valid for that
    call. Copy any header the session must keep. The session does
    not store the request or the reply. The two methods must use the
    same allocator, as %onGetResponder() and %onReleaseResponder()
    must match. A pool, or any other detach, lives in the derived
    service. Return null from %onGetSession() to decline the upgrade.
    The servlet releases a session after %released(), when %close()
    is called, and from its destructor for every remaining session
    it owns. The service does not keep a session list. It counts
    the sessions %getSession() returned.
*/

#endif
