---
proposal: websocket.md
---

# WebSocket Session

The server session is the application context of one accepted
stream. The client facade is the `WebSocket` the application
constructed. The model is
[WebSocket](../concepts/websocket.md). This file
states the handshake rules the implementation still has to follow,
and the behavior it has today.

## Client handshake {#client-handshake}

`WebSocket::header()` refers directly to `Client::request().header()`.
Headers set there before `beginConnect` stay in the handshake request,
including custom names and repeated fields. There is no separate
header copy. The client must be idle while the application prepares
the handshake. The body is discarded with the existing `discard()`;
`body().clear()` resets the stream error state without clearing the
header. No new request-reset API is needed.

The handshake is an empty HTTP/1.1 GET. Old query parameters and
body-framing fields are reset. The socket controls Connection,
Upgrade, version, key and the protocol offer. Origin stays the
optional second argument: a nonempty argument replaces a prepared
Origin field, otherwise that field stays. `Authorization`, a cookie,
and other application fields are preserved. Host, port, and TLS stay
settings of the client.

`endConnect` accepts only status 101, and only when
`Sec-WebSocket-Accept` is the digest of the key this socket sent. A
missing, empty or different Accept is a failed handshake. HTTP
whitespace around the Accept is ignored; the digest is case-sensitive.
No stream is opened. `connected()` reports completion, and
`endConnect()` reports the stored handshake error.

The client and server share the internal, public-static
`WebSocketChannel::getAcceptKey(const std::string&)`. It uses SHA-1
and Base64 and needs no channel instance or open stream. The expected
Accept is stored for the key actually sent by each client handshake.

## Decline {#decline}

A method other than `GET` is 405 with `Allow: GET`. A request
version below HTTP/1.1 is 400. A request that neither lists the
token `upgrade` in `Connection` nor has a value in `Upgrade` is not
an upgrade attempt. It is 426 with `Upgrade: websocket` and
`Connection: upgrade`, and the server closes the connection after
the reply. A request with only one of the two, or whose `Upgrade`
does not list `websocket`, is 400.

A version other than 13 is 426 with `Sec-WebSocket-Version: 13`. A
missing or invalid `Sec-WebSocket-Key` is 400, and so is a request
that offers none of the accepted subprotocols. The handshake
responder writes those replies and closes the connection for its
declined handshakes. No stream is opened.

Origin policy is an `OriginValidator` on the HTTP mapping servlet,
passed in its constructor's validator range before adding that
servlet to the server. `OriginValidator::addOrigin()` names an accepted
value. A non-empty list compares whole stored values, ignoring ASCII
case. Unmatched values are 403; literal `null` must be listed. A
missing header is 403 by default, or permitted by `setRequired(false)`.
An empty list permits a missing header and disables list matching.
Empty or multiple Origin fields are always 400 with the validator.
The check runs before authorization and responder creation, rather
than among the WebSocket field checks. Its rejection uses the normal
HTTP reply lifecycle and need not close the connection. It takes no
session place and does not call `onHandshake()`. Without a validator,
the WebSocket service does not check Origin.

All of these checks run before the handshake takes a place from the
session limit. Only a handshake that passes them is 503 at the
limit, so an invalid handshake never takes a place.

`onHandshake()` runs after that place is taken. The default accepts
and leaves the reply unchanged. A false return sends the reply the
service described, with a status of 300 or higher, and closes the
connection. A status below 300 is sent as 500 with the reply
cleared. The place stays taken until the responder is released. A
full service does not call `onHandshake()`. The responder discards a
body before it writes the 101. The writer determines
`Content-Length` and `Transfer-Encoding` and does not send a value
set on the reply.

The request is an upgrade to `websocket` only when `Connection`
lists the token `Upgrade` and `Upgrade` lists the token
`websocket`. Both comparisons ignore ASCII case. Optional
whitespace around either token is not part of the token. A
`Connection` value that merely contains those letters is not an
upgrade.

The client, the service, and the session use
`MessageHeader::isToken` for a subprotocol name. An empty name, a
comma, a separator, whitespace, a control, or DEL is rejected
before the name is stored or written. The client offers stored
names in order. `clearProtocols()` drops them. The service list
is the set of accepted names, and the selection is the first client
offer from that set. The session reads the one list
value selected on the 101.

`Sec-WebSocket-Version` lists the token `13`. `Sec-WebSocket-Key`
is one list value whose Base64 decoding is exactly sixteen bytes.
Padding is part of that value. A value that is not valid Base64,
or whose decoding has a different length, is not a key. The accept
digest is one list value. The comparison is case-sensitive.

The header reads these as list values. The WebSocket types do
not trim, split, or lowercase a stored field themselves. The accept
digest remains `WebSocketChannel::getAcceptKey`. It is a protocol
calculation on a key that has already been read, and it needs no
channel instance or open stream.

## Nonce {#nonce}

The handshake key and the masking key come from an unpredictable
source.
