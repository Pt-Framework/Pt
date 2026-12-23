---
proposal: forms-layout.md
---

# Core Model and Control Contract

This document defines the replacement of `SizePolicy` and `Widget`'s
`64000` maximum-size sentinel with `SizeLimit` and `SizeSpec`, and
specifies the measurement, caching, limit clamping, scaling, and
layout-resolution rules on `Widget` and `Control`.

See [Forms Layout Concept](../concepts/forms-layout.md) for the
underlying architectural model.

## Size Limit

Header: `include/Pt/Forms/SizeLimit.h`

`SizeLimit` represents combined min/max bounds along the horizontal and
vertical axes. Each axis is a `SizeLimit::Range` storing a non-negative
lower bound `_min` and an optional finite upper bound (`_max` guarded by
`_hasMax`).

Because `SizeLimit` carries only pure min/max bounds (and no sizing
intent such as `Auto`/`Exact`/`Fill`), the same type serves both:
- the bounds a parent offers a child during `measure()`, and
- the size limits configured on a `Widget` or native `Window`.

Using an explicit `_hasMax` flag instead of `std::numeric_limits<double>::infinity()`
or the `64000` sentinel keeps all coordinates finite and safe for
`Pt::Gfx::Size::isEqual()` (where `inf - inf` produces `NaN`) and
`Pt::Gfx::Scaling::align()` (where `lround(inf)` is undefined behavior).

```cpp
namespace Pt {

namespace Forms {

class SizeLimit
{
    public:
        class Range
        {
            public:
                Range(); // unbounded: min = 0, hasMax = false

                static Range unbounded();                   // [0, unbounded]
                static Range atMost(double max);            // [0, max]
                static Range atLeast(double min);           // [min, unbounded]
                static Range range(double min, double max); // [min, max]
                static Range exactly(double value);         // [value, value]

                double min() const;
                double max() const;         // 0.0 when !hasMax()

                bool hasMin() const;        // _min > 0.0
                bool hasMax() const;        // _hasMax
                bool isExact() const;       // _hasMax && isEqual(_min, _max)
                bool isUnbounded() const;   // !_hasMax

                void setMin(double min);
                void setMax(double max);
                void clearMax();

                double clamp(double value) const;
                Range deflate(double inset) const;
                Range loosen() const;       // [0, max] (or unbounded)
                Range apply(const Range& limit) const;

                bool operator==(const Range& other) const;
                bool operator!=(const Range& other) const;

            private:
                double _min;
                double _max;
                bool   _hasMax;
        };

    public:
        SizeLimit(); // unbounded x unbounded
        SizeLimit(const Range& horizontal, const Range& vertical);

        static SizeLimit unbounded();
        static SizeLimit atMost(const Gfx::SizeF& max);
        static SizeLimit atMost(double maxWidth, double maxHeight);
        static SizeLimit atLeast(const Gfx::SizeF& min);
        static SizeLimit atLeast(double minWidth, double minHeight);
        static SizeLimit range(const Gfx::SizeF& min,
                               const Gfx::SizeF& max);
        static SizeLimit exactly(const Gfx::SizeF& size);
        static SizeLimit exactly(double width, double height);

        const Range& horizontal() const;
        void setHorizontal(const Range& range);

        const Range& vertical() const;
        void setVertical(const Range& range);

        double minWidth() const;
        double minHeight() const;
        double maxWidth() const;
        double maxHeight() const;

        bool hasMaxWidth() const;
        bool hasMaxHeight() const;
        bool isExactWidth() const;
        bool isExactHeight() const;

        Gfx::SizeF clamp(const Gfx::SizeF& size) const;
        SizeLimit deflate(double horizontal, double vertical) const;
        SizeLimit deflate(const Spacing& spacing) const;
        SizeLimit loosen() const;
        SizeLimit apply(const SizeLimit& limit) const;

        SizeLimit withHorizontal(const Range& range) const;
        SizeLimit withVertical(const Range& range) const;

        bool operator==(const SizeLimit& other) const;
        bool operator!=(const SizeLimit& other) const;

    private:
        Range _horizontal;
        Range _vertical;
};

} // namespace

} // namespace
```

### Canonicalization and `Range` Operations

- **Invariants** (enforced by every factory, constructor, and setter):
  - `_min >= 0.0` (negative inputs clamp to `0.0`).
  - When `! _hasMax`, `_max` is always `0.0`.
  - When `_hasMax`, `_max >= _min` (if `max < min`, `min` wins:
    `_max = _min`).
