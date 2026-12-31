/* Copyright (C) 2015 by Laurentiu-Gheorghe Crisan
   Copyright (C) 2026 by Marc Boris Duerner
   SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
*/

#ifndef PT_HTTP_WEBSOCKET_H
#define PT_HTTP_WEBSOCKET_H

#include <Pt/Http/Api.h>
#include <Pt/Http/WebSocketMessage.h>
#include <Pt/Connectable.h>
#include <Pt/Signal.h>
#include <string>
#include <vector>
#include <cstddef>
#include <exception>

namespace Pt {

namespace Http {

class Client;
class MessageHeader;
class Reply;
class WebSocketChannel;


/** @brief Client handshake and messages on an upgraded stream.

    %WebSocket is the client facade in the @ref Pt-Http-Page-WebSocket
    model. It drives the HTTP upgrade handshake through an existing
    %Client and then formats messages on the upgraded %Stream that
    the client owns, masking every outgoing frame. On the server,
    use %WebSocketSession instead.

    The example performs the handshake, sends a text message, and
    maintains a receive loop.

    @code{.cpp}
    void onOutputReady(Pt::Http::WebSocket& socket)
    {
        Pt::Http::WebSocketProgress progress = socket.endSend();
        if( ! progress.finished() )
            socket.beginSend();
    }

    void onInputReady(Pt::Http::WebSocket& socket)
    {
        Pt::Http::WebSocketProgress progress = socket.endReceive();
        if( ! progress.finished() )
        {
            socket.incoming().discard();
            socket.beginReceive();
            return;
        }

        socket.incoming().clear();
        socket.beginReceive();
    }

    void onConnected(Pt::Http::WebSocket& socket)
    {
        socket.endConnect();
        socket.outgoing().setType(Pt::Http::WebSocketMessage::Text);
        socket.outgoing().body() << "hello";
        socket.beginSend();
        socket.beginReceive();
    }

    Pt::System::MainLoop loop;
    Pt::Net::Endpoint ep("localhost", 80);
    Pt::Http::Client client(loop, ep);
    client.setTimeout(10000);
    Pt::Http::WebSocket socket(client);
    socket.connected() += Pt::slot(onConnected);
    socket.outputReady() += Pt::slot(onOutputReady);
    socket.inputReady() += Pt::slot(onInputReady);
    socket.beginConnect("/ws");
    loop.run();
    @endcode

    @par Handshake and URLs
    Construct %WebSocket with the %Client that performs the handshake.
    Connect %connected() and call %beginConnect() with a request path
    or a %ws:// or %wss:// URL. A request path is empty or begins
    with `/`; an empty path selects `/`. The URL scheme is compared
    ignoring ASCII case: `ws` requires a plaintext client, and `wss`
    requires a client configured for TLS. Only the path and query of
    the URL become the request target; host and port always come from
    the client without comparing the URL host. The optional second
    argument sets the Origin header.

    %header() accesses %Client::request()'s header directly, with no
    separate copy. Set Authorization, Cookie, or other application
    fields there before %beginConnect(), while the client is idle.
    %beginConnect() preserves application fields, discards any
    prepared request body and query parameters, sets HTTP/1.1 GET,
    resets Trailer, and writes Connection, Upgrade,
    Sec-WebSocket-Version 13, Sec-WebSocket-Key, and the protocol
    offer. A nonempty Origin argument replaces a prepared Origin
    field; otherwise an existing Origin header is preserved. Do not
    modify the header while the handshake is pending.

    %addProtocol() offers one Sec-WebSocket-Protocol name in order,
    persisting across handshakes until %clearProtocols(). After a
    successful upgrade, %protocol() returns the single name echoed by
    the server, or empty when none was selected. An echoed protocol
    that was not offered fails the handshake.

    %connected() runs when the handshake finishes, for both success
    and failure. Call %endConnect() to observe the result. It requires
    status 101, Upgrade and Connection naming websocket (case-insensitive),
    no Sec-WebSocket-Extensions field (even empty, because no extension
    is offered), and the exact case-sensitive Sec-WebSocket-Accept
    digest (ignoring surrounding HTTP whitespace). Redirects are not
    followed. A failure throws %HttpError or %IOError, and repeated
    calls rethrow that error until the next %beginConnect().

    %reply() refers directly to %Client::reply(), so status codes and
    headers such as Retry-After or Set-Cookie remain inspectable from
    the %connected() slot before or after %endConnect(). The client
    resets its reply to status 200 with an empty header once the
    handshake request finishes sending; a subsequent timeout or
    connection loss leaves those defaults, and only a failure while
    sending can leave an earlier reply visible. After a rejected
    handshake, the reply stays readable until the next request on the
    same client finishes sending.

    @par Messages, control frames and lifecycle
    Once %endConnect() succeeds, %WebSocket uses the upgraded stream
    directly for %incoming(), %outgoing(), %beginSend()/%endSend(),
    %beginReceive()/%endReceive(), %beginPing()/%endPing(), %pong(),
    and %beginShutdown()/%endShutdown() as described in
    @ref Pt-Http-Page-WebSocket.

    When the protocol ends without an outstanding local shutdown,
    %closed() runs after the stream has already been released, so
    calling %close() there is optional and %closeCode()/%closeReason()
    remain readable. When a local shutdown completes through
    %shutdownReady(), call %endShutdown() and then %close(). %close()
    releases the stream without writing a frame and allows a later
    %beginConnect() on the same socket. %beginConnect() throws if a
    handshake is pending or a stream is still bound.

    Destruction of the underlying stream detaches the channel and
    ends pending transfers. Destroying %WebSocket from a ready slot is
    safe. Exceptions thrown from ready slots propagate out of the
    event loop rather than closing the stream with code 1006.

    @par Defaults and timeouts
    The handshake uses the timeout of %Client; after a finished 101
    that HTTP timeout stops and the WebSocket engine clocks take over.
    By default, %WebSocket sets the incoming data-message limit to
    1 MiB, the close timeout to 10000 ms, and disables the idle
    timeout, keepalive ping interval, and ping timeout (zero).

    Configure them with %setMaxMessageSize(), %setIdleTimeout(),
    %setPingInterval(), %setPingTimeout(), and %setCloseTimeout().
    No further ping is written while a manual ping or timed pong wait
    is outstanding. With a zero ping timeout, periodic keepalive pings
    may repeat after prior ping writes complete without establishing a
    failure deadline; an enabled idle timeout still applies. Whenever
    any timeout or keepalive is enabled, maintain a receive loop so
    pongs and peer closes are processed.

    @ingroup Pt-Http-WebSocket-Client
*/
class PT_HTTP_API WebSocket : public Pt::Connectable
{
    public:
        /** @brief Creates a WebSocket that handshakes through @a client.

            Stores a reference to @a client. The client must outlive
            this socket.
        */
        explicit WebSocket(Client& client);

