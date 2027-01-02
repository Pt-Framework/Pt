/* Copyright (C) 2015 by Laurentiu-Gheorghe Crisan
   Copyright (C) 2026 by Marc Boris Duerner
   SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
*/

#ifndef PT_HTTP_WEBSOCKETSERVICE_H
#define PT_HTTP_WEBSOCKETSERVICE_H

#include <Pt/Http/Api.h>
#include <Pt/Http/Service.h>
#include <Pt/Http/Message.h>
#include <Pt/Http/WebSocketSession.h>
#include <Pt/Allocator.h>
#include <Pt/Connectable.h>
#include <Pt/System/Mutex.h>
#include <string>
#include <vector>
#include <cstddef>

namespace Pt {

namespace Http {

class Request;
class Reply;
class Responder;
class Stream;

/** @brief Mapped service and factory for WebSocket sessions.

    %WebSocketService is the HTTP %Service and session factory in the
    @ref Pt-Http-Page-WebSocket-Server model. It validates opening
    handshakes and owns endpoint policy and the session allocator.
    Detach or destroy the mapping %Servlet before this service:
    %Server::removeServlet() closes and releases all live sessions on
    their serving threads before the service destructor runs.

    @par Handshake validation and capacity
    The handshake responder validates each incoming request before
    reserving a session slot:

    - `405` with `Allow: GET` when the method is not `GET`,
    - `400` when the HTTP version is below `1.1`,
    - `400` when the request carries a body (`Content-Length > 0` or
      `Transfer-Encoding: chunked`),
    - `426` when neither `Connection: upgrade` nor an `Upgrade` header
      is present,
    - `400` when only one of those headers is present or `Upgrade`
      does not list `websocket`,
    - `426` with `Sec-WebSocket-Version: 13` when the version is not
      `13`,
    - `400` when `Sec-WebSocket-Key` is missing or invalid,
    - `400` when accepted protocols are configured via %addProtocol()
      and the request offers none of them (an empty list accepts the
      upgrade and selects no subprotocol; a non-empty list selects the
      first offered match),
    - `503` when the session limit is reached.

    Because capacity is reserved only after those field checks pass,
    an invalid request never consumes a session slot. The responder
    holds its reserved slot until the server releases the responder
    right after stream handoff. Between session construction in
    %onUpgrade() and that release the upgrade is counted twice, so
    %maxSockets() is enforced early rather than late. %socketCount()
    counts live %WebSocketSession instances constructed with this
    service. All policy values, protocol names, and counters are
    mutex-protected because handshakes and upgraded sessions can run
    concurrently across server worker threads.

    After a slot is reserved and before `101` is written,
    %onHandshake() lets a derived service inspect the request and
    reject the upgrade with an HTTP status (closing the connection and
    opening no stream; a status below `300` is rewritten to `500`).

    @par Custom session factories
    Use %BasicWebSocketService for a single session type constructed
    with `(service, stream, reply)`. Derive %WebSocketService directly
    when session creation depends on the opening request or needs
    extra domain dependencies or a custom allocator.

    @code{.cpp}
    Pt::Http::WebSocketSession* ChatService::onUpgrade(
        Pt::Http::Stream& stream,
        const Pt::Http::Request& request,
        const Pt::Http::Reply& reply)
    {
        const char* user = request.header().get("X-User");
        return new ChatSession(*this, stream, reply, _rooms,
                               user ? user : "");
    }

    void ChatService::onReleaseChannel(Pt::Http::Channel* channel)
    {
        delete channel;
    }
    @endcode

    %WebSocketSession increments %socketCount() on construction and
    decrements it on destruction. Both %Request and %Reply are valid
    only for the duration of %onUpgrade(), so copy any header fields
    the session must keep. %onUpgrade() and %onReleaseChannel() must
    use matching allocators and must be thread-safe when
    %Server::maxThreads() is greater than 1. Returning null from
    %onUpgrade() closes the stream after the `101` with no HTTP
    status; use %onHandshake() whenever an HTTP rejection status is
    needed.

    @par Security
    This service does not check `Origin`. A browser-accessible
    endpoint requires an %OriginValidator passed to the mapping
    %Servlet constructor (see @ref Pt-Http-Page-OriginValidator).
    Without a validator, every Origin is accepted. Same-origin
    matching compares the Origin host and port with the `Host` header.
    Behind a reverse proxy that rewrites `Host`, add the public Origin
    with %OriginValidator::addOrigin() or disable same-origin matching
    with an explicit allowlist. Native clients that omit `Origin`
    require %OriginValidator::setRequired(false). Validators run
    before authorization and handshake responder creation.

    @par Defaults
    The endpoint defaults to 1024 sessions, no idle timeout, a
    30000 ms ping interval, no ping timeout, a 10000 ms close timeout,
    and a 1 MiB incoming data-message limit. %setPingInterval(0)
    disables automatic keepalive pings. The zero ping timeout is the
    safe default for sessions that pause reading; it does not
    guarantee detection of dead peers or release of their session
    slots. A positive %setPingTimeout() requires a receive loop, even
    for sessions that only send application messages.

    @see OriginValidator

    @ingroup Pt-Http-WebSocket-Server
*/
class PT_HTTP_API WebSocketService : public Service
                                   , public Connectable
{
    friend class WebSocketResponder;
    friend class WebSocketSession;

    public:
        /** @brief Default constructor.
        */
        WebSocketService();

        /** @brief Destructor.

            Does not release sessions. Detach or destroy the mapping
            %Servlet before this destructor runs so the server releases
            all sessions while this service is still alive.
        */
        ~WebSocketService();

        /** @brief Returns the accepted Sec-WebSocket-Protocol names.

            Returns a copy, because the list may change in another
            thread while a handshake reads it.
        */
        std::vector<std::string> protocols() const;

        /** @brief Adds one accepted Sec-WebSocket-Protocol name.

            An empty list accepts the upgrade and selects no name.

            @throw %std::invalid_argument if @a name is empty or is
            not a single protocol token.
        */
        void addProtocol(const std::string& name);

        /** @brief Drops every accepted protocol name.
        */
        void clearProtocols();

        /** @brief Returns the maximum number of live sessions.

            The default is 1024. Zero means no limit. The limit covers
            live sessions and handshakes that are about to become one.
        */
        std::size_t maxSockets() const;

        /** @brief Sets the maximum number of live sessions.

            The default is 1024. Zero means no limit.
            A handshake above this limit is answered with 503.
            The limit covers live sessions and handshakes that are
            about to become one.
        */
        void setMaxSockets(std::size_t n);

        /** @brief Returns the idle timeout in milliseconds.

            The default is zero. Zero means the idle timeout is disabled.
        */
        std::size_t idleTimeout() const;

        /** @brief Sets the idle timeout in milliseconds.

            The default is zero.
            An accepted session is closed when its idle timer expires.
            Incoming data, a received ping, and a received pong restart
            the @a ms window. Before shutdown, each successful
            %WebSocketSession::beginReceive() also restarts it. Sending
            does not. Zero disables it. The timer keeps running without
            an outstanding receive; even sending-only sessions must
            maintain a receive loop to process peer activity.
        */
        void setIdleTimeout(std::size_t ms);

        /** @brief Returns the ping interval in milliseconds.

            The default is 30000 ms. Zero means the engine does not
            write keepalive pings.
        */
        std::size_t pingInterval() const;

        /** @brief Sets the ping interval in milliseconds.

            The default is 30000 ms.
            An accepted socket writes a keepalive ping after @a ms
            without an incoming frame. Incoming data, a received ping,
            and a received pong restart it. Neither sending nor starting
            a receive restarts the interval. Zero disables it. Pings are
            written even without an outstanding receive; the session
            must receive to process a pong. With a zero ping timeout,
            pings can repeat after preceding ping writes complete
            without replies or a failure deadline. An enabled idle
            timeout still applies.
        */
        void setPingInterval(std::size_t ms);

        /** @brief Returns the ping timeout in milliseconds.

            The default is zero. Zero means an unanswered ping has no
            deadline.
        */
        std::size_t pingTimeout() const;

        /** @brief Sets the ping timeout in milliseconds.

            The default is zero.
            An accepted socket is closed if a ping is unanswered for
            @a ms. The wait starts at %WebSocketSession::beginPing()
            and at a keepalive ping. Before shutdown, each successful
            %WebSocketSession::beginReceive() renews an already running
            wait for another @a ms, which can delay detection of a
            silent peer. A receive alone does not start a wait. Only a
            processed pong stops it, so the session must maintain a
            receive loop. Without receives, the timer keeps running
            even if the reply is already in the stream. Zero disables
            it.
        */
        void setPingTimeout(std::size_t ms);

        /** @brief Returns the close timeout in milliseconds.

            Zero leaves a close handshake unbounded. The default is
            ten seconds.
        */
        std::size_t closeTimeout() const;

        /** @brief Sets the close timeout in milliseconds.

            An accepted socket is closed if a close handshake is
            unanswered for @a ms. Zero leaves the wait unbounded.
            The default is ten seconds.
        */
        void setCloseTimeout(std::size_t ms);

        /** @brief Returns the maximum data message size in bytes.

            The default is 1 MiB. Zero means the limit is disabled.
        */
        std::size_t maxMessageSize() const;

        /** @brief Sets the maximum data message size in bytes.

            The default is 1 MiB.
            A larger received data message closes the socket. Zero
            disables the limit. The count is the declared payload from
            the first data opcode to FIN. The limit applies to received
            messages only. Sent messages are not limited.
        */
        void setMaxMessageSize(std::size_t n);

        /** @brief Returns the number of live sessions.

            A session is counted while a %WebSocketSession constructed
            with this service is alive. A null return from %onUpgrade()
            or a failed session constructor is not counted. A handshake
            that has not yet become a session is not counted.
        */
        std::size_t socketCount() const;

    protected:
        /** @brief Creates the handshake responder.
        */
        virtual Responder* onGetResponder(const Request&);

        /** @brief Destroys the handshake responder.
        */
        virtual void onReleaseResponder(Responder* responder);

        /** @brief Accepts or rejects the opening handshake.

            Runs on a server thread, before the 101 is written, and
            only after the field checks have passed and a place has
            been taken from the session limit. It is synchronous and
            must not block. A check that needs I/O has no place here.
            The responder does not hold the service mutex during this
            call. Protect shared state the way the protocol list and
            the socket count are protected.

            @a request and @a reply are valid until this call returns.
            There is no stream yet. The reply starts at status 200
            with an empty header and an empty body unless an earlier
            validator or authorizer has prepared values there.

            Return true to accept. Extra header fields, such as
            Set-Cookie, are kept. A status or a body set here is
            discarded. The responder writes status 101, Upgrade,
            Connection, and Sec-WebSocket-Accept afterwards.

            Return false to reject. Describe the reply completely:
            status, reason, header, and body. A status of 300 or
            higher is sent, and the connection is closed. No stream
            is opened. A status below 300, including the default 200
            and a 101 set here, is a broken contract and is sent as
            500 without the header or body set here. The writer
            determines Content-Length and Transfer-Encoding. A value
            set here is not sent.

            An exception does not send the reply prepared here.
            %HttpError becomes 400. Any other exception ends the
            exchange without that reply. The reserved place is
            released when the responder is destroyed. Return false to
            send a status.

            The default returns true and leaves @a reply unchanged.
        */
        virtual bool onHandshake(const Request& request, Reply& reply);

        /** @brief Creates the session for @a stream.

            Called after a finished 101 on the thread serving the
            connection. The server owns a non-null result until it
            releases the channel via %onReleaseChannel(). @a request is
            the opening request and @a reply is the opening reply. Both
            are valid for this call. Copy any header the session must
            keep. Return null to close the stream. A null return
            carries no HTTP status and is not counted. A rejection
            that needs a status uses %onHandshake() before the 101 is
            written.
        */
        virtual WebSocketSession* onUpgrade(Stream& stream,
                                            const Request& request,
                                            const Reply& reply) = 0;

        /** @brief Destroys a session created by %onUpgrade().

            Called on the thread serving the connection while this
            service is still fully constructed. The stream has already
            been destroyed and detached.
        */
        virtual void onReleaseChannel(Channel* channel) = 0;

    private:
        /** @brief Increments the live session count.
        */
        void addSession();

        /** @brief Decrements the live session count.
        */
        void removeSession();
        /** @brief Takes a place for a handshake.

            Called after the request field checks pass, before
            %onHandshake(), so an accepted or %onHandshake()-rejected
            upgrade holds the place until its responder is destroyed.
            Returns false when the sessions and pending handshakes
            already reach %maxSockets().
        */
        bool reservePending();

        /** @brief Gives back a place taken by %reservePending().
        */
        void releasePending();

        /** @brief Selects the first offered name that is accepted.

            Reads the Sec-WebSocket-Protocol field of @a header.
            Returns false when names are configured and none of them
            is offered, which includes a missing field. Otherwise
            returns true, and @a selected is the match, or empty when
            no names are configured. The comparison is case-sensitive.
        */
        bool selectProtocol(const MessageHeader& header, std::string& selected) const;

    private:
        mutable System::Mutex    _mutex;
        std::size_t              _socketCount;
        std::size_t              _pending;
        std::size_t              _maxSockets;
        std::size_t              _idleTimeout;
        std::size_t              _pingInterval;
        std::size_t              _pingTimeout;
        std::size_t              _closeTimeout;
        std::size_t              _maxMessageSize;
        std::vector<std::string> _protocols;
};

/** @brief WebSocket service for one session type.

    @ingroup Pt-Http-WebSocket-Server
*/
template <typename S, typename Alloc = Allocator>
class BasicWebSocketService : public WebSocketService
{
    public:
        /** @brief Default constructor.
        */
        BasicWebSocketService()
        { }

        /** @brief Destructor.
        */
        ~BasicWebSocketService()
        { }

    protected:
        virtual WebSocketSession* onUpgrade(Stream& stream,
                                            const Request& /*request*/,
                                            const Reply& reply)
        {
            void* memory = _alloc.allocate(sizeof(S));
            return new(memory) S(*this, stream, reply);
        }

        virtual void onReleaseChannel(Channel* channel)
        {
            channel->~Channel();
            _alloc.deallocate(channel, sizeof(S));
        }

    private:
        Alloc _alloc;
};

} // namespace Http

} // namespace Pt

#endif
