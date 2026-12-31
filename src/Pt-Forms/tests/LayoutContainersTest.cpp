/* Copyright (C) 2026 Marc Boris Duerner

   SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
*/

#include <Pt/Unit/Assertion.h>
#include <Pt/Unit/TestSuite.h>
#include <Pt/Unit/RegisterTest.h>
#include <Pt/Forms/Application.h>
#include <Pt/Forms/FlowLayout.h>
#include <Pt/Forms/DockingLayout.h>
#include <Pt/Forms/GridLayout.h>
#include <Pt/Forms/StackLayout.h>
#include <Pt/Forms/CanvasLayout.h>
#include <cmath>

namespace Pt {

namespace Forms {

namespace {

class BoxControl : public Control
{
    public:
        explicit BoxControl(const Gfx::SizeF& size = Gfx::SizeF(50, 20))
        : _intrinsic(size)
        {
            onShow(true);
        }

        void setShown(bool b)
        { onShow(b); }

        void setIntrinsicSize(const Gfx::SizeF& s)
        { _intrinsic = s; }

        const Gfx::PointF& lastMove() const
        { return _lastMove; }

        const Gfx::SizeF& lastResize() const
        { return _lastResize; }

    protected:
        virtual Gfx::SizeF onMeasure(const SizeLimit& /*limit*/)
        {
            return _intrinsic;
        }

        virtual void onRequestMove(const Gfx::PointF& p)
        {
            _lastMove = p;
            Control::onRequestMove(p);
        }

        virtual void onRequestResize(const Gfx::SizeF& s)
        {
            _lastResize = s;
            Control::onRequestResize(s);
        }

    private:
        Gfx::SizeF  _intrinsic;
        Gfx::PointF _lastMove;
        Gfx::SizeF  _lastResize;
};

class ExposedFlowLayout : public FlowLayout
{
    public:
        explicit ExposedFlowLayout(Direction d = Direction::Left)
        : FlowLayout(d)
        , _measureCount(0)
        { onShow(true); }

        void layoutRect(const Gfx::RectF& rect)
        { onLayout(rect); }

        std::size_t measureCount() const
        { return _measureCount; }

    protected:
        virtual Gfx::SizeF onMeasure(const SizeLimit& limit)
        {
            ++_measureCount;
            return FlowLayout::onMeasure(limit);
        }

    private:
        std::size_t _measureCount;
};

class ExposedDockingLayout : public DockingLayout
{
    public:
        ExposedDockingLayout()
        : _measureCount(0)
        { onShow(true); }

        void layoutRect(const Gfx::RectF& rect)
        { onLayout(rect); }

        std::size_t measureCount() const
        { return _measureCount; }

        const Gfx::PointF& lastMove() const
        { return _lastMove; }

        const Gfx::SizeF& lastResize() const
        { return _lastResize; }

    protected:
        virtual Gfx::SizeF onMeasure(const SizeLimit& limit)
        {
            ++_measureCount;
            return DockingLayout::onMeasure(limit);
        }

        virtual void onRequestMove(const Gfx::PointF& p)
        {
            _lastMove = p;
            DockingLayout::onRequestMove(p);
        }

        virtual void onRequestResize(const Gfx::SizeF& s)
        {
            _lastResize = s;
            DockingLayout::onRequestResize(s);
        }

    private:
        std::size_t _measureCount;
        Gfx::PointF _lastMove;
        Gfx::SizeF  _lastResize;
};

class ExposedGridLayout : public GridLayout
{
    public:
        explicit ExposedGridLayout(Orientation o = Vertical, std::size_t span = 0)
        : GridLayout(o, span)
        , _measureCount(0)
        { onShow(true); }

        void layoutRect(const Gfx::RectF& rect)
        { onLayout(rect); }

        std::size_t measureCount() const
        { return _measureCount; }

    protected:
        virtual Gfx::SizeF onMeasure(const SizeLimit& limit)
        {
            ++_measureCount;
            return GridLayout::onMeasure(limit);
        }

