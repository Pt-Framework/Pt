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

#include <Pt/Forms/DockingLayout.h>
#include <algorithm>

namespace Pt {

namespace Forms {

DockingLayout::DockingLayout(DockMode d)
: _defaultDocking(d)
{
}


DockingLayout::~DockingLayout()
{
}


void DockingLayout::addItem(Control& control, DockMode d)
{
    add(control);

    control.setOption( DockingOption(d) );
}


void DockingLayout::removeItem(Control& control)
{
    remove(control);
}


void DockingLayout::setDockingStyle(Control& control, DockMode d)
{
    control.setOption( DockingOption(d) );

    relayout();
}


DockingLayout::DockMode DockingLayout::dockMode(const Control& item) const
{
    const DockingOption* docking = item.findOption<DockingOption>();
    return docking ? docking->value() : _defaultDocking;
}


Gfx::SizeF DockingLayout::onMeasure(const SizeLimit& limit)
{
    Base::onMeasure(limit);

    SizeLimit remaining = limit.inset( padding() );

    for( Control* item : controls() )
    {
        if( ! item->isVisible() )
            continue;

        const Spacing& itemMargin = item->margin();

        switch( dockMode(*item) )
        {
            case DockingLayout::Left:
            case DockingLayout::Right:
            {
                SizeLimit itemLimit = remaining.inset(itemMargin);
                itemLimit = itemLimit.withUnboundedWidth();

                const Gfx::SizeF& itemSize = item->measure(itemLimit);
                double width = itemSize.width() + itemMargin.leftRight();
                remaining = remaining.inset(width, 0.0);
                break;
            }

            case DockingLayout::Top:
            case DockingLayout::Bottom:
            {
                SizeLimit itemLimit = remaining.inset(itemMargin);
                itemLimit = itemLimit.withUnboundedHeight();

                const Gfx::SizeF& itemSize = item->measure(itemLimit);
                double height = itemSize.height() + itemMargin.topBottom();
                remaining = remaining.inset(0.0, height);
                break;
            }

            default:
                break;
        }
    }

    Gfx::SizeF contentSize;

    for( Control* item : controls() )
    {
        if( ! item->isVisible() )
            continue;

        if( dockMode(*item) != DockingLayout::Fill )
            continue;

        const Spacing& itemMargin = item->margin();
        SizeLimit itemLimit = remaining.inset(itemMargin);
        const Gfx::SizeF& itemSize = item->measure(itemLimit);

        double width = itemSize.width() + itemMargin.leftRight();
        double height = itemSize.height() + itemMargin.topBottom();

        if( width > contentSize.width() )
            contentSize.setWidth(width);

        if( height > contentSize.height() )
            contentSize.setHeight(height);
    }

    auto rit = controls().rbegin();
    auto rend = controls().rend();

    for( ; rit != rend; ++rit)
    {
        Control* item = *rit;

        if( ! item->isVisible() )
            continue;

        const Spacing& itemMargin = item->margin();
        const Gfx::SizeF& itemSize = item->preferredSize();

        double width = itemSize.width() + itemMargin.leftRight();
        double height = itemSize.height() + itemMargin.topBottom();

        switch( dockMode(*item) )
        {
            case DockingLayout::Left:
            case DockingLayout::Right:
                contentSize.addWidth(width);
                if( height > contentSize.height() )
                    contentSize.setHeight(height);
                break;

            case DockingLayout::Top:
            case DockingLayout::Bottom:
                if( width > contentSize.width() )
                    contentSize.setWidth(width);
                contentSize.addHeight(height);
                break;

            default:
                break;
        }
    }

    contentSize.addWidth( padding().leftRight() );
    contentSize.addHeight( padding().topBottom() );
    return contentSize;
}


void DockingLayout::onLayout(const Gfx::RectF& rect)
{
    Base::onLayout(rect);

    double posLeft   = padding().left();
    double posTop    = padding().top();
    double posRight  = rect.width() - padding().right();
    double posBottom = rect.height() - padding().bottom();
    bool hasFilled   = false;

    for( Control* item : controls() )
    {
        if( ! item->isVisible() )
            continue;

        const Spacing& itemMargin = item->margin();
        const Gfx::SizeF& preferred = item->preferredSize();

        switch( dockMode(*item) )
        {
            case DockingLayout::Fill:
                hasFilled = true;
                break;

            case DockingLayout::Left:
            {
                double width = preferred.width() + itemMargin.leftRight();
                double height = posBottom - posTop;

                onLayoutItem(*item, posLeft, posTop, width, height);
                posLeft += width;
                break;
            }

            case DockingLayout::Top:
            {
                double width = posRight - posLeft;
                double height = preferred.height() + itemMargin.topBottom();

                onLayoutItem(*item, posLeft, posTop, width, height);
                posTop += height;
                break;
            }

            case DockingLayout::Right:
            {
                double width = preferred.width() + itemMargin.leftRight();
                double height = posBottom - posTop;

                posRight -= width;
                onLayoutItem(*item, posRight, posTop, width, height);
                break;
            }

            case DockingLayout::Bottom:
            {
                double width = posRight - posLeft;
                double height = preferred.height() + itemMargin.topBottom();

                posBottom -= height;
                onLayoutItem(*item, posLeft, posBottom, width, height);
                break;
            }

            default:
                break;
        }
    }

    if( ! hasFilled )
        return;

    double fillWidth = posRight - posLeft;
    double fillHeight = posBottom - posTop;

    for( Control* item : controls() )
    {
        if( ! item->isVisible() )
            continue;

        if( dockMode(*item) != DockingLayout::Fill )
            continue;

        onLayoutItem(*item, posLeft, posTop, fillWidth, fillHeight);
    }
}


void DockingLayout::onLayoutItem(Control& item, double x, double y,
                                 double width, double height)
{
    const Spacing& itemMargin = item.margin();

    Gfx::PointF pos( x + itemMargin.left(),
                     y + itemMargin.top() );

    double itemWidth = std::max(0.0, width - itemMargin.leftRight());
    double itemHeight = std::max(0.0, height - itemMargin.topBottom());

    Gfx::SizeF itemSize(itemWidth, itemHeight);
    itemSize = item.layoutSize(itemSize);

    item.move(pos);
    item.resize(itemSize);
}

} // namespace

} // namespace
