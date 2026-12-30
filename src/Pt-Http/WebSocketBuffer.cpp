/* Copyright (C) 2026 by Marc Boris Duerner
   SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
*/

#include "WebSocketBuffer.h"
#include <cstring>
#include <limits>

namespace Pt {

namespace Http {

WebSocketBuffer::WebSocketBuffer()
: _sb(0)
, _state(OnHeader)
, _masking(true)
, _maxMessageSize(1024 * 1024)
, _importRemaining(0)
, _frameReady(false)
, _messageOpcode(0)
, _failCode(0)
, _messageSize(0)
, _utf8()
{
    setg(0, 0, 0);
}


WebSocketBuffer::WebSocketBuffer(std::streambuf& sb)
: WebSocketBuffer()
{
    _sb = &sb;
}


WebSocketBuffer::~WebSocketBuffer()
{
}


void WebSocketBuffer::attach(std::streambuf& sb)
{
    _sb = &sb;
}


void WebSocketBuffer::reset()
{
    _sb = 0;
    _state = OnHeader;
    _importRemaining = 0;
    _header.clear();
    _frameReady = false;
    _messageOpcode = 0;
    _failCode = 0;
    _messageSize = 0;
    _utf8.reset();
    setg(0, 0, 0);
}


void WebSocketBuffer::reset(std::streambuf& sb)
{
    reset();
    _sb = &sb;
}


void WebSocketBuffer::setMaxMessageSize(std::size_t n)
{
    _maxMessageSize = n;
}


void WebSocketBuffer::setMasking(bool masked)
{
    _masking = masked;
}


const Frame* WebSocketBuffer::import(std::streamsize n)
{
    if(_failCode != 0)
        throw WebSocketError(_failCode);

    if( ! _sb )
        return 0;

    _importRemaining = n > 0
                     ? static_cast<std::size_t>(n)
                     : std::numeric_limits<std::size_t>::max();
    _frameReady = false;

    while( ! _frameReady )
    {
        State state = _state;
        switch(state)
        {
            case OnHeader:
                _state = onHeader();
                break;

            case OnLength:
                _state = onLength();
                break;

            case OnMask:
                _state = onMask();
                break;

            case OnPayload:
                _state = onPayload();
                break;

            case OnDataPayload:
                _state = onDataPayload();
                break;

            case OnControlPayload:
                _state = onControlPayload();
                break;
        }

        if(_state == state)
            break;
    }

    return _frameReady ? &_frame : 0;
}


void WebSocketBuffer::discard()
{
    setg(0, 0, 0);
}


WebSocketBuffer::int_type WebSocketBuffer::underflow()
{
    if(gptr() && gptr() < egptr())
        return traits_type::to_int_type(*gptr());

    return traits_type::eof();
}


std::streamsize WebSocketBuffer::showmanyc()
{
    if(gptr() && egptr() && gptr() < egptr())
        return egptr() - gptr();

    return 0;
}


void WebSocketBuffer::fail(unsigned code)
{
    if(_failCode == 0)
        _failCode = code;

    throw WebSocketError(_failCode);
}


std::size_t WebSocketBuffer::readBytes(char* dst, std::size_t n)
{
    if(n > _importRemaining)
        n = _importRemaining;

    std::streamsize avail = _sb->in_avail();
    if(avail < 0)
    {
        bool started = _state != OnHeader || _header.avail() > 0;
        if(started)
            fail(Frame::ProtocolError);

        return 0;
    }

    if(n > static_cast<std::size_t>(avail))
        n = static_cast<std::size_t>(avail);

    if(n == 0)
        return 0;

    std::streamsize r = _sb->sgetn(dst, static_cast<std::streamsize>(n));
    if(r <= 0)
        fail(Frame::ProtocolError);

    std::size_t got = static_cast<std::size_t>(r);
    _importRemaining -= got;
    return got;
}


void WebSocketBuffer::unmaskPayload(char* p, std::size_t n, std::size_t pos)
{
    if( ! _header.masked() || n == 0)
        return;

    Frame::applyMask(p, p, n, _header.mask(), pos);
}


WebSocketBuffer::State WebSocketBuffer::onHeader()
{
    std::size_t got = readBytes(_header.at(_header.avail()), _header.remaining());
    if(got == 0)
        return OnHeader;

    _header.setAvail(_header.avail() + got);
    if(_header.avail() < _header.size())
        return OnHeader;

    if(_header.rsv() != 0)
        fail(Frame::ProtocolError);

    unsigned opcode = _header.opcode();
    bool control = _header.isControl();

    if(control && ! _header.fin() )
        fail(Frame::ProtocolError);

    if(opcode == Frame::Continuation)
    {
        if(_messageOpcode == 0)
            fail(Frame::ProtocolError);
    }
    else if(opcode == Frame::Text || opcode == Frame::Binary)
    {
        if(_messageOpcode != 0)
            fail(Frame::ProtocolError);
    }
    else if( ! control )
    {
        fail(Frame::ProtocolError);
    }

    if(_header.masked() != _masking)
        fail(Frame::ProtocolError);

    unsigned len7 = _header.len7();
    if(control && len7 > Frame::MaxControlPayload)
        fail(Frame::ProtocolError);

    if(len7 == 126)
    {
        _header.resize(4);
        return OnLength;
    }

    if(len7 == 127)
    {
        _header.resize(10);
        return OnLength;
    }

    if(_header.masked())
    {
        _header.resize(6);
        return OnMask;
    }

    return OnPayload;
}


WebSocketBuffer::State WebSocketBuffer::onLength()
{
    std::size_t got = readBytes(_header.at(_header.avail()), _header.remaining());
    if(got == 0)
        return OnLength;

    _header.setAvail(_header.avail() + got);
    if(_header.avail() < _header.size())
        return OnLength;

    std::size_t payload = 0;
    unsigned err = _header.payloadLength(payload);
    if(err != 0)
        fail(err);

    if(_header.isControl() && payload > Frame::MaxControlPayload)
        fail(Frame::ProtocolError);

    if(_header.masked())
    {
        _header.resize(_header.size() + 4);
        return OnMask;
    }

    return OnPayload;
}


WebSocketBuffer::State WebSocketBuffer::onMask()
{
    std::size_t got = readBytes(_header.at(_header.avail()), _header.remaining());
    if(got == 0)
        return OnMask;

    _header.setAvail(_header.avail() + got);
    if(_header.avail() < _header.size())
        return OnMask;

    return OnPayload;
}


WebSocketBuffer::State WebSocketBuffer::onPayload()
{
    std::size_t payload = 0;
    unsigned err = _header.payloadLength(payload);
    if(err != 0)
        fail(err);

    unsigned opcode = _header.opcode();
    bool control = _header.isControl();

    if(control)
    {
        _frame.setKind(Frame::Control);
        _frame.setOpcode(opcode);
        _frame.setSize(payload);
    }
    else
    {
        if(opcode == Frame::Text || opcode == Frame::Binary)
        {
            _messageOpcode = opcode;
            _messageSize = 0;
            _utf8.reset();
        }

        if(_maxMessageSize != 0 &&
           (payload > _maxMessageSize ||
            _messageSize > _maxMessageSize - payload))
        {
            fail(Frame::MessageTooBig);
        }

        _messageSize += payload;
        _frame.setKind(Frame::Data);
        _frame.setSize(payload);
        _frame.setOpcode(opcode);
        _frame.setFin(_header.fin());
        _frame.setAvail(_buffer, 0);
    }

    if(payload == 0)
    {
        if(control)
            return OnControlPayload;

        _frameReady = true;
        return OnDataPayload;
    }

    return control ? OnControlPayload : OnDataPayload;
}


WebSocketBuffer::State WebSocketBuffer::onDataPayload()
{
    if(_frame.remaining() == 0)
    {
        if(showmanyc() == 0)
        {
            if(_header.fin())
            {
                if(_messageOpcode == Frame::Text && ! _utf8.finish() )
                    fail(Frame::InvalidPayload);

                _messageOpcode = 0;
                _messageSize = 0;
                _utf8.reset();
            }

            _header.clear();
            return OnHeader;
        }
    }
    else
    {
        std::size_t avail = static_cast<std::size_t>(showmanyc());
        if(avail != 0 && gptr() != _buffer)
            std::memmove(_buffer, gptr(), avail);

        setg(_buffer, _buffer, _buffer + avail);

        std::size_t space = BufferSize - avail;
        if(space != 0)
        {
            char* dst = egptr();
            std::size_t got = readBytes(dst, std::min(_frame.remaining(), space));
            if(got != 0)
            {
                unmaskPayload(dst, got, _frame.pos());

                bool text = _messageOpcode == Frame::Text;
                if(text && ! _utf8.advance(dst, got) )
                    fail(Frame::InvalidPayload);

                setg(eback(), gptr(), egptr() + static_cast<std::streamsize>(got));
                _frame.advance(got);
            }
        }
    }

    std::size_t avail = static_cast<std::size_t>(showmanyc());
    _frame.setAvail(gptr(), avail);
    if(avail != 0)
        _frameReady = true;

    return OnDataPayload;
}


WebSocketBuffer::State WebSocketBuffer::onControlPayload()
{
    if(_frame.remaining() != 0)
    {
        std::size_t pos = _frame.pos();
        char* dst = _buffer + pos;
        std::size_t got = readBytes(dst, _frame.remaining());
        if(got == 0)
            return OnControlPayload;
        unmaskPayload(dst, got, pos);

        _frame.advance(got);
        if(_frame.remaining() != 0)
            return OnControlPayload;
    }

    std::size_t size = _frame.size();
    _frame.setFin(true);
    _frame.setAvail(_buffer, size);

    if(_header.opcode() == Frame::Close && size > 0)
    {
        if(size == 1 || ! Frame::isValidCloseCode(_frame.closeCode()))
            fail(Frame::ProtocolError);

        std::size_t reasonLen = _frame.closeReasonSize();
        if(reasonLen != 0 && ! isValidUtf8(_frame.closeReason(), reasonLen))
            fail(Frame::ProtocolError);
    }

    _header.clear();
    _frameReady = true;
    return OnHeader;
}

} // namespace Http

} // namespace Pt
