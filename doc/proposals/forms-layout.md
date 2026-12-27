# Forms Layout

## Documents

- [Forms Layout Concept](../concepts/forms-layout.md)
- [Core Model and Control Contract](forms-layout-model.md)
- [Containers, Top-Level, and Layouts](forms-layout-containers.md)
- [Widgets, Migration, and Verification](forms-layout-widgets.md)
- [Layout Extensions](forms-layout-extensions.md)

## Open Tasks

- [size-limit](forms-layout-model.md#size-limit).
  Add interval-based `SizeLimit` with nested `SizeLimit::Extent`
  (non-negative `min`, finite `max` using `-1.0` internally for unbounded
  with `max()` returning `0.0`, without `infinity()` or `64000`),
  `unbounded()`, `atMost()`, `atLeast()`, `bounded()`, `exactly()`,
  `isBounded()`/`hasBounded*()`, `isExact()`/`hasExact*()`, axis setters,
  and `inset()`.

- [size-policy](forms-layout-model.md#size-policy).
  Redefine `SizePolicy` as a flat per-axis policy with
  `SizePolicy::Mode` (`Preferred`, `Fixed`, `Fill`), stored logical size,
  and convenience factories without colliding with
  `CanvasLayout::LayoutParams`.

- [widget-size-limits](forms-layout-model.md#widget-size-limits).
  Replace `_minimumSize` and `_maximumSize(64000, 64000)` on `Widget`
  with `SizeLimit _sizeLimit`, add `sizeLimit()`, `setSizeLimit()`,
  `boundedSize()`, `boundedLimit()`, `unsetMaximum*()`, and
  `SizeLimit`-based `onSetSizeLimits()` (including `WindowFrame` and
  `WorkspaceManager`), and update platform backends (`win32`, `x11`,
  `wayland`, `cocoa`, `WorkspaceFrame`) to use native unbounded limits
  and `boundedSize()`.

- [control-contract](forms-layout-model.md#control-contract).
  Replace the measure-input role of `SizePolicy` on `Control` with
  `SizeLimit`, redefine `SizePolicy` as sizing intent, derive effective
  inner limits via `Widget::boundedLimit()`, enforce `sizeLimit()` via
  `Widget::boundedSize()`, add `layoutSize()`, keep `resize()` decoupled
  from `SizePolicy`, avoid DPI rounding drift in `onRescale()`, and
  update `MeasureEvent`.

- [top-level-and-windows](forms-layout-containers.md#top-level-and-windows).
  Update `Form::measure()`, `Form::onProcessLayoutEvent()` (passing
  `bounds()` instead of measured size), `Form::onLayout()`, and
  `Window::autoSize()` to use `SizeLimit` and child sizing intent,
  including `Menu`, `MenuBar`, and `ComboBox` popups.

- [scroll-containers](forms-layout-containers.md#scroll-containers).
  Add `ScrollLayout::Mode` (`Preferred`, `Fit`, `Fill`) with
  `setMode()`, migrate `ScrollLayout`, `ScrollView` (with convergent
  re-measure before cross-axis scroll-bar checks and on-demand
  scroll-bar measure in `onLayout()`), and `ListBox` (returning
  `_scrollView.preferredSize()` plus insets), return intrinsic content
  sizes under unbounded limits, and drop hardcoded scrollbar
  `SizePolicy` overrides.

- [layout-containers](forms-layout-containers.md#layout-containers).
  Migrate `FlowLayout`, `DockingLayout`, `TableLayout`, `GridLayout`,
  `StackLayout`, and `CanvasLayout` to `SizeLimit`,
  `SizeLimit::inset()`, and `Control::layoutSize()`.

- [composite-controls](forms-layout-containers.md#composite-controls).
  Migrate `Panel`, `TabView`, `MenuBar`, and `Workspace` to `SizeLimit`
  and `Control::layoutSize()`.

- [leaf-widgets](forms-layout-widgets.md#leaf-widgets).
  Migrate all leaf widget `onMeasure()` overrides to `SizeLimit`,
  provide non-zero intrinsic widths for input/bar widgets under
  unbounded limits, fix `Label` unbounded wrapping, decouple `onLayout()`
  from `onMeasure()` side effects, and apply widget default `SizePolicy`s.

- [rework-size-policy](forms-layout-widgets.md#rework-size-policy).
  Migrate gallery, demo, and unit tests to the redefined `SizePolicy`,
  drop the former `Any` and `Maximum` modes and the measure-input role,
  and update `Pt-Forms` API documentation and instruction indexes.

- [verification](forms-layout-widgets.md#verification).
  Add unit tests covering `SizeLimit`, `SizePolicy`, `Widget::sizeLimit()`,
  `Control` fitting and limits, `TableLayout`, `FlowLayout`,
  `DockingLayout`, `ScrollLayout`, `ScrollView`, `Form`, and
  `Window::autoSize()`.

- [alignment-helpers](forms-layout-extensions.md#alignment-helpers).
  Add `Alignment::align()` and `Adjustment::align()` geometry helpers
  without adding cell alignment state onto `Control`.

- [container-alignment](forms-layout-extensions.md#container-alignment).
  Add container-appropriate cell alignment to `Form`, `Panel`,
  `StackLayout`, `GridLayout`, `TableLayout`, `FlowLayout` (cross-axis),
  and `DockingLayout`.

- [container-spacing](forms-layout-extensions.md#container-spacing).
  Add inter-item spacing (gap) support to `FlowLayout`, `GridLayout`,
  and `TableLayout`.

- [proportional-weights](forms-layout-extensions.md#proportional-weights).
  Add weighted `Fill` tracks to `TableLayout` and optional container
  weights to `FlowLayout` without coupling them to `SizePolicy::Fill`.

## Priority

1. Core types (`SizeLimit`, `SizePolicy`), `Widget::sizeLimit()` with
   platform backends, and `Control` contract (`forms-layout-model.md`).
2. Top-level (`Form`, `Window`), scroll containers (including two-step
   `ScrollView` measure), layouts, and composite controls
   (`forms-layout-containers.md`).
3. Leaf widgets, renderer intrinsic fallbacks, tests, documentation,
   and the in-place rework of `SizePolicy` (`forms-layout-widgets.md`).
4. Follow-up layout extensions: alignment helpers, container-specific
   alignment, spacing/gap, and proportional weights
   (`forms-layout-extensions.md`).
