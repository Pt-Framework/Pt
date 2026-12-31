/* Copyright (C) 2026 Marc Boris Duerner

   SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
*/

#include <Pt/Unit/Assertion.h>
#include <Pt/Unit/TestSuite.h>
#include <Pt/Unit/RegisterTest.h>
#include <Pt/Forms/Application.h>
#include <Pt/Forms/Control.h>
#include <Pt/Forms/FlowLayout.h>
#include <Pt/Forms/LayoutEvent.h>
#include <cmath>

namespace Pt {

namespace Forms {

namespace {

class ProbeControl : public Control
{
    public:
        explicit ProbeControl(const Gfx::SizeF& intrinsic = Gfx::SizeF(100, 50),
                              double wrapArea = 0.0)
        : _intrinsic(intrinsic)
        , _wrapArea(wrapArea)
        , _measureCount(0)
        {
            onShow(true);
        }

        std::size_t measureCount() const
        { return _measureCount; }

        const SizeLimit& lastInnerLimit() const
        { return _lastInner; }

        void applyRescale(double factor)
        {
            RescaleEvent ev(*this, factor);
            processEvent(ev);
        }

    protected:
        virtual Gfx::SizeF onMeasure(const SizeLimit& limit)
        {
            ++_measureCount;
            _lastInner = limit;

            if( _wrapArea > 0.0 && limit.hasMaximumWidth() && limit.maximumWidth() > 0.0 )
            {
                return Gfx::SizeF( limit.maximumWidth(),
                                   _wrapArea / limit.maximumWidth() );
            }

            return _intrinsic;
        }

    private:
        Gfx::SizeF  _intrinsic;
        double      _wrapArea;
        std::size_t _measureCount;
        SizeLimit   _lastInner;
};


class ProbeContainer : public Control
{
    public:
        ProbeContainer()
        {
            onShow(true);
        }

        void setChild(Control& child)
        {
            _child = &child;
            add(child);
        }

    protected:
        virtual Gfx::SizeF onMeasure(const SizeLimit& limit)
        {
            if(_child)
                return _child->measure(limit);

            return Gfx::SizeF(0, 0);
        }

    private:
        Control* _child = 0;
};

} // namespace

class ControlLayoutTest : public Unit::TestSuite
{
    public:
        ControlLayoutTest()
        : Unit::TestSuite("Pt::Forms::ControlLayoutTest")
        {
            Unit::TestSuite::registerMethod("AxisResolutionMatrix", *this,
                                            &ControlLayoutTest::AxisResolutionMatrix);
            Unit::TestSuite::registerMethod("WidgetLimitsAndTieBreaking", *this,
                                            &ControlLayoutTest::WidgetLimitsAndTieBreaking);
            Unit::TestSuite::registerMethod("EffectiveInnerLimit", *this,
                                            &ControlLayoutTest::EffectiveInnerLimit);
            Unit::TestSuite::registerMethod("ResizeDecoupledFromSizePolicy", *this,
                                            &ControlLayoutTest::ResizeDecoupledFromSizePolicy);
            Unit::TestSuite::registerMethod("DpiRescaleInvariance", *this,
                                            &ControlLayoutTest::DpiRescaleInvariance);
            Unit::TestSuite::registerMethod("MeasureCacheInvalidation", *this,
                                            &ControlLayoutTest::MeasureCacheInvalidation);
        }