- **`operator==`**: compares `_hasMax`, `std::abs(_min - other._min) <= eps`,
  and when `_hasMax`, `std::abs(_max - other._max) <= eps`. Because
  unbounded ranges always store `_max = 0.0`, equal limits never miss
  the measure cache.
- **`clamp(double value)`**:
  ```cpp
  double v = _hasMax ? std::min(value, _max) : value;
  return std::max(v, _min);
  ```
  `SizeLimit::clamp(const Gfx::SizeF& s)` clamps width against
  `_horizontal` and height against `_vertical`.
- **`deflate(double inset)`**:
  subtracts `inset` from `_min` (clamped to `>= 0.0`); if `_hasMax`,
  subtracts `inset` from `_max` (clamped to `>= 0.0`). Unbounded ranges
  remain unbounded (`_hasMax = false`, `_max = 0.0`).
  `SizeLimit::deflate(const Spacing& s)` delegates to
  `deflate(s.leftRight(), s.topBottom())`.
- **`loosen()`**: returns `Range(0.0, _max, _hasMax)` (clears `_min`
  while preserving any upper bound).
- **`apply(const Range& ownLimit)`**: combines this (parent) range with
  a widget's own `ownLimit` so that `ownLimit` bounds the range
  consistently with `resolveAxis`:
  1. `double clampedMin = ownLimit.clamp(_min);`
  2. `bool newHasMax = _hasMax || ownLimit._hasMax;`
  3. If `_hasMax && ownLimit._hasMax`: `newMax = std::min(_max, ownLimit._max);`
     else if `_hasMax`: `newMax = _max;`
     else if `ownLimit._hasMax`: `newMax = ownLimit._max;`
  4. If `newHasMax`: `newMax = std::max(newMax, clampedMin);`
  5. Return `Range(clampedMin, newHasMax ? newMax : 0.0, newHasMax)`.
  `SizeLimit::apply(const SizeLimit& ownLimit)` applies each axis.

## Size Spec

Header: `include/Pt/Forms/SizeSpec.h`

`SizeSpec` represents only a control's own sizing intent along each axis.
The type is named `SizeSpec` rather than `LayoutParams` to avoid
shadowing `CanvasLayout::LayoutParams` and to distinguish a control's
intrinsic/explicit/fill sizing intent from container-specific placement
attributes (`DockingOption`, table coordinates, canvas positions).

Because only `Exact` carries a numeric dimension, `SizeSpec` stays flat
with a nested `enum Mode` (no nested 1D helper type and no 4-argument
constructor requiring dummy zero values).

```cpp
namespace Pt {

namespace Forms {

class SizeSpec
{
    public:
        enum Mode
        {
            Auto  = 0,
            Exact = 1,
            Fill  = 2
        };

    public:
        SizeSpec(); // horizontal = Fill, vertical = Fill, size = (0, 0)
        SizeSpec(Mode horizontal, Mode vertical);
        SizeSpec(Mode horizontal, Mode vertical, const Gfx::SizeF& size);

        static SizeSpec fill();
        static SizeSpec autoSize();
        static SizeSpec exact(const Gfx::SizeF& size);
        static SizeSpec exact(double width, double height);
        static SizeSpec exactWidth(double width, Mode vertical = Fill);
        static SizeSpec exactHeight(double height, Mode horizontal = Fill);
        static SizeSpec autoWidth(Mode vertical = Fill);
        static SizeSpec autoHeight(Mode horizontal = Fill);

        Mode horizontal() const;
        void setHorizontal(Mode mode);
        void setHorizontal(Mode mode, double width);

        Mode vertical() const;
        void setVertical(Mode mode);
        void setVertical(Mode mode, double height);

        const Gfx::SizeF& size() const;
        void setSize(const Gfx::SizeF& size);
        void setSize(double width, double height);

        double width() const;
        void setWidth(double width);

        double height() const;
        void setHeight(double height);

        bool operator==(const SizeSpec& other) const;
        bool operator!=(const SizeSpec& other) const;

    private:
        Mode       _horizontal;
        Mode       _vertical;
        Gfx::SizeF _size;
};

} // namespace

} // namespace
```

### Design Rules for `SizeSpec`

