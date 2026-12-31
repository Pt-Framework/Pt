/* Copyright (C) 2026 by Marc Boris Duerner
   SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
*/

#ifndef PT_HTTP_WEBSOCKETMESSAGE_H
#define PT_HTTP_WEBSOCKETMESSAGE_H

#include <Pt/Http/Api.h>
#include <Pt/NonCopyable.h>
#include <iostream>
#include <streambuf>
#include <vector>
#include <cstddef>

namespace Pt {

namespace Http {

class WebSocketChannel;


/** @internal
    @brief Output buffer for WebSocket messages.
*/
class PT_HTTP_API WebSocketMessageBuffer : public std::streambuf
{
    public:
        //! @brief Constructs an empty buffer.
        WebSocketMessageBuffer();

        //! @brief Destructor.
        ~WebSocketMessageBuffer();

        //! @brief Discards the buffered data.
        void discard();

        //! @brief Discards up to @a n buffered bytes.
        void discard(std::size_t n);

        //! @brief Returns the size of the buffered data.
        std::size_t size() const;

        //! @brief Returns a pointer to the buffered data.
        const char* data() const;

    protected:
        virtual int_type overflow(int_type ch);

        virtual std::streamsize xsputn(const char* data, std::streamsize n);

        virtual int_type underflow();

    private:
        void compact();

    private:
        std::vector<char> _payload;
        std::size_t       _offset;
};


/** @brief Progress of one WebSocket send or receive step.

    %WebSocketProgress is the result of one begin/end step on a
    %WebSocketMessage. %WebSocket::endSend(), %WebSocket::endReceive(),
    and the same methods on %WebSocketSession return it. Ping, pong,
    and shutdown do not; those operations complete in one step.

    The flags are independent and can be combined. %header() means this
    step processed the opening text or binary opcode, so
    %WebSocketMessage::type() is no longer %Unknown. That is not an
    HTTP header and not the frame header on the wire. An empty first
    frame reports %header() without %body(). %continuation() means this
    step processed a later data frame of the same message. %body()
    means payload bytes were processed on this step. %finished() means
    the data message is complete, so the caller must not begin the
    same send or receive again.

    After %finished(), the next begin starts a new message and the
    flags start over. A later I/O step of the first frame still
    reports %header(). A later frame reports %continuation(), not
    %header(). The type of the message stays on %WebSocketMessage.

    @ingroup Pt-Http-WebSocket
*/
class WebSocketProgress
{
    private:
        //! @internal
        enum Result
        {
            Header       = 1,
            Body         = 2,
            Finished     = 4,
            Continuation = 8
        };

    public:
        /** @brief Default Constructor.
        */
        WebSocketProgress()
        : _result(0)
        {}

        /** @brief Returns true if this step processed the opening data opcode.
        */
        bool header() const
        { return (_result & Header) == Header; }

        /** @brief Returns true if this step processed a continuation frame.
        */
        bool continuation() const
        { return (_result & Continuation) == Continuation; }

        /** @brief Returns true if payload bytes were processed on this step.
        */
        bool body() const
        { return (_result & Body) == Body; }

        /** @brief Returns true if the data message is complete.
        */
        bool finished() const
        { return (_result & Finished) == Finished; }

        //! @internal
        void setFinished()
        { _result |= Finished; }

        //! @internal
        void setHeader()
        { _result |= Header; }

        //! @internal
        void setContinuation()
        { _result |= Continuation; }

        //! @internal
        void setBody()
        { _result |= Body; }

    private:
        unsigned long _result;
};


/** @brief Payload of one text or binary WebSocket message.

    %WebSocketMessage is the data-message container in the
    @ref Pt-Http-Page-WebSocket model. Unlike an HTTP %Message, it has
    no header and no URL -- only a payload type (%Text or %Binary) and
    a streaming %body(). Callers do not construct this type; %WebSocket
    and %WebSocketSession each own one %incoming() and one %outgoing()
    instance for the life of the stream.

    %type() is %Unknown until set. For an outgoing message, call
    %setType() with %Text or %Binary before sending; passing %Unknown
    throws %std::invalid_argument. For an incoming message, the engine
    sets the type when it parses the opening data frame. A %Text
    payload must be valid UTF-8 across the whole message, not per
    frame, or the peer closes the stream with status code 1007.

    %body() is the %std::iostream holding the payload bytes. Write
    outgoing bytes to %body() before calling %beginSend(), and query
    %pending() for bytes still waiting to be written. After a receive
    step completes, query %available() for readable payload bytes and
    read them from %body().

    %discard() drops all buffered body bytes while preserving %type(),
    and %discard(std::size_t) drops up to a given byte count; use
    %discard() between incomplete receive steps once the current chunk
    has been consumed. %clear() drops the buffered body and resets
    %type() to %Unknown so the same instance can carry the next
    message after %WebSocketProgress::finished() is reported.

    @ingroup Pt-Http-WebSocket
*/
class PT_HTTP_API WebSocketMessage : private NonCopyable
{
    friend class WebSocketChannel;

    public:
        /** @brief Creates an empty message.
        */
        WebSocketMessage();

        /** @brief Destroys the message.
        */
        ~WebSocketMessage();

        /** @brief Data type of a WebSocket message.
        */
        enum Type
        {
            Unknown, ///< No data type yet
            Text,    ///< UTF-8 text
            Binary   ///< Binary payload
        };

        /** @brief Returns the data type of this message.
        */
        Type type() const
        { return _type; }

        /** @brief Sets the data type of an outgoing message.

            For %Text, the body must be valid UTF-8 over the whole message.
            Otherwise, the peer closes the connection with status code 1007.

            @throw %std::invalid_argument if @a type is %Unknown.
        */
        void setType(Type type);

        /** @brief Returns the payload stream.

            For %Text, the body must be valid UTF-8 over the whole message.
            Otherwise, the peer closes the connection with status code 1007.
        */
        std::iostream& body()
        { return _body; }

        /** @brief Returns how many payload bytes can be read.
        */
        std::size_t available() const;

        /** @brief Returns how many payload bytes are waiting to be sent.
        */
        std::size_t pending() const;

        /** @brief Drops the buffered body and leaves the type.
        */
        void discard();

        /** @brief Drops up to @a n buffered body bytes and leaves the type.

            Discards up to @a n readable input bytes and up to @a n pending
            output bytes.
        */
        void discard(std::size_t n);

        /** @brief Drops the buffered body and sets the type to %Unknown.
        */
        void clear();

        //! @internal
        WebSocketMessageBuffer& buffer()
        { return _buf; }

    private:
        void setTypeFromEngine(Type type);

        //! @internal
        void setBuffer(std::streambuf& sb);

    private:
        Type                   _type;
        WebSocketMessageBuffer _buf;
        std::iostream          _body;
};

} // namespace Http

} // namespace Pt

#endif
