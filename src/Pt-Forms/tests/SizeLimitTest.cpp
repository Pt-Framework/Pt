/* Copyright (C) 2026 Marc Boris Duerner

   SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
*/

#include <Pt/Unit/Assertion.h>
#include <Pt/Unit/TestSuite.h>
#include <Pt/Unit/RegisterTest.h>
#include <Pt/Forms/SizeLimit.h>
#include <Pt/Forms/SizePolicy.h>
#include <cmath>

namespace Pt {

namespace Forms {

class SizeLimitTest : public Unit::TestSuite
{
    public:
        SizeLimitTest()
        : Unit::TestSuite("Pt::Forms::SizeLimitTest")
        {
            Unit::TestSuite::registerMethod("DefaultAndFactories", *this,
                                            &SizeLimitTest::DefaultAndFactories);
            Unit::TestSuite::registerMethod("NegativeClamping", *this,
                                            &SizeLimitTest::NegativeClamping);
            Unit::TestSuite::registerMethod("MinWinsOverMax", *this,
                                            &SizeLimitTest::MinWinsOverMax);
            Unit::TestSuite::registerMethod("WithTransformations", *this,
                                            &SizeLimitTest::WithTransformations);
            Unit::TestSuite::registerMethod("Inset", *this,
                                            &SizeLimitTest::Inset);
            Unit::TestSuite::registerMethod("Apply", *this,
                                            &SizeLimitTest::Apply);
            Unit::TestSuite::registerMethod("Equality", *this,
                                            &SizeLimitTest::Equality);
        }

    protected:
        void DefaultAndFactories()
        {
            SizeLimit def;
            PT_UNIT_ASSERT( ! def.hasMaximumWidth() );
            PT_UNIT_ASSERT( ! def.hasMaximumHeight() );
            PT_UNIT_ASSERT( ! def.hasExactWidth() );
            PT_UNIT_ASSERT( ! def.hasExactHeight() );
            PT_UNIT_ASSERT_NEAR(def.minimumWidth(), 0.0);
            PT_UNIT_ASSERT_NEAR(def.minimumHeight(), 0.0);
            PT_UNIT_ASSERT_NEAR(def.maximumWidth(), 0.0);
            PT_UNIT_ASSERT_NEAR(def.maximumHeight(), 0.0);
            PT_UNIT_ASSERT( std::isfinite(def.maximumWidth()) );
            PT_UNIT_ASSERT( std::isfinite(def.maximumHeight()) );

            SizeLimit am = SizeLimit::atMost(100.0, 200.0);
            PT_UNIT_ASSERT( am.hasMaximumWidth() );
            PT_UNIT_ASSERT( am.hasMaximumHeight() );
            PT_UNIT_ASSERT( ! am.hasExactWidth() );
            PT_UNIT_ASSERT_NEAR(am.minimumWidth(), 0.0);
            PT_UNIT_ASSERT_NEAR(am.maximumWidth(), 100.0);
            PT_UNIT_ASSERT_NEAR(am.maximumHeight(), 200.0);

            SizeLimit al = SizeLimit::atLeast(50.0, 60.0);
            PT_UNIT_ASSERT( ! al.hasMaximumWidth() );
            PT_UNIT_ASSERT( ! al.hasMaximumHeight() );
            PT_UNIT_ASSERT_NEAR(al.minimumWidth(), 50.0);
            PT_UNIT_ASSERT_NEAR(al.minimumHeight(), 60.0);
            PT_UNIT_ASSERT_NEAR(al.maximumWidth(), 0.0);

            SizeLimit bd = SizeLimit::bounded( Gfx::SizeF(20.0, 30.0),
                                               Gfx::SizeF(120.0, 130.0) );
            PT_UNIT_ASSERT( bd.hasMaximumWidth() );
            PT_UNIT_ASSERT( ! bd.hasExactWidth() );
            PT_UNIT_ASSERT_NEAR(bd.minimumWidth(), 20.0);
            PT_UNIT_ASSERT_NEAR(bd.maximumWidth(), 120.0);

            SizeLimit ex = SizeLimit::exactly(80.0, 40.0);
            PT_UNIT_ASSERT( ex.hasMaximumWidth() );
            PT_UNIT_ASSERT( ex.hasMaximumHeight() );
            PT_UNIT_ASSERT( ex.hasExactWidth() );
            PT_UNIT_ASSERT( ex.hasExactHeight() );
            PT_UNIT_ASSERT_NEAR(ex.minimumWidth(), 80.0);
            PT_UNIT_ASSERT_NEAR(ex.maximumWidth(), 80.0);
            PT_UNIT_ASSERT_NEAR(ex.minimumHeight(), 40.0);
            PT_UNIT_ASSERT_NEAR(ex.maximumHeight(), 40.0);
        }

