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

/*
3.1. Common Internet Scheme Syntax


   While the syntax for the rest of the URL may vary depending on the
   particular scheme selected, URL schemes that involve the direct use
   of an IP-based protocol to a specified host on the Internet use a
   common syntax for the scheme-specific data:

        //<user>:<password>@<host>:<port>/<url-path>

   Some or all of the parts "<user>:<password>@", ":<password>",
   ":<port>", and "/<url-path>" may be excluded.  The scheme specific
   data start with a double slash "//" to indicate that it complies with
   the common Internet scheme syntax. The different components obey the
   following rules:

    user
        An optional user name. Some schemes (e.g., ftp) allow the
        specification of a user name.

    password
        An optional password. If present, it follows the user
        name separated from it by a colon.

   The user name (and password), if present, are followed by a
   commercial at-sign "@". Within the user and password field, any ":",
   "@", or "/" must be encoded.

   Note that an empty user name or password is different than no user
   name or password; there is no way to specify a password without
   specifying a user name. E.g., <URL:ftp://@host.com/> has an empty
   user name and no password, <URL:ftp://host.com/> has no user name,
   while <URL:ftp://foo:@host.com/> has a user name of "foo" and an
   empty password.

    host
        The fully qualified domain name of a network host, or its IP
        address as a set of four decimal digit groups separated by
        ".". Fully qualified domain names take the form as described
        in Section 3.5 of RFC 1034 [13] and Section 2.1 of RFC 1123
        [5]: a sequence of domain labels separated by ".", each domain
        label starting and ending with an alphanumerical character and
        possibly also containing "-" characters. The rightmost domain
        label will never start with a digit, though, which
        syntactically distinguishes all domain names from the IP
        addresses.

    port
        The port number to connect to. Most schemes designate
        protocols that have a default port number. Another port number
        may optionally be supplied, in decimal, separated from the
        host by a colon. If the port is omitted, the colon is as well.

    url-path
        The rest of the locator consists of data specific to the
        scheme, and is known as the "url-path". It supplies the
        details of how the specified resource can be accessed. Note
        that the "/" between the host (or port) and the url-path is
        NOT part of the url-path.
*/

#include <Pt/System/Uri.h>
#include <Pt/Utf8Codec.h>
#include <Pt/Convert.h>
#include <stdexcept>
#include <sstream>

namespace {

void throwInvalid(const std::string& uri)
{
    throw Pt::System::InvalidUri(uri);
}


bool isAlpha(char character)
{
    return (character >= 'a' && character <= 'z')
        || (character >= 'A' && character <= 'Z');
}


bool isDigit(char character)
{
    return character >= '0' && character <= '9';
}


bool isHex(char character)
{
    return isDigit(character) || (character >= 'a' && character <= 'f')
                             || (character >= 'A' && character <= 'F');
}


bool isUnreserved(char character)
{
    return isAlpha(character) || isDigit(character)
        || character == '-' || character == '.' || character == '_'
        || character == '~';
}


bool isSubDelimiter(char character)
{
    switch(character)
    {
        case '!':
        case '$':
        case '&':
        case '\'':
        case '(':
        case ')':
        case '*':
        case '+':
        case ',':
        case ';':
        case '=':
            return true;

        default:
            return false;
    }
}


bool isScheme(const std::string& scheme, const char* name)
{
    for(char character : scheme)
    {
        if(character >= 'A' && character <= 'Z')
            character = static_cast<char>(character - 'A' + 'a');

        if(*name == '\0' || character != *name)
            return false;

        ++name;
    }

    return *name == '\0';
}


unsigned short defaultPort(const std::string& scheme)
{
    if( isScheme(scheme, "http") || isScheme(scheme, "ws") )
        return 80;

    if( isScheme(scheme, "https") || isScheme(scheme, "wss") )
        return 443;

    if( isScheme(scheme, "ftp") )
        return 21;

    return 0;
}

} // namespace