    protected:
        void AxisResolutionMatrix()
        {
            Application app;

            const SizeLimit limits[5] = {
                SizeLimit::unbounded(),
                SizeLimit::atMost(60.0, 60.0),
                SizeLimit::atLeast(150.0, 150.0),
                SizeLimit::bounded( Gfx::SizeF(120.0, 120.0),
                                    Gfx::SizeF(200.0, 200.0) ),
                SizeLimit::exactly(300.0, 300.0)
            };

            // 1. Fixed(80, 24) measures (80, 24) under every parent extent
            for(int i = 0; i < 5; ++i)
            {
                ProbeControl c( Gfx::SizeF(100, 50) );
                c.setSizePolicy( SizePolicy::fixed(80.0, 24.0) );
                Gfx::SizeF r = c.measure(limits[i]);
                PT_UNIT_ASSERT_NEAR(r.width(), 80.0);
                PT_UNIT_ASSERT_NEAR(r.height(), 24.0);
            }

            // 2. Preferred (intrinsic 100 x 50): ignores min, caps at max when bounded
            {
                const double expectedW[5] = { 100.0, 60.0, 100.0, 100.0, 100.0 };
                const double expectedH[5] = {  50.0, 50.0,  50.0,  50.0,  50.0 };

                for(int i = 0; i < 5; ++i)
                {
                    ProbeControl c( Gfx::SizeF(100, 50) );
                    c.setSizePolicy( SizePolicy::preferred() );
                    Gfx::SizeF r = c.measure(limits[i]);
                    PT_UNIT_ASSERT_NEAR(r.width(), expectedW[i]);
                    PT_UNIT_ASSERT_NEAR(r.height(), expectedH[i]);
                }

                // Preferred capped when intrinsic > exact cell
                ProbeControl big( Gfx::SizeF(500, 400) );
                big.setSizePolicy( SizePolicy::preferred() );
                Gfx::SizeF r = big.measure( SizeLimit::exactly(300.0, 200.0) );
                PT_UNIT_ASSERT_NEAR(r.width(), 300.0);
                PT_UNIT_ASSERT_NEAR(r.height(), 200.0);
            }

            // 3. Fill (intrinsic 100 x 50): clamps into [min, max] across all 5 extents
            {
                const double expectedW[5] = { 100.0, 60.0, 150.0, 120.0, 300.0 };
                const double expectedH[5] = {  50.0, 50.0, 150.0, 120.0, 300.0 };

                for(int i = 0; i < 5; ++i)
                {
                    ProbeControl c( Gfx::SizeF(100, 50) );
                    c.setSizePolicy( SizePolicy::fill() );
                    Gfx::SizeF r = c.measure(limits[i]);
                    PT_UNIT_ASSERT_NEAR(r.width(), expectedW[i]);
                    PT_UNIT_ASSERT_NEAR(r.height(), expectedH[i]);
                }

                // Fill under atLeast grows beyond floor when content is larger
                ProbeControl tall( Gfx::SizeF(250, 300) );
                Gfx::SizeF r = tall.measure( SizeLimit::atLeast(150.0, 150.0) );
                PT_UNIT_ASSERT_NEAR(r.width(), 250.0);
                PT_UNIT_ASSERT_NEAR(r.height(), 300.0);

                // Fill under atMost does NOT inflate to max
                ProbeControl small( Gfx::SizeF(40, 20) );
                Gfx::SizeF r2 = small.measure( SizeLimit::atMost(500.0, 400.0) );
                PT_UNIT_ASSERT_NEAR(r2.width(), 40.0);
                PT_UNIT_ASSERT_NEAR(r2.height(), 20.0);
            }
        }

        void WidgetLimitsAndTieBreaking()
        {
            Application app;
            ProbeControl c( Gfx::SizeF(100, 50) );

            // No 64000 default maximum limit
            PT_UNIT_ASSERT( ! c.sizeLimit().hasMaximumWidth() );
            PT_UNIT_ASSERT( ! c.sizeLimit().hasMaximumHeight() );
            Gfx::SizeF large = c.sizeLimit().apply( Gfx::SizeF(100000.0, 100000.0) );
            PT_UNIT_ASSERT_NEAR(large.width(), 100000.0);
            PT_UNIT_ASSERT_NEAR(large.height(), 100000.0);

            // setSizeLimit / setMaximumWidth / reset via setSizeLimit
            c.setSizeLimit( SizeLimit::atLeast(40.0, 20.0) );
            c.setMaximumWidth(500.0);
            PT_UNIT_ASSERT( c.sizeLimit().hasMaximumWidth() );
            PT_UNIT_ASSERT( ! c.sizeLimit().hasMaximumHeight() );
            PT_UNIT_ASSERT_NEAR(c.sizeLimit().minimumWidth(), 40.0);
            PT_UNIT_ASSERT_NEAR(c.sizeLimit().minimumHeight(), 20.0);

            // Fill under exactly(800) with maximumWidth(500) -> 500 in both inner & final
            Gfx::SizeF r = c.measure( SizeLimit::exactly(800.0, 300.0) );
            PT_UNIT_ASSERT_NEAR(c.lastInnerLimit().minimumWidth(), 500.0);
            PT_UNIT_ASSERT_NEAR(c.lastInnerLimit().maximumWidth(), 500.0);
            PT_UNIT_ASSERT_NEAR(r.width(), 500.0);
            PT_UNIT_ASSERT_NEAR(r.height(), 300.0);

            c.setSizeLimit( SizeLimit::unbounded() );
            PT_UNIT_ASSERT( ! c.sizeLimit().hasMaximumWidth() );

            // sizeLimit().apply(): offered atLeast(600) bounded by own atMost(500) -> exactly(500)
            c.setMaximumWidth(500.0);
            SizeLimit bl = c.sizeLimit().apply( SizeLimit::atLeast(600.0, 100.0) );
            PT_UNIT_ASSERT( bl.hasExactWidth() );
            PT_UNIT_ASSERT_NEAR(bl.minimumWidth(), 500.0);
            PT_UNIT_ASSERT_NEAR(bl.maximumWidth(), 500.0);

            // min > max tie-breaking (min wins) across all 3 SizePolicy modes
            const SizePolicy policies[3] = {
                SizePolicy::preferred(),
                SizePolicy::fixed(80.0, 24.0),
                SizePolicy::fill()
            };

            for(int i = 0; i < 3; ++i)
            {
                ProbeControl p( Gfx::SizeF(100, 50) );
                p.setSizePolicy(policies[i]);
                p.setSizeLimit( SizeLimit::atMost(100.0, 100.0) );
                p.setMinimumWidth(200.0);
                p.setMinimumHeight(150.0);

                Gfx::SizeF m = p.measure( SizeLimit::exactly(400.0, 400.0) );
                PT_UNIT_ASSERT_NEAR(m.width(), 200.0);
                PT_UNIT_ASSERT_NEAR(m.height(), 150.0);
            }
        }

