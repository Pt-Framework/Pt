---
proposal: forms-layout.md
---

# Widgets, Migration, and Verification

This document covers leaf-widget measurement contracts, renderer
intrinsic fallbacks under unbounded limits, decoupling of `onMeasure()`
side effects, default `SizePolicy` assignments, the in-place rework of
`SizePolicy`, and verification criteria.

## Leaf Widgets

Every `onMeasure(const SizePolicy&)` override (current `SizePolicy`) becomes
`onMeasure(const SizeLimit&)`. The contract of `onMeasure()` is:

- Return the **intrinsic** logical content + padding + chrome size for
  the given effective `SizeLimit`.
- Do not implement `Fixed` or `Fill` resolution inside `onMeasure()`;
  `Control::measure()` handles mode resolution, `sizeLimit()` clamping,
  and pixel alignment.
- Only read `limit.maxWidth()` when `limit.hasBoundedWidth()` is true, and
  only read `limit.maxHeight()` when `limit.hasBoundedHeight()` is true.

### Default `SizePolicy` per Widget Category

| Widget(s) | Default `SizePolicy` | Rationale |
|---|---|---|
| `Control`, all `Layout`s, `Panel`, `TabView`, `ListBox`, `ScrollView`, `Workspace` | `(Fill, Fill)` | Fills definite (`exactly`) and lower-bounded (`atLeast`) cells; shrinks to content under `atMost` / `unbounded`. |
| `PushButton`, `CheckBox`, `Label`, `ListBoxItem`, `MenuItemBase`, `MenuBarItem` | `(Fill, Fill)` | Preserves current fill in `TabView`, `DockingLayout::Fill`, `TableLayout::Fill`, and `FlowLayout` cross-axis while measuring intrinsically under `atMost` / `unbounded`. |
| `MenuBar` | `(Fill, Preferred)` | Spans available width while keeping single-row height. |
| `LineEdit`, `SpinBox`, `ComboBox`, `Slider`, `ProgressBar` | `(Fill, Preferred)` | Expands across horizontal cells while keeping natural single-line or bar height. |
| `ScrollBar` (`Horizontal`) | `(Fill, Preferred)` | Expands along track length while keeping renderer thickness. |
| `ScrollBar` (`Vertical`) | `(Preferred, Fill)` | Expands along track length while keeping renderer thickness. |

`ScrollBar`'s constructor sets the orientation-appropriate default
`SizePolicy` (`(Fill, Preferred)` for `Horizontal` and
`(Preferred, Fill)` for `Vertical`); orientation is fixed at
construction.

### Intrinsic Fallbacks for Widgets Without Natural Width

Several widgets currently pass `policy.width()` directly into
`_styler.measureFrame(surface(), Gfx::SizeF(policy.width(), 0))`. Under
an unbounded `SizeLimit`, `limit.hasBoundedWidth()` is false and
`limit.maxWidth()` is `0.0`, which would collapse these controls when
measured in `Window::autoSize()`, `FlowLayout(Left)`, or
`TableLayout::Preferred`.

Update these widgets and their `PlatinumStyle` renderers so `onMeasure()`
returns a sensible, style-defined intrinsic default width independent of
`limit.maxWidth()`:

- **`LineEdit`**: pass a default intrinsic content width (for example,
  the advance of a representative sample string or a style constant such
  as `120.0` logical px) to `_styler.measureFrame()` instead of
  `policy.width()`.
- **`SpinBox`**: same approach for the numeric entry width (for example,
  based on min/max formatted digit width or a style default such as
  `60.0` logical px) plus the step buttons and insets.
- **`ComboBox`**: pass a style-defined default intrinsic entry width
  (such as `100.0` logical px, matching `LineEdit` and `ProgressBar`)
  plus button and frame chrome rather than reading `_items` (whose
  `Popup` is disconnected before first open and whose `ListBox` does not
  expose item iteration).
- **`Slider`**: `PlatinumSliderRenderer::onMeasureFrame()` returns a
  sensible default track length (for example `100.0` logical px) when
  `contentSize.width() == 0`, matching `PlatinumProgressBarRenderer`.
- **`ProgressBar`**: pass `Gfx::SizeF(0, 0)` to `_styler.measureFrame()`
  so `PlatinumProgressBarRenderer::onMeasureBar()` supplies its built-in
  intrinsic width (`100.0`) and height instead of echoing `policy.width()`.
- **`ScrollBar`**: `PlatinumScrollBarRenderer::onMeasureFrame()` returns
  `(defaultTrackLength, thickness)` for horizontal bars and
  `(thickness, defaultTrackLength)` for vertical bars when the track
  dimension of `contentSize` is `0` (for example `48.0` x `16.0`).

Because all of these widgets use `Fill` on their stretch axis, they
still expand seamlessly to any `exactly` or `atLeast` cell while
measuring cleanly under `atMost` and `unbounded`.

### Text Wrapping in `Label`

Files: `include/Pt/Forms/Label.h`, `src/Pt-Forms/Label.cpp`.

