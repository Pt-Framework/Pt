/*
 * Copyright (C) 2010 Tommi Maekitalo
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation; either version 2 of the
 * License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * is provided AS IS, WITHOUT ANY WARRANTY; without even the implied
 * warranty of MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE, and
 * NON-INFRINGEMENT.  See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301 USA
 *
 */

#include "Pt/System/Uri.h"
#include "Pt/Unit/Assertion.h"
#include "Pt/Unit/TestSuite.h"
#include "Pt/Unit/RegisterTest.h"

namespace Pt {

namespace System {

class UriTest : public Pt::Unit::TestSuite
{
    public:
        UriTest()
        : Pt::Unit::TestSuite("Pt::System::UriTest")
        {
            registerMethod("testUri_UPHP", *this, &UriTest::testUri_UPHP);
            registerMethod("testUri_UHP", *this, &UriTest::testUri_UHP);
            registerMethod("testUri_UPH", *this, &UriTest::testUri_UPH);
            registerMethod("testUri_HP", *this, &UriTest::testUri_HP);
            registerMethod("testUri_H", *this, &UriTest::testUri_H);
            registerMethod("testUri_UPH6P", *this, &UriTest::testUri_UPH6P);
            registerMethod("testUri_UH6P", *this, &UriTest::testUri_UH6P);
            registerMethod("testUri_UPH6", *this, &UriTest::testUri_UPH6);
            registerMethod("testUri_H6P", *this, &UriTest::testUri_H6P);
            registerMethod("testUri_H6", *this, &UriTest::testUri_H6);
            registerMethod("testQuery", *this, &UriTest::testQuery);
            registerMethod("testFragment", *this, &UriTest::testFragment);
            registerMethod("testQueryFragment", *this, &UriTest::testQueryFragment);
            registerMethod("testHttpPort", *this, &UriTest::testHttpPort);
            registerMethod("testHttpsPort", *this, &UriTest::testHttpsPort);
            registerMethod("testFtpPort", *this, &UriTest::testFtpPort);
            registerMethod("testFile", *this, &UriTest::testFile);
            registerMethod("testUriStr", *this, &UriTest::testUriStr);
            registerMethod("PortPresence", *this, &UriTest::PortPresence);
            registerMethod("Ports", *this, &UriTest::Ports);
            registerMethod("Defaults", *this, &UriTest::Defaults);
            registerMethod("Ipv6", *this, &UriTest::Ipv6);
            registerMethod("Components", *this, &UriTest::Components);
            registerMethod("InvalidValues", *this, &UriTest::InvalidValues);
            registerMethod("Finish", *this, &UriTest::Finish);
            registerMethod("SetPort", *this, &UriTest::SetPort);
            registerMethod("Encode", *this, &UriTest::Encode);
        }

        void testUri_UPHP()
        {
            Pt::System::Uri uri("http://user:password@host:56/blah.html");

            PT_UNIT_ASSERT_EQUALS(uri.protocol(), "http");
            PT_UNIT_ASSERT_EQUALS(uri.user(), "user");
            PT_UNIT_ASSERT_EQUALS(uri.password(), "password");
            PT_UNIT_ASSERT_EQUALS(uri.host(), "host");
            PT_UNIT_ASSERT_EQUALS(uri.port(), 56);
            PT_UNIT_ASSERT_EQUALS(uri.path(), "/blah.html");
        }

        void testUri_UHP()
        {
            Pt::System::Uri uri("http://user@host:56/blah.html");

            PT_UNIT_ASSERT_EQUALS(uri.protocol(), "http");
            PT_UNIT_ASSERT_EQUALS(uri.user(), "user");
            PT_UNIT_ASSERT_EQUALS(uri.password(), "");
            PT_UNIT_ASSERT_EQUALS(uri.host(), "host");
            PT_UNIT_ASSERT_EQUALS(uri.port(), 56);
            PT_UNIT_ASSERT_EQUALS(uri.path(), "/blah.html");
        }