        /** @brief Calls %close().

            Safe to destroy this socket from a ready slot.
        */
        ~WebSocket();

        /** @brief Returns the handshake header of the client's request.

            Set application headers before %beginConnect(), while the
            client is idle. The header belongs to the client and is
            not copied by the socket. Do not modify it while a
            handshake is pending.
        */
        MessageHeader& header();

        /** @brief Returns the handshake header of the client's request.
        */
        const MessageHeader& header() const;

        /** @brief Returns the reply of the client's handshake.

            Read status and headers from the %connected() slot,
            also if %endConnect() throws.
        */
        const Reply& reply() const;

        /** @brief Begins a client handshake for @a url.

            @a url is a request path beginning with /, an empty string
            selecting /, or a %ws:// or %wss:// URL. The scheme is
            compared ignoring ASCII case and must match the client's
            TLS setting. Host and port come from the client, without
            comparing the URL host. @a origin is the Origin header.

            Preserves application headers and discards any prepared
            request body. A nonempty @a origin replaces an existing
            Origin header. Upgrade fields and the protocol offer are
            set by the socket; body-framing fields are reset for the
            empty GET. Call %close() first if a stream is still bound.
            %closed() releases the stream before emitting, so no
            %close() is required afterward.

            @throw %std::logic_error if a handshake is still pending
            or a stream is still bound, or if ws is used with a secure
            client or wss with a non-secure client.
            @throw %std::invalid_argument if a full URL has an unsupported scheme.
            @throw %Pt::System::InvalidUri if the URL syntax is invalid,
            including a missing scheme.
        */
        void beginConnect(const std::string& url,
                          const std::string& origin = std::string());

        /** @brief Offers one Sec-WebSocket-Protocol name.

            Several calls offer several names, in order. The names
            remain for later %beginConnect() calls.

            @throw %std::invalid_argument if @a name is empty or is
            not a single protocol token.
        */
        void addProtocol(const std::string& name);

        /** @brief Drops every offered protocol name.
        */
        void clearProtocols();

        /** @brief Returns the protocol name echoed by the server.

            Empty before a finished handshake, and empty when the
            server selected no name.
        */
        const std::string& protocol() const
        { return _protocol; }

        /** @brief Returns the signal emitted when the handshake finishes.
        */
        Pt::Signal<WebSocket&>& connected()
        { return _connected; }

