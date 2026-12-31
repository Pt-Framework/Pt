/* Copyright (C) 2026 Marc Boris Duerner

   SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
*/

#include <Pt/Unit/Assertion.h>
#include <Pt/Unit/TestSuite.h>
#include <Pt/Unit/RegisterTest.h>
#include <Pt/Forms/Application.h>
#include <Pt/Forms/ScrollLayout.h>
#include <Pt/Forms/ScrollView.h>
#include <Pt/Forms/ListBox.h>
#include <Pt/Forms/Window.h>
#include <Pt/Forms/Pixmap.h>
#include <cmath>

namespace Pt {

namespace Forms {

namespace {

void prepareTree(Control& control, PaintSurface& surface)
{
    control.setSurface( &surface, Gfx::PointF(0, 0) );

    ShowEvent sev(control, true);
    control.processEvent(sev);

    control.invalidate();
    InvalidateEvent iev(control);
    for(int n = 0; n < 8; ++n)
        control.processEvent(iev);

    const std::vector<Control*>& children = control.controls();
    for(std::size_t i = 0; i < children.size(); ++i)
    {
        prepareTree(*children[i], surface);
    }
}

class ScrollProbeControl : public Control
{
    public:
        explicit ScrollProbeControl(const Gfx::SizeF& size, double wrapArea = 0.0)
        : _size(size)
        , _wrapArea(wrapArea)
        {
            onShow(true);
        }

        const SizeLimit& lastLimit() const
        { return _lastLimit; }

    protected:
        virtual Gfx::SizeF onMeasure(const SizeLimit& limit)
        {
            _lastLimit = limit;

            if( _wrapArea > 0.0 && limit.hasMaximumWidth() && limit.maximumWidth() > 0.0 )
            {
                return Gfx::SizeF( limit.maximumWidth(),
                                   std::ceil(_wrapArea / limit.maximumWidth()) );
            }

            return _size;
        }

    private:
        Gfx::SizeF _size;
        double     _wrapArea;
        SizeLimit  _lastLimit;
};

class ExposedScrollView : public ScrollView
{
    public:
        void layoutRect(const Gfx::RectF& rect)
        { onLayout(rect); }

        ScrollBar& scrollBarX()
        { return *static_cast<ScrollBar*>( controls().at(1) ); }

        ScrollBar& scrollBarY()
        { return *static_cast<ScrollBar*>( controls().at(2) ); }

        ScrollLayout& scrollLayout()
        { return *static_cast<ScrollLayout*>( controls().at(0) ); }
};

class ExposedListBox : public ListBox
{
    public:
        void layoutRect(const Gfx::RectF& rect)
        { onLayout(rect); }

        ScrollView& scrollView()
        { return *static_cast<ScrollView*>( controls().at(0) ); }

    protected:
        virtual void onMoveRequest(Control& control, const Gfx::PointF& pos)
        {
            MoveEvent mev(control, pos);
            control.processEvent(mev);
        }

        virtual void onResizeRequest(Control& control, const Gfx::SizeF& size)
        {
            ResizeEvent rev(control, size);
            control.processEvent(rev);
        }
};

} // namespace

class ScrollLayoutTest : public Unit::TestSuite
{
    public:
        ScrollLayoutTest()
        : Unit::TestSuite("Pt::Forms::ScrollLayoutTest")
        {
            Unit::TestSuite::registerMethod("FitContent", *this,
                                            &ScrollLayoutTest::FitContent);
            Unit::TestSuite::registerMethod("ScrollViewFitNoFalseHorizontalBar", *this,
                                            &ScrollLayoutTest::ScrollViewFitNoFalseHorizontalBar);
            Unit::TestSuite::registerMethod("ScrollViewWrappingConverges", *this,
                                            &ScrollLayoutTest::ScrollViewWrappingConverges);
            Unit::TestSuite::registerMethod("ScrollViewCrossAxisTrigger", *this,
                                            &ScrollLayoutTest::ScrollViewCrossAxisTrigger);
            Unit::TestSuite::registerMethod("ScrollViewDirectOnLayout", *this,
                                            &ScrollLayoutTest::ScrollViewDirectOnLayout);
            Unit::TestSuite::registerMethod("ListBoxMeasureWithMarginAndScrollBar", *this,
                                            &ScrollLayoutTest::ListBoxMeasureWithMarginAndScrollBar);
            Unit::TestSuite::registerMethod("InvisibleChildrenSkipped", *this,
                                            &ScrollLayoutTest::InvisibleChildrenSkipped);
            Unit::TestSuite::registerMethod("ListBoxInAutoSizeWindow", *this,
                                            &ScrollLayoutTest::ListBoxInAutoSizeWindow);
        }

