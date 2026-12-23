---
proposal: forms-layout.md
---

# Containers, Top-Level, and Layouts

This document specifies how top-level views, scroll containers, layout
managers, and composite controls measure and arrange children under
`SizeLimit` and `SizePolicy`.

## Top-Level and Windows

Files: `include/Pt/Forms/Form.h`, `src/Pt-Forms/Form.cpp`,
`include/Pt/Forms/Window.h`, `src/Pt-Forms/Window.cpp`,
`src/Pt-Forms/MenuBar.cpp`, `src/Pt-Forms/Menu.cpp`,
`src/Pt-Forms/ComboBox.cpp`.

### `Form`

- Replace `Form::measure(const SizePolicy&)` and
  `Form::onMeasure(const SizePolicy&)` with
  `Form::measure(const SizeLimit&)` and
  `Form::onMeasure(const SizeLimit&)`.
- `Form::onProcessMeasure()` measures `_mainControl` with
  `SizeLimit::exactly(size())`.
- `Form::onMeasure(const SizeLimit& limit)` returns
  `_mainControl ? _mainControl->measure(limit) : Gfx::SizeF(limit.minWidth(), limit.minHeight())`.
- `Form::onLayout(const Gfx::RectF& rect)` places `_mainControl` at
  `(0, 0)` with `_mainControl->fitSize(rect.size())`:
  - A default `(Fill, Fill)` root layout fills the client area.
  - A `Fixed(80, 24)` or `Content` root control keeps its preferred size
    instead of being forcibly stretched.

### `Window::autoSize`

- Replace `Window::autoSize(const SizePolicy&)` with
  `Window::autoSize(const SizeLimit&)`, and replace
  `SizePolicy _autoSizePolicy` with `SizeLimit _autoSizeLimit`.
- `Window::autoSize()` delegates to
  `autoSize(SizeLimit::unbounded())`.
- `Window::onMeasure(const SizeLimit& limit)` applies `Window`'s own
  `sizeLimit()` via `limit.toIntersected(sizeLimit())` before measuring content,
  and clamps the resulting size with `sizeLimit().clamp(...)`. An
  auto-sized window with both minimum and maximum bounds therefore
  passes a true `[min, max]` range down to its content.
- Call sites:
  - `MenuBar::onItemClicked()` and `Menu::onItemTriggered()` call
    `menu->autoSize()` (unbounded content sizing).
  - `ComboBox::showPopup()` calls:
    ```cpp
    _popup.setMaximumHeight(_maxHeight);
    SizeLimit limit(SizeLimit::Extent::exactly(size().width()),
                    SizeLimit::Extent::atMost(_maxHeight));
    _popup.autoSize(limit);
    ```
    Because `Fill` under `atMost(_maxHeight)` clamps to `[0, _maxHeight]`,
    a short dropdown shrinks to its items while a long dropdown caps at
    `_maxHeight` and enables scrolling.

## Scroll Containers

Files: `include/Pt/Forms/ScrollLayout.h`, `src/Pt-Forms/ScrollLayout.cpp`,
`include/Pt/Forms/ScrollView.h`, `src/Pt-Forms/ScrollView.cpp`,
`include/Pt/Forms/ListBox.h`, `src/Pt-Forms/ListBox.cpp`.

### `ScrollLayout`

Add a semantic enum `ScrollLayout::ContentMode` so scrolling policy is
expressed directly instead of reusing a low-level limit enum:

```cpp
enum ContentMode
{
    Unbounded   = 0, // child measures [0, unbounded] (free scrolling)
    FitViewport = 1, // child matches viewport [vp, vp] when bounded
    MinViewport = 2  // child is at least viewport [vp, unbounded] when bounded
};
```

- Replace `setContentMode(SizePolicy::Mode, SizePolicy::Mode)` with
  `setContentMode(ContentMode horizontal, ContentMode vertical)`.
- Default content modes:
  `_hmode = Unbounded`, `_vmode = Unbounded`.
