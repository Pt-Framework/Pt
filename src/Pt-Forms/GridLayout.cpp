/* Copyright (C) 2017 Marc Boris Duerner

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

#include <Pt/Forms/GridLayout.h>
#include <algorithm>
#include <cmath>

namespace Pt {

namespace Forms {

GridLayout::GridLayout(Orientation o, std::size_t span)
: _orientation(o)
, _span(span)
{
}


GridLayout::~GridLayout()
{
}


void GridLayout::setOrientation(Orientation o, std::size_t span)
{
    _orientation = o;
    _span = span;

    relayout();
}


void GridLayout::addItem(Control& control)
{
    add(control);
}


void GridLayout::removeItem(Control& control)
{
    remove(control);
}


Gfx::SizeF GridLayout::onMeasure(const SizeLimit& limit)
{
    Base::onMeasure(limit);

    SizeLimit innerLimit = limit.inset( padding() );
    SizeLimit childLimit = innerLimit.withMinimumWidth(0.0);
    childLimit = childLimit.withMinimumHeight(0.0);

    Gfx::SizeF cellSize;
    std::size_t visibleCount = 0;

    for( Control* item : controls() )
    {
        if( ! item->isVisible() )
            continue;

        ++visibleCount;

        const Spacing& itemMargin = item->margin();
        SizeLimit itemLimit = childLimit.inset(itemMargin);
        const Gfx::SizeF& itemSize = item->measure(itemLimit);

        double width = itemSize.width() + itemMargin.leftRight();
        double height = itemSize.height() + itemMargin.topBottom();

        if( width > cellSize.width() )
            cellSize.setWidth(width);

        if( height > cellSize.height() )
            cellSize.setHeight(height);
    }

    if(visibleCount == 0)
        return Gfx::SizeF( padding().leftRight(), padding().topBottom() );

    std::size_t span = onMeasureSpan(visibleCount, cellSize, innerLimit);
    if(span == 0)
        return Gfx::SizeF( padding().leftRight(), padding().topBottom() );

    std::size_t columns = 0;
    std::size_t rows = 0;

    switch(_orientation)
    {
        default:
        case Vertical:
        {
            columns = span;
            rows = (visibleCount + columns - 1) / columns;

            if( ! innerLimit.hasMaximumWidth() && innerLimit.hasMaximumHeight() && cellSize.height() > 0 )
            {
                std::size_t maxRows = static_cast<std::size_t>( innerLimit.maximumHeight() / cellSize.height() );
                if(maxRows > 0 && rows > maxRows)
                {
                    rows = maxRows;
                    columns = (visibleCount + rows - 1) / rows;
                }
            }
            break;
        }

        case Horizontal:
        {
            rows = span;
            columns = (visibleCount + rows - 1) / rows;

            if( ! innerLimit.hasMaximumHeight() && innerLimit.hasMaximumWidth() && cellSize.width() > 0 )
            {
                std::size_t maxColumns = static_cast<std::size_t>( innerLimit.maximumWidth() / cellSize.width() );
                if(maxColumns > 0 && columns > maxColumns)
                {
                    columns = maxColumns;
                    rows = (visibleCount + columns - 1) / columns;
                }
            }
            break;
        }
    }

    double totalWidth = columns * cellSize.width() + padding().leftRight();
    double totalHeight = rows * cellSize.height() + padding().topBottom();
    return Gfx::SizeF(totalWidth, totalHeight);
}


std::size_t GridLayout::onMeasureSpan(std::size_t visibleCount,
                                      const Gfx::SizeF& cellSize,
                                      const SizeLimit& innerLimit) const
{
    if(_span > 0)
        return _span;

    bool vertical = (_orientation != Horizontal);
    double cellExtent = vertical ? cellSize.width() : cellSize.height();
    if(cellExtent <= 0.0)
        return 0;

    bool hasExact = vertical ? innerLimit.hasExactWidth() : innerLimit.hasExactHeight();
    bool hasMax = vertical ? innerLimit.hasMaximumWidth() : innerLimit.hasMaximumHeight();
    double maxExtent = vertical ? innerLimit.maximumWidth() : innerLimit.maximumHeight();

    if(hasExact)
    {
        Gfx::SizeF exactSize( innerLimit.maximumWidth(), innerLimit.maximumHeight() );
        return onLayoutSpan(visibleCount, cellSize, exactSize);
    }

    double root = std::sqrt( static_cast<double>(visibleCount) );
    std::size_t preferred = static_cast<std::size_t>(root + 0.5);
    preferred = std::max<std::size_t>(1, preferred);

    if( ! hasMax )
        return preferred;

    std::size_t maxSpan = static_cast<std::size_t>(maxExtent / cellExtent);
    std::size_t span = std::min(preferred, maxSpan);
    return std::max<std::size_t>(1, span);
}


std::size_t GridLayout::onLayoutSpan(std::size_t visibleCount,
                                     const Gfx::SizeF& cellSize,
                                     const Gfx::SizeF& innerSize) const
{
    if(_span > 0)
        return _span;

    bool vertical = (_orientation != Horizontal);
    double cellExtent = vertical ? cellSize.width() : cellSize.height();
    if(cellExtent <= 0.0)
        return 1;

    double innerExtent = vertical ? innerSize.width() : innerSize.height();
    std::size_t maxSpan = static_cast<std::size_t>(innerExtent / cellExtent);
    std::size_t span = std::min(visibleCount, maxSpan);
    return std::max<std::size_t>(1, span);
}


void GridLayout::onLayout(const Gfx::RectF& rect)
{
    Base::onLayout(rect);

    Gfx::SizeF cellSize;
    std::size_t visibleCount = 0;

    for( Control* item : controls() )
    {
        if( ! item->isVisible() )
            continue;

        ++visibleCount;

        const Spacing& itemMargin = item->margin();
        const Gfx::SizeF& itemSize = item->preferredSize();

        double width = itemSize.width() + itemMargin.leftRight();
        double height = itemSize.height() + itemMargin.topBottom();

        if( width > cellSize.width() )
            cellSize.setWidth(width);

        if( height > cellSize.height() )
            cellSize.setHeight(height);
    }

    if(visibleCount == 0)
        return;

    double innerWidth = std::max(0.0, rect.width() - padding().leftRight());
    double innerHeight = std::max(0.0, rect.height() - padding().topBottom());
    Gfx::SizeF innerSize(innerWidth, innerHeight);

    std::size_t span = onLayoutSpan(visibleCount, cellSize, innerSize);

    switch(_orientation)
    {
        default:
        case Vertical:
            onLayoutVertical(cellSize, span, innerWidth);
            break;

        case Horizontal:
            onLayoutHorizontal(cellSize, span, innerHeight);
            break;
    }
}


void GridLayout::onLayoutVertical(const Gfx::SizeF& cellSize,
                                  std::size_t columns,
                                  double innerWidth)
{
    double gridWidth = cellSize.width() * columns;
    double offset = std::max(0.0, innerWidth - gridWidth) / 2;
    double startX = padding().left() + scaling().align(offset);

    double itemX = startX;
    double itemY = padding().top();
    std::size_t column = 0;

    for( Control* item : controls() )
    {
        if( ! item->isVisible() )
            continue;

        const Gfx::SizeF& itemSize = item->preferredSize();
        double dx = ( cellSize.width() - itemSize.width() ) / 2;
        double dy = ( cellSize.height() - itemSize.height() ) / 2;

        Gfx::PointF pos(itemX + dx, itemY + dy);
        item->move(pos);
        item->resize(itemSize);

        itemX += cellSize.width();

        if(++column == columns)
        {
            column = 0;
            itemX = startX;
            itemY += cellSize.height();
        }
    }
}


void GridLayout::onLayoutHorizontal(const Gfx::SizeF& cellSize,
                                    std::size_t rows,
                                    double innerHeight)
{
    double gridHeight = cellSize.height() * rows;
    double offset = std::max(0.0, innerHeight - gridHeight) / 2;
    double startY = padding().top() + scaling().align(offset);

    double itemX = padding().left();
    double itemY = startY;
    std::size_t row = 0;

    for( Control* item : controls() )
    {
        if( ! item->isVisible() )
            continue;

        const Gfx::SizeF& itemSize = item->preferredSize();
        double dx = ( cellSize.width() - itemSize.width() ) / 2;
        double dy = ( cellSize.height() - itemSize.height() ) / 2;

        Gfx::PointF pos(itemX + dx, itemY + dy);
        item->move(pos);
        item->resize(itemSize);

        itemY += cellSize.height();

        if(++row == rows)
        {
            row = 0;
            itemY = startY;
            itemX += cellSize.width();
        }
    }
}

} // namespace

} // namespace
