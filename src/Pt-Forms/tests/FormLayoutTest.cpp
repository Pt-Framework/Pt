/* Copyright (C) 2026 Marc Boris Duerner

   SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
*/

#include <Pt/Unit/Assertion.h>
#include <Pt/Unit/TestSuite.h>
#include <Pt/Unit/RegisterTest.h>
#include <Pt/Forms/Application.h>
#include <Pt/Forms/Form.h>
#include <Pt/Forms/Window.h>
#include <Pt/Forms/Pixmap.h>
#include <Pt/Forms/LineEdit.h>
#include <Pt/Forms/SpinBox.h>
#include <Pt/Forms/ComboBox.h>
#include <Pt/Forms/Slider.h>
#include <Pt/Forms/ProgressBar.h>
#include <Pt/Forms/ScrollBar.h>
#include <Pt/Forms/Label.h>
#include <Pt/Forms/PushButton.h>
#include <Pt/Forms/ListBox.h>
#include <Pt/Forms/Panel.h>
#include <Pt/Forms/TabView.h>
#include <Pt/Forms/MenuBar.h>
#include <Pt/Forms/Workspace.h>
#include <Pt/Forms/PlatinumStyle.h>
#include <Pt/Forms/PaintContext.h>

namespace Pt {

namespace Forms {

namespace {

void bindWidget(Control& c, PaintSurface& surface)
{
    c.setSurface( &surface, Gfx::PointF(0, 0) );
    ShowEvent sev(c, true);
    c.processEvent(sev);
    c.invalidate();
    InvalidateEvent iev(c);
    for(int n = 0; n < 8; ++n)
        c.processEvent(iev);
}

class RootProbe : public Control
{
    public:
        explicit RootProbe(const Gfx::SizeF& size = Gfx::SizeF(100, 40))
        : _size(size)
        {
            onShow(true);
        }

        const SizeLimit& lastLimit() const
        { return _lastLimit; }

        const Gfx::SizeF& lastResize() const
        { return _lastResize; }

    protected:
        virtual Gfx::SizeF onMeasure(const SizeLimit& limit)
        {
            _lastLimit = limit;
            return _size;
        }

        virtual void onRequestResize(const Gfx::SizeF& s)
        {
            _lastResize = s;
            Control::onRequestResize(s);
        }

    private:
        Gfx::SizeF _size;
        SizeLimit  _lastLimit;
        Gfx::SizeF _lastResize;
};

class TestForm : public Form
{
    public:
        TestForm()
        {}

        const Gfx::RectF& lastLayoutRect() const
        { return _lastLayoutRect; }

        void setFormSize(const Gfx::SizeF& s)
        {
            ResizeEvent rev(*this, s);
            onResizeEvent(rev);
        }

        void triggerLayoutPass()
        {
            onRequestRelayout();
            LayoutEvent lev( *this, bounds() );
            onProcessLayoutEvent(lev);
        }

    protected:
        virtual Gfx::PointF onToParent(const Gfx::PointF& pos) const
        { return pos; }

        virtual Gfx::PointF onFromParent(const Gfx::PointF& pos) const
        { return pos; }

        virtual void onLayout(const Gfx::RectF& rect)
        {
            _lastLayoutRect = rect;
            Form::onLayout(rect);
        }

    private:
        Gfx::RectF _lastLayoutRect;
};

class TestWindow : public Window
{
    public:
        Gfx::SizeF measureWindow(const SizeLimit& limit)
        { return onMeasure(limit); }
};

class DirectLayoutLabel : public Label
{
    public:
        void layoutDirect(const Gfx::RectF& r)
        { onLayout(r); }

        void paintDirect(PaintContext& ctx, const Gfx::RectF& r)
        { onPaint(ctx, r); }
};

class TextPosPanelRenderer : public PanelRenderer
{
    public:
        TextPosPanelRenderer()
        : PanelRenderer(1)
        {}

        const Gfx::PointF& lastTextPos() const
        { return _lastTextPos; }

