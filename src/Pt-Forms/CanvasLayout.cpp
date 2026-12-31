/* Copyright (C) 2025 Marc Boris Duerner 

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

#include <Pt/Forms/CanvasLayout.h>

namespace Pt {

namespace Forms {

CanvasLayout::CanvasLayout()
{
}


CanvasLayout::~CanvasLayout()
{
}


void CanvasLayout::addItem(Control& control, const LayoutParams& params)
{
    if(control.parent() != this)
        add(control);

    _items[&control] = params;
    relayout();
}


void CanvasLayout::addItem(Control& control, 
                           const Gfx::PointF& pos,
                           const Gfx::SizeF& size)
{
    addItem( control, LayoutParams(pos, size) );
}


void CanvasLayout::removeItem(Control& control)
{
    remove(control);
}


void CanvasLayout::onRemoveControl(Control& control)
{
    Base::onRemoveControl(control);

    _items.erase(&control);
}


Gfx::SizeF CanvasLayout::onMeasure(const SizeLimit& limit)
{
    Base::onMeasure(limit);

    Gfx::SizeF contentSize;

    for( const auto& entry : _items )
    {
        Control* item = entry.first;
        if( ! item->isVisible() )
            continue;

        const LayoutParams& params = entry.second;
        bool hasExplicitSize = ! params.size().isEmpty();

        SizeLimit itemLimit = SizeLimit::unbounded();
        if(hasExplicitSize)
            itemLimit = SizeLimit::exactly( params.size() );

        const Gfx::SizeF& measured = item->measure(itemLimit);
        Gfx::SizeF itemSize = hasExplicitSize ? params.size() : measured;

        double right = params.position().x() + itemSize.width();
        double bottom = params.position().y() + itemSize.height();

        if( right > contentSize.width() )
            contentSize.setWidth(right);

        if( bottom > contentSize.height() )
            contentSize.setHeight(bottom);
    }

    contentSize.addWidth( padding().leftRight() );
    contentSize.addHeight( padding().topBottom() );
    return contentSize;
}


void CanvasLayout::onLayout(const Gfx::RectF& rect)
{
    Base::onLayout(rect);

    for( const auto& entry : _items )
    {
        Control* item = entry.first;
        if( ! item->isVisible() )
            continue;

        const LayoutParams& params = entry.second;

        Gfx::PointF pos( params.position().x() + padding().left(),
                         params.position().y() + padding().top() );

        bool hasExplicitSize = ! params.size().isEmpty();
        Gfx::SizeF itemSize = hasExplicitSize ? params.size()
                                              : item->preferredSize();

        item->move(pos);
        item->resize(itemSize);
    }
}

} // namespace

} // namespace
