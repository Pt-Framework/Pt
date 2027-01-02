/* Copyright (C) 2026 by Marc Boris Duerner
   SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
*/

#include <Pt/Http/WebSocketSession.h>
#include <Pt/Http/WebSocketService.h>
#include <Pt/Http/HttpError.h>
#include <Pt/Http/Reply.h>
#include <Pt/Http/Stream.h>
#include <Pt/System/IOError.h>
#include <Pt/SmartPtr.h>
#include "WebSocketImpl.h"
#include <Pt/Http/Message.h>

#include <stdexcept>

namespace Pt {

namespace Http {

namespace {

std::string selectedProtocol(const Reply& reply)
{
    const MessageHeader::FieldIterator field =
        reply.header().field("Sec-WebSocket-Protocol");
    if(field == reply.header().end() || field->empty())
        return std::string();

    MessageHeader::ValueIterator it = field->begin();
    const MessageHeader::Value protocol = *it;
    ++it;
    if(it != field->end())
        throw HttpError("WebSocket protocol is not one value");

    return std::string(protocol.data(), protocol.size());
}

}


WebSocketSession::WebSocketSession(WebSocketService& service,
                                   Stream& stream,
                                   const Reply& reply)
: Channel()
, Connectable()
, _service(&service)
, _impl(0)
, _protocol(selectedProtocol(reply))
{
    Pt::AutoPtr<WebSocketImpl> impl( new WebSocketImpl() );

    impl->setMaxMessageSize(_service->maxMessageSize());
    impl->setIdleTimeout(_service->idleTimeout());
    impl->setPingInterval(_service->pingInterval());
    impl->setPingTimeout(_service->pingTimeout());
    impl->setCloseTimeout(_service->closeTimeout());

    impl->inputReady() += Pt::slot(*this, &WebSocketSession::onInputReady);
    impl->outputReady() += Pt::slot(*this, &WebSocketSession::onOutputReady);
    impl->pingReady() += Pt::slot(*this, &WebSocketSession::onPingReady);
    impl->shutdownReady() += Pt::slot(*this, &WebSocketSession::onShutdownReady);
    impl->peerClosed() += Pt::slot(*this, &WebSocketSession::onPeerClosed);
    impl->pong() += Pt::slot(*this, &WebSocketSession::onPong);

    openStream(stream);
    impl->open(stream, false);

    _service->addSession();
    _impl = impl.release();
}


WebSocketSession::~WebSocketSession()
{
    delete _impl;
    _service->removeSession();
}


System::EventLoop* WebSocketSession::loop() const
{
    Stream* s = stream();
    return s ? s->loop() : 0;
}


WebSocketMessage& WebSocketSession::incoming()
{
    return _impl->incoming();
}


WebSocketMessage& WebSocketSession::outgoing()
{
    return _impl->outgoing();
}


void WebSocketSession::beginSend(bool finished)
{
    _impl->beginSend(finished);
}


WebSocketProgress WebSocketSession::endSend()
{
    return _impl->endSend();
}


void WebSocketSession::beginReceive()
{
    _impl->beginReceive();
}


WebSocketProgress WebSocketSession::endReceive()
{
    return _impl->endReceive();
}


void WebSocketSession::beginPing(const char* payload, std::size_t n)
{
    _impl->beginPing(payload, n);
}


void WebSocketSession::endPing()
{
    _impl->endPing();
}


void WebSocketSession::beginShutdown(unsigned code, const std::string& reason)
{
    _impl->beginShutdown(code, reason);
}


void WebSocketSession::endShutdown()
{
    _impl->endShutdown();
}


unsigned WebSocketSession::closeCode() const
{
    return _impl->closeCode();
}


const std::string& WebSocketSession::closeReason() const
{
    return _impl->closeReason();
}


void WebSocketSession::onCloseStream()
{
    _impl->close();
    _closed.send(*this);
}


void WebSocketSession::onInputReady()
{
    try
    {
        _inputReady.send(*this);
    }
    catch(const System::IOError&)
    {
        close();
    }
}


void WebSocketSession::onOutputReady()
{
    try
    {
        _outputReady.send(*this);
    }
    catch(const System::IOError&)
    {
        close();
    }
}


void WebSocketSession::onPingReady()
{
    try
    {
        _pingReady.send(*this);
    }
    catch(const System::IOError&)
    {
        close();
    }
}


void WebSocketSession::onShutdownReady()
{
    try
    {
        _shutdownReady.send(*this);
    }
    catch(const System::IOError&)
    {}

    close();
}


void WebSocketSession::onPeerClosed()
{
    try
    {
        _peerClosed.send(*this);
    }
    catch(...)
    {
        close();
        throw;
    }

    close();
}


void WebSocketSession::onPong(const std::string& payload)
{
    _pong.send(*this, payload);
}

} // namespace Http

} // namespace Pt
