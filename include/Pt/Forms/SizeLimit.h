/* Copyright (C) 2026 Marc Boris Duerner

   SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
*/

#ifndef PT_FORMS_SIZELIMIT_H
#define PT_FORMS_SIZELIMIT_H

#include <Pt/Forms/Api.h>
#include <Pt/Forms/Spacing.h>
#include <Pt/Gfx/Size.h>

#include <algorithm>
#include <cmath>

namespace Pt {

namespace Forms {

/** @brief Minimum and optional maximum bounds along each layout axis.

    A %SizeLimit defines a non-negative lower bound and an optional finite
    upper bound independently for width and height. The same immutable value
    type expresses both the bounds offered by a parent during
    %Control::measure() and the intrinsic size limits stored on a %Widget or
    %Window.

    Each axis falls into one of five regimes constructed through the static
    factories (%unbounded(), %atMost(), %atLeast(), %bounded(), %exactly())
    or refined per axis via %withMinimumWidth(), %withMaximumWidth(),
    %withExactWidth(), %withUnboundedWidth(), and the corresponding height
    helpers.

    Every factory and transformation enforces non-negative finite bounds:
    negative inputs clamp to `0.0`, an upper bound below the lower bound
    clamps up to match the lower bound (minimum wins), and an unbounded axis
    reports false from %hasMaximumWidth() / %hasMaximumHeight() while
    %maximumWidth() / %maximumHeight() returns `0.0`. %inset() subtracts
    container or child spacing from bounded endpoints clamped at `0.0` while
    leaving unbounded axes unbounded.

    @ingroup Pt-Forms-Updating
*/
class SizeLimit
{
    public:
        /** @brief Creates an unbounded limit on both axes.
        */
        SizeLimit()
        { }

        /** @brief Creates an unbounded limit on both axes.
        */
        static SizeLimit unbounded()
        {
            return SizeLimit();
        }

        /** @brief Creates an upper-bounded limit from @a max.
        */
        static SizeLimit atMost(const Gfx::SizeF& max)
        {
            return SizeLimit( Extent::atMost( max.width() ),
                              Extent::atMost( max.height() ) );
        }

        /** @brief Creates an upper-bounded limit from @a maxWidth and @a maxHeight.
        */
        static SizeLimit atMost(double maxWidth, double maxHeight)
        {
            return SizeLimit( Extent::atMost(maxWidth),
                              Extent::atMost(maxHeight) );
        }

        /** @brief Creates a lower-bounded limit from @a min.
        */
        static SizeLimit atLeast(const Gfx::SizeF& min)
        {
            return SizeLimit( Extent::atLeast( min.width() ),
                              Extent::atLeast( min.height() ) );
        }

        /** @brief Creates a lower-bounded limit from @a minWidth and @a minHeight.
        */
        static SizeLimit atLeast(double minWidth, double minHeight)
        {
            return SizeLimit( Extent::atLeast(minWidth),
                              Extent::atLeast(minHeight) );
        }

        /** @brief Creates a bounded limit from @a min and @a max.
        */
        static SizeLimit bounded(const Gfx::SizeF& min,
                                 const Gfx::SizeF& max)
        {
            return SizeLimit( Extent::bounded( min.width(), max.width() ),
                              Extent::bounded( min.height(), max.height() ) );
        }

        /** @brief Creates an exact limit from @a size.
        */
        static SizeLimit exactly(const Gfx::SizeF& size)
        {
            return SizeLimit( Extent::exactly( size.width() ),
                              Extent::exactly( size.height() ) );
        }

        /** @brief Creates an exact limit from @a width and @a height.
        */
        static SizeLimit exactly(double width, double height)
        {
            return SizeLimit( Extent::exactly(width),
                              Extent::exactly(height) );
        }

        /** @brief Returns the minimum width.
        */
        double minimumWidth() const
        {
            return _horizontal.minimum();
        }

