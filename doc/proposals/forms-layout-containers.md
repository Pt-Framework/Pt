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
- `Form::onProcessLayoutEvent()` passes `bounds()` (the form's actual
  client rectangle `(0, 0, size())`) to `onProcessLayout()` rather than
  `Gfx::RectF(position(), measuredSize)`. Otherwise a `Fixed` or
  `Preferred` root control would cause `Form::onLayout()` to receive the
  child's measured size instead of the form's client area (breaking
  clamping and future `contentAlignment`).
- `Form::onMeasure(const SizeLimit& limit)` returns
  `_mainControl ? _mainControl->measure(limit) : Gfx::SizeF(limit.minWidth(), limit.minHeight())`.
- `Form::onLayout(const Gfx::RectF& rect)` places `_mainControl` at
  `(0, 0)` with `_mainControl->layoutSize(rect.size())`:
  - A default `(Fill, Fill)` root layout fills the client area.
  - A `Fixed(80, 24)` or `Preferred` root control keeps its preferred size
    instead of being forcibly stretched.

### `Window::autoSize`

- Replace `Window::autoSize(const SizePolicy&)` with
  `Window::autoSize(const SizeLimit&)`, and replace
  `SizePolicy _autoSizePolicy` with `SizeLimit _autoSizeLimit`.
- `Window::autoSize()` delegates to
  `autoSize(SizeLimit::unbounded())`.
- `Window::onMeasure(const SizeLimit& limit)` applies `Window`'s own
  `sizeLimit()` via `boundedLimit(limit)` before measuring content,
  and bounds the resulting size with `boundedSize(...)`. An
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

Add a semantic enum `ScrollLayout::Mode` so scrolling behavior is
expressed directly instead of reusing a low-level limit enum:

```cpp
enum Mode
{
    Preferred = 0, // child measures [0, unbounded] (free scrolling)
    Fit       = 1, // child matches viewport [vp, vp] when bounded
    Fill      = 2  // child is at least viewport [vp, unbounded] when bounded
};
```

- Replace `setContentMode(SizePolicy::Mode, SizePolicy::Mode)` with
  `setMode(Mode horizontal, Mode vertical)`.
- Default modes:
  `_hmode = Preferred`, `_vmode = Preferred`.