    protected:
        virtual PanelRenderer* onCreate() const
        { return new TextPosPanelRenderer(); }

        virtual void onReset(const StyleOptions& options)
        {
            _textPainter.setFont( options.get<FontOption>().value() );
            _textPainter.setPen( Gfx::Pen( options.get<TextColorOption>().value() ) );
        }

        virtual Gfx::SizeF onMeasureFrame(PaintSurface& /*surface*/,
                                          const Gfx::SizeF& contentSize)
        { return contentSize; }

        virtual Gfx::RectF onLayoutFrame(PaintSurface& /*surface*/,
                                         const Gfx::RectF& rect)
        { return rect; }

        virtual const Painter& onGetTextPainter(PaintSurface& surface)
        {
            _textPainter.begin(surface);
            return _textPainter;
        }

        virtual void onRenderBackground(PaintContext& /*context*/,
                                        const Gfx::RectF& /*rect*/,
                                        const PanelState& /*state*/)
        {}

        virtual void onRenderFrame(PaintContext& /*context*/,
                                   const Gfx::RectF& /*rect*/,
                                   const PanelState& /*state*/)
        {}

        virtual void onRenderText(PaintContext& /*context*/,
                                  const Gfx::RectF& /*rect*/,
                                  const String& /*text*/,
                                  const Gfx::PointF& pos,
                                  const PanelState& /*state*/)
        {
            _lastTextPos = pos;
        }

        virtual void onRenderIcon(PaintContext& /*context*/,
                                  const Gfx::RectF& /*rect*/,
                                  const Pixmap& /*picture*/,
                                  const Gfx::PointF& /*pos*/,
                                  const PanelState& /*state*/)
        {}

    private:
        Painter     _textPainter;
        Gfx::PointF _lastTextPos;
};

} // namespace

class FormLayoutTest : public Unit::TestSuite
{
    public:
        FormLayoutTest()
        : Unit::TestSuite("Pt::Forms::FormLayoutTest")
        {
            Unit::TestSuite::registerMethod("FormPassesBoundsAndRespectsRootPolicy", *this,
                                            &FormLayoutTest::FormPassesBoundsAndRespectsRootPolicy);
            Unit::TestSuite::registerMethod("WindowAutoSizeComboBoxPattern", *this,
                                            &FormLayoutTest::WindowAutoSizeComboBoxPattern);
            Unit::TestSuite::registerMethod("WindowAutoSizeMinMaxRange", *this,
                                            &FormLayoutTest::WindowAutoSizeMinMaxRange);
            Unit::TestSuite::registerMethod("LeafWidgetsUnboundedIntrinsic", *this,
                                            &FormLayoutTest::LeafWidgetsUnboundedIntrinsic);
            Unit::TestSuite::registerMethod("LabelUnboundedVsBoundedWrapping", *this,
                                            &FormLayoutTest::LabelUnboundedVsBoundedWrapping);
            Unit::TestSuite::registerMethod("CompositeControlsLayout", *this,
                                            &FormLayoutTest::CompositeControlsLayout);
            Unit::TestSuite::registerMethod("LabelBottomAlignedStaysPinnedBelowPadding", *this,
                                            &FormLayoutTest::LabelBottomAlignedStaysPinnedBelowPadding);
        }

