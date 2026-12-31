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

#include <Pt/Forms/ListBox.h>
#include <Pt/Forms/Application.h>
#include <Pt/Forms/PaintContext.h>
#include <Pt/Forms/Painter.h>
#include <Pt/Forms/StyleOptions.h>
#include <algorithm>

namespace Pt {

namespace Forms {

/////////////////////////////////////////////////////////////////////////////
// ListBoxItem
/////////////////////////////////////////////////////////////////////////////

ListBoxItem::ListBoxItem()
: _onClickBegin(false)
, _isHovered(false)
, _isSelectable(false)
, _isSelected(false)
, _hasBackground(false)
{
    setFocusPolicy(Control::AcceptFocus);
    setPadding(8);
}


ListBoxItem::~ListBoxItem()
{
}


bool ListBoxItem::isSelectable() const
{
    return _isSelectable;
}


void ListBoxItem::setSelectable(bool b)
{
    _isSelectable = b;

    if(_isSelected && ! _isSelectable)
        setSelected(false);
    else
        invalidate();
}


bool ListBoxItem::isSelected() const
{
    return _isSelected;
}


void ListBoxItem::setSelected(bool b)
{
    if(_isSelected == b)
        return;

    if( ! _isSelectable )
    {
        _selected.send(*this);
        return;
    }

    _isSelected = b;
    invalidate();

    _selected.send(*this);
}


const Pt::String& ListBoxItem::text() const
{
    return _text;
}


void ListBoxItem::setText(const Pt::String& text)
{
    _text = text;
    invalidate();
}


void ListBoxItem::setIcon(const Icon& icon, const Gfx::SizeF& iconSize)
{
    _icon = icon;
    _iconSize = iconSize;
    invalidate();
}


bool ListBoxItem::isHovered() const
{
    return _isHovered;
}


void ListBoxItem::click()
{
    onPressed();
    onReleased();
}


Signal<>& ListBoxItem::clicked()
{
    return _clicked;
}


Pt::Signal<ListBoxItem&>& ListBoxItem::selected()
{
    return _selected;
}


void ListBoxItem::onActionKey(const KeyEvent& kev)
{
    Base::onActionKey(kev);

    if( kev.isPress() )
        onPressed();
    else if( kev.isRelease() )
        onReleased();
}

void ListBoxItem::onShortcut(const Key& key)
{
    Base::onShortcut(key);

    onPressed();
    onReleased();
}


void ListBoxItem::onMnemonic(Pt::Char m)
{
    Base::onMnemonic(m);

    onPressed();
    onReleased();
}


void ListBoxItem::onPressed()
{
}


void ListBoxItem::onReleased()
{
    setSelected( ! _isSelected );
}


void ListBoxItem::onCanceled()
{
}


bool ListBoxItem::onEnterEvent(const EnterEvent& ev)
{
    Base::onEnterEvent(ev);

    _isHovered = true;
    invalidate();
    return true;
}


bool ListBoxItem::onLeaveEvent(const LeaveEvent& ev)
{
    Base::onLeaveEvent(ev);

    _isHovered = false;
    invalidate();
    return true;
}


bool ListBoxItem::onMouseEvent(const MouseEvent& ev)
{
    Base::onMouseEvent(ev);

    if( ev.isPress() )
    {
        _onClickBegin = true;
        onPressed();
    }
    else if( ev.isRelease() )
    {
        const Gfx::PointF& pos = ev.position();

        bool inside = pos.x() >= 0 && pos.x() <= size().width()
                   && pos.y() >= 0 && pos.y() <= size().height();

        bool isClick = _onClickBegin && inside;

        if(_onClickBegin)
            _onClickBegin = false;

        if(isClick)
            onReleased();
        else
            onCanceled();
    }

    return true;
}


bool ListBoxItem::onTouchEvent(const TouchEvent& ev)
{
    Base::onTouchEvent(ev);

    if( ev.isPress() )
    {
        _onClickBegin = true;
        onPressed();
    }
    else if( ev.isRelease() )
    {
        const Gfx::PointF& pos = ev.position();

        bool inside = pos.x() > 0 && pos.x() <= size().width()
                   && pos.y() > 0 && pos.y() <= size().height();

        bool isClick = _onClickBegin && inside;

        if(_onClickBegin)
            _onClickBegin = false;

        if(isClick)
            onReleased();
        else
            onCanceled();
    }

    return true;
}


bool ListBoxItem::onScrollEvent(const ScrollEvent& ev)
{
    if(_onClickBegin)
    {
        _onClickBegin = false;
        onCanceled();
    }

    return Base::onScrollEvent(ev);
}


void ListBoxItem::setBackground(const Gfx::Brush& b)
{
    _styler.setBackground(b);
    _hasBackground = true;
    invalidate();
}


const Gfx::Color& ListBoxItem::textColor() const
{
    return _styler.textColor();
}


void ListBoxItem::setTextColor(const Gfx::Color& color)
{
    _styler.setTextColor(color);
    invalidate();
}


Gfx::Font ListBoxItem::font() const
{
    return _styler.font();
}


void ListBoxItem::setFont(const Gfx::Font& f)
{
    _styler.setFont(f);
    invalidate();
}


void ListBoxItem::setFontSize(std::size_t size)
{
    _styler.setFontSize(size);
    invalidate();
}


void ListBoxItem::setFontWeight(Gfx::Font::Weight weight)
{
    _styler.setFontWeight(weight);
    invalidate();
}


void ListBoxItem::setFontSlant(Gfx::Font::Slant slant)
{
    _styler.setFontSlant(slant);
    invalidate();
}


void ListBoxItem::setRenderer(ListItemRenderer* renderer)
{
    _styler.setRenderer(renderer);
    invalidate();
}


void ListBoxItem::onInvalidate()
{
    Base::onInvalidate();

    const Style& style = Application::instance().style();
    const StyleOptions& options = Application::instance().styleOptions();

    if( _styler.bind(style, options) )
    {
        _picture.reset(Gfx::Image());
        _measuredIconSize = Gfx::SizeF();
        _measuredTextSize = Gfx::SizeF();
        _fontMetrics = Gfx::FontMetrics();
        _iconRect = Gfx::RectF();
        _textRect = Gfx::RectF();
        _iconPos = Gfx::PointF();
        _textPos = Gfx::PointF();
    }

    if( _icon.empty() )
    {
        _picture.reset(Gfx::Image());
    }
    else
    {
        const Gfx::SizeF scaledSize = scaling().toPhysical(_iconSize);
        const Gfx::Image& iconImage = _icon.getImage(scaledSize);
        _picture.reset(iconImage);
    }

    relayout();
}


Gfx::SizeF ListBoxItem::onMeasure(const SizeLimit& limit)
{
    Base::onMeasure(limit);

    const Painter* painter = _styler.textPainter(surface());
    if( ! painter )
    {
        _fontMetrics = Gfx::FontMetrics();
        _measuredIconSize = Gfx::SizeF();
        _measuredTextSize = Gfx::SizeF();
        return Gfx::SizeF( padding().leftRight(), padding().topBottom() );
    }

    _fontMetrics = painter->fontMetrics();

    _measuredIconSize = onMeasureIcon();
    _measuredTextSize = onMeasureText(_text);

    Gfx::SizeF contentSize = onMeasureContent(limit, _measuredIconSize, _measuredTextSize);
    Gfx::SizeF frameSize = _styler.measureFrame(surface(), contentSize);

    return Gfx::SizeF( frameSize.width() + padding().leftRight(),
                       frameSize.height() + padding().topBottom() );
}


Gfx::SizeF ListBoxItem::onMeasureIcon()
{
    if( _picture.empty() )
        return Gfx::SizeF(0, 0);

    Gfx::SizeF pictureSize = scaling().toLogical( _picture.size() );
    double w = _iconSize.isEmpty() ? pictureSize.width() : _iconSize.width();
    double h = _iconSize.isEmpty() ? pictureSize.height() : _iconSize.height();
    return Gfx::SizeF(w, h);
}


Gfx::SizeF ListBoxItem::onMeasureText(const String& text)
{
    if( text.empty() )
        return Gfx::SizeF(0, 0);

    const Painter* painter = _styler.textPainter(surface());
    if( ! painter )
        return Gfx::SizeF(0, 0);

    Gfx::TextMetrics tm = painter->textMetrics(text);
    return Gfx::SizeF(tm.advance(), _fontMetrics.height());
}


Gfx::SizeF ListBoxItem::onMeasureContent(const SizeLimit& /*limit*/,
                                         const Gfx::SizeF& iconSize,
                                         const Gfx::SizeF& textSize)
{
    return _styler.measureContent(surface(), iconSize, textSize);
}


void ListBoxItem::onLayout(const Gfx::RectF& rect)
{
    Base::onLayout(rect);

    double innerWidth = std::max(0.0, rect.width() - padding().leftRight());
    double innerHeight = std::max(0.0, rect.height() - padding().topBottom());

    Gfx::RectF contentRect( Gfx::PointF( padding().left(), padding().top() ),
                            Gfx::SizeF(innerWidth, innerHeight) );
    contentRect = scaling().align(contentRect);

    Gfx::RectF innerRect = _styler.layoutFrame(surface(), contentRect);

    Gfx::RectF iconRect;
    Gfx::RectF textRect;
    onLayoutContent(innerRect, _measuredIconSize, _measuredTextSize, _fontMetrics, iconRect, textRect);

    _iconRect = iconRect;

    if( ! _picture.empty() )
    {
        Gfx::SizeF pictureSize = scaling().toLogical( _picture.size() );
        double dx = (iconRect.width() - pictureSize.width()) / 2.0;
        double dy = (iconRect.height() - pictureSize.height()) / 2.0;
        Gfx::PointF iconPos(iconRect.x() + dx, iconRect.y() + dy);
        _iconPos = scaling().align(iconPos);
    }

    _textRect = textRect;

    if( ! _text.empty() )
    {
        double textY = textRect.y()
                     + (textRect.height() - _fontMetrics.height()) / 2.0
                     + _fontMetrics.ascent();
        Gfx::PointF textPos(textRect.x(), textY);
        _textPos = scaling().align(textPos);
    }
}


void ListBoxItem::onLayoutContent(const Gfx::RectF& innerRect,
                                   const Gfx::SizeF& iconSize,
                                   const Gfx::SizeF& textSize,
                                   const Gfx::FontMetrics& /*fm*/,
                                   Gfx::RectF& iconRect,
                                   Gfx::RectF& textRect)
{
    _styler.layoutContent(surface(), innerRect, iconSize, textSize, iconRect, textRect);
}


void ListBoxItem::onPaint(PaintContext& context, const Gfx::RectF& /*rect*/)
{
    ListItemState state = listItemState();
    onPaintBackground(context, state);
    onPaintHighlight(context, state);
    onPaintContent(context, state);
}


void ListBoxItem::onPaintBackground(PaintContext& context,
                                    const ListItemState& state)
{
    if(_hasBackground)
    {
        Gfx::RectF widgetRect( Gfx::PointF(0, 0), size() );
        _styler.renderBackground(context, widgetRect, state);
    }
}


void ListBoxItem::onPaintHighlight(PaintContext& context,
                                   const ListItemState& state)
{
    if( state.isSelected() || state.isHighlighted() )
    {
        Gfx::RectF widgetRect( Gfx::PointF(0, 0), size() );
        _styler.renderHighlight(context, widgetRect, state);
    }
}


void ListBoxItem::onPaintContent(PaintContext& context,
                                  const ListItemState& state)
{
    onPaintIcon(context, _iconRect, _picture, _iconPos, state);
    onPaintText(context, _textRect, _text, _textPos, _fontMetrics, state);
}


void ListBoxItem::onPaintIcon(PaintContext& context,
                              const Gfx::RectF& iconRect,
                              const Pixmap& picture,
                              const Gfx::PointF& iconPos,
                              const ListItemState& state)
{
    if( picture.empty() )
        return;

    _styler.renderIcon(context, iconRect, picture, iconPos, state);
}


void ListBoxItem::onPaintText(PaintContext& context,
                              const Gfx::RectF& textRect,
                              const String& text,
                              const Gfx::PointF& textPos,
                              const Gfx::FontMetrics& /*fm*/,
                              const ListItemState& state)
{
    if( text.empty() )
        return;

    _styler.renderText(context, textRect, text, textPos, state);
}


ListItemState ListBoxItem::listItemState() const
{
    ListItemState state;
    state.setEnabled( isEnabled() );
    state.setHighlighted( _isHovered );
    state.setFocused( hasFocus() );
    state.setSelected( _isSelected );
    return state;
}

/////////////////////////////////////////////////////////////////////////////
// ListBoxLayout
/////////////////////////////////////////////////////////////////////////////

ListBoxLayout::ListBoxLayout()
: FlowLayout(Direction::Top)
{
}


const std::vector<ListBoxItem*>& ListBoxLayout::selectedItems() const
{
    return _selectedItems;
}


Pt::Signal<ListBoxItem&>& ListBoxLayout::selected()
{
    return _selected;
}


void ListBoxLayout::onRemoveControl(Control& control)
{
    Base::onRemoveControl(control);

    ListBoxItem& item = static_cast<ListBoxItem&>(control);

    _selectedItems.erase( std::remove(_selectedItems.begin(),
                                      _selectedItems.end(),
                                      &item),
                          _selectedItems.end() );
}


void ListBoxLayout::onItemSelected(ListBoxItem& item)
{
    if( ! item.isSelected() )
    {
        _selectedItems.erase( std::remove(_selectedItems.begin(),
                                          _selectedItems.end(),
                                          &item),
                              _selectedItems.end() );
    }
    else
    {
        _selectedItems.push_back(&item);
    }

    _selected.send(item);
}

/////////////////////////////////////////////////////////////////////////////
// ListBox
/////////////////////////////////////////////////////////////////////////////

ListBox::ListBox()
: _layout()
, _hasBackground(true)
, _hasFrame(true)
{
    _scrollView.setContent(_layout);
    _scrollView.setFitContent(true, false);
    add(_scrollView);
}


ListBox::~ListBox()
{
}


void ListBox::setScrollBars(bool hasScrollBars)
{
    _scrollView.setScrollBars(hasScrollBars);
}


void ListBox::addItem(ListBoxItem& item)
{
    _layout.addItem(item);
    item.selected() += Pt::slot(_layout, &ListBoxLayout::onItemSelected);
}


void ListBox::removeItem(ListBoxItem& item)
{
    _layout.removeItem(item);
    item.selected() -= Pt::slot(_layout, &ListBoxLayout::onItemSelected);
}


const std::vector<ListBoxItem*>& ListBox::selectedItems() const
{
    return _layout.selectedItems();
}


Pt::Signal<ListBoxItem&>& ListBox::selected()
{
    return _layout.selected();
}


const Gfx::Brush* ListBox::background() const
{
    if( ! _hasBackground )
        return 0;

    return &_styler.background();
}


void ListBox::setBackground(const Gfx::Brush& b)
{
    _styler.setBackground(b);
    _hasBackground = true;
    invalidate();
}


void ListBox::setBackground(bool b)
{
    _hasBackground = b;
    repaint();
}


const Gfx::Pen* ListBox::contour() const
{
    if( ! _hasFrame )
        return 0;

    return &_styler.contour();
}


void ListBox::setContour(const Gfx::Pen& pen)
{
    _styler.setContour(pen);
    _hasFrame = true;
    invalidate();
}


void ListBox::setFrame(bool b)
{
    _hasFrame = b;
    relayout();
    repaint();
}


void ListBox::scrollX(int xpos)
{
    _scrollView.scrollX(xpos);
}


void ListBox::scrollY(int ypos)
{
    _scrollView.scrollY(ypos);
}


int ListBox::maximumX() const
{
    return static_cast<int>( _scrollView.maximumX() + _scrollView.margin().leftRight() );
}


int ListBox::maximumY() const
{
    return static_cast<int>( _scrollView.maximumY() + _scrollView.margin().topBottom() );
}


void ListBox::setRenderer(ListBoxRenderer* renderer)
{
    _styler.setRenderer(renderer);
    invalidate();
}


void ListBox::onInvalidate()
{
    Base::onInvalidate();

    const Style& style = Application::instance().style();
    const StyleOptions& options = Application::instance().styleOptions();
    _styler.bind(style, options);

    relayout();
}


Gfx::SizeF ListBox::onMeasure(const SizeLimit& limit)
{
    Base::onMeasure(limit);

    const Spacing& scrollMargin = _scrollView.margin();
    double hspace = padding().leftRight() + scrollMargin.leftRight();
    double vspace = padding().topBottom() + scrollMargin.topBottom();

    if(_hasFrame)
    {
        Gfx::SizeF frameSize = _styler.measureFrame( surface(), Gfx::SizeF(0, 0) );
        hspace += frameSize.width();
        vspace += frameSize.height();
    }

    SizeLimit contentLimit = limit.inset(hspace, vspace);
    Gfx::SizeF contentSize = _scrollView.measure(contentLimit);
    contentSize.addWidth(hspace);
    contentSize.addHeight(vspace);

    return contentSize;
}


void ListBox::onLayout(const Gfx::RectF& rect)
{
    Base::onLayout(rect);

    Gfx::RectF widgetRect( Gfx::PointF(0, 0), rect.size() );
    Gfx::RectF contentRect = widgetRect;

    if(_hasFrame)
        contentRect = _styler.layoutFrame(surface(), widgetRect);

    const Spacing& scrollMargin = _scrollView.margin();
    double innerWidth = std::max(0.0, contentRect.width() - padding().leftRight());
    double innerHeight = std::max(0.0, contentRect.height() - padding().topBottom());

    Gfx::PointF pos( contentRect.x() + padding().left() + scrollMargin.left(),
                     contentRect.y() + padding().top() + scrollMargin.top() );

    double viewWidth = std::max(0.0, innerWidth - scrollMargin.leftRight());
    double viewHeight = std::max(0.0, innerHeight - scrollMargin.topBottom());

    Gfx::SizeF viewSize(viewWidth, viewHeight);
    viewSize = _scrollView.layoutSize(viewSize);

    _scrollView.move(pos);
    _scrollView.resize(viewSize);
}


void ListBox::onPaint(PaintContext& context, const Gfx::RectF& rect)
{
    Base::onPaint(context, rect);

    ListBoxState state;
    state.setEnabled( isEnabled() );
    state.setFocused( hasFocus() );

    Gfx::RectF widgetRect( Gfx::PointF(0, 0), size() );

    if(_hasBackground)
        _styler.renderBackground(context, widgetRect, state);

    if(_hasFrame)
        _styler.renderChrome(context, widgetRect, state);
}

} // namespace

} // namespace
