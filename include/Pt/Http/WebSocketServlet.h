/* Copyright (C) 2026 by Marc Boris Duerner
   SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
*/

#ifndef PT_HTTP_WEBSOCKETSERVLET_H
#define PT_HTTP_WEBSOCKETSERVLET_H

#include <Pt/Http/Api.h>
#include <Pt/System/Yield.h>
#include <Pt/Connectable.h>
#include <Pt/NonCopyable.h>
#include <vector>
#include <cstddef>

namespace Pt {

namespace System {
class EventLoop;
}

namespace Http {

class Request;
class Reply;
class Stream;
class WebSocketService;
class WebSocketSession;

/** @brief Owner of the sessions one WebSocket service creates.

    %WebSocketServlet owns the live sessions of one %WebSocketService.
    The service owns the endpoint policy and the allocator, and stays
    the mapped HTTP service and the factory. Destroy this servlet
    before the service, so each remaining session is released while
    the derived service, its virtual release call, and its allocator
    are still available. It is not a server and does not map a URL.
    A URL mapping is still required so the handshake reaches the
    service.

    The example registers the servlet before the server starts taking
    upgrades. The three setters are endpoint policy of the service.
    Destroy the servlet before the service.

    @code
    EchoService service;
    service.setMaxSockets(100);
    service.setIdleTimeout(60000);
    service.setMaxMessageSize(1 << 20);
    Pt::Http::OriginValidator origin;
    Pt::Http::WebSocketServlet sockets(service);
    Pt::Http::Validator* validators[] = {&origin};
    Pt::Http::MapUrl mapUrl("/ws", service, validators, validators + 1);
    server.addServlet(mapUrl);
    @endcode

    Construct it with the %WebSocketService, and destroy it before
    that service. The constructor attaches this servlet, so the
    handshake can accept upgrades. The destructor detaches it and
    releases every remaining session. That order is required. The
    service destructor cannot release sessions, because by then the
    derived object is already gone.

    A session that closes is released later on the event loop, after
    the slot that closed it has returned. The servlet takes that loop
    from the stream of its first upgrade, which is the loop of the
    %Server, and does not own it. An upgrade whose stream runs on
    another loop is declined. When the loop is destroyed first, loop()
    is null and the servlet keeps its sessions until detach() or the
    destructor releases them. The next upgrade binds the servlet again.

    One service has one active servlet. Constructing a second
    %WebSocketServlet for the same service throws %std::logic_error.
    With no servlet, the handshake answers the upgrade with 503 and
    opens no stream. The service owns %setMaxSockets(),
    %setIdleTimeout(), %setPingInterval(), %setPingTimeout(),
    %setCloseTimeout() and %setMaxMessageSize(). The handshake takes
    a place from the session limit of the service only after all
    other checks have passed. The limit covers %socketCount() and the handshakes
    that hold a place. %socketCount() is the number of sessions
    %getSession() returned and %releaseSession() has not yet
    released. The session base
    copies the idle, ping-interval, ping and close timeouts and the
    data-message limit from the service onto the connection before
    the derived constructor runs.

    @ingroup Pt-Http-WebSocket-Server
*/
class PT_HTTP_API WebSocketServlet : public Connectable
                                   , private NonCopyable
{
    friend class WebSocketService;

    public:
        /** @brief Attaches this servlet to @a service.

            @throw %std::logic_error if @a service already has an
            active servlet.
        */
        explicit WebSocketServlet(WebSocketService& service);

        /** @brief Detaches this servlet and releases its remaining sessions.
        */
        ~WebSocketServlet();

        /** @brief Returns the event loop taken from the first upgrade, or null.
        */
        System::EventLoop* loop() const;

        /** @brief Releases the sessions and forgets the event loop.

            The next upgrade binds the servlet again. Must not be
            called from a slot of one of its sessions.
        */
        void detach();

        /** @brief Returns the service this servlet was constructed with.
        */
        WebSocketService& service()
        { return *_service; }

        /** @brief Returns the service this servlet was constructed with.
        */
        const WebSocketService& service() const
        { return *_service; }

        /** @brief Returns the number of live sessions.
        */
        std::size_t size() const
        { return _sessions.size(); }

    private:
        // Binds the loop of the stream, throws std::logic_error for another loop.
        bool accept(Stream& stream, const Request& request, const Reply& reply);

        void onSessionClosed(WebSocketSession& session);

        void onSessionsClosed();

    private:
        WebSocketService*              _service;
        std::vector<WebSocketSession*> _sessions;
        std::vector<WebSocketSession*> _closing;
        System::Yield                  _release;
};

} // namespace Http

} // namespace Pt

#endif
