/* Copyright (C) 2026 by Marc Boris Duerner
   SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
*/

#ifndef PT_HTTP_API_WEBSOCKETCLIENT_H
#define PT_HTTP_API_WEBSOCKETCLIENT_H

/** @addtogroup Pt-Http-WebSocket-Client

    @brief Handshake through an HTTP client and send messages on the
    upgraded stream.

    A client WebSocket combines the HTTP opening handshake with the
    bidirectional message surface described in @ref Pt-Http-Page-WebSocket.
    Host, port, event loop, handshake timeout, and TLS remain settings
    of the %Client user agent. %WebSocket stores a non-owning reference
    to that %Client, so the client must outlive the socket, including
    while a handshake is pending on the loop.

    After a finished 101 reply, the %Client keeps ownership of the TCP
    connection and upgraded %Stream while %WebSocket masks and frames
    messages on that stream. Closing the socket releases the stream
    without taking ownership of the client, allowing a later handshake
    on the same socket.
*/

#endif