    private:
        std::size_t _measureCount;
};

class ExposedStackLayout : public StackLayout
{
    public:
        ExposedStackLayout()
        { onShow(true); }

        void layoutRect(const Gfx::RectF& rect)
        { onLayout(rect); }
};

class ExposedCanvasLayout : public CanvasLayout
{
    public:
        ExposedCanvasLayout()
        { onShow(true); }

        void layoutRect(const Gfx::RectF& rect)
        { onLayout(rect); }
};

} // namespace

class FlowLayoutTest : public Unit::TestSuite
{
    public:
        FlowLayoutTest()
        : Unit::TestSuite("Pt::Forms::FlowLayoutTest")
        {
            Unit::TestSuite::registerMethod("PaddingNotDoubleCounted", *this,
                                            &FlowLayoutTest::PaddingNotDoubleCounted);
            Unit::TestSuite::registerMethod("CenterSkipsInvisible", *this,
                                            &FlowLayoutTest::CenterSkipsInvisible);
            Unit::TestSuite::registerMethod("CrossAxisChildPolicy", *this,
                                            &FlowLayoutTest::CrossAxisChildPolicy);
            Unit::TestSuite::registerMethod("CenterWithPaddingAllDirections", *this,
                                            &FlowLayoutTest::CenterWithPaddingAllDirections);
            Unit::TestSuite::registerMethod("ReverseOrderAndRelayout", *this,
                                            &FlowLayoutTest::ReverseOrderAndRelayout);
        }

    protected:
        void PaddingNotDoubleCounted()
        {
            Application app;

            ExposedFlowLayout hflow(Direction::Left);
            hflow.setPadding(10.0);
            BoxControl a( Gfx::SizeF(40, 20) );
            BoxControl b( Gfx::SizeF(60, 30) );
            hflow.addItem(a);
            hflow.addItem(b);

            Gfx::SizeF hSize = hflow.measure( SizeLimit::unbounded() );
            PT_UNIT_ASSERT_NEAR(hSize.width(), 120.0);  // 40 + 60 + 20
            PT_UNIT_ASSERT_NEAR(hSize.height(), 50.0);  // 30 + 20 (NOT 30 + 40)

            ExposedFlowLayout vflow(Direction::Top);
            vflow.setPadding(10.0);
            BoxControl c( Gfx::SizeF(40, 20) );
            BoxControl d( Gfx::SizeF(60, 30) );
            vflow.addItem(c);
            vflow.addItem(d);

            Gfx::SizeF vSize = vflow.measure( SizeLimit::unbounded() );
            PT_UNIT_ASSERT_NEAR(vSize.width(), 80.0);   // 60 + 20 (NOT 60 + 40)
            PT_UNIT_ASSERT_NEAR(vSize.height(), 70.0);  // 20 + 30 + 20
        }

        void CenterSkipsInvisible()
        {
            Application app;

            ExposedFlowLayout hflow(Direction::Left);
            hflow.setCenter(true);
            BoxControl visible( Gfx::SizeF(40, 20) );
            BoxControl hidden( Gfx::SizeF(100, 20) );
            hidden.setShown(false);
            hflow.addItem(visible);
            hflow.addItem(hidden);

            hflow.measure( SizeLimit::exactly(200.0, 50.0) );
            hflow.layoutRect( Gfx::RectF(200.0, 50.0) );

            // Centered single visible 40px item in 200px -> x = 80
            PT_UNIT_ASSERT_NEAR(visible.lastMove().x(), 80.0);
        }

