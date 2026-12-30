/* Copyright (C) 2026 by Marc Boris Duerner
   SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
*/

#ifndef PT_HTTP_WEBSOCKETBUFFER_H
#define PT_HTTP_WEBSOCKETBUFFER_H

#include "WebSocketFrame.h"
#include <Pt/Http/Api.h>
#include <Pt/Http/WebSocketError.h>
#include <Pt/Types.h>
#include <Pt/Utf8.h>
#include <streambuf>
#include <cstddef>

namespace Pt {

namespace Http {

/** @internal Pull parser for WebSocket frames.

    A data result exposes the current frame's payload through the get area. A
    control result is returned only after its complete payload is buffered.
*/
class PT_HTTP_API WebSocketBuffer : public std::streambuf
{
    public:
        WebSocketBuffer();

        explicit WebSocketBuffer(std::streambuf& sb);

        ~WebSocketBuffer();

        WebSocketBuffer(const WebSocketBuffer&) = delete;

        WebSocketBuffer& operator=(const WebSocketBuffer&) = delete;

        void attach(std::streambuf& sb);

        void reset();

        void reset(std::streambuf& sb);

        void setMaxMessageSize(std::size_t n);

        void setMasking(bool masked);

        const Frame* import(std::streamsize n = 0);

        void discard();

    protected:
        virtual int_type underflow();

        virtual std::streamsize showmanyc();

    private:
        enum State
        {
            OnHeader,
            OnLength,
            OnMask,
            OnPayload,
            OnDataPayload,
            OnControlPayload
        };

        State onHeader();

        State onLength();

        State onMask();

        State onPayload();

        State onDataPayload();

        State onControlPayload();

    private:
        void fail(unsigned code);

        std::size_t readBytes(char* dst, std::size_t n);

        void unmaskPayload(char* p, std::size_t n, std::size_t pos);

    private:
        static const std::size_t BufferSize = 4096;

        std::streambuf* _sb;
        State           _state;
        bool            _masking;
        std::size_t     _maxMessageSize;
        std::size_t     _importRemaining;

        Frame           _frame;
        Frame::Header   _header;
        char            _buffer[BufferSize];
        bool            _frameReady;

        unsigned        _messageOpcode;
        unsigned        _failCode;
        std::size_t     _messageSize;

        Utf8Validator   _utf8;
};

} // namespace

} // namespace

#endif
