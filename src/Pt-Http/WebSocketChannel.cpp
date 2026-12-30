/* Copyright (C) 2015 by Laurentiu-Gheorghe Crisan
   Copyright (C) 2026 by Marc Boris Duerner
   SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
*/

#include "WebSocketChannel.h"
#include "Sha1.h"
#include <Pt/Http/Stream.h>
#include <Pt/Byteorder.h>
#include <Pt/Utf8.h>
#include <Pt/Base64Codec.h>
#include <Pt/TextStream.h>
#include <Pt/System/EventLoop.h>
#include <cstring>
#include <exception>
#include <sstream>
#include <stdexcept>

namespace Pt {

namespace Http {

namespace {

const std::size_t MaxFramePayload = 4096;

} // namespace

///////////////////////////////////////////////////////////////////////
// WebSocketChannel::Sentry
///////////////////////////////////////////////////////////////////////

class WebSocketChannel::Sentry
{
    public:
        explicit Sentry(Sentry*& head)
        : _deleted(false)
        , _head(head)
        , _prev(head)
        {
            _head = this;
        }

        ~Sentry()
        {
            if( ! _deleted )
                _head = _prev;
        }

        bool operator!() const
        { return _deleted; }

        void detachAll()
        {
            Sentry* cur = this;
            while(cur)
            {
                cur->_deleted = true;
                cur = cur->_prev;
            }

            _head = 0;
        }

