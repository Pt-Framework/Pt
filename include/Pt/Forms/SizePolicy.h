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
  Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  
  02110-1301 USA
*/

#ifndef PT_FORMS_SIZEPOLICY_H
#define PT_FORMS_SIZEPOLICY_H

#include <Pt/Forms/Api.h>
#include <Pt/Gfx/Size.h>

#include <algorithm>
#include <cmath>

namespace Pt {

namespace Forms {

/** @brief Per-axis sizing intent of a control.

    A %SizePolicy declares how a %Control sizes itself along the horizontal
    and vertical axes within the %SizeLimit offered by its parent. Each axis
    selects %Preferred, %Fixed, or %Fill independently:

    - %Fixed keeps the stored logical dimension regardless of parent bounds.
    - %Preferred takes the intrinsic content size, ignores any parent lower
      bound, and caps at the parent upper bound when bounded.
    - %Fill clamps the intrinsic content size into the full parent interval:
      it matches %SizeLimit::exactly(), satisfies %SizeLimit::atLeast() while
      growing with content, stays within %SizeLimit::bounded(), caps at
      %SizeLimit::atMost() without inflating, and uses intrinsic size under
      %SizeLimit::unbounded().

    The default policy is `(%Fill, %Fill)` with size `(0, 0)`. Changing a
    mode via %setHorizontal(), %setVertical(), or %setMode() preserves the
    stored logical dimensions. Dimensions stay in unaligned logical units
    across DPI scale changes, and %operator== compares stored dimensions only
    on axes whose mode is %Fixed.

    @ingroup Pt-Forms-Updating
*/
class SizePolicy
{
    public:
        /** @brief Sizing intent applied to one axis.
        */
        enum Mode
        {
            /** @brief Uses intrinsic content size capped by the parent upper bound.
            */
            Preferred = 0,

            /** @brief Uses the stored logical dimension regardless of parent bounds.
            */
            Fixed = 1,

            /** @brief Fills within the parent interval from min to max.
            */
            Fill = 2
        };

    public:
        /** @brief Creates a policy with %Fill on both axes and zero size.
        */
        SizePolicy()
        : _horizontal(Fill)
        , _vertical(Fill)
        { }

        /** @brief Creates a policy with @a horizontal and @a vertical modes.
        */
        SizePolicy(Mode horizontal, Mode vertical)
        : _horizontal(horizontal)
        , _vertical(vertical)
        { }

        /** @brief Creates a policy with modes and stored logical @a size.
        */
        SizePolicy(Mode horizontal, Mode vertical, const Gfx::SizeF& size)
        : _horizontal(horizontal)
        , _vertical(vertical)
        , _size( std::max(0.0, size.width()), std::max(0.0, size.height()) )
        { }

        /** @brief Creates a policy with %Fill on both axes.
        */
        static SizePolicy fill()
        {
            return SizePolicy(Fill, Fill);
        }

        /** @brief Creates a policy with %Preferred on both axes.
        */
        static SizePolicy preferred()
        {
            return SizePolicy(Preferred, Preferred);
        }

        /** @brief Creates a policy with %Fixed on both axes using @a size.
        */
        static SizePolicy fixed(const Gfx::SizeF& size)
        {
            return SizePolicy(Fixed, Fixed, size);
        }

        /** @brief Creates a policy with %Fixed on both axes using @a width and @a height.
        */
        static SizePolicy fixed(double width, double height)
        {
            return SizePolicy( Fixed, Fixed, Gfx::SizeF(width, height) );
        }

        /** @brief Returns the horizontal sizing mode.
        */
        Mode horizontal() const
        {
            return _horizontal;
        }

        /** @brief Sets the horizontal mode to @a mode without altering stored size.
        */
        void setHorizontal(Mode mode)
        {
            _horizontal = mode;
        }

        /** @brief Sets the horizontal mode to @a mode and stored width to @a width.
        */
        void setHorizontal(Mode mode, double width)
        {
            _horizontal = mode;
            setWidth(width);
        }

        /** @brief Returns the vertical sizing mode.
        */
        Mode vertical() const
        {
            return _vertical;
        }

        /** @brief Sets the vertical mode to @a mode without altering stored size.
        */
        void setVertical(Mode mode)
        {
            _vertical = mode;
        }

        /** @brief Sets the vertical mode to @a mode and stored height to @a height.
        */
        void setVertical(Mode mode, double height)
        {
            _vertical = mode;
            setHeight(height);
        }

        /** @brief Sets both modes without altering stored size.
        */
        void setMode(Mode horizontal, Mode vertical)
        {
            _horizontal = horizontal;
            _vertical = vertical;
        }

        /** @brief Returns the stored logical size.
        */
        const Gfx::SizeF& size() const
        {
            return _size;
        }

        /** @brief Sets the stored logical size, clamping negative values to `0.0`.
        */
        void setSize(const Gfx::SizeF& size)
        {
            setSize( size.width(), size.height() );
        }

        /** @brief Sets the stored logical width and height, clamping negative values to `0.0`.
        */
        void setSize(double width, double height)
        {
            _size.set( std::max(0.0, width), std::max(0.0, height) );
        }

        /** @brief Returns the stored logical width.
        */
        double width() const
        {
            return _size.width();
        }

        /** @brief Sets the stored logical width, clamping negative values to `0.0`.
        */
        void setWidth(double width)
        {
            _size.setWidth( std::max(0.0, width) );
        }

        /** @brief Returns the stored logical height.
        */
        double height() const
        {
            return _size.height();
        }

        /** @brief Sets the stored logical height, clamping negative values to `0.0`.
        */
        void setHeight(double height)
        {
            _size.setHeight( std::max(0.0, height) );
        }

        /** @brief Returns true when modes and all %Fixed dimensions compare equal.
        */
        bool operator==(const SizePolicy& other) const
        {
            if(_horizontal != other._horizontal || _vertical != other._vertical)
                return false;

            if(_horizontal == Fixed &&
               std::abs(_size.width() - other._size.width()) > Gfx::FloatNearlyZero)
                return false;

            if(_vertical == Fixed &&
               std::abs(_size.height() - other._size.height()) > Gfx::FloatNearlyZero)
                return false;

            return true;
        }

        /** @brief Returns true when the policies differ.
        */
        bool operator!=(const SizePolicy& other) const
        {
            return ! (*this == other);
        }

    private:
        Mode       _horizontal;
        Mode       _vertical;
        Gfx::SizeF _size;
};

} // namespace

} // namespace

#endif // include guard
