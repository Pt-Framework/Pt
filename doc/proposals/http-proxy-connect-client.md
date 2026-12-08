---
proposal: http-proxy-connect.md
---

# HTTP Proxy CONNECT Client

`Http::Client` reaches its host through a CONNECT tunnel when a proxy
is set. The tunnel is a raw byte path to the target. It serves HTTP,
HTTPS and WebSocket alike. RFC 6455 section 4.1 asks a WebSocket
client behind a proxy to use CONNECT, for `ws` as well as `wss`.
Ships in `Pt-Http`.

## Baseline

`Client` opens a TCP connection to its host endpoint. There is no
proxy setting and no CONNECT handling. `Connection::sendRequest`
connects the socket and runs the TLS handshake synchronously, then
writes the request. The `Host` header comes from the connection's
endpoint. A client in a network that only allows traffic through a
proxy cannot connect.

## Proxy setting {#proxy-setting}

The client endpoint stays the target. The proxy is a second,
optional endpoint. Without it nothing changes.

```cpp
void setProxy(const Net::Endpoint& proxy,
              const std::string& authorization = std::string());
void clearProxy();
```

`authorization` is the complete value of `Proxy-Authorization`, for
example a Basic credential. It is sent only to the proxy, on the
CONNECT request, and never in a request to the target. It travels in
clear text over a plain connection to the proxy, so the proxy is
trusted with it.

The setting applies to connections opened afterwards. A connected
client closes first, as `setHost()` does. A proxy is not read from the
environment. `HTTPS_PROXY` and `NO_PROXY` are application policy.

The connection keeps the target as its endpoint. The `Host` header,
the TLS peer name and certificate verification refer to the target,
never to the proxy.

Proxies in front of plain HTTP requests (absolute-URI forwarding),
SOCKS, proxy authentication that needs a challenge round (Digest,
NTLM) and a TLS connection to the proxy are out of scope.

## Connect tunnel {#connect-tunnel}

A connection opens in this order: TCP to the proxy, CONNECT, then
TLS if a context is set, then the request. A reconnect, for example
after a keep-alive timeout, repeats all of it. One tunnel serves one
connection.

The CONNECT request is `CONNECT host:port HTTP/1.1` with a `Host`
header of the same value and the optional `Proxy-Authorization`. The
port is always written. Only status 2xx opens the tunnel. A 2xx reply
has no body, so the reply ends at its header.

The reader takes the header and not one byte more. What follows
belongs to the TLS handshake or to the request and stays in the
socket buffer. The tunnel handshake uses the connection timeout.

The exchange is synchronous on the calling thread, like the connect
and the TLS handshake in the same function. A slow proxy blocks the
event loop until that timeout.

## Proxy failure {#proxy-failure}

A status other than 2xx, including 407 and any redirect, is an
`HttpError` whose message carries the status code. The proxy reply is
not stored as `reply()`. A reply that is not valid HTTP is an
`HttpError`. A connection that ends before the header is complete is
an `IOError`.

Either failure closes the connection and leaves the client idle, so a
later send opens a new one. A tunnel is never half open.

## Input checks {#proxy-input}

The target host, the port and `authorization` end up in the CONNECT
request. A CR, an LF or a blank in the host, or a CR or an LF in the
authorization, is rejected with `std::invalid_argument` before
anything is written. This stops a smuggled header or a second request.

Where the target comes from application input, whether a tunnel to
that host and port is allowed is application policy. The client does
not filter targets.

## Tests {#proxy-tests}

`Http::Server` has no CONNECT. A test proxy on `Net::TcpServer` reads
the CONNECT request, answers, and forwards bytes both ways without
interpreting them. It can refuse with a chosen status, close early,
and count the tunnels it opened.

- an HTTP request through the tunnel, with the target in `Host`,
- an HTTPS request through the tunnel, verified against the target,
- a WebSocket handshake and a message through the tunnel,
- `Proxy-Authorization` reaches the proxy and not the target,
- 407 is an `HttpError` carrying the status, and the client can send
  again afterwards,
- a proxy that closes before the reply is an `IOError`,
- a reconnect after the connection closed opens a second tunnel,
- CR, LF and blanks in host and authorization are rejected.
