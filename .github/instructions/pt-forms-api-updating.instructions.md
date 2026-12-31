---
description: "Forms invalidation, layout, painting, graphics backends, and pixmaps"
---

- Forms layouting and painting group overview (Pt-Forms-Updating):
  `include/Pt/Forms/Api-Updating.h`
- Invalidate a widget or handle InvalidateEvent to schedule a redraw:
  `include/Pt/Forms/InvalidateEvent.h`
- Handle LayoutEvent, and RescaleEvent for measure/layout/DPI-rescale passes:
  `include/Pt/Forms/LayoutEvent.h`
- Handle PaintEvent and its dirty rectangle:
  `include/Pt/Forms/PaintEvent.h`
- Use PaintContext for an active painting session and its clip:
  `include/Pt/Forms/PaintContext.h`
- Use Painter to draw pixmaps and graphics on a paint surface or context:
  `include/Pt/Forms/Painter.h`
- Use PaintSurface as a render target and query its size:
  `include/Pt/Forms/PaintSurface.h`
- Implement IPixmapImpl or use Pixmap to load, scale, and render platform pixmaps:
  `include/Pt/Forms/Pixmap.h`
- Implement GraphicsBackend to create pixmap implementations and enumerate fonts:
  `include/Pt/Forms/GraphicsBackend.h`
- Express min/max layout bounds for Control::measure() and Widget::sizeLimit():
  `include/Pt/Forms/SizeLimit.h`
- Configure per-axis Control sizing intent (Preferred, Fixed, Fill) and logical size:
  `include/Pt/Forms/SizePolicy.h`