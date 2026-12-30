/* Copyright (C) 2026 by Marc Boris Duerner
   SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
*/

#ifndef PT_HTTP_WEBSOCKETFRAME_H
#define PT_HTTP_WEBSOCKETFRAME_H

#include <Pt/Http/Api.h>
#include <Pt/Types.h>
#include <streambuf>
#include <cstddef>

namespace Pt {

namespace Http {

/** @internal WebSocket wire frame representation and serialization.
*/
class PT_HTTP_API Frame
{
    public:
        enum Opcode
        {
            Continuation = 0x00,
            Text         = 0x01,
            Binary       = 0x02,
            Close        = 0x08,
            Ping         = 0x09,
            Pong         = 0x0A
        };

        enum CloseCode
        {
            Normal         = 1000,
            ProtocolError  = 1002,
            NoStatus       = 1005,
            Abnormal       = 1006,
            InvalidPayload = 1007,
            MessageTooBig  = 1009,
            TlsHandshake   = 1015
        };

        static const std::size_t MaxControlPayload = 125;

        class PT_HTTP_API Header
        {
            public:
                Header();

                void clear();

                void resize(std::size_t n);

                void encode(unsigned opcode, bool fin, std::size_t size);

                void encode(unsigned opcode, bool fin, std::size_t size,
                            Pt::uint32_t mask);

                const char* data() const
                { return _bytes; }

                char* at(std::size_t pos)
                { return _bytes + pos; }

                std::size_t size() const
                { return _size; }

                std::size_t avail() const
                { return _avail; }

                void setAvail(std::size_t n)
                { _avail = n; }

                std::size_t remaining() const
                { return _size - _avail; }

                bool fin() const;

                unsigned opcode() const;

                bool isControl() const;

                unsigned rsv() const;

                bool masked() const;

                unsigned len7() const;

                unsigned payloadLength(std::size_t& n) const;

                Pt::uint32_t mask() const;

                static bool isControl(unsigned opcode);

            private:
                void encode(unsigned opcode, bool fin, std::size_t size,
                            bool masked, Pt::uint32_t mask);

            private:
                char _bytes[14];
                std::size_t _size;
                std::size_t _avail;
        };

    public:
        enum Kind { Data, Control };

        Frame();

        Kind kind() const
        { return _kind; }

        unsigned opcode() const
        { return _opcode; }

        bool fin() const
        { return _fin; }

        const char* data() const
        { return _data; }

        std::size_t size() const
        { return _size; }

        std::size_t avail() const
        { return _avail; }

        std::size_t pos() const
        { return _pos; }

        std::size_t remaining() const
        { return _size - _pos; }

        void advance(std::size_t n)
        { _pos += n; }

        void set(Kind kind, unsigned opcode, bool fin,
                 const char* data, std::size_t size)
        {
            _kind = kind;
            _opcode = opcode;
            _fin = fin;
            _data = data;
            _size = size;
            _avail = size;
            _pos = 0;
        }

        void setOpcode(unsigned opcode)
        { _opcode = opcode; }

        void setKind(Kind kind)
        { _kind = kind; }

        void setFin(bool fin)
        { _fin = fin; }

        void setSize(std::size_t size)
        {
            _size = size;
            _avail = 0;
            _pos = 0;
        }

        void setAvail(const char* data, std::size_t avail)
        {
            _data = data;
            _avail = avail;
        }

        unsigned closeCode() const;

        const char* closeReason() const;

        std::size_t closeReasonSize() const;

        void write(std::streambuf& sb) const;

        void write(std::streambuf& sb, Pt::uint32_t mask) const;

        static bool isValidCloseCode(unsigned code);

        static void applyMask(char* dst, const char* src, std::size_t n,
                              Pt::uint32_t mask, std::size_t pos = 0);

    private:
        unsigned _opcode;
        bool _fin;
        const char* _data;
        std::size_t _size;
        std::size_t _avail;
        std::size_t _pos;
        Kind _kind;
};

} // namespace Http

} // namespace Pt

#endif
