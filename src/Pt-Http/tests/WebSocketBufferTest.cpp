/* Copyright (C) 2026 by Marc Boris Duerner
   SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
*/

#include "Pt/Unit/Assertion.h"
#include "Pt/Unit/TestSuite.h"
#include "Pt/Unit/RegisterTest.h"
#include "Pt/Http/WebSocketMessage.h"
#include "WebSocketBuffer.h"
#include <sstream>
#include <string>
#include <cstring>

class WebSocketBufferTest : public Pt::Unit::TestSuite
{
    public:
        WebSocketBufferTest()
        : Pt::Unit::TestSuite("Pt::Http::WebSocketBufferTest")
        {
            Pt::Unit::TestSuite::registerMethod("Complete", *this,
                &WebSocketBufferTest::Complete);

            Pt::Unit::TestSuite::registerMethod("Split", *this,
                &WebSocketBufferTest::Split);

            Pt::Unit::TestSuite::registerMethod("HeaderOnly", *this,
                &WebSocketBufferTest::HeaderOnly);

            Pt::Unit::TestSuite::registerMethod("CurrentFrame", *this,
                &WebSocketBufferTest::CurrentFrame);

            Pt::Unit::TestSuite::registerMethod("Discard", *this,
                &WebSocketBufferTest::Discard);

            Pt::Unit::TestSuite::registerMethod("EmptyData", *this,
                &WebSocketBufferTest::EmptyData);

            Pt::Unit::TestSuite::registerMethod("BufferLimit", *this,
                &WebSocketBufferTest::BufferLimit);

            Pt::Unit::TestSuite::registerMethod("Masked", *this,
                &WebSocketBufferTest::Masked);

            Pt::Unit::TestSuite::registerMethod("PartialPayload", *this,
                &WebSocketBufferTest::PartialPayload);

            Pt::Unit::TestSuite::registerMethod("Fragments", *this,
                &WebSocketBufferTest::Fragments);

            Pt::Unit::TestSuite::registerMethod("Ping", *this,
                &WebSocketBufferTest::Ping);

            Pt::Unit::TestSuite::registerMethod("PartialControl", *this,
                &WebSocketBufferTest::PartialControl);

            Pt::Unit::TestSuite::registerMethod("PingBetween", *this,
                &WebSocketBufferTest::PingBetween);

            Pt::Unit::TestSuite::registerMethod("LengthForm", *this,
                &WebSocketBufferTest::LengthForm);

            Pt::Unit::TestSuite::registerMethod("Rsv", *this,
                &WebSocketBufferTest::Rsv);

            Pt::Unit::TestSuite::registerMethod("MaskDirection", *this,
                &WebSocketBufferTest::MaskDirection);

            Pt::Unit::TestSuite::registerMethod("ControlFin", *this,
                &WebSocketBufferTest::ControlFin);

            Pt::Unit::TestSuite::registerMethod("Continuation", *this,
                &WebSocketBufferTest::Continuation);

            Pt::Unit::TestSuite::registerMethod("MessageSize", *this,
                &WebSocketBufferTest::MessageSize);

            Pt::Unit::TestSuite::registerMethod("Utf8", *this,
                &WebSocketBufferTest::Utf8);

            Pt::Unit::TestSuite::registerMethod("CloseCode", *this,
                &WebSocketBufferTest::CloseCode);

            Pt::Unit::TestSuite::registerMethod("ApplyMask", *this,
                &WebSocketBufferTest::ApplyMask);

            Pt::Unit::TestSuite::registerMethod("CloseCodec", *this,
                &WebSocketBufferTest::CloseCodec);

            Pt::Unit::TestSuite::registerMethod("HeaderEncode", *this,
                &WebSocketBufferTest::HeaderEncode);

            Pt::Unit::TestSuite::registerMethod("MessageBufferDiscard", *this,
                &WebSocketBufferTest::MessageBufferDiscard);
        }

        void assertFails(Pt::Http::WebSocketBuffer& ws, unsigned code)
        {
            try
            {
                ws.import();
                PT_UNIT_FAIL("expected WebSocketError " << code);
            }
            catch(const Pt::Http::WebSocketError& e)
            {
                PT_UNIT_ASSERT_EQUAL(e.code(), code);
            }
        }

        void Complete()
        {
            std::string bytes;
            bytes.push_back(static_cast<char>(0x81));
            bytes.push_back(static_cast<char>(5));
            bytes += "Hello";

            std::stringbuf buf(bytes);
            Pt::Http::WebSocketBuffer ws(buf);
            ws.setMasking(false);

            const Pt::Http::Frame* frame = ws.import();
            PT_UNIT_ASSERT(frame != 0);
            PT_UNIT_ASSERT(frame->kind() == Pt::Http::Frame::Data);
            PT_UNIT_ASSERT_EQUAL(frame->opcode(), 0x01u);
            PT_UNIT_ASSERT(frame->fin());
            PT_UNIT_ASSERT_EQUAL(ws.in_avail(), std::streamsize(5));

            char text[5];
            PT_UNIT_ASSERT_EQUAL(ws.sgetn(text, 5), std::streamsize(5));
            PT_UNIT_ASSERT(std::memcmp(text, "Hello", 5) == 0);
        }

