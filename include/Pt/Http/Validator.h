/* Copyright (C) 2026 Marc Boris Duerner
   SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
*/

#ifndef PT_HTTP_VALIDATOR_H
#define PT_HTTP_VALIDATOR_H

#include <Pt/Http/Api.h>

namespace Pt {

namespace Http {

class Request;
class Reply;

/** @brief Synchronous request policy for an HTTP servlet.

    A %Validator checks a request before the servlet's %Authorizer
    starts and before its service creates a responder. Pass its pointer
    in the validator range when constructing the %Servlet. The servlet
    copies the pointers and its list is fixed after construction. It
    does not own the validators; keep them alive while a servlet can
    use them and until all calls have finished. Several servlets may
    share a validator.

    Implement %onValidate() and return true to continue processing.
    Return false to reject the request, preparing the reply's status,
    reason and any header or body to send. The server sends that reply
    without invoking an authorizer or creating a responder. A rejection
    with a status below 300 is sent as 403 Forbidden, retaining the
    prepared header and body. Redirect statuses are preserved, so a
    validator can prepare a 3xx reply with Location instead of passing
    the request to the service. Do not start sending the reply yourself.

    Validation runs synchronously on server threads. It must not wait
    for I/O or asynchronous work; use an %Authorizer for those checks.
    Protect any shared mutable state against concurrent calls. The
    request header is available, but the body may not yet be complete.
    The request and reply references are valid only for the call.

    Report normal policy rejection by returning false. If validation
    needs an exception, throw only %HttpError. The server routes it to
    HTTP-error handling instead of sending the reply prepared here.
    Other exception types are outside this contract; unhandled
    exceptions propagate out of the server's request callback.

    @ingroup Pt-Http-Servers
*/
class PT_HTTP_API Validator
{
    public:
        /** @brief Destroys the validator.
        */
        virtual ~Validator();

        /** @brief Returns true if @a request is accepted.

            A false return leaves @a reply prepared for rejection.

            @throw %HttpError for an exceptional validation failure.
        */
        bool validate(const Request& request, Reply& reply)
        { return this->onValidate(request, reply); }

    protected:
        /** @brief Checks @a request and prepares @a reply on rejection.

            Return false for normal rejection. Throw only %HttpError
            if an exception is needed.
        */
        virtual bool onValidate(const Request& request, Reply& reply) = 0;
};

} // namespace Http

} // namespace Pt

#endif