        void CrossAxisChildPolicy()
        {
            Application app;

            ExposedFlowLayout hflow(Direction::Left);
            BoxControl fixedH( Gfx::SizeF(50, 20) );
            fixedH.setSizePolicy( SizePolicy::fixed(50.0, 24.0) );

            BoxControl prefH( Gfx::SizeF(50, 20) );
            prefH.setSizePolicy( SizePolicy::preferred() );

            BoxControl fillH( Gfx::SizeF(50, 20) );

            hflow.addItem(fixedH);
            hflow.addItem(prefH);
            hflow.addItem(fillH);

            hflow.measure( SizeLimit::exactly(300.0, 100.0) );
            hflow.layoutRect( Gfx::RectF(300.0, 100.0) );

            PT_UNIT_ASSERT_NEAR(fixedH.lastResize().height(), 24.0);
            PT_UNIT_ASSERT_NEAR(prefH.lastResize().height(), 20.0);
            PT_UNIT_ASSERT_NEAR(fillH.lastResize().height(), 100.0);
        }

        void CenterWithPaddingAllDirections()
        {
            Application app;

            // Asymmetric horizontal padding: left=40, right=0 -> inner [40, 200], width 160.
            // Centered 100px item -> [70, 170] for both Left and Right.
            {
                ExposedFlowLayout left(Direction::Left);
                left.setPadding( Spacing(40.0, 0.0, 0.0, 0.0) );
                left.setCenter(true);
                BoxControl item( Gfx::SizeF(100, 20) );
                left.addItem(item);

                left.measure( SizeLimit::exactly(200.0, 50.0) );
                left.layoutRect( Gfx::RectF(200.0, 50.0) );
                PT_UNIT_ASSERT_NEAR(item.lastMove().x(), 70.0);

                // Overflow clamps to padding().left() instead of shifting negative
                left.measure( SizeLimit::exactly(120.0, 50.0) );
                left.layoutRect( Gfx::RectF(120.0, 50.0) );
                PT_UNIT_ASSERT_NEAR(item.lastMove().x(), 40.0);
            }

            {
                ExposedFlowLayout right(Direction::Right);
                right.setPadding( Spacing(40.0, 0.0, 0.0, 0.0) );
                right.setCenter(true);
                BoxControl item( Gfx::SizeF(100, 20) );
                right.addItem(item);

                right.measure( SizeLimit::exactly(200.0, 50.0) );
                right.layoutRect( Gfx::RectF(200.0, 50.0) );
                PT_UNIT_ASSERT_NEAR(item.lastMove().x(), 70.0);
            }

            // Symmetric padding on Right must also stay truly centered
            {
                ExposedFlowLayout right(Direction::Right);
                right.setPadding(20.0);
                right.setCenter(true);
                BoxControl item( Gfx::SizeF(100, 20) );
                right.addItem(item);

                right.measure( SizeLimit::exactly(200.0, 60.0) );
                right.layoutRect( Gfx::RectF(200.0, 60.0) );
                PT_UNIT_ASSERT_NEAR(item.lastMove().x(), 50.0);
            }

            // Asymmetric vertical padding: top=20, bottom=10 -> inner [20, 190], height 170.
            // Centered 100px item -> [55, 155] for both Top and Bottom.
            {
                ExposedFlowLayout top(Direction::Top);
                top.setPadding( Spacing(0.0, 20.0, 0.0, 10.0) );
                top.setCenter(true);
                BoxControl item( Gfx::SizeF(40, 100) );
                top.addItem(item);

                top.measure( SizeLimit::exactly(80.0, 200.0) );
                top.layoutRect( Gfx::RectF(80.0, 200.0) );
                PT_UNIT_ASSERT_NEAR(item.lastMove().y(), 55.0);
            }

            {
                ExposedFlowLayout bottom(Direction::Bottom);
                bottom.setPadding( Spacing(0.0, 20.0, 0.0, 10.0) );
                bottom.setCenter(true);
                BoxControl item( Gfx::SizeF(40, 100) );
                bottom.addItem(item);

                bottom.measure( SizeLimit::exactly(80.0, 200.0) );
                bottom.layoutRect( Gfx::RectF(80.0, 200.0) );
                PT_UNIT_ASSERT_NEAR(item.lastMove().y(), 55.0);
            }
        }