        void NegativeClamping()
        {
            SizeLimit e1 = SizeLimit::atMost(-50.0, -20.0);
            PT_UNIT_ASSERT( e1.hasMaximumWidth() );
            PT_UNIT_ASSERT( e1.hasExactWidth() );
            PT_UNIT_ASSERT_NEAR(e1.minimumWidth(), 0.0);
            PT_UNIT_ASSERT_NEAR(e1.maximumWidth(), 0.0);

            SizeLimit e2 = SizeLimit::atLeast(-10.0, -5.0);
            PT_UNIT_ASSERT( ! e2.hasMaximumWidth() );
            PT_UNIT_ASSERT_NEAR(e2.minimumWidth(), 0.0);

            SizeLimit e3 = SizeLimit::bounded( Gfx::SizeF(30.0, 15.0),
                                               Gfx::SizeF(-5.0, -2.0) );
            PT_UNIT_ASSERT( e3.hasMaximumWidth() );
            PT_UNIT_ASSERT_NEAR(e3.minimumWidth(), 30.0);
            PT_UNIT_ASSERT_NEAR(e3.maximumWidth(), 30.0);

            SizeLimit e4 = SizeLimit::atLeast(25.0, 10.0).withMaximumWidth(-1.0);
            PT_UNIT_ASSERT( e4.hasMaximumWidth() );
            PT_UNIT_ASSERT_NEAR(e4.minimumWidth(), 25.0);
            PT_UNIT_ASSERT_NEAR(e4.maximumWidth(), 25.0);

            SizeLimit e5 = SizeLimit::exactly(-15.0, -8.0);
            PT_UNIT_ASSERT( e5.hasMaximumWidth() );
            PT_UNIT_ASSERT_NEAR(e5.minimumWidth(), 0.0);
            PT_UNIT_ASSERT_NEAR(e5.maximumWidth(), 0.0);
        }

        void MinWinsOverMax()
        {
            SizeLimit e = SizeLimit::bounded( Gfx::SizeF(100.0, 70.0),
                                              Gfx::SizeF(50.0, 30.0) );
            PT_UNIT_ASSERT( e.hasMaximumWidth() );
            PT_UNIT_ASSERT( e.hasExactWidth() );
            PT_UNIT_ASSERT_NEAR(e.minimumWidth(), 100.0);
            PT_UNIT_ASSERT_NEAR(e.maximumWidth(), 100.0);

            SizeLimit e2 = SizeLimit::atMost(80.0, 60.0).withMinimumWidth(120.0);
            PT_UNIT_ASSERT_NEAR(e2.minimumWidth(), 120.0);
            PT_UNIT_ASSERT_NEAR(e2.maximumWidth(), 120.0);

            SizeLimit e3 = SizeLimit::atLeast(90.0, 40.0).withMaximumWidth(40.0);
            PT_UNIT_ASSERT_NEAR(e3.minimumWidth(), 90.0);
            PT_UNIT_ASSERT_NEAR(e3.maximumWidth(), 90.0);
        }

        void WithTransformations()
        {
            SizeLimit base = SizeLimit::bounded( Gfx::SizeF(40.0, 50.0),
                                                 Gfx::SizeF(200.0, 300.0) );

            SizeLimit unbW = base.withUnboundedWidth();
            PT_UNIT_ASSERT( ! unbW.hasMaximumWidth() );
            PT_UNIT_ASSERT_NEAR(unbW.minimumWidth(), 0.0);
            PT_UNIT_ASSERT( unbW.hasMaximumHeight() );
            PT_UNIT_ASSERT_NEAR(unbW.minimumHeight(), 50.0);
            PT_UNIT_ASSERT_NEAR(unbW.maximumHeight(), 300.0);

            SizeLimit unbH = base.withUnboundedHeight();
            PT_UNIT_ASSERT( unbH.hasMaximumWidth() );
            PT_UNIT_ASSERT( ! unbH.hasMaximumHeight() );
            PT_UNIT_ASSERT_NEAR(unbH.minimumHeight(), 0.0);

            SizeLimit mixed = SizeLimit().withExactWidth(180.0)
                                         .withMaximumHeight(240.0);
            PT_UNIT_ASSERT( mixed.hasExactWidth() );
            PT_UNIT_ASSERT_NEAR(mixed.minimumWidth(), 180.0);
            PT_UNIT_ASSERT_NEAR(mixed.maximumWidth(), 180.0);
            PT_UNIT_ASSERT( mixed.hasMaximumHeight() );
            PT_UNIT_ASSERT_NEAR(mixed.minimumHeight(), 0.0);
            PT_UNIT_ASSERT_NEAR(mixed.maximumHeight(), 240.0);

            // Original value remains unmodified
            PT_UNIT_ASSERT_NEAR(base.minimumWidth(), 40.0);
            PT_UNIT_ASSERT_NEAR(base.maximumWidth(), 200.0);
        }

