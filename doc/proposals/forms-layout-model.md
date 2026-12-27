---
proposal: forms-layout.md
---

# Core Model and Control Contract

This document defines the redesign of `SizePolicy` as a pure per-axis
sizing intent, the replacement of `Widget`'s `64000` maximum-size
sentinel with `SizeLimit`, and specifies the measurement, caching,
limit clamping, scaling, and layout fitting rules on `Widget` and
`Control`.

See [Forms Layout Concept](../concepts/forms-layout.md) for the
underlying architectural model.

## Size Limit

Header: `include/Pt/Forms/SizeLimit.h` (header-only value type,
consistent with `SizePolicy`, `Spacing`, `Alignment`, and `Adjustment`;
add a forward declaration in `include/Pt/Forms/Api.h` if needed).

`SizeLimit` represents combined min/max bounds along the horizontal and
vertical axes. Each axis is a `SizeLimit::Extent` storing a non-negative
lower bound `_min` and an upper bound `_max`, using `-1.0` internally to
represent an unbounded upper limit (since all valid layout bounds are
non-negative, `0.0` remains a normal bounded maximum).

Because `SizeLimit` carries only pure min/max bounds (and no sizing
intent such as `Preferred`/`Fixed`/`Fill`), the same type serves both:
- the bounds a parent offers a child during `measure()`, and
- the size limits configured on a `Widget` or native `Window`.

Using `-1.0` internally instead of `std::numeric_limits<double>::infinity()`,
`std::numeric_limits<double>::max()`, or the `64000` sentinel keeps
`Extent` compact (two `double`s), keeps all coordinates finite and safe
under fast-math modes, and avoids `NaN` in equality checks (`inf - inf`)
and undefined behavior in `lround()` or integer casts. `max()` returns
`0.0` when `! isBounded()` so `-1.0` remains a private representation
detail and public getters never expose negative sizes.

```cpp
namespace Pt {

namespace Forms {

class SizeLimit
{
    public:
        class Extent
        {
            public:
                Extent(); // unbounded: _min = 0.0, _max = -1.0

                static Extent unbounded();                    // [0, unbounded]
                static Extent atMost(double max);             // [0, max]
                static Extent atLeast(double min);            // [min, unbounded]
                static Extent bounded(double min, double max); // [min, max]
                static Extent exactly(double value);          // [value, value]

                double min() const;
                double max() const;         // _max >= 0.0 ? _max : 0.0

                bool isBounded() const;     // _max >= 0.0
                bool isExact() const;       // isBounded() && isEqual(_min, _max)

                void setMin(double min);
                void setMax(double max);
                void unsetMax();            // sets _max = -1.0, keeps min

                bool operator==(const Extent& other) const;
                bool operator!=(const Extent& other) const;

            private:
                double _min;
                double _max;
        };

    public:
        SizeLimit(); // unbounded x unbounded
        SizeLimit(const Extent& horizontal, const Extent& vertical);

        static SizeLimit unbounded();
        static SizeLimit atMost(const Gfx::SizeF& max);
        static SizeLimit atMost(double maxWidth, double maxHeight);
        static SizeLimit atLeast(const Gfx::SizeF& min);
        static SizeLimit atLeast(double minWidth, double minHeight);
        static SizeLimit bounded(const Gfx::SizeF& min,
                                 const Gfx::SizeF& max);
        static SizeLimit exactly(const Gfx::SizeF& size);
        static SizeLimit exactly(double width, double height);

        const Extent& horizontal() const;
        void setHorizontal(const Extent& extent);

        const Extent& vertical() const;
        void setVertical(const Extent& extent);

        double minWidth() const;
        void setMinWidth(double min);

        double minHeight() const;
        void setMinHeight(double min);

        double maxWidth() const;
        void setMaxWidth(double max);
        void unsetMaxWidth();

        double maxHeight() const;
        void setMaxHeight(double max);
        void unsetMaxHeight();

        bool hasBoundedWidth() const;
        bool hasBoundedHeight() const;
        bool hasExactWidth() const;
        bool hasExactHeight() const;

        SizeLimit inset(double horizontal, double vertical) const;
        SizeLimit inset(const Spacing& spacing) const;

        bool operator==(const SizeLimit& other) const;
        bool operator!=(const SizeLimit& other) const;

    private:
        Extent _horizontal;
        Extent _vertical;
};

} // namespace

} // namespace
```

### Canonicalization and Operations