- In `ScrollLayout::onMeasure(const SizeLimit& limit)`:
  - For each axis, derive the child `Extent` from the mode and `limit`:
    - `Preferred`: `Extent::unbounded()`.
    - `Fit`: `e.isBounded()` -> `Extent::exactly(e.max())`, else
      `Extent::unbounded()`.
    - `Fill`:  `e.isBounded()` -> `Extent::atLeast(e.max())`, else
      `Extent::atLeast(e.min())`. This allows a scrollable page (for
      example, a `DockingLayout` with a bottom footer) to fill the
      viewport when content is short and scroll naturally when content
      exceeds the viewport.
  - Compute `_maxX` and `_maxY` from child positions, preferred sizes,
    and scroll offsets as today, clamping `_maxX`/`_maxY` to the
    viewport extent only when `_hmode == Fit` (and `limit.hasBoundedWidth()`)
    or `_vmode == Fit` (and `limit.hasBoundedHeight()`).
  - Return `Gfx::SizeF(_maxX, _maxY)` as the intrinsic content size
    (not `limit`'s size, which would be `(0, 0)` when unbounded).
    `Control::measure()` clamps to `limit`'s `[min, max]` interval.
- In `ScrollLayout::onLayout(const Gfx::RectF& rect)`:
  - Keep existing scroll offset adjustment and `control->resize(control->preferredSize())`.

### `ScrollView`

- Replace `ScrollView::setContentMode(SizePolicy::Mode, SizePolicy::Mode)`
  with `setScrollMode(ScrollLayout::Mode, ScrollLayout::Mode)`, forwarding
  to `ScrollLayout::setMode()`.
- Remove the hardcoded `SizePolicy` setup for `_scrollBarX` and
  `_scrollBarY` from `ScrollView::ScrollView()` (rely on `ScrollBar`'s
  default `SizePolicy` and renderer thickness).
- In `ScrollView::onMeasure(const SizeLimit& limit)` perform a
  convergent measure (at most 2 re-measure passes) so wrapping content,
  `Fit` children, and cross-triggered scroll bars resolve cleanly within
  the same layout pass without reading stale `_scrollBar.size()` or
  `isVisible()` state from the previous frame:
  1. Start with `needX = false`, `needY = false`, `barW = 0.0`,
     `barH = 0.0`, and measure `_scrollLayout` with the full `limit`.
  2. When `_hasScrollBars` and at least one axis of `limit` is bounded,
     run at most 2 convergence iterations:
     - Compute remaining viewport bounds
       `availW = std::max(0.0, limit.maxWidth() - barW)` (when
       `limit.hasBoundedWidth()`) and
       `availH = std::max(0.0, limit.maxHeight() - barH)` (when
       `limit.hasBoundedHeight()`).
     - Check overflow against the current `_scrollLayout` measurement:
       `wantX = needX || (limit.hasBoundedWidth() && _scrollLayout.maximumX() > availW)`,
       `wantY = needY || (limit.hasBoundedHeight() && _scrollLayout.maximumY() > availH)`.
     - If `wantX == needX && wantY == needY`, convergence is reached;
       stop iterating.
     - For each newly needed scroll bar (`wantX && ! needX` /
       `wantY && ! needY`), measure it via `measure()` to obtain its
       actual thickness (`barH` for `_scrollBarX`, `barW` for
       `_scrollBarY`), then set `needX = wantX` and `needY = wantY`.
     - Compute `viewportLimit = limit.inset(needY ? barW : 0.0, needX ? barH : 0.0)`
       and re-measure `_scrollLayout` with `viewportLimit` **before**
       checking the opposite axis in the next iteration. This ensures
       `ScrollLayout::Fit` children (such as `ListBox` inside
       `ComboBox`) shrink to the narrower viewport without falsely
       triggering a perpendicular scroll bar, while wrapping `Fit`/`Fill`
       or rigid content that genuinely overflows after shrinking still
       triggers the opposite scroll bar within the same measure pass.
  3. Re-measure active scroll bars to their final track lengths:
     `_scrollBarX` with
     `(viewportLimit.hasBoundedWidth() ? Extent::exactly(viewportLimit.maxWidth()) : Extent::unbounded(),
       limit.vertical() with setMin(0.0))` and `_scrollBarY` with
     `(limit.horizontal() with setMin(0.0),
       viewportLimit.hasBoundedHeight() ? Extent::exactly(viewportLimit.maxHeight()) : Extent::unbounded())`.
  4. Return intrinsic content size `(_scrollLayout.maximumX(),
     _scrollLayout.maximumY())` plus needed scroll-bar thickness where
     applicable (rather than blindly returning the incoming size).
- In `ScrollView::onLayout(const Gfx::RectF& rect)`:
  - Resolve scroll-bar visibility against `rect.size()` (measuring a
    needed scroll bar on demand via `measure(...)` if it has not yet
    been measured or its track length changed, so `preferredSize()` is
    never `(0, 0)` even if `onLayout()` runs without a matching prior
    `onMeasure()`; in the normal path `Control`'s measure cache hits
    with negligible overhead).
  - Show/hide `_scrollBarX` and `_scrollBarY`, shrink `_scrollLayout`'s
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
  `_scrollView.setScrollMode(ScrollLayout::Fit, ScrollLayout::Preferred)`.
- In `ListBox::onMeasure(const SizeLimit& limit)`:
  - Compute `hspace` and `vspace` from padding, `_scrollView.margin()`,
    and optional frame chrome.
  - Measure `_scrollView` with `limit.inset(hspace, vspace)`.
  - Return `_scrollView.preferredSize() + Gfx::SizeF(hspace, vspace)`
    instead of `Gfx::SizeF(maximumX() + hspace, maximumY() + vspace)`.
    This avoids double-counting `_scrollView.margin()` (which
    `ListBox::maximumX()/Y()` already adds), avoids `int` truncation,
    and preserves scroll-bar thickness computed by
    `ScrollView::onMeasure()`.

## Layout Containers

All layout subclasses inherit `Control`'s default `SizePolicy(Fill, Fill)`.
All inset subtractions use `SizeLimit::inset(...)` so unbounded
extents stay unbounded and bounded extents clamp cleanly at `0.0`.

### `FlowLayout`

Files: `include/Pt/Forms/FlowLayout.h`, `src/Pt-Forms/FlowLayout.cpp`.

- Horizontal directions (`Left`, `Right`):
  - `inner = limit.inset(padding())`.
  - Measure each visible child with `itemLimit = inner.inset(item->margin())`
    and `itemLimit.setHorizontal(SizeLimit::Extent::unbounded())` (flow axis
    is unbounded so children report natural or explicit widths without
    consuming the whole row).
  - Accumulate total width and maximum height (fixing the current
    double-counting of `padding().topBottom()` inside the loop in
    `FlowLayout::onMeasureHorizontal` and `padding().leftRight()` in
    `FlowLayout::onMeasureVertical`).
  - In `onLayoutLeft` / `onLayoutRight`: skip invisible children in both
    the centering sum and placement loops; the cell for each visible child
    is `(item->preferredSize().width(), availableHeight)`. Assign
    `item->resize(item->layoutSize(cell))`.
- Vertical directions (`Top`, `Bottom`):
  - Symmetric: measure each visible child with
    `itemLimit = inner.inset(item->margin())` and
    `itemLimit.setVertical(SizeLimit::Extent::unbounded())`.
  - In `onLayoutTop` / `onLayoutBottom`: skip invisible children in both
    the centering sum and placement loops; the cell is
    `(availableWidth, item->preferredSize().height())`. Assign
    `item->resize(item->layoutSize(cell))`.

### `DockingLayout`

Files: `include/Pt/Forms/DockingLayout.h`, `src/Pt-Forms/DockingLayout.cpp`.

- In `DockingLayout::onMeasure(const SizeLimit& limit)`:
  - Start with `SizeLimit remaining = limit.inset(padding())`.
  - `Left` / `Right` children:
    - Measure with `itemLimit = remaining.inset(item->margin())` and
      `itemLimit.setMinWidth(0.0)` (edge takes only its preferred width up
      to remaining max, never forced to fill the whole remaining width).
    - Update `remaining = remaining.inset(itemPrefW + marginLR, 0.0)`.
  - `Top` / `Bottom` children:
    - Measure with `itemLimit = remaining.inset(item->margin())` and
      `itemLimit.setMinHeight(0.0)`.
    - Update `remaining = remaining.inset(0.0, itemPrefH + marginTB)`.
  - `Fill` children:
    - Measure each visible `Fill` child with `remaining.inset(item->margin())`.
  - Aggregate intrinsic content size in reverse order (as today) plus
    `padding()`.
- In `DockingLayout::onLayout(const Gfx::RectF& rect)`:
  - Compute the edge or fill cell `cell` as today, and assign
    `child->resize(child->layoutSize(cell))` so `Fixed` and `Preferred`
    children keep their resolved dimensions while `Fill` children expand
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
  - Resolve `Fill` tracks consistently across all 5 `SizeLimit::Extent`
    regimes along each axis (separately for columns and rows):
    - `exactly(s)`: distribute `std::max(0.0, s - used)` across `Fill`
      tracks as today.
    - `unbounded` or `atMost(max)` (`min == 0`): measure `Fill` tracks
      intrinsically like `Preferred` (capped at remaining up to `max`
      when bounded) without inflating the table to `max`.
    - `atLeast(min)` or `bounded(min, max)`: measure `Fill` tracks
      intrinsically first (capped at remaining up to `max` when bounded)
      so content larger than `min` is never clipped; only when the
      resulting track sum is `< min`, distribute `min - sum` across the
      `Fill` tracks (and re-measure `Fill` cells to the expanded track
      size).
- In `TableLayout::onLayout(const Gfx::RectF& rect)`:
  - For each visible cell item, compute the cell
    `(std::max(0.0, columnSize - marginLR), std::max(0.0, rowSize - marginTB))`
    and assign `item->resize(item->layoutSize(cell))`.

### `GridLayout`

Files: `include/Pt/Forms/GridLayout.h`, `src/Pt-Forms/GridLayout.cpp`.

- In `onMeasureVertical` / `onMeasureHorizontal`:
  - `inner = limit.inset(padding())`.
  - Measure each visible child with `inner` after clearing its minimum
    (`setMinWidth(0.0)` and `setMinHeight(0.0)`) and applying
    `inset(item->margin())` (never tight, so every cell child reports its
    natural or explicit size for uniform cell calculation).
  - Count `visibleCount` consistently instead of using raw
    `controls().size()`. If `visibleCount == 0`, return `Gfx::SizeF(padding().leftRight(), padding().topBottom())`.
  - Map `_span == 0` column/row derivation directly to `SizeLimit::Extent`
    (fixing the current `std::min(0, maxCols)` bug under `Maximum`):
    - `inner.hasExactWidth()` -> `cols = std::max<std::size_t>(1, std::min(visibleCount, maxCols))`
      (and symmetrically `inner.hasExactHeight()` -> `rows = std::max<std::size_t>(1, std::min(visibleCount, maxRows))`),
    - `inner.hasBoundedWidth()` (`! hasExactWidth()`) -> compute the
      square heuristic `cols = std::max<std::size_t>(1, round(sqrt(visibleCount)))`,
      then cap with `cols = std::max<std::size_t>(1, std::min(cols, maxCols))`
      (symmetric for `hasBoundedHeight()`),
    - unbounded -> `cols = std::max<std::size_t>(1, round(sqrt(visibleCount)))`.
  - Migrate the cross-axis capping branch when the primary axis is
    unbounded and the cross axis is bounded (`! inner.hasBoundedWidth() && inner.hasBoundedHeight()` in `onMeasureVertical`, and symmetric in
    `onMeasureHorizontal`), guarding against `itemSize.height() == 0` /
    `maxRows == 0` (and `itemSize.width() == 0` / `maxCols == 0`) to
    avoid division by zero.
  - Add `padding()` to the returned total size.
- In `onLayout`: keep uniform cell centering with
  `control->resize(control->preferredSize())` (using `visibleCount`
  consistently when `_span == 0`).

### `StackLayout`

Files: `include/Pt/Forms/StackLayout.h`, `src/Pt-Forms/StackLayout.cpp`.

- In `StackLayout::onMeasure(const SizeLimit& limit)`:
  - `inner = limit.inset(padding())`.
  - Measure each item with `inner.inset(item->margin())` and accumulate
    maximum width and height (including item margins) plus `padding()`.
- In `StackLayout::onLayout(const Gfx::RectF& rect)`:
  - Compute the cell `(std::max(0.0, rect.width() - hspace),
    std::max(0.0, rect.height() - vspace))` and assign
    `control->resize(control->layoutSize(cell))`.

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
    `limit.inset(padding().leftRight() + _content->margin().leftRight() + frameW,
                 padding().topBottom() + _content->margin().topBottom() + frameH)`.
  - Return `_styler.measureFrame(surface(), contentSize)`.
- In `Panel::onLayout(const Gfx::RectF& rect)`:
  - Compute `_contentRect` and the available cell inside padding and margin,
    and assign `_content->resize(_content->layoutSize(cell))`.

### `TabView`

Files: `include/Pt/Forms/TabView.h`, `src/Pt-Forms/TabView.cpp`.

- In `TabView::onMeasure(const SizeLimit& limit)`:
  - Measure tab bar size.
  - Measure `_stack` with
    `limit.inset(padding().leftRight() + _stack.margin().leftRight(),
                 padding().topBottom() + tabBarSize.height() + _stack.margin().topBottom())`.
  - Return combined intrinsic size.
- `TabView::onLayout`: keep stack placement; `_stack` has default
  `(Fill, Fill)` and fills the content area.

### `MenuBar`

Files: `include/Pt/Forms/MenuBar.h`, `src/Pt-Forms/MenuBar.cpp`.

- Default `SizePolicy`: `(Fill, Preferred)` (fills bar width, stays single-row
  height).
- In `MenuBar::onMeasure(const SizeLimit& limit)`:
  - Measure `_layout` with
    `limit.inset(padding().leftRight() + _layout.margin().leftRight(),
                 padding().topBottom() + _layout.margin().topBottom())`.
  - Return `_layout.preferredSize()` plus `padding()` and `_layout.margin()`.

### `Workspace`

Files: `include/Pt/Forms/Workspace.h`, `src/Pt-Forms/Workspace.cpp`.

- In `Workspace::onMeasure(const SizeLimit& limit)`:
  - If `_content`, measure `_content` with
    `limit.inset(padding().leftRight() + _content->margin().leftRight(),
                 padding().topBottom() + _content->margin().topBottom())`
    and return `_content->preferredSize()` plus insets.
  - Otherwise return `Gfx::SizeF(padding().leftRight(), padding().topBottom())`.
- In `Workspace::onLayout(const Gfx::RectF& rect)`:
  - Assign `_content->resize(_content->layoutSize(cell))`.

## Baseline

- `Form::onProcessMeasure()` sends `SizePolicy(Fixed, Fixed)` with
  `size()`, `Form::onProcessLayoutEvent()` passes
  `Gfx::RectF(position(), measuredSize)` to `onProcessLayout()` instead
  of `bounds()`, and `Form::onLayout()` always stretches `_mainControl`
  to `rect.size()`.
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
- `ListBox::onMeasure()` returns `maximumX() + hspace` / `maximumY() + vspace`,
  which truncates to `int`, double-counts `_scrollView.margin()`, and
  ignores scroll-bar thickness.
- Layouts subtract insets directly from `policy.size()` without handling
  unbounded axes or negative underflow, and `onLayout()` calls
  `child->resize(slot)` unconditionally.
- `FlowLayout::onMeasureHorizontal` / `onMeasureVertical` add `padding()`
  both inside the item loop and again at the end.
- `GridLayout::onMeasureVertical` / `onMeasureHorizontal` evaluate
  `std::min(cols, maxCols)` with `cols == 0` under `SizePolicy::Maximum`
  when `_span == 0`, collapsing to `(0, 0)`.
- `TableLayout::onMeasure()` collapses `Fill` tracks to `0` when the
  incoming policy width or height is `0`.
