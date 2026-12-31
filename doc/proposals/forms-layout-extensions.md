---
proposal: forms-layout.md
---

# Layout Extensions

This document records follow-up layout features that build cleanly on
the `SizeLimit` and `SizePolicy` foundation once the core migration is
complete. None of these features require changes to `Control`'s core
measure/layout contract or `SizePolicy`.

## Alignment Helpers

Files: `include/Pt/Forms/Alignment.h`, `include/Pt/Forms/Adjustment.h`.

Because different containers have fundamentally different alignment
semantics, cell alignment is **not** added to `Control` (avoiding
unused state on leaf controls, meaningless properties in `CanvasLayout`
or `ScrollLayout`, and name collisions with `Label::setAlignment()`).

Instead, share the pure placement math on the existing alignment value
types so each container exposes only the alignment semantics that match
its model:

- **`Alignment::align(const Gfx::RectF& cell, const Gfx::SizeF& size) const`**:
  returns a `Gfx::PointF` placing a box of `size` inside `cell`
  according to the 9-position `Alignment::Mode` (`TopLeft` ..
  `BottomRight`).
- **`Adjustment::align(double origin, double cellSpan, double itemSpan) const`**:
  returns a 1D coordinate placing `itemSpan` inside `[origin, origin + cellSpan]`
  for `Left` (start), `Center`, and `Right` (end).

## Container Alignment

Each container applies `Alignment` or `Adjustment` only where a child
(`Preferred` or `Fixed`) can be smaller than its allocated cell:

- **`Form` and `Panel`**: optional `contentAlignment()` /
  `setContentAlignment(Alignment)` (default `Alignment::TopLeft`),
  placing `_mainControl` / `_content` via `Alignment::align(cellRect, childSize)`
  where `childSize` is computed with `layoutSize(cellRect.size())`.
- **`StackLayout`**: optional `contentAlignment()` /
  `setContentAlignment(Alignment)` (default `Alignment::TopLeft`) for
  the active page when smaller than the stack area.
- **`GridLayout`**: `cellAlignment()` / `setCellAlignment(Alignment)`
  (default `Alignment::Center`, matching existing behavior in
  `GridLayout::onLayoutVertical`/`onLayoutHorizontal`).
- **`TableLayout`**: optional per-cell or per-track `Alignment`
  (default `Alignment::TopLeft`), for example right-aligned labels in a
  form column paired with fill-width editors.
- **`FlowLayout`**:
  - Main axis remains group alignment (`setCenter()` / optional
    `Adjustment` for the item group).
  - Cross axis uses 1D `Adjustment` (`crossAlignment()` /
    `setCrossAlignment(Adjustment)`, default `Adjustment::Left` = start
    of cross axis) for `Preferred` or `Fixed` children shorter than the cross
    extent.
- **`DockingLayout`**:
  - `Fill` children align in 2D (`Alignment`); edge-docked children
    align only along their free cross-axis (`Adjustment`), leaving the
    docked edge fixed.
- **`CanvasLayout` and `ScrollLayout`**: no cell alignment (explicit
  coordinates / scroll offsets govern position).

## Container Spacing

Files: `include/Pt/Forms/FlowLayout.h`, `src/Pt-Forms/FlowLayout.cpp`,
`include/Pt/Forms/GridLayout.h`, `src/Pt-Forms/GridLayout.cpp`,
`include/Pt/Forms/TableLayout.h`, `src/Pt-Forms/TableLayout.cpp`.

Add inter-item spacing (gap) directly on multi-item layouts so callers
do not have to emulate gaps via per-child `margin()` (which doubles
interior gaps and adds unwanted outer margins):

- **`FlowLayout`**: `spacing()` / `setSpacing(double s)` (default `0.0`).
  Insert `s` between consecutive visible children along the flow axis;
  measure adds `(visibleCount - 1) * s` when `visibleCount > 1`.
- **`GridLayout`**: `spacing()` / `setSpacing(double s)` and
  `setSpacing(double columnSpacing, double rowSpacing)` (default `0.0`).
  Insert column gap between columns and row gap between rows; account
  for gaps when deriving `maxCols`/`maxRows` for `_span == 0`.
- **`TableLayout`**: `columnSpacing()` / `rowSpacing()` /
  `setSpacing(double s)` / `setSpacing(double col, double row)`
  (default `0.0`). Account for `(nCols - 1) * colSpacing` and
  `(nRows - 1) * rowSpacing` when computing `contentWidth`/`contentHeight`
  and positioning cells.

All gap values align through `scaling().align(...)` during measure and
layout (keeping stored logical spacing values unmodified across DPI
changes).

## Proportional Weights

Files: `include/Pt/Forms/TableLayout.h`, `src/Pt-Forms/TableLayout.cpp`,
`include/Pt/Forms/FlowLayout.h`, `src/Pt-Forms/FlowLayout.cpp`.

### `TableLayout` Track Weights

`TableLayout::setColumn(col, SizeMode, double size = 0)` and
`TableLayout::setRow(row, SizeMode, double size = 0)` already accept a
`double size` parameter that is unused for `TableLayout::Fill`.

- For `TableLayout::Fill`, interpret `size > 0.0` as the track weight
  and `size <= 0.0` as weight `1.0` (100% compatible with existing
  `setColumn(col, TableLayout::Fill)` calls).
- In `TableLayout::computeTracks(...)`, sum the weights of all `Fill`
  tracks and distribute `leftover * (weight / totalWeight)`, assigning
  rounding remainder to the last `Fill` track as today.

### `FlowLayout` Item Weights

Because `Control`'s default `SizePolicy` is `(Fill, Fill)`, `FlowLayout`
must **not** use `SizePolicy::Fill` on the main axis to trigger leftover
distribution (doing so would unexpectedly stretch ordinary controls
added to a `FlowLayout`).

- Instead, store optional per-child weights on `FlowLayout` (default
  `0.0`, meaning intrinsic/fixed main-axis size):
  - `void addItem(Control& control, double weight = 0.0);`
  - `void setWeight(Control& control, double weight);`
  - `double weight(const Control& control) const;`
- When the flow axis is bounded (`hasMaximumWidth()`/`hasMaximumHeight()` or
  `minimumWidth()`/`minimumHeight() > 0`) and one or more
  visible children have `weight > 0.0`:
  1. First measure all non-weighted visible children (`weight == 0.0`)
     as usual and sum their widths/heights plus margins and spacing.
  2. Distribute remaining bounded space proportionally to each weighted
     child's `weight / totalWeight` and measure weighted children with
     `withExactWidth(share - margin)` / `withExactHeight(share - margin)` on
     the flow axis.
- When the flow axis is unbounded, weighted children measure with
  `withUnboundedWidth()` / `withUnboundedHeight()` (intrinsic size) so
  `Window::autoSize()` still wraps cleanly.
- Clean up stored weight entries in `FlowLayout::onRemoveControl()`.
