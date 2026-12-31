/*
 * Copyright (C) 2011 by Marc Boris Duerner
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * As a special exception, you may use this file as part of a free
 * software library without restriction. Specifically, if other files
 * instantiate templates or use macros or inline functions from this
 * file, or you compile this file and link it with other files to
 * produce an executable, this file does not by itself cause the
 * resulting executable to be covered by the GNU General Public
 * License. This exception does not however invalidate any other
 * reasons why the executable file might be covered by the GNU Library
 * General Public License.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 */

#ifndef Pt_Http_Servlet_h
#define Pt_Http_Servlet_h

#include <Pt/Http/Api.h>
#include <Pt/Http/Validator.h>
#include <Pt/NonCopyable.h>
#include <string>
#include <vector>

namespace Pt {

namespace Http {

class Authorizer;
class Request;
class Reply;
class Server;
class Service;

/** @brief Maps requests to a service.

    %Servlet is the mapping rule in the server model. It combines a
    %Service with an optional %Authorizer and decides whether an
    incoming request belongs to that service. The server calls
    %isMapped(), which forwards to %onRequest(), and the first servlet
    that returns true handles the request.

    Construct it with a service, or with a service and an authorizer.
    Several servlets may share one service, so the same resource can
    appear under more than one name, and they may share one authorizer.
    %service() and %authorizer() return those pointers.

    Pass request policies as a range of validator pointers to the
    constructor. The servlet copies the pointers in range order and
    ignores duplicates after their first occurrence. Its validator
    list cannot be changed after construction. The server calls the
    validators in that order, before the authorizer and before a
    responder is created. The first rejection sends the reply prepared
    by that validator and skips the remaining checks. With no validators
    processing is unchanged.

    Validators are not owned by the servlet and must remain alive while
    the servlet can use them. The input range itself need not outlive
    construction. A validator's own mutable state must be safe for
    concurrent calls, including when shared by several servlets.

    %MapUrl maps one exact URL. %MapAny maps every request. A custom
    servlet implements %onRequest() and returns true when its service
    should run. Do not reimplement %MapUrl unless the mapping rule is
    actually different.

    %setShutdown() marks the servlet so it stops taking new work, and
    %isIdle() is true when no exchange is using it. %detach()
    unregisters it from the server that holds it.

    The example is the usual mapping: one URL, one service. The
    optional authorizer is passed as a third argument. The
    %OriginValidator accepts same-origin requests by default; use
    %OriginValidator::addOrigin() only to allow additional Origins.

    @code{.cpp}
    HelloService hello;
    Pt::Http::OriginValidator origin;
    Pt::Http::Validator* validators[] = {&origin};
    Pt::Http::MapUrl mapHello("/hello", hello, validators, validators + 1);
    server.addServlet(mapHello);
    @endcode

    @ingroup Pt-Http-Servers
*/
class PT_HTTP_API Servlet : private NonCopyable
{
    // @internal
    friend class Server;

    public:
        /** @brief Construct with service.
        */
        Servlet(Service& s);

        /** @brief Construct with service and authorizer.
        */
        Servlet(Service& s, Authorizer& a);

        /** @brief Creates a mapping with a range of non-owning validators.

            Copies validator pointers from [@a first, @a last) in order.
            Duplicate pointers are ignored after their first occurrence.

            @throw %std::invalid_argument if the range contains a null pointer.
        */
        template <typename InputIterator>
        Servlet(Service& service, InputIterator first, InputIterator last);

        /** @brief Creates a mapping with an authorizer and validator range.

            Copies validator pointers from [@a first, @a last) in order.
            Duplicate pointers are ignored after their first occurrence.

            @throw %std::invalid_argument if the range contains a null pointer.
        */
        template <typename InputIterator>
        Servlet(Service& service, Authorizer& authorizer,
                InputIterator first, InputIterator last);

        /** @brief Destructor.
        */
        virtual ~Servlet();

        /** @brief Set shutdown flag.
        */
        void setShutdown(bool shutdown = true);

        /** @brief Returns true if not in use.
        */
        bool isIdle();

        /** @brief Detach from server.
        */
        void detach();

        /** @brief Returns true if request is mapped to the service.
        */
        bool isMapped(const Request& request) const
        { return this->onRequest(request); }

        /** @brief Returns the service to map requests to.
        */
        Service* service()
        { return _service; }

        /** @brief Returns the authorizer.
        */
        Authorizer* authorizer()
        { return _auth; }

        /** @brief Returns true if all request validators accept.

            Checks in constructor range order and stops at the first false
            return, leaving @a reply prepared by that validator.
            An empty list returns true. Runs before authorization.
        */
        bool validate(const Request& request, Reply& reply) const;

    protected:
        /** @brief Returns true if the servlet should process the request.
        */
        virtual bool onRequest(const Request& request) const = 0;

    private:
        // @internal
        void registerServer(Server& server);

        // @internal
        void unregisterServer(Server& server);

        template <typename InputIterator>
        void setValidators(InputIterator first, InputIterator last);

    private:
        Server* _server;
        Service* _service;
        Authorizer* _auth;
        std::vector<Validator*> _validators;
};

/** @brief Maps requests to a service by URL.

    @ingroup Pt-Http-Servers
*/
class PT_HTTP_API MapUrl : public Servlet
{
    public:
        /** @brief Construct with url to map to a service.
        */
        MapUrl(const std::string& url, Service& s)
        : Servlet(s)
        , _url(url)
        {}

        /** @brief Construct with url to map to a service.
        */
        MapUrl(const std::string& url, Service& s, Authorizer& a)
        : Servlet(s, a)
        , _url(url)
        {}

        /** @brief Creates a URL mapping with non-owning validators.

            Copies [@a first, @a last), keeping the first occurrence of each pointer.

            @throw %std::invalid_argument if the range contains a null pointer.
        */
        template <typename InputIterator>
        MapUrl(const std::string& url, Service& service,
               InputIterator first, InputIterator last);

        /** @brief Creates a URL mapping with an authorizer and validators.

            Copies [@a first, @a last), keeping the first occurrence of each pointer.

            @throw %std::invalid_argument if the range contains a null pointer.
        */
        template <typename InputIterator>
        MapUrl(const std::string& url, Service& service, Authorizer& authorizer,
               InputIterator first, InputIterator last);

    protected:
        bool onRequest(const Request& request) const;

    private:
        std::string _url;
};

/** @brief Maps any request to a service.

    @ingroup Pt-Http-Servers
*/
class PT_HTTP_API MapAny : public Servlet
{
    public:
        /** @brief Construct with service.
        */
        MapAny(Service& s)
        : Servlet(s)
        {}

        /** @brief Construct with service and authorizer.
        */
        MapAny(Service& s, Authorizer& a)
        : Servlet(s, a)
        {}

        /** @brief Creates a catch-all mapping with non-owning validators.

            Copies [@a first, @a last), keeping the first occurrence of each pointer.

            @throw %std::invalid_argument if the range contains a null pointer.
        */
        template <typename InputIterator>
        MapAny(Service& service, InputIterator first, InputIterator last);

        /** @brief Creates a catch-all mapping with an authorizer and validators.

            Copies [@a first, @a last), keeping the first occurrence of each pointer.

            @throw %std::invalid_argument if the range contains a null pointer.
        */
        template <typename InputIterator>
        MapAny(Service& service, Authorizer& authorizer,
               InputIterator first, InputIterator last);

    protected:
        bool onRequest(const Request& request) const;
};

} // namespace Http

} // namespace Pt

#endif // Pt_Http_Servlet_h

#include <Pt/Http/Servlet.hpp>
