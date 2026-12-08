# WebSocket

A WebSocket is a bidirectional stream of messages after an HTTP
upgrade. The application sends and receives text or binary messages.
Framing, fragmentation, masking, and control frames stay inside the
engine. The HTTP core knows no WebSocket frames.

This is the model. Implementation state lives in the proposal.

## Two facades

`WebSocket` is the client. The application constructs it, holds the
`Client` that performs the handshake, and stores its own state beside
it. After a finished handshake the client still owns the connection
and the stream.

`WebSocketSession` is the server. The service creates one session per
accepted stream. The application derives the session and holds its
domain there. The session is the server facade. There is no socket
beside it.

Both expose the same message operations and the same ready signals.
One accepted stream is one bind. A second bind throws.

## Message

The public unit is a message. A message is text or binary. It has a
body. It has no opcode, no FIN bit, no mask, and no RSV bits.

Each facade owns two messages, `incoming()` and `outgoing()`, the way
`Client` owns `request()` and `reply()`. The application does not
construct them. They live for the life of the stream.

```cpp
class WebSocketMessage
{
    public:
        enum Type { Unknown, Text, Binary };

        Type type() const;
        void setType(Type type);

        std::iostream& body();
        std::size_t available() const;
        std::size_t pending() const;
        void discard();
        void clear();
};
```

`Unknown` means no data type yet. The application sets the type of
the outgoing message. The engine sets the type of the incoming
message from the first data frame. `discard()` drops the buffered
body and leaves the type. `clear()` drops the body and sets the type
to `Unknown`. After a finished message the application calls
`clear()`.

## Two directions

One receive and one send may be outstanding. A begin is outstanding
until the matching end. A second begin on the same direction throws.
After an end that is not finished, the next begin continues the same
message. After `finished()`, the next begin starts a new message.
Starting one direction does not cancel the other.

The matching ready notification completes a step. `endSend()` and
`endReceive()` are valid only after `outputReady()` or `inputReady()`,
respectively, or after the corresponding I/O failure notification.
They throw `std::logic_error` while the operation is still pending or
after a local `close()`.

```cpp
void beginSend(bool finished = true);
WebSocketProgress endSend();
Signal<WebSocket&>& outputReady();

void beginReceive();
WebSocketProgress endReceive();
Signal<WebSocket&>& inputReady();
```

The session exposes the same signals with `WebSocketSession&`.

A send writes `outgoing()`. The application sets the type, writes
the body, and calls `beginSend()`. `beginSend(false)` means more
body will follow. `beginSend(true)` is the last part of the
message. `beginSend()` throws if the type is `Unknown`.
`outputReady()` reports that data bytes were sent. `endSend()`
returns `WebSocketProgress`. The engine may still split this step
into several frames. The application does not see that split.

A receive fills `incoming()`. `inputReady()` reports that data bytes
were received. `endReceive()` returns `WebSocketProgress`. If the
receive is not finished, the application discards the consumed body
and calls `beginReceive()` again. The type stays. `finished()` means
the data message is complete.

`header()` means this step processed the opening data opcode. It
can be true without `body()`, when that opcode has arrived and the
payload is empty. `continuation()` means this step processed a
later data frame of the same message. `body()` means this step
moved payload. `finished()` means the message is complete, not that
a frame was parsed. Either end can report body bytes before the
message is finished. Neither ready signal waits for the whole
message.

`beginSend()` with the default completion flag has a complete body
before the call. Partial `outputReady()` steps still occur when the
engine splits that body. `beginSend(false)` produces the body while
the send is in progress.

## Frames stay internal

The engine is the only code that writes or parses a frame.

On input it reassembles until FIN. A continuation extends the current
data message and does not change its type. A control frame between
two fragments is consumed by the control plane. It does not become
`incoming()`, it does not emit `inputReady()`, and it does not finish
the data message. A new data opcode before FIN is a protocol error.

On output the engine fragments the body at its frame limit. Every
fragment but the last has FIN clear. The last has FIN set. A client
masks. A server does not. The application does not supply a mask.

`beginReceive()` starts frame processing. Until then, frames stay in
the stream. During a receive the engine consumes control frames and
delivers data payloads to `incoming()` through `inputReady()`. The
application consumes or discards those bytes before it starts the
next receive step. One direction is never cancelled to free the
other.

A text message is UTF-8 over the whole message, not over one
fragment. The engine validates it as the bytes arrive. A sequence
that ends in the middle of a code unit is valid so far if the next
fragment can complete it. It is invalid when FIN arrives and the
sequence is still incomplete, and it is invalid as soon as a byte
cannot continue the sequence. `discard()` does not turn the check
off. Invalid text from the peer fails the stream with close code
1007. Binary is not checked.