        void testUri_UPH()
        {
            Pt::System::Uri uri("http://user:password@host/blah.html");

            PT_UNIT_ASSERT_EQUALS(uri.protocol(), "http");
            PT_UNIT_ASSERT_EQUALS(uri.user(), "user");
            PT_UNIT_ASSERT_EQUALS(uri.password(), "password");
            PT_UNIT_ASSERT_EQUALS(uri.host(), "host");
            PT_UNIT_ASSERT_EQUALS(uri.port(), 80);
            PT_UNIT_ASSERT_EQUALS(uri.path(), "/blah.html");
        }

        void testUri_HP()
        {
            Pt::System::Uri uri("http://host:56/blah.html");

            PT_UNIT_ASSERT_EQUALS(uri.protocol(), "http");
            PT_UNIT_ASSERT_EQUALS(uri.user(), "");
            PT_UNIT_ASSERT_EQUALS(uri.password(), "");
            PT_UNIT_ASSERT_EQUALS(uri.host(), "host");
            PT_UNIT_ASSERT_EQUALS(uri.port(), 56);
            PT_UNIT_ASSERT_EQUALS(uri.path(), "/blah.html");
        }

        void testUri_H()
        {
            Pt::System::Uri uri("http://host/blah.html");

            PT_UNIT_ASSERT_EQUALS(uri.protocol(), "http");
            PT_UNIT_ASSERT_EQUALS(uri.user(), "");
            PT_UNIT_ASSERT_EQUALS(uri.password(), "");
            PT_UNIT_ASSERT_EQUALS(uri.host(), "host");
            PT_UNIT_ASSERT_EQUALS(uri.port(), 80);
            PT_UNIT_ASSERT_EQUALS(uri.path(), "/blah.html");
        }

        void testUri_UPH6P()
        {
            Pt::System::Uri uri("http://user:password@[::1]:56/blah.html");

            PT_UNIT_ASSERT_EQUALS(uri.protocol(), "http");
            PT_UNIT_ASSERT_EQUALS(uri.user(), "user");
            PT_UNIT_ASSERT_EQUALS(uri.password(), "password");
            PT_UNIT_ASSERT_EQUALS(uri.host(), "::1");
            PT_UNIT_ASSERT_EQUALS(uri.port(), 56);
            PT_UNIT_ASSERT_EQUALS(uri.path(), "/blah.html");
        }

        void testUri_UH6P()
        {
            Pt::System::Uri uri("http://user@[::1]:56/blah.html");

            PT_UNIT_ASSERT_EQUALS(uri.protocol(), "http");
            PT_UNIT_ASSERT_EQUALS(uri.user(), "user");
            PT_UNIT_ASSERT_EQUALS(uri.password(), "");
            PT_UNIT_ASSERT_EQUALS(uri.host(), "::1");
            PT_UNIT_ASSERT_EQUALS(uri.port(), 56);
            PT_UNIT_ASSERT_EQUALS(uri.path(), "/blah.html");
        }

        void testUri_UPH6()
        {
            Pt::System::Uri uri("http://user:password@[::1]/blah.html");

            PT_UNIT_ASSERT_EQUALS(uri.protocol(), "http");
            PT_UNIT_ASSERT_EQUALS(uri.user(), "user");
            PT_UNIT_ASSERT_EQUALS(uri.password(), "password");
            PT_UNIT_ASSERT_EQUALS(uri.host(), "::1");
            PT_UNIT_ASSERT_EQUALS(uri.port(), 80);
            PT_UNIT_ASSERT_EQUALS(uri.path(), "/blah.html");
        }

        void testUri_H6P()
        {
            Pt::System::Uri uri("http://[::1]:56/blah.html");

            PT_UNIT_ASSERT_EQUALS(uri.protocol(), "http");
            PT_UNIT_ASSERT_EQUALS(uri.user(), "");
            PT_UNIT_ASSERT_EQUALS(uri.password(), "");
            PT_UNIT_ASSERT_EQUALS(uri.host(), "::1");
            PT_UNIT_ASSERT_EQUALS(uri.port(), 56);
            PT_UNIT_ASSERT_EQUALS(uri.path(), "/blah.html");
        }