        void Inset()
        {
            SizeLimit bounded = SizeLimit::bounded( Gfx::SizeF(30.0, 10.0),
                                                    Gfx::SizeF(100.0, 20.0) );
            SizeLimit in = bounded.inset( Spacing(20.0, 15.0) ); // lr=40, tb=30
            PT_UNIT_ASSERT( in.hasMaximumWidth() );
            PT_UNIT_ASSERT_NEAR(in.minimumWidth(), 0.0);
            PT_UNIT_ASSERT_NEAR(in.maximumWidth(), 60.0);
            PT_UNIT_ASSERT( in.hasMaximumHeight() );
            PT_UNIT_ASSERT_NEAR(in.minimumHeight(), 0.0);
            PT_UNIT_ASSERT_NEAR(in.maximumHeight(), 0.0);

            SizeLimit unb = SizeLimit::atLeast(50.0, 10.0);
            SizeLimit unbIn = unb.inset(20.0, 30.0);
            PT_UNIT_ASSERT( ! unbIn.hasMaximumWidth() );
            PT_UNIT_ASSERT( ! unbIn.hasMaximumHeight() );
            PT_UNIT_ASSERT_NEAR(unbIn.minimumWidth(), 30.0);
            PT_UNIT_ASSERT_NEAR(unbIn.minimumHeight(), 0.0);

            // Negative inset clamps to 0 instead of expanding bounds
            SizeLimit negIn = bounded.inset(-10.0, -5.0);
            PT_UNIT_ASSERT_NEAR(negIn.minimumWidth(), 30.0);
            PT_UNIT_ASSERT_NEAR(negIn.maximumWidth(), 100.0);
            PT_UNIT_ASSERT_NEAR(negIn.minimumHeight(), 10.0);
            PT_UNIT_ASSERT_NEAR(negIn.maximumHeight(), 20.0);
        }

        void Apply()
        {
            SizeLimit bounded = SizeLimit::bounded( Gfx::SizeF(40.0, 20.0),
                                                    Gfx::SizeF(200.0, 100.0) );
            Gfx::SizeF lo = bounded.apply( Gfx::SizeF(10.0, 5.0) );
            PT_UNIT_ASSERT_NEAR(lo.width(), 40.0);
            PT_UNIT_ASSERT_NEAR(lo.height(), 20.0);

            Gfx::SizeF mid = bounded.apply( Gfx::SizeF(120.0, 60.0) );
            PT_UNIT_ASSERT_NEAR(mid.width(), 120.0);
            PT_UNIT_ASSERT_NEAR(mid.height(), 60.0);

            Gfx::SizeF hi = bounded.apply( Gfx::SizeF(500.0, 300.0) );
            PT_UNIT_ASSERT_NEAR(hi.width(), 200.0);
            PT_UNIT_ASSERT_NEAR(hi.height(), 100.0);

            // Unbounded applies only min
            SizeLimit atLeast = SizeLimit::atLeast(50.0, 30.0);
            Gfx::SizeF big = atLeast.apply( Gfx::SizeF(1000.0, 10.0) );
            PT_UNIT_ASSERT_NEAR(big.width(), 1000.0);
            PT_UNIT_ASSERT_NEAR(big.height(), 30.0);

            // Apply to SizeLimit: own limit wins when intervals do not overlap
            SizeLimit own = SizeLimit::atMost(500.0, 300.0);
            SizeLimit combined = own.apply( SizeLimit::atLeast(600.0, 100.0) );
            PT_UNIT_ASSERT( combined.hasExactWidth() );
            PT_UNIT_ASSERT_NEAR(combined.minimumWidth(), 500.0);
            PT_UNIT_ASSERT_NEAR(combined.maximumWidth(), 500.0);
            PT_UNIT_ASSERT( combined.hasMaximumHeight() );
            PT_UNIT_ASSERT_NEAR(combined.minimumHeight(), 100.0);
            PT_UNIT_ASSERT_NEAR(combined.maximumHeight(), 300.0);
        }

