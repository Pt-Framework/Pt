/* Copyright (C) 2026 by Marc Boris Duerner
   SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
*/

#include "WebSocketFrame.h"
#include <Pt/Byteorder.h>
#include <cstring>

namespace Pt {

namespace Http {

namespace {

const std::size_t StackChunkSize = 512;

} // namespace

Frame::Frame()
: _opcode(0)
, _fin(false)
, _data(0)
, _size(0)
, _avail(0)
, _pos(0)
, _kind(Data)
{
}


Frame::Header::Header()
: _size(2)
, _avail(0)
{
    std::memset(_bytes, 0, sizeof(_bytes));
}


void Frame::Header::clear()
{
    _size = 2;
    _avail = 0;
}


void Frame::Header::resize(std::size_t n)
{
    _size = n;
}


void Frame::Header::encode(unsigned opcode, bool fin, std::size_t size)
{
    encode(opcode, fin, size, false, 0);
}


void Frame::Header::encode(unsigned opcode, bool fin, std::size_t size,
                           Pt::uint32_t mask)
{
    encode(opcode, fin, size, true, mask);
}


void Frame::Header::encode(unsigned opcode, bool fin, std::size_t size,
                           bool masked, Pt::uint32_t mask)
{
    unsigned char b0 = static_cast<unsigned char>(opcode & 0x0F);
    if(fin)
        b0 = static_cast<unsigned char>(b0 | 0x80);

    _bytes[0] = static_cast<char>(b0);

    unsigned char b1 = masked ? static_cast<unsigned char>(0x80) : 0;
    std::size_t headerLen = 2;

    if(size < 126)
    {
        _bytes[1] = static_cast<char>( b1 | static_cast<unsigned char>(size) );
    }
    else if(size < 65536)
    {
        _bytes[1] = static_cast<char>(b1 | 126);
        Pt::uint16_t len16 = Pt::hostToBe( static_cast<Pt::uint16_t>(size) );
        std::memcpy(_bytes + 2, &len16, 2);
        headerLen = 4;
    }
    else
    {
        _bytes[1] = static_cast<char>(b1 | 127);
        Pt::uint64_t len64 = Pt::hostToBe( static_cast<Pt::uint64_t>(size) );
        std::memcpy(_bytes + 2, &len64, 8);
        headerLen = 10;
    }

    if(masked)
    {
        std::memcpy(_bytes + headerLen, &mask, 4);
        headerLen += 4;
    }

    _size = headerLen;
    _avail = headerLen;
}


bool Frame::Header::fin() const
{
    return (_bytes[0] & 0x80) != 0;
}


unsigned Frame::Header::opcode() const
{
    return static_cast<unsigned char>(_bytes[0]) & 0x0F;
}


bool Frame::Header::isControl() const
{
    return isControl( opcode() );
}


unsigned Frame::Header::rsv() const
{
    return static_cast<unsigned char>(_bytes[0]) & 0x70;
}


bool Frame::Header::masked() const
{
    return (_bytes[1] & 0x80) != 0;
}


unsigned Frame::Header::len7() const
{
    return static_cast<unsigned char>(_bytes[1]) & 0x7F;
}


unsigned Frame::Header::payloadLength(std::size_t& n) const
{
    unsigned len7 = static_cast<unsigned char>(_bytes[1]) & 0x7F;
    if(len7 < 126)
    {
        n = len7;
        return 0;
    }

    if(len7 == 126)
    {
        Pt::uint16_t size = 0;
        std::memcpy(&size, _bytes + 2, 2);
        size = Pt::beToHost(size);
        if(size < 126)
            return 1002;

        n = size;
        return 0;
    }

    Pt::uint64_t size = 0;
    std::memcpy(&size, _bytes + 2, 8);
    size = Pt::beToHost(size);
    if( (size & 0x8000000000000000ull) != 0 || size < 65536 )
        return 1002;

    if(sizeof(std::size_t) < 8 &&
       size > static_cast<Pt::uint64_t>(static_cast<std::size_t>(-1)) )
        return 1009;

    n = static_cast<std::size_t>(size);
    return 0;
}


Pt::uint32_t Frame::Header::mask() const
{
    Pt::uint32_t key = 0;
    if( masked() )
        std::memcpy(&key, _bytes + _size - 4, 4);

    return key;
}


bool Frame::Header::isControl(unsigned opcode)
{
    return opcode == Frame::Close
        || opcode == Frame::Ping
        || opcode == Frame::Pong;
}


unsigned Frame::closeCode() const
{
    if(_size >= 2 && _data)
    {
        Pt::uint16_t be = 0;
        std::memcpy(&be, _data, 2);
        return Pt::beToHost(be);
    }

    return NoStatus;
}


const char* Frame::closeReason() const
{
    return (_size > 2 && _data) ? _data + 2 : 0;
}


std::size_t Frame::closeReasonSize() const
{
    return (_size > 2 && _data) ? _size - 2 : 0;
}


void Frame::write(std::streambuf& sb) const
{
    Header header;
    header.encode(_opcode, _fin, _size);

    const std::size_t headerLen = header.size();

    if(headerLen + _size <= StackChunkSize)
    {
        char out[StackChunkSize];
        std::memcpy(out, header.data(), headerLen);

        if(_size != 0 && _data)
            std::memcpy(out + headerLen, _data, _size);

        sb.sputn(out, static_cast<std::streamsize>(headerLen + _size));
        return;
    }

    sb.sputn(header.data(), static_cast<std::streamsize>(headerLen));

    if(_size != 0 && _data)
        sb.sputn(_data, static_cast<std::streamsize>(_size));
}


void Frame::write(std::streambuf& sb, Pt::uint32_t mask) const
{
    Header header;
    header.encode(_opcode, _fin, _size, mask);

    const std::size_t headerLen = header.size();

    if(headerLen + _size <= StackChunkSize)
    {
        char out[StackChunkSize];
        std::memcpy(out, header.data(), headerLen);

        if(_size != 0 && _data)
            applyMask(out + headerLen, _data, _size, mask, 0);

        sb.sputn(out, static_cast<std::streamsize>(headerLen + _size));
        return;
    }

    sb.sputn(header.data(), static_cast<std::streamsize>(headerLen));

    if(_size == 0 || ! _data)
        return;

    char chunk[StackChunkSize];
    std::size_t pos = 0;
    while(pos < _size)
    {
        std::size_t take = _size - pos;
        if(take > StackChunkSize)
            take = StackChunkSize;

        applyMask(chunk, _data + pos, take, mask, pos);
        sb.sputn(chunk, static_cast<std::streamsize>(take));
        pos += take;
    }
}


bool Frame::isValidCloseCode(unsigned code)
{
    return (code >= 1000 && code <= 1003)
        || (code >= 1007 && code <= 1014)
        || (code >= 3000 && code <= 4999);
}


void Frame::applyMask(char* dst, const char* src, std::size_t n,
                      Pt::uint32_t mask, std::size_t pos)
{
    if(n == 0)
        return;

    char key[4];
    std::memcpy(key, &mask, 4);

    const std::size_t shift = pos & 3;
    char rotated[4];
    rotated[0] = key[shift];
    rotated[1] = key[(shift + 1) & 3];
    rotated[2] = key[(shift + 2) & 3];
    rotated[3] = key[(shift + 3) & 3];

    std::size_t i = 0;
    if(n >= 8)
    {
        char maskBytes[8];
        std::memcpy(maskBytes, rotated, 4);
        std::memcpy(maskBytes + 4, rotated, 4);

        Pt::uint64_t mask64 = 0;
        std::memcpy(&mask64, maskBytes, 8);

        const std::size_t limit = n & ~static_cast<std::size_t>(7);
        for(; i < limit; i += 8)
        {
            Pt::uint64_t word = 0;
            std::memcpy(&word, src + i, 8);
            word ^= mask64;
            std::memcpy(dst + i, &word, 8);
        }
    }

    for(; i < n; ++i)
        dst[i] = static_cast<char>(src[i] ^ rotated[i & 3]);
}

} // namespace Http

} // namespace Pt
