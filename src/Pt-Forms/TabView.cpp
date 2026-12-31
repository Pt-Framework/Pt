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

#include <Pt/Forms/TabView.h>
#include <Pt/Forms/Application.h>
#include <Pt/Forms/PaintContext.h>
#include <Pt/Forms/Painter.h>
#include <Pt/Gfx/Painter.h>
#include <algorithm>

namespace Pt {

namespace Forms {


//////////////////////////////////////////////////////////////////////////
// TabView
//////////////////////////////////////////////////////////////////////////

TabView::TabView()
: _current(StackLayout::NoIndex)
, _hasBackground(false)
, _hasFrame(false)
{
    _stack.controlRemoved() += Pt::slot(*this, &TabView::onControlRemoved);

    add(_stack);
}


TabView::~TabView()
{
}


std::size_t TabView::hitTab(const Gfx::PointF& pos) const
{
    if( ! _tabBarRect.contains(pos) )
        return StackLayout::NoIndex;

    for(std::size_t n = 0; n != _tabs.size(); ++n)
    {
        if( _tabs[n].geometry().contains(pos) )
            return n;
    }

    return StackLayout::NoIndex;
}


const Gfx::RectF& TabView::currentTabRect() const
{
    static const Gfx::RectF empty;

    if( _current < _tabs.size() )
        return _tabs.at(_current).geometry();

    return empty;
}


void TabView::onProcessMouseEvent(const MouseEvent& ev)
{
    if( ! acceptsInput() )
        return;

    Gfx::PointF pos = fromGlobal( ev.position() );
    if( ev.isPress() )
    {
        std::size_t current = hitTab(pos);
        if(current != StackLayout::NoIndex)
        {
            setCurrent(current);
            return;
        }
    }

    Base::onProcessMouseEvent(ev);
}


void TabView::onProcessTouchEvent(const TouchEvent& ev)
{
    if( ! acceptsInput() )
        return;

    Gfx::PointF pos = fromGlobal( ev.position() );
    if( ev.isPress() )
    {
        std::size_t current = hitTab(pos);
        if(current != StackLayout::NoIndex)
        {
            setCurrent(current);
            return;
        }
    }

    Base::onProcessTouchEvent(ev);
}


bool TabView::empty() const
{
    return _tabs.empty();
}


std::size_t TabView::size() const
{
    return _tabs.size();
}


void TabView::addTab(Control& control, const Pt::String& title)
{
    if(control.parent() == &_stack)
        return;

    TabViewItem tab;
    tab.setText(title);
    _tabs.push_back(tab);

    _stack.addItem(control);
    relayout();
}


void TabView::removeTab(std::size_t n)
{
    Control* control = _stack.controlAt(n);
    if( ! control )
        return;

    _stack.removeItem(*control);
}


std::size_t TabView::current() const
{
    return _current;
}


void TabView::setCurrent(std::size_t n)
{
    if( n >= _tabs.size() )
        return;

    if(_current == n)
        return;

    if( _current < _tabs.size() )
        _tabs.at(_current).setPressed(false);

    _tabs.at(n).setPressed(true);
    _current = n;

    repaint();
    _stack.setCurrent(n);
}


void TabView::setText(std::size_t n, const Pt::String& title)
{
    if( n >= _tabs.size() )
        return;

    _tabs.at(n).setText(title);
    relayout();
    repaint();
}


void TabView::onControlRemoved(std::size_t n)
{
    if( n >= _tabs.size() )
        return;

    if(_current == n)
        _current = StackLayout::NoIndex;
    else if(_current != StackLayout::NoIndex && n < _current)
        --_current;

    _tabs.erase(_tabs.begin() + n);
    relayout();
}


void TabView::setBackground(const Gfx::Brush& b)
{
    _styler.setBackground(b);
    _hasBackground = true;
    invalidate();
}


void TabView::setBackground(bool enable)
{
    _hasBackground = enable;
    invalidate();
}


void TabView::setContour(const Gfx::Pen& p)
{
    _styler.setContour(p);
    _hasFrame = true;
    invalidate();
}


void TabView::setFrame(bool enable)
{
    _hasFrame = enable;
    invalidate();
}


Gfx::Font TabView::font() const
{
    return _styler.font();
}


void TabView::setFont(const Gfx::Font& font)
{
    _styler.setFont(font);
    invalidate();
}


void TabView::setFontSize(std::size_t size)
{
    _styler.setFontSize(size);
    invalidate();
}


void TabView::setFontWeight(Gfx::Font::Weight weight)
{
    _styler.setFontWeight(weight);
    invalidate();
}


void TabView::setFontSlant(Gfx::Font::Slant slant)
{
    _styler.setFontSlant(slant);
    invalidate();
}


void TabView::setTextColor(const Gfx::Color& color)
{
    _styler.setTextColor(color);
    invalidate();
}


void TabView::setAccentColor(const Gfx::Color& color)
{
    _styler.setAccentColor(color);
    invalidate();
}


void TabView::setRenderer(TabViewRenderer* renderer)
{
    _styler.setRenderer(renderer);
    invalidate();
}


void TabView::onInvalidate()
{
    Base::onInvalidate();

    const StyleOptions& options = Application::instance().styleOptions();
    const Style& style = Application::instance().style();

    if( _styler.bind(style, options) )
    {
        _tabBarSize = Gfx::SizeF();
        _tabBarRect.clear();

        for( TabViewItem& tab : _tabs )
        {
            tab.setMeasuredSize( Gfx::SizeF() );
            tab.setGeometry( Gfx::RectF() );
            tab.setTextPos( Gfx::PointF() );
        }
    }

    relayout();
}


Gfx::SizeF TabView::onMeasure(const SizeLimit& limit)
{
    Base::onMeasure(limit);

    _tabBarSize = onMeasureTabs();

    SizeLimit innerLimit = limit.inset( padding() );
    const Spacing& stackMargin = _stack.margin();

    SizeLimit stackLimit = innerLimit.inset(stackMargin);
    stackLimit = stackLimit.inset( 0.0, _tabBarSize.height() );

    const Gfx::SizeF& stackSize = _stack.measure(stackLimit);

    double width = std::max( _tabBarSize.width(),
                             stackSize.width() + stackMargin.leftRight() );
    double height = _tabBarSize.height() + stackSize.height() + stackMargin.topBottom();

    return Gfx::SizeF( width + padding().leftRight(),
                       height + padding().topBottom() );
}



Gfx::SizeF TabView::onMeasureTabs()
{
    Gfx::SizeF total;

    for( TabViewItem& tab : _tabs )
    {
        Gfx::SizeF tabSize = _styler.measureTab( surface(), tab.text() );
        tabSize = scaling().align(tabSize);
        tab.setMeasuredSize(tabSize);

        total.addWidth( tabSize.width() );

        if( tabSize.height() > total.height() )
            total.setHeight( tabSize.height() );
    }

    return total;
}


void TabView::onLayout(const Gfx::RectF& rect)
{
    Base::onLayout(rect);

    double innerWidth = std::max(0.0, rect.width() - padding().leftRight());
    double innerHeight = std::max(0.0, rect.height() - padding().topBottom());

    double tabBarHeight = _tabBarSize.height();
    Gfx::PointF origin( padding().left(), padding().top() );

    Gfx::RectF tabBarRect( origin, Gfx::SizeF(innerWidth, tabBarHeight) );
    onLayoutTabs(tabBarRect);

    const Spacing& stackMargin = _stack.margin();

    Gfx::PointF stackPos( origin.x() + stackMargin.left(),
                          origin.y() + tabBarHeight + stackMargin.top() );

    double stackWidth = std::max(0.0, innerWidth - stackMargin.leftRight());
    double stackHeight = std::max(0.0, innerHeight - tabBarHeight - stackMargin.topBottom());

    Gfx::SizeF stackSize(stackWidth, stackHeight);
    stackSize = _stack.layoutSize(stackSize);

    _stack.move(stackPos);
    _stack.resize(stackSize);
}


void TabView::onLayoutTabs(const Gfx::RectF& rect)
{
    _tabBarRect = scaling().align(rect);

    Gfx::FontMetrics fontMetrics;
    const Painter* painter = _styler.textPainter( surface() );
    if(painter)
        fontMetrics = painter->fontMetrics();

    Gfx::PointF tabPos = _tabBarRect.topLeft();

    for( TabViewItem& tab : _tabs )
    {
        const Gfx::SizeF& tabSize = tab.measuredSize();

        Gfx::RectF tabRect( tabPos, Gfx::SizeF( tabSize.width(), _tabBarRect.height() ) );
        tab.setGeometry(tabRect);

        Gfx::RectF textRect = _styler.layoutTab( surface(), tabRect );
        double textY = textRect.y()
                     + ( textRect.height() - fontMetrics.height() ) / 2.0
                     + fontMetrics.ascent();

        Gfx::PointF textPos( textRect.x(), textY );
        tab.setTextPos( scaling().align(textPos) );

        tabPos.addX( tabSize.width() );
    }
}


void TabView::onPaint(PaintContext& context, const Gfx::RectF& rect)
{
    Base::onPaint(context, rect);

    TabViewState state;
    state.setEnabled( isEnabled() );
    state.setFocused( hasFocus() );

    Gfx::RectF contentRect = _stack.geometry();

    if(_hasBackground)
        onPaintBackground(context, contentRect, state);

    if(_hasFrame)
        onPaintChrome(context, contentRect, currentTabRect(), state);

    onPaintTabs(context);
}


void TabView::onPaintTabs(PaintContext& context)
{
    bool enabled = isEnabled();

    for( const TabViewItem& tab : _tabs )
    {
        TabViewItemState itemState;
        itemState.setEnabled(enabled);
        itemState.setActive( tab.isPressed() );

        _styler.renderTab( context, tab.geometry(), tab.text(), tab.textPos(), itemState );
    }
}


void TabView::onPaintBackground(PaintContext& context,
                                const Gfx::RectF& contentRect,
                                const TabViewState& state)
{
    _styler.renderBackground(context, contentRect, state);
}


void TabView::onPaintChrome(PaintContext& context,
                            const Gfx::RectF& contentRect,
                            const Gfx::RectF& activeTabRect,
                            const TabViewState& state)
{
    _styler.renderChrome(context, contentRect, activeTabRect, state);
}

} // namespace

} // namespace