        void ReverseOrderAndRelayout()
        {
            Application app;

            ExposedFlowLayout flow(Direction::Left);
            BoxControl a( Gfx::SizeF(40, 20) );
            BoxControl b( Gfx::SizeF(60, 20) );
            flow.addItem(a);
            flow.addItem(b);

            const SizeLimit limit = SizeLimit::exactly(200.0, 50.0);
            flow.measure(limit);
            std::size_t afterFirst = flow.measureCount();
            flow.layoutRect( Gfx::RectF(200.0, 50.0) );
            PT_UNIT_ASSERT_NEAR(a.lastMove().x(), 0.0);
            PT_UNIT_ASSERT_NEAR(b.lastMove().x(), 40.0);

            flow.setCenter(true);
            flow.measure(limit);
            PT_UNIT_ASSERT( flow.measureCount() > afterFirst );
            std::size_t afterCenter = flow.measureCount();

            flow.setReverse(true);
            flow.measure(limit);
            PT_UNIT_ASSERT( flow.measureCount() > afterCenter );
            flow.layoutRect( Gfx::RectF(200.0, 50.0) );
            PT_UNIT_ASSERT_NEAR(b.lastMove().x(), 50.0);
            PT_UNIT_ASSERT_NEAR(a.lastMove().x(), 110.0);

            // Direction::Right with asymmetric margins (forward: A rightmost, B to its left)
            ExposedFlowLayout rightFlow(Direction::Right);
            rightFlow.setPadding( Spacing(20.0, 0.0, 10.0, 0.0) );
            BoxControl first( Gfx::SizeF(40, 20) );
            first.setMargin( Spacing(5.0, 0.0, 15.0, 0.0) );
            BoxControl second( Gfx::SizeF(60, 20) );
            second.setMargin( Spacing(2.0, 0.0, 8.0, 0.0) );
            rightFlow.addItem(first);
            rightFlow.addItem(second);

            rightFlow.measure(limit);
            rightFlow.layoutRect( Gfx::RectF(200.0, 50.0) );
            PT_UNIT_ASSERT_NEAR(first.lastMove().x(), 135.0);
            PT_UNIT_ASSERT_NEAR(second.lastMove().x(), 62.0);

            rightFlow.setReverse(true);
            rightFlow.measure(limit);
            rightFlow.layoutRect( Gfx::RectF(200.0, 50.0) );
            PT_UNIT_ASSERT_NEAR(second.lastMove().x(), 122.0);
            PT_UNIT_ASSERT_NEAR(first.lastMove().x(), 65.0);
        }
};


class DockingLayoutTest : public Unit::TestSuite
{
    public:
        DockingLayoutTest()
        : Unit::TestSuite("Pt::Forms::DockingLayoutTest")
        {
            Unit::TestSuite::registerMethod("EdgesAndFill", *this,
                                            &DockingLayoutTest::EdgesAndFill);
            Unit::TestSuite::registerMethod("UnboundedIntrinsic", *this,
                                            &DockingLayoutTest::UnboundedIntrinsic);
            Unit::TestSuite::registerMethod("BottomDockedStaysPinnedWhenShrinking", *this,
                                            &DockingLayoutTest::BottomDockedStaysPinnedWhenShrinking);
            Unit::TestSuite::registerMethod("RightBottomMarginsAndSetDockingStyle", *this,
                                            &DockingLayoutTest::RightBottomMarginsAndSetDockingStyle);
        }