    protected:
        void FormPassesBoundsAndRespectsRootPolicy()
        {
            Application app;

            // Fixed root: Form::onLayout must still receive form bounds (400x300), root stays 80x24
            {
                TestForm form;
                RootProbe root( Gfx::SizeF(120, 50) );
                root.setSizePolicy( SizePolicy::fixed(80.0, 24.0) );
                form.setContent(&root);
                form.setFormSize( Gfx::SizeF(400.0, 300.0) );
                form.triggerLayoutPass();

                PT_UNIT_ASSERT_NEAR(form.lastLayoutRect().width(), 400.0);
                PT_UNIT_ASSERT_NEAR(form.lastLayoutRect().height(), 300.0);
                PT_UNIT_ASSERT_NEAR(root.lastResize().width(), 80.0);
                PT_UNIT_ASSERT_NEAR(root.lastResize().height(), 24.0);
            }

            // Preferred root: stays at intrinsic 120x50
            {
                TestForm form;
                RootProbe root( Gfx::SizeF(120, 50) );
                root.setSizePolicy( SizePolicy::preferred() );
                form.setContent(&root);
                form.setFormSize( Gfx::SizeF(400.0, 300.0) );
                form.triggerLayoutPass();

                PT_UNIT_ASSERT_NEAR(root.lastResize().width(), 120.0);
                PT_UNIT_ASSERT_NEAR(root.lastResize().height(), 50.0);
            }

            // Fill root: stretches to 400x300
            {
                TestForm form;
                RootProbe root( Gfx::SizeF(120, 50) );
                form.setContent(&root);
                form.setFormSize( Gfx::SizeF(400.0, 300.0) );
                form.triggerLayoutPass();

                PT_UNIT_ASSERT_NEAR(root.lastResize().width(), 400.0);
                PT_UNIT_ASSERT_NEAR(root.lastResize().height(), 300.0);
            }
        }

        void WindowAutoSizeComboBoxPattern()
        {
            Application app;
            TestWindow win;
            SizeLimit comboLimit = SizeLimit().withExactWidth(180.0)
                                              .withMaximumHeight(200.0);

            // Short content shrinks below maxH
            RootProbe shortList( Gfx::SizeF(100, 75) );
            win.setContent(&shortList);
            Gfx::SizeF s1 = win.measureWindow(comboLimit);
            PT_UNIT_ASSERT_NEAR(s1.width(), 180.0);
            PT_UNIT_ASSERT_NEAR(s1.height(), 75.0);

            // Tall content caps at maxH
            RootProbe tallList( Gfx::SizeF(100, 500) );
            win.setContent(&tallList);
            Gfx::SizeF s2 = win.measureWindow(comboLimit);
            PT_UNIT_ASSERT_NEAR(s2.width(), 180.0);
            PT_UNIT_ASSERT_NEAR(s2.height(), 200.0);
        }

        void WindowAutoSizeMinMaxRange()
        {
            Application app;
            TestWindow win;
            win.setSizeLimit( SizeLimit::bounded( Gfx::SizeF(200.0, 100.0),
                                                  Gfx::SizeF(400.0, 300.0) ) );

            RootProbe content( Gfx::SizeF(150, 250) );
            win.setContent(&content);

            Gfx::SizeF s = win.measureWindow( SizeLimit::unbounded() );
            // Content received bounded [200..400] x [100..300]
            PT_UNIT_ASSERT( content.lastLimit().hasMaximumWidth() );
            PT_UNIT_ASSERT( content.lastLimit().hasMaximumHeight() );
            PT_UNIT_ASSERT_NEAR(content.lastLimit().minimumWidth(), 200.0);
            PT_UNIT_ASSERT_NEAR(content.lastLimit().maximumWidth(), 400.0);
            PT_UNIT_ASSERT_NEAR(content.lastLimit().minimumHeight(), 100.0);
            PT_UNIT_ASSERT_NEAR(content.lastLimit().maximumHeight(), 300.0);

            // Fill content clamps into [200, 400] x [100, 300]
            PT_UNIT_ASSERT_NEAR(s.width(), 200.0);
            PT_UNIT_ASSERT_NEAR(s.height(), 250.0);
        }