- **Default**: `SizeSpec()` initializes `_horizontal = Fill`,
  `_vertical = Fill`, `_size = (0, 0)`.
  - Under `SizeLimit::exactly(...)` or `atLeast(...)`, a default
    control expands to satisfy the parent floor (preserving current
    behavior of `Form`, `DockingLayout`, `StackLayout`, `TabView`,
    `TableLayout`, and `FlowLayout` cross-axis, plus enabling
    `MinViewport` scroll pages).
  - Under `SizeLimit::atMost(...)` (`min = 0`) or
    `SizeLimit::unbounded()`, `Fill` resolves to the control's
    intrinsic size without inflating (preserving `Window::autoSize()`,
    `Menu`, `ComboBox` popups, `GridLayout`, `FlowLayout` main axis,
    `DockingLayout` edges, and `TableLayout` preferred tracks).
  - A control with `Exact` keeps its declared logical size under every
    parent limit (enabling WYSIWYG designers and fixed-size panes
    without a global design-mode default that collapses normal UIs to
    `(0, 0)`).
- **Preserved stored size on mode toggle**: calling `setHorizontal(Auto)`
  or `setVertical(Fill)` preserves `_size` so higher-level tools (such as
  an `AutoSize` toggle in a visual designer) can switch between `Exact`
  and `Auto` without losing the previous explicit dimensions.
- **Negative input clamping**: `setSize`, `setWidth`, `setHeight`, and
  constructors clamp negative dimensions to `0.0`.
- **Equality**: `operator==` compares modes and compares `_size` on every
  axis whose mode is `Exact` (ignoring unused dimensions on `Auto`/`Fill`
  axes so changing an unused size does not trigger spurious relayouts).

## Widget Size Limits

Files: `include/Pt/Forms/Widget.h`, `src/Pt-Forms/Widget.cpp`,
`include/Pt/Forms/Window.h`, `src/Pt-Forms/Window.cpp`,
`include/Pt/Forms/WindowFrame.h`, `src/Pt-Forms/WorkspaceFrame.h`,
`src/Pt-Forms/WorkspaceFrame.cpp`, `src/Pt-Forms/WorkspaceManager.h`,
`src/Pt-Forms/WorkspaceManager.cpp`,
`src/Pt-Forms/win32/ApplicationImpl.cpp`, `src/Pt-Forms/win32/WindowImpl.*`,
`src/Pt-Forms/x11/WindowImpl.*`, `src/Pt-Forms/wayland/WindowImpl.*`,
`src/Pt-Forms/cocoa/WindowImpl.*`.

`Widget` replaces `Gfx::SizeF _minimumSize` and
`Gfx::SizeF _maximumSize(64000, 64000)` with a single
`SizeLimit _sizeLimit` (default `SizeLimit::unbounded()`):

- `const SizeLimit& sizeLimit() const;`
- `void setSizeLimit(const SizeLimit& limit);`
- Existing convenience accessors/setters remain ergonomic:
  - `Gfx::SizeF minimumSize() const` (returns `Gfx::SizeF(_sizeLimit.minWidth(), _sizeLimit.minHeight())`),
    `setMinimumSize(const Gfx::SizeF&)`, `setMinimumSize(double, double)`,
    `setMinimumWidth(double)`, `setMinimumHeight(double)`.
  - `setMaximumSize(const Gfx::SizeF&)`, `setMaximumSize(double, double)`,
    `setMaximumWidth(double)`, `setMaximumHeight(double)`.
  - `clearMaximumSize()`, `clearMaximumWidth()`, `clearMaximumHeight()`.
  - Remove the unsafe `const Gfx::SizeF& maximumSize() const` getter
    (which cannot distinguish an unbounded axis from `0.0` without the
    `64000` sentinel); callers inspect `sizeLimit().hasMaxWidth()` /
    `sizeLimit().maxWidth()` or call `sizeLimit().clamp(...)`.
- Hook signature:
  - `Widget::onSetSizeLimits(const SizeLimit& limit)` (and matching
    `WindowFrame::onSetSizeLimits(Window&, const SizeLimit& limit)`).
- Platform backend updates:
  - **Win32** (`WM_GETMINMAXINFO`): set `ptMinTrackSize`; only overwrite
    `ptMaxTrackSize.x` when `limit.hasMaxWidth()` and `ptMaxTrackSize.y`
    when `limit.hasMaxHeight()`.
  - **X11** (`XSetWMNormalHints`): always set `PMinSize`; set `PMaxSize`
    only when `limit.hasMaxWidth() || limit.hasMaxHeight()` (using
    `INT_MAX` for an unbounded sibling axis when only one axis is capped).
  - **Wayland** (`xdg_toplevel_set_max_size`): pass `0` for any axis
    where `! limit.hasMaxWidth()` / `! limit.hasMaxHeight()` per the
    `xdg-shell` specification.
  - **Cocoa** (`[NSWindow setMaxSize:]`): pass `FLT_MAX` for any
    unbounded axis.
  - **Resize clamping** (`win32`, `x11`, `wayland`, `WorkspaceFrame`):
    replace the four duplicated 12-line min/max clamping blocks with
    `alignedSize = w.sizeLimit().clamp(alignedSize);`.