        void Split()
        {
            std::string bytes;
            bytes.push_back(static_cast<char>(0x82));
            bytes.push_back(static_cast<char>(3));
            bytes += "abc";

            std::stringbuf buf(bytes);
            Pt::Http::WebSocketBuffer ws(buf);
            ws.setMasking(false);

            const Pt::Http::Frame* frame = ws.import(1);
            PT_UNIT_ASSERT(frame == 0);
            frame = ws.import(1);
            PT_UNIT_ASSERT(frame == 0);
            frame = ws.import(1);
            PT_UNIT_ASSERT(frame != 0);
            PT_UNIT_ASSERT(frame->fin());
            PT_UNIT_ASSERT_EQUAL(frame->pos(), std::size_t(1));
            PT_UNIT_ASSERT_EQUAL(frame->remaining(), std::size_t(2));
            frame = ws.import(1);
            PT_UNIT_ASSERT(frame != 0);
            PT_UNIT_ASSERT(frame->fin());
            PT_UNIT_ASSERT_EQUAL(frame->pos(), std::size_t(2));
            PT_UNIT_ASSERT_EQUAL(frame->remaining(), std::size_t(1));

            frame = ws.import();
            PT_UNIT_ASSERT(frame != 0);
            PT_UNIT_ASSERT(frame->fin());
            PT_UNIT_ASSERT_EQUAL(frame->opcode(), 0x02u);
            PT_UNIT_ASSERT_EQUAL(ws.in_avail(), std::streamsize(3));

            char text[3];
            PT_UNIT_ASSERT_EQUAL(ws.sgetn(text, 3), std::streamsize(3));
            PT_UNIT_ASSERT(std::memcmp(text, "abc", 3) == 0);
        }

        void HeaderOnly()
        {
            std::string bytes;
            bytes.push_back(static_cast<char>(0x81));
            bytes.push_back(static_cast<char>(1));

            std::stringbuf buf(bytes);
            Pt::Http::WebSocketBuffer ws(buf);
            ws.setMasking(false);

            PT_UNIT_ASSERT(ws.import() == 0);
            PT_UNIT_ASSERT_EQUAL(ws.in_avail(), std::streamsize(0));
        }

        void CurrentFrame()
        {
            std::string bytes;
            bytes.push_back(static_cast<char>(0x82));
            bytes.push_back(static_cast<char>(3));
            bytes += "abc";
            bytes.push_back(static_cast<char>(0x89));
            bytes.push_back(static_cast<char>(0));

            std::stringbuf buf(bytes);
            Pt::Http::WebSocketBuffer ws(buf);
            ws.setMasking(false);

            const Pt::Http::Frame* frame = ws.import(3);
            PT_UNIT_ASSERT(frame != 0);
            PT_UNIT_ASSERT(frame->kind() == Pt::Http::Frame::Data);
            PT_UNIT_ASSERT(frame->fin());
            PT_UNIT_ASSERT_EQUAL(frame->pos(), std::size_t(1));
            PT_UNIT_ASSERT_EQUAL(frame->remaining(), std::size_t(2));
            PT_UNIT_ASSERT_EQUAL(ws.in_avail(), std::streamsize(1));

            const Pt::Http::Frame* extended = ws.import(1);
            PT_UNIT_ASSERT(extended == frame);
            PT_UNIT_ASSERT_EQUAL(extended->pos(), std::size_t(2));
            PT_UNIT_ASSERT_EQUAL(extended->remaining(), std::size_t(1));
            PT_UNIT_ASSERT_EQUAL(ws.in_avail(), std::streamsize(2));

            extended = ws.import();
            PT_UNIT_ASSERT(extended == frame);
            PT_UNIT_ASSERT_EQUAL(extended->pos(), std::size_t(3));
            PT_UNIT_ASSERT_EQUAL(extended->remaining(), std::size_t(0));
            PT_UNIT_ASSERT_EQUAL(ws.in_avail(), std::streamsize(3));

            PT_UNIT_ASSERT(ws.import() == frame);

            char text[3];
            PT_UNIT_ASSERT_EQUAL(ws.sgetn(text, 3), std::streamsize(3));
            PT_UNIT_ASSERT(std::memcmp(text, "abc", 3) == 0);

            frame = ws.import();
            PT_UNIT_ASSERT(frame != 0);
            PT_UNIT_ASSERT(frame->kind() == Pt::Http::Frame::Control);
            PT_UNIT_ASSERT_EQUAL(frame->opcode(), 0x09u);
        }

