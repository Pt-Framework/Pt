/* Copyright (C) 2026 by Marc Boris Duerner
   SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
*/

#ifndef PT_HTTP_API_WEBSOCKETCLIENT_H
#define PT_HTTP_API_WEBSOCKETCLIENT_H

/** @addtogroup Pt-Http-WebSocket-Client

    @brief Handshake through an HTTP client and send messages on the
    upgraded stream.

    A client WebSocket is the handshake plus the message surface on
    the stream that handshake produces. Host, port, event loop,
    timeout and TLS stay settings of the HTTP user agent. The socket
    stores a reference to that agent and does not own it, so the
    agent must outlive the socket, including a handshake that is
    still waiting on the loop. After a finished 101 the socket
    formats the stream the client already owns. The client still
    owns the connection. Closing the socket closes the stream. The
    socket does not own the stream.

    The example completes the handshake and then writes a text
    message.

    @code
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
    socket.beginConnect("/ws");
    loop.run();
    @endcode

    Construct %WebSocket with the %Client that performs the
    handshake. Connect %connected() and call %beginConnect() with a
    request path, or with a %ws:// URL whose host and port are
    already the client's endpoint. The path and query of that URL
    become the request URL; the client does not take the host from
    the URL. The optional second argument is the Origin header.

    %WebSocket::header() refers directly to %Client::request()'s
    header. Set Authorization, Cookie or other application fields
    before the handshake, while the client is idle. Those fields
    remain in the request; the socket keeps no separate copy.
    %beginConnect() discards a prepared body and query parameters
    from an earlier request, sets HTTP/1.1 and the new target, and
    resets Trailer for an empty GET. The writer determines
    Content-Length and Transfer-Encoding. The Upgrade fields, key, version and protocol offer
    are controlled by the socket. A nonempty Origin argument
    replaces a prepared Origin field; otherwise it is preserved.
    Do not modify the header while the handshake is pending.

    %beginConnect() fills a GET with Connection, Upgrade,
    Sec-WebSocket-Version 13 and Sec-WebSocket-Key, and sends it
    through the client. %addProtocol() offers one
    Sec-WebSocket-Protocol name before that send. Several calls
    offer several names, in order. The names remain until
    %clearProtocols(). The protocol offer is built from these names
    rather than a manually prepared protocol field.

    The server confirms the handshake with Sec-WebSocket-Accept:
    the Base64-encoded SHA-1 digest of the transmitted key followed
    by the fixed WebSocket GUID. The client requires status 101,
    Connection and Upgrade naming the upgrade to websocket, no
    Sec-WebSocket-Extensions, and that exact Accept value before it
    opens a stream. The client offers no extension, so a
    Sec-WebSocket-Extensions field in the reply, even an empty one,
    is unsolicited and fails the handshake. Leading and
    trailing HTTP whitespace is ignored; the digest is case-sensitive.
    A missing, empty or different Accept fails the handshake.
    %connected() reports completion for success and failure alike;
    call %endConnect() to observe the result. A handshake rejection
    throws %HttpError, and repeated calls keep reporting that error
    until the next %beginConnect(). The error does not carry the
    reply. %WebSocket::reply() refers directly to %Client::reply(),
    like %header() does for the request, so the application reads the
    status and fields such as Retry-After or Set-Cookie there. The
    reply belongs to the client and is not copied. It is the reply of
    this handshake once %connected() reports a finished receive. If
    the handshake failed earlier, it is the last finished reply of
    that client, or status 200 with an empty header if there was none.
    Another request on the same client replaces it.

    %protocol() is the single name the server echoed,
    or empty when the server selected none. An echo that was not
    offered fails the handshake. After that success the socket no
    longer uses the client for messages. A client masks every frame
    it writes. %beginConnect() throws if a handshake is still
    pending or a stream is still bound. After %close(), a later
    %beginConnect() starts a new handshake on the same socket.

    %close() releases the stream and writes no frame. The destructor
    calls it. A later %beginConnect() is then allowed. When the peer
    closes the connection and no local shutdown is outstanding,
    %closed() runs while a receive is pumping input; call %close()
    from that signal. An outstanding shutdown completes through
    %shutdownReady(), and an I/O or protocol error during an active
    receive is reported through %inputReady() and %endReceive().
    Without an outstanding receive or shutdown, incoming control
    frames and peer closes are not processed.
    Destruction of the stream detaches the channel. It ends an
    outstanding send or receive. The owner deletes this socket.
    Destroying it from a ready slot is safe.
    The handshake uses the timeout of the client. After the upgrade
    that timeout is stopped. %setIdleTimeout() bounds inbound
    silence, %setPingInterval() a keepalive ping after inbound
    silence, %setPingTimeout() an unanswered ping, and
    %setCloseTimeout() a close handshake the peer never answers.
*/

#endif