        /** @brief Returns the minimum height.
        */
        double minimumHeight() const
        {
            return _vertical.minimum();
        }

        /** @brief Returns the maximum width, or `0.0` when unbounded.
        */
        double maximumWidth() const
        {
            return _horizontal.maximum();
        }

        /** @brief Returns the maximum height, or `0.0` when unbounded.
        */
        double maximumHeight() const
        {
            return _vertical.maximum();
        }

        /** @brief Returns true when the horizontal axis has an upper bound.
        */
        bool hasMaximumWidth() const
        {
            return _horizontal.hasMaximum();
        }

        /** @brief Returns true when the vertical axis has an upper bound.
        */
        bool hasMaximumHeight() const
        {
            return _vertical.hasMaximum();
        }

        /** @brief Returns true when the horizontal axis is exact.
        */
        bool hasExactWidth() const
        {
            return _horizontal.isExact();
        }

        /** @brief Returns true when the vertical axis is exact.
        */
        bool hasExactHeight() const
        {
            return _vertical.isExact();
        }

        /** @brief Returns a copy with the minimum width set to @a min.

            Negative inputs clamp to `0.0`. When a maximum width is set and
            @a min exceeds it, the maximum width is raised to match.
        */
        SizeLimit withMinimumWidth(double min) const
        {
            Extent h = _horizontal;
            h.setMinimum(min);
            return SizeLimit(h, _vertical);
        }

        /** @brief Returns a copy with the minimum height set to @a min.

            Negative inputs clamp to `0.0`. When a maximum height is set and
            @a min exceeds it, the maximum height is raised to match.
        */
        SizeLimit withMinimumHeight(double min) const
        {
            Extent v = _vertical;
            v.setMinimum(min);
            return SizeLimit(_horizontal, v);
        }

        /** @brief Returns a copy with the maximum width set to @a max.

            Values below %minimumWidth() clamp up to match the minimum width.
        */
        SizeLimit withMaximumWidth(double max) const
        {
            Extent h = _horizontal;
            h.setMaximum(max);
            return SizeLimit(h, _vertical);
        }

        /** @brief Returns a copy with the maximum height set to @a max.

            Values below %minimumHeight() clamp up to match the minimum height.
        */
        SizeLimit withMaximumHeight(double max) const
        {
            Extent v = _vertical;
            v.setMaximum(max);
            return SizeLimit(_horizontal, v);
        }

        /** @brief Returns a copy with an exact horizontal bound of @a width.
        */
        SizeLimit withExactWidth(double width) const
        {
            return SizeLimit( Extent::exactly(width), _vertical );
        }

        /** @brief Returns a copy with an exact vertical bound of @a height.
        */
        SizeLimit withExactHeight(double height) const
        {
            return SizeLimit( _horizontal, Extent::exactly(height) );
        }

        /** @brief Returns a copy with the horizontal axis reset to unbounded.
        */
        SizeLimit withUnboundedWidth() const
        {
            return SizeLimit( Extent::unbounded(), _vertical );
        }

        /** @brief Returns a copy with the vertical axis reset to unbounded.
        */
        SizeLimit withUnboundedHeight() const
        {
            return SizeLimit( _horizontal, Extent::unbounded() );
        }

        /** @brief Returns a copy with @a horizontal and @a vertical subtracted.

            Bounded endpoints clamp at `0.0`. Unbounded axes remain unbounded.
        */
        SizeLimit inset(double horizontal, double vertical) const
        {
            double hInset = std::max(0.0, horizontal);
            double vInset = std::max(0.0, vertical);

            double hMin = std::max(0.0, _horizontal.minimum() - hInset);
            Extent h = _horizontal.hasMaximum()
                           ? Extent::bounded( hMin, std::max(0.0, _horizontal.maximum() - hInset) )
                           : Extent::atLeast(hMin);

            double vMin = std::max(0.0, _vertical.minimum() - vInset);
            Extent v = _vertical.hasMaximum()
                           ? Extent::bounded( vMin, std::max(0.0, _vertical.maximum() - vInset) )
                           : Extent::atLeast(vMin);

            return SizeLimit(h, v);
        }