        void Discard()
        {
            std::string bytes;
            bytes.push_back(static_cast<char>(0x01));
            bytes.push_back(static_cast<char>(1));
            bytes.push_back('a');
            bytes.push_back(static_cast<char>(0x89));
            bytes.push_back(static_cast<char>(0));
            bytes.push_back(static_cast<char>(0x80));
            bytes.push_back(static_cast<char>(1));
            bytes.push_back('b');

            std::stringbuf buf(bytes);
            Pt::Http::WebSocketBuffer ws(buf);
            ws.setMasking(false);

            const Pt::Http::Frame* frame = ws.import();
            PT_UNIT_ASSERT(frame != 0);
            PT_UNIT_ASSERT(frame->kind() == Pt::Http::Frame::Data);
            PT_UNIT_ASSERT( ! frame->fin() );
            PT_UNIT_ASSERT_EQUAL(ws.in_avail(), std::streamsize(1));

            ws.discard();
            PT_UNIT_ASSERT_EQUAL(ws.in_avail(), std::streamsize(0));

            frame = ws.import();
            PT_UNIT_ASSERT(frame != 0);
            PT_UNIT_ASSERT(frame->kind() == Pt::Http::Frame::Control);
            PT_UNIT_ASSERT_EQUAL(frame->opcode(), 0x09u);

            frame = ws.import();
            PT_UNIT_ASSERT(frame != 0);
            PT_UNIT_ASSERT(frame->kind() == Pt::Http::Frame::Data);
            PT_UNIT_ASSERT_EQUAL(frame->opcode(), 0x00u);
            PT_UNIT_ASSERT(frame->fin());
            PT_UNIT_ASSERT_EQUAL(ws.sbumpc(), 'b');
        }

        void EmptyData()
        {
            std::string bytes;
            bytes.push_back(static_cast<char>(0x81));
            bytes.push_back(static_cast<char>(0));
            bytes.push_back(static_cast<char>(0x89));
            bytes.push_back(static_cast<char>(0));

            std::stringbuf buf(bytes);
            Pt::Http::WebSocketBuffer ws(buf);
            ws.setMasking(false);

            const Pt::Http::Frame* frame = ws.import();
            PT_UNIT_ASSERT(frame != 0);
            PT_UNIT_ASSERT(frame->kind() == Pt::Http::Frame::Data);
            PT_UNIT_ASSERT_EQUAL(frame->opcode(), 0x01u);
            PT_UNIT_ASSERT(frame->fin());
            PT_UNIT_ASSERT_EQUAL(frame->remaining(), std::size_t(0));
            PT_UNIT_ASSERT_EQUAL(ws.in_avail(), std::streamsize(0));

            frame = ws.import();
            PT_UNIT_ASSERT(frame != 0);
            PT_UNIT_ASSERT(frame->kind() == Pt::Http::Frame::Control);
            PT_UNIT_ASSERT_EQUAL(frame->opcode(), 0x09u);
        }

        void BufferLimit()
        {
            std::string bytes;
            bytes.push_back(static_cast<char>(0x82));
            bytes.push_back(static_cast<char>(126));
            bytes.push_back(static_cast<char>(0x10));
            bytes.push_back(static_cast<char>(0x01));
            bytes.append(4097, 'x');

            std::stringbuf buf(bytes);
            Pt::Http::WebSocketBuffer ws(buf);
            ws.setMasking(false);

            const Pt::Http::Frame* frame = ws.import();
            PT_UNIT_ASSERT(frame != 0);
            PT_UNIT_ASSERT(frame->fin());
            PT_UNIT_ASSERT_EQUAL(frame->pos(), std::size_t(4096));
            PT_UNIT_ASSERT_EQUAL(frame->remaining(), std::size_t(1));
            PT_UNIT_ASSERT_EQUAL(ws.in_avail(), std::streamsize(4096));

            std::string data(4096, '\0');
            PT_UNIT_ASSERT_EQUAL(ws.sgetn(&data[0], 4096), std::streamsize(4096));

            frame = ws.import();
            PT_UNIT_ASSERT(frame != 0);
            PT_UNIT_ASSERT_EQUAL(frame->pos(), std::size_t(4097));
            PT_UNIT_ASSERT_EQUAL(frame->remaining(), std::size_t(0));
            PT_UNIT_ASSERT_EQUAL(ws.in_avail(), std::streamsize(1));
            PT_UNIT_ASSERT_EQUAL(ws.sbumpc(), 'x');
        }

