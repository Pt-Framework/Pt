/* Copyright (C) 2026 Marc Boris Duerner
   SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
*/

#include <Pt/Http/OriginValidator.h>
#include <Pt/Http/Request.h>
#include <Pt/Http/Reply.h>
#include <stdexcept>

namespace Pt {

namespace Http {

OriginValidator::OriginValidator()
: _required(true)
{
}


OriginValidator::~OriginValidator()
{
}


void OriginValidator::addOrigin(const std::string& origin)
{
    if( origin.empty() )
        throw std::invalid_argument("Origin is empty");

    System::MutexLock lock(_mutex);
    _origins.push_back(origin);
}


void OriginValidator::clearOrigins()
{
    System::MutexLock lock(_mutex);
    _origins.clear();
}


std::vector<std::string> OriginValidator::origins() const
{
    System::MutexLock lock(_mutex);
    return _origins;
}


void OriginValidator::setRequired(bool required)
{
    System::MutexLock lock(_mutex);
    _required = required;
}


bool OriginValidator::isRequired() const
{
    System::MutexLock lock(_mutex);
    return _required;
}


bool OriginValidator::onValidate(const Request& request, Reply& reply)
{
    const MessageHeader& header = request.header();
    const char* origin = 0;
    for(auto it = header.begin(); it != header.end(); ++it)
    {
        if( ! it->matches("Origin") )
            continue;

        if(origin)
        {
            reply.setStatus(Reply::BadRequest, "Bad Request");
            return false;
        }

        origin = it->value();
    }

    if( origin && *origin == '\0' )
    {
        reply.setStatus(Reply::BadRequest, "Bad Request");
        return false;
    }

    System::MutexLock lock(_mutex);
    if( _origins.empty() || (! origin && ! _required) )
        return true;

    for(const std::string& accepted : _origins)
    {
        if( MessageHeader::isMatch(origin, accepted.c_str()) )
            return true;
    }

    reply.setStatus(Reply::Forbidden, "Forbidden");
    return false;
}

} // namespace Http

} // namespace Pt