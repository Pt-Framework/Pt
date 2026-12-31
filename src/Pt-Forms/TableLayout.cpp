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

#include <Pt/Forms/TableLayout.h>
#include <algorithm>

namespace Pt {

namespace Forms {

TableLayout::TableLayout()
{
}


TableLayout::~TableLayout()
{
}


void TableLayout::addItem(Control& control, std::size_t row, std::size_t col)
{
    if(control.parent() == this)
        return;

    std::size_t rows = row + 1;
    std::size_t cols = col + 1;

    if( rows > _rowSizes.size() )
        _rowSizes.resize(rows);

    if( cols > _columnSizes.size() )
        _columnSizes.resize(cols);

    std::size_t currentCols = columnCount();

    if(cols < currentCols)
        cols = currentCols;

    if( rows > _rows.size() )
        _rows.resize(rows);

    for( Row& r : _rows )
    {
        if( cols > r.size() )
            r.resize(cols);
    }

    add(control);
    _rows.at(row).at(col) = &control;
}


void TableLayout::removeItem(Control& control)
{
    remove(control);
}


void TableLayout::onRemoveControl(Control& control)
{
    Base::onRemoveControl(control);

    for( Row& row : _rows )
    {
        for( Control*& item : row )
        {
            if(item == &control)
            {
                item = 0;
                break;
            }
        }
    }
}


void TableLayout::setColumn(std::size_t col, SizeMode mode, double size)
{
    std::size_t cols = col + 1;
    if( cols > _columnSizes.size() )
        _columnSizes.resize(cols);

    _columnSizes.at(col) = SizeInfo(mode, size);
    relayout();
}


void TableLayout::setRow(std::size_t row, SizeMode mode, double size)
{
    std::size_t rows = row + 1;
    if( rows > _rowSizes.size() )
        _rowSizes.resize(rows);

    _rowSizes.at(row) = SizeInfo(mode, size);
    relayout();
}


std::size_t TableLayout::columnCount() const
{
    return _rows.empty() ? 0 : _rows.front().size();
}


Control* TableLayout::cell(std::size_t row, std::size_t column) const
{
    if(row >= _rows.size())
        return 0;

    if(column >= _rows[row].size())
        return 0;

    return _rows[row][column];
}


TableLayout::SizeMode TableLayout::columnMode(std::size_t column) const
{
    if(column >= _columnSizes.size())
        return Preferred;

    return _columnSizes[column].mode();
}


TableLayout::SizeMode TableLayout::rowMode(std::size_t row) const
{
    if(row >= _rowSizes.size())
        return Preferred;

    return _rowSizes[row].mode();
}


double TableLayout::preferredColumnWidth(std::size_t column) const
{
    double maxWidth = 0.0;

    for(std::size_t row = 0; row < _rows.size(); ++row)
    {
        Control* item = cell(row, column);
        if( ! item || ! item->isVisible() )
            continue;

        double width = item->preferredSize().width() +
                       item->margin().leftRight();
        maxWidth = std::max(maxWidth, width);
    }

    return maxWidth;
}


double TableLayout::preferredRowHeight(std::size_t row) const
{
    double maxHeight = 0.0;
    std::size_t cols = columnCount();

    for(std::size_t col = 0; col < cols; ++col)
    {
        Control* item = cell(row, col);
        if( ! item || ! item->isVisible() )
            continue;

        double height = item->preferredSize().height() +
                        item->margin().topBottom();
        maxHeight = std::max(maxHeight, height);
    }

    return maxHeight;
}


void TableLayout::onLayoutFill(std::vector<double>& sizes,
                               const std::vector<SizeInfo>& infos,
                               double totalSize) const
{
    std::size_t fillCount = 0;
    std::size_t lastFill = sizes.size();
    double used = 0.0;

    for(std::size_t i = 0; i < sizes.size(); ++i)
    {
        SizeMode mode = i < infos.size() ? infos[i].mode() : Preferred;
        if(mode == Fill)
        {
            ++fillCount;
            lastFill = i;
        }
        else
        {
            used += sizes[i];
        }
    }

    double leftover = std::max(0.0, totalSize - used);
    double fillSize = fillCount > 0 ? leftover / fillCount : 0.0;

    for(std::size_t i = 0; i < sizes.size(); ++i)
    {
        SizeMode mode = i < infos.size() ? infos[i].mode() : Preferred;
        if(mode == Fill)
            sizes[i] = fillSize;

        sizes[i] = scaling().align(sizes[i]);
    }

    if(fillCount > 0)
    {
        double others = 0.0;
        for(std::size_t i = 0; i < sizes.size(); ++i)
        {
            if(i != lastFill)
                others += sizes[i];
        }

        sizes[lastFill] = std::max(0.0, totalSize - others);
    }
}


bool TableLayout::onMeasureFill(std::vector<double>& sizes,
                                const std::vector<SizeInfo>& infos,
                                double minSize) const
{
    if(minSize <= 0.0)
        return false;

    std::size_t fillCount = 0;
    std::size_t lastFill = sizes.size();
    double total = 0.0;

    for(std::size_t i = 0; i < sizes.size(); ++i)
    {
        total += sizes[i];

        SizeMode mode = i < infos.size() ? infos[i].mode() : Preferred;
        if(mode == Fill)
        {
            ++fillCount;
            lastFill = i;
        }
    }

    if(fillCount == 0 || total >= minSize)
        return false;

    double missing = minSize - total;
    double addPerItem = missing / fillCount;
    double originalLast = sizes[lastFill];

    for(std::size_t i = 0; i < sizes.size(); ++i)
    {
        SizeMode mode = i < infos.size() ? infos[i].mode() : Preferred;
        if(mode == Fill)
            sizes[i] = scaling().align(sizes[i] + addPerItem);
    }

    double others = 0.0;
    for(std::size_t i = 0; i < sizes.size(); ++i)
    {
        if(i != lastFill)
            others += sizes[i];
    }

    double remaining = minSize - others;
    sizes[lastFill] = std::max(originalLast, remaining);
    return true;
}


void TableLayout::onLayoutColumns(std::vector<double>& widths,
                                  double innerWidth) const
{
    std::size_t cols = columnCount();
    widths.assign(cols, 0.0);

    for(std::size_t col = 0; col < cols; ++col)
    {
        SizeMode mode = columnMode(col);
        if(mode == Fixed)
            widths[col] = _columnSizes[col].size();
        else if(mode == Preferred)
            widths[col] = preferredColumnWidth(col);
    }

    onLayoutFill(widths, _columnSizes, innerWidth);
}


void TableLayout::onLayoutRows(std::vector<double>& heights,
                               double innerHeight) const
{
    std::size_t rows = _rows.size();
    heights.assign(rows, 0.0);

    for(std::size_t row = 0; row < rows; ++row)
    {
        SizeMode mode = rowMode(row);
        if(mode == Fixed)
            heights[row] = _rowSizes[row].size();
        else if(mode == Preferred)
            heights[row] = preferredRowHeight(row);
    }

    onLayoutFill(heights, _rowSizes, innerHeight);
}


void TableLayout::onMeasureFillColumns(const SizeLimit& baseLimit,
                                       const std::vector<double>& columnWidths)
{
    std::size_t rows = _rows.size();
    std::size_t cols = columnCount();

    for(std::size_t row = 0; row < rows; ++row)
    {
        SizeMode mode = rowMode(row);
        if(mode == Fill)
            continue;

        SizeLimit rowLimit = baseLimit;
        if(mode == Fixed)
            rowLimit = baseLimit.withExactHeight( _rowSizes[row].size() );

        for(std::size_t col = 0; col < cols; ++col)
        {
            if(columnMode(col) != Fill)
                continue;

            Control* item = cell(row, col);
            if( ! item || ! item->isVisible() )
                continue;

            SizeLimit cellLimit = rowLimit.withExactWidth(columnWidths[col]);
            SizeLimit itemLimit = cellLimit.inset( item->margin() );
            item->measure(itemLimit);
        }
    }
}


void TableLayout::onMeasureFillRows(const std::vector<double>& columnWidths,
                                    const std::vector<double>& rowHeights)
{
    std::size_t rows = _rows.size();
    std::size_t cols = columnCount();

    for(std::size_t row = 0; row < rows; ++row)
    {
        if(rowMode(row) != Fill)
            continue;

        SizeLimit rowLimit = SizeLimit().withExactHeight(rowHeights[row]);

        for(std::size_t col = 0; col < cols; ++col)
        {
            Control* item = cell(row, col);
            if( ! item || ! item->isVisible() )
                continue;

            SizeMode colMode = columnMode(col);
            SizeLimit cellLimit = rowLimit;
            if(colMode == Fixed || colMode == Fill)
                cellLimit = rowLimit.withExactWidth(columnWidths[col]);
            else
                cellLimit = rowLimit.withMaximumWidth(columnWidths[col]);

            SizeLimit itemLimit = cellLimit.inset( item->margin() );
            item->measure(itemLimit);
        }
    }
}


void TableLayout::onMeasureColumns(const SizeLimit& innerLimit,
                                   const SizeLimit& prefLimit,
                                   double fixedHeight,
                                   std::vector<double>& columnWidths)
{
    std::size_t rows = _rows.size();
    std::size_t cols = columnCount();

    if( innerLimit.hasExactWidth() )
    {
        onLayoutColumns( columnWidths, innerLimit.maximumWidth() );
        onMeasureFillColumns(prefLimit, columnWidths);
        return;
    }

    columnWidths.assign(cols, 0.0);
    std::size_t fillCount = 0;
    double usedWidth = 0.0;

    for(std::size_t col = 0; col < cols; ++col)
    {
        SizeMode mode = columnMode(col);
        if(mode == Fill)
        {
            ++fillCount;
            continue;
        }

        double width = mode == Fixed ? _columnSizes[col].size()
                                     : preferredColumnWidth(col);
        columnWidths[col] = scaling().align(width);
        usedWidth += columnWidths[col];
    }

    if(fillCount == 0)
        return;

    SizeLimit fillLimit = innerLimit.inset(usedWidth, fixedHeight);
    fillLimit = fillLimit.withMinimumWidth(0.0);
    fillLimit = fillLimit.withMinimumHeight(0.0);

    for(std::size_t row = 0; row < rows; ++row)
    {
        SizeLimit rowLimit = fillLimit;
        if(rowMode(row) == Fixed)
            rowLimit = fillLimit.withExactHeight( _rowSizes[row].size() );

        for(std::size_t col = 0; col < cols; ++col)
        {
            if(columnMode(col) != Fill)
                continue;

            Control* item = cell(row, col);
            if( ! item || ! item->isVisible() )
                continue;

            SizeLimit itemLimit = rowLimit.inset( item->margin() );
            item->measure(itemLimit);
        }
    }

    for(std::size_t col = 0; col < cols; ++col)
    {
        if(columnMode(col) != Fill)
            continue;

        double width = preferredColumnWidth(col);
        columnWidths[col] = scaling().align(width);
    }

    if( onMeasureFill( columnWidths, _columnSizes, innerLimit.minimumWidth() ) )
        onMeasureFillColumns(prefLimit, columnWidths);
}


void TableLayout::onMeasureRows(const SizeLimit& innerLimit,
                                const std::vector<double>& columnWidths,
                                std::vector<double>& rowHeights)
{
    std::size_t rows = _rows.size();
    std::size_t cols = columnCount();

    if( innerLimit.hasExactHeight() )
    {
        onLayoutRows( rowHeights, innerLimit.maximumHeight() );
        onMeasureFillRows(columnWidths, rowHeights);
        return;
    }

    rowHeights.assign(rows, 0.0);
    std::size_t fillCount = 0;
    double usedHeight = 0.0;

    for(std::size_t row = 0; row < rows; ++row)
    {
        SizeMode mode = rowMode(row);
        if(mode == Fill)
        {
            ++fillCount;
            continue;
        }

        double height = mode == Fixed ? _rowSizes[row].size()
                                      : preferredRowHeight(row);
        rowHeights[row] = scaling().align(height);
        usedHeight += rowHeights[row];
    }

    if(fillCount == 0)
        return;

    SizeLimit fillLimit = innerLimit.inset(0.0, usedHeight);
    fillLimit = fillLimit.withUnboundedWidth();
    fillLimit = fillLimit.withMinimumHeight(0.0);

    for(std::size_t row = 0; row < rows; ++row)
    {
        if(rowMode(row) != Fill)
            continue;

        for(std::size_t col = 0; col < cols; ++col)
        {
            Control* item = cell(row, col);
            if( ! item || ! item->isVisible() )
                continue;

            SizeMode colMode = columnMode(col);
            SizeLimit cellLimit = fillLimit;
            if(colMode == Fixed || colMode == Fill)
                cellLimit = fillLimit.withExactWidth(columnWidths[col]);
            else
                cellLimit = fillLimit.withMaximumWidth(columnWidths[col]);

            SizeLimit itemLimit = cellLimit.inset( item->margin() );
            item->measure(itemLimit);
        }
    }

    for(std::size_t row = 0; row < rows; ++row)
    {
        if(rowMode(row) != Fill)
            continue;

        double height = preferredRowHeight(row);
        rowHeights[row] = scaling().align(height);
    }

    if( onMeasureFill( rowHeights, _rowSizes, innerLimit.minimumHeight() ) )
        onMeasureFillRows(columnWidths, rowHeights);
}


Gfx::SizeF TableLayout::onMeasure(const SizeLimit& limit)
{
    Base::onMeasure(limit);

    SizeLimit innerLimit = limit.inset( padding() );

    std::size_t rows = _rows.size();
    std::size_t cols = columnCount();

    double fixedWidth = 0.0;
    for(std::size_t col = 0; col < cols; ++col)
    {
        if(columnMode(col) == Fixed)
            fixedWidth += _columnSizes[col].size();
    }

    double fixedHeight = 0.0;
    for(std::size_t row = 0; row < rows; ++row)
    {
        if(rowMode(row) == Fixed)
            fixedHeight += _rowSizes[row].size();
    }

    SizeLimit prefLimit = innerLimit.inset(fixedWidth, fixedHeight);
    prefLimit = prefLimit.withMinimumWidth(0.0);
    prefLimit = prefLimit.withMinimumHeight(0.0);

    // Pass 1: measure all non-Fill columns across all rows
    for(std::size_t row = 0; row < rows; ++row)
    {
        SizeLimit rowLimit = prefLimit;
        if(rowMode(row) == Fixed)
            rowLimit = prefLimit.withExactHeight( _rowSizes[row].size() );

        for(std::size_t col = 0; col < cols; ++col)
        {
            SizeMode colMode = columnMode(col);
            if(colMode == Fill)
                continue;

            Control* item = cell(row, col);
            if( ! item || ! item->isVisible() )
                continue;

            SizeLimit cellLimit = rowLimit;
            if(colMode == Fixed)
                cellLimit = rowLimit.withExactWidth( _columnSizes[col].size() );

            SizeLimit itemLimit = cellLimit.inset( item->margin() );
            item->measure(itemLimit);
        }
    }

    // Pass 2: resolve column widths and measure Fill columns
    std::vector<double> columnWidths;
    onMeasureColumns(innerLimit, prefLimit, fixedHeight, columnWidths);

    // Pass 3: resolve row heights and measure Fill rows
    std::vector<double> rowHeights;
    onMeasureRows(innerLimit, columnWidths, rowHeights);

    Gfx::SizeF contentSize;
    for( double width : columnWidths )
        contentSize.addWidth(width);

    for( double height : rowHeights )
        contentSize.addHeight(height);

    contentSize.addWidth( padding().leftRight() );
    contentSize.addHeight( padding().topBottom() );
    return contentSize;
}


void TableLayout::onLayout(const Gfx::RectF& rect)
{
    Base::onLayout(rect);

    double innerWidth = std::max(0.0, rect.width() - padding().leftRight());
    double innerHeight = std::max(0.0, rect.height() - padding().topBottom());

    std::size_t rows = _rows.size();
    std::size_t cols = columnCount();

    std::vector<double> columnWidths;
    std::vector<double> rowHeights;
    onLayoutColumns(columnWidths, innerWidth);
    onLayoutRows(rowHeights, innerHeight);

    double y = padding().top();
    for(std::size_t row = 0; row < rows; ++row)
    {
        double x = padding().left();
        double rowHeight = rowHeights[row];

        for(std::size_t col = 0; col < cols; ++col)
        {
            double columnWidth = columnWidths[col];
            Control* item = cell(row, col);

            if( item && item->isVisible() )
                onLayoutItem(*item, x, y, columnWidth, rowHeight);

            x += columnWidth;
        }

        y += rowHeight;
    }
}


void TableLayout::onLayoutItem(Control& item, double x, double y,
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