        void Masked()
        {
            char mask[4] = { 0x11, 0x22, 0x33, 0x44 };
            const char* text = "Hi";

            std::string bytes;
            bytes.push_back(static_cast<char>(0x81));
            bytes.push_back(static_cast<char>(0x80 | 2));
            bytes.append(mask, 4);
            bytes.push_back(static_cast<char>(text[0] ^ mask[0]));
            bytes.push_back(static_cast<char>(text[1] ^ mask[1]));

            std::stringbuf buf(bytes);
            Pt::Http::WebSocketBuffer ws(buf);

            const Pt::Http::Frame* frame = ws.import();
            PT_UNIT_ASSERT(frame != 0);
            PT_UNIT_ASSERT(frame->fin());
            PT_UNIT_ASSERT_EQUAL(ws.in_avail(), std::streamsize(2));

            char out[2];
            PT_UNIT_ASSERT_EQUAL(ws.sgetn(out, 2), std::streamsize(2));
            PT_UNIT_ASSERT(std::memcmp(out, "Hi", 2) == 0);
        }

        void PartialPayload()
        {
            std::string bytes;
            bytes.push_back(static_cast<char>(0x82));
            bytes.push_back(static_cast<char>(5));
            bytes += "abcde";

            std::stringbuf buf(bytes);
            Pt::Http::WebSocketBuffer ws(buf);
            ws.setMasking(false);

            const Pt::Http::Frame* frame = ws.import(3);
            PT_UNIT_ASSERT(frame != 0);
            PT_UNIT_ASSERT(frame->kind() == Pt::Http::Frame::Data);
            PT_UNIT_ASSERT(frame->fin());
            PT_UNIT_ASSERT_EQUAL(frame->remaining(), std::size_t(4));
            PT_UNIT_ASSERT_EQUAL(ws.in_avail(), std::streamsize(1));

            PT_UNIT_ASSERT_EQUAL(ws.sbumpc(), 'a');
            PT_UNIT_ASSERT_EQUAL(ws.in_avail(), std::streamsize(0));

            const Pt::Http::Frame* finished = ws.import();
            PT_UNIT_ASSERT(finished != 0);
            PT_UNIT_ASSERT(finished->fin());
            PT_UNIT_ASSERT_EQUAL(finished->remaining(), std::size_t(0));
            PT_UNIT_ASSERT_EQUAL(ws.in_avail(), std::streamsize(4));
            PT_UNIT_ASSERT_EQUAL(ws.sbumpc(), 'b');
        }

        void Fragments()
        {
            std::string bytes;
            bytes.push_back(static_cast<char>(0x01));
            bytes.push_back(static_cast<char>(1));
            bytes.push_back('a');
            bytes.push_back(static_cast<char>(0x80));
            bytes.push_back(static_cast<char>(1));
            bytes.push_back('b');

            std::stringbuf buf(bytes);
            Pt::Http::WebSocketBuffer ws(buf);
            ws.setMasking(false);

            const Pt::Http::Frame* frame = ws.import();
            PT_UNIT_ASSERT(frame != 0);
            PT_UNIT_ASSERT(frame->kind() == Pt::Http::Frame::Data);
            PT_UNIT_ASSERT_EQUAL(frame->opcode(), 0x01u);
            PT_UNIT_ASSERT( ! frame->fin() );
            PT_UNIT_ASSERT_EQUAL(ws.in_avail(), std::streamsize(1));

            PT_UNIT_ASSERT_EQUAL(ws.sbumpc(), 'a');

            frame = ws.import();
            PT_UNIT_ASSERT(frame != 0);
            PT_UNIT_ASSERT(frame->kind() == Pt::Http::Frame::Data);
            PT_UNIT_ASSERT_EQUAL(frame->opcode(), 0x00u);
            PT_UNIT_ASSERT(frame->fin());
            PT_UNIT_ASSERT_EQUAL(ws.sbumpc(), 'b');
        }

        void Ping()
        {
            std::string bytes;
            bytes.push_back(static_cast<char>(0x89));
            bytes.push_back(static_cast<char>(2));
            bytes += "hi";

            std::stringbuf buf(bytes);
            Pt::Http::WebSocketBuffer ws(buf);
            ws.setMasking(false);

            const Pt::Http::Frame* frame = ws.import();
            PT_UNIT_ASSERT(frame != 0);
            PT_UNIT_ASSERT(frame->kind() == Pt::Http::Frame::Control);
            PT_UNIT_ASSERT_EQUAL(frame->opcode(), 0x09u);
            PT_UNIT_ASSERT_EQUAL(frame->size(), std::size_t(2));
            PT_UNIT_ASSERT(std::memcmp(frame->data(), "hi", 2) == 0);
            PT_UNIT_ASSERT_EQUAL(ws.in_avail(), std::streamsize(0));

            frame = ws.import();
            PT_UNIT_ASSERT(frame == 0);
        }