        void testUri_H6()
        {
            Pt::System::Uri uri("http://[::1]/blah.html");

            PT_UNIT_ASSERT_EQUALS(uri.protocol(), "http");
            PT_UNIT_ASSERT_EQUALS(uri.user(), "");
            PT_UNIT_ASSERT_EQUALS(uri.password(), "");
            PT_UNIT_ASSERT_EQUALS(uri.host(), "::1");
            PT_UNIT_ASSERT_EQUALS(uri.port(), 80);
            PT_UNIT_ASSERT_EQUALS(uri.path(), "/blah.html");
        }

        void testQuery()
        {
            Pt::System::Uri uri("http://host/?abc=1");
            PT_UNIT_ASSERT_EQUALS(uri.query(), "abc=1");
        }

        void testFragment()
        {
            Pt::System::Uri uri("http://host/#foo");
            PT_UNIT_ASSERT_EQUALS(uri.fragment(), "foo");
        }

        void testQueryFragment()
        {
            Pt::System::Uri uri("http://host/?abc=1#foo");
            PT_UNIT_ASSERT_EQUALS(uri.query(), "abc=1");
            PT_UNIT_ASSERT_EQUALS(uri.fragment(), "foo");
        }

        void testHttpPort()
        {
            Pt::System::Uri uri("http://host/");
            PT_UNIT_ASSERT_EQUALS(uri.port(), 80);
        }

        void testHttpsPort()
        {
            Pt::System::Uri uri("https://host/");
            PT_UNIT_ASSERT_EQUALS(uri.port(), 443);
        }

        void testFtpPort()
        {
            Pt::System::Uri uri("ftp://host/");
            PT_UNIT_ASSERT_EQUALS(uri.port(), 21);
        }

        void testFile()
        {
            Pt::System::Uri uri("file:///hallo.txt");
            PT_UNIT_ASSERT_EQUALS(uri.path(), "hallo.txt");
        }

        void testUriStr()
        {
            Pt::System::Uri uri("http://user:password@host:80/blah.html");
            PT_UNIT_ASSERT_EQUALS(uri.str(), "http://user:password@host/blah.html");
        }

        void PortPresence()
        {
            Uri empty;
            PT_UNIT_ASSERT( ! empty.hasPort() );
            Uri implicit("https://host");
            Uri standard("https://host:443");
            Uri zero("https://host:0");
            PT_UNIT_ASSERT( ! implicit.hasPort() );
            PT_UNIT_ASSERT(standard.hasPort());
            PT_UNIT_ASSERT_EQUALS(implicit.port(), standard.port());
            PT_UNIT_ASSERT(zero.hasPort());
            PT_UNIT_ASSERT_EQUALS(zero.port(), 0);
            PT_UNIT_ASSERT_EQUALS(zero.str(), "https://host:0");
            Uri copy = standard;
            PT_UNIT_ASSERT(copy.hasPort());
            PT_UNIT_ASSERT_EQUALS(copy.port(), 443);
        }

        void Ports()
        {
            Uri maximum("http://host:65535");
            PT_UNIT_ASSERT_EQUALS(maximum.port(), 65535);
            Uri padded("http://host:00080");
            PT_UNIT_ASSERT_EQUALS(padded.port(), 80);
            const char* invalid[] = {"", "+80", "-1", "80x", "65536", "65979",
                                     "999999999999999999999999999999"};
            for(const char* port : invalid)
            {
                const std::string value = std::string("https://host:") + port;
                PT_UNIT_ASSERT_THROW(Uri parsed(value), InvalidUri);
            }
        }

