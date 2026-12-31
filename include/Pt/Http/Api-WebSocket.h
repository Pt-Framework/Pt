/* Copyright (C) 2005-2013 by Dr. Marc Boris Duerner
   SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
*/

#ifndef PT_HTTP_API_WEBSOCKET_H
#define PT_HTTP_API_WEBSOCKET_H

/** @addtogroup Pt-Http-WebSocket

    @brief Upgrade an HTTP connection to a bidirectional message stream.

    WebSocket is a protocol that begins as HTTP and then uses the same
    connection as a bidirectional message channel. HTTP is a sequence
    of request and reply exchanges, and the client always starts the
    next exchange. After a WebSocket handshake the two sides send
    complete payloads independently, for as long as the connection
    remains open. That is the reason to upgrade: a live feed, a
    remote editor, or any conversation that cannot wait for the next
    request.

    The handshake is still HTTP. The client sends a GET whose
    Connection field contains Upgrade, whose Upgrade field is
    websocket, and whose Sec-WebSocket-Key is sixteen random bytes
    encoded as Base64. Sec-WebSocket-Version is 13, the version of
    RFC 6455. An Origin field is common when a browser is the client.
    The server answers with status 101 Switching Protocols, repeats
    the Upgrade, and returns Sec-WebSocket-Accept, which is the
    Base64 encoding of the SHA-1 of that key concatenated with the
    RFC 6455 GUID. Sec-WebSocket-Protocol offers subprotocol names.
    The server selects at most one of those names and writes that
    one name back. No echo means no subprotocol was agreed. After
    that 101 the bytes on the connection are WebSocket frames, not
    HTTP messages. A later HTTP request on the same connection would
    be a protocol error.

    On the wire a frame has an opcode, a FIN bit, a payload length,
    and, on every frame a client writes, a four-byte masking key.
    Opcode 1 is a text message, opcode 2 is a binary message, and
    opcode 0 continues the data message that is already open. Opcode
    8 is close, 9 is ping, and 10 is pong. FIN false means more
    frames of the same message follow. The application unit is the
    message: every frame from the first data opcode through the frame
    that has FIN set. The engine may split one payload into several
    frames. The application does not read an opcode, a FIN bit, or a
    continuation.

    Masking is a client-to-server rule of the protocol. Every frame a
    client writes is XOR-masked with a 32-bit key so that a
    misbehaving client cannot inject a crafted frame that looks like
    an HTTP request to an intervening proxy. A server writes unmasked
    frames. The mode is fixed when the upgraded stream opens. The
    engine applies it. The application does not supply a mask.

    A text message is UTF-8 over the whole message, not per frame. A
    binary message is an uninterpreted payload. Ping, pong, and close
    are control frames. They are not messages. A ping asks the peer
    to answer with a pong of the same payload, at most 125 bytes. A
    close frame carries a status code and an optional UTF-8 reason,
    at most 123 bytes of reason text, and starts the close handshake.

    This API keeps the HTTP split between the message and the
    connection. The HTTP owner keeps the TCP connection and the
    upgraded stream. The framing layer writes frames into that
    stream. Callers never construct a payload object. Each side of
    the conversation holds two payloads for the life of the stream:
    one that a receive fills, and one that a send writes. Those two
    payloads may move at the same time. One send and one receive may
    be outstanding concurrently; starting a second operation on the
    same direction while the first is still outstanding is an error.

    @par Streaming messages
    The example streams a two-part text message with %beginSend(false)
    followed by %beginSend(true), and reads an incoming message
    incrementally across receive steps.

    @code{.cpp}
    bool sendFinalPart = false;

    void onOutputReady(Pt::Http::WebSocket& socket)
    {
        Pt::Http::WebSocketProgress progress = socket.endSend();
        if( ! progress.finished() )
        {
            socket.beginSend(sendFinalPart);
            return;
        }

        if( ! sendFinalPart )
        {
            sendFinalPart = true;
            socket.outgoing().body() << " world";
            socket.beginSend(true);
            return;
        }

        socket.outgoing().clear();
    }

    void onInputReady(Pt::Http::WebSocket& socket)
    {
        Pt::Http::WebSocketProgress progress = socket.endReceive();
        if(progress.body())
        {
            std::string chunk(socket.incoming().available(), '\0');
            if( ! chunk.empty() )
                socket.incoming().body().read(&chunk[0], chunk.size());
        }

        if( ! progress.finished() )
        {
            socket.incoming().discard();
            socket.beginReceive();
            return;
        }

        socket.incoming().clear();
        socket.beginReceive();
    }

    socket.outgoing().setType(Pt::Http::WebSocketMessage::Text);
    socket.outgoing().body() << "hello";
    socket.beginSend(false);
    socket.beginReceive();
    @endcode

    The outgoing payload is %outgoing() and the incoming payload is
    %incoming(). Both are %WebSocketMessage objects. Set the type to
    %Text or %Binary, write the body, and call %beginSend(). Call
    %beginSend(false) while more body will be written, then
    %beginSend(true) for the last part. %outputReady() reports that
    data bytes were sent, and %endSend() returns %WebSocketProgress.
    If the current send step is not finished, call %beginSend() again
    with the same completion flag.

    %beginReceive() starts frame processing and fills %incoming().
    %inputReady() reports that data bytes were received, and
    %endReceive() returns %WebSocketProgress. %header() means this
    step processed the opening data opcode, so the type is known.
    %continuation() means this step processed a later data frame of
    the same message. %body() means payload bytes were processed on
    this step. %finished() means the data message is complete. While
    a receive is not finished, discard the consumed body and call
    %beginReceive() again. After %finished(), %clear() drops the body
    and resets the type so the same object can carry the next message.
    The server facade %WebSocketSession exposes the same begin and end
    methods and the same ready signals, with %WebSocketSession&.

    @par Control frames and shutdown
    Heartbeats, shutdown, and close are socket operations, not data
    messages.

    @code{.cpp}
    void onShutdownReady(Pt::Http::WebSocket& socket)
    {
        try
        {
            socket.endShutdown();
        }
        catch(const Pt::System::IOError&)
        {
            // inspect socket.closeCode() / socket.closeReason() if needed
        }

        socket.close();
    }

    socket.beginPing("are you there", 13);
    socket.beginShutdown(1000, "done");
    @endcode

    %beginPing() enqueues a ping frame and reports completion through
    %pingReady() and %endPing(). A received ping is answered by the
    engine with a pong of the same payload, and a received pong is
    reported through %pong(). Neither is delivered through
    %incoming(), and neither emits %inputReady() or %outputReady().

    %beginShutdown() enqueues a close frame with a status code and an
    optional UTF-8 reason, and reports completion through
    %shutdownReady() and %endShutdown(). Only codes 1000 to 1003,
    1007 to 1014 and 3000 to 4999 can be sent; others are reserved or
    undefined, and a received close frame with one of them fails the
    stream with code 1002. A received close is answered by the engine;
    a peer code that must not be written is answered with 1000 rather
    than echoed. After a local shutdown, no more data frames or pings
    are sent, and while no receive is outstanding the engine discards
    incoming data frames (including unread bytes still buffered in
    %incoming()) until the peer close arrives or the close timeout
    expires.

    %close() releases the stream immediately and writes no frame. It
    does not block and emits no ready signals. The destructor calls
    it. Pending transfers are cancelled and buffers are discarded.
    The framed stream is not resumed, and subsequent %beginSend() or
    %beginReceive() calls throw.

    @par Error reporting and lifecycle
    One protocol-end event has one reporter. An active shutdown
    reports the handshake outcome, including a protocol or I/O error
    while waiting for the peer close. In the open state, an I/O or
    protocol error on an active receive reports that receive. When
    neither reports the end, %closed() runs on the client and
    %peerClosed() runs on the session. On the client, %closed()
    releases the stream before emitting, so calling %close() there is
    optional; call %close() after %endShutdown() completes a local
    shutdown. On the server session, %close() runs automatically after
    %peerClosed() or %shutdownReady() returns, and %released() runs
    once the bind has ended so the servlet can release the session.

    A transport I/O error on one direction is retained for subsequent
    begin calls on that same direction without cancelling the other
    direction. By contrast, a WebSocket protocol violation fails the
    framed stream immediately and is reported as %WebSocketError,
    which derives from %IOError. Framing violations (RSV bits without
    a negotiated extension, a reserved opcode, a continuation with no
    open message, a new data opcode before FIN, a masking error, or an
    unwritable close status code) fail the stream with code 1002.
    Invalid UTF-8 in a text message, checked incrementally across
    fragments even after %discard(), fails the stream with code 1007.
    A received data message whose declared size from the first data
    opcode to FIN exceeds the configured limit, including bytes
    already discarded, fails the stream with code 1009 before that
    payload is buffered. Handshake failures before the framed stream
    opens throw %HttpError.

    On the client, an exception thrown by a ready slot leaves the
    event loop without becoming a transfer failure or setting code
    1006. On the server session, an %IOError from %inputReady(),
    %outputReady(), %pingReady() or %shutdownReady() closes the
    session instead of propagating to the event loop. %closeCode() and
    %closeReason() report the close frame received from the peer; the
    code and reason passed to %beginShutdown() are only sent. No close
    frame leaves the code at 1006 and the reason empty, except that a
    protocol violation detected while reading reports the code of the
    violation.

    @par Timeouts, keepalive and limits
    The handshake uses the HTTP timeout of the client or server. A
    finished 101 stops that timeout on the connection. After that, the
    engine enforces the configured incoming data-message limit and
    four clocks: idle timeout, keepalive ping interval, ping timeout,
    and close timeout. Zero disables a limit or clock.

    Both client and server default the incoming data-message limit to
    1 MiB and the close timeout to 10000 ms. On the client, idle
    timeout, ping interval, and ping timeout default to zero; on the
    server service, ping interval defaults to 30000 ms while idle and
    ping timeout default to zero.

    Incoming data, received pings, and received pongs restart the idle
    timeout and keepalive interval; sending restarts neither. After
    interval silence the engine writes an empty keepalive ping while
    open, even without an outstanding receive, and does not emit
    %pingReady(). Only a processed pong stops a ping wait; an incoming
    ping does not. Because incoming control frames are processed only
    while input is pumped, maintain a receive loop whenever timeouts
    or keepalive are enabled -- even for send-only traffic -- so pongs
    and peer closes are read promptly. Before shutdown, each
    successful %beginReceive() restarts the idle timeout and renews an
    already running ping wait, without starting a new ping wait or
    changing the keepalive interval or close timeout.

    The HTTP owner still owns the stream. Opening a client socket
    uses the HTTP user agent of the client chapter. Accepting a
    server session uses the service mapping of the server chapter.
    The following client and server sections cover those two tasks
    from the handshake onward.
*/

#endif
