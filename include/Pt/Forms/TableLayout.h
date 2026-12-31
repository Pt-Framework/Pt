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

#ifndef PT_FORMS_TABLELAYOUT_H
#define PT_FORMS_TABLELAYOUT_H

#include <Pt/Forms/Api.h>
#include <Pt/Forms/Layout.h>
#include <vector>

namespace Pt {

namespace Forms {

/** @brief Arranges children in row and column tracks.

    %addItem() places a child in a cell. %setColumn() and %setRow() set each
    track to %Preferred, %Fixed, or %Fill. Preferred tracks use the largest
    preferred child on that track. Fixed tracks use the given size. Fill
    tracks share leftover space when the table axis is exact, expand to meet
    a lower bound when short, and measure intrinsically under upper-bounded
    or unbounded limits. Measure resolves preferred and fixed tracks first so
    Fill cells and nested layouts see the resulting track size. Layout assigns
    each visible cell via %Control::layoutSize() within the track rectangle
    minus its margin.

    @code
    Preferred | Fill
    +---------+---------------+
    | name    | edit          |  Preferred
    +---------+---------------+
    | notes   |               |  Fill
    +---------+---------------+
    @endcode

    @code{.cpp}
    Pt::Forms::TableLayout table;
    table.setColumn(0, Pt::Forms::TableLayout::Preferred);
    table.setColumn(1, Pt::Forms::TableLayout::Fill);
    table.setRow(0, Pt::Forms::TableLayout::Preferred);
    table.setRow(1, Pt::Forms::TableLayout::Fill);
    table.addItem(name, 0, 0);
    table.addItem(edit, 0, 1);
    table.addItem(notes, 1, 0);
    window.setContent(&table);
    @endcode

    @ingroup Pt-Forms-Layouts
*/
class PT_FORMS_API TableLayout : public Layout
{
    typedef Layout Base;

    public:
        /** @brief Sizing rule for a row or column track.
        */
        enum SizeMode
        {
            /** @brief The track shares leftover space.
            */
            Fill,

            /** @brief The track uses the largest preferred child size.
            */
            Preferred,

            /** @brief The track uses a fixed size.
            */
            Fixed
        };

    private:
        class SizeInfo
        {
            public:
                SizeInfo()
                : _mode(Preferred)
                , _size(0)
                { }

                SizeInfo(SizeMode m, double size)
                : _mode(m)
                , _size(size)
                { }

                SizeMode mode() const
                { return _mode; }

                double size() const
                { return _size; }

            private:
                SizeMode _mode;
                double   _size;
        };

    public:
        /** @brief Creates an empty table layout.
        */
        TableLayout();

        /** @brief Destroys the layout. Attached controls are not destroyed.
        */
        virtual ~TableLayout();

        /** @brief Attaches @a control at @a row and @a column.

            The layout does not take ownership. Missing tracks are created.
        */
        void addItem(Control& control, std::size_t row, std::size_t column);

        /** @brief Detaches @a control without destroying it.
        */
        void removeItem(Control& control);

        /** @brief Sets column @a col to @a mode and optional fixed @a size.
        */
        void setColumn(std::size_t col, SizeMode mode, double size = 0);

        /** @brief Sets row @a row to @a mode and optional fixed @a size.
        */
        void setRow(std::size_t row, SizeMode mode, double size = 0);

    protected:
        /** @brief Clears the cell that held @a control.
        */
        virtual void onRemoveControl(Control& control);

        /** @brief Measures tracks, then Fill cells at the resolved sizes.
        */
        virtual Gfx::SizeF onMeasure(const SizeLimit& limit);

        /** @brief Assigns each visible cell its track rectangle.
        */
        virtual void onLayout(const Gfx::RectF& rect);

    private:
        void onMeasureColumns(const SizeLimit& innerLimit,
                              const SizeLimit& prefLimit,
                              double fixedHeight,
                              std::vector<double>& columnWidths);

        void onMeasureRows(const SizeLimit& innerLimit,
                           const std::vector<double>& columnWidths,
                           std::vector<double>& rowHeights);

        void onMeasureFillColumns(const SizeLimit& baseLimit,
                                  const std::vector<double>& columnWidths);

        void onMeasureFillRows(const std::vector<double>& columnWidths,
                               const std::vector<double>& rowHeights);

        bool onMeasureFill(std::vector<double>& sizes,
                           const std::vector<SizeInfo>& infos,
                           double minSize) const;

        void onLayoutColumns(std::vector<double>& widths,
                             double innerWidth) const;

        void onLayoutRows(std::vector<double>& heights,
                          double innerHeight) const;

        void onLayoutFill(std::vector<double>& sizes,
                          const std::vector<SizeInfo>& infos,
                          double totalSize) const;

        void onLayoutItem(Control& item, double x, double y,
                          double width, double height);

    private:
        std::size_t columnCount() const;

        Control* cell(std::size_t row, std::size_t column) const;

        SizeMode columnMode(std::size_t column) const;

        SizeMode rowMode(std::size_t row) const;

        double preferredColumnWidth(std::size_t column) const;

        double preferredRowHeight(std::size_t row) const;

    private:
        typedef std::vector<Control*> Row;

        std::vector<SizeInfo> _columnSizes;
        std::vector<SizeInfo> _rowSizes;
        std::vector<Row>      _rows;
};

} // namespace

} // namespace

#endif
