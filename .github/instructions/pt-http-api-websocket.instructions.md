---
description: "HTTP WebSocket"
---

- HTTP module group, messages, clients, servers and WebSocket:
  `include/Pt/Http/Api-Http.h`
- WebSocket group, handshake, frames and message I/O:
  `include/Pt/Http/Api-WebSocket.h`
- Client handshake group:
  `include/Pt/Http/Api-WebSocketClient.h`
- Server session group:
  `include/Pt/Http/Api-WebSocketServer.h`
- Protocol error of a WebSocket stream:
  `include/Pt/Http/WebSocketError.h`
- Payload of one text or binary WebSocket message:
  `include/Pt/Http/WebSocketMessage.h`
- Progress of one WebSocket send or receive step:
  `include/Pt/Http/WebSocketMessage.h`
- Client handshake, messages, keepalive and client-specific defaults:
  `include/Pt/Http/WebSocket.h`
- WebSocket handshake service, browser endpoint security and keepalive settings:
  `include/Pt/Http/WebSocketService.h`
- Protect WebSocket handshakes with Same-Origin matching and Origin allowlists before authorization:
  `include/Pt/Http/OriginValidator.h`
- Pass request validator iterator ranges to the HTTP mapping constructor:
  `include/Pt/Http/Servlet.h`
- Server-side session, receive loop, pong processing and timeout renewal:
  `include/Pt/Http/WebSocketSession.h`
- Endpoint policy and owner of the sessions a WebSocket service creates:
  `include/Pt/Http/WebSocketServlet.h`
- Stream of an upgraded HTTP connection:
  `include/Pt/Http/Stream.h`