- **Invariants** (enforced by every factory, constructor, and setter):
  - `_min >= 0.0` (negative inputs clamp to `0.0`).
  - When `! isBounded()`, `_max` is always `-1.0` (and `max()` returns `0.0`).
  - When `isBounded()`, `_max >= _min` (if `max < min`, `min` wins:
    `_max = _min`; negative arguments to `setMax()`, `atMost()`, or
    `bounded()` clamp to `_min >= 0.0` and never turn an axis unbounded).
- **`operator==`**: compares `std::abs(_min - other._min) <= eps` and
  `std::abs(_max - other._max) <= eps`. Because unbounded extents always
  store `_max = -1.0` and bounded extents store `_max >= 0.0`, equal
  limits never miss the measure cache and bounded vs. unbounded extents
  are separated by at least `1.0`.
- **`inset(double horizontal, double vertical)`** / **`inset(const Spacing& spacing)`**:
  returns a copy with `horizontal` subtracted from `_horizontal`'s `_min`
  (clamped to `>= 0.0`) and, if `_horizontal.isBounded()`, from `_max`
  (clamped to `>= 0.0`), and symmetrically `vertical` subtracted from
  `_vertical`. Unbounded axes remain unbounded (`_max = -1.0`).
  `inset(const Spacing& s)` delegates to `inset(s.leftRight(), s.topBottom())`.
