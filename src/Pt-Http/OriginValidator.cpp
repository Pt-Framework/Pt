/* Copyright (C) 2026 Marc Boris Duerner
   SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
*/

#include <Pt/Http/OriginValidator.h>
#include <Pt/Http/Request.h>
#include <Pt/Http/Reply.h>
#include <Pt/System/Uri.h>
#include <stdexcept>
#include <cstring>

namespace {

bool matchesHost(const char* origin, const Pt::Http::MessageHeader& header)
{
    const char* host = 0;
    Pt::Http::MessageHeader::FieldIterator field = header.begin();
    for(; field != header.end(); ++field)
    {
        if( ! field->matches("Host") )
            continue;

        if(host)
            return false;

        host = field->value();
    }

    if( ! host || *host == '\0' )
        return false;

    if( std::strpbrk(origin, "?#@") || std::strpbrk(host, "/?#@") )
        return false;

    try
    {
        const Pt::System::Uri originUri(origin);
        const std::string& scheme = originUri.protocol();
        const bool supported = Pt::Http::MessageHeader::isMatch(scheme.c_str(), "http")
                            || Pt::Http::MessageHeader::isMatch(scheme.c_str(), "https")
                            || Pt::Http::MessageHeader::isMatch(scheme.c_str(), "ws")
                            || Pt::Http::MessageHeader::isMatch(scheme.c_str(), "wss");
        if( ! supported || ! originUri.path().empty() )
            return false;

        const Pt::System::Uri hostUri(scheme + "://" + host);
        return Pt::Http::MessageHeader::isMatch(originUri.host().c_str(), hostUri.host().c_str())
            && originUri.port() == hostUri.port();
    }
    catch(const Pt::System::InvalidUri&)
    {
        return false;
    }
}

} // namespace

namespace Pt {

namespace Http {

OriginValidator::OriginValidator()
: _required(true)
, _sameOrigin(true)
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


void OriginValidator::setSameOrigin(bool enabled)
{
    System::MutexLock lock(_mutex);
    _sameOrigin = enabled;
}


bool OriginValidator::isSameOrigin() const
{
    System::MutexLock lock(_mutex);
    return _sameOrigin;
}


bool OriginValidator::onValidate(const Request& request, Reply& reply)
{
    const char* origin = 0;
    const MessageHeader& header = request.header();

    MessageHeader::FieldIterator field = header.begin();
    for( ; field != header.end(); ++field)
    {
        if( ! field->matches("Origin") )
            continue;

        if(origin)
        {
            reply.setStatus(Reply::BadRequest, "Bad Request");
            return false;
        }

        origin = field->value();
    }

    if( origin && *origin == '\0' )
    {
        reply.setStatus(Reply::BadRequest, "Bad Request");
        return false;
    }

    System::MutexLock lock(_mutex);

    if( ! _sameOrigin && _origins.empty() )
        return true;

    if( ! origin && ! _required )
        return true;

    if(origin)
    {
        for(const std::string& allowed : _origins)
        {
            if( MessageHeader::isMatch(origin, allowed.c_str()) )
                return true;
        }
    }

    const bool sameOrigin = _sameOrigin;
    lock.unlock();

    if( origin && sameOrigin && matchesHost(origin, header) )
        return true;

    reply.setStatus(Reply::Forbidden, "Forbidden");
    return false;
}

} // namespace Http

} // namespace Pt