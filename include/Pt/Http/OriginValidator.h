/* Copyright (C) 2026 Marc Boris Duerner
   SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
*/

#ifndef PT_HTTP_ORIGINVALIDATOR_H
#define PT_HTTP_ORIGINVALIDATOR_H

#include <Pt/Http/Validator.h>
#include <Pt/System/Mutex.h>
#include <string>
#include <vector>

namespace Pt {

namespace Http {

/** @brief Checks the Origin of requests mapped to an HTTP servlet.

    Browsers send Origin to identify the origin that initiated a request,
    normally a scheme, host and optional port. An Origin allowlist can
    restrict cross-origin requests, including WebSocket handshakes. It
    does not authenticate clients: a non-browser client can choose that
    header. This validator does not generate CORS response headers.

    Add accepted values with %addOrigin() and pass the validator's
    pointer in the HTTP mapping servlet's constructor range. The
    servlet does not own it. Keep it alive while registered and until
    its calls have finished. For WebSocket, use the mapping %Servlet,
    not the %WebSocketServlet that owns sessions.

    @code
    Pt::Http::OriginValidator policy;
    policy.addOrigin("https://example.test");
    Pt::Http::Validator* validators[] = {&policy};
    Pt::Http::MapUrl mapping("/resource", service, validators, validators + 1);
    server.addServlet(mapping);
    @endcode

    One empty Origin field or multiple Origin fields are rejected with
    400 Bad Request, even when the allowlist is empty. An empty list
    otherwise accepts every value and a missing header. A non-empty
    list accepts a whole stored value matching any entry, ignoring
    ASCII case. It performs no URI normalization or wildcard matching.
    A value with no match is rejected with 403 Forbidden. The literal
    null is an ordinary value: with a non-empty list it must be listed
    explicitly. It is not a missing header.

    With a non-empty list, a missing Origin is rejected with 403 by
    default. %setRequired(false) allows it without allowing unmatched,
    empty or multiple values. %isRequired() initially returns true.
    An empty list still accepts a missing header regardless of this
    setting. Accepted requests leave the reply unchanged.

    The list and required setting are guarded by one mutex, so they
    may change while server threads validate requests. %origins()
    returns an independent copy. Each validation uses a consistent
    configuration. The checks are synchronous and perform no I/O.

    @ingroup Pt-Http-Servers
*/
class PT_HTTP_API OriginValidator : public Validator
{
    public:
        /** @brief Creates an empty allowlist with required set to true.
        */
        OriginValidator();

        /** @brief Destroys the validator.
        */
        ~OriginValidator() override;

        /** @brief Adds an accepted Origin value.

            Comparison uses the whole value and ignores ASCII case.

            @throw %std::invalid_argument if @a origin is empty.
        */
        void addOrigin(const std::string& origin);

        /** @brief Removes all accepted values, disabling list matching.
        */
        void clearOrigins();

        /** @brief Returns an independent copy of accepted Origin values.
        */
        std::vector<std::string> origins() const;

        /** @brief Sets whether a non-empty list requires an Origin header.

            The default is true. False permits a missing header but
            does not bypass other Origin checks.
        */
        void setRequired(bool required);

        /** @brief Returns whether a non-empty list requires an Origin header.

            The default is true.
        */
        bool isRequired() const;

    protected:
        /** @brief Checks Origin and prepares a 400 or 403 reply on rejection.
        */
        bool onValidate(const Request& request, Reply& reply) override;

    private:
        mutable System::Mutex _mutex;
        std::vector<std::string> _origins;
        bool _required;
};

} // namespace Http

} // namespace Pt

#endif