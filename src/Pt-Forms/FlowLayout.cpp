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
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
  Lesser General Public License for more details.

  You should have received a copy of the GNU Lesser General Public
  License along with this library; if not, write to the Free Software
  Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston,
  MA 02110-1301 USA
*/

#include <Pt/Forms/FlowLayout.h>
#include <Pt/Forms/PaintContext.h>

namespace Pt {

namespace Forms {

FlowLayout::FlowLayout(Direction d)
: _direction(d)
, _center(false)
, _reverse(false)
{
}


FlowLayout::~FlowLayout()
{
}


void FlowLayout::addItem(Control& control)
{
    add(control);
}


void FlowLayout::removeItem(Control& control)
{
    remove(control);
}


void FlowLayout::setDirection(Direction d)
{
    _direction = d;

    relayout();
}


void FlowLayout::setCenter(bool b)
{
    _center = b;

    relayout();
}


void FlowLayout::setReverse(bool b)
{
    _reverse = b;

    relayout();
}


Gfx::SizeF FlowLayout::onMeasure(const SizeLimit& limit)
{
    Base::onMeasure(limit);

    switch(_direction)
    {
        default:
        case Direction::Left:
        case Direction::Right:
            return onMeasureHorizontal(limit);

        case Direction::Top:
        case Direction::Bottom:
            return onMeasureVertical(limit);
    }

    return Gfx::SizeF();
}


void FlowLayout::onLayout(const Gfx::RectF& rect)
{
    Base::onLayout(rect);

    double innerWidth = rect.width() - padding().leftRight();
    double innerHeight = rect.height() - padding().topBottom();

    switch(_direction)
    {
        default:
        case Direction::Left:
        {
            double posX = padding().left();

            if(_center)
            {
                double offset = std::max(0.0, innerWidth - itemsWidth()) / 2;
                posX += scaling().align(offset);
            }

            if(_reverse)
                onLayoutHorizontal( controls().rbegin(), controls().rend(), posX, innerHeight );
            else
                onLayoutHorizontal( controls().begin(), controls().end(), posX, innerHeight );
            break;
        }

        case Direction::Right:
        {
            double totalWidth = itemsWidth();
            double posRight = rect.width() - padding().right();

            if(_center)
            {
                double offset = std::max(0.0, innerWidth - totalWidth) / 2;
                posRight -= scaling().align(offset);
            }

            double posX = posRight - totalWidth;

            if(_reverse)
                onLayoutHorizontal( controls().begin(), controls().end(), posX, innerHeight );
            else
                onLayoutHorizontal( controls().rbegin(), controls().rend(), posX, innerHeight );
            break;
        }

        case Direction::Top:
        {
            double posY = padding().top();

            if(_center)
            {
                double offset = std::max(0.0, innerHeight - itemsHeight()) / 2;
                posY += scaling().align(offset);
            }

            if(_reverse)
                onLayoutVertical( controls().rbegin(), controls().rend(), posY, innerWidth );
            else
                onLayoutVertical( controls().begin(), controls().end(), posY, innerWidth );
            break;
        }

        case Direction::Bottom:
        {
            double totalHeight = itemsHeight();
            double posBottom = rect.height() - padding().bottom();

            if(_center)
            {
                double offset = std::max(0.0, innerHeight - totalHeight) / 2;
                posBottom -= scaling().align(offset);
            }

            double posY = posBottom - totalHeight;

            if(_reverse)
                onLayoutVertical( controls().begin(), controls().end(), posY, innerWidth );
            else
                onLayoutVertical( controls().rbegin(), controls().rend(), posY, innerWidth );
            break;
        }
    }
}


Gfx::SizeF FlowLayout::onMeasureHorizontal(const SizeLimit& limit)
{
    SizeLimit innerLimit = limit.inset( padding() );
    Gfx::SizeF contentSize;

    for( Control* item : controls() )
    {
        if( ! item->isVisible() )
            continue;

        const Spacing& itemMargin = item->margin();
        SizeLimit itemLimit = innerLimit.inset(itemMargin);
        itemLimit = itemLimit.withUnboundedWidth();

        const Gfx::SizeF& itemSize = item->measure(itemLimit);
        double width = itemSize.width() + itemMargin.leftRight();
        double height = itemSize.height() + itemMargin.topBottom();

        contentSize.addWidth(width);

        if( height > contentSize.height() )
            contentSize.setHeight(height);
    }

    contentSize.addWidth( padding().leftRight() );
    contentSize.addHeight( padding().topBottom() );
    return contentSize;
}


Gfx::SizeF FlowLayout::onMeasureVertical(const SizeLimit& limit)
{
    SizeLimit innerLimit = limit.inset( padding() );
    Gfx::SizeF contentSize;

    for( Control* item : controls() )
    {
        if( ! item->isVisible() )
            continue;

        const Spacing& itemMargin = item->margin();
        SizeLimit itemLimit = innerLimit.inset(itemMargin);
        itemLimit = itemLimit.withUnboundedHeight();

        const Gfx::SizeF& itemSize = item->measure(itemLimit);
        double width = itemSize.width() + itemMargin.leftRight();
        double height = itemSize.height() + itemMargin.topBottom();

        if( width > contentSize.width() )
            contentSize.setWidth(width);

        contentSize.addHeight(height);
    }

    contentSize.addWidth( padding().leftRight() );
    contentSize.addHeight( padding().topBottom() );
    return contentSize;
}


double FlowLayout::itemsWidth() const
{
    double total = 0;

    for( Control* item : controls() )
    {
        if( ! item->isVisible() )
            continue;

        total += item->preferredSize().width();
        total += item->margin().leftRight();
    }

    return total;
}


double FlowLayout::itemsHeight() const
{
    double total = 0;

    for( Control* item : controls() )
    {
        if( ! item->isVisible() )
            continue;

        total += item->preferredSize().height();
        total += item->margin().topBottom();
    }

    return total;
}


template <typename Iter>
void FlowLayout::onLayoutHorizontal(Iter begin, Iter end, double posX, double innerHeight)
{
    for(Iter it = begin; it != end; ++it)
    {
        Control* item = *it;

        if( ! item->isVisible() )
            continue;

        const Spacing& itemMargin = item->margin();
        double width = item->preferredSize().width();
        double height = std::max(0.0, innerHeight - itemMargin.topBottom());

        Gfx::PointF pos( posX + itemMargin.left(),
                         padding().top() + itemMargin.top() );

        Gfx::SizeF itemSize(width, height);
        itemSize = item->layoutSize(itemSize);

        item->move(pos);
        item->resize(itemSize);

        posX += width + itemMargin.leftRight();
    }
}


template <typename Iter>
void FlowLayout::onLayoutVertical(Iter begin, Iter end, double posY, double innerWidth)
{
    for(Iter it = begin; it != end; ++it)
    {
        Control* item = *it;

        if( ! item->isVisible() )
            continue;

        const Spacing& itemMargin = item->margin();
        double width = std::max(0.0, innerWidth - itemMargin.leftRight());
        double height = item->preferredSize().height();

        Gfx::PointF pos( padding().left() + itemMargin.left(),
                         posY + itemMargin.top() );

        Gfx::SizeF itemSize(width, height);
        itemSize = item->layoutSize(itemSize);

        item->move(pos);
        item->resize(itemSize);

        posY += height + itemMargin.topBottom();
    }
}

} // namespace

} // namespace