In `Label::onMeasure(const SizeLimit& limit)`:
- Only call `block.setMaxWidth(availableWidth)` when `limit.hasBoundedWidth()`
  is true, where `availableWidth` is `limit.maxWidth()` minus
  `padding().leftRight()` and frame chrome (clamped to `>= 0.0`).
- When `! limit.hasBoundedWidth()`, leave `TextBlock` unconstrained so
  single-line text in `Menu` or `Window::autoSize()` is never wrapped
  word-by-word at width `0`.

### Decoupling `onLayout()` from `onMeasure()` Side Effects

Three existing leaf widgets cache metrics during `onMeasure()` that
`onLayout()` reads directly:
- `PushButton`: `_textMetrics`, `_fontMetrics`, `_measuredIconSize`.
- `Label`: `_measuredIconSize`.
- `ListBoxItem`: `_fontMetrics`, `_measuredIconSz`, `_measuredTextSz`.

Ensure `onLayout()` in each of these widgets computes or refreshes those
values when they have not been populated (or computes them directly in
`onLayout()`), so layout and painting remain valid even if a control is
resized directly without a prior `onMeasure()` call.

### Remaining Leaf Widgets

- `CheckBox`: update `onMeasure(const SizeLimit&)` signature;
  already computes pure intrinsic size.
- `ListBoxItem`: update `onMeasure(const SizeLimit&)` and
  `onMeasureContent(const SizeLimit&, ...)`.
- `MenuBarItem` and `MenuItemBase`: update `onMeasure(const SizeLimit&)`
  signature.

## Rework Size Policy

Once all internal modules, demos, gallery pages, and tests are migrated:

1. Redefine `include/Pt/Forms/SizePolicy.h` in place as the per-axis
   `Preferred`/`Fixed`/`Fill` policy described in
   [forms-layout-model.md](forms-layout-model.md#size-policy). The former
   `Any`/`Preferred`/`Maximum`/`Fixed` modes (`Any` and `Maximum` are
   removed; `Fixed` and `Preferred` stay with new meaning), the stored
   size as measure input, and the use as measure input are removed;
   `SizeLimit` is the measure input.
2. Update call sites in:
   - `src/Pt-Forms/gallery/MainWindow.cpp` (`_navPanel.setSizePolicy(...)` with a width-only `Fixed` policy via `setHorizontal(SizePolicy::Fixed, 220)`)
   - `src/Pt-Forms/gallery/CollectionPages.cpp` (height-only `Fixed` policy via `setVertical(SizePolicy::Fixed, 36)`, `SizePolicy::preferred()`)
   - `src/Pt-Forms/demo/MainWindow.cpp` (height-only `Fixed` policy via `setVertical(SizePolicy::Fixed, 40)`, `fixed(100, 40)`, `fixed(200, 400)`, `fixed(500, 1100)`, `fixed(500, 600)`)
   - `src/Pt-Forms/tests/TableLayoutTest.cpp` (update `VerticalFill`/`NestedFill` and related tests to pass `SizeLimit::exactly(...)` where definite viewport sizing is tested)
3. Do not keep a compatibility shim for the old `SizePolicy` modes;
   maintaining both models obscures the contract.
4. Update Doxygen documentation and instruction indexes:
   - `include/Pt/Forms/Api-Updating.h`
   - `include/Pt/Forms/Api-Layouts.h`
   - `include/Pt/Forms/Widget.h`, `Control.h`, `Window.h`, `Form.h`, `ScrollView.h`, `ScrollLayout.h`
   - `.github/instructions/pt-forms-api-updating.instructions.md`

## Verification

Add unit tests in `src/Pt-Forms/tests/` (extending `TableLayoutTest.cpp`
and adding dedicated suites for `SizeLimit`, `SizePolicy`, `Widget`,
`Control`, `FlowLayout`, `DockingLayout`, `ScrollLayout`, and
`Form`/`Window`):

1. **Axis resolution matrix**: verify all 15 combinations of
   `SizePolicy::{Preferred, Fixed, Fill}` x `SizeLimit::Extent::{unbounded,
   atMost, atLeast, bounded, exactly}`, specifically confirming:
   - `Fixed(80, 24)` measures `(80, 24)` under every parent extent.
   - `Fill` expands to `exactly(s)`, satisfies `atLeast(n)` while
     growing beyond `n` when content is larger, clamps into `bounded(n, m)`,
     caps at `atMost(m)` without inflating, and uses intrinsic size when
     `unbounded`.
   - `Preferred` ignores `min` (`atLeast`, `bounded`, `exactly`) and stays at
     intrinsic size capped by `max` when `isBounded()`.
2. **Widget limits and tie-breaking**: verify `setMinimum*()`,
   `setMaximum*()`, `unsetMaximum*()`, `boundedSize()`, `boundedLimit()`,
   and `min > max` (minimum wins) across all three `SizePolicy` modes,
   including `Fill` under `exactly(800)` with `maximumWidth(500)`
   resolving to `500` in both `inner` and final size, and confirming no
   `64000` default limit exists.
3. **Effective inner limit**:
   - A wrapping control with `Fixed(120)` width and `Preferred` height inside
     an `exactly(800, 600)` parent wraps at `120`, not `800`.
   - A `Preferred` container inside an `exactly(800, 600)` parent passes
     `atMost(800, 600)` (minimum cleared via `setMinWidth(0.0)` /
     `setMinHeight(0.0)`), not `exactly`, to its `Fill` children.
   - A control with `setMaximumWidth(200)` inside an `unbounded()` parent
     receives `atMost(200)` in `onMeasure()`.
4. **Decoupling of `resize()` and `SizePolicy`**: calling `resize()` during
   layout does not mutate `sizePolicy()`, and narrowing the parent shrinks
   the control back down without ratcheting.
5. **DPI rescale invariance**: switching scale factor (`1.0 -> 1.5 ->
   1.25 -> 1.0`) preserves exact logical `sizePolicy()` values without
   rounding drift.
6. **Cache and finite-value invariants**: equal limits hit the cache;
   changing bounds, `SizePolicy`, `Widget::sizeLimit()`, or calling
   `relayout()` invalidates it; unbounded extents store `-1.0` internally
   and return `0.0` from `max()` (never `inf` or `NaN`), and negative
   inputs to `setMax()` / `atMost()` / `bounded()` clamp to `min >= 0.0`
   rather than turning an axis unbounded.
7. **Containers and top-level**:
   - `Form::onProcessLayoutEvent()` passes `bounds()` (not measured size)
     to `Form::onLayout()`, and `Form::onLayout()` keeps `Fixed` and
     `Preferred` root controls at their preferred size while stretching
     `Fill` root controls.
   - `ComboBox`-style `Window::autoSize(SizeLimit(Extent::exactly(w), Extent::atMost(maxH)))`
     shrinks for short content and caps for tall content.
   - `Window::autoSize()` with `setMinimumSize()` and `setMaximumSize()`
     passes a bounded `[min, max]` extent to content.
   - `ScrollLayout` supports the modes `Preferred`, `Fit`, and `Fill`
     (short content fills viewport; tall content grows and scrolls).
   - `ScrollView` converges in one measure pass when a vertical scroll
     bar narrows a wrapping `Fit` child (and when adding one scroll bar
     triggers the perpendicular scroll bar), does **not** falsely
     trigger a horizontal scroll bar when a `Fit` child (such as
     `ListBox`) shrinks to accommodate a vertical scroll bar, handles
     direct `onLayout()` without a prior `onMeasure()` by measuring
     needed scroll bars on demand, and updates scroll-bar ranges in
     `onLayout()` against the newly assigned viewport size.
   - `ListBox::onMeasure()` returns `_scrollView.preferredSize()` plus
     insets without double-counting `_scrollView.margin()` or dropping
     scroll-bar thickness.
   - `TableLayout` passes all existing tests (migrated to `SizeLimit`)
     plus unbounded measure (no collapse of `Fill` tracks), `atMost`
     measure (`Fill` tracks stay intrinsic instead of inflating to
     `max`), `atLeast` measure (`Fill` tracks fill the floor when short
     and grow without clipping when content exceeds the floor), and
     `Fixed`/`Preferred` children inside `Fill` tracks.
   - `GridLayout` with `_span == 0` uses `min(round(sqrt(n)), maxCols)`
     under `atMost` (never collapsing to `0`) and handles cross-axis
     bounded capping without division by zero.
   - `FlowLayout` does not double-count padding, skips invisible
     children during centered layout, and respects `Fixed`/`Preferred`
     children on the cross-axis.
   - `LineEdit`, `SpinBox`, `ComboBox`, `Slider`, `ProgressBar`, and
     `ScrollBar` measure non-zero intrinsic sizes under `unbounded()`.
8. **Full build**: global `jam.bat` build succeeds with no remaining uses
   of the former `SizePolicy` modes (`Any`, `Maximum`), `policy.size()`,
   or `onMeasure(const SizePolicy&)` across `Pt-Forms`, gallery, demo, and
   tests.

## Baseline

- Leaf widgets override `onMeasure(const SizePolicy&)`, where the current
  `SizePolicy` (`Any`/`Preferred`/`Maximum`/`Fixed` plus a size) is the
  measure input.
- `LineEdit`, `SpinBox`, `ComboBox`, `Slider`, `ProgressBar`, and
  `ScrollBar` derive intrinsic width from `policy.width()` or
  `policy.size()`, collapsing to near-zero when `policy.width() == 0`.
- `Label::onMeasure()` unconditionally calls
  `block.setMaxWidth(policy.size().width())`, causing word-by-word
  wrapping when `policy.size().width() == 0`.
- `PushButton`, `Label`, and `ListBoxItem` rely on member variables
  populated during `onMeasure()` inside `onLayout()`.
- `include/Pt/Forms/SizePolicy.h` is referenced across 65 files in
  `include/Pt/Forms/` and `src/Pt-Forms/`; their call sites change with
  the redefinition.