    protected:
        void FitContent()
        {
            Application app;

            // fit=false + Preferred child: child receives unbounded
            {
                ScrollLayout sl;
                ScrollProbeControl child( Gfx::SizeF(80, 400) );
                child.setSizePolicy( SizePolicy::preferred() );
                sl.setFitContent(false, false);
                sl.addItem(child);

                Gfx::SizeF m = sl.measure( SizeLimit::exactly(200, 150) );
                PT_UNIT_ASSERT( ! child.lastLimit().hasMaximumWidth() );
                PT_UNIT_ASSERT( ! child.lastLimit().hasMaximumHeight() );
                PT_UNIT_ASSERT_NEAR(child.lastLimit().minimumWidth(), 0.0);
                PT_UNIT_ASSERT_NEAR(child.lastLimit().minimumHeight(), 0.0);
                PT_UNIT_ASSERT_NEAR(sl.maximumX(), 80.0);
                PT_UNIT_ASSERT_NEAR(sl.maximumY(), 400.0);
                PT_UNIT_ASSERT_NEAR(m.width(), 200.0);
                PT_UNIT_ASSERT_NEAR(m.height(), 150.0);
            }

            // fit=true on X: Fill child receives exact viewport width, Preferred wraps under atMost
            {
                ScrollLayout sl;
                ScrollProbeControl child( Gfx::SizeF(80, 400) );
                sl.setFitContent(true, false);
                sl.addItem(child);

                sl.measure( SizeLimit::exactly(200, 150) );
                PT_UNIT_ASSERT( child.lastLimit().hasExactWidth() );
                PT_UNIT_ASSERT_NEAR(child.lastLimit().maximumWidth(), 200.0);
                PT_UNIT_ASSERT_NEAR(sl.maximumX(), 200.0);
                PT_UNIT_ASSERT_NEAR(sl.maximumY(), 400.0);
            }

            // fit=false + Fill child: short content fills viewport; tall content grows and scrolls
            {
                ScrollLayout sl;
                ScrollProbeControl shortChild( Gfx::SizeF(80, 60) );
                sl.setFitContent(false, false);
                sl.addItem(shortChild);

                sl.measure( SizeLimit::exactly(200, 150) );
                PT_UNIT_ASSERT( ! shortChild.lastLimit().hasMaximumHeight() );
                PT_UNIT_ASSERT_NEAR(shortChild.lastLimit().minimumHeight(), 150.0);
                PT_UNIT_ASSERT_NEAR(shortChild.preferredSize().width(), 200.0);
                PT_UNIT_ASSERT_NEAR(shortChild.preferredSize().height(), 150.0);
                PT_UNIT_ASSERT_NEAR(sl.maximumY(), 150.0);

                // Under atMost (e.g. popup), short Fill child does not inflate to maximum
                sl.measure( SizeLimit::atMost(200, 300) );
                PT_UNIT_ASSERT_NEAR(shortChild.preferredSize().width(), 80.0);
                PT_UNIT_ASSERT_NEAR(shortChild.preferredSize().height(), 60.0);

                ScrollProbeControl tallChild( Gfx::SizeF(80, 400) );
                sl.removeItem(shortChild);
                sl.addItem(tallChild);
                sl.measure( SizeLimit::exactly(200, 150) );
                PT_UNIT_ASSERT_NEAR(tallChild.preferredSize().height(), 400.0);
                PT_UNIT_ASSERT_NEAR(sl.maximumY(), 400.0);
            }
        }

