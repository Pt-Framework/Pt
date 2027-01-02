/* Copyright (C) 2005-2013 by Dr. Marc Boris Duerner
   SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
*/

#ifndef PT_HTTP_API_HTTP_H
#define PT_HTTP_API_HTTP_H

/** @defgroup Pt-Http HTTP Clients and Servers

    @brief HTTP messages, clients and servers.

    This module is the portable HTTP layer, so a caller sends and
    receives HTTP messages through the same types on every supported
    platform. The unit of work is a message, which is a header and an
    optional body. A %Request is the message a client sends and a
    server receives, and a %Reply is the message a server sends and a
    client receives. Both are %Message types that share the
    header-and-body model and differ in the start line.

    A %Client is an HTTP user agent that holds one request and one
    reply. There is no separate connect step, because the client opens
    a TCP connection to its %Endpoint when a send needs one. A
    persistent connection is a keep-alive header that the server also
    permits, and pipelining reuses that connection. After a 401 reply,
    %Authenticator prepares the request so it can be sent again.

    A %Server listens on an %Endpoint and does not implement resources
    itself. A %Servlet maps an incoming request to a %Service and may
    attach an %Authorizer. The service is a factory for %Responder
    objects, and each responder handles one request and writes one
    reply.

    HTTP I/O takes part in the System event-loop model. Asynchronous
    work attaches a client or a server with %setActive() so an
    %EventLoop can monitor the connection, but the loop does not own
    the HTTP object: the code that creates it keeps it alive while an
    operation is still waiting on the loop. The same objects also have
    blocking send and receive operations, though asynchronous
    operation is the usual path.

    Endpoints and TCP belong to %Pt::Net. This module names a host and
    a port with %Endpoint and listens or connects through that address.
    HTTPS is the same client and server API after %setSecure() has been
    given a %Pt::Ssl::Context; certificate and handshake details live
    in the SSL module.

    A protocol error that is specific to HTTP is an %HttpError, which
    is an I/O error. A protocol error that is specific to WebSocket
    is a %WebSocketError, which is also an I/O error. A local address
    that is already occupied still throws %AddressInUse from the
    listen that uses it.

    An HTTP connection can be upgraded. After a finished 101 the
    owner keeps the TCP connection and exposes it as a %Stream. The
    server calls %Service::onUpgrade() with that stream, the request,
    and the reply. A client obtains the stream it already owns with
    %Client::upgrade(). %Service::onUpgrade() returns a bound %Channel
    to accept the upgrade, or null to decline it, and the server later
    destroys it through %Service::onReleaseChannel(). WebSocket is the
    framed protocol on that path: a handshake that is still HTTP,
    then messages on the same connection for as long as the stream
    lasts.

    The rest of this chapter is the message model, then the client,
    then the server, then WebSocket.
*/

/** @defgroup Pt-Http-Messages HTTP Messages

    @ingroup Pt-Http
*/

/** @defgroup Pt-Http-Clients HTTP Clients

    @ingroup Pt-Http
*/

/** @defgroup Pt-Http-Servers HTTP Servers

    @ingroup Pt-Http
*/

/** @defgroup Pt-Http-WebSocket WebSocket

    @ingroup Pt-Http
*/

/** @defgroup Pt-Http-WebSocket-Client WebSocket Client

    @ingroup Pt-Http-WebSocket
*/

/** @defgroup Pt-Http-WebSocket-Server WebSocket Server

    @ingroup Pt-Http-WebSocket
*/

#endif