        /** @brief Completes the client handshake.

            Requires status 101, Upgrade and Connection naming the
            upgrade, no Sec-WebSocket-Extensions, and the
            Sec-WebSocket-Accept value for the key sent by this
            socket. A rejected response does not open a WebSocket
            stream.

            Rethrows the original asynchronous handshake error. The
            error remains available until the next %beginConnect().

            @throw %std::logic_error if the handshake is still pending.
            @throw %HttpError if the status is not 101, including 3xx,
            or if the Accept or protocol was rejected.
            @throw %IOError if sending or receiving failed.
        */
        void endConnect();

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
            with the same flag. The engine may still split this step
            into frames.

            @param finished True if this is the last part of the message.

            @throw %std::logic_error if a send is outstanding, the
            handshake is not finished, or a shutdown is queued.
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
            interval, or extend the close timeout. Timers do not pause
            between receives.

            @throw %std::logic_error if a receive is outstanding,
            the handshake is not finished, or the stream has ended.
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
            queued, or the handshake is not finished.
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
            the handshake is not finished, or a close is already queued.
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

        /** @brief Releases the stream and writes no frame.

            Does not block and emits nothing. The destructor calls
            this. Safe to call from a ready slot. %beginSend() and
            %beginReceive() then throw. No close frame leaves
            %closeCode() at 1006. A later %beginConnect() starts a
            new handshake on this socket.
        */
        void close();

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
        Pt::Signal<WebSocket&>& inputReady()
        { return _inputReady; }

        /** @brief Returns the signal emitted when data bytes were sent.
        */
        Pt::Signal<WebSocket&>& outputReady()
        { return _outputReady; }

        /** @brief Returns the signal emitted when a ping operation completes.

            Call %endPing() from the signal to observe a write error.
        */
        Pt::Signal<WebSocket&>& pingReady()
        { return _pingReady; }

        /** @brief Returns the signal emitted when a shutdown operation completes.

            The stream stays bound. Call %endShutdown() from the signal
            to observe a close-handshake error, then %close().
        */
        Pt::Signal<WebSocket&>& shutdownReady()
        { return _shutdownReady; }

        /** @brief Returns the signal emitted when the engine has ended the protocol.

            No local shutdown is outstanding. The stream is already
            released when the signal is emitted. %closeCode() and
            %closeReason() remain readable; calling %close() is optional.
        */
        Pt::Signal<WebSocket&>& closed()
        { return _closed; }

        /** @brief Returns the signal emitted for a received pong.

            The payload contains arbitrary bytes and is valid for the
            duration of the signal call. A pong does not change
            %incoming() or emit %inputReady().
        */
        Pt::Signal<WebSocket&, const std::string&>& pong()
        { return _pong; }

        /** @brief Closes the stream when a received data message exceeds @a maxSize.

            The default is 1 MiB. Zero disables the limit. The count is
            the declared payload of one data message from the first data
            opcode to FIN. The limit applies to received messages only.
            Sent messages are not limited.
        */
        void setMaxMessageSize(std::size_t maxSize);

        /** @brief Sets the inbound idle timeout to @a ms.

            The default is zero. Zero disables the idle timeout.
        */
        void setIdleTimeout(std::size_t ms);

        /** @brief Sets the keepalive interval to @a ms.

            The default is zero. Zero disables automatic keepalive pings.
        */
        void setPingInterval(std::size_t ms);

        /** @brief Closes the stream if a ping is unanswered for @a ms.

            The default is zero. Zero disables the ping timeout.
        */
        void setPingTimeout(std::size_t ms);

        /** @brief Closes the stream if a close handshake is unanswered for @a ms.

            The default is 10000 ms. Zero leaves the wait unbounded.
        */
        void setCloseTimeout(std::size_t ms);

    private:
        void parseUrl(const std::string& url);

        void onRequestSent(Client& client);

        void onReply(Client& client);

        void onHandshakeFinished();

        void onInputReady();

        void onOutputReady();

        void onPingReady();

        void onShutdownReady();

        void onPeerClosed();

        void onPong(const std::string& payload);

    private:
        Client*                  _client;
        WebSocketChannel*        _channel;
        std::string              _path;
        std::string              _protocol;
        std::string              _acceptKey;
        std::vector<std::string> _protocols;
        std::exception_ptr       _error;
        bool                     _connecting;
        Pt::Signal<WebSocket&>   _connected;
        Pt::Signal<WebSocket&>   _inputReady;
        Pt::Signal<WebSocket&>   _outputReady;
        Pt::Signal<WebSocket&>   _pingReady;
        Pt::Signal<WebSocket&>   _shutdownReady;
        Pt::Signal<WebSocket&>   _closed;
        Pt::Signal<WebSocket&, const std::string&> _pong;
};

} // namespace Http

} // namespace Pt

#endif