        /** @brief Returns a copy inset by @a spacing.
        */
        SizeLimit inset(const Spacing& spacing) const
        {
            return inset( spacing.leftRight(), spacing.topBottom() );
        }

        /** @brief Applies this limit's horizontal and vertical bounds to @a size.
        */
        Gfx::SizeF apply(const Gfx::SizeF& size) const
        {
            return Gfx::SizeF( _horizontal.apply( size.width() ),
                               _vertical.apply( size.height() ) );
        }

        /** @brief Constrains @a limit by this limit's bounds.

            When the two intervals do not overlap on an axis, this limit wins.
        */
        SizeLimit apply(const SizeLimit& limit) const
        {
            return SizeLimit( _horizontal.apply(limit._horizontal),
                              _vertical.apply(limit._vertical) );
        }

        /** @brief Returns true when both limits compare equal.
        */
        bool operator==(const SizeLimit& other) const
        {
            return _horizontal == other._horizontal &&
                   _vertical == other._vertical;
        }

        /** @brief Returns true when the limits differ.
        */
        bool operator!=(const SizeLimit& other) const
        {
            return ! (*this == other);
        }

    private:
        class Extent
        {
            public:
                Extent()
                : _min(0.0)
                , _max(-1.0)
                { }

                static Extent unbounded()
                {
                    return Extent();
                }

                static Extent atMost(double max)
                {
                    return Extent( 0.0, std::max(0.0, max) );
                }

                static Extent atLeast(double min)
                {
                    return Extent( std::max(0.0, min), -1.0 );
                }

                static Extent bounded(double min, double max)
                {
                    double lo = std::max(0.0, min);
                    double hi = std::max(lo, max);
                    return Extent(lo, hi);
                }

                static Extent exactly(double value)
                {
                    double v = std::max(0.0, value);
                    return Extent(v, v);
                }

                double minimum() const
                {
                    return _min;
                }

                double maximum() const
                {
                    return _max >= 0.0 ? _max : 0.0;
                }

                bool hasMaximum() const
                {
                    return _max >= 0.0;
                }

                bool isExact() const
                {
                    return hasMaximum() &&
                           std::abs(_min - _max) <= Gfx::FloatNearlyZero;
                }

                void setMinimum(double min)
                {
                    _min = std::max(0.0, min);
                    if( hasMaximum() && _max < _min )
                        _max = _min;
                }

                void setMaximum(double max)
                {
                    _max = std::max(_min, max);
                }

                double apply(double value) const
                {
                    if( hasMaximum() && value > _max )
                        value = _max;

                    if( value < _min )
                        value = _min;

                    return value;
                }

                Extent apply(const Extent& extent) const
                {
                    double newMin = apply( extent.minimum() );
                    if( extent.hasMaximum() )
                        return Extent::bounded( newMin, apply( extent.maximum() ) );

                    if( hasMaximum() )
                        return Extent::bounded( newMin, _max );

                    return Extent::atLeast(newMin);
                }

                bool operator==(const Extent& other) const
                {
                    return std::abs(_min - other._min) <= Gfx::FloatNearlyZero &&
                           std::abs(_max - other._max) <= Gfx::FloatNearlyZero;
                }

                bool operator!=(const Extent& other) const
                {
                    return ! (*this == other);
                }

            private:
                Extent(double min, double max)
                : _min(min)
                , _max(max)
                { }

            private:
                double _min;
                double _max;
        };

        SizeLimit(const Extent& horizontal, const Extent& vertical)
        : _horizontal(horizontal)
        , _vertical(vertical)
        { }

    private:
        Extent _horizontal;
        Extent _vertical;
};

} // namespace

} // namespace

#endif