## Control Contract

Files: `include/Pt/Forms/Control.h`, `src/Pt-Forms/Control.cpp`,
`include/Pt/Forms/LayoutEvent.h`.

### API Changes on `Control`

| Old | New |
|---|---|
| `SizePolicy _sizePolicy` | `SizeSpec _sizeSpec` |
| `SizePolicy _lastPolicy` | `SizeLimit _lastLimit` |
| `const SizePolicy& sizePolicy() const` | `const SizeSpec& sizeSpec() const` |
| `void setSizePolicy(const SizePolicy&)` | `void setSizeSpec(const SizeSpec&)` |
| `Gfx::SizeF measure(const SizePolicy&)` | `Gfx::SizeF measure(const SizeLimit&)` |
| `virtual Gfx::SizeF onMeasure(const SizePolicy&)` | `virtual Gfx::SizeF onMeasure(const SizeLimit&)` |
| `virtual void onSetSizeLimits(const Gfx::SizeF&, const Gfx::SizeF&)` | `virtual void onSetSizeLimits(const SizeLimit&)` |
| (none) | `Gfx::SizeF resolveSize(const Gfx::SizeF& slot) const` |

### `setSizeSpec`

```cpp
void Control::setSizeSpec(const SizeSpec& spec)
{
    if(_sizeSpec == spec)
        return;

    _sizeSpec = spec;
    relayout();
}
```

`_sizeSpec` stores the unaligned logical size. `setSizeSpec` must not
overwrite `_sizeSpec` with `scaling().align(...)`. Pixel alignment is
applied only to derived outputs (`_preferredSize`, `resolveSize()`, and
layout geometry).

### Decoupling `resize()` from `SizeSpec`

`Control::onRequestResize(const Gfx::SizeF& size)` must **not** modify
`_sizeSpec`. All layouts call `child->resize(...)` during `onLayout()`.
Writing arranged sizes back into `_sizeSpec` would corrupt explicit
sizes, break shrinking when a window narrows, and conflate layout output
with measure input.

- `setSizeSpec()` / `sizeSpec()` is the input to `measure()`.
- `resize()` / `size()` is the current geometry assigned by a layout or
  explicitly placed inside a non-layout container.

### Step 1: Deriving the Effective Inner Limit

Before calling `onMeasure()`, `Control::measure(const SizeLimit& limit)`
derives `SizeLimit inner` per axis via `deriveInnerRange(parentRange,
specMode, specVal, ownRange)` (where `ownRange` is
`sizeLimit().horizontal()` / `sizeLimit().vertical()`) so that
containers and wrapping widgets measure their children or text for the
control's actual inner bounds (for example, a `Panel` with `Exact(220)`
width, a wrapping `Label` with `Exact(120)` width and `Auto` height, or
a `Control` with `setMaximumWidth(200)` under an unbounded parent):

| Child `SizeSpec::Mode` | Derived `inner` `SizeLimit::Range` |
|---|---|
| `Exact(v)` | `Range::exactly(ownRange.clamp(v))` |
| `Auto` | `parentRange.loosen().apply(ownRange)` |
| `Fill` | `parentRange.apply(ownRange)` |

Note how compact and uniform this is:
- `Auto` calls `loosen()` first so an `Auto` container under
  `Range::exactly(800)` or `Range::atLeast(300)` clears the parent floor
  and passes `atMost(800)` (or `unbounded()`) to its children, while
  still honoring its own `ownRange`.
- `Fill` applies its own `ownRange` on top of the full parent range (so
  `Range::exactly(800)` with `maximumWidth(500)` becomes
  `Range::exactly(500)`, and `Range::atLeast(300)` with no upper limit
  stays `Range::atLeast(300)`).

### Step 2: Calling `onMeasure` and Resolving Axes

1. **Cache check**: if `! _isMeasureInvalid && limit == _lastLimit`,
   return `_preferredSize`.