        void EffectiveInnerLimit()
        {
            Application app;

            // 1. Wrapping control with Fixed(120) width and Preferred height inside exactly(800, 600)
            {
                ProbeControl wrap( Gfx::SizeF(100, 20), 2400.0 );
                SizePolicy pol(SizePolicy::Fixed, SizePolicy::Preferred);
                pol.setWidth(120.0);
                wrap.setSizePolicy(pol);

                Gfx::SizeF r = wrap.measure( SizeLimit::exactly(800.0, 600.0) );
                PT_UNIT_ASSERT_NEAR(wrap.lastInnerLimit().maximumWidth(), 120.0);
                PT_UNIT_ASSERT_NEAR(r.width(), 120.0);
                PT_UNIT_ASSERT_NEAR(r.height(), 20.0); // 2400 / 120
            }

            // 2. Preferred container inside exactly(800, 600) passes atMost(800, 600) to Fill child
            {
                ProbeContainer container;
                container.setSizePolicy( SizePolicy::preferred() );
                ProbeControl fillChild( Gfx::SizeF(90, 40) );
                container.setChild(fillChild);

                Gfx::SizeF r = container.measure( SizeLimit::exactly(800.0, 600.0) );
                PT_UNIT_ASSERT( fillChild.lastInnerLimit().hasMaximumWidth() );
                PT_UNIT_ASSERT_NEAR(fillChild.lastInnerLimit().minimumWidth(), 0.0);
                PT_UNIT_ASSERT_NEAR(fillChild.lastInnerLimit().maximumWidth(), 800.0);
                PT_UNIT_ASSERT_NEAR(r.width(), 90.0);
                PT_UNIT_ASSERT_NEAR(r.height(), 40.0);
            }

            // 3. Control with maximumWidth(200) inside unbounded() receives atMost(200)
            {
                ProbeControl capped( Gfx::SizeF(150, 30) );
                capped.setMaximumWidth(200.0);

                capped.measure( SizeLimit::unbounded() );
                PT_UNIT_ASSERT( capped.lastInnerLimit().hasMaximumWidth() );
                PT_UNIT_ASSERT_NEAR(capped.lastInnerLimit().minimumWidth(), 0.0);
                PT_UNIT_ASSERT_NEAR(capped.lastInnerLimit().maximumWidth(), 200.0);
                PT_UNIT_ASSERT( ! capped.lastInnerLimit().hasMaximumHeight() );
            }
        }

