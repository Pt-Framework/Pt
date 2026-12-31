# Forms Layout

## Documents

- [Forms Layout Concept](../concepts/forms-layout.md)
- [Layout Extensions](forms-layout-extensions.md)

## Open Tasks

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

1. Follow-up layout extensions: alignment helpers, container-specific
   alignment, spacing/gap, and proportional weights
   (`forms-layout-extensions.md`).
