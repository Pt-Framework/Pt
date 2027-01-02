# WebSocket

A WebSocket is a bidirectional stream of messages after an HTTP
upgrade. The application sends and receives text or binary messages.
Framing, fragmentation, masking, and control frames stay inside the
engine. The HTTP core knows no WebSocket frames.

## Roles and ownership

Two facades expose the same message and readiness model: a client
facade and a server session facade.

On the client, the application owns the facade and the HTTP client
that performs the handshake. After a finished upgrade, the HTTP
client continues to own the transport connection and the upgraded
stream; the WebSocket facade only formats messages on that stream.

On the server, the HTTP server owns the connection, the upgraded
stream, and the live sessions through the mapping servlet (see
[http-upgrade-boundary.md](http-upgrade-boundary.md)). The WebSocket
service acts as the factory and holds endpoint policy, subprotocol
selection, and session allocation. Removing or destroying the mapping
servlet closes and releases all live sessions across the server and
its worker threads before returning, so the mapping servlet must end
before the service while the derived service and its allocator are
still intact. The application derives the session to store per-stream
domain state; shared state stays on the service or in the application
domain.

One accepted stream permits one exclusive bind. The opening HTTP
request and reply are transient to the upgrade boundary and are not
retained by the session.

## Message model and framing boundary

The public unit is a data message, either UTF-8 text or uninterpreted
binary, carrying a streaming body. Wire concepts -- opcodes, FIN
bits, masking keys, and RSV bits -- do not cross the public boundary.

Each facade owns one incoming message and one outgoing message for
the life of the stream, mirroring how HTTP separates request and
reply. Messages may be produced and consumed incrementally in steps
without waiting for an entire message to be buffered and without
exposing how the engine splits or reassembles wire frames.

The engine is the only layer that writes or parses frames:

- On output, it fragments payloads at its frame limit and applies
  client-to-server masking automatically.
- On input, it reassembles continuation frames until message
  completion while preserving the message type established by the
  opening data frame.
- Text messages are validated incrementally as UTF-8 across fragment
  boundaries, even as consumed bytes are discarded.
- Incoming message size limits count the full declared payload of a
  data message, including bytes already discarded, and reject
  oversized messages before buffering their payload.
- Protocol extensions, when supported, are negotiated during the
  handshake and applied by the engine before message payloads become
  visible. Without a negotiated extension, set RSV bits or unsolicited
  extension headers fail the stream or handshake (fail-closed).

Input is pull-driven: the engine reads from the stream only while a
receive or a local close handshake is active. That provides natural
backpressure without a separate unread-buffer limit, and explains why
control-frame processing depends on an active receive loop.

## Full duplex and control plane

Sending and receiving are independent directions, with at most one
outstanding operation per direction. Starting, completing, or failing
one direction with a transport I/O error never cancels the other (see
[io-duplex.md](io-duplex.md)). By contrast, a framing or protocol
violation invalidates the framed stream as a whole.

Ping, pong, and close form a control plane separate from data
messages. Control frames interleaved between data fragments are
handled by the engine without entering the incoming message, emitting
data-ready notifications, or finishing an open data message. Outgoing
control frames are serialized between data fragments so they never
split a wire frame.

Incoming control frames are processed only while input is being
pumped by an active receive or a local close handshake. An endpoint
that relies on keepalive pings, peer-close detection, or idle and
ping timeouts therefore maintains a receive loop even when its
application traffic is send-only.

## Handshake and transport boundaries

The opening handshake remains an ordinary HTTP exchange. Header
parsing uses HTTP header grammar rather than a second parser, and
the handshake is bounded by the HTTP client or server timeout.

Request-level policy that belongs to HTTP -- such as Origin
validation and authorization -- runs in the generic HTTP pipeline
before WebSocket session capacity is reserved or a handshake
responder runs. A rejected handshake opens no stream and leaves the
HTTP reply available for inspection; neither the HTTP client nor the
WebSocket facade follows redirects implicitly.

On the server, handshake checks, policy hooks, session factories, and
upgraded sessions may execute concurrently across server worker
threads when multiple threads are configured. Handshake hooks must
remain non-blocking, and shared policy state, session allocators, and
application state shared across sessions must be thread-safe. All
operations and callbacks of any single session remain serialized on
the event loop of the thread serving its connection.

Once the upgrade completes, HTTP request and keep-alive timeouts stop
for that stream and WebSocket engine clocks take over: inbound idle
silence, periodic keepalive ping interval, unanswered ping deadline,
and close-handshake deadline. Idle and keepalive clocks track peer
(inbound) activity only; local sends never reset them, and starting a
receive refreshes active observation windows without extending close
or keepalive intervals.

## Lifecycle and error reporting

Ending a WebSocket separates three distinct concerns:

1. Initiating a close handshake (sending a close frame and waiting
   for the peer's close reply or deadline).
2. Observing protocol end (peer close, timeout, or EOF when no local
   close handshake is active).
3. Closing and unbinding the underlying stream (cancelling pending
   transfers without emitting ready signals; closing or destroying a
   facade from a ready callback is safe on both client and server,
   with server session destruction deferred to a later turn of the
   stream's event loop).

One protocol-end event has one reporter. An active close handshake
reports handshake completion or failure. Otherwise, in the open
state, an active receive reports read or protocol errors. When
neither operation reports the end, the protocol-end notification
runs.

A protocol violation fails the framed stream immediately, sends the
local close status, and does not wait for a peer close reply. The
reported close status and reason always reflect the peer's close
frame (or the violation / abnormal-closure condition), never the
status passed to a local shutdown.

## HTTP/2 and multiplexed transports

HTTP/2 uses Extended CONNECT for WebSocket upgrades, where a
successful reply produces a single multiplexed stream rather than
taking over the whole connection. HTTP/3 follows the same principle.

Each Extended CONNECT creates its own session. Multiple sessions of
one connection may run concurrently on the same event loop and share
one service. Keeping per-stream state in the session and shared state
in the service or domain keeps the application model unchanged across
HTTP/1.1, HTTP/2, and HTTP/3.

## Out of scope and future extensions

The following capabilities stay outside the core model and can be
added later without changing the message as the public unit:

- `permessage-deflate` and general extension negotiation,
- flow control via a separate unread-buffer limit distinct from the
  message-size limit,
- an application notification for incoming ping frames,
- subprotocols modeled as a per-message property,
- an application-supplied message pool.
