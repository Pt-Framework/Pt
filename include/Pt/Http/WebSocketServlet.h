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

    %WebSocketServlet owns the live %WebSocketSession instances of one
    %WebSocketService in the @ref Pt-Http-Page-WebSocket-Server model.
    It is not a %Server and does not map a URL; register an HTTP
    mapping %Servlet (such as %MapUrl) separately so handshake
    requests reach the service.

    Construct this servlet with its %WebSocketService and destroy it
    before that service. The constructor attaches the servlet so
    upgrades can be accepted; the destructor detaches it and releases
    every remaining session while the derived service, its virtual
    %onReleaseSession() override, and its allocator are still intact.
    One service allows at most one active %WebSocketServlet --
    constructing a second throws %std::logic_error, and with no
    attached servlet handshakes answer with `503`.

    Closed sessions are released on a later turn of the event loop,
    after the callback that closed them has returned. The servlet
    binds to the %EventLoop of the stream from its first upgrade (the
    %Server loop) without owning it, and declines upgrades whose
    stream runs on a different loop. If that event loop is destroyed
    first, %loop() becomes null and remaining sessions stay owned
    until %detach() or destruction releases them; the next upgrade
    binds the servlet to a loop again.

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