        void LeafWidgetsUnboundedIntrinsic()
        {
            Application app;
            Pixmap surface;
            surface.reset( Gfx::SizeF(400, 400) );

            LineEdit lineEdit;
            bindWidget(lineEdit, surface);
            Gfx::SizeF le = lineEdit.measure( SizeLimit::unbounded() );
            PT_UNIT_ASSERT(le.width() >= 100.0);
            PT_UNIT_ASSERT(le.height() > 0.0);

            SpinBox spinBox;
            bindWidget(spinBox, surface);
            Gfx::SizeF sb = spinBox.measure( SizeLimit::unbounded() );
            PT_UNIT_ASSERT(sb.width() >= 60.0);
            PT_UNIT_ASSERT(sb.height() > 0.0);

            ComboBox comboBox;
            bindWidget(comboBox, surface);
            Gfx::SizeF cb = comboBox.measure( SizeLimit::unbounded() );
            PT_UNIT_ASSERT(cb.width() >= 100.0);
            PT_UNIT_ASSERT(cb.height() > 0.0);

            Slider slider;
            bindWidget(slider, surface);
            Gfx::SizeF sl = slider.measure( SizeLimit::unbounded() );
            PT_UNIT_ASSERT(sl.width() >= 80.0);
            PT_UNIT_ASSERT(sl.height() > 0.0);

            ProgressBar progressBar;
            bindWidget(progressBar, surface);
            Gfx::SizeF pb = progressBar.measure( SizeLimit::unbounded() );
            PT_UNIT_ASSERT(pb.width() >= 80.0);
            PT_UNIT_ASSERT(pb.height() > 0.0);

            ScrollBar hBar(ScrollBar::Horizontal);
            bindWidget(hBar, surface);
            Gfx::SizeF hb = hBar.measure( SizeLimit::unbounded() );
            PT_UNIT_ASSERT(hb.width() > hb.height());
            PT_UNIT_ASSERT(hb.height() > 0.0);

            ScrollBar vBar(ScrollBar::Vertical);
            bindWidget(vBar, surface);
            Gfx::SizeF vb = vBar.measure( SizeLimit::unbounded() );
            PT_UNIT_ASSERT(vb.height() > vb.width());
            PT_UNIT_ASSERT(vb.width() > 0.0);
        }

        void LabelUnboundedVsBoundedWrapping()
        {
            Application app;
            Pixmap surface;
            surface.reset( Gfx::SizeF(400, 400) );

            Label label;
            label.setText("The quick brown fox jumps over the lazy dog");
            bindWidget(label, surface);

            // Unbounded: stays on one line (wide and short)
            Gfx::SizeF unb = label.measure( SizeLimit::unbounded() );
            PT_UNIT_ASSERT(unb.width() > 100.0);
            PT_UNIT_ASSERT(unb.height() > 0.0);

            // Bounded narrow width: wraps to multiple lines (taller than single line)
            Gfx::SizeF wrapped = label.measure( SizeLimit::atMost(80.0, 500.0) );
            PT_UNIT_ASSERT(wrapped.width() <= 80.0);
            PT_UNIT_ASSERT(wrapped.height() > unb.height());
        }