namespace Pt {

namespace System {

InvalidUri::InvalidUri(const std::string& uri)
: std::runtime_error("invalid URI")
, _uri(uri)
{
}


Uri::Uri(const std::string& uri)
: _port(0)
, _hasPort(false)
, _ipv6(false)
{
  enum class State
  {
    SchemeStart,
    Scheme,
    FirstSlash,
    SecondSlash,
    AuthorityStart,
    AuthorityEnd,
    UserOrHost,
    PasswordOrPort,
    HostStart,
    Host,
    PortStart,
    Port,
    Ipv6Start,
    Ipv6LeadingColon,
    Ipv6GroupStart,
    Ipv6Group,
    Ipv6Colon,
    Ipv6Compressed,
    Ipv4,
    Ipv6Close,
    Ipv6End,
    Path,
    Query,
    Fragment,
    EscapeFirst,
    EscapeSecond
  };

  State state = State::SchemeStart;
  State authorityState = state;
  State escapedState = state;
  std::string* escapedComponent = 0;
  std::string::const_iterator current = uri.begin();
  const std::string::const_iterator end = uri.end();
  std::string::const_iterator authorityBegin = end;
  std::string::const_iterator componentBegin = end;
  std::string::const_iterator passwordBegin = end;
  std::string::const_iterator groupBegin = end;
  unsigned candidatePort = 0;
  unsigned portDigits = 0;
  bool validPort = true;
  unsigned ipv6Groups = 0;
  unsigned groupDigits = 0;
  unsigned ipv4Octet = 0;
  unsigned ipv4Groups = 0;
  bool decimalGroup = true;
  bool compressed = false;

  while(current != end)
  {
    const char character = *current;
    switch(state)
    {
      case State::SchemeStart:
        if( ! isAlpha(character) )
          throwInvalid(uri);
        state = State::Scheme;
        break;

      case State::Scheme:
        if(character == ':')
        {
          _protocol.assign(uri.begin(), current);
          state = State::FirstSlash;
        }
        else if( ! isAlpha(character) && ! isDigit(character)
             && character != '+' && character != '-' && character != '.' )
        {
          throwInvalid(uri);
        }
        break;

      case State::FirstSlash:
        if(character != '/')
          throwInvalid(uri);
        state = State::SecondSlash;
        break;

      case State::SecondSlash:
        if(character != '/')
          throwInvalid(uri);
        authorityBegin = current + 1;
        componentBegin = authorityBegin;
        state = State::AuthorityStart;
        break;

      case State::AuthorityEnd:
        switch(authorityState)
        {
          case State::UserOrHost:
          case State::Host:
            _host.assign(componentBegin, current);
            break;

          case State::PasswordOrPort:
            if( ! validPort || portDigits == 0 )
              throwInvalid(uri);
            _host.assign(componentBegin, passwordBegin - 1);
            _port = static_cast<unsigned short>(candidatePort);
            _hasPort = true;
            break;

          default:
            break;
        }

        if(_host.empty() && defaultPort(_protocol) != 0)
          throwInvalid(uri);

        if(character == '/')
        {
          state = State::Path;
          if( current != authorityBegin || ! isScheme(_protocol, "file") )
            _path += '/';
        }
        else if(character == '?')
        {
          state = State::Query;
        }
        else
        {
          state = State::Fragment;
        }
        break;

      case State::AuthorityStart:
      case State::HostStart:
        if(character == '[')
        {
          componentBegin = current + 1;
          _ipv6 = true;
          state = State::Ipv6Start;
          break;
        }
        componentBegin = current;
        state = state == State::AuthorityStart ? State::UserOrHost : State::Host;

      case State::UserOrHost:
      case State::Host:
        if(character == '@' && state == State::UserOrHost)
        {
          _user.assign(componentBegin, current);
          componentBegin = current + 1;
          state = State::HostStart;
        }
        else if(character == ':')
        {
          if(state == State::UserOrHost)
          {
            passwordBegin = current + 1;
            state = State::PasswordOrPort;
          }
          else
          {
            _host.assign(componentBegin, current);
            state = State::PortStart;
          }
        }
        else if(character == '/' || character == '?' || character == '#')
        {
          authorityState = state;
          state = State::AuthorityEnd;
          continue;
        }
        else if(character == '%')
        {
          escapedState = state;
          escapedComponent = 0;
          state = State::EscapeFirst;
        }
        else if( ! isUnreserved(character) && ! isSubDelimiter(character) )
        {
          throwInvalid(uri);
        }
        break;

      case State::PasswordOrPort:
        if(character == '@')
        {
          _user.assign(componentBegin, passwordBegin - 1);
          _password.assign(passwordBegin, current);
          componentBegin = current + 1;
          state = State::HostStart;
        }
        else if(character == '/' || character == '?' || character == '#')
        {
          authorityState = state;
          state = State::AuthorityEnd;
          continue;
        }
        else if(character == '%')
        {
          validPort = false;
          escapedState = state;
          escapedComponent = 0;
          state = State::EscapeFirst;
        }
        else if( isDigit(character) )
        {
          if(validPort)
          {
            const unsigned digit = static_cast<unsigned>(character - '0');
            if(candidatePort > (65535u - digit) / 10)
            {
              validPort = false;
            }
            else
            {
              candidatePort = candidatePort * 10 + digit;
              ++portDigits;
            }
          }
        }
        else if( isUnreserved(character) || isSubDelimiter(character)
             || character == ':' )
        {
          validPort = false;
        }
        else
        {
          throwInvalid(uri);
        }
        break;

      case State::PortStart:
        if( ! isDigit(character) )
          throwInvalid(uri);
        _port = static_cast<unsigned short>(character - '0');
        _hasPort = true;
        state = State::Port;
        break;

      case State::Port:
        if( isDigit(character) )
        {
          const unsigned digit = static_cast<unsigned>(character - '0');
          if(_port > (65535u - digit) / 10)
            throwInvalid(uri);
          _port = static_cast<unsigned short>(_port * 10 + digit);
          _hasPort = true;
        }
        else if(character == '/' || character == '?' || character == '#')
        {
          authorityState = state;
          state = State::AuthorityEnd;
          continue;
        }
        else
        {
          throwInvalid(uri);
        }
        break;

      case State::Ipv6Start:
        if(character == ':')
        {
          state = State::Ipv6LeadingColon;
        }
        else if( isHex(character) )
        {
          state = State::Ipv6GroupStart;
          continue;
        }
        else
        {
          throwInvalid(uri);
        }
        break;

      case State::Ipv6LeadingColon:
        if(character != ':')
          throwInvalid(uri);
        compressed = true;
        state = State::Ipv6Compressed;
        break;

      case State::Ipv6GroupStart:
        groupBegin = current;
        groupDigits = 0;
        ipv4Octet = 0;
        decimalGroup = true;
        state = State::Ipv6Group;

      case State::Ipv6Group:
        if( isHex(character) )
        {
          if(++groupDigits > 4)
            throwInvalid(uri);
          if( isDigit(character) )
          {
            ipv4Octet = ipv4Octet * 10 + static_cast<unsigned>(character - '0');
          }
          else
          {
            decimalGroup = false;
          }
        }
        else if(character == ':')
        {
          if(++ipv6Groups > 8)
            throwInvalid(uri);
          state = State::Ipv6Colon;
        }
        else if(character == '.')
        {
          if( ! decimalGroup || groupDigits > 3 || ipv4Octet > 255
            || (groupDigits > 1 && *groupBegin == '0') )
          {
            throwInvalid(uri);
          }
          ipv4Groups = 1;
          ipv4Octet = 0;
          groupDigits = 0;
          groupBegin = current + 1;
          state = State::Ipv4;
        }
        else if(character == ']')
        {
          ++ipv6Groups;
          state = State::Ipv6Close;
          continue;
        }
        else
        {
          throwInvalid(uri);
        }
        break;

      case State::Ipv6Colon:
        if(character == ':' && ! compressed)
        {
          compressed = true;
          state = State::Ipv6Compressed;
        }
        else if( isHex(character) )
        {
          state = State::Ipv6GroupStart;
          continue;
        }
        else
        {
          throwInvalid(uri);
        }
        break;

      case State::Ipv6Compressed:
        if(character == ']')
        {
          state = State::Ipv6Close;
          continue;
        }
        if( ! isHex(character) )
          throwInvalid(uri);
        state = State::Ipv6GroupStart;
        continue;

      case State::Ipv4:
        if( isDigit(character) )
        {
          ipv4Octet = ipv4Octet * 10 + static_cast<unsigned>(character - '0');
          if(++groupDigits > 3 || ipv4Octet > 255
            || (groupDigits > 1 && *groupBegin == '0'))
          {
            throwInvalid(uri);
          }
        }
        else if(character == '.')
        {
          if(groupDigits == 0 || ++ipv4Groups >= 4)
            throwInvalid(uri);
          ipv4Octet = 0;
          groupDigits = 0;
          groupBegin = current + 1;
        }
        else if(character == ']')
        {
          if(ipv4Groups != 3 || groupDigits == 0)
            throwInvalid(uri);
          ipv6Groups += 2;
          state = State::Ipv6Close;
          continue;
        }
        else
        {
          throwInvalid(uri);
        }
        break;

      case State::Ipv6Close:
        if(compressed ? ipv6Groups >= 8 : ipv6Groups != 8)
          throwInvalid(uri);
        _host.assign(componentBegin, current);
        state = State::Ipv6End;
        break;

      case State::Ipv6End:
        if(character == ':')
        {
          state = State::PortStart;
        }
        else if(character == '/' || character == '?' || character == '#')
        {
          authorityState = state;
          state = State::AuthorityEnd;
          continue;
        }
        else
        {
          throwInvalid(uri);
        }
        break;

      case State::Path:
        if(character == '?')
        {
          state = State::Query;
        }
        else if(character == '#')
        {
          state = State::Fragment;
        }
        else if(character == '%')
        {
          escapedState = state;
          escapedComponent = &_path;
          _path += '%';
          state = State::EscapeFirst;
        }
        else if( isUnreserved(character) || isSubDelimiter(character)
             || character == ':' || character == '@' || character == '/' )
        {
          _path += character;
        }
        else
        {
          throwInvalid(uri);
        }
        break;

      case State::Query:
      case State::Fragment:
        if(character == '#' && state == State::Query)
        {
          state = State::Fragment;
        }
        else if(character == '%')
        {
          escapedState = state;
          escapedComponent = state == State::Query ? &_query : &_fragment;
          *escapedComponent += '%';
          state = State::EscapeFirst;
        }
        else if( isUnreserved(character) || isSubDelimiter(character)
             || character == ':' || character == '@' || character == '/'
             || character == '?' )
        {
          std::string& component = state == State::Query ? _query : _fragment;
          component += character;
        }
        else
        {
          throwInvalid(uri);
        }
        break;

      case State::EscapeFirst:
      case State::EscapeSecond:
        if( ! isHex(character) )
          throwInvalid(uri);
        if(escapedComponent)
          *escapedComponent += character;
        state = state == State::EscapeFirst ? State::EscapeSecond : escapedState;
        break;
    }

    ++current;
  }

  switch(state)
  {
    case State::UserOrHost:
    case State::Host:
      _host.assign(componentBegin, end);
      break;

    case State::PasswordOrPort:
      if( ! validPort || portDigits == 0 )
        throwInvalid(uri);
      _host.assign(componentBegin, passwordBegin - 1);
      _port = static_cast<unsigned short>(candidatePort);
      _hasPort = true;
      break;

    case State::AuthorityStart:
    case State::HostStart:
    case State::Port:
    case State::Ipv6End:
    case State::Path:
    case State::Query:
    case State::Fragment:
      break;

    default:
      throwInvalid(uri);
  }

  if(_host.empty() && defaultPort(_protocol) != 0)
    throwInvalid(uri);

  if( ! _hasPort )
    _port = defaultPort(_protocol);
}


void Uri::protocol(const std::string& protocol)
{
    _protocol = protocol;
    if( ! _hasPort )
        _port = defaultPort(protocol);
}


std::string Uri::str() const
{
    std::ostringstream s;
    s << _protocol << "://";
    if (!_user.empty() || !_password.empty())
    {
        s << _user;
        if (!_password.empty())
          s << ':' << _password;
        s << '@';
    }

    if (_ipv6)
        s << '[' << _host << ']';
    else
        s << _host;

    if((_hasPort && _port == 0) || _port != defaultPort(_protocol))
      s << ':' << _port;

    s << _path;

    if (!_query.empty())
       s << '?' << _query;

    if (!_fragment.empty())
        s << '#' << _fragment;

    return s.str();
}


Pt::String Uri::decode(const std::string& s)
{
    std::string utf8;
    std::string token;

    for(std::string::const_iterator it = s.begin(); it != s.end(); ++it)
    {
        char ch = *it;

        if( ch == '%' || ! token.empty() )
          token += ch;
        else
          utf8 += ch;

        if(token.size() < 3)
          continue;

        int n = 0;
        bool ok = true;
        parseInt( ++token.begin(), token.end(), n, HexFormat<char>(), ok );

        if( ! ok )
            throw InvalidUri("invalid encoding");

        utf8 += static_cast<unsigned char>(n);
        token.clear();
  }

  if( token.size() > 0 )
      throw InvalidUri("invalid encoding");

  utf8 += token;

  return Utf8Codec::decode(utf8);
}


std::string Uri::encode(const Pt::String& s)
{
    std::string utf8 = Utf8Codec::encode(s);
    std::string encoded;

    for(std::string::const_iterator it = utf8.begin(); it != utf8.end(); ++it)
    {
        char ch = *it;

        if( isUnreserved(ch) )
        {
            encoded += ch;
            continue;
        }

        encoded += "%";

        unsigned n = static_cast<unsigned char>(ch);
        if(n < 16)
          encoded += '0';
        formatInt( std::back_inserter(encoded), n, HexFormat<char>() );
  }

  return encoded;
}

} // namespace System

} // namespace Pt