- In `ScrollLayout::onMeasure(const SizeLimit& limit)`:
  - For each axis, derive the child `Extent` from content mode and `limit`:
    - `Unbounded`: `Extent::unbounded()`.
    - `FitViewport`: `e.hasMax()` -> `Extent::exactly(e.max())`, else
      `Extent::unbounded()`.
    - `MinViewport`: `e.hasMax()` -> `Extent::atLeast(e.max())`, else
      `Extent::atLeast(e.min())`. This allows a scrollable page (for
      example, a `DockingLayout` with a bottom footer) to fill the
      viewport when content is short and scroll naturally when content
      exceeds the viewport.
  - Compute `_maxX` and `_maxY` from child positions, preferred sizes,
    and scroll offsets as today, clamping `_maxX`/`_maxY` to the
    viewport extent only when `_hmode == FitViewport` (and `limit.hasMaxWidth()`)
    or `_vmode == FitViewport` (and `limit.hasMaxHeight()`).
  - Return `Gfx::SizeF(_maxX, _maxY)` as the intrinsic content size
    (not `limit`'s size, which would be `(0, 0)` when unbounded).
    `Control::measure()` clamps to `limit`'s `[min, max]` interval.
- In `ScrollLayout::onLayout(const Gfx::RectF& rect)`:
  - Keep existing scroll offset adjustment and `control->resize(control->preferredSize())`.

### `ScrollView`

- Replace `ScrollView::setContentMode(SizePolicy::Mode, SizePolicy::Mode)`
  with `setContentMode(ScrollLayout::ContentMode, ScrollLayout::ContentMode)`.
- Remove the hardcoded `SizePolicy` setup for `_scrollBarX` and
  `_scrollBarY` from `ScrollView::ScrollView()` (rely on `ScrollBar`'s
  default `SizePolicy` and renderer thickness).
- In `ScrollView::onMeasure(const SizeLimit& limit)` perform a two-step
  measure so wrapping content and cross-triggered scroll bars converge
  within the same layout pass instead of reading stale `_scrollBar.size()`
  or `isVisible()` state from the previous frame:
  1. Measure `_scrollLayout` with the full `limit`.
  2. When `_hasScrollBars` and `limit` is bounded on an axis:
     - Determine initial need:
       `needX = limit.hasMaxWidth() && _scrollLayout.maximumX() > limit.maxWidth()`,
       `needY = limit.hasMaxHeight() && _scrollLayout.maximumY() > limit.maxHeight()`.
     - Measure needed scroll bars to obtain their actual thickness
       (`barH` for `_scrollBarX`, `barW` for `_scrollBarY`) via
       `measure()` rather than `size()`.
     - Re-check cross-triggering: if adding `_scrollBarY` shrinks
       available width (`availW = max(0, maxW - barW)`) below
       `_scrollLayout.maximumX()`, enable `needX` and measure
       `_scrollBarX`; symmetrically if adding `_scrollBarX` shrinks
       available height below `_scrollLayout.maximumY()`, enable `needY`
       and measure `_scrollBarY`.
     - If either scroll bar is needed, compute
       `viewportLimit = limit.toShrunk(needY ? barW : 0.0, needX ? barH : 0.0)`
       and re-measure `_scrollLayout` with `viewportLimit` (so
       `FitViewport` / `MinViewport` wrapping content re-measures for
       the final viewport width/height in the same pass).
     - Re-measure active scroll bars to their final track lengths:
       `_scrollBarX` with
       `(viewportLimit.hasMaxWidth() ? Extent::exactly(viewportLimit.maxWidth()) : Extent::unbounded(),
         limit.vertical() with setMin(0.0))` and `_scrollBarY` with
       `(limit.horizontal() with setMin(0.0),
         viewportLimit.hasMaxHeight() ? Extent::exactly(viewportLimit.maxHeight()) : Extent::unbounded())`.
  3. Record `_needScrollBarX` / `_needScrollBarY` for `onLayout()` and
     return intrinsic content size `(_scrollLayout.maximumX(),
     _scrollLayout.maximumY())` plus needed scroll-bar thickness where
     applicable (rather than blindly returning the incoming size).
- In `ScrollView::onLayout(const Gfx::RectF& rect)`:
  - Show/hide `_scrollBarX` and `_scrollBarY` based on the resolved
    viewport check against `rect.size()`, shrink `_scrollLayout`'s
    assigned rectangle to the remaining `(width, height)` after
    subtracting visible scroll-bar thickness, and place `_scrollBarX`
    at `(0, height)` with `(width, _scrollBarX.preferredSize().height())`
    and `_scrollBarY` at `(width, 0)` with
    `(_scrollBarY.preferredSize().width(), height)`.
  - Compute scroll-bar ranges against the newly assigned viewport
    `(width, height)` (`maximumX() - width`, `maximumY() - height`)
    rather than reading `_scrollLayout.size()` (which is still stale
    until the asynchronous `ResizeEvent` is delivered).

### `ListBox`

- In `ListBox::ListBox()`, call
  `_scrollView.setContentMode(ScrollLayout::FitViewport, ScrollLayout::Unbounded)`.
- In `ListBox::onMeasure(const SizeLimit& limit)`:
  - Compute `hspace` and `vspace` from padding, `_scrollView.margin()`,
    and optional frame chrome.
  - Measure `_scrollView` with `limit.toShrunk(hspace, vspace)`.
  - Return `Gfx::SizeF(maximumX() + hspace, maximumY() + vspace)`.

## Layout Containers

All layout subclasses inherit `Control`'s default `SizePolicy(Fill, Fill)`.
All inset subtractions use `SizeLimit::toShrunk(...)` so unbounded
extents stay unbounded and bounded extents clamp cleanly at `0.0`.

### `FlowLayout`

Files: `include/Pt/Forms/FlowLayout.h`, `src/Pt-Forms/FlowLayout.cpp`.

- Horizontal directions (`Left`, `Right`):
  - `inner = limit.toShrunk(padding())`.
  - Measure each visible child with:
    - horizontal: `SizeLimit::Extent::unbounded()` (flow axis is
      unbounded so children report natural or explicit widths without
      consuming the whole row),
    - vertical: `inner.vertical().toShrunk(item->margin().topBottom())`.
  - Accumulate total width and maximum height (fixing the current
    double-counting of `padding().topBottom()` inside the loop in
    `FlowLayout::onMeasureHorizontal` and `padding().leftRight()` in
    `FlowLayout::onMeasureVertical`).
  - In `onLayoutLeft` / `onLayoutRight`: skip invisible children in both
    the centering sum and placement loops; the cell for each visible child
    is `(item->preferredSize().width(), availableHeight)`. Assign
    `item->resize(item->fitSize(cell))`.
- Vertical directions (`Top`, `Bottom`):
  - Symmetric: horizontal axis passes
    `inner.horizontal().toShrunk(item->margin().leftRight())`; vertical
    axis passes `SizeLimit::Extent::unbounded()`.
  - In `onLayoutTop` / `onLayoutBottom`: skip invisible children in both
    the centering sum and placement loops; the cell is
    `(availableWidth, item->preferredSize().height())`. Assign
    `item->resize(item->fitSize(cell))`.

### `DockingLayout`

Files: `include/Pt/Forms/DockingLayout.h`, `src/Pt-Forms/DockingLayout.cpp`.

- In `DockingLayout::onMeasure(const SizeLimit& limit)`:
  - Start with `SizeLimit remaining = limit.toShrunk(padding())`.
  - `Left` / `Right` children:
    - Measure with horizontal = a copy of `remaining.horizontal()` with
      `setMin(0.0)`, then `toShrunk(marginLR)` (edge takes only its
      preferred width up to remaining max, never forced to fill the
      whole remaining width), vertical =
      `remaining.vertical().toShrunk(marginTB)`.
    - Shrink `remaining` horizontally by `itemPrefW + marginLR`.
  - `Top` / `Bottom` children:
    - Measure with horizontal =
      `remaining.horizontal().toShrunk(marginLR)`, vertical = a copy of
      `remaining.vertical()` with `setMin(0.0)`, then
      `toShrunk(marginTB)`.
    - Shrink `remaining` vertically by `itemPrefH + marginTB`.
  - `Fill` children:
    - Measure each visible `Fill` child with `remaining.toShrunk(margin)`.
  - Aggregate intrinsic content size in reverse order (as today) plus
    `padding()`.
- In `DockingLayout::onLayout(const Gfx::RectF& rect)`:
  - Compute the edge or fill cell `cell` as today, and assign
    `child->resize(child->fitSize(cell))` so `Fixed` and `Content`
    children keep their fitted dimensions while `Fill` children expand
    to the cell.

### `TableLayout`

Files: `include/Pt/Forms/TableLayout.h`, `src/Pt-Forms/TableLayout.cpp`.

- `TableLayout::SizeMode` (`Preferred`, `Fixed`, `Fill`) continues to
  describe column and row tracks.
- In `TableLayout::measureItem(...)`:
  - Track `Fixed` or `Fill`: pass `SizeLimit::Extent::exactly(...)`
    with the track size minus child margin (when the track size is known).
  - Track `Preferred`: pass `SizeLimit::Extent::atMost(...)` with
    remaining available size minus child margin when bounded, or
    `Extent::unbounded()` when the table axis is unbounded.
- In `TableLayout::onMeasure(const SizeLimit& limit)`:
  - Keep the 3-pass track algorithm (non-fill columns -> column tracks ->
    fill columns in non-fill rows -> row tracks -> fill rows).
  - When `! limit.hasMaxWidth()` (unbounded width), compute fill columns
    from `limit.minWidth()` if `limit.minWidth() > 0` (at least filling
    the floor) or treat `Fill` columns as `Preferred` when
    `limit.minWidth() == 0` instead of collapsing leftover space to
    `0.0`. Do the same for `Fill` rows when `! limit.hasMaxHeight()`.
- In `TableLayout::onLayout(const Gfx::RectF& rect)`:
  - For each visible cell item, compute the cell
    `(std::max(0.0, columnSize - marginLR), std::max(0.0, rowSize - marginTB))`
    and assign `item->resize(item->fitSize(cell))`.

### `GridLayout`

Files: `include/Pt/Forms/GridLayout.h`, `src/Pt-Forms/GridLayout.cpp`.

- In `onMeasureVertical` / `onMeasureHorizontal`:
  - `inner = limit.toShrunk(padding())`.
  - Measure each visible child with `inner` with its minimum cleared
    (`setMin(0.0)` on each axis) and then `toShrunk(item->margin())`
    (never tight, so every cell child reports its natural or explicit
    size for uniform cell calculation).
  - Map existing `_span == 0` column/row derivation directly to
    `SizeLimit::Extent`:
    - `inner.isExactWidth()` -> `cols = maxCols` (or `isExactHeight()` -> `rows = maxRows`),
    - `inner.hasMaxWidth()` -> `cols = std::min(cols, maxCols)`,
    - unbounded -> `sqrt(visibleCount)` heuristic.
  - Count visible children consistently instead of using raw
    `controls().size()`.
  - Add `padding()` to the returned total size.
- In `onLayout`: keep uniform cell centering with
  `control->resize(control->preferredSize())`.

### `StackLayout`

Files: `include/Pt/Forms/StackLayout.h`, `src/Pt-Forms/StackLayout.cpp`.

- In `StackLayout::onMeasure(const SizeLimit& limit)`:
  - `inner = limit.toShrunk(padding())`.
  - Measure each item with `inner.toShrunk(item->margin())` and accumulate
    maximum width and height (including item margins) plus `padding()`.
- In `StackLayout::onLayout(const Gfx::RectF& rect)`:
  - Compute the cell `(std::max(0.0, rect.width() - hspace),
    std::max(0.0, rect.height() - vspace))` and assign
    `control->resize(control->fitSize(cell))`.

### `CanvasLayout`

Files: `include/Pt/Forms/CanvasLayout.h`, `src/Pt-Forms/CanvasLayout.cpp`.

- Keep nested `CanvasLayout::LayoutParams` unchanged (no name clash with
  `SizePolicy`).
- In `CanvasLayout::onMeasure(const SizeLimit& limit)`:
  - For each item, measure with `SizeLimit::exactly(params.size())`
    if `! params.size().isEmpty()`, or `SizeLimit::unbounded()`
    when `params.size()` is empty so items can opt into intrinsic sizing.
  - Compute the bounding box of stored positions and resolved sizes plus
    `padding()`.
- In `CanvasLayout::onLayout(const Gfx::RectF& rect)`:
  - Place each child at `params.position() + padding().topLeft()` with
    `! params.size().isEmpty() ? params.size() : control->preferredSize()`.

## Composite Controls

### `Panel`

Files: `include/Pt/Forms/Panel.h`, `src/Pt-Forms/Panel.cpp`.

- In `Panel::onMeasure(const SizeLimit& limit)`:
  - Compute frame chrome via `_styler.measureFrame(surface(), Gfx::SizeF(0, 0))`.
  - Measure `_content` with
    `limit.toShrunk(padding().leftRight() + _content->margin().leftRight() + frameW,
                    padding().topBottom() + _content->margin().topBottom() + frameH)`.
  - Return `_styler.measureFrame(surface(), contentSize)`.
- In `Panel::onLayout(const Gfx::RectF& rect)`:
  - Compute `_contentRect` and the available cell inside padding and margin,
    and assign `_content->resize(_content->fitSize(cell))`.

### `TabView`

Files: `include/Pt/Forms/TabView.h`, `src/Pt-Forms/TabView.cpp`.

- In `TabView::onMeasure(const SizeLimit& limit)`:
  - Measure tab bar size.
  - Measure `_stack` with
    `limit.toShrunk(padding().leftRight() + _stack.margin().leftRight(),
                    padding().topBottom() + tabBarSize.height() + _stack.margin().topBottom())`.
  - Return combined intrinsic size.
- `TabView::onLayout`: keep stack placement; `_stack` has default
  `(Fill, Fill)` and fills the content area.

### `MenuBar`

Files: `include/Pt/Forms/MenuBar.h`, `src/Pt-Forms/MenuBar.cpp`.

- Default `SizePolicy`: `(Fill, Content)` (fills bar width, stays single-row
  height).
- In `MenuBar::onMeasure(const SizeLimit& limit)`:
  - Measure `_layout` with
    `limit.toShrunk(padding().leftRight() + _layout.margin().leftRight(),
                    padding().topBottom() + _layout.margin().topBottom())`.
  - Return `_layout.preferredSize()` plus `padding()` and `_layout.margin()`.

### `Workspace`

Files: `include/Pt/Forms/Workspace.h`, `src/Pt-Forms/Workspace.cpp`.

- In `Workspace::onMeasure(const SizeLimit& limit)`:
  - If `_content`, measure `_content` with
    `limit.toShrunk(padding().leftRight() + _content->margin().leftRight(),
                    padding().topBottom() + _content->margin().topBottom())`
    and return `_content->preferredSize()` plus insets.
  - Otherwise return `Gfx::SizeF(padding().leftRight(), padding().topBottom())`.
- In `Workspace::onLayout(const Gfx::RectF& rect)`:
  - Assign `_content->resize(_content->fitSize(cell))`.

## Baseline

- `Form::onProcessMeasure()` sends `SizePolicy(Fixed, Fixed)` with
  `size()`, and `Form::onLayout()` always stretches `_mainControl` to
  `rect.size()`.
- `Window::autoSize()` stores `SizePolicy _autoSizePolicy`, and
  `ComboBox::showPopup()` passes `SizePolicy(Fixed, Preferred)` with
  height `0`.
- `ScrollLayout` and `ScrollView` expose `SizePolicy::Mode` in
  `setContentMode()`, return `policy.size()` from `onMeasure()`, and
  hardcode `SizePolicy` on `_scrollBarX`/`_scrollBarY`.
- `ScrollView::onMeasure()` reads stale `_scrollBar.size()` and
  `isVisible()` state from the previous frame, and `ScrollView::onLayout()`
  computes scroll ranges from stale `_scrollLayout.size()` instead of
  the newly assigned viewport size.
- Layouts subtract insets directly from `policy.size()` without handling
  unbounded axes or negative underflow, and `onLayout()` calls
  `child->resize(slot)` unconditionally.
- `FlowLayout::onMeasureHorizontal` / `onMeasureVertical` add `padding()`
  both inside the item loop and again at the end.
- `TableLayout::onMeasure()` collapses `Fill` tracks to `0` when the
  incoming policy width or height is `0`.
