/* Copyright (C) 2016 Marc Boris Duerner
   Copyright (C) 2016 Laurentiu-Gheorghe Crisan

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

#include <Pt/Forms/ScrollView.h>
#include <algorithm>

namespace Pt {

namespace Forms {

ScrollView::ScrollView()
: _hasScrollBars(true)
, _control(0)
, _scrollBarX(ScrollBar::Horizontal)
, _scrollBarY(ScrollBar::Vertical)
{
    _scrollBarX.changed() += Pt::slot(*this, &ScrollView::onScrollBarX);
    _scrollBarY.changed() += Pt::slot(*this, &ScrollView::onScrollBarY);

    _scrollLayout.scrolledX() += Pt::slot(*this, &ScrollView::onScrolledX);
    _scrollLayout.scrolledY() += Pt::slot(*this, &ScrollView::onScrolledY);

    add(_scrollLayout);
    add(_scrollBarX);
    add(_scrollBarY);
}


ScrollView::~ScrollView()
{
}


void ScrollView::setScrollBars(bool hasScrollBars)
{
    _hasScrollBars = hasScrollBars;

    relayout();
}


void ScrollView::setContent(Control& control)
{
    if(_control)
        _scrollLayout.removeItem(*_control);

    _scrollLayout.addItem(control);
    _control = &control;
}


void ScrollView::setFitContent(bool horizontal, bool vertical)
{
    _scrollLayout.setFitContent(horizontal, vertical);
}


void ScrollView::scrollX(double xpos)
{
    _scrollLayout.scrollX(xpos);
}


void ScrollView::scrollY(double ypos)
{
    _scrollLayout.scrollY(ypos);
}


double ScrollView::maximumX() const
{
    return _scrollLayout.maximumX();
}


double ScrollView::maximumY() const
{
    return _scrollLayout.maximumY();
}


void ScrollView::onScrollBarX(double pos)
{
    _scrollLayout.scrollX(pos);
}


void ScrollView::onScrollBarY(double pos)
{
    _scrollLayout.scrollY(pos);
}


void ScrollView::onScrolledX(double n)
{
    _scrollBarX.setPosition(n);
}


void ScrollView::onScrolledY(double n)
{
    _scrollBarY.setPosition(n);
}


Gfx::SizeF ScrollView::onMeasure(const SizeLimit& limit)
{
    Base::onMeasure(limit);

    _scrollLayout.measure(limit);

    bool hasBoundedAxis = limit.hasMaximumWidth() || limit.hasMaximumHeight();
    if( ! _hasScrollBars || ! hasBoundedAxis )
        return Gfx::SizeF( _scrollLayout.maximumX(), _scrollLayout.maximumY() );

    bool needBarX = false;
    bool needBarY = false;
    double barWidth = 0.0;
    double barHeight = 0.0;

    for(int pass = 0; pass < 2; ++pass)
    {
        bool wantBarX = needBarX;
        if( ! wantBarX && limit.hasMaximumWidth() )
        {
            double availableWidth = std::max(0.0, limit.maximumWidth() - barWidth);
            wantBarX = _scrollLayout.maximumX() > availableWidth + Gfx::FloatNearlyZero;
        }

        bool wantBarY = needBarY;
        if( ! wantBarY && limit.hasMaximumHeight() )
        {
            double availableHeight = std::max(0.0, limit.maximumHeight() - barHeight);
            wantBarY = _scrollLayout.maximumY() > availableHeight + Gfx::FloatNearlyZero;
        }

        if(wantBarX == needBarX && wantBarY == needBarY)
            break;

        if(wantBarX && ! needBarX)
            barHeight = _scrollBarX.measure( SizeLimit::unbounded() ).height();

        if(wantBarY && ! needBarY)
            barWidth = _scrollBarY.measure( SizeLimit::unbounded() ).width();

        needBarX = wantBarX;
        needBarY = wantBarY;

        SizeLimit viewportLimit = limit.inset(barWidth, barHeight);
        _scrollLayout.measure(viewportLimit);
    }

    double totalWidth = _scrollLayout.maximumX() + barWidth;
    double totalHeight = _scrollLayout.maximumY() + barHeight;
    return Gfx::SizeF(totalWidth, totalHeight);
}


void ScrollView::onLayout(const Gfx::RectF& rect)
{
    Base::onLayout(rect);

    double totalWidth = rect.width();
    double totalHeight = rect.height();
    bool needBarX = false;
    bool needBarY = false;
    double barWidth = 0.0;
    double barHeight = 0.0;

    if(_hasScrollBars)
    {
        for(int pass = 0; pass < 2; ++pass)
        {
            double availableWidth = std::max(0.0, totalWidth - barWidth);
            double availableHeight = std::max(0.0, totalHeight - barHeight);

            bool wantBarX = needBarX || (_scrollLayout.maximumX() > availableWidth + Gfx::FloatNearlyZero);
            bool wantBarY = needBarY || (_scrollLayout.maximumY() > availableHeight + Gfx::FloatNearlyZero);

            if(wantBarX == needBarX && wantBarY == needBarY)
                break;

            if(wantBarX && ! needBarX)
                barHeight = _scrollBarX.measure( SizeLimit::unbounded() ).height();

            if(wantBarY && ! needBarY)
                barWidth = _scrollBarY.measure( SizeLimit::unbounded() ).width();

            needBarX = wantBarX;
            needBarY = wantBarY;
        }
    }

    double viewportWidth = std::max(0.0, totalWidth - barWidth);
    double viewportHeight = std::max(0.0, totalHeight - barHeight);

    _scrollBarX.show(needBarX);
    _scrollBarY.show(needBarY);

    _scrollLayout.move( Gfx::PointF(0, 0) );
    _scrollLayout.resize( Gfx::SizeF(viewportWidth, viewportHeight) );

    if(needBarX)
    {
        Gfx::SizeF barSize = _scrollBarX.layoutSize( Gfx::SizeF(viewportWidth, totalHeight) );
        _scrollBarX.move( Gfx::PointF(0, viewportHeight) );
        _scrollBarX.resize(barSize);
    }

    if(needBarY)
    {
        Gfx::SizeF barSize = _scrollBarY.layoutSize( Gfx::SizeF(totalWidth, viewportHeight) );
        _scrollBarY.move( Gfx::PointF(viewportWidth, 0) );
        _scrollBarY.resize(barSize);
    }

    double horizontalRange = std::max(0.0, _scrollLayout.maximumX() - viewportWidth);
    onLayoutScrollBar(_scrollBarX, horizontalRange);

    double verticalRange = std::max(0.0, _scrollLayout.maximumY() - viewportHeight);
    onLayoutScrollBar(_scrollBarY, verticalRange);
}


void ScrollView::onLayoutScrollBar(ScrollBar& sb, double maxRange)
{
    double oldPos = sb.position();
    double oldMax = sb.maximumPosition();

    // TODO: setRange might cause a scroll
    sb.setRange(0, maxRange);

    if(oldMax > 0 && sb.maximumPosition() > 0)
    {
        double relPos = oldPos / oldMax;
        double newPos = maxRange * relPos;

        sb.setPosition(newPos);
    }
}

} // namespace

} // namespace