    private:
        bool     _deleted;
        Sentry*& _head;
        Sentry*  _prev;
};

///////////////////////////////////////////////////////////////////////
// WebSocketChannel::Output
///////////////////////////////////////////////////////////////////////

void WebSocketChannel::Output::write(std::streambuf& sb, bool masking,
                                     System::Random& random) const
{
    if(masking)
        _frame.write(sb, random.get<Pt::uint32_t>());
    else
        _frame.write(sb);
}


void WebSocketChannel::Output::onSent()
{
    setFinished();
    notify();
}


void WebSocketChannel::Output::onFailed(std::exception_ptr error)
{
    setFailed(error);
    notify();
}

///////////////////////////////////////////////////////////////////////
// WebSocketChannel::Input
///////////////////////////////////////////////////////////////////////

void WebSocketChannel::Input::onFailed(std::exception_ptr error)
{
    setFailed(error);
    notify();
}

///////////////////////////////////////////////////////////////////////
// WebSocketChannel::Send
///////////////////////////////////////////////////////////////////////

WebSocketChannel::Send::Send(WebSocketChannel& channel)
: _channel(channel)
, _inMessage(false)
, _frameFin(true)
, _frameSize(0)
{
}


void WebSocketChannel::Send::open()
{
    Output::open();
    _progress = WebSocketProgress();
    _inMessage = false;
    _frameFin = true;
    _frameSize = 0;
}


void WebSocketChannel::Send::close()
{
    Output::close();
    _message.clear();
    _progress = WebSocketProgress();
    _inMessage = false;
    _frameFin = true;
    _frameSize = 0;
}


void WebSocketChannel::Send::begin(bool finished)
{
    if( isClosed() )
        throw std::logic_error("WebSocket is not open");

    if( ! isIdle() )
        throw std::logic_error("WebSocket send is outstanding");

    if( isStopped() )
        throw std::logic_error("WebSocket is closing");

    if( std::exception_ptr failure = _channel.outputFailure() )
        std::rethrow_exception(failure);

    if( ! _inMessage )
    {
        WebSocketMessage::Type type = _message.type();
        if(type != WebSocketMessage::Text && type != WebSocketMessage::Binary)
            throw std::invalid_argument("WebSocket message type");
    }

    Output::begin();

    const unsigned msgCode = _message.type() == WebSocketMessage::Text
                           ? static_cast<unsigned>(Frame::Text)
                           : static_cast<unsigned>(Frame::Binary);
    const unsigned opcode = _inMessage ? static_cast<unsigned>(Frame::Continuation)
                                       : msgCode;

    const std::size_t pending = _message.pending();
    const std::size_t chunkSize = pending > MaxFramePayload ? MaxFramePayload
                                                            : pending;
    const bool fin = finished && pending <= MaxFramePayload;

    _progress = WebSocketProgress();
    if(_inMessage)
        _progress.setContinuation();
    else
        _progress.setHeader();

    _frameFin = fin;
    _frameSize = chunkSize;
    _frame.set(Frame::Data, opcode, fin,
               chunkSize != 0 ? _message.buffer().data() : 0,
               chunkSize);

    _channel.beginOutput(*this);
}


WebSocketProgress WebSocketChannel::Send::end()
{
    if( ! isReady() )
        throw std::logic_error("WebSocket send is not ready");

    Output::end();

    _progress.setBody();
    const bool done = _frameFin && _message.pending() == 0;
    if(done)
    {
        _progress.setFinished();
        _inMessage = false;
    }
    else
    {
        _inMessage = true;
    }

    WebSocketProgress progress = _progress;
    if(done)
        _progress = WebSocketProgress();

    return progress;
}


void WebSocketChannel::Send::onSent()
{
    _message.discard(_frameSize);
    Output::onSent();
}

///////////////////////////////////////////////////////////////////////
// WebSocketChannel::PingInput
///////////////////////////////////////////////////////////////////////

WebSocketChannel::PingInput::PingInput(WebSocketChannel& channel)
: _channel(channel)
{
}


void WebSocketChannel::PingInput::onFrame(const Frame& frame)
{
    if( isStopped() )
        return;

    _channel.onPingReceived(frame);
}

///////////////////////////////////////////////////////////////////////
// WebSocketChannel::PongInput
///////////////////////////////////////////////////////////////////////

WebSocketChannel::PongInput::PongInput(WebSocketChannel& channel)
: _channel(channel)
{
}


void WebSocketChannel::PongInput::onFrame(const Frame& frame)
{
    const char* data = frame.data();
    std::string payload(data ? data : "", frame.size());
    _channel.onPongReceived(payload);
}

///////////////////////////////////////////////////////////////////////
// WebSocketChannel::Ping
///////////////////////////////////////////////////////////////////////

WebSocketChannel::Ping::Ping(WebSocketChannel& channel)
: _channel(channel)
{
}


void WebSocketChannel::Ping::begin(const char* payload, std::size_t n)
{
    if( isClosed() )
        throw std::logic_error("WebSocket is not open");

    if( ! isIdle() )
        throw std::logic_error("WebSocket ping is outstanding");

    if( isStopped() )
        throw std::logic_error("WebSocket is closing");

    if(n > Frame::MaxControlPayload || (n != 0 && ! payload))
        throw std::invalid_argument("WebSocket ping payload");

    if( std::exception_ptr failure = _channel.outputFailure() )
        std::rethrow_exception(failure);

    if(n != 0 && payload)
        std::memcpy(_buf, payload, n);

    _frame.set(Frame::Control, Frame::Ping, true, n != 0 ? _buf : 0, n);
    Output::begin();
    _channel.beginOutput(*this);
}


void WebSocketChannel::Ping::end()
{
    if( ! isReady() )
        throw std::logic_error("WebSocket ping is not ready");

    Output::end();
}

///////////////////////////////////////////////////////////////////////
// WebSocketChannel::AutoPing
///////////////////////////////////////////////////////////////////////

WebSocketChannel::AutoPing::AutoPing()
{
    _frame.set(Frame::Control, Frame::Ping, true, 0, 0);
}


void WebSocketChannel::AutoPing::onSent()
{
    open();
}


void WebSocketChannel::AutoPing::onFailed(std::exception_ptr)
{
    open();
}

///////////////////////////////////////////////////////////////////////
// WebSocketChannel::Pong
///////////////////////////////////////////////////////////////////////

void WebSocketChannel::Pong::set(const char* data, std::size_t n)
{
    if(n > Frame::MaxControlPayload)
        n = Frame::MaxControlPayload;

    if(n != 0 && data)
        std::memcpy(_buf, data, n);

    _frame.set(Frame::Control, Frame::Pong, true, n != 0 ? _buf : 0, n);
}


void WebSocketChannel::Pong::onSent()
{
    open();
}


void WebSocketChannel::Pong::onFailed(std::exception_ptr)
{
    open();
}

///////////////////////////////////////////////////////////////////////
// WebSocketChannel::CloseInput
///////////////////////////////////////////////////////////////////////

WebSocketChannel::CloseInput::CloseInput(CloseHandshake& handshake)
: _handshake(handshake)
{
}


void WebSocketChannel::CloseInput::onFrame(const Frame& frame)
{
    _handshake.onPeerClose(frame);
}


void WebSocketChannel::CloseInput::onFailed(std::exception_ptr error)
{
    _handshake.onInputError(error);
}

///////////////////////////////////////////////////////////////////////
// WebSocketChannel::CloseOutput
///////////////////////////////////////////////////////////////////////

WebSocketChannel::CloseOutput::CloseOutput(CloseHandshake& handshake)
: _handshake(handshake)
, _sent(false)
{
}


void WebSocketChannel::CloseOutput::open()
{
    _sent = false;
    Output::open();
}


void WebSocketChannel::CloseOutput::close()
{
    _sent = false;
    Output::close();
}


void WebSocketChannel::CloseOutput::set(unsigned code,
                                        const char* reason,
                                        std::size_t len)
{
    if(code == 0 || code == Frame::NoStatus || code == Frame::Abnormal
       || code == Frame::TlsHandshake)
    {
        code = Frame::Normal;
    }

    Pt::uint16_t be = Pt::hostToBe( static_cast<Pt::uint16_t>(code) );
    std::memcpy(_buf, &be, 2);

    std::size_t rlen = reason ? len : 0;
    if(rlen > Frame::MaxControlPayload - 2)
        rlen = Frame::MaxControlPayload - 2;

    if(rlen != 0)
        std::memcpy(_buf + 2, reason, rlen);

    _frame.set(Frame::Control, Frame::Close, true, _buf, 2 + rlen);
}


void WebSocketChannel::CloseOutput::onSent()
{
    _sent = true;
    Output::open();
    _handshake.onCloseSent();
}


void WebSocketChannel::CloseOutput::onFailed(std::exception_ptr error)
{
    Output::open();
    _handshake.onCloseFailed(error);
}

///////////////////////////////////////////////////////////////////////
// WebSocketChannel::Receive
///////////////////////////////////////////////////////////////////////

WebSocketChannel::Receive::Receive(WebSocketChannel& channel)
: _channel(channel)
, _wsbuf(0)
{
}


void WebSocketChannel::Receive::open(WebSocketBuffer& wsbuf)
{
    Input::open();
    _wsbuf = &wsbuf;
    _progress = WebSocketProgress();
    _message.setBuffer(wsbuf);
}


void WebSocketChannel::Receive::close()
{
    Input::close();
    _wsbuf = 0;
    _progress = WebSocketProgress();
    _message.clear();
}


void WebSocketChannel::Receive::begin()
{
    if( isClosed() )
        throw std::logic_error("WebSocket is not open");

    if( ! isIdle() )
        throw std::logic_error("WebSocket receive is outstanding");

    if( isStopped() )
        throw std::logic_error("WebSocket is closing");

    if( std::exception_ptr failure = _channel.inputFailure() )
        std::rethrow_exception(failure);

    Input::begin();
    _progress = WebSocketProgress();

    _channel.beginInput();
}


WebSocketProgress WebSocketChannel::Receive::end()
{
    if( ! isReady() )
        throw std::logic_error("WebSocket receive is not ready");

    Input::end();
    return _progress;
}


void WebSocketChannel::Receive::stop()
{
    if( ! isReady() )
    {
        if(_wsbuf)
            _wsbuf->discard();

        _message.discard();
    }

    Input::stop();
}


void WebSocketChannel::Receive::onFrame(const Frame& frame)
{
    if( ! isPending() )
    {
        if(_wsbuf)
            _wsbuf->discard();

        return;
    }

    unsigned opcode = frame.opcode();
    if(opcode == Frame::Text || opcode == Frame::Binary)
    {
        WebSocketMessage::Type type = (opcode == Frame::Text)
                                    ? WebSocketMessage::Text
                                    : WebSocketMessage::Binary;
        _message.setTypeFromEngine(type);
        _progress.setHeader();
    }
    else
    {
        _progress.setContinuation();
    }

    if( frame.fin() && frame.remaining() == 0 )
        _progress.setFinished();

    if( _message.available() > 0 )
        _progress.setBody();

    setFinished();
    _channel.onDataReceived();
}

///////////////////////////////////////////////////////////////////////
// WebSocketChannel::KeepAlive
///////////////////////////////////////////////////////////////////////

WebSocketChannel::KeepAlive::KeepAlive(WebSocketChannel& channel)
: _channel(channel)
, _active(false)
{
    _idleTimeout.timeout() += Pt::slot(*this, &KeepAlive::onExpired);
    _pingTimeout.timeout() += Pt::slot(*this, &KeepAlive::onExpired);
    _pingDelay.timeout() += Pt::slot(*this, &KeepAlive::onPingDelay);
}


void WebSocketChannel::KeepAlive::attach(System::EventLoop& loop)
{
    _idleTimeout.setActive(loop);
    _pingDelay.setActive(loop);
    _pingTimeout.setActive(loop);
}


void WebSocketChannel::KeepAlive::start()
{
    _active = true;
    _idleTimeout.start();
    _pingDelay.start();
}


void WebSocketChannel::KeepAlive::stop()
{
    _active = false;
    _idleTimeout.stop();
    _pingDelay.stop();
    _pingTimeout.stop();
}


void WebSocketChannel::KeepAlive::close()
{
    _active = false;
    _idleTimeout.detach();
    _pingDelay.detach();
    _pingTimeout.detach();
}


void WebSocketChannel::KeepAlive::setIdleTimeout(std::size_t ms)
{
    _idleTimeout.setDuration(ms);
    if(_active)
        _idleTimeout.start();
}


void WebSocketChannel::KeepAlive::setPingInterval(std::size_t ms)
{
    _pingDelay.setDuration(ms);
    if(_active)
        _pingDelay.start();
}


void WebSocketChannel::KeepAlive::setPingTimeout(std::size_t ms)
{
    _pingTimeout.setDuration(ms);
}


void WebSocketChannel::KeepAlive::onActivity()
{
    if( ! _active )
        return;

    _idleTimeout.start();
    _pingDelay.start();
}


void WebSocketChannel::KeepAlive::onReceiveStarted()
{
    if( ! _active )
        return;

    _idleTimeout.start();

    if( _pingTimeout.isStarted() )
        _pingTimeout.start();
}


void WebSocketChannel::KeepAlive::onPingStarted()
{
    _pingTimeout.start();

    if(_pingTimeout.duration() != 0)
        _pingDelay.stop();
}


void WebSocketChannel::KeepAlive::onPong()
{
    onActivity();
    _pingTimeout.stop();
}


void WebSocketChannel::KeepAlive::onPingDelay()
{
    if( ! _active || _pingTimeout.isStarted() )
        return;

    if( _channel.onAutoPing() )
        onPingStarted();
}


void WebSocketChannel::KeepAlive::onExpired()
{
    _channel.onAbort();
}

///////////////////////////////////////////////////////////////////////
// WebSocketChannel::CloseHandshake
///////////////////////////////////////////////////////////////////////

WebSocketChannel::CloseHandshake::CloseHandshake(WebSocketChannel& channel)
: _channel(channel)
, _state(Closed)
, _closeCode(0)
, _closeTimeout(10000)
{
    _closeTimeout.timeout() += Pt::slot(*this, &CloseHandshake::onAbort);
}


void WebSocketChannel::CloseHandshake::setCloseTimeout(std::size_t ms)
{
    _closeTimeout.setDuration(ms);
    if(_state == CloseSent)
        _closeTimeout.start();
}


void WebSocketChannel::CloseHandshake::attach(System::EventLoop& loop)
{
    _closeTimeout.setActive(loop);
}


void WebSocketChannel::CloseHandshake::open()
{
    _state = Open;
    _closeCode = 0;
    _closeReason.clear();
    _shutdownError = std::exception_ptr();
    Operation::open();
}


void WebSocketChannel::CloseHandshake::close()
{
    if(_state < Finish)
        setCloseCode(Frame::Abnormal);

    _closeTimeout.detach();
    _shutdownError = std::exception_ptr();
    Operation::close();
    _state = Closed;
}


void WebSocketChannel::CloseHandshake::begin()
{
    _shutdownError = std::exception_ptr();
    Operation::begin();
    _state = CloseSent;
    _closeTimeout.start();
}


void WebSocketChannel::CloseHandshake::end()
{
    if( ! isReady() )
        throw std::logic_error("WebSocket shutdown is not ready");

    Operation::end();
}


void WebSocketChannel::CloseHandshake::setCloseCode(unsigned code,
                                                    const char* reason,
                                                    std::size_t reasonLen)
{
    // The first code decides; later ones only describe the consequence.
    if(_closeCode != 0)
        return;

    _closeCode = code;
    if(reason && reasonLen != 0)
        _closeReason.assign(reason, reasonLen);
    else
        _closeReason.clear();
}


bool WebSocketChannel::CloseHandshake::finish(unsigned code,
                                              const char* reason,
                                              std::size_t reasonLen,
                                              bool keepClose)
{
    setCloseCode(code, reason, reasonLen);
    _state = Finish;
    Operation::stop();
    _closeTimeout.stop();
    return _channel.onCloseFinished(keepClose);
}


void WebSocketChannel::CloseHandshake::complete()
{
    if(_state != Finish)
        return;

    _state = Done;

    if( isPending() )
    {
        if(_shutdownError)
            setFailed(_shutdownError);
        else
            setFinished();

        notify();
        return;
    }

    _peerClosed.send();
}


void WebSocketChannel::CloseHandshake::onPeerClose(const Frame& frame)
{
    const bool reply = (_state == Open);
    const bool pending = finish(frame.closeCode(), frame.closeReason(),
                                frame.closeReasonSize(), ! reply);

    if(reply)
    {
        if( ! _channel.onSendClose(_closeCode) )
            complete();

        return;
    }

    if( ! pending )
        complete();
}


void WebSocketChannel::CloseHandshake::onCloseSent()
{
    if(_state == Finish)
        complete();
}


void WebSocketChannel::CloseHandshake::onCloseFailed(std::exception_ptr error)
{
    setCloseCode(Frame::Abnormal);

    if( isPending() )
    {
        finish(Frame::Abnormal, 0, 0, false);
        _shutdownError = error;
        complete();
        return;
    }

    if(_state == Finish)
        complete();
}


void WebSocketChannel::CloseHandshake::onProtocolError(bool receiveFailed,
                                                       std::exception_ptr error,
                                                       unsigned code)
{
    if(_state == CloseSent)
    {
        _shutdownError = error;
        if( ! finish(Frame::Abnormal, 0, 0, true) )
            complete();

        return;
    }

    if(_state != Open)
        return;

    finish(code, 0, 0, false);

    if(receiveFailed)
        _state = Done;

    if( ! _channel.onSendClose(code) && ! receiveFailed )
        complete();
}


void WebSocketChannel::CloseHandshake::onInputError(std::exception_ptr error)
{
    if(_state != CloseSent)
        return;

    finish(Frame::Abnormal, 0, 0, false);
    _state = Done;
    setFailed(error);
    notify();
}


void WebSocketChannel::CloseHandshake::onOutputError()
{
    if(_state >= Done)
        return;

    if(_state == Finish)
    {
        setCloseCode(Frame::Abnormal);
        complete();
        return;
    }

    onAbort();
}


void WebSocketChannel::CloseHandshake::onAbort()
{
    if(_state >= Finish)
        return;

    finish(Frame::Abnormal, 0, 0, false);

    if( isPending() )
        _shutdownError = std::make_exception_ptr( IOError("WebSocket closed") );

    complete();
}

///////////////////////////////////////////////////////////////////////
// WebSocketChannel
///////////////////////////////////////////////////////////////////////

WebSocketChannel::WebSocketChannel()
: Channel()
, _sentry(0)
, _clientMask(false)
, _maxMessageSize(1024 * 1024)
, _inputPending(false)
, _activeOutput(0)
, _outputCount(0)
, _keepAlive(*this)
, _close(*this)
, _receive(*this)
, _send(*this)
, _ping(*this)
, _pingIn(*this)
, _pongIn(*this)
, _closeIn(_close)
, _closeOut(_close)
{
    for(std::size_t i = 0; i < MaxOpcodes; ++i)
        _inputs[i] = 0;

    _inputs[Frame::Continuation] = &_receive;
    _inputs[Frame::Text]         = &_receive;
    _inputs[Frame::Binary]       = &_receive;
    _inputs[Frame::Close]        = &_closeIn;
    _inputs[Frame::Ping]         = &_pingIn;
    _inputs[Frame::Pong]         = &_pongIn;

    for(std::size_t i = 0; i < MaxOutputSlots; ++i)
        _outputQueue[i] = 0;
}


WebSocketChannel::~WebSocketChannel()
{
    if(_sentry)
        _sentry->detachAll();

    _released.disconnect();
    close();
}


std::string WebSocketChannel::getAcceptKey(const std::string& key)
{
    std::string accept(key);
    accept += "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";

    Sha1 sha1(accept.data(), accept.size());
    const std::vector<uint8_t>& digest = sha1.calc();

    std::ostringstream encoded;
    Pt::BasicTextOStream<char, char> base64(encoded, new Pt::Base64Codec());
    base64.write(reinterpret_cast<const char*>(digest.data()),
                 static_cast<std::streamsize>(digest.size()));
    base64.flush();
    return encoded.str();
}


std::string WebSocketChannel::createKey()
{
    Pt::uint8_t nonce[16];
    _random.get(nonce, sizeof(nonce));

    std::ostringstream encoded;
    Pt::BasicTextOStream<char, char> base64(encoded, new Pt::Base64Codec());
    base64.write(reinterpret_cast<const char*>(nonce),
                 static_cast<std::streamsize>(sizeof(nonce)));
    base64.flush();
    return encoded.str();
}


void WebSocketChannel::setMaxMessageSize(std::size_t maxSize)
{
    _maxMessageSize = maxSize;
    _wsbuf.setMaxMessageSize(maxSize);
}


void WebSocketChannel::setIdleTimeout(std::size_t ms)
{
    _keepAlive.setIdleTimeout(ms);
}


void WebSocketChannel::setPingInterval(std::size_t ms)
{
    _keepAlive.setPingInterval(ms);
}


void WebSocketChannel::setPingTimeout(std::size_t ms)
{
    _keepAlive.setPingTimeout(ms);
}


void WebSocketChannel::setCloseTimeout(std::size_t ms)
{
    _close.setCloseTimeout(ms);
}


void WebSocketChannel::open(Stream& stream, bool clientMask)
{
    Channel::open(stream);

    _clientMask = clientMask;
    _inputPending = false;
    _inputFailure = std::exception_ptr();
    _activeOutput = 0;
    _outputCount = 0;
    _outputFailure = std::exception_ptr();

    if( std::streambuf* sb = stream.buffer() )
        _wsbuf.reset(*sb);
    else
        _wsbuf.reset();

    _wsbuf.setMasking( ! clientMask );
    _wsbuf.setMaxMessageSize(_maxMessageSize);

    stream.inputReady() += Pt::slot(*this, &WebSocketChannel::onInput);
    stream.outputReady() += Pt::slot(*this, &WebSocketChannel::onOutput);

    _close.open();
    _closeIn.open();
    _closeOut.open();
    _receive.open(_wsbuf);
    _send.open();
    _ping.open();
    _autoPing.open();
    _pong.open();
    _pingIn.open();
    _pongIn.open();

    if( System::EventLoop* loop = stream.loop() )
    {
        _keepAlive.attach(*loop);
        _close.attach(*loop);
    }

    _keepAlive.start();
}


void WebSocketChannel::beginSend(bool finished)
{
    _send.begin(finished);
}


WebSocketProgress WebSocketChannel::endSend()
{
    return _send.end();
}


void WebSocketChannel::beginReceive()
{
    _receive.begin();
    _keepAlive.onReceiveStarted();
}


WebSocketProgress WebSocketChannel::endReceive()
{
    return _receive.end();
}


void WebSocketChannel::beginPing(const char* payload, std::size_t n)
{
    _ping.begin(payload, n);
    _keepAlive.onPingStarted();
}


void WebSocketChannel::endPing()
{
    _ping.end();
}


void WebSocketChannel::beginShutdown(unsigned code, const std::string& reason)
{
    if( _close.isClosed() )
        throw std::logic_error("WebSocket is not open");

    if( ! _close.isIdle() )
        throw std::logic_error("WebSocket shutdown is outstanding");

    if( _close.isStopped() )
        throw std::logic_error("WebSocket already closing");

    if( ! Frame::isValidCloseCode(code) )
        throw std::invalid_argument("WebSocket close code");

    if(reason.size() > Frame::MaxControlPayload - 2
       || ! isValidUtf8(reason.data(), reason.size()))
    {
        throw std::invalid_argument("WebSocket close reason");
    }

    if(_outputFailure)
        std::rethrow_exception(_outputFailure);

    _closeOut.set(code, reason.data(), reason.size());
    beginOutput(_closeOut);
    _closeOut.begin();

    _close.begin();

    _send.stop();
    _ping.stop();
    _pingIn.stop();
    _keepAlive.stop();

    _closeIn.begin();
    beginInput();
}


void WebSocketChannel::endShutdown()
{
    _close.end();
}


void WebSocketChannel::onClose()
{
    _close.close();

    _inputPending = false;
    _inputFailure = std::exception_ptr();
    _activeOutput = 0;
    _outputCount = 0;
    _outputFailure = std::exception_ptr();

    _closeIn.close();
    _closeOut.close();
    _receive.close();
    _send.close();
    _ping.close();
    _autoPing.close();
    _pong.close();
    _pingIn.close();
    _pongIn.close();
    _keepAlive.close();
}


void WebSocketChannel::onRelease()
{
    _released.send();
}


WebSocketChannel::Input* WebSocketChannel::activeInput()
{
    if( _closeIn.wantsInput() )
        return &_closeIn;

    if( _receive.wantsInput() )
        return &_receive;

    return 0;
}


void WebSocketChannel::beginInput()
{
    if( _inputPending || ! activeInput() )
        return;

    Stream* stream = this->stream();
    if( ! stream || ! stream->isValid() )
        return;

    if( ! stream->loop() )
        return;

    stream->beginInput();
    _inputPending = true;
}


void WebSocketChannel::onInput()
{
    Stream* stream = this->stream();
    if( ! stream )
        return;

    Sentry sentry(_sentry);

    try
    {
        stream->endInput();
    }
    catch(const System::IOError&)
    {
        onInputError( std::current_exception() );
        return;
    }

    _inputPending = false;

    std::streambuf* buf = stream->buffer();
    if( ! buf || buf->in_avail() <= 0 )
    {
        onAbort();
        return;
    }

    Input* active = activeInput();
    if( ! active )
        return;

    const Frame* frame = 0;

    try
    {
        frame = _wsbuf.import();
    }
    catch(const WebSocketError& e)
    {
        _inputFailure = std::current_exception();
        active->setFailed(_inputFailure);
        _close.onProtocolError(active != &_closeIn, _inputFailure, e.code());

        if( ! sentry )
            return;

        if( active->isReady() )
            active->notify();

        return;
    }

    if(frame)
    {
        onInputFrame(*frame);

        if( ! sentry )
            return;
    }

    try
    {
        beginInput();
    }
    catch(const System::IOError&)
    {
        onInputError( std::current_exception() );
    }
}


void WebSocketChannel::onInputFrame(const Frame& frame)
{
    unsigned opcode = frame.opcode();
    Input* in = opcode < MaxOpcodes ? _inputs[opcode] : 0;
    if( ! in || in->isClosed() )
        return;

    in->onFrame(frame);
}


void WebSocketChannel::onInputError(std::exception_ptr error)
{
    _inputFailure = error;
    _inputPending = false;

    if( Input* active = activeInput() )
        active->onFailed(error);
}


void WebSocketChannel::beginOutput(Output& out)
{
    if(_outputFailure)
        return;

    if(_activeOutput)
    {
        for(std::size_t i = 0; i < _outputCount; ++i)
        {
            if(_outputQueue[i] == &out)
                return;
        }

        _outputQueue[_outputCount] = &out;
        ++_outputCount;
        return;
    }

    Stream* stream = this->stream();
    std::streambuf* buf = stream ? stream->buffer() : 0;
    if( ! buf )
        throw std::logic_error("WebSocket has no stream");

    out.write(*buf, _clientMask, _random);

    try
    {
        stream->beginOutput();
    }
    catch(const System::IOError&)
    {
        _outputFailure = std::current_exception();
        throw;
    }

    _activeOutput = &out;
}


void WebSocketChannel::onOutput()
{
    Stream* stream = this->stream();
    if( ! stream )
        return;

    Sentry sentry(_sentry);

    try
    {
        stream->endOutput();
    }
    catch(const System::IOError&)
    {
        onOutputError(_activeOutput, std::current_exception());
        return;
    }

    Output* done = _activeOutput;
    _activeOutput = 0;

    if( ! done )
        return;

    done->onSent();

    if( ! sentry || _activeOutput || _outputCount == 0 || _outputFailure )
        return;

    Output* next = _outputQueue[0];
    for(std::size_t i = 1; i < _outputCount; ++i)
        _outputQueue[i - 1] = _outputQueue[i];

    --_outputCount;

    try
    {
        beginOutput(*next);
    }
    catch(const System::IOError&)
    {
        onOutputError(next, std::current_exception());
    }
}


void WebSocketChannel::onOutputError(Output* failed, std::exception_ptr error)
{
    if( _close.isClosed() )
        return;

    Sentry sentry(_sentry);

    _activeOutput = 0;
    _outputCount = 0;
    _outputFailure = error;

    if( ! failed )
        return;

    if(failed != &_closeOut && _closeOut.isPending())
        _closeOut.open();

    failed->onFailed(error);
    if( ! sentry )
        return;

    _close.onOutputError();
}


void WebSocketChannel::onDataReceived()
{
    _keepAlive.onActivity();
    _receive.notify();
}


void WebSocketChannel::onPingReceived(const Frame& frame)
{
    _keepAlive.onActivity();

    if( _outputFailure || _activeOutput == &_pong )
        return;

    _pong.set(frame.data(), frame.size());
    if( ! _pong.isPending() )
        _pong.begin();

    try
    {
        beginOutput(_pong);
    }
    catch(const System::IOError&)
    {
        onOutputError(&_pong, std::current_exception());
    }
}


void WebSocketChannel::onPongReceived(const std::string& payload)
{
    _keepAlive.onPong();
    _pongReceived.send(payload);
}


bool WebSocketChannel::onAutoPing()
{
    if( _outputFailure || ! _ping.isIdle() || ! _autoPing.isIdle() )
        return false;

    _autoPing.begin();

    try
    {
        beginOutput(_autoPing);
    }
    catch(const System::IOError&)
    {
        onOutputError(&_autoPing, std::current_exception());
        return false;
    }

    return true;
}


void WebSocketChannel::onAbort()
{
    _close.onAbort();
}


bool WebSocketChannel::onSendClose(unsigned code)
{
    if( _outputFailure || _closeOut.isSent() || _closeOut.isClosed() )
        return false;

    if(_activeOutput == &_closeOut)
        return true;

    _closeOut.set(code, 0, 0);
    if( ! _closeOut.isPending() )
        _closeOut.begin();

    try
    {
        beginOutput(_closeOut);
    }
    catch(const System::IOError&)
    {
        onOutputError(&_closeOut, std::current_exception());
        return true;
    }

    return true;
}


bool WebSocketChannel::onCloseFinished(bool keepClose)
{
    _send.stop();
    _ping.stop();
    _pingIn.stop();
    _keepAlive.stop();
    _receive.stop();

    _closeIn.close();

    if(keepClose)
    {
        for(std::size_t i = 0; i < _outputCount; ++i)
        {
            if(_outputQueue[i] == &_closeOut)
            {
                _outputQueue[0] = &_closeOut;
                _outputCount = 1;
                return _closeOut.isPending();
            }
        }
    }

    _outputCount = 0;
    return _closeOut.isPending();
}

} // namespace Http

} // namespace Pt