        void ResizeDecoupledFromSizePolicy()
        {
            Application app;
            ProbeControl c( Gfx::SizeF(80, 30) );
            SizePolicy initial = SizePolicy::fill();
            c.setSizePolicy(initial);

            c.measure( SizeLimit::exactly(400.0, 100.0) );
            c.resize( Gfx::SizeF(400.0, 100.0) );
            PT_UNIT_ASSERT( c.sizePolicy() == initial );

            // Narrowing parent shrinks control back down without ratcheting
            Gfx::SizeF narrow = c.measure( SizeLimit::exactly(150.0, 50.0) );
            PT_UNIT_ASSERT_NEAR(narrow.width(), 150.0);
            PT_UNIT_ASSERT_NEAR(narrow.height(), 50.0);

            // layoutSize respects Fixed, Preferred, Fill, and sizeLimit
            ProbeControl fixed( Gfx::SizeF(200, 200) );
            fixed.setSizePolicy( SizePolicy::fixed(80.0, 24.0) );
            fixed.measure( SizeLimit::exactly(300.0, 300.0) );
            Gfx::SizeF fl = fixed.layoutSize( Gfx::SizeF(300.0, 300.0) );
            PT_UNIT_ASSERT_NEAR(fl.width(), 80.0);
            PT_UNIT_ASSERT_NEAR(fl.height(), 24.0);

            ProbeControl pref( Gfx::SizeF(80, 24) );
            pref.setSizePolicy( SizePolicy::preferred() );
            pref.measure( SizeLimit::exactly(300.0, 300.0) );
            Gfx::SizeF pl = pref.layoutSize( Gfx::SizeF(300.0, 300.0) );
            PT_UNIT_ASSERT_NEAR(pl.width(), 80.0);
            PT_UNIT_ASSERT_NEAR(pl.height(), 24.0);
            Gfx::SizeF plTight = pref.layoutSize( Gfx::SizeF(50.0, 15.0) );
            PT_UNIT_ASSERT_NEAR(plTight.width(), 50.0);
            PT_UNIT_ASSERT_NEAR(plTight.height(), 15.0);
        }

        void DpiRescaleInvariance()
        {
            Application app;
            ProbeControl c;
            c.setSizePolicy( SizePolicy::fixed(123.5, 47.25) );
            c.setMargin( Spacing(3.0, 5.0, 7.0, 9.0) );
            c.setPadding( Spacing(1.5, 3.0, 4.5, 6.0) );

            c.applyRescale(1.5);
            c.applyRescale(1.25);
            c.applyRescale(1.0);

            PT_UNIT_ASSERT_NEAR(c.sizePolicy().width(), 123.5);
            PT_UNIT_ASSERT_NEAR(c.sizePolicy().height(), 47.25);

            PT_UNIT_ASSERT_NEAR(c.margin().left(), 3.0);
            PT_UNIT_ASSERT_NEAR(c.margin().top(), 5.0);
            PT_UNIT_ASSERT_NEAR(c.margin().right(), 7.0);
            PT_UNIT_ASSERT_NEAR(c.margin().bottom(), 9.0);

            PT_UNIT_ASSERT_NEAR(c.padding().left(), 1.5);
            PT_UNIT_ASSERT_NEAR(c.padding().top(), 3.0);
            PT_UNIT_ASSERT_NEAR(c.padding().right(), 4.5);
            PT_UNIT_ASSERT_NEAR(c.padding().bottom(), 6.0);
        }

        void MeasureCacheInvalidation()
        {
            Application app;
            ProbeControl c( Gfx::SizeF(80, 30) );

            SizeLimit lim = SizeLimit::exactly(200.0, 100.0);
            c.measure(lim);
            PT_UNIT_ASSERT_EQUALS(c.measureCount(), 1u);

            // Equal limit hits cache
            c.measure(lim);
            PT_UNIT_ASSERT_EQUALS(c.measureCount(), 1u);

            // Changed bounds invalidates cache
            c.measure( SizeLimit::exactly(250.0, 100.0) );
            PT_UNIT_ASSERT_EQUALS(c.measureCount(), 2u);

            // Changing SizePolicy invalidates cache
            c.setSizePolicy( SizePolicy::preferred() );
            c.measure( SizeLimit::exactly(250.0, 100.0) );
            PT_UNIT_ASSERT_EQUALS(c.measureCount(), 3u);

            // Changing Widget::sizeLimit() invalidates cache
            c.setMaximumWidth(200.0);
            c.measure( SizeLimit::exactly(250.0, 100.0) );
            PT_UNIT_ASSERT_EQUALS(c.measureCount(), 4u);

            // relayout() invalidates cache
            c.relayout();
            c.measure( SizeLimit::exactly(250.0, 100.0) );
            PT_UNIT_ASSERT_EQUALS(c.measureCount(), 5u);
        }
};

Unit::RegisterTest<ControlLayoutTest> _registerControlLayoutTest;

} // namespace Forms

} // namespace Pt