    protected:
        void EdgesAndFill()
        {
            Application app;
            ExposedDockingLayout dock;

            BoxControl top( Gfx::SizeF(80, 30) );
            BoxControl left( Gfx::SizeF(120, 40) );
            BoxControl body( Gfx::SizeF(100, 100) );
            body.setSizePolicy( SizePolicy::preferred() );

            dock.addItem(top, DockingLayout::Top);
            dock.addItem(left, DockingLayout::Left);
            dock.addItem(body, DockingLayout::Fill);

            Gfx::SizeF m = dock.measure( SizeLimit::exactly(400.0, 300.0) );
            PT_UNIT_ASSERT_NEAR(m.width(), 400.0);
            PT_UNIT_ASSERT_NEAR(m.height(), 300.0);

            // Top edge did NOT inflate vertically, Left edge did NOT inflate horizontally
            PT_UNIT_ASSERT_NEAR(top.preferredSize().height(), 30.0);
            PT_UNIT_ASSERT_NEAR(left.preferredSize().width(), 120.0);

            dock.layoutRect( Gfx::RectF(400.0, 300.0) );
            PT_UNIT_ASSERT_NEAR(top.lastResize().width(), 400.0);
            PT_UNIT_ASSERT_NEAR(top.lastResize().height(), 30.0);
            PT_UNIT_ASSERT_NEAR(left.lastResize().width(), 120.0);
            PT_UNIT_ASSERT_NEAR(left.lastResize().height(), 270.0);
            // Preferred Fill child keeps its intrinsic size instead of stretching
            PT_UNIT_ASSERT_NEAR(body.lastResize().width(), 100.0);
            PT_UNIT_ASSERT_NEAR(body.lastResize().height(), 100.0);
        }

        void UnboundedIntrinsic()
        {
            Application app;
            ExposedDockingLayout dock;
            dock.setPadding(5.0);

            BoxControl top( Gfx::SizeF(80, 30) );
            BoxControl left( Gfx::SizeF(100, 40) );
            BoxControl body( Gfx::SizeF(200, 150) );

            dock.addItem(top, DockingLayout::Top);
            dock.addItem(left, DockingLayout::Left);
            dock.addItem(body, DockingLayout::Fill);

            Gfx::SizeF m = dock.measure( SizeLimit::unbounded() );
            PT_UNIT_ASSERT_NEAR(m.width(), 310.0);   // 100 + 200 + 10
            PT_UNIT_ASSERT_NEAR(m.height(), 190.0);  // 30 + 150 + 10
        }

        void BottomDockedStaysPinnedWhenShrinking()
        {
            Application app;
            ExposedDockingLayout outer;
            outer.setPadding(20.0);

            BoxControl topFill( Gfx::SizeF(100, 40) );
            BoxControl icon( Gfx::SizeF(36, 36) );

            ExposedDockingLayout buttonBar;
            BoxControl rows[6];
            for(int i = 0; i < 6; ++i)
            {
                rows[i].setIntrinsicSize( Gfx::SizeF(100, 50) );
                buttonBar.addItem(rows[i], DockingLayout::Top);
            }

            outer.addItem(topFill, DockingLayout::Fill);
            outer.addItem(icon, DockingLayout::Bottom);
            outer.addItem(buttonBar, DockingLayout::Bottom);

            // Tall window (500px): topFill absorbs remaining height, buttonBar has full 300px
            outer.measure( SizeLimit::exactly(250.0, 500.0) );
            outer.layoutRect( Gfx::RectF(250.0, 500.0) );
            PT_UNIT_ASSERT_NEAR(buttonBar.preferredSize().height(), 300.0);
            PT_UNIT_ASSERT_NEAR(topFill.lastResize().height(), 124.0); // 500 - 40 - 36 - 300
            PT_UNIT_ASSERT_NEAR(icon.lastMove().y(), 444.0);           // 500 - 20 - 36
            PT_UNIT_ASSERT_NEAR(buttonBar.lastMove().y(), 144.0);      // 444 - 300

            // Shrunk shorter than buttonBar + icon (250px):
            // topFill collapses to 0, while buttonBar keeps its 300px height pinned to the bottom
            outer.measure( SizeLimit::exactly(250.0, 250.0) );
            outer.layoutRect( Gfx::RectF(250.0, 250.0) );
            PT_UNIT_ASSERT_NEAR(buttonBar.preferredSize().height(), 300.0);
            PT_UNIT_ASSERT_NEAR(topFill.lastResize().height(), 0.0);
            PT_UNIT_ASSERT_NEAR(icon.lastMove().y(), 194.0);           // 250 - 20 - 36
            PT_UNIT_ASSERT_NEAR(buttonBar.lastMove().y(), -106.0);     // 194 - 300
            PT_UNIT_ASSERT_NEAR(buttonBar.lastResize().height(), 300.0);
        }