        void PartialControl()
        {
            std::string bytes;
            bytes.push_back(static_cast<char>(0x89));
            bytes.push_back(static_cast<char>(2));
            bytes += "hi";

            std::stringbuf buf(bytes);
            Pt::Http::WebSocketBuffer ws(buf);
            ws.setMasking(false);

            PT_UNIT_ASSERT(ws.import(3) == 0);

            const Pt::Http::Frame* frame = ws.import();
            PT_UNIT_ASSERT(frame != 0);
            PT_UNIT_ASSERT(frame->kind() == Pt::Http::Frame::Control);
            PT_UNIT_ASSERT_EQUAL(frame->opcode(), 0x09u);
            PT_UNIT_ASSERT(std::memcmp(frame->data(), "hi", 2) == 0);
        }

        void PingBetween()
        {
            std::string bytes;
            bytes.push_back(static_cast<char>(0x01));
            bytes.push_back(static_cast<char>(1));
            bytes.push_back('a');
            bytes.push_back(static_cast<char>(0x89));
            bytes.push_back(static_cast<char>(0));
            bytes.push_back(static_cast<char>(0x80));
            bytes.push_back(static_cast<char>(1));
            bytes.push_back('b');

            std::stringbuf buf(bytes);
            Pt::Http::WebSocketBuffer ws(buf);
            ws.setMasking(false);

            const Pt::Http::Frame* frame = ws.import();
            PT_UNIT_ASSERT(frame != 0);
            PT_UNIT_ASSERT(frame->kind() == Pt::Http::Frame::Data);
            PT_UNIT_ASSERT_EQUAL(frame->opcode(), 0x01u);
            PT_UNIT_ASSERT( ! frame->fin() );
            PT_UNIT_ASSERT_EQUAL(ws.in_avail(), std::streamsize(1));
            PT_UNIT_ASSERT_EQUAL(ws.sbumpc(), 'a');

            frame = ws.import();
            PT_UNIT_ASSERT(frame != 0);
            PT_UNIT_ASSERT(frame->kind() == Pt::Http::Frame::Control);
            PT_UNIT_ASSERT_EQUAL(frame->opcode(), 0x09u);

            frame = ws.import();
            PT_UNIT_ASSERT(frame != 0);
            PT_UNIT_ASSERT(frame->kind() == Pt::Http::Frame::Data);
            PT_UNIT_ASSERT(frame->fin());
            PT_UNIT_ASSERT_EQUAL(frame->opcode(), 0x00u);
            PT_UNIT_ASSERT_EQUAL(ws.in_avail(), std::streamsize(1));
            PT_UNIT_ASSERT_EQUAL(ws.sbumpc(), 'b');
        }

        void LengthForm()
        {
            std::string short16;
            short16.push_back(static_cast<char>(0x81));
            short16.push_back(static_cast<char>(126));
            short16.push_back(0);
            short16.push_back(10);

            std::stringbuf buf16(short16);
            Pt::Http::WebSocketBuffer ws16(buf16);
            ws16.setMasking(false);
            assertFails(ws16, 1002u);

            std::string ok16;
            ok16.push_back(static_cast<char>(0x82));
            ok16.push_back(static_cast<char>(126));
            ok16.push_back(0);
            ok16.push_back(static_cast<char>(126));
            ok16.append(126, 'x');

            std::stringbuf bufOk(ok16);
            Pt::Http::WebSocketBuffer wsOk(bufOk);
            wsOk.setMasking(false);
            const Pt::Http::Frame* frame = wsOk.import();
            PT_UNIT_ASSERT(frame != 0);
            PT_UNIT_ASSERT(frame->fin());
            PT_UNIT_ASSERT_EQUAL(wsOk.in_avail(), std::streamsize(126));

            std::string bad64(2 + 8, '\0');
            bad64[0] = static_cast<char>(0x82);
            bad64[1] = static_cast<char>(127);
            bad64[2] = static_cast<char>(0x80);

            std::stringbuf buf64(bad64);
            Pt::Http::WebSocketBuffer ws64(buf64);
            ws64.setMasking(false);
            assertFails(ws64, 1002u);
        }

        void Rsv()
        {
            std::string bytes;
            bytes.push_back(static_cast<char>(0x91));
            bytes.push_back(static_cast<char>(0));

            std::stringbuf buf(bytes);
            Pt::Http::WebSocketBuffer ws(buf);
            ws.setMasking(false);
            assertFails(ws, 1002u);
        }