        void ScrollViewFitNoFalseHorizontalBar()
        {
            Application app;
            Pixmap surface;
            surface.reset( Gfx::SizeF(400, 400) );

            ExposedScrollView sv;
            ScrollProbeControl child( Gfx::SizeF(80, 300) );
            sv.setFitContent(true, false);
            sv.setContent(child);
            prepareTree(sv, surface);

            // Vertical overflow triggers Y scrollbar (16px); Fit child shrinks to 184px -> no X bar
            sv.measure( SizeLimit::exactly(200.0, 150.0) );
            PT_UNIT_ASSERT_NEAR(child.lastLimit().maximumWidth(), 184.0);
            PT_UNIT_ASSERT_NEAR(sv.maximumX(), 184.0);

            sv.layoutRect( Gfx::RectF(200.0, 150.0) );
            PT_UNIT_ASSERT_NEAR(sv.scrollBarX().maximumPosition(), 0.0);
            PT_UNIT_ASSERT_NEAR(sv.scrollBarY().maximumPosition(), 150.0); // 300 - 150
        }

        void ScrollViewWrappingConverges()
        {
            Application app;
            Pixmap surface;
            surface.reset( Gfx::SizeF(400, 400) );

            ExposedScrollView sv;
            // At width 200: height = 32000 / 200 = 160 > 150 -> Y bar (16px) -> re-measure at 184 -> height = ceil(32000/184) = 174
            ScrollProbeControl wrap( Gfx::SizeF(100, 50), 32000.0 );
            sv.setFitContent(true, false);
            sv.setContent(wrap);
            prepareTree(sv, surface);

            sv.measure( SizeLimit::exactly(200.0, 150.0) );
            PT_UNIT_ASSERT_NEAR(wrap.lastLimit().maximumWidth(), 184.0);
            PT_UNIT_ASSERT_NEAR(sv.maximumY(), std::ceil(32000.0 / 184.0));
        }

        void ScrollViewCrossAxisTrigger()
        {
            Application app;
            Pixmap surface;
            surface.reset( Gfx::SizeF(400, 400) );

            ExposedScrollView sv;
            // Width 190 fits in 200 initially, height 300 overflows 150 -> Y bar (16px) narrows viewport to 184 -> 190 > 184 triggers X bar!
            ScrollProbeControl rigid( Gfx::SizeF(190, 300) );
            sv.setFitContent(false, false);
            sv.setContent(rigid);
            prepareTree(sv, surface);

            sv.measure( SizeLimit::exactly(200.0, 150.0) );
            sv.layoutRect( Gfx::RectF(200.0, 150.0) );

            // Both scrollbars active: viewport is 184 x 134
            PT_UNIT_ASSERT_NEAR(sv.scrollBarX().maximumPosition(), 190.0 - 184.0);
            PT_UNIT_ASSERT_NEAR(sv.scrollBarY().maximumPosition(), 300.0 - 134.0);
        }

        void ScrollViewDirectOnLayout()
        {
            Application app;
            Pixmap surface;
            surface.reset( Gfx::SizeF(400, 400) );

            ExposedScrollView sv;
            ScrollProbeControl child( Gfx::SizeF(100, 300) );
            sv.setFitContent(false, false);
            sv.setContent(child);
            prepareTree(sv, surface);

            // Populate scrollLayout extent via unbounded measure (no scrollbars measured yet!)
            sv.measure( SizeLimit::unbounded() );
            PT_UNIT_ASSERT_NEAR(sv.scrollBarY().preferredSize().width(), 0.0);

            // Direct onLayout with tight viewport must measure scrollbar on demand
            sv.layoutRect( Gfx::RectF(200.0, 150.0) );
            PT_UNIT_ASSERT(sv.scrollBarY().preferredSize().width() > 0.0);
            PT_UNIT_ASSERT_NEAR(sv.scrollBarY().maximumPosition(), 150.0);
        }