2. Record `_lastLimit = limit`.
3. Compute `SizeLimit inner = deriveInnerLimit(limit)`.
4. Compute `Gfx::SizeF intrinsic = onMeasure(inner)`.
   - `Control::measure()` does **not** skip `onMeasure()` solely because
     both axes are `Exact`. Containers with `Exact` dimensions still need
     to measure their children for `inner`, and leaf widgets may still
     rely on `onMeasure()` until all widget layout passes are decoupled.
     The cache check in step 1 avoids redundant work when nothing
     changed.
5. Resolve each axis against `parentRange` (`p`) and `ownRange`:

| Child `SizeSpec::Mode` | Unclamped resolved length (`raw`) | Behavior across all 5 parent `Range` forms |
|---|---|---|
| `Exact(v)` | `v` | Parent range never overrides `Exact`. |
| `Auto` | `p.loosen().clamp(intrinsicVal)` | Ignores `p.min`; caps at `p.max` when `p.hasMax()`. |
| `Fill` | `p.clamp(intrinsicVal)` | `unbounded`: `intrinsic`; `atMost(m)`: `min(intrinsic, m)`; `atLeast(n)`: `max(intrinsic, n)`; `range(n, m)`: `clamp(intrinsic, n, m)`; `exactly(s)`: `s`. |

6. Clamp each axis with `ownRange.clamp(raw)` and align to the physical
   pixel grid via `scaling().align(...)`.
7. Store `_preferredSize`, clear `_isMeasureInvalid`, set
   `_isLayoutInvalid = true`, and return `_preferredSize`.

Default `Control::onMeasure(const SizeLimit&)` returns
`Gfx::SizeF(0, 0)`. A plain `Control` with `Exact(80, 24)` still
measures `(80, 24)` because `resolveAxis` selects `specVal` for `Exact`
axes.

### Layout-Pass Slot Resolution (`Control::resolveSize`)

During `onLayout(const Gfx::RectF& rect)`, containers compute a slot
`Gfx::SizeF slot` for each visible child and call
`child->resolveSize(slot)` instead of blindly calling
`child->resize(slot)`:

- Axis `Exact`: returns `_preferredSize` on that axis (already clamped
  and aligned; parent slot never overrides `Exact`).
- Axis `Auto`: returns
  `scaling().align(ownRange.clamp(std::min(_preferredSize, slot)))`
  so an `Auto` child never stretches beyond its intrinsic size, while
  still shrinking cleanly if the layout rect is tighter than the last
  measure.
- Axis `Fill`: returns `scaling().align(ownRange.clamp(slot))`.

This guarantees measure and layout agree for every combination of
`Exact`, `Auto`, and `Fill`.

### Rescale Handling (`Control::onRescale`)

In `Control::onRescale(double scaleFactor)`:
- Remove `_sizePolicy.setSize(scaling.align(_sizePolicy.size()))`.
  `_sizeSpec` stays in unaligned logical coordinates, preventing
  cumulative DPI drift across repeated scale changes.
- Keep `invalidate()` and `relayout()` so `_preferredSize` is recomputed
  and aligned under the new scale factor.

### `MeasureEvent`

In `include/Pt/Forms/LayoutEvent.h`, update `MeasureEvent` to carry
`SizeLimit` instead of `SizePolicy`:
- Replace `#include <Pt/Forms/SizePolicy.h>` with
  `#include <Pt/Forms/SizeLimit.h>`.
- Replace `sizePolicy()` / `setSizePolicy()` with
  `limit()` / `setLimit()`.

## Baseline

- `Widget` stores `Gfx::SizeF _minimumSize(0, 0)` and
  `Gfx::SizeF _maximumSize(64000, 64000)`, passing `64000` into native
  window APIs on Win32, X11, Wayland, and Cocoa and duplicating resize
  clamping across four `WindowImpl`/`WorkspaceFrame` implementations.
- `Control` stores `SizePolicy _sizePolicy` and `SizePolicy _lastPolicy`.
- `Control::measure(const SizePolicy&)` merges parent and child policies
  by taking the numerically stricter `Mode` and letting parent `Fixed`
  override child `Fixed`, losing child explicit dimensions.
- `Control::measure()` never applies `maximumSize()`.
- `Control::measure()` skips `onMeasure()` when
  `! _isMeasureInvalid && Fixed && Fixed && controls().empty()`.
- `Control::onRescale()` mutates `_sizePolicy.size()` in place via
  `scaling.align(...)`.
- `MeasureEvent` in `include/Pt/Forms/LayoutEvent.h` stores `SizePolicy`.