`maxMessageSize()` limits one data message. The count runs from the
first data opcode to FIN, including bytes the application has already
discarded. It is not a frame limit and not a buffer limit. A declared
length that would exceed it fails the stream with close code 1009
before that payload is buffered. `beginSend()` of an outgoing message
over the limit throws. Zero disables the limit. How much unread data
the engine holds ahead of the application is flow control. That limit
is later.

RSV bits without a negotiated extension, a reserved opcode, a
continuation with no open message, a masking error, and a close
frame whose status code must not appear on the wire each fail the
stream with close code 1002. Valid close codes are 1000 to 1003,
1007 to 1014, and 3000 to 4999. An extension, if one is added later, is
negotiated at the handshake and applied by the engine before the body
is visible.

Failing the stream is not a close handshake. The frame stream is
unusable from that point, so the engine completes an outstanding
receive with that error, writes its close frame, and does not wait
for the peer to answer. The stream stays bound. `closeCode()` is the
code of the violation. A later `beginReceive()` throws the same
error. When no receive is outstanding, `closed()` runs. During a
local close handshake a protocol or I/O error is reported by the
outstanding shutdown. An outstanding receive stays pending, as after
a peer close. A protocol error still writes the local close frame
before `shutdownReady()`. An I/O error does not wait. The engine
does not wait for the peer close. `closeCode()` is 1006, because no
close frame was received.

## Control plane

Ping and pong are socket operations. They are not a
`WebSocketMessage` and not a second public write. They do not emit
`inputReady()` or `outputReady()`. They do not finish a data message,
and they do not free the data channel.

The engine sees an incoming control frame only while it reads, that
is while a receive or a close handshake holds the input. An endpoint
that never starts a receive answers neither a ping nor a close.

```cpp
void ping(const char* payload = 0, std::size_t n = 0);
Signal<WebSocket&, const std::string&>& pong();
```

`ping()` enqueues a ping of at most 125 bytes. A longer payload
throws. A second `ping()` enqueues another. Each is written, and the
peer answers each. `ping()` does not require the data send to be
idle. A ping may be written between two data fragments of the current
message. `outputReady()` still means that data bytes were sent. A
close frame is the last frame this side writes, so a `ping()` after a
close is queued throws.

A received ping is answered by the engine with a pong of the same
payload. The application does not call `sendPong()`. Answering the
ping restarts the idle timer. A received ping is not delivered. A
ping that arrives after a close is queued restarts the idle timer and
is not answered. A signal for a received ping can be added later.

A received pong is consumed. It does not become `incoming()`. If a
`ping()` is still outstanding, the payload is compared and that ping
is retired. An unsolicited pong is valid. The facade sees the pong
through `pong()`. An unanswered ping is facade state. The
application may shut the stream down from it. The idle timeout
remains the limit without a finished transfer.

## Close

Ending a WebSocket is three events. `shutdown()` is the close
handshake the application starts. `closed()` is the lifetime event
when the engine ends the protocol. `close()` closes the stream.

```cpp
void shutdown(unsigned code = 1000,
              const std::string& reason = std::string());
Signal<WebSocket&>& closed();
void close();

unsigned closeCode() const;
const std::string& closeReason() const;
```

`shutdown()` enqueues a close frame. The code defaults to 1000. The
reason is UTF-8 and at most 123 bytes. A longer reason or invalid
UTF-8 throws. A code outside 1000 to 1003, 1007 to 1014, and 3000 to
4999 throws. Those codes are reserved or undefined and are not written
on the wire. A second `shutdown()` throws. After a local close is queued,
`beginSend()` throws. The close frame is written after the current
data frame. It does not wait for `endSend()` and does not cut a frame.
After a local close is queued, the engine keeps reading until the
peer close or `closeTimeout()`, even when no `beginReceive()` is
outstanding. A peer that never starts a receive never answers, so
that timeout is the bound on the wait. Zero leaves the wait
unbounded. The client and the service default it to ten seconds. During that close-only phase it discards data frames and
continues to process control frames. When a receive is outstanding,
data that arrives before the peer close is still delivered normally.
The handshake completes through `shutdownReady()`. `endShutdown()`
returns that operation to idle or throws. On the client, the
application then calls `close()`. On the session, the session
closes after `shutdownReady()` returns. `closed()` does not run
for this handshake.