        void ListBoxMeasureWithMarginAndScrollBar()
        {
            Application app;
            Pixmap surface;
            surface.reset( Gfx::SizeF(400, 400) );

            ExposedListBox list;
            list.setFrame(false);
            list.setPadding(4.0);
            list.scrollView().setMargin(6.0);

            ListBoxItem items[10];
            for(int i = 0; i < 10; ++i)
            {
                items[i].setText("Item");
                list.addItem(items[i]);
            }

            prepareTree(list, surface);

            // Cap height so vertical scrollbar appears; measure must equal _scrollView.preferredSize() + insets
            Gfx::SizeF m = list.measure( SizeLimit::atMost(300.0, 120.0) );
            Gfx::SizeF svPref = list.scrollView().preferredSize();

            double hspace = list.padding().leftRight() + list.scrollView().margin().leftRight();
            double vspace = list.padding().topBottom() + list.scrollView().margin().topBottom();

            // Must NOT double-count _scrollView.margin() and must include scrollbar thickness
            PT_UNIT_ASSERT_NEAR(m.width(), svPref.width() + hspace);
            PT_UNIT_ASSERT_NEAR(m.height(), std::min(120.0, svPref.height() + vspace));
            PT_UNIT_ASSERT(svPref.width() > items[0].preferredSize().width());

            // Layout must apply both list padding (4) and scrollView margin (6)
            list.layoutRect( Gfx::RectF(300.0, 120.0) );
            PT_UNIT_ASSERT_NEAR(list.scrollView().position().x(), 10.0);
            PT_UNIT_ASSERT_NEAR(list.scrollView().position().y(), 10.0);
            PT_UNIT_ASSERT_NEAR(list.scrollView().size().width(), 280.0);
            PT_UNIT_ASSERT_NEAR(list.scrollView().size().height(), 100.0);
        }

        void InvisibleChildrenSkipped()
        {
            Application app;
            ScrollLayout sl;
            ScrollProbeControl visible( Gfx::SizeF(80, 40) );
            ScrollProbeControl hidden( Gfx::SizeF(500, 600) );
            ShowEvent hideEv(hidden, false);
            hidden.processEvent(hideEv);

            sl.addItem(visible);
            sl.addItem(hidden);

            Gfx::SizeF m = sl.measure( SizeLimit::unbounded() );
            PT_UNIT_ASSERT_NEAR(m.width(), 80.0);
            PT_UNIT_ASSERT_NEAR(m.height(), 40.0);
            PT_UNIT_ASSERT_NEAR(sl.maximumX(), 80.0);
            PT_UNIT_ASSERT_NEAR(sl.maximumY(), 40.0);
        }

        void ListBoxInAutoSizeWindow()
        {
            Application app;
            Pixmap surface;
            surface.reset( Gfx::SizeF(400, 400) );

            class PopupWindow : public Window
            {
                public:
                    Gfx::SizeF measurePopup(const SizeLimit& limit)
                    { return onMeasure(limit); }
            };

            SizeLimit comboLimit = SizeLimit().withExactWidth(180.0)
                                              .withMaximumHeight(150.0);

            // Short ListBox (2 items): shrinks below 150
            {
                PopupWindow popup;
                ListBox list;
                ListBoxItem a;
                ListBoxItem b;
                a.setText("Alpha");
                b.setText("Beta");
                list.addItem(a);
                list.addItem(b);
                popup.setContent(&list);
                prepareTree(list, surface);

                Gfx::SizeF s = popup.measurePopup(comboLimit);
                PT_UNIT_ASSERT_NEAR(s.width(), 180.0);
                PT_UNIT_ASSERT(s.height() > 0.0);
                PT_UNIT_ASSERT(s.height() < 150.0);
            }

            // Long ListBox (15 items): caps at 150
            {
                PopupWindow popup;
                ListBox list;
                ListBoxItem items[15];
                for(int i = 0; i < 15; ++i)
                {
                    items[i].setText("Entry");
                    list.addItem(items[i]);
                }
                popup.setContent(&list);
                prepareTree(list, surface);

                Gfx::SizeF s = popup.measurePopup(comboLimit);
                PT_UNIT_ASSERT_NEAR(s.width(), 180.0);
                PT_UNIT_ASSERT_NEAR(s.height(), 150.0);
            }
        }
};

Unit::RegisterTest<ScrollLayoutTest> _registerScrollLayoutTest;

} // namespace Forms

} // namespace Pt
