/*
 * Copyright (C) 2012 by Marc Boris Duerner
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

#ifndef Pt_Http_Service_h
#define Pt_Http_Service_h

#include <Pt/Http/Api.h>
#include <Pt/Http/Responder.h>
#include <Pt/Http/Stream.h>
#include <Pt/Http/Channel.h>
#include <Pt/Types.h>
#include <Pt/Allocator.h>
#include <Pt/NonCopyable.h>

namespace Pt {

namespace Http {

class Request;
class Reply;

/** @brief Factory for request responders and upgraded channels.

    %Service is the responder factory in the server model. The server
    does not construct responders itself: when a servlet maps a
    request, the service's %getResponder() calls %onGetResponder(), and
    when the reply has been sent or the exchange has failed,
    %releaseResponder() calls %onReleaseResponder(). The service must
    remain alive while any responder or upgraded channel it created is
    still in use.

    %BasicService is that factory for a single responder type, using
    an allocator that defaults to %new and %delete. Use a custom
    %Service when the responder type depends on the request headers, or
    when responders are pooled.

    A responder upgrades the connection by finishing the reply with
    status 101. The server keeps the TCP connection on the serving
    thread and calls %upgrade(), which delegates to %onUpgrade(), with
    the %Stream it owns, the request that opened the upgrade, and the
    reply that finished it. Those two references are valid until the
    call returns. The responder is released right after %upgrade()
    returns. %onUpgrade() binds a %Channel to the stream and returns
    it; returning null declines the upgrade and the server closes the
    stream. When the upgraded stream ends or the servlet is removed,
    the server destroys the stream before calling %releaseChannel(),
    which delegates to %onReleaseChannel(). %Stream::protocol() is the
    value of the request's Upgrade header. The stream buffer is
    %Stream::buffer(). %beginInput() and %beginOutput() transfer that
    buffer.

    The example is the usual factory: a %BasicService for a responder
    type. The equivalent hand-written service implements
    %onGetResponder() and %onReleaseResponder() in the same way.

    @code{.cpp}
    typedef Pt::Http::BasicService<HelloResponder> HelloService;
    @endcode

    @ingroup Pt-Http-Servers
*/
class PT_HTTP_API Service : private NonCopyable
{
    public:
        /** @brief Default Constructor.
        */
        Service();

        /** @brief Destructor.
        */
        virtual ~Service();

        /** @brief Creates a responder to handle request received by a server.
        */
        Responder* getResponder(const Request&);

        /** @brief Destroys a responder created by a server.
        */
        void releaseResponder(Responder*);

        /** @brief Creates a channel for an upgraded connection.

            Delegates to %onUpgrade(). Returns the bound %Channel, or
            null to decline the upgrade.
        */
        Channel* upgrade(Stream& stream,
                         const Request& request,
                         const Reply& reply);

        /** @brief Destroys an upgraded channel created by %upgrade().

            Ignores a null pointer and otherwise delegates to
            %onReleaseChannel().
        */
        void releaseChannel(Channel* channel);

    protected:
        /** @brief Creates a responder to handle request received by a server.
        */
        virtual Responder* onGetResponder(const Request&) = 0;

        /** @brief Destroys a responder created by a server.
        */
        virtual void onReleaseResponder(Responder*) = 0;

        /** @brief Called when a 101 reply has upgraded a connection.

            Runs on the thread serving the connection with the %Stream
            the server owns. @a request and @a reply are the exchange
            that finished the 101 and remain valid until this call
            returns. The responder is released immediately after this
            call returns. Bind a %Channel to @a stream and return it to
            accept the upgrade, or return null to decline it so the
            server closes the stream.
        */
        virtual Channel* onUpgrade(Stream& stream,
                                   const Request& request,
                                   const Reply& reply);

        /** @brief Destroys a channel previously returned by %onUpgrade().

            Called on the thread serving the connection after the
            server has destroyed the %Stream and detached the channel.
        */
        virtual void onReleaseChannel(Channel* channel);

    private:
        // service specific options need to be set in Service ctor so it can
        // be used concurrently by server threads without locking
        Pt::varint_t _r0;
        Pt::varint_t _r1;
        Pt::varint_t _r2;
};

/** @brief Basic HTTP service implementation.

    @ingroup Pt-Http-Servers
*/
template <typename R, typename Alloc = Allocator>
class BasicService : public Service
{
    public:
        /** @brief Default Constructor.
        */
        BasicService()
        { }

        /** @brief Destructor.
        */
        ~BasicService()
        { }

    protected:
        virtual Responder* onGetResponder(const Request&)
        {
            void* r = _alloc.allocate( sizeof(R) );
            return new(r) R(*this);
        }

        virtual void onReleaseResponder(Responder* r)
        {
            r->~Responder();
            _alloc.deallocate( r, sizeof(R) );
        }

    private:
        Alloc _alloc;
};

} // namespace Http

} // namespace Pt

#endif // Pt_Http_Service_h