        void MaskDirection()
        {
            std::string masked;
            masked.push_back(static_cast<char>(0x81));
            masked.push_back(static_cast<char>(0x80));
            masked.append(4, '\0');

            std::stringbuf bufMasked(masked);
            Pt::Http::WebSocketBuffer wsMasked(bufMasked);
            wsMasked.setMasking(false);
            assertFails(wsMasked, 1002u);

            std::string plain;
            plain.push_back(static_cast<char>(0x81));
            plain.push_back(static_cast<char>(0));

            std::stringbuf bufPlain(plain);
            Pt::Http::WebSocketBuffer wsPlain(bufPlain);
            wsPlain.setMasking(true);
            assertFails(wsPlain, 1002u);
        }

        void ControlFin()
        {
            std::string bytes;
            bytes.push_back(static_cast<char>(0x09));
            bytes.push_back(static_cast<char>(0));

            std::stringbuf buf(bytes);
            Pt::Http::WebSocketBuffer ws(buf);
            ws.setMasking(false);
            assertFails(ws, 1002u);
        }

        void Continuation()
        {
            std::string orphan;
            orphan.push_back(static_cast<char>(0x80));
            orphan.push_back(static_cast<char>(0));

            std::stringbuf bufOrphan(orphan);
            Pt::Http::WebSocketBuffer wsOrphan(bufOrphan);
            wsOrphan.setMasking(false);
            assertFails(wsOrphan, 1002u);

            std::string bytes;
            bytes.push_back(static_cast<char>(0x01));
            bytes.push_back(static_cast<char>(1));
            bytes.push_back('a');
            bytes.push_back(static_cast<char>(0x81));
            bytes.push_back(static_cast<char>(1));
            bytes.push_back('b');

            std::stringbuf buf(bytes);
            Pt::Http::WebSocketBuffer ws(buf);
            ws.setMasking(false);
            const Pt::Http::Frame* frame = ws.import();
            PT_UNIT_ASSERT(frame != 0);
            PT_UNIT_ASSERT_EQUAL(ws.sbumpc(), 'a');
            assertFails(ws, 1002u);
        }

        void MessageSize()
        {
            std::string bytes;
            bytes.push_back(static_cast<char>(0x81));
            bytes.push_back(static_cast<char>(4));
            bytes += "abcd";

            std::stringbuf buf(bytes);
            Pt::Http::WebSocketBuffer ws(buf);
            ws.setMasking(false);
            ws.setMaxMessageSize(3);
            assertFails(ws, 1009u);

            std::string parts;
            parts.push_back(static_cast<char>(0x01));
            parts.push_back(static_cast<char>(2));
            parts += "ab";
            parts.push_back(static_cast<char>(0x80));
            parts.push_back(static_cast<char>(2));
            parts += "cd";

            std::stringbuf bufParts(parts);
            Pt::Http::WebSocketBuffer wsParts(bufParts);
            wsParts.setMasking(false);
            wsParts.setMaxMessageSize(3);
            const Pt::Http::Frame* frame = wsParts.import();
            PT_UNIT_ASSERT(frame != 0);
            PT_UNIT_ASSERT_EQUAL(wsParts.sbumpc(), 'a');
            PT_UNIT_ASSERT_EQUAL(wsParts.sbumpc(), 'b');
            assertFails(wsParts, 1009u);

            std::stringbuf bufOpen(bytes);
            Pt::Http::WebSocketBuffer wsOpen(bufOpen);
            wsOpen.setMasking(false);
            wsOpen.setMaxMessageSize(0);
            frame = wsOpen.import();
            PT_UNIT_ASSERT(frame != 0);
            PT_UNIT_ASSERT(frame->fin());
        }

        void Utf8()
        {
            std::string split;
            split.push_back(static_cast<char>(0x01));
            split.push_back(static_cast<char>(1));
            split.push_back(static_cast<char>(0xC3));
            split.push_back(static_cast<char>(0x80));
            split.push_back(static_cast<char>(1));
            split.push_back(static_cast<char>(0xA9));

            std::stringbuf bufSplit(split);
            Pt::Http::WebSocketBuffer wsSplit(bufSplit);
            wsSplit.setMasking(false);
            const Pt::Http::Frame* frame = wsSplit.import();
            PT_UNIT_ASSERT(frame != 0);
            PT_UNIT_ASSERT( ! frame->fin() );
            PT_UNIT_ASSERT_EQUAL(wsSplit.sbumpc(), 0xC3);

            frame = wsSplit.import();
            PT_UNIT_ASSERT(frame != 0);
            PT_UNIT_ASSERT(frame->fin());
            PT_UNIT_ASSERT_EQUAL(wsSplit.sbumpc(), 0xA9);

            std::string bad;
            bad.push_back(static_cast<char>(0x81));
            bad.push_back(static_cast<char>(1));
            bad.push_back(static_cast<char>(0x80));

            std::stringbuf bufBad(bad);
            Pt::Http::WebSocketBuffer wsBad(bufBad);
            wsBad.setMasking(false);
            assertFails(wsBad, 1007u);

            std::string open;
            open.push_back(static_cast<char>(0x81));
            open.push_back(static_cast<char>(1));
            open.push_back(static_cast<char>(0xC3));

            std::stringbuf bufOpen(open);
            Pt::Http::WebSocketBuffer wsOpen(bufOpen);
            wsOpen.setMasking(false);
            frame = wsOpen.import();
            PT_UNIT_ASSERT(frame != 0);
            PT_UNIT_ASSERT_EQUAL(wsOpen.sbumpc(), 0xC3);
            assertFails(wsOpen, 1007u);
        }

