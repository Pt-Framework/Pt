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

#ifndef Pt_Forms_Alignment_H
#define Pt_Forms_Alignment_H

#include <Pt/Forms/Api.h>
#include <Pt/Types.h>

namespace Pt {

namespace Forms {

/** @brief Names a position in a rectangle.

    The nine modes place content at a corner, an edge center, or the middle
    of a rectangle. The default is %Center.

    @code
    +-----+-----+-----+
    | TL  | Top | TR  |
    +-----+-----+-----+
    | Left|  C  |Right|
    +-----+-----+-----+
    | BL  | Bot | BR  |
    +-----+-----+-----+
    @endcode

    @code{.cpp}
    label.setAlignment(Pt::Forms::Alignment::TopLeft);
    @endcode

    @ingroup Pt-Forms-Layouts
*/
class Alignment
{
    public:
        /** @brief Position of content in a rectangle.
        */
        enum Mode
        {
            /** @brief Top-left corner.
            */
            TopLeft,

            /** @brief Top edge, horizontally centered.
            */
            Top,

            /** @brief Top-right corner.
            */
            TopRight,

            /** @brief Left edge, vertically centered.
            */
            Left,

            /** @brief Center of the rectangle.
            */
            Center,

            /** @brief Right edge, vertically centered.
            */
            Right,

            /** @brief Bottom-left corner.
            */
            BottomLeft,

            /** @brief Bottom edge, horizontally centered.
            */
            Bottom,

            /** @brief Bottom-right corner.
            */
            BottomRight
        };

        /** @brief Creates an alignment with mode @a m.
        */
        Alignment(Mode m = Center)
        : _mode(m)
        {}

        /** @brief Sets the alignment to @a m and returns this object.
        */
        Alignment& operator=(Mode m)
        {
            _mode = m;
            return *this;
        }

        /** @brief Returns the alignment as an unsigned integer value.
        */
        operator Pt::uint32_t() const
        { 
            return _mode; 
        }

    private:
        Pt::uint32_t _mode;
};

} // namespace

} // namespace

#endif
