# Forms Layout

Pt::Forms computes visual geometry in two passes: measure and layout.
This concept defines the boundary between the space a parent offers,
the sizing intent a child declares, the size limits that constrain a
widget, and the final geometry a layout assigns.

## Separation of Roles

Four distinct quantities participate in sizing and must not be merged
into a single value or enum:

- **Size limits (parent bounds and widget limits)**: a permitted
  interval along each axis: a non-negative lower bound and an optional
  finite upper bound. The same pure interval concept serves both the
  bounds a parent offers during measurement and the intrinsic min/max
  limits configured on a widget or native window, without relying on
  magic sentinel values or infinite floating-point numbers.
- **Child sizing intent**: how a control wants to size itself within the
  offered interval along each axis. A control either takes its intrinsic
  content size, keeps an explicit logical size, or fills within the
  offered bounds.
- **Assigned geometry**: the position and size placed on a child during
  the layout pass. Assigned geometry is an output of layout, never an
  input that mutates the child's sizing intent.

Merging bounds with sizing intent into one policy destroys information:
a parent offering an exact cell becomes indistinguishable from a parent
overriding a child's explicit size, and a layout assigning geometry
becomes indistinguishable from an explicit user size. Keeping pure
min/max bounds separate from sizing intent avoids that confusion while
allowing parent bounds and widget limits to share one uniform interval
algebra.

## Two-Pass Cycle

Layouting runs in two passes within one update cycle:

1. **Measure (bottom-up under top-down constraints)**: a parent passes
   an independent horizontal and vertical constraint to each visible
   child. Before asking a control for its intrinsic content size, the
   control derives an effective inner constraint from the parent
   constraint, its own explicit axes, and its size limits. The control
   then resolves a preferred size along each axis, clamps to its size
   limits, aligns to the physical pixel grid, and caches the result.
2. **Layout (top-down placement)**: given the final rectangle, each
   container computes cells for its visible children and assigns
   positions and sizes. Layout placement must respect each child's
   sizing intent and size limits so that layout does not undo what
   measure resolved.

Invisible children do not participate in measurement or placement.
Spacing separates inner and outer insets: padding belongs to the
container around its content; margin belongs to the child around its
own bounds. Subtracting insets from a constraint must clamp bounded
axes at zero and leave unbounded axes unbounded.

## Axis Semantics

Each axis resolves independently, while intrinsic measurement receives
both axes together so coupled behaviors such as height-for-width text
wrapping and grid column computation work in a single measure call.

Because each parent axis is a `[min, max]` interval with an optional
upper bound, all common layout regimes follow from one uniform model:

- **Unbounded (`[0, unbounded]`)**: the parent imposes neither a floor
  nor a ceiling (for example, a content-sized menu or popup, the flow
  axis of a flow container, or an unbounded scroll axis). Both
  intrinsic and fill intent resolve to natural content size.
- **Upper-bounded (`[0, max]`)**: the parent sets a ceiling without
  requiring expansion (for example, a dropdown popup capped by a
  maximum height, a preferred table track, or uniform grid cell
  measurement). Both intrinsic and fill intent stay at content size up
  to the ceiling.
- **Lower-bounded (`[min, unbounded]`)**: the parent guarantees a
  minimum extent while allowing content to grow beyond it (for example,
  a scrollable page that fills the viewport when short and scrolls when
  tall). Fill intent expands to at least the floor while growing with
  content; intrinsic intent ignores the floor.
- **Ranged (`[min, max]`)**: the parent supplies both a floor and a
  ceiling (for example, an auto-sized window with minimum and maximum
  bounds). Fill intent clamps intrinsic size into `[min, max]`;
  intrinsic intent ignores the floor and caps at the ceiling.
- **Exact cell (`[s, s]`)**: the parent allocates a definite cell (for
  example, a window client area, a fill track in a table, or the
  remaining area of a docking container). Fill intent expands to the
  cell; intrinsic intent stays at content size capped by the cell;
  explicit intent keeps its declared logical size.

Across all five regimes: explicit intent ignores the parent interval,
intrinsic intent ignores the parent floor while honoring any parent
ceiling, and fill intent clamps intrinsic size into the full parent
interval. The control's own size limits then bound the result.

## Intrinsic Measurement and State

Intrinsic measurement answers one question: how large is the control's
content under the effective inner constraint? Controls that have no
natural text or child content along an axis (such as single-line text
entries, sliders, progress bars, or scroll bars) must still provide a
sensible non-zero intrinsic fallback from their renderer or style so
that unbounded measurement never collapses them to zero.

Intrinsic measurement should remain free of side effects required by
layout or painting. Caching operates on the parent constraint and
invalidation flags, not by skipping required state preparation.

## Coordinate Precision and Scaling

Logical sizing intent and size limits are scale-independent inputs.
Device scaling converts and aligns derived measurements and assigned
geometry to the physical pixel grid without overwriting stored logical
inputs. Repeated scale changes must therefore be lossless and free of
cumulative rounding drift.

## Boundaries and Extension Points

- **Container-specific placement** (dock edge, table row and column,
  canvas coordinates, cell alignment, inter-item spacing/gap, or
  proportional weights) belongs to the concrete container rather than
  to the base control or core limit/spec types. Not all containers share
  the same alignment model (a canvas has explicit coordinates, a flow has
  1D cross-axis alignment and group alignment on its main axis, a
  docking edge constrains one axis, and tables or panels align inside
  2D cells), so keeping alignment on the containers avoids forcing an
  ill-fitting abstraction onto every control.
- **Scroll-bar feedback during measurement**: when adding a scroll bar
  narrows a bounded viewport (and may trigger wrapping or the opposite
  scroll bar), the scroll container resolves scroll-bar participation
  within the measure pass rather than relying on stale sizes from the
  previous layout frame.
- **Free positioning and visual designers** are first-class consumers of
  this model without requiring framework-wide special modes: a control
  with explicit sizing intent retains its declared size under any parent
  limit, and a container without an automatic layout pass leaves child
  positions untouched.
- **Future extensions** such as container-level cell alignment helpers,
  inter-item spacing, weighted tracks, anchors, or high-level auto-size
  helpers layer directly on top of this contract without changing the
  measure/layout protocol.