        void RightBottomMarginsAndSetDockingStyle()
        {
            Application app;
            ExposedDockingLayout dock;
            dock.setPadding( Spacing(10.0, 20.0, 30.0, 40.0) );

            BoxControl right( Gfx::SizeF(50, 20) );
            right.setMargin( Spacing(4.0, 3.0, 6.0, 7.0) );

            BoxControl bottom( Gfx::SizeF(80, 30) );
            bottom.setMargin( Spacing(2.0, 5.0, 8.0, 15.0) );

            BoxControl body( Gfx::SizeF(40, 40) );
            body.setMargin( Spacing(1.0, 2.0, 3.0, 4.0) );

            dock.addItem(right, DockingLayout::Right);
            dock.addItem(bottom, DockingLayout::Bottom);
            dock.addItem(body, DockingLayout::Fill);

            dock.measure( SizeLimit::exactly(300.0, 200.0) );
            dock.layoutRect( Gfx::RectF(300.0, 200.0) );

            // Inner rect: x in [10, 270], y in [20, 160]
            // Right slot: width = 50 + 10 = 60 -> slot x in [210, 270], pos = (214, 23), size = (50, 130)
            PT_UNIT_ASSERT_NEAR(right.lastMove().x(), 214.0);
            PT_UNIT_ASSERT_NEAR(right.lastMove().y(), 23.0);
            PT_UNIT_ASSERT_NEAR(right.lastResize().width(), 50.0);
            PT_UNIT_ASSERT_NEAR(right.lastResize().height(), 130.0);

            // Remaining x in [10, 210], y in [20, 160]
            // Bottom slot: height = 30 + 20 = 50 -> slot y in [110, 160], pos = (12, 115), size = (190, 30)
            PT_UNIT_ASSERT_NEAR(bottom.lastMove().x(), 12.0);
            PT_UNIT_ASSERT_NEAR(bottom.lastMove().y(), 115.0);
            PT_UNIT_ASSERT_NEAR(bottom.lastResize().width(), 190.0);
            PT_UNIT_ASSERT_NEAR(bottom.lastResize().height(), 30.0);

            // Fill slot: x in [10, 210], y in [20, 110] -> pos = (11, 22), size = (196, 84)
            PT_UNIT_ASSERT_NEAR(body.lastMove().x(), 11.0);
            PT_UNIT_ASSERT_NEAR(body.lastMove().y(), 22.0);
            PT_UNIT_ASSERT_NEAR(body.lastResize().width(), 196.0);
            PT_UNIT_ASSERT_NEAR(body.lastResize().height(), 84.0);

            // setDockingStyle triggers relayout()
            std::size_t beforeCount = dock.measureCount();
            dock.setDockingStyle(right, DockingLayout::Left);
            dock.measure( SizeLimit::exactly(300.0, 200.0) );
            PT_UNIT_ASSERT(dock.measureCount() > beforeCount);

            dock.layoutRect( Gfx::RectF(300.0, 200.0) );
            // Left slot: x in [10, 70] -> pos = (14, 23), Fill x in [70, 270] -> pos = (71, 22)
            PT_UNIT_ASSERT_NEAR(right.lastMove().x(), 14.0);
            PT_UNIT_ASSERT_NEAR(body.lastMove().x(), 71.0);
        }
};


class GridLayoutTest : public Unit::TestSuite
{
    public:
        GridLayoutTest()
        : Unit::TestSuite("Pt::Forms::GridLayoutTest")
        {
            Unit::TestSuite::registerMethod("AutoSpanAtMost", *this,
                                            &GridLayoutTest::AutoSpanAtMost);
            Unit::TestSuite::registerMethod("CrossAxisCappingAndZeroGuard", *this,
                                            &GridLayoutTest::CrossAxisCappingAndZeroGuard);
            Unit::TestSuite::registerMethod("OrientationRelayoutAndOverflowClamp", *this,
                                            &GridLayoutTest::OrientationRelayoutAndOverflowClamp);
        }

