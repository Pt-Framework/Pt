/* Copyright (C) 2015 Marc Boris Duerner
   Copyright (C) 2015 Laurentiu-Gheorghe Crisan

  This library is free software; you can redistribute it and/or
  modify it under the terms of the GNU Lesser General Public
  License as published by the Free Software Foundation; either
  version 2.1 of the License, or (at your option) any later version.

  As a special exception, you may use this file as part of a free
  software library without restriction. Specifically, if other files
  instantiate templates or use macros or inline functions from this
  file, or you compile this file and link it with other files to
  produce an executable, this file does not by itself cause the
  resulting executable to be covered by the GNU General Public
  License. This exception does not however invalidate any other
  reasons why the executable file might be covered by the GNU Library
  General Public License.

  This library is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
  Lesser General Public License for more details.

  You should have received a copy of the GNU Lesser General Public
  License along with this library; if not, write to the Free Software
  Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston,
  MA 02110-1301 USA
*/

#include <Pt/Forms/ScrollLayout.h>
#include <Pt/Forms/PaintContext.h>

namespace Pt {

namespace Forms {

ScrollLayout::ScrollLayout()
: _fitX(false)
, _fitY(false)
, _scrollByX(0)
, _scrollByY(0)
, _enableX(true)
, _enableY(true)
, _maxX(0)
, _maxY(0)
{
    //setAcceptInput(true);
}


ScrollLayout::~ScrollLayout()
{
}


void ScrollLayout::addItem(Control& control)
{
    add(control);
}


void ScrollLayout::removeItem(Control& control)
{
    remove(control);
}


void ScrollLayout::enableScrolling(bool scrollX, bool scrollY)
{
    _enableX = scrollX;
    _enableY = scrollY;
}


double ScrollLayout::maximumX() const
{
    return _maxX;
}


double ScrollLayout::maximumY() const
{
    return _maxY;
}


void ScrollLayout::scrollX(double posX)
{
    double xpos = scaling().align(posX);

    double maxPosX = _maxX - size().width();

    if( xpos > maxPosX  )
        xpos = maxPosX;

    if(xpos < 0)
        xpos = 0;

    double delta = xpos - _scrollPos.x();

    _scrollByX += delta;

    _scrollPos.setX(xpos);
    _scrolledX.send(xpos);

    relayout();
}


void ScrollLayout::scrollY(double posY)
{
    double ypos = scaling().align(posY);

    double maxPosY = _maxY - size().height();

    if( ypos > maxPosY  )
        ypos = maxPosY;

    if(ypos < 0)
        ypos = 0;

    double delta = ypos - _scrollPos.y();

    _scrollByY += delta;

    _scrollPos.setY(ypos);
    _scrolledY.send(ypos);

    relayout();
}


double ScrollLayout::scrollPosX() const
{
    return _scrollPos.x();
}


double ScrollLayout::scrollPosY() const
{
    return _scrollPos.y();
}


Pt::Signal<double>& ScrollLayout::scrolledX()
{
    return _scrolledX;
}


Pt::Signal<double>& ScrollLayout::scrolledY()
{
    return _scrolledY;
}


void ScrollLayout::setFitContent(bool horizontal, bool vertical)
{
    _fitX = horizontal;
    _fitY = vertical;

    relayout();
}


Gfx::SizeF ScrollLayout::onMeasure(const SizeLimit& limit)
{
    Base::onMeasure(limit);

    SizeLimit itemLimit = limit;

    if( ! _fitX )
    {
        itemLimit = itemLimit.withUnboundedWidth();
        itemLimit = itemLimit.withMinimumWidth( limit.minimumWidth() );
    }

    if( ! _fitY )
    {
        itemLimit = itemLimit.withUnboundedHeight();
        itemLimit = itemLimit.withMinimumHeight( limit.minimumHeight() );
    }

    for( Control* item : controls() )
    {
        if( ! item->isVisible() )
            continue;

        item->measure(itemLimit);
    }

    double maxWidth = 0;
    double maxHeight = 0;

    for(size_t i = 0; i < controls().size(); ++i)
    {
        Control* control = controls().at(i);
        if( ! control->isVisible() )
            continue;

        const Gfx::PointF& itemPos = control->position();
        const Gfx::SizeF& itemSize = control->preferredSize();

        double itemRight = itemPos.x() + itemSize.width() + _scrollPos.x() - _scrollByX;
        double itemBottom = itemPos.y() + itemSize.height() + _scrollPos.y() - _scrollByY;

        if(itemRight > maxWidth)
            maxWidth = itemRight;

        if(itemBottom > maxHeight)
            maxHeight = itemBottom;
    }

    _maxX = maxWidth;
    _maxY = maxHeight;

    if( _fitX && limit.hasMaximumWidth() )
        _maxX = std::min( _maxX, limit.maximumWidth() );

    if( _fitY && limit.hasMaximumHeight() )
        _maxY = std::min( _maxY, limit.maximumHeight() );

    return Gfx::SizeF(_maxX, _maxY);
}


void ScrollLayout::onLayout(const Gfx::RectF& rect)
{
    Base::onLayout(rect);

    std::vector<Control*>::const_iterator it;
    for(it = controls().begin() ; it != controls().end(); ++it)
    {
        Control* control = *it;
        if( ! control->isVisible() )
            continue;

        Gfx::PointF pos = control->position();
        pos.subX(_scrollByX);
        pos.subY(_scrollByY);

        control->move(pos);
        control->resize( control->preferredSize() );
    }

    _scrollByX = 0;
    _scrollByY = 0;
}


bool ScrollLayout::onMouseEvent(const MouseEvent& ev)
{
    return Base::onMouseEvent(ev);
}


bool ScrollLayout::onTouchEvent(const TouchEvent& ev)
{
    return Base::onTouchEvent(ev);
}


bool ScrollLayout::onScrollEvent(const ScrollEvent& ev)
{
    // TODO: call base class if new event propagation is implemented
    //Base::onScrollEvent(ev);

    if(ev.wheel() == ScrollEvent::Horizontal)
    {
        if(_enableX)
        {
            double deltaX = _scrollPos.x() - ev.delta();
            scrollX(deltaX);
        }
    }

    if(ev.wheel() == ScrollEvent::Vertical)
    {
        if(_enableY)
        {
            double deltaY = _scrollPos.y() - ev.delta();
            scrollY(deltaY);
        }
    }

    return true;
}

} // namespace

} // namespace