        void Defaults()
        {
            const char* schemes[] = {"http", "HTTP", "ws", "Ws", "https", "HTTPS",
                                     "wss", "WSS", "ftp", "FTP", "custom+1.0"};
            const unsigned ports[] = {80, 80, 80, 80, 443, 443, 443, 443, 21, 21, 0};
            for(std::size_t index = 0; index < sizeof(ports) / sizeof(ports[0]); ++index)
            {
                const std::string value = std::string(schemes[index]) + "://host";
                Uri parsed(value);
                PT_UNIT_ASSERT_EQUALS(parsed.protocol(), schemes[index]);
                PT_UNIT_ASSERT_EQUALS(parsed.port(), ports[index]);
                PT_UNIT_ASSERT( ! parsed.hasPort() );
                PT_UNIT_ASSERT_EQUALS(parsed.str(), value);
            }
        }

        void Ipv6()
        {
            const char* valid[] = {"::1", "::", "2001:DB8::1", "1:2:3:4:5:6:7:8",
                                   "::ffff:192.0.2.1", "1:2:3:4:5:6:192.0.2.1"};
            for(const char* host : valid)
            {
                const std::string value = std::string("http://[") + host + "]";
                Uri parsed(value);
                PT_UNIT_ASSERT_EQUALS(parsed.host(), host);
                PT_UNIT_ASSERT_EQUALS(parsed.port(), 80);
                PT_UNIT_ASSERT_EQUALS(parsed.str(), value);
                Uri withPort(value + ":8080/path?query#fragment");
                PT_UNIT_ASSERT_EQUALS(withPort.port(), 8080);
                PT_UNIT_ASSERT(withPort.hasPort());
                PT_UNIT_ASSERT_EQUALS(withPort.path(), "/path");
                PT_UNIT_ASSERT_EQUALS(withPort.query(), "query");
                PT_UNIT_ASSERT_EQUALS(withPort.fragment(), "fragment");
            }
            const char* invalid[] = {"", "1", ":1", "1:", "1:2:3", ":::1",
                                     "1::2::3", "12345::", "gggg::1",
                                     "1:2:3:4:5:6:7:8:9", "1:2:3:4:5:6:7::8",
                                     "::ffff:256.0.0.1", "::ffff:01.0.0.1", "::1%eth0"};
            for(const char* host : invalid)
            {
                const std::string value = std::string("http://[") + host + "]";
                PT_UNIT_ASSERT_THROW(Uri parsed(value), InvalidUri);
            }
        }

        void Components()
        {
            const char* authorities[] = {"host", "host:80", "[::1]", "[::1]:80"};
            for(const char* authority : authorities)
            {
                const std::string value = std::string("http://") + authority;
                Uri query(value + "?abc=1#foo");
                PT_UNIT_ASSERT_EQUALS(query.query(), "abc=1");
                PT_UNIT_ASSERT_EQUALS(query.fragment(), "foo");
                PT_UNIT_ASSERT(query.path().empty());
                Uri fragment(value + "#foo?bar");
                PT_UNIT_ASSERT_EQUALS(fragment.fragment(), "foo?bar");
                PT_UNIT_ASSERT(fragment.query().empty());
                Uri empty(value + "?#");
                PT_UNIT_ASSERT(empty.query().empty());
                PT_UNIT_ASSERT(empty.fragment().empty());
            }
            Uri credentials("http://user:65979:password@host/path%20name?q=%2F#%40");
            PT_UNIT_ASSERT_EQUALS(credentials.user(), "user");
            PT_UNIT_ASSERT_EQUALS(credentials.password(), "65979:password");
            PT_UNIT_ASSERT_EQUALS(credentials.port(), 80);
            PT_UNIT_ASSERT( ! credentials.hasPort() );
            PT_UNIT_ASSERT_EQUALS(credentials.path(), "/path%20name");
            PT_UNIT_ASSERT_EQUALS(credentials.query(), "q=%2F");
            Uri escaped("http://host%2Fname");
            PT_UNIT_ASSERT_EQUALS(escaped.host(), "host%2Fname");
            Uri emptyUser("ftp://@host");
            PT_UNIT_ASSERT_EQUALS(emptyUser.host(), "host");
            Uri file("file:///hallo.txt?size=100");
            PT_UNIT_ASSERT_EQUALS(file.path(), "hallo.txt");
            PT_UNIT_ASSERT_EQUALS(file.query(), "size=100");
        }

