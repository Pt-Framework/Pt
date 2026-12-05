/* Copyright (C) 2026 Marc Boris Duerner
   SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
*/

#ifndef PT_HTTP_SERVLET_HPP
#define PT_HTTP_SERVLET_HPP

#include <Pt/Http/Servlet.h>
#include <stdexcept>

namespace Pt {

namespace Http {

template <typename InputIterator>
Servlet::Servlet(Service& service, InputIterator first, InputIterator last)
: _server(0)
, _service(&service)
, _auth(0)
{
    setValidators(first, last);
}


template <typename InputIterator>
Servlet::Servlet(Service& service, Authorizer& authorizer,
                 InputIterator first, InputIterator last)
: _server(0)
, _service(&service)
, _auth(&authorizer)
{
    setValidators(first, last);
}


template <typename InputIterator>
void Servlet::setValidators(InputIterator first, InputIterator last)
{
    _validators.clear();
    for(; first != last; ++first)
    {
        Validator* validator = *first;
        if( ! validator )
            throw std::invalid_argument("Servlet validator is null");

        auto it = _validators.begin();
        while( it != _validators.end() && *it != validator )
        {
            ++it;
        }

        if(it == _validators.end())
            _validators.push_back(validator);
    }
}


template <typename InputIterator>
MapUrl::MapUrl(const std::string& url, Service& service,
               InputIterator first, InputIterator last)
: Servlet(service, first, last)
, _url(url)
{
}


template <typename InputIterator>
MapUrl::MapUrl(const std::string& url, Service& service, Authorizer& authorizer,
               InputIterator first, InputIterator last)
: Servlet(service, authorizer, first, last)
, _url(url)
{
}


template <typename InputIterator>
MapAny::MapAny(Service& service, InputIterator first, InputIterator last)
: Servlet(service, first, last)
{
}


template <typename InputIterator>
MapAny::MapAny(Service& service, Authorizer& authorizer,
               InputIterator first, InputIterator last)
: Servlet(service, authorizer, first, last)
{
}

} // namespace Http

} // namespace Pt

#endif