- **Clearing the minimum**: callers that must ignore a parent floor (see
  `Preferred` in [Step 1](#step-1-deriving-the-effective-inner-limit) or
  docked edges) copy the `SizeLimit` and call `setMinWidth(0.0)` /
  `setMinHeight(0.0)` (or `Extent::setMin(0.0)`), which preserves any upper
  bound.

## Size Policy

Header: `include/Pt/Forms/SizePolicy.h`

`SizePolicy` represents only a control's own sizing intent along each
axis. It replaces the existing `SizePolicy` (modes `Any`, `Preferred`,
`Maximum`, `Fixed`, which also served as the parent-to-child measure
input) in place; the parent-to-child input is now `SizeLimit`. The type
is named `SizePolicy` rather than `LayoutParams` to avoid shadowing
`CanvasLayout::LayoutParams` and to distinguish a control's
preferred/fixed/fill sizing intent from container-specific placement
attributes (`DockingOption`, table coordinates, canvas positions).

Because only `Fixed` carries a numeric dimension, `SizePolicy` stays flat
with a nested `enum Mode` (no nested 1D helper type and no 4-argument
constructor requiring dummy zero values).

```cpp
namespace Pt {

namespace Forms {

class SizePolicy
{
    public:
        enum Mode
        {
            Preferred = 0,
            Fixed     = 1,
            Fill      = 2
        };

    public:
        SizePolicy(); // horizontal = Fill, vertical = Fill, size = (0, 0)
        SizePolicy(Mode horizontal, Mode vertical);
        SizePolicy(Mode horizontal, Mode vertical, const Gfx::SizeF& size);

        static SizePolicy fill();
        static SizePolicy preferred();
        static SizePolicy fixed(const Gfx::SizeF& size);
        static SizePolicy fixed(double width, double height);

        Mode horizontal() const;
        void setHorizontal(Mode mode);
        void setHorizontal(Mode mode, double width);

        Mode vertical() const;
        void setVertical(Mode mode);
        void setVertical(Mode mode, double height);

        void setMode(Mode horizontal, Mode vertical);

        const Gfx::SizeF& size() const;
        void setSize(const Gfx::SizeF& size);
        void setSize(double width, double height);

        double width() const;
        void setWidth(double width);

        double height() const;
        void setHeight(double height);

        bool operator==(const SizePolicy& other) const;
        bool operator!=(const SizePolicy& other) const;

    private:
        Mode       _horizontal;
        Mode       _vertical;
        Gfx::SizeF _size;
};

} // namespace

} // namespace
```

### Design Rules for `SizePolicy`

- **Default**: `SizePolicy()` initializes `_horizontal = Fill`,
  `_vertical = Fill`, `_size = (0, 0)`.
  - Under `SizeLimit::exactly(...)` or `atLeast(...)`, a default
    control expands to satisfy the parent floor (preserving current
    behavior of `Form`, `DockingLayout`, `StackLayout`, `TabView`,
    `TableLayout`, and `FlowLayout` cross-axis, plus enabling
    `ScrollLayout::Fill` scroll pages).
  - Under `SizeLimit::atMost(...)` (`min = 0`) or
    `SizeLimit::unbounded()`, `Fill` resolves to the control's
    intrinsic size without inflating (preserving `Window::autoSize()`,
    `Menu`, `ComboBox` popups, `GridLayout`, `FlowLayout` main axis,
    `DockingLayout` edges, and `TableLayout` preferred tracks).
  - A control with `Fixed` keeps its declared logical size under every
    parent limit (enabling WYSIWYG designers and fixed-size panes
    without a global design-mode default that collapses normal UIs to
    `(0, 0)`).
- **Preserved stored size on mode toggle**: calling `setHorizontal(Preferred)`,
  `setVertical(Fill)`, or `setMode(Preferred, Preferred)` preserves `_size`
  so higher-level tools (such as a preferred-size toggle in a visual
  designer) can switch between `Fixed` and `Preferred` without losing the
  previous explicit dimensions.
- **Negative input clamping**: `setSize`, `setWidth`, `setHeight`, and
  constructors clamp negative dimensions to `0.0`.
- **Equality**: `operator==` compares modes and compares `_size` on every
  axis whose mode is `Fixed` (ignoring unused dimensions on `Preferred`/`Fill`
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
- `Gfx::SizeF boundedSize(const Gfx::SizeF& size) const;` (`public`):
  clamps `size.width()` against `_sizeLimit.horizontal()` and `size.height()`
  against `_sizeLimit.vertical()` (`std::max(min, isBounded ? std::min(value, max) : value)`).
- `SizeLimit boundedLimit(const SizeLimit& limit) const;` (`protected`):
  constrains an offered `limit` by this widget's own `_sizeLimit` along each
  axis so that this widget's `_sizeLimit` always bounds the result. When the
  offered interval and `_sizeLimit` do not overlap, `_sizeLimit` wins:
  1. `double newMin = clamp(offered.min(), own);`
  2. `bool newBounded = offered.isBounded() || own.isBounded();`
  3. If `offered.isBounded() && own.isBounded()`: `newMax = std::min(offered.max(), own.max());`
     else if `offered.isBounded()`: `newMax = offered.max();`
     else if `own.isBounded()`: `newMax = own.max();`
  4. If `newBounded`: `newMax = std::max(newMax, newMin);`
  5. The resulting axis extent is `newBounded ? Extent::bounded(newMin, newMax) : Extent::atLeast(newMin)`.

  For example, an offered `atLeast(600)` bounded by a widget limit of
  `atMost(500)` yields `exactly(500)`.
- Existing convenience accessors/setters remain ergonomic:
  - `Gfx::SizeF minimumSize() const` (returns `Gfx::SizeF(_sizeLimit.minWidth(), _sizeLimit.minHeight())`),
    `setMinimumSize(const Gfx::SizeF&)`, `setMinimumSize(double, double)`,
    `setMinimumWidth(double)`, `setMinimumHeight(double)`.
  - `setMaximumSize(const Gfx::SizeF&)`, `setMaximumSize(double, double)`,
    `setMaximumWidth(double)`, `setMaximumHeight(double)`.
  - `unsetMaximumSize()`, `unsetMaximumWidth()`, `unsetMaximumHeight()`.
  - Remove the unsafe `const Gfx::SizeF& maximumSize() const` getter
    (which previously relied on the `64000` sentinel); callers inspect
    `sizeLimit().hasBoundedWidth()` / `sizeLimit().maxWidth()` or call
    `boundedSize(...)`.
- Hook signature:
  - `Widget::onSetSizeLimits(const SizeLimit& limit)`, matching
    `WindowFrame::onSetSizeLimits(Window&, const SizeLimit& limit)`, and
    `WorkspaceManager::onSetSizeLimits(WorkspaceFrame&, const SizeLimit& limit)`.
- Platform backend updates:
  - **Win32** (`WM_GETMINMAXINFO`): set `ptMinTrackSize`; only overwrite
    `ptMaxTrackSize.x` when `limit.hasBoundedWidth()` and `ptMaxTrackSize.y`
    when `limit.hasBoundedHeight()`.
  - **X11** (`XSetWMNormalHints`): always set `PMinSize`; set `PMaxSize`
    only when `limit.hasBoundedWidth() || limit.hasBoundedHeight()` (using
    `INT_MAX` for an unbounded sibling axis when only one axis is capped).
  - **Wayland** (`xdg_toplevel_set_max_size`): pass `0` for any axis
    where `! limit.hasBoundedWidth()` / `! limit.hasBoundedHeight()` per the
    `xdg-shell` specification.
  - **Cocoa** (`[NSWindow setMaxSize:]`): pass `FLT_MAX` for any
    unbounded axis.
  - **Resize clamping** (`win32`, `x11`, `wayland`, `WorkspaceFrame`):
    replace the four duplicated 12-line min/max clamping blocks with
    `alignedSize = w.boundedSize(alignedSize);`.

## Control Contract

Files: `include/Pt/Forms/Control.h`, `src/Pt-Forms/Control.cpp`,
`include/Pt/Forms/LayoutEvent.h`.

### API Changes on `Control`

`Control` keeps `SizePolicy _sizePolicy`, `sizePolicy()`, and
`setSizePolicy(const SizePolicy&)`, but `SizePolicy` now describes only
the control's own sizing intent (see [Size Policy](#size-policy)).

| Old | New |
|---|---|
| `SizePolicy _lastPolicy` | `SizeLimit _lastLimit` |
| `Gfx::SizeF measure(const SizePolicy&)` | `Gfx::SizeF measure(const SizeLimit&)` |
| `virtual Gfx::SizeF onMeasure(const SizePolicy&)` | `virtual Gfx::SizeF onMeasure(const SizeLimit&)` |
| `virtual void onSetSizeLimits(const Gfx::SizeF&, const Gfx::SizeF&)` | `virtual void onSetSizeLimits(const SizeLimit&)` |
| (none) | `Gfx::SizeF layoutSize(const Gfx::SizeF& cell) const` |

### `setSizePolicy`

```cpp
void Control::setSizePolicy(const SizePolicy& policy)
{
    if(_sizePolicy == policy)
        return;

    _sizePolicy = policy;
    relayout();
}
```

`_sizePolicy` stores the unaligned logical size. `setSizePolicy` must not
overwrite `_sizePolicy` with `scaling().align(...)`. Pixel alignment is
applied only to derived outputs (`_preferredSize`, `layoutSize()`, and
layout geometry).

### Decoupling `resize()` from `SizePolicy`

`Control::onRequestResize(const Gfx::SizeF& size)` must **not** modify
`_sizePolicy`. All layouts call `child->resize(...)` during `onLayout()`.
Writing arranged sizes back into `_sizePolicy` would corrupt explicit
sizes, break shrinking when a window narrows, and conflate layout output
with measure input.

- `setSizePolicy()` / `sizePolicy()` is the input to `measure()`.
- `resize()` / `size()` is the current geometry assigned by a layout or
  explicitly placed inside a non-layout container.

### Step 1: Deriving the Effective Inner Limit

Before calling `onMeasure()`, `Control::measure(const SizeLimit& limit)`
derives `SizeLimit inner` locally from `limit` and `_sizePolicy`, and
applies `Widget::boundedLimit()` once so that containers and wrapping
widgets measure their children or text for the control's actual inner
bounds (for example, a `Panel` with `Fixed(220)` width, a wrapping
`Label` with `Fixed(120)` width and `Preferred` height, or a `Control`
with `setMaximumWidth(200)` under an unbounded parent):

1. Start with `SizeLimit policyLimit = limit;` and adjust each axis
   according to `_sizePolicy`:

| Child `SizePolicy::Mode` | Adjusted axis `SizeLimit::Extent` |
|---|---|
| `Fixed(v)` | `Extent::exactly(v)` |
| `Preferred` | `setMinWidth(0.0)` / `setMinHeight(0.0)` |
| `Fill` | unchanged |

2. Apply `SizeLimit inner = boundedLimit(policyLimit);`.

Note how compact and uniform this is:
- `Fixed(v)` becomes `Extent::exactly(v)`, and `boundedLimit()` clamps it
  into the widget's own `sizeLimit()` (producing `Extent::exactly(clampedV)`).
- `Preferred` clears the parent floor first so a `Preferred` container
  under `Extent::exactly(800)` or `Extent::atLeast(300)` passes
  `atMost(800)` (or `unbounded()`) to its children, while `boundedLimit()`
  still honors its own `sizeLimit()`.
- `Fill` applies `boundedLimit()` to the full parent extent (so
  `Extent::exactly(800)` with `maximumWidth(500)` becomes
  `Extent::exactly(500)`, and `Extent::atLeast(300)` with no upper limit
  stays `Extent::atLeast(300)`).

### Step 2: Calling `onMeasure` and Resolving Axes

1. **Cache check**: if `! _isMeasureInvalid && limit == _lastLimit`,
   return `_preferredSize`.
2. Record `_lastLimit = limit`.
3. Compute `SizeLimit inner = boundedLimit(policyLimit)` as in Step 1.
4. Compute `Gfx::SizeF intrinsic = onMeasure(inner)`.
   - `Control::measure()` does **not** skip `onMeasure()` solely because
     both axes are `Fixed`. Containers with `Fixed` dimensions still need
     to measure their children for `inner`, and leaf widgets may still
     rely on `onMeasure()` until all widget layout passes are decoupled.
     The cache check in step 1 avoids redundant work when nothing
     changed.
5. Resolve each axis against parent extent `p` (using a local clamping
   helper in `Control.cpp`):

| Child `SizePolicy::Mode` | Unclamped resolved length (`raw`) | Behavior across all 5 parent `Extent` forms |
|---|---|---|
| `Fixed(v)` | `v` | Parent extent never overrides `Fixed`. |
| `Preferred` | `p.isBounded() ? std::min(intrinsicVal, p.max()) : intrinsicVal` | Ignores `p.min`; caps at `p.max` when `p.isBounded()`. |
| `Fill` | `std::max(p.min(), p.isBounded() ? std::min(intrinsicVal, p.max()) : intrinsicVal)` | `unbounded`: `intrinsic`; `atMost(m)`: `min(intrinsic, m)`; `atLeast(n)`: `max(intrinsic, n)`; `bounded(n, m)`: `clamp(intrinsic, n, m)`; `exactly(s)`: `s`. |

6. Bound the resolved `(rawWidth, rawHeight)` with `boundedSize(raw)` and
   align to the physical pixel grid via `scaling().align(...)`.
7. Store `_preferredSize`, clear `_isMeasureInvalid`, set
   `_isLayoutInvalid = true`, and return `_preferredSize`.

Default `Control::onMeasure(const SizeLimit&)` returns
`Gfx::SizeF(0, 0)`. A plain `Control` with `Fixed(80, 24)` still
measures `(80, 24)` because the axis resolution selects the stored size
for `Fixed` axes.

### Layout-Pass Size Resolution (`Control::layoutSize`)

During `onLayout(const Gfx::RectF& rect)`, containers compute a cell
`Gfx::SizeF cell` for each visible child and call
`child->layoutSize(cell)` instead of blindly calling
`child->resize(cell)`. `layoutSize()` only computes the size; it does
not change the control:

- Start from the per-axis target:
  - Axis `Fixed`: `_preferredSize` on that axis (already bounded and
    aligned; the parent cell never overrides `Fixed`).
  - Axis `Preferred`: `std::min(_preferredSize, cell)` so a `Preferred`
    child never stretches beyond its intrinsic size, while still
    shrinking cleanly if the layout rect is tighter than the last
    measure.
  - Axis `Fill`: `cell`.
- Apply `boundedSize(...)` and `scaling().align(...)` to non-`Fixed`
  axes, keeping `Fixed` axes at `_preferredSize`.

This guarantees measure and layout agree for every combination of
`Fixed`, `Preferred`, and `Fill`.

### Rescale Handling (`Control::onRescale`)

In `Control::onRescale(double scaleFactor)`:
- Remove `_sizePolicy.setSize(scaling.align(_sizePolicy.size()))`.
  `_sizePolicy` stays in unaligned logical coordinates, preventing
  cumulative DPI drift across repeated scale changes.
- Keep `invalidate()` and `relayout()` so `_preferredSize` is recomputed
  and aligned under the new scale factor.

### `MeasureEvent`

In `include/Pt/Forms/LayoutEvent.h`, update `MeasureEvent` to carry
`SizeLimit` instead of the old `SizePolicy`:
- Replace `#include <Pt/Forms/SizePolicy.h>` with
  `#include <Pt/Forms/SizeLimit.h>`.
- Replace `sizePolicy()` / `setSizePolicy()` with
  `limit()` / `setLimit()`.

## Baseline

- `Widget` stores `Gfx::SizeF _minimumSize(0, 0)` and
  `Gfx::SizeF _maximumSize(64000, 64000)`, passing `64000` into native
  window APIs on Win32, X11, Wayland, and Cocoa and duplicating resize
  clamping across four `WindowImpl`/`WorkspaceFrame` implementations.
- `Control` stores the current `SizePolicy _sizePolicy` and
  `SizePolicy _lastPolicy`, where `SizePolicy` has the modes `Any`,
  `Preferred`, `Maximum`, and `Fixed`, and is used both as the control's
  own intent and as the parent-to-child measure input.
- `Control::measure(const SizePolicy&)` merges parent and child policies
  by taking the numerically stricter `Mode` and letting parent `Fixed`
  override child `Fixed`, losing child explicit dimensions.
- `Control::measure()` never applies `maximumSize()`.
- `Control::measure()` skips `onMeasure()` when
  `! _isMeasureInvalid && Fixed && Fixed && controls().empty()`.
- `Control::onRescale()` mutates `_sizePolicy.size()` in place via
  `scaling.align(...)`.
- `MeasureEvent` in `include/Pt/Forms/LayoutEvent.h` stores `SizePolicy`.