    protected:
        void AutoSpanAtMost()
        {
            Application app;
            ExposedGridLayout grid(GridLayout::Vertical, 0);

            BoxControl items[9];
            for(int i = 0; i < 9; ++i)
                grid.addItem(items[i]); // each 50 x 20

            // Under atMost(120, 500): round(sqrt(9)) = 3, maxCols = 120/50 = 2 -> cols = 2, rows = 5
            Gfx::SizeF m = grid.measure( SizeLimit::atMost(120.0, 500.0) );
            PT_UNIT_ASSERT_NEAR(m.width(), 100.0);
            PT_UNIT_ASSERT_NEAR(m.height(), 100.0);

            // Under atMost(300, 500): round(sqrt(9)) = 3, maxCols = 6 -> cols = 3, rows = 3
            Gfx::SizeF m2 = grid.measure( SizeLimit::atMost(300.0, 500.0) );
            PT_UNIT_ASSERT_NEAR(m2.width(), 150.0);
            PT_UNIT_ASSERT_NEAR(m2.height(), 60.0);
        }

        void CrossAxisCappingAndZeroGuard()
        {
            Application app;
            ExposedGridLayout grid(GridLayout::Vertical, 0);

            BoxControl items[6];
            for(int i = 0; i < 6; ++i)
                grid.addItem(items[i]); // each 50 x 20

            // Primary width unbounded, cross height bounded to 40 (maxRows = 2 -> 3 cols x 2 rows)
            SizeLimit crossCap = SizeLimit().withMaximumHeight(40.0);
            Gfx::SizeF m = grid.measure(crossCap);
            PT_UNIT_ASSERT_NEAR(m.width(), 150.0);
            PT_UNIT_ASSERT_NEAR(m.height(), 40.0);

            // Height smaller than one item (maxRows == 0): must not divide by zero
            SizeLimit tinyH = SizeLimit().withMaximumHeight(5.0);
            Gfx::SizeF mTiny = grid.measure(tinyH);
            PT_UNIT_ASSERT(mTiny.width() > 0.0);
        }

        void OrientationRelayoutAndOverflowClamp()
        {
            Application app;
            ExposedGridLayout grid(GridLayout::Vertical, 3);
            grid.setPadding( Spacing(10.0, 5.0, 10.0, 5.0) );

            BoxControl items[4];
            for(int i = 0; i < 4; ++i)
                grid.addItem(items[i]); // each 50 x 20

            grid.measure( SizeLimit::unbounded() );
            // Overflow: innerWidth = 80 < 3 * 50 = 150 -> offset clamped to 0 -> startX = 10
            grid.layoutRect( Gfx::RectF(100.0, 100.0) );
            PT_UNIT_ASSERT_NEAR(items[0].lastMove().x(), 10.0);
            PT_UNIT_ASSERT_NEAR(items[0].lastMove().y(), 5.0);

            // setOrientation triggers relayout() and switches to Horizontal with 2 rows
            std::size_t beforeCount = grid.measureCount();
            grid.setOrientation(GridLayout::Horizontal, 2);
            Gfx::SizeF m = grid.measure( SizeLimit::unbounded() );
            PT_UNIT_ASSERT(grid.measureCount() > beforeCount);
            PT_UNIT_ASSERT_NEAR(m.width(), 120.0);  // 2 cols * 50 + 20
            PT_UNIT_ASSERT_NEAR(m.height(), 50.0);  // 2 rows * 20 + 10

            // Inner height = 90, gridHeight = 40 -> offset = 25 -> startY = 5 + 25 = 30
            grid.layoutRect( Gfx::RectF(200.0, 100.0) );
            PT_UNIT_ASSERT_NEAR(items[0].lastMove().x(), 10.0);
            PT_UNIT_ASSERT_NEAR(items[0].lastMove().y(), 30.0);
            PT_UNIT_ASSERT_NEAR(items[1].lastMove().x(), 10.0);
            PT_UNIT_ASSERT_NEAR(items[1].lastMove().y(), 50.0);
            PT_UNIT_ASSERT_NEAR(items[2].lastMove().x(), 60.0);
            PT_UNIT_ASSERT_NEAR(items[2].lastMove().y(), 30.0);
        }
};


class StackAndCanvasLayoutTest : public Unit::TestSuite
{
    public:
        StackAndCanvasLayoutTest()
        : Unit::TestSuite("Pt::Forms::StackAndCanvasLayoutTest")
        {
            Unit::TestSuite::registerMethod("StackLayoutRespectsChildPolicy", *this,
                                            &StackAndCanvasLayoutTest::StackLayoutRespectsChildPolicy);
            Unit::TestSuite::registerMethod("CanvasLayoutEmptySizeIntrinsic", *this,
                                            &StackAndCanvasLayoutTest::CanvasLayoutEmptySizeIntrinsic);
        }

