/* Copyright (C) 2005-2013 by Dr. Marc Boris Duerner
   SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
*/

#ifndef PT_HTTP_API_SERVERS_H
#define PT_HTTP_API_SERVERS_H

/** @addtogroup Pt-Http-Servers

    @brief Listen, map requests and send replies.

    %Server is the listening HTTP service. It binds a local %Endpoint
    and accepts connections, but it does not implement a resource.
    Incoming requests are mapped by servlets. Each %Servlet combines a
    mapping rule, a %Service, an ordered list of %Validator objects,
    and an optional %Authorizer.
    %addServlet() registers the servlet, and the first servlet that
    maps the request handles it.

    A service is a factory: %onGetResponder() creates a %Responder for
    the request, and %onReleaseResponder() destroys it after the reply
    has been sent or the exchange has failed. %BasicService is that
    factory for a responder type, with an allocator. Use a custom
    %Service when the responder type depends on the request, or when
    responders are pooled.

    A responder handles one exchange, and the server calls it in
    order. %onBeginRequest() runs when the request header is
    available, %onReadRequest() runs for each chunk of the request
    body, %onBeginReply() runs when the request is complete and the
    reply should start, and %onWriteReply() runs when a previous
    %beginSend(false) needs another chunk of the reply body. The
    responder finishes the reply with %Reply::beginSend() and the
    completion flag set to true. It may send that finished reply from
    an earlier callback, in which case remaining callbacks are skipped
    and the rest of the request is ignored.

    A finished reply with status 101 upgrades the connection. The
    server keeps the connection on the serving thread and calls
    %Service::onUpgrade() with the %Stream it owns, the request, and
    the reply. Those two references last until the call returns.
    %onUpgrade() returns a bound %Channel to accept the stream, or
    null to decline it so the server closes the stream. When the
    stream ends or the servlet is removed, the server destroys the
    stream and then calls %Service::onReleaseChannel().
    %Stream::protocol() is the value of the request's Upgrade header.
    %Stream::buffer() is the byte buffer of that channel.

    All server I/O is asynchronous, so the server needs an %EventLoop,
    passed to a constructor or to %setActive(). %listen() binds the
    local endpoint, and a second listen replaces the previous binding.
    %setSecure() restricts the server to HTTPS. %setMaxThreads()
    bounds worker threads, and timeouts together with
    %setMaxRequestSize() bound idle connections and request size.

    %MapUrl maps one exact URL, and %MapAny maps every request. A
    custom servlet implements %onRequest() and returns true when its
    service should run. Several servlets may share one service, so the
    same resource can appear under more than one name.

    Request policies belong to the mapping servlet. Pass a range of
    %Validator pointers when constructing it, optionally with an
    %Authorizer. The servlet copies the pointers without taking
    ownership, keeping the first occurrence of each pointer. Its list
    is fixed after construction, so server threads cannot race with
    list changes. The input range need not outlive construction; keep
    the validators alive while the servlet can use them and until
    their calls finish.

    After mapping, the server checks validators in constructor range order,
    then invokes the authorizer, then creates a responder. A validator
    returns false to stop processing and prepares the HTTP rejection
    reply. No later validator, authorizer or responder runs. The server
    sends the prepared status, header and body; a status below 300 on
    rejection becomes 403 Forbidden. A prepared 3xx reply, including
    its Location header, is preserved. No validators means the normal
    authorization and responder lifecycle is unchanged.

    Validators are synchronous checks on server threads. Their shared
    mutable state must be thread-safe and they must not wait for I/O.
    %OriginValidator is one reusable policy: it compares Origin against
    an allowlist, including for WebSocket opening requests. It is not
    authentication and does not generate CORS headers. Checks that
    need asynchronous work remain the responsibility of an %Authorizer.

    %Authorizer is the server-side access check. It is attached to a
    servlet, not to the server as a whole, and the same authorizer may
    be shared. %BasicAuthorizer implements HTTP Basic authentication
    and asks a derived class whether the credentials are granted.
    Authorization may complete immediately or through an asynchronous
    %Authorization object.

    The example is the listening server and a URL mapping. The service
    is a %BasicService for a responder type that the next sections
    implement, and the loop runs the server.

    @code{.cpp}
    Pt::System::MainLoop loop;
    Pt::Http::Server server(loop, Pt::Net::Endpoint::ip4Any(80));

    HelloService hello;
    Pt::Http::OriginValidator origin;
    origin.addOrigin("https://example.test");
    Pt::Http::Validator* validators[] = {&origin};
    Pt::Http::MapUrl mapHello("/hello", hello, validators, validators + 1);
    server.addServlet(mapHello);

    loop.run();
    @endcode
*/

#endif
