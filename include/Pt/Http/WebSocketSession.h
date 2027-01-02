/* Copyright (C) 2026 by Marc Boris Duerner
   SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
*/

#ifndef PT_HTTP_WEBSOCKETSESSION_H
#define PT_HTTP_WEBSOCKETSESSION_H

#include <Pt/Http/Api.h>
#include <Pt/Http/Channel.h>
#include <Pt/Http/WebSocketMessage.h>
#include <Pt/Connectable.h>
#include <Pt/Signal.h>
#include <string>
#include <cstddef>

namespace Pt {

namespace System {
class EventLoop;
}

namespace Http {

class Stream;
class WebSocketService;
class WebSocketImpl;

/** @brief Server facade of one accepted WebSocket stream.

    %WebSocketSession is the per-stream application object in the
    @ref Pt-Http-Page-WebSocket-Server model. Derive from it to keep
    state that survives across messages while the HTTP %Server keeps
    ownership of the connection, %Stream, and session. A server
    session writes unmasked frames and exposes the same message and
    control-frame surface as %WebSocket (see @ref Pt-Http-Page-WebSocket).

    @par Construction and lifetime
    The service factory constructs a session with its %WebSocketService,
    the upgraded %Stream, and the transient opening %Reply. The base
    constructor validates and copies the selected Sec-WebSocket-Protocol
    token from the reply (throwing %HttpError if the reply contains
    more than one value), binds the stream, and copies the service's
    idle, ping-interval, ping, and close timeouts and data-message
    limit onto the session. The reply is not stored.

    There is no separate accept callback: when the derived constructor
    body runs, the stream is already bound. Connect ready slots there
    and start the initial %beginReceive() or %beginSend(). Use
    %service() to access shared endpoint state, %protocol() for the
    negotiated subprotocol, and %loop() for the event loop serving this
    session.

    If a derived constructor throws, the base destructor closes the
    stream so no accepted stream is left without an owner. Calling
    %close() during construction closes the stream cleanly, and the
    server releases the session immediately after construction returns.
    The session does not own the stream or the connection; its
    destructor unbinds the stream without emitting %closed().

    @par Signals and error handling
    %inputReady(), %outputReady(), %pingReady(), and %shutdownReady()
    report completed operations; call the matching end method from
    each slot to observe transfer or protocol errors. Unlike
    %WebSocket on the client, an %IOError thrown from any of those
    four ready slots closes the session and does not propagate to the
    event loop.

    %peerClosed() runs when the protocol ends with no local shutdown
    outstanding; the stream stays bound during the call and closes
    automatically after it returns. Likewise, the session closes
    automatically after %shutdownReady() returns. Closing ends the
    bind and emits %closed() once the stream is gone, after which
    the server destroys the session via %WebSocketService::onReleaseChannel()
    on a later turn of the serving event loop (or immediately when the
    servlet is removed or the server is cancelled). A session that
    connects no slots is still released. %peerClosed(), %closed(),
    and %pong() are notifications rather than transfer completions;
    those slots must not throw. Calling %close() from any ready slot of
    the session is safe.

    @par Threading
    Each session runs on the %Pt::System::EventLoop of the server
    thread that accepted its connection. When %Server::maxThreads() is
    greater than 1, different sessions can execute concurrently on
    different threads. Use %loop() to attach timers or dispatch
    cross-thread events onto the session's own loop.

    @par Receive loop and timers
    Incoming frames remain buffered in the stream until %beginReceive()
    starts frame processing, and control frames are processed only
    while a receive or a local %beginShutdown() is active. Because a
    %WebSocketService defaults to a 30000 ms keepalive ping interval,
    sessions using keepalive, idle timeout, or ping timeout must
    maintain a receive loop even when application traffic is
    send-only. Before shutdown, each successful %beginReceive()
    restarts the idle timeout and renews an already running ping
    timeout without starting a new ping wait or changing the keepalive
    interval or close timeout.

    @ingroup Pt-Http-WebSocket-Server
*/
class PT_HTTP_API WebSocketSession : public Channel
                                   , public Connectable
{
    public:
        /** @brief Binds @a stream for @a service.

            The server owns this session through @a service. @a reply
            is the opening handshake reply and is valid for this
            call. The selected subprotocol is copied from it. The
            reply is not stored.

            The idle, ping-interval, ping and close timeouts and the
            data-message limit are copied from @a service.

            @throw %HttpError if Sec-WebSocket-Protocol is
            not one protocol token.
        */
        WebSocketSession(WebSocketService& service, Stream& stream,
                         const Reply& reply);

        /** @brief Closes the stream.
        */
        ~WebSocketSession();

        /** @brief Returns the service that created this session.
        */
        WebSocketService& service()
        { return *_service; }

        /** @brief Returns the service that created this session.
        */
        const WebSocketService& service() const
        { return *_service; }

        /** @brief Returns the event loop serving this session, or null.

            Returns null when no stream is bound.
        */
        System::EventLoop* loop() const;

        /** @brief Returns the protocol name selected on the 101.

            Empty when the opening reply selected no name.
        */
        const std::string& protocol() const
        { return _protocol; }

        /** @brief Returns the incoming message.
        */
        WebSocketMessage& incoming();

        /** @brief Returns the outgoing message.
        */
        WebSocketMessage& outgoing();

        /** @brief Begins sending %outgoing().

            The completion flag is true when this is the last part of
            the message. Call %beginSend(false) while more body will
            be written. %endSend() reports whether this step has left
            the socket. If it is not finished, call %beginSend() again
            with the same flag.

            @param finished True if this is the last part of the message.

            @throw %std::logic_error if a send is outstanding, the
            stream has ended, or a shutdown is queued.
            @throw %std::invalid_argument if the type is %Unknown.
            @throw %IOError if a previous write failed.
        */
        void beginSend(bool finished = true);

        /** @brief Completes the send started by %beginSend().

            @return Progress of this send step.

            @throw %std::logic_error if the send has not completed or
            the stream has ended.
            @throw %IOError if writing failed.
        */
        WebSocketProgress endSend();

        /** @brief Begins receiving into %incoming().

            Starts processing incoming frames. Frames received before
            this call stay in the stream. Before shutdown, a successful
            start restarts the idle timeout and an already running ping
            timeout. It does not start a ping wait, change the keepalive
            interval or extend the close timeout. Timers do not pause
            between receives.

            @throw %std::logic_error if a receive is outstanding,
            or the stream has ended.
            @throw %WebSocketError if a protocol violation ended the
            frame stream.
            @throw %IOError if a previous read failed.
        */
        void beginReceive();

        /** @brief Completes the receive started by %beginReceive().

            @return Progress of this receive step.

            @throw %std::logic_error if the receive has not completed.
            @throw %WebSocketError if a protocol violation ended the
            frame stream.
            @throw %IOError if a previous read failed.
        */
        WebSocketProgress endReceive();

        /** @brief Begins writing a ping with an optional payload of at most 125 bytes.

            @throw %std::invalid_argument if @a n is greater than 125,
            or if @a payload is null and @a n is nonzero.
            @throw %std::logic_error if a ping is outstanding, a close is
            queued, or the stream has ended.
            @throw %IOError if a previous write failed.
        */
        void beginPing(const char* payload = 0, std::size_t n = 0);

        /** @brief Completes the ping started by %beginPing().

            @throw %std::logic_error if the ping is not ready.
            @throw %IOError if writing the ping failed.
        */
        void endPing();

        /** @brief Begins a close handshake.

            Enqueues a close frame and keeps reading until the peer
            close arrives or the close timeout expires. While no
            receive is outstanding, incoming data frames and unread
            bytes still buffered in %incoming() are discarded.

            @throw %std::invalid_argument if @a code is not in 1000 to
            1003, 1007 to 1014 or 3000 to 4999, if @a reason is longer
            than 123 bytes, or if @a reason is not valid UTF-8.
            @throw %std::logic_error if a shutdown is outstanding,
            the stream has ended, or a close is already queued.
            @throw %IOError if a previous write failed.
        */
        void beginShutdown(unsigned code = 1000,
                   const std::string& reason = std::string());

        /** @brief Completes the shutdown started by %beginShutdown().

            @throw %std::logic_error if the shutdown is not ready.
            @throw %WebSocketError if a protocol violation ended the
            handshake.
            @throw %IOError if the close handshake failed.
        */
        void endShutdown();

        /** @brief Returns the close status code of the handshake that ended the stream.

            This is the code of the close frame received from the peer,
            1005 if it had none, and 1006 if the stream ended without
            one. The code of a local %beginShutdown() is not reported.
            A protocol violation found while reading reports its own
            code. It is 0 until the code is known.
        */
        unsigned closeCode() const;

        /** @brief Returns the close reason of the handshake that ended the stream.

            This is the reason of the close frame received from the peer.
            It is empty if the stream ended without one, even when
            %beginShutdown() sent a reason.
        */
        const std::string& closeReason() const;

        /** @brief Returns the signal emitted when data bytes were received.
        */
        Pt::Signal<WebSocketSession&>& inputReady()
        { return _inputReady; }

        /** @brief Returns the signal emitted when data bytes were sent.
        */
        Pt::Signal<WebSocketSession&>& outputReady()
        { return _outputReady; }

        /** @brief Returns the signal emitted when a ping operation completes.

            Call %endPing() from the signal to observe a write error.
        */
        Pt::Signal<WebSocketSession&>& pingReady()
        { return _pingReady; }

        /** @brief Returns the signal emitted when a shutdown operation completes.

            The stream stays bound. Call %endShutdown() from the signal
            to observe a close-handshake error. After the signal
            returns the session closes.
        */
        Pt::Signal<WebSocketSession&>& shutdownReady()
        { return _shutdownReady; }

        /** @brief Returns the signal emitted when the engine has ended the protocol.

            No local shutdown is outstanding. The stream stays bound
            for this call. After it returns, the session closes.
            The slot does not throw.
        */
        Pt::Signal<WebSocketSession&>& peerClosed()
        { return _peerClosed; }

        /** @brief Returns the signal emitted when the stream has closed.

            The stream is gone. After this signal returns, the server
            releases this session via %WebSocketService::onReleaseChannel().
            A local %close(), a ready-slot error, servlet removal, and
            destruction of the connection emit it. The slot does not
            throw.
        */
        Pt::Signal<WebSocketSession&>& closed()
        { return _closed; }

        /** @brief Returns the signal emitted for a received pong.

            The payload contains arbitrary bytes and is valid for the
            duration of the signal call. A pong does not change
            %incoming() or emit %inputReady(). An %IOError from this
            slot reaches the event loop.
        */
        Pt::Signal<WebSocketSession&, const std::string&>& pong()
        { return _pong; }

    private:
        virtual void onCloseStream() final;

        void onInputReady();

        void onOutputReady();

        void onPingReady();

        void onShutdownReady();

        void onPeerClosed();

        void onPong(const std::string& payload);

    private:
        WebSocketService* _service;
        WebSocketImpl* _impl;
        std::string _protocol;
        Pt::Signal<WebSocketSession&> _inputReady;
        Pt::Signal<WebSocketSession&> _outputReady;
        Pt::Signal<WebSocketSession&> _pingReady;
        Pt::Signal<WebSocketSession&> _shutdownReady;
        Pt::Signal<WebSocketSession&> _peerClosed;
        Pt::Signal<WebSocketSession&> _closed;
        Pt::Signal<WebSocketSession&, const std::string&> _pong;
};

} // namespace Http

} // namespace Pt

#endif