        void InvalidValues()
        {
            const char* invalid[] = {"", "http", "http:/host", "1http://host", " http://host",
                                     "http://host ", "http:///path", "https://", "ws://:80",
                                     "http://user@@host", "http://[::1", "http://::1",
                                     "http://[::1]extra", "http://host/path\\name",
                                     "http://host/%", "http://host/%0", "http://host/%GG",
                                     "http://host#one#two", "http://host/path\t"};
            for(const char* value : invalid)
            {
                const std::string text(value);
                PT_UNIT_ASSERT_THROW(Uri parsed(text), InvalidUri);
            }
            std::string embedded("http://host/path");
            embedded += '\0';
            PT_UNIT_ASSERT_THROW(Uri parsed(embedded), InvalidUri);
            embedded.back() = static_cast<char>(0x80);
            PT_UNIT_ASSERT_THROW(Uri parsed(embedded), InvalidUri);
        }

        void Finish()
        {
            const char* valid[] = {"http://host", "http://host:80", "http://user@host",
                                  "http://user@host:80", "http://[::1]",
                                  "http://[::1]:80", "http://host/", "http://host?",
                                  "http://host#", "http://host%41", "http://host/%41"};
            for(const char* value : valid)
            {
                Uri parsed(value);
                PT_UNIT_ASSERT( ! parsed.host().empty() );
                PT_UNIT_ASSERT_EQUALS(parsed.port(), 80);
            }

            Uri file("file://");
            PT_UNIT_ASSERT(file.host().empty());
            PT_UNIT_ASSERT(file.path().empty());

            const char* invalid[] = {"", "h", "http:", "http:/", "http://",
                                    "http://user@", "http://host:", "http://user@host:",
                                    "http://[", "http://[:", "http://[::",
                                    "http://[::1", "http://[1:", "http://[::1]:",
                                    "http://[::ffff:192.0.2.", "http://host%",
                                    "http://host%4", "http://host/%", "http://host/%4",
                                    "http://host?%", "http://host?%4", "http://host#%",
                                    "http://host#%4"};
            for(const char* value : invalid)
            {
                PT_UNIT_ASSERT_THROW(Uri parsed(value), InvalidUri);
            }
        }

        void SetPort()
        {
            Uri parsed("http://host");
            parsed.protocol("HTTPS");
            PT_UNIT_ASSERT_EQUALS(parsed.port(), 443);
            PT_UNIT_ASSERT( ! parsed.hasPort() );
            parsed.port(0);
            PT_UNIT_ASSERT(parsed.hasPort());
            parsed.protocol("http");
            PT_UNIT_ASSERT_EQUALS(parsed.port(), 0);
            PT_UNIT_ASSERT_EQUALS(parsed.str(), "http://host:0");
            parsed.port(443);
            parsed.protocol("WSS");
            PT_UNIT_ASSERT_EQUALS(parsed.port(), 443);
            PT_UNIT_ASSERT_EQUALS(parsed.str(), "WSS://host");
        }

        void Encode()
        {
            Pt::String text;
            text += Pt::Char(1);
            PT_UNIT_ASSERT_EQUALS(Uri::encode(text), "%01");
            PT_UNIT_ASSERT_EQUALS(Uri::decode(Uri::encode(text)), text);
            Uri parsed(std::string("http://host/") + Uri::encode(text));
            PT_UNIT_ASSERT_EQUALS(parsed.path(), "/%01");
        }

};

Pt::Unit::RegisterTest<UriTest> register_UriTest;

} // namespace System

} // namespace Pt