        void CompositeControlsLayout()
        {
            Application app;
            Pixmap surface;
            surface.reset( Gfx::SizeF(400, 400) );

            // Panel: padding + margin + layoutSize for Fixed child
            {
                class ExposedPanel : public Panel
                {
                    public:
                        void layoutRect(const Gfx::RectF& r)
                        { onLayout(r); }
                };

                ExposedPanel panel;
                panel.setPadding(6.0);
                RootProbe child( Gfx::SizeF(100, 40) );
                child.setSizePolicy( SizePolicy::fixed(80.0, 24.0) );
                child.setMargin(4.0);
                panel.setContent(&child);
                bindWidget(panel, surface);

                Gfx::SizeF m = panel.measure( SizeLimit::unbounded() );
                PT_UNIT_ASSERT_NEAR(m.width(), 100.0);  // 80 + 12 + 8
                PT_UNIT_ASSERT_NEAR(m.height(), 44.0);  // 24 + 12 + 8

                panel.layoutRect( Gfx::RectF(300.0, 200.0) );
                PT_UNIT_ASSERT_NEAR(child.lastResize().width(), 80.0);
                PT_UNIT_ASSERT_NEAR(child.lastResize().height(), 24.0);
            }

            // TabView: measures tab bar + stack page + padding
            {
                TabView tabs;
                tabs.setPadding(5.0);
                RootProbe page( Gfx::SizeF(140, 90) );
                tabs.addTab(page, "General");
                tabs.setCurrent(0);
                bindWidget(tabs, surface);

                Gfx::SizeF m = tabs.measure( SizeLimit::unbounded() );
                PT_UNIT_ASSERT(m.width() >= 150.0);
                PT_UNIT_ASSERT(m.height() > 100.0);
            }

            // MenuBar: default (Fill, Preferred) and includes padding
            {
                MenuBar bar;
                PT_UNIT_ASSERT_EQUALS(bar.sizePolicy().horizontal(), SizePolicy::Fill);
                PT_UNIT_ASSERT_EQUALS(bar.sizePolicy().vertical(), SizePolicy::Preferred);

                bar.setPadding(4.0);
                MenuBarItem file;
                file.setText("File");
                bar.addItem(file);
                bindWidget(bar, surface);
                bindWidget(file, surface);

                Gfx::SizeF unb = bar.measure( SizeLimit::unbounded() );
                PT_UNIT_ASSERT(unb.width() > 8.0);
                PT_UNIT_ASSERT(unb.height() > 8.0);

                Gfx::SizeF exact = bar.measure( SizeLimit::exactly(400.0, 100.0) );
                PT_UNIT_ASSERT_NEAR(exact.width(), 400.0);
                PT_UNIT_ASSERT_NEAR(exact.height(), unb.height());
            }

            // Workspace: padding + margin + layoutSize for Preferred content
            {
                class ExposedWorkspace : public Workspace
                {
                    public:
                        void layoutRect(const Gfx::RectF& r)
                        { onLayout(r); }
                };

                ExposedWorkspace ws;
                ws.setPadding(5.0);
                RootProbe content( Gfx::SizeF(120, 60) );
                content.setSizePolicy( SizePolicy::preferred() );
                content.setMargin(3.0);
                ws.setContent(&content);

                Gfx::SizeF m = ws.measure( SizeLimit::unbounded() );
                PT_UNIT_ASSERT_NEAR(m.width(), 136.0);  // 120 + 10 + 6
                PT_UNIT_ASSERT_NEAR(m.height(), 76.0);  // 60 + 10 + 6

                ws.layoutRect( Gfx::RectF(400.0, 300.0) );
                PT_UNIT_ASSERT_NEAR(content.lastResize().width(), 120.0);
                PT_UNIT_ASSERT_NEAR(content.lastResize().height(), 60.0);
            }
        }

        void LabelBottomAlignedStaysPinnedBelowPadding()
        {
            Application app;
            Pixmap surface;
            surface.reset( Gfx::SizeF(400, 400) );

            TextPosPanelRenderer renderer;
            DirectLayoutLabel lbl;
            lbl.setRenderer(&renderer);
            lbl.setText("Platinum C++ Framework");
            lbl.setAlignment(Alignment::Bottom);
            lbl.setPadding(10.0);
            bindWidget(lbl, surface);

            // Tall label (height 80)
            ResizeEvent revTall( lbl, Gfx::SizeF(200.0, 80.0) );
            lbl.processEvent(revTall);
            lbl.layoutDirect( Gfx::RectF(200.0, 80.0) );
            {
                PaintContext ctx(surface);
                lbl.paintDirect( ctx, Gfx::RectF(200.0, 80.0) );
            }
            double distFromBottomTall = 80.0 - renderer.lastTextPos().y();

            // Shrunk below padding().topBottom() (height 10 < 20):
            // text must keep the exact same distance from the bottom edge
            ResizeEvent revShort( lbl, Gfx::SizeF(200.0, 10.0) );
            lbl.processEvent(revShort);
            lbl.layoutDirect( Gfx::RectF(200.0, 10.0) );
            {
                PaintContext ctx(surface);
                lbl.paintDirect( ctx, Gfx::RectF(200.0, 10.0) );
            }
            double distFromBottomShort = 10.0 - renderer.lastTextPos().y();

            PT_UNIT_ASSERT_NEAR(distFromBottomShort, distFromBottomTall);
        }
};

Unit::RegisterTest<FormLayoutTest> _registerFormLayoutTest;

} // namespace Forms

} // namespace Pt