A received close is consumed. It does not become `incoming()` and
does not emit `inputReady()`. If this side has not sent a close
frame, the engine answers with a close frame. A peer code that must
not be written is not echoed. The reply is 1000. If a data message
was open, its body is discarded. After the reply has been written,
the protocol has ended. The engine does not call `close()` on the
facade and does not unbind the stream. Send, receive, and ping that
are still outstanding stay pending. `beginSend()`, `beginReceive()`,
`beginPing()`, and `beginShutdown()` throw. `closeCode()` and
`closeReason()` are already set.

When no local shutdown is outstanding, that protocol end is
`closed()`. `closed()` is not an error. `endReceive()` and
`endSend()` do not report it. `inputReady()` and `outputReady()`
do not run.

On the client, the application calls `close()` after `closed()`.
The destructor calls `close()`. After `close()`, `beginConnect()`
starts a new handshake on the same socket.

On the session, `peerClosed()` notifies the application. After
that signal returns, the session closes. A `peerClosed()` slot
need not call `close()`. A session that connects no
`peerClosed()` slot is still released.

`close()` closes the stream, cancels pending operations without
their ready signals, and emits nothing. The stream ends the bind.
On the session, that releases the session. `released()` runs when
the bind has ended and the stream is gone. After that signal
returns, the servlet moves the session off the live list onto a
closing list and posts an empty event. The event handler releases
whatever is on that list. Destroying the connection closes the
stream the same way, so `released()` runs without `peerClosed()`.
The servlet destructor
releases remaining sessions on both lists. An idle timeout and a
read that returns no bytes take the same protocol-end path, with
close code 1006.

One event has one reporter. An outstanding shutdown reports the
handshake, including a protocol or I/O error while waiting for the
peer close. In `Open`, an I/O or protocol error on an outstanding
receive reports that receive. `closed()` runs when neither of those
operations reports the end.

An I/O error on an outstanding receive or send stores the exception
and leaves the stream open. The ready signal of that transfer runs,
and the matching end throws `IOError`. A protocol violation throws
`WebSocketError`, which is an I/O error. A throw from a ready slot
leaves the event loop. The engine does not store it as a transfer
failure and does not set close code 1006. The other direction is
unaffected. On the client, the application calls `close()`. On the
session, an `IOError` from `inputReady()`, `outputReady()`,
`pingReady()`, or `shutdownReady()` closes the session. `closed()`
and `pong()` are notifications; an `IOError` from those slots
reaches the event loop. The
direction that failed keeps the reason: a later `beginSend()`,
`beginPing()`, or `beginShutdown()` throws the write failure, and a
later `beginReceive()` throws the read failure.

`closeCode()` and `closeReason()` are the values of the first close
frame received from the peer, as in RFC 6455 section 7.1.5. They are
0 until that is known. A peer close without a status is 1005. The
code passed to a local `shutdown()` is only written to the wire and
never reported. No close frame leaves the code at 1006. A protocol
violation found while reading in `Open` is the exception: the code of
the violation is the close code.

## Session

`WebSocketSession` is the per-stream application object. It is a
`Connectable`. It is not a responder.

The session is a concrete I/O facade. It exposes the same ready
signals as `WebSocket`, with `WebSocketSession&`: `inputReady()`,
`outputReady()`, `pingReady()`, `shutdownReady()`, `peerClosed()`,
`released()`, and `pong()`. The application derives it to hold
domain state, connects
slots in the constructor after its members are initialized, and
starts the first `beginReceive()` there.

The servlet owns every live session. `peerClosed()` notifies the
application that the engine has ended the protocol. After that
signal returns, the session closes. A `peerClosed()` slot need
not call `close()`. A session that connects no `peerClosed()`
slot is still released. `released()` notifies the application
that the bind has ended. A domain object that holds a session
reference drops it there.

`close()` closes the stream. The stream ends the bind, and the
servlet releases the session. That is the local abort: an
`IOError` from a ready slot, the return of `shutdownReady()`, or
the application ending the stream. The servlet moves the session
to a closing list and posts an empty event. The event carries no
session pointer. The handler releases every session on that list.
Destroying the connection closes the stream and releases the
session the same way. The destructor closes a stream that is still
bound and does not release the session again. `close()`
during construction closes the stream. The session is not listed.
`accept()` releases it through `releaseSession()`.

The session does not store the opening request or reply. Both are
valid only for the call that creates the session. `protocol()` is the
single name written on the 101, or empty when none was selected.

The event loop of the upgrade is the loop of the stream. The session
does not take it as a constructor argument. A derived session that
attaches a timer reads it from the stream.

## Service

