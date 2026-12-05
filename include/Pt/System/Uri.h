/*
 * Copyright (C) 2010 Tommi Maekitalo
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

#ifndef Pt_System_Uri_h
#define Pt_System_Uri_h

#include <Pt/System/Api.h>
#include <Pt/String.h>
#include <string>
#include <stdexcept>

namespace Pt {

namespace System {

/** @internal @brief Reports an invalid hierarchical URI.
*/
class PT_SYSTEM_API InvalidUri : public std::runtime_error
{
    public:
        /** @brief Creates an error for @a uri.
        */
        InvalidUri(const std::string& uri);

        /** @brief Destroys the error.
        */
        ~InvalidUri() throw()
        {}

        /** @brief Returns the invalid URI.
        */
        const std::string uri() const
        { return _uri; }

    private:
        std::string _uri;
};

/** @internal @brief Parses and stores a hierarchical URI.

    A hierarchical URI contains a scheme followed by ://, an authority,
    an optional path, query and fragment. The authority contains optional
    user information, a host and an optional decimal port. IPv6 hosts use
    brackets in the URI; %host() returns the literal without brackets.
    Relative references and opaque URIs are not supported.

    Parsing validates ASCII component syntax and percent escapes without
    decoding or normalizing them. Raw whitespace, control characters and
    non-ASCII bytes are invalid. Use %encode() to encode text and %decode()
    to decode an encoded component. Setters store components directly;
    they do not perform the constructor's syntax validation.

    %port() returns the effective port. Missing ports default to 80 for
    http and ws, 443 for https and wss, and 21 for ftp, ignoring ASCII
    scheme case. Other schemes default to zero. %hasPort() distinguishes
    an explicit port, including zero or a standard port, from a default.
    Network schemes require a host; file URIs may have an empty authority.
    For an empty file authority, the first path slash is not stored, as
    in file:///name, whose path is name.

    %str() is not a lossless copy of the input. It omits known standard
    ports and empty user information, queries and fragments, but retains
    an explicit zero port. Scheme and host case are preserved. URI syntax
    alone does not enforce an application's origin or access policy.
*/
class PT_SYSTEM_API Uri
{
    public:
        /** @brief Creates an empty URI without an explicit port.
        */
        Uri()
        : _port(0)
        , _hasPort(false)
        , _ipv6(false)
        { }

        /** @brief Parses @a str as a hierarchical URI.

            @throw %InvalidUri if the syntax or port is invalid.
        */
        Uri(const std::string& str);

        /** @brief Sets the scheme and updates a non-explicit default port.
        */
        void protocol(const std::string& protocol);

        /** @brief Returns the scheme.
        */
        const std::string& protocol() const
        { return _protocol; }

        /** @brief Sets the encoded user name.
        */
        void user(const std::string& user)
        { _user = user; }

        /** @brief Returns the encoded user name.
        */
        const std::string& user() const
        { return _user; }

        /** @brief Sets the encoded password.
        */
        void password(const std::string& password)
        { _password = password; }

        /** @brief Returns the encoded password.
        */
        const std::string& password() const
        { return _password; }

        /** @brief Sets the host text.
        */
        void host(const std::string& host)
        { _host = host; }

        /** @brief Returns the host without IPv6 brackets.
        */
        const std::string& host() const
        { return _host; }

        /** @brief Sets an explicit port, including zero.
        */
        void port(unsigned short int p)
        { _port = p; _hasPort = true; }

        /** @brief Returns the explicit or scheme-default port.
        */
        unsigned short int port() const
        { return _port; }

        /** @brief Returns whether a port was explicitly specified.
        */
        bool hasPort() const
        { return _hasPort; }

        /** @brief Sets the encoded path.
        */
        void path(const std::string& path)
        { _path = path; }

        /** @brief Returns the encoded path.
        */
        const std::string& path() const
        { return _path; }

        /** @brief Sets the encoded query without its question mark.
        */
        void query(const std::string& query)
        { _query = query; }

        /** @brief Returns the encoded query without its question mark.
        */
        const std::string& query() const
        { return _query; }

        /** @brief Sets the encoded fragment without its number sign.
        */
        void fragment(const std::string& fragment)
        { _fragment = fragment; }

        /** @brief Returns the encoded fragment without its number sign.
        */
        const std::string& fragment() const
        { return _fragment; }

        /** @brief Returns a URI representation with standard ports omitted.
        */
        std::string str() const;

    public:
      /** @brief Decodes percent-encoded UTF-8 text.
      */
      static Pt::String decode(const std::string& s);

      /** @brief Encodes text as percent-encoded UTF-8.
      */
      static std::string encode(const Pt::String& s);

    private:
        std::string _protocol;
        std::string _user;
        std::string _password;
        std::string _host;
        unsigned short int _port;
        bool _hasPort;
        bool _ipv6;
        std::string _path;
        std::string _query;
        std::string _fragment;
};

} // namespace System

} // namespace Pt

#endif // Pt_System_Uri_h
