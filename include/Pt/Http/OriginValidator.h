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
    normally a scheme, host and optional port. By default, this validator
    accepts an Origin matching the request's Host header. The allowlist
    adds accepted Origins to that same-origin rule. Same-origin matching
    is enabled, the allowlist is empty and %isRequired() returns true.
    The validator protects browser requests, including WebSocket handshakes,
    but does not replace authentication: a non-browser client can choose
    the header.
    This validator does not generate CORS response headers.

    Pass the validator's pointer in the HTTP mapping servlet's constructor
    range. The servlet does not own it. Keep it alive while registered and
    until its calls have finished. For WebSocket, use the mapping %Servlet,
    not the %WebSocketServlet that owns sessions.

    @code{.cpp}
    Pt::Http::OriginValidator policy;
    Pt::Http::Validator* validators[] = {&policy};
    Pt::Http::MapUrl mapping("/resource", service, validators, validators + 1);
    server.addServlet(mapping);
    @endcode

    @par Validation policy
    One empty Origin field or multiple Origin fields are always rejected
    with 400 Bad Request, before any policy decisions. The policy is active
    when same-origin matching is enabled or the allowlist is not empty.
    %setSameOrigin(false) with an empty list explicitly permits every
    other Origin value and a missing header, regardless of %isRequired().

    With an active policy, a missing Origin is rejected with 403 Forbidden
    unless %setRequired(false) permits it. A present Origin is accepted
    first by an allowlist match, then by the enabled same-origin rule.
    Otherwise the request is rejected with 403. %addOrigin() adds a whole
    stored value, compared ignoring ASCII case without URI normalization,
    wildcards or substring matching. The literal null and invalid Origin
    URIs cannot match Host, but may be explicitly listed. Neither is a
    missing header. Accepted requests leave the reply unchanged.

    @par Host and port matching
    Same-origin matching compares host and port. The Host header carries
    no scheme, so the Origin scheme is not checked against the actual
    connection. Origin must contain only a scheme and authority, without path,
    query, fragment or user information. The accepted schemes are http,
    https, ws and wss, ignoring ASCII case. Host names and bracketed IPv6
    literals are compared as text ignoring ASCII case, without address
    normalization. Missing, invalid or multiple Host fields cannot match;
    the allowlist may still accept the Origin.

    Origin uses its explicit port, or 80 for http and ws and 443 for https
    and wss. An explicit Host port must equal that effective port, so
    https://example.test matches Host: example.test:443, and
    http://example.test matches Host: example.test:80. Without
    a Host port, the connection scheme is unknown: the default port of the
    Origin scheme is assumed. Thus both http://example.test and
    https://example.test match Host: example.test, but
    https://example.test:8443 does not. This rule is weaker than a
    scheme-sensitive browser origin check. Use HSTS and Secure cookies
    to protect transport security.

    When a reverse proxy rewrites Host, use %addOrigin() to allow the
    public Origin explicitly. X-Forwarded-Host and other proxy headers
    are not consulted.

    The list, same-origin and required settings are guarded by one mutex,
    so they may change while server threads validate requests. %origins()
    returns an independent copy. Each validation uses a consistent policy
    configuration, even if settings change while its checks are running.
    The checks are synchronous and perform no I/O.

    @ingroup Pt-Http-Servers
*/
class PT_HTTP_API OriginValidator : public Validator
{
    public:
        /** @brief Creates a validator with same-origin matching enabled,
            an empty allowlist and required set to true.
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

        /** @brief Sets whether an active policy requires an Origin header.

            The default is true. False permits a missing header but
            does not bypass other Origin checks.
        */
        void setRequired(bool required);

        /** @brief Returns whether an active policy requires an Origin header.

            The default is true.
        */
        bool isRequired() const;

        /** @brief Sets whether an Origin matching Host is accepted.

            The default is true. With false and an empty allowlist, every
            structurally valid Origin and a missing header are accepted.
        */
        void setSameOrigin(bool enabled);

        /** @brief Returns whether an Origin matching Host is accepted.

            The default is true.
        */
        bool isSameOrigin() const;

    protected:
        /** @brief Checks Origin and prepares a 400 or 403 reply on rejection.
        */
        bool onValidate(const Request& request, Reply& reply) override;

    private:
        mutable System::Mutex _mutex;
        std::vector<std::string> _origins;
        bool _required;
        bool _sameOrigin;
};

} // namespace Http

} // namespace Pt

#endif