    protected:
        void StackLayoutRespectsChildPolicy()
        {
            Application app;
            ExposedStackLayout stack;
            stack.setPadding(10.0);

            BoxControl page( Gfx::SizeF(80, 40) );
            page.setSizePolicy( SizePolicy::fixed(80.0, 40.0) );
            stack.addItem(page);
            stack.setCurrent(0);

            Gfx::SizeF m = stack.measure( SizeLimit::unbounded() );
            PT_UNIT_ASSERT_NEAR(m.width(), 100.0);
            PT_UNIT_ASSERT_NEAR(m.height(), 60.0);

            stack.layoutRect( Gfx::RectF(300.0, 200.0) );
            PT_UNIT_ASSERT_NEAR(page.lastResize().width(), 80.0);
            PT_UNIT_ASSERT_NEAR(page.lastResize().height(), 40.0);
        }

        void CanvasLayoutEmptySizeIntrinsic()
        {
            Application app;
            ExposedCanvasLayout canvas;
            canvas.setPadding(5.0);

            BoxControl a( Gfx::SizeF(60, 25) );
            BoxControl b( Gfx::SizeF(40, 20) );
            BoxControl hidden( Gfx::SizeF(300, 300) );
            hidden.setShown(false);
            canvas.addItem( a, Gfx::PointF(10, 10), Gfx::SizeF(0, 0) );
            canvas.addItem( b, Gfx::PointF(100, 50), Gfx::SizeF(80, 30) );
            canvas.addItem( hidden, Gfx::PointF(400, 400), Gfx::SizeF(300, 300) );

            Gfx::SizeF m = canvas.measure( SizeLimit::unbounded() );
            PT_UNIT_ASSERT_NEAR(m.width(), 190.0);  // max(10+60, 100+80) + 10
            PT_UNIT_ASSERT_NEAR(m.height(), 90.0);  // max(10+25, 50+30) + 10

            canvas.layoutRect( Gfx::RectF(300.0, 200.0) );
            PT_UNIT_ASSERT_NEAR(a.lastResize().width(), 60.0);
            PT_UNIT_ASSERT_NEAR(a.lastResize().height(), 25.0);
            PT_UNIT_ASSERT_NEAR(b.lastResize().width(), 80.0);
            PT_UNIT_ASSERT_NEAR(b.lastResize().height(), 30.0);
        }
};

Unit::RegisterTest<FlowLayoutTest> _registerFlowLayoutTest;
Unit::RegisterTest<DockingLayoutTest> _registerDockingLayoutTest;
Unit::RegisterTest<GridLayoutTest> _registerGridLayoutTest;
Unit::RegisterTest<StackAndCanvasLayoutTest> _registerStackAndCanvasLayoutTest;

} // namespace Forms

} // namespace Pt
