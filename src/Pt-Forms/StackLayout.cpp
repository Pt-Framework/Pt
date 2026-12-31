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
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
  Lesser General Public License for more details.

  You should have received a copy of the GNU Lesser General Public
  License along with this library; if not, write to the Free Software
  Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, 
  MA 02110-1301 USA
*/

#include <Pt/Forms/StackLayout.h>
#include <algorithm>

namespace Pt {

namespace Forms {

StackLayout::StackLayout()
: _current(NoIndex)
{
}


StackLayout::~StackLayout()
{
}


void StackLayout::addItem(Control& control)
{
    if(control.parent() == this)
        return;

    _controls.push_back(&control);

    control.show(false);
    add(control);
}


void StackLayout::removeItem(Control& control)
{
    remove(control);
}


void StackLayout::onRemoveControl(Control& control)
{
    Base::onRemoveControl(control);

    auto it = std::find(_controls.begin(), _controls.end(), &control);
    if( it == _controls.end() )
        return;

    std::size_t n = std::distance(_controls.begin(), it);
    if(_current == n)
    {
        _current = NoIndex;
    }
    else if(_current != NoIndex && n < _current)
    {
        --_current;
    }

    _controls.erase(it);
    _controlRemoved.send(n);
}


bool StackLayout::empty() const
{
    return _controls.empty();
}


std::size_t StackLayout::size() const
{
    return _controls.size();
}


Control* StackLayout::controlAt(std::size_t n) const
{
    if( n >= _controls.size() )
        return 0;

    return _controls.at(n);
}


std::size_t StackLayout::indexOf(Control& control) const
{
    auto it = std::find(_controls.begin(), _controls.end(), &control);

    return it != _controls.end() ? std::distance(_controls.begin(), it)
                                 : NoIndex;
}


std::size_t StackLayout::current() const
{
    return _current;
}


void StackLayout::setCurrent(std::size_t n)
{
    if( n >= _controls.size() || n == _current )
        return;

    if(_current != NoIndex)
        _controls.at(_current)->show(false);

    _current = n;
    _controls.at(_current)->show(true);

    _currentChanged.send(n);
}


Gfx::SizeF StackLayout::onMeasure(const SizeLimit& limit)
{
    Base::onMeasure(limit);

    SizeLimit innerLimit = limit.inset( padding() );
    Gfx::SizeF contentSize;

    for( Control* item : _controls )
    {
        const Spacing& itemMargin = item->margin();
        SizeLimit itemLimit = innerLimit.inset(itemMargin);

        const Gfx::SizeF& itemSize = item->measure(itemLimit);
        double width = itemSize.width() + itemMargin.leftRight();
        double height = itemSize.height() + itemMargin.topBottom();

        if( width > contentSize.width() )
            contentSize.setWidth(width);

        if( height > contentSize.height() )
            contentSize.setHeight(height);
    }

    contentSize.addWidth( padding().leftRight() );
    contentSize.addHeight( padding().topBottom() );
    return contentSize;
}


void StackLayout::onLayout(const Gfx::RectF& rect)
{
    Base::onLayout(rect);

    Control* item = controlAt(_current);
    if( ! item )
        return;

    double innerWidth = rect.width() - padding().leftRight();
    double innerHeight = rect.height() - padding().topBottom();
    const Spacing& itemMargin = item->margin();

    Gfx::PointF pos( padding().left() + itemMargin.left(),
                     padding().top() + itemMargin.top() );

    double itemWidth = std::max(0.0, innerWidth - itemMargin.leftRight());
    double itemHeight = std::max(0.0, innerHeight - itemMargin.topBottom());

    Gfx::SizeF itemSize(itemWidth, itemHeight);
    itemSize = item->layoutSize(itemSize);

    item->move(pos);
    item->resize(itemSize);
}

} // namespace

} // namespace