        static std::string closeFrame(unsigned code)
        {
            std::string bytes;
            bytes.push_back(static_cast<char>(0x88));
            bytes.push_back(static_cast<char>(2));
            bytes.push_back(static_cast<char>(code >> 8));
            bytes.push_back(static_cast<char>(code & 0xFF));
            return bytes;
        }

        void CloseCode()
        {
            const unsigned valid[] = { 1000, 1001, 1003, 1007, 1011, 1014, 3000, 4999 };
            for(std::size_t i = 0; i < sizeof(valid) / sizeof(valid[0]); ++i)
            {
                std::stringbuf buf( closeFrame(valid[i]) );
                Pt::Http::WebSocketBuffer ws(buf);
                ws.setMasking(false);

                const Pt::Http::Frame* frame = ws.import();
                PT_UNIT_ASSERT(frame != 0);
                PT_UNIT_ASSERT(frame->kind() == Pt::Http::Frame::Control);
                PT_UNIT_ASSERT_EQUAL(frame->opcode(), 0x08u);
                PT_UNIT_ASSERT_EQUAL(frame->size(), std::size_t(2));
            }

            const unsigned invalid[] = { 0, 999, 1004, 1005, 1006, 1015, 1016, 2999, 5000 };
            for(std::size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i)
            {
                std::stringbuf buf( closeFrame(invalid[i]) );
                Pt::Http::WebSocketBuffer ws(buf);
                ws.setMasking(false);
                assertFails(ws, 1002u);
            }

            std::string empty;
            empty.push_back(static_cast<char>(0x88));
            empty.push_back(static_cast<char>(0));

            std::stringbuf bufEmpty(empty);
            Pt::Http::WebSocketBuffer wsEmpty(bufEmpty);
            wsEmpty.setMasking(false);
            const Pt::Http::Frame* frame = wsEmpty.import();
            PT_UNIT_ASSERT(frame != 0);
            PT_UNIT_ASSERT_EQUAL(frame->size(), std::size_t(0));

            std::string one;
            one.push_back(static_cast<char>(0x88));
            one.push_back(static_cast<char>(1));
            one.push_back(static_cast<char>(0x03));

            std::stringbuf bufOne(one);
            Pt::Http::WebSocketBuffer wsOne(bufOne);
            wsOne.setMasking(false);
            assertFails(wsOne, 1002u);
        }

        void ApplyMask()
        {
            const char maskBytes[4] = { 0x37, static_cast<char>(0xFA), 0x21, 0x3D };
            Pt::uint32_t mask = 0;
            std::memcpy(&mask, maskBytes, 4);

            const std::size_t lengths[] = { 0, 1, 3, 7, 8, 9, 15, 16, 17, 513, 1029 };
            const std::size_t offsets[] = { 0, 1, 2, 3, 7 };

            for(std::size_t li = 0; li < sizeof(lengths) / sizeof(lengths[0]); ++li)
            {
                const std::size_t len = lengths[li];
                std::string plain(len, '\0');
                for(std::size_t i = 0; i < len; ++i)
                    plain[i] = static_cast<char>((i * 31 + 7) & 0xFF);

                for(std::size_t oi = 0; oi < sizeof(offsets) / sizeof(offsets[0]); ++oi)
                {
                    const std::size_t pos = offsets[oi];
                    std::string expected(len, '\0');
                    for(std::size_t i = 0; i < len; ++i)
                        expected[i] = static_cast<char>(plain[i] ^ maskBytes[(pos + i) & 3]);

                    std::string out(len, '\0');
                    if(len != 0)
                        Pt::Http::Frame::applyMask(&out[0], &plain[0], len, mask, pos);

                    PT_UNIT_ASSERT_EQUAL(out, expected);

                    if(len != 0)
                        Pt::Http::Frame::applyMask(&out[0], &out[0], len, mask, pos);

                    PT_UNIT_ASSERT_EQUAL(out, plain);
                }
            }
        }