`WebSocketService` is the factory. It owns the endpoint policy and
counts the sessions it has handed out. A `WebSocketServlet` owns the
live sessions. It must outlive every session and end before the
service. When the servlet ends, it releases its remaining sessions
while the derived service is still fully constructed.

The servlet takes the event loop from the stream of its first
upgrade, which is the loop of the `Server`, and does not own it.
Closed sessions are released on that loop after the closing slot has
returned, through a `System::Yield`. `detach()` releases the sessions
and forgets the loop, and the next upgrade binds the servlet again.
`accept()` throws `std::logic_error` for a stream served by another
loop, and the server declines the upgrade.

`getSession()` creates a session and counts it. `releaseSession()`
destroys it and drops the count. The two must match, including the
allocator. A null return from `getSession()` declines the upgrade
before any bind. `socketCount()` is that count. It is not the size of
the servlet list.

`maxSockets()`, `idleTimeout()`, `pingInterval()`, `pingTimeout()`,
`closeTimeout()`, and `maxMessageSize()` are endpoint policy. They
apply before a session is constructed. No attached
servlet, or a count at the limit, is 503 from the handshake. No
stream is opened.

`Service::onUpgrade()` stays the generic HTTP boundary. The
application does not override it to receive WebSocket streams. It
implements `onHandshake()` to accept or reject the opening request,
and `onGetSession()` to create the session after a finished 101.

A pooled session is released back to the pool from
`onReleaseSession()`, not destroyed. The next upgrade opens a new
frame connection before the pooled object is handed out. One session
object does not serve two streams at once.

### Defaults

The service defaults to 1024 sessions, no idle timeout, a 30000 ms
ping interval, no ping timeout, a 10000 ms close timeout, and a
1 MiB incoming data-message limit. A zero session limit is unlimited.
The session copies these settings before its derived constructor runs.

`setPingInterval(0)` disables automatic keepalive pings. The zero ping
timeout is the safe default for sessions that pause reading. It does
not guarantee detection of dead peers or release of their session
slots. A positive ping timeout is an explicit application policy and
requires a receive loop, even for send-only application traffic.

## Handshake

The handshake stays an HTTP exchange. The handshake responder is not
the session. It reads and writes header fields. It does not own a
second parser for whitespace or lists. That grammar belongs to the
HTTP header.

On the client, `beginConnect()` accepts an empty URL or a path beginning
with `/` without a scheme check. A full URL must use `ws` for a plaintext
`Client` or `wss` for a `Client` configured for TLS, ignoring ASCII
scheme case. A mismatch throws `std::logic_error`; an unsupported scheme
throws `std::invalid_argument`. URI syntax is checked first, so a missing
scheme or another URI syntax error throws `Pt::System::InvalidUri`.
Only the URL path and query are used. Host and port come from the
`Client`, and the URL host is not compared with the client's host.

The request is an upgrade to the protocol `websocket`, so `Upgrade`
names that protocol and `Connection` lists `Upgrade`. The version
field is the token `13`. The key field is one token whose Base64
decoding is exactly sixteen bytes. A quoted string is not a key.
The protocol field is a list of tokens. Names are case-sensitive.
The reply carries the accept digest as one token. HTTP whitespace
around a field is not part of its value.

On the client, headers set before `beginConnect()` are kept.
`endConnect()` accepts only status 101 with `Connection` listing
`Upgrade`, `Upgrade` naming `websocket`, no `Sec-WebSocket-Extensions`,
and `Sec-WebSocket-Accept` equal to the digest of the key this socket
sent. The client offers no extension, so an extension field in the
reply, even an empty one, is a failed handshake. A missing or
different Accept is a failed handshake. No stream is opened. The key
and the masking key come from an unpredictable source.

Any reply with a status other than 101, including a 3xx redirect,
rejects the handshake. `endConnect()` rethrows the stored `HttpError`;
repeated calls report the same error. Rejection neither clears the
reply nor closes the client. `WebSocket::reply()` and `Client::reply()`
retain the status and headers, including `Location`, until the next
request finishes sending. The reply belongs to the client and is not
copied into the socket or the exception. If a timeout or connection
loss prevents a complete reply, the default reply has status 200 and
no headers; this is not a server response. Distinguish rejection
(`HttpError`) from transport failure (`IOError`, including timeout)
by the exception type, not the default status. Neither `WebSocket`
nor `Client` follows redirects: the caller inspects `reply()` and
explicitly connects again.

