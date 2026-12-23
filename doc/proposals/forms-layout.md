# Forms Layout

## Documents

- [Forms Layout Concept](../concepts/forms-layout.md)
- [Core Model and Control Contract](forms-layout-model.md)
- [Containers, Top-Level, and Layouts](forms-layout-containers.md)
- [Widgets, Migration, and Verification](forms-layout-widgets.md)
- [Layout Extensions](forms-layout-extensions.md)

## Open Tasks

- [size-limit](forms-layout-model.md#size-limit).
  Add interval-based `SizeLimit` with nested `SizeLimit::Range`
  (non-negative `min`, optional finite `max` without `infinity()` or
  `64000`), `unbounded()`, `atMost()`, `atLeast()`, `range()`,
  `exactly()`, `clamp()`, `loosen()`, `apply()`, and `deflate()`
  helpers.

- [size-spec](forms-layout-model.md#size-spec).
  Add flat `SizeSpec` with `SizeSpec::Mode` (`Auto`, `Exact`, `Fill`),
  stored logical size, and convenience factories without colliding with
  `CanvasLayout::LayoutParams`.

- [widget-size-limits](forms-layout-model.md#widget-size-limits).
  Replace `_minimumSize` and `_maximumSize(64000, 64000)` on `Widget`
  with `SizeLimit _sizeLimit`, add `sizeLimit()`, `setSizeLimit()`,
  `clearMaximum*()`, and `SizeLimit`-based `onSetSizeLimits()`, and
  update platform backends (`win32`, `x11`, `wayland`, `cocoa`,
  `WorkspaceFrame`) to use native unbounded limits and `clamp()`.

- [control-contract](forms-layout-model.md#control-contract).
  Replace `SizePolicy` on `Control` with `SizeSpec` and `SizeLimit`,
  derive effective inner limits via `apply()`, enforce `sizeLimit()`,
  add `resolveSize()`, keep `resize()` decoupled from `SizeSpec`, avoid
  DPI rounding drift in `onRescale()`, and update `MeasureEvent`.

- [top-level-and-windows](forms-layout-containers.md#top-level-and-windows).
  Update `Form::measure()`, `Form::onLayout()`, and `Window::autoSize()`
  to use `SizeLimit` and child sizing intent, including `Menu`,
  `MenuBar`, and `ComboBox` popups.

- [scroll-containers](forms-layout-containers.md#scroll-containers).
  Add `ScrollLayout::ContentMode` (`Unbounded`, `FitViewport`,
  `MinViewport`), migrate `ScrollLayout`, `ScrollView` (with two-step
  scroll-bar measure), and `ListBox`, return intrinsic content sizes
  under unbounded limits, and drop hardcoded scrollbar `SizePolicy`
  overrides.

- [layout-containers](forms-layout-containers.md#layout-containers).
  Migrate `FlowLayout`, `DockingLayout`, `TableLayout`, `GridLayout`,
  `StackLayout`, and `CanvasLayout` to `SizeLimit`,
  `SizeLimit::deflate()`, and `Control::resolveSize()`.

- [composite-controls](forms-layout-containers.md#composite-controls).
  Migrate `Panel`, `TabView`, `MenuBar`, and `Workspace` to `SizeLimit`
  and `Control::resolveSize()`.

- [leaf-widgets](forms-layout-widgets.md#leaf-widgets).
  Migrate all leaf widget `onMeasure()` overrides to `SizeLimit`,
  provide non-zero intrinsic widths for input/bar widgets under
  unbounded limits, fix `Label` unbounded wrapping, decouple `onLayout()`
  from `onMeasure()` side effects, and apply widget default `SizeSpec`s.

- [remove-size-policy](forms-layout-widgets.md#remove-size-policy).
  Migrate gallery, demo, and unit tests, remove `SizePolicy.h` and all
  references, and update `Pt-Forms` API documentation and instruction
  indexes.

- [verification](forms-layout-widgets.md#verification).
  Add unit tests covering `SizeLimit`, `SizeSpec`, `Widget::sizeLimit()`,
  `Control` resolution and limits, `TableLayout`, `FlowLayout`,
  `DockingLayout`, `ScrollLayout`, `ScrollView`, `Form`, and
  `Window::autoSize()`.

- [alignment-helpers](forms-layout-extensions.md#alignment-helpers).
  Add `Alignment::align()` and `Adjustment::align()` geometry helpers
  without adding slot alignment state onto `Control`.

- [container-alignment](forms-layout-extensions.md#container-alignment).
  Add container-appropriate slot alignment to `Form`, `Panel`,
  `StackLayout`, `GridLayout`, `TableLayout`, `FlowLayout` (cross-axis),
  and `DockingLayout`.

- [container-spacing](forms-layout-extensions.md#container-spacing).
  Add inter-item spacing (gap) support to `FlowLayout`, `GridLayout`,
  and `TableLayout`.

- [proportional-weights](forms-layout-extensions.md#proportional-weights).
  Add weighted `Fill` tracks to `TableLayout` and optional container
  weights to `FlowLayout` without coupling them to `SizeSpec::Fill`.

## Priority

1. Core types (`SizeLimit`, `SizeSpec`), `Widget::sizeLimit()` with
   platform backends, and `Control` contract (`forms-layout-model.md`).
2. Top-level (`Form`, `Window`), scroll containers (including two-step
   `ScrollView` measure), layouts, and composite controls
   (`forms-layout-containers.md`).
3. Leaf widgets, renderer intrinsic fallbacks, tests, documentation,
   and removal of `SizePolicy` (`forms-layout-widgets.md`).
4. Follow-up layout extensions: alignment helpers, container-specific
   alignment, spacing/gap, and proportional weights
   (`forms-layout-extensions.md`).
