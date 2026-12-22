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

    %WebSocket is the client side of a WebSocket upgrade. It performs
    the HTTP handshake through an HTTP user agent and then sends and
    receives payloads on the stream that handshake produces. Host,
    port, event loop, timeout and TLS are settings of that agent.
    The handshake uses the client's timeout. The socket stores a
    reference and does not own it, so the agent must outlive the
    socket, including a handshake that is still waiting on the loop.
    After a finished 101 the socket formats the stream the client
    already owns. %setIdleTimeout() bounds inbound silence,
    %setPingInterval() a keepalive ping after inbound silence,
    %setPingTimeout() an unanswered ping, and %setCloseTimeout()
    a close handshake the peer never answers.
    The client still owns the connection.
    Closing the socket closes the stream. The socket does not own the
    stream. A client masks every frame it writes.

    The example completes the handshake and then writes a text
    message.

    @code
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
    Pt::Http::WebSocket socket(client);
    socket.connected() += Pt::slot(onConnected);
    socket.outputReady() += Pt::slot(onOutputReady);
    socket.inputReady() += Pt::slot(onInputReady);
    socket.beginConnect("/ws");
    loop.run();
    @endcode

    Construct the socket with the %Client that performs the
    handshake. Connect %connected() and call %beginConnect() with a
    request path, or with a %ws:// or %wss:// URL. A request path is
    empty or begins with /; an empty path selects /. The URL scheme
    is compared ignoring ASCII case: ws requires a plaintext client,
    and wss requires a client configured for TLS. Only the path and
    query of that URL become the request URL. Host and port come from
    the client; the URL host is not compared with the client's host.
    The optional second argument is the Origin header.

    %header() accesses the client's request header directly. Set
    Authorization, Cookie or other application fields there before
    %beginConnect(), while the client is idle. No separate header
    copy is held by the socket. %reply() likewise refers to the
    client's reply. %beginConnect() preserves these
    fields, discards a prepared body, and sends an empty HTTP/1.1
    GET. It resets body-framing fields and sets the Upgrade fields,
    version, key and protocol offer itself. A nonempty Origin
    argument replaces an existing Origin field; otherwise that
    field is preserved. Do not edit the header during a handshake.

    %connected() reports the handshake's completion, including a
    failure. %endConnect() accepts only status 101 with the
    Sec-WebSocket-Accept value for the key this socket sent. The
    reply must also list Upgrade in Connection and websocket in
    Upgrade, ignoring case. A Sec-WebSocket-Extensions field in the
    reply, even an empty one, fails the handshake, because the socket
    offers no extension. A missing, empty or different Accept fails
    before any stream is opened. HTTP whitespace around the value is
    ignored; the value itself is case-sensitive. %endConnect() throws
    %HttpError if the handshake failed. The error does not carry the
    reply. %reply() is the reply of the client, with the status and
    the header fields such as Retry-After or Set-Cookie. Read it from
    the %connected() slot, before or after %endConnect(). It belongs
    to the client and is not copied. It is the reply of this
    handshake once %connected() reports a finished receive. The
    client's reply is reset to status 200 with an empty header when
    the handshake request finishes sending. A subsequent timeout or
    connection loss before a reply arrives leaves these defaults.
    Only a failure while sending can leave an earlier client reply
    visible.
    Another request on the same client replaces it.
    %addProtocol() offers one Sec-WebSocket-Protocol name before
    %beginConnect(). Several calls offer several names, in order.
    The names remain until %clearProtocols(). After a finished
    handshake %protocol() is the single name the server echoed, or
    empty when the server selected none. An echo that was not
    offered fails the handshake. After that success the socket no
    longer uses the client for messages. %close() unbinds the
    stream. A later %beginConnect() starts a new handshake on the
    same socket. %beginConnect() throws if a handshake is still
    pending or a stream is still bound.

    The socket owns two %WebSocketMessage objects, %incoming() and
    %outgoing(), the way a client owns a request and a reply. Set
    the type, write the body, and call %beginSend(). Call
    %beginSend(false) while more body will be written, then
    %beginSend(true) for the last part. %outputReady() reports that
    data bytes were sent. %endSend() returns %WebSocketProgress. If
    the send step is not finished, %beginSend() continues it with
    the same completion flag. %beginReceive() fills %incoming().
    %inputReady() reports that data bytes were received.
    %endReceive() returns progress. After %finished(), %clear()
    drops the body so the same object can carry the next message.
    %beginReceive() starts frame processing. Until then, incoming
    frames stay in the stream. Control frames are processed while a
    receive is outstanding. A local %beginShutdown() also keeps input
    running until the peer replies with its close frame. The two are
    independent: a receive started before or during a shutdown still
    delivers what the peer sent before that reply.

    Applications using the idle timeout, keepalive interval or ping
    timeout must maintain a receive loop, even when they only send
    messages. Complete each receive with %endReceive(), consume or
    discard its payload, and promptly start the next %beginReceive().
    Otherwise pong and peer-close frames remain unread, even if the
    peer has already sent them. Keepalive pings are still written and
    enabled timeouts keep running during gaps between receives, so a
    live peer can be disconnected when the application does not read.

    Before shutdown, each successful %beginReceive() restarts the idle
    timeout and renews an already running ping timeout, for either a
    manual or a keepalive ping. This gives the next read a full
    observation window after application processing, at the cost of
    delaying detection of an unresponsive peer on each renewal. It
    neither starts a new ping wait nor changes the keepalive interval
    or close timeout. Sending renews neither observation window. A
    receive cannot revive a protocol that a timeout has already ended.

    Ping, pong, shutdown and close are socket operations, not
    messages.

    @code
    socket.beginPing();
    socket.beginShutdown(1000, "done");
    socket.close();
    @endcode

    %beginPing() enqueues a ping. %pingReady() reports that its frame
    was written; call %endPing() from that signal to observe a write
    error. A received ping is answered by the engine. After a close
    frame is queued nothing further is written, so %beginPing() throws
    and a received ping is no longer answered. A received pong
    is reported by %pong(). Neither is delivered through %incoming().
    %beginShutdown() enqueues a close frame with a status code and a
    reason, then keeps reading until the peer replies. %shutdownReady()
    reports the completed handshake; call %endShutdown() from that
    signal to observe an error. A peer that never starts a receive
    never replies, so %setCloseTimeout() bounds that wait. It
    defaults to ten seconds. Zero leaves the wait unbounded.
    %setPingInterval() writes a keepalive ping after inbound silence.
    %setPingTimeout() bounds that ping and an unanswered %beginPing().
    Interval, ping and idle default to zero on this type. A
    received close is answered by the engine. When no local shutdown
    is outstanding, %closed() reports that the protocol has ended.
    The stream stays bound. Call %close() from that signal. An
    outstanding shutdown completes through %shutdownReady(); call
    %endShutdown() and then %close(). %beginReceive() and
    %beginShutdown() then throw. %closeCode() and %closeReason()
    report the close frame received from the peer; the code and reason
    passed to %beginShutdown() are only sent. No close frame leaves
    the code at 1006 and the reason empty. %close() releases the stream and writes no
    frame. It does not block and emits nothing. The destructor calls
    it. A later %beginConnect() starts a new handshake on this
    socket. Destruction of the stream detaches the channel. The
    owner deletes this socket. Destroying it from a ready slot is
    safe.

    On the server the application does not construct this type. The
    server facade is %WebSocketSession, which exposes the same
    message operations and the same ready signals without a client
    handshake.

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

            The reply belongs to the client and is not copied by the
            socket. It is the reply of this handshake once
            %connected() reports a finished receive; read the status
            and header fields there, also after %endConnect() threw.
            The client's reply is reset to status 200 with an empty
            header when the handshake request finishes sending. A
            failure before a reply arrives leaves these defaults;
            only a failure while sending can leave an earlier client
            reply visible. After a rejected
            handshake, status and headers remain readable until the
            next request on the same client finishes sending.
            Redirects are not followed.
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
            empty GET. After a finished handshake call %close()
            before this.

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
            stream. Its status and headers remain in %reply() until
            the next request finishes sending. Redirects are not
            followed.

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
            interval or extend the close timeout. Timers do not pause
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

            No local shutdown is outstanding. The stream stays bound.
            Call %close() from the signal.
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

            Zero disables the limit. The count is the declared payload
            of one data message from the first data opcode to FIN. The
            limit applies to received messages only. Sent messages are
            not limited.
        */
        void setMaxMessageSize(std::size_t maxSize);

        /** @brief Sets the inbound idle timeout to @a ms.

            Zero disables the idle timeout. Incoming data, a received
            ping, and a received pong restart it. Before shutdown, each
            successful %beginReceive() also restarts it. Sending does
            not. The timer keeps running without an outstanding receive.
        */
        void setIdleTimeout(std::size_t ms);

        /** @brief Writes a keepalive ping after @a ms without an incoming frame.

            Zero disables the interval. Incoming data, a received ping,
            and a received pong restart it. Neither sending nor starting
            a receive restarts the interval. The engine writes an empty
            ping even without an outstanding receive. That ping does
            not emit %pingReady(). No further ping is written while a
            ping operation or timed pong wait is outstanding.

            With a zero ping timeout, periodic pings can continue after
            preceding ping writes complete, even without receives or
            replies. They establish no failure deadline; an enabled idle
            timeout still applies. With a nonzero ping timeout,
            %setPingTimeout() bounds the pong wait. Keep a receive
            outstanding to process the reply.
        */
        void setPingInterval(std::size_t ms);

        /** @brief Closes the stream if a ping is unanswered for @a ms.

            Zero disables the ping timeout. The wait starts at
            %beginPing() and at a keepalive ping. Before shutdown, each
            successful %beginReceive() renews an already running wait
            for another @a ms. This can delay detection of a silent peer.
            A receive alone does not start a wait.

            A processed pong stops the wait; an incoming ping does not.
            Without an outstanding receive, a pong remains unread and
            the timeout keeps running, even if the peer has replied.
        */
        void setPingTimeout(std::size_t ms);

        /** @brief Closes the stream if a close handshake is unanswered for @a ms.

            Zero leaves the wait unbounded. The default is ten seconds.
            The wait starts at %beginShutdown().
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