        void CloseCodec()
        {
            const char payload[] = { 0x03, static_cast<char>(0xE8), 'b', 'y', 'e' };
            Pt::Http::Frame frame;
            frame.set(Pt::Http::Frame::Control, Pt::Http::Frame::Close, true,
                      payload, sizeof(payload));
            PT_UNIT_ASSERT_EQUAL(frame.closeCode(), static_cast<unsigned>(Pt::Http::Frame::Normal));
            PT_UNIT_ASSERT_EQUAL(frame.closeReasonSize(), std::size_t(3));
            PT_UNIT_ASSERT(std::memcmp(frame.closeReason(), "bye", 3) == 0);

            frame.set(Pt::Http::Frame::Control, Pt::Http::Frame::Close, true, payload, 2);
            PT_UNIT_ASSERT_EQUAL(frame.closeCode(), static_cast<unsigned>(Pt::Http::Frame::Normal));
            PT_UNIT_ASSERT(frame.closeReason() == 0);
            PT_UNIT_ASSERT_EQUAL(frame.closeReasonSize(), std::size_t(0));

            frame.set(Pt::Http::Frame::Control, Pt::Http::Frame::Close, true, 0, 0);
            PT_UNIT_ASSERT_EQUAL(frame.closeCode(), static_cast<unsigned>(Pt::Http::Frame::NoStatus));
            PT_UNIT_ASSERT(frame.closeReason() == 0);
            PT_UNIT_ASSERT_EQUAL(frame.closeReasonSize(), std::size_t(0));

            PT_UNIT_ASSERT(Pt::Http::Frame::isValidCloseCode(1000));
            PT_UNIT_ASSERT( ! Pt::Http::Frame::isValidCloseCode(1005));
            PT_UNIT_ASSERT( ! Pt::Http::Frame::isValidCloseCode(1006));
        }

        void HeaderEncode()
        {
            const char maskBytes[4] = { 0x11, 0x22, 0x33, 0x44 };
            Pt::uint32_t mask = 0;
            std::memcpy(&mask, maskBytes, 4);

            const std::size_t sizes[] = { 0, 5, 125, 126, 4096 };

            for(std::size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); ++i)
            {
                const std::size_t len = sizes[i];
                Pt::Http::Frame::Header hdr;
                hdr.encode(Pt::Http::Frame::Text, true, len, mask);

                PT_UNIT_ASSERT(hdr.fin());
                PT_UNIT_ASSERT_EQUAL(hdr.opcode(), static_cast<unsigned>(Pt::Http::Frame::Text));
                PT_UNIT_ASSERT(hdr.masked());

                std::size_t decodedLen = 0;
                PT_UNIT_ASSERT_EQUAL(hdr.payloadLength(decodedLen), 0u);
                PT_UNIT_ASSERT_EQUAL(decodedLen, len);
                PT_UNIT_ASSERT_EQUAL(hdr.mask(), mask);

                Pt::Http::Frame::Header unmasked;
                unmasked.encode(Pt::Http::Frame::Binary, false, len);
                PT_UNIT_ASSERT( ! unmasked.fin() );
                PT_UNIT_ASSERT( ! unmasked.masked() );
                PT_UNIT_ASSERT_EQUAL(unmasked.mask(), Pt::uint32_t(0));
            }
        }

        void MessageBufferDiscard()
        {
            Pt::Http::WebSocketMessageBuffer buf;

            std::string large(10000, '\0');
            for(std::size_t i = 0; i < large.size(); ++i)
                large[i] = static_cast<char>(i & 0x7F);

            buf.sputn(large.data(), static_cast<std::streamsize>(large.size()));
            PT_UNIT_ASSERT_EQUAL(buf.size(), large.size());

            std::string drained;
            while(buf.size() > 0)
            {
                std::size_t step = buf.size() > 4096 ? 4096 : buf.size();
                drained.append(buf.data(), step);
                buf.discard(step);
            }
            PT_UNIT_ASSERT_EQUAL(drained, large);
            PT_UNIT_ASSERT(buf.data() == 0);

            std::string expected;
            std::string actual;
            std::string chunk(1024, '\0');

            for(int round = 0; round < 32; ++round)
            {
                char fill = static_cast<char>('a' + (round % 26));
                chunk.assign(1024, fill);
                buf.sputn(chunk.data(), static_cast<std::streamsize>(chunk.size()));
                expected.append(chunk);

                if(round >= 2)
                {
                    actual.append(buf.data(), 1024);
                    buf.discard(1024);
                }
            }

            while(buf.size() > 0)
            {
                std::size_t step = buf.size() > 512 ? 512 : buf.size();
                actual.append(buf.data(), step);
                buf.discard(step);
            }

            PT_UNIT_ASSERT_EQUAL(actual, expected);
        }
};

Pt::Unit::RegisterTest<WebSocketBufferTest> register_WebSocketBufferTest;
