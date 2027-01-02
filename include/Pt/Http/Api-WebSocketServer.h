/* Copyright (C) 2026 by Marc Boris Duerner
   SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
*/

#ifndef PT_HTTP_API_WEBSOCKETSERVER_H
#define PT_HTTP_API_WEBSOCKETSERVER_H

/** @addtogroup Pt-Http-WebSocket-Server

    @brief Accept an upgrade and keep application state on the
    session.

    A server WebSocket divides responsibilities across two types,
    while the HTTP %Server owns the TCP connection, upgraded %Stream,
    and live sessions through the mapping %Servlet:

    - %WebSocketService is the mapped HTTP %Service. It validates the
      upgrade handshake, holds endpoint policy (session limits,
      subprotocols, timeouts, and message-size limit), and acts as the
      session factory and allocator.
    - %WebSocketSession is the per-stream facade. Derive from it to
      store domain state that outlives a single message, such as a
      user, cursor, or subscription. A server writes unmasked frames.

    The example defines an echo session and wires it to an HTTP server
    with an %OriginValidator.

    @code{.cpp}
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
                    beginReceive();
                    return;
                }

                outgoing().setType( incoming().type() );
                if( incoming().available() > 0 )
                    outgoing().body() << incoming().body().rdbuf();
                incoming().clear();
                beginSend();
            }

            void onOutputReady(Pt::Http::WebSocketSession&)
            {
                Pt::Http::WebSocketProgress progress = endSend();
                if( ! progress.finished() )
                {
                    beginSend();
                    return;
                }

                outgoing().clear();
                beginReceive();
            }
    };

    typedef Pt::Http::BasicWebSocketService<EchoSession> EchoService;

    EchoService service;
    service.setMaxSockets(100);
    service.setIdleTimeout(60000);
    service.setMaxMessageSize(1 << 20);

    Pt::Http::OriginValidator origin;
    origin.addOrigin("https://example.test");
    Pt::Http::Validator* validators[] = {&origin};
    Pt::Http::MapUrl mapUrl("/ws", service, validators, validators + 1);
    server.addServlet(mapUrl);
    @endcode

    @par Upgrade, threading, and session lifecycle
    Request-level HTTP checks such as %OriginValidator (see
    @ref Pt-Http-Page-OriginValidator) and %Authorizer run on the
    mapping %Servlet before %WebSocketService creates a handshake
    responder or reserves a session slot. After the handshake sends
    101 Switching Protocols, the server keeps the connection on the
    serving thread and delivers the upgraded %Stream together with the
    transient opening %Request and %Reply to %WebSocketService.

    %WebSocketService invokes %onUpgrade() and returns the resulting
    %WebSocketSession to the server. Returning null leaves the stream
    unbound so the server closes it. The session constructor binds the
    stream, copies policy and the selected subprotocol from the
    service and opening reply, and starts receiving.

    When %Server::maxThreads() is greater than 1, sessions stay on the
    worker threads that accepted their connections and run
    concurrently across those threads. All callbacks of one session
    remain serialized on %WebSocketSession::loop(). When the protocol
    ends through %peerClosed(), %shutdownReady(), an %IOError from a
    ready slot, or %close(), the session unbinds the stream and emits
    %closed(). The server then destroys the session through
    %WebSocketService::onReleaseChannel() on a later turn of the serving
    event loop, keeping %close() safe from any callback. Removing or
    destroying the mapping %Servlet closes and releases all active
    sessions across the server and its worker threads before
    returning, so destroy the %Servlet before the %WebSocketService.
*/

#endif