On the server, a method other than `GET` is 405 with `Allow: GET`,
and a version below HTTP/1.1 is 400. A request that names neither
the `upgrade` token in `Connection` nor a value in `Upgrade` is 426
with `Upgrade: websocket` and `Connection: upgrade`. A request with
only one of the two, or whose `Upgrade` does not list `websocket`,
is 400. A missing or invalid key is 400. A version other
than 13 is 426 with `Sec-WebSocket-Version: 13`. No stream is
opened.

Origin policy is a generic HTTP request check before authorization
and before the handshake responder is created. Pass an
`OriginValidator` pointer in the HTTP mapping's constructor range,
not the WebSocket session owner. Browser-accessible endpoints need
this registration. The validator defaults to same-origin host and
port matching with Origin required. Its allowlist adds accepted
Origins; an empty list does not disable same-origin matching or the
Origin requirement. See
[OriginValidator](../../include/Pt/Http/OriginValidator.h) for the
validation policy. These rejections follow the HTTP reply lifecycle, without
reserving a session place or requiring a connection close. Without
a validator, the WebSocket service performs no Origin check.

`addProtocol()` offers one subprotocol name. Several calls offer
several names, in order. `clearProtocols()` drops them. The names
remain for later `beginConnect()` calls. The selected name, if the
server echoes one, is `protocol()` after the handshake. No echo
means no protocol was agreed. The client, the service, and the
session use one classification of a protocol name. A name that is
not a token is rejected before it is written.

`onHandshake()` runs after those checks and after a place has been
taken from the session limit. It runs on a server thread, is
synchronous, and does not block. The default accepts. A false return
sends the reply the service described and closes the connection. No
stream is opened, and `onGetSession()` does not run. A status below
300 on that reply is sent as 500. A missing servlet or a count at
the limit is still 503 and does not call `onHandshake()`. A null
return from `onGetSession()` still closes the stream after the 101
and carries no HTTP status.

## Timeouts

The handshake is an HTTP exchange, so its I/O bound is the HTTP
timeout. On the client that is `Client::setTimeout()`. On the server
it is `Server::setTimeout()`, and keep-alive between requests. A
finished 101 stops those clocks on the connection.

After the upgrade the socket has four engine clocks. Zero disables
each deadline or the automatic ping interval. The client defaults
idle, ping interval and ping timeout to zero. The service defaults
idle and ping timeout to zero, but its ping interval is 30000 ms.
Both default the close timeout to ten seconds.

`setIdleTimeout()` is inbound silence while the socket is open.
Incoming data, a received ping, and a received pong restart it.
Before shutdown, each successful `beginReceive()` also restarts it.
Sending does not. The client and the service start at zero.

`setPingInterval()` is inbound silence before the engine writes a
ping. Incoming data, a received ping, and a received pong restart
it. Neither sending nor starting a receive restarts the interval.
The engine writes an empty ping while the socket is open, including
when no receive is outstanding. That ping uses the same output as
`beginPing()` and does not emit `pingReady()`. A tick is skipped when
a ping is outstanding or a ping wait is already running.
`beginPing()` throws while that ping is outstanding. With a zero
ping timeout, automatic pings can repeat after previous ping writes
complete, without receives or replies. They establish no failure
deadline.

`setPingTimeout()` bounds an unanswered ping. It starts when
`beginPing()` or the keepalive clock enqueues the frame. Only a
processed pong stops it. An incoming ping does not. The client and
the service start at zero.

Pongs are processed only while input is pumped by an outstanding
receive or a local close handshake. With a positive ping timeout,
the wait keeps running between receives even if the pong is already
in the stream. Before shutdown, each successful `beginReceive()`
renews an already running wait for a full ping-timeout window. It
does not start a new wait or change the ping interval or close
timeout. Renewals can delay detection of a silent peer; a receive
cannot revive a protocol that a timeout has already ended.

`setCloseTimeout()` bounds `beginShutdown()` after a local close is
queued. The client and the service default it to ten seconds.

An idle, ping, or close timeout ends the protocol with close code
1006. The server copies all four clocks from the service onto each
session.

The stream still has `setTimeout()` for a channel that bounds byte
I/O.

## HTTP/2

HTTP/2 uses Extended CONNECT. A successful reply has status 200. The
resulting stream is one multiplexed stream, not the whole connection.
Each Extended CONNECT is a new session. Several sessions of one
connection may run on the same event loop and may share the service.
Per-stream state stays in the session. Shared state stays on the
service or in the domain.

## Out of scope

Permessage-deflate. Subprotocols as a message property. An
application-supplied message pool. Incremental send with a completion
flag. A separate unread-buffer limit. Those can be added later
without changing the message as the public unit.