        void Equality()
        {
            SizeLimit unb = SizeLimit::unbounded();
            SizeLimit zero = SizeLimit::atMost(0.0, 0.0);
            PT_UNIT_ASSERT( unb != zero );
            PT_UNIT_ASSERT( SizeLimit::unbounded() == unb );
            PT_UNIT_ASSERT( SizeLimit::exactly(100.0, 50.0) ==
                            SizeLimit::bounded( Gfx::SizeF(100.0, 50.0),
                                                Gfx::SizeF(100.0, 50.0) ) );
        }
};


class SizePolicyTest : public Unit::TestSuite
{
    public:
        SizePolicyTest()
        : Unit::TestSuite("Pt::Forms::SizePolicyTest")
        {
            Unit::TestSuite::registerMethod("DefaultAndFactories", *this,
                                            &SizePolicyTest::DefaultAndFactories);
            Unit::TestSuite::registerMethod("ModePreservesSize", *this,
                                            &SizePolicyTest::ModePreservesSize);
            Unit::TestSuite::registerMethod("NegativeClamping", *this,
                                            &SizePolicyTest::NegativeClamping);
            Unit::TestSuite::registerMethod("EqualityIgnoresUnusedAxes", *this,
                                            &SizePolicyTest::EqualityIgnoresUnusedAxes);
        }

    protected:
        void DefaultAndFactories()
        {
            SizePolicy def;
            PT_UNIT_ASSERT_EQUALS(def.horizontal(), SizePolicy::Fill);
            PT_UNIT_ASSERT_EQUALS(def.vertical(), SizePolicy::Fill);
            PT_UNIT_ASSERT_NEAR(def.width(), 0.0);
            PT_UNIT_ASSERT_NEAR(def.height(), 0.0);

            SizePolicy p = SizePolicy::preferred();
            PT_UNIT_ASSERT_EQUALS(p.horizontal(), SizePolicy::Preferred);
            PT_UNIT_ASSERT_EQUALS(p.vertical(), SizePolicy::Preferred);

            SizePolicy f = SizePolicy::fixed(120.0, 40.0);
            PT_UNIT_ASSERT_EQUALS(f.horizontal(), SizePolicy::Fixed);
            PT_UNIT_ASSERT_EQUALS(f.vertical(), SizePolicy::Fixed);
            PT_UNIT_ASSERT_NEAR(f.width(), 120.0);
            PT_UNIT_ASSERT_NEAR(f.height(), 40.0);
        }

        void ModePreservesSize()
        {
            SizePolicy p = SizePolicy::fixed(150.0, 60.0);
            p.setMode(SizePolicy::Preferred, SizePolicy::Fill);
            PT_UNIT_ASSERT_EQUALS(p.horizontal(), SizePolicy::Preferred);
            PT_UNIT_ASSERT_EQUALS(p.vertical(), SizePolicy::Fill);
            PT_UNIT_ASSERT_NEAR(p.width(), 150.0);
            PT_UNIT_ASSERT_NEAR(p.height(), 60.0);

            p.setHorizontal(SizePolicy::Fixed);
            PT_UNIT_ASSERT_NEAR(p.width(), 150.0);
        }

        void NegativeClamping()
        {
            SizePolicy p = SizePolicy::fixed(-10.0, -20.0);
            PT_UNIT_ASSERT_NEAR(p.width(), 0.0);
            PT_UNIT_ASSERT_NEAR(p.height(), 0.0);

            p.setHorizontal(SizePolicy::Fixed, -5.0);
            p.setVertical(SizePolicy::Fixed, -8.0);
            PT_UNIT_ASSERT_NEAR(p.width(), 0.0);
            PT_UNIT_ASSERT_NEAR(p.height(), 0.0);
        }

        void EqualityIgnoresUnusedAxes()
        {
            SizePolicy a( SizePolicy::Fill, SizePolicy::Fixed, Gfx::SizeF(10.0, 30.0) );
            SizePolicy b( SizePolicy::Fill, SizePolicy::Fixed, Gfx::SizeF(999.0, 30.0) );
            PT_UNIT_ASSERT(a == b);

            SizePolicy c( SizePolicy::Fill, SizePolicy::Fixed, Gfx::SizeF(10.0, 31.0) );
            PT_UNIT_ASSERT(a != c);
        }
};

Unit::RegisterTest<SizeLimitTest> _registerSizeLimitTest;
Unit::RegisterTest<SizePolicyTest> _registerSizePolicyTest;

} // namespace Forms

} // namespace Pt
