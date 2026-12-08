# HTTP Proxy CONNECT

## Documents

- [Client](http-proxy-connect-client.md)

## Open Tasks

- [proxy-setting](http-proxy-connect-client.md#proxy-setting).
  `Client` takes an optional proxy endpoint and authorization. The
  client endpoint stays the target.

- [connect-tunnel](http-proxy-connect-client.md#connect-tunnel).
  A new connection to a proxy first opens a CONNECT tunnel to the
  target. Only a 2xx reply opens it. TLS and the request follow on
  the tunnel.

- [proxy-failure](http-proxy-connect-client.md#proxy-failure).
  A refused tunnel is an `HttpError` with the proxy status. A lost
  connection is an `IOError`. Either closes the connection.

- [proxy-input](http-proxy-connect-client.md#proxy-input).
  Reject CR, LF and blanks in the target and in the authorization
  before anything is written.

- [proxy-tests](http-proxy-connect-client.md#proxy-tests).
  A byte-forwarding test proxy on `Net::TcpServer` covers HTTP,
  HTTPS and WebSocket through the tunnel, a refused tunnel, a lost
  connection and a reconnect.

## Priority

Setting and tunnel first, since nothing else is observable without
them. Failure handling and input checks with them. The test proxy
before the first user, so the tunnel is never exercised only by
hand.
