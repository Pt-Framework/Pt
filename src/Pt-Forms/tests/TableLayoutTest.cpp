/* Copyright (C) 2026 Marc Boris Duerner

 This library is free software; you can redistribute it and/or
 modify it under the terms of the GNU Lesser General Public
 License as published by the Free Software Foundation; either
 version 2.1 of the License, or (at your option) any later version.

 As a special exception, you may use this file as part of a free
 software library without restriction. Specifically, if other files
 instantiate templates or use macros or inline functions from this
 file, or you compile this file and link it with other files to
 produce an executable, this file does not by itself cause the
 resulting executable to be covered by the GNU General Public
 License. This exception does not however invalidate any other
 reasons why the executable file might be covered by the GNU Library
 General Public License.

 This library is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 Lesser General Public License for more details.

 You should have received a copy of the GNU Lesser General Public
 License along with this library; if not, write to the Free Software
 Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston,
 MA 02110-1301 USA
*/

#include <Pt/Unit/Assertion.h>
#include <Pt/Unit/TestSuite.h>
#include <Pt/Unit/RegisterTest.h>
#include <Pt/Forms/Application.h>
#include <Pt/Forms/FlowLayout.h>
#include <Pt/Forms/TableLayout.h>
#include <cmath>

namespace Pt {

namespace Forms {

class StubControl : public Control
{
    public:
        explicit StubControl(const Gfx::SizeF& size, double wrapArea = 0)
        : _size(size)
        , _wrapArea(wrapArea)
        , _measureCount(0)
        {
            onShow(true);
        }

        std::size_t measureCount() const
        { return _measureCount; }

        const SizeLimit& lastLimit() const
        { return _lastLimit; }

        const Gfx::SizeF& lastResize() const
        { return _lastResize; }

        void setShown(bool shown)
        { onShow(shown); }

    protected:
        virtual Gfx::SizeF onMeasure(const SizeLimit& limit)
        {
            ++_measureCount;
            _lastLimit = limit;

            if( _wrapArea > 0 && limit.hasMaximumWidth() && limit.maximumWidth() > 0 )
            {
                return Gfx::SizeF( _size.width(),
                                   _wrapArea / limit.maximumWidth() );
            }

            return _size;
        }

        virtual void onRequestResize(const Gfx::SizeF& s)
        {
            _lastResize = s;
            Control::onRequestResize(s);
        }

    private:
        Gfx::SizeF  _size;
        double      _wrapArea;
        std::size_t _measureCount;
        SizeLimit   _lastLimit;
        Gfx::SizeF  _lastResize;
};


class TestTable : public TableLayout
{
    public:
        void layoutRect(const Gfx::RectF& rect)
        { onLayout(rect); }
};


class TestFlow : public FlowLayout
{
    public:
        TestFlow()
        { onShow(true); }
};


class TableLayoutTest : public Unit::TestSuite
{
    public:
        TableLayoutTest()
        : Unit::TestSuite("Pt::Forms::TableLayoutTest")
        {
            Unit::TestSuite::registerMethod("MultiRowPreferred", *this,
                                            &TableLayoutTest::MultiRowPreferred);
            Unit::TestSuite::registerMethod("VerticalFill", *this,
                                            &TableLayoutTest::VerticalFill);
            Unit::TestSuite::registerMethod("NestedFill", *this,
                                            &TableLayoutTest::NestedFill);
            Unit::TestSuite::registerMethod("Wrap", *this,
                                            &TableLayoutTest::Wrap);
            Unit::TestSuite::registerMethod("HiddenCell", *this,
                                            &TableLayoutTest::HiddenCell);
            Unit::TestSuite::registerMethod("TwoFillRows", *this,
                                            &TableLayoutTest::TwoFillRows);
            Unit::TestSuite::registerMethod("LeftoverClamp", *this,
                                            &TableLayoutTest::LeftoverClamp);
            Unit::TestSuite::registerMethod("RemoveItem", *this,
                                            &TableLayoutTest::RemoveItem);
            Unit::TestSuite::registerMethod("UnboundedFill", *this,
                                            &TableLayoutTest::UnboundedFill);
            Unit::TestSuite::registerMethod("AtMostFill", *this,
                                            &TableLayoutTest::AtMostFill);
            Unit::TestSuite::registerMethod("AtLeastFill", *this,
                                            &TableLayoutTest::AtLeastFill);
            Unit::TestSuite::registerMethod("BoundedFill", *this,
                                            &TableLayoutTest::BoundedFill);
            Unit::TestSuite::registerMethod("ChildPolicyInFillTrack", *this,
                                            &TableLayoutTest::ChildPolicyInFillTrack);
        }

    protected:
        void MultiRowPreferred()
        {
            Application app;
            TestTable table;
            StubControl top( Gfx::SizeF(80, 10) );
            StubControl bottom( Gfx::SizeF(50, 10) );

            table.addItem(top, 0, 0);
            table.addItem(bottom, 1, 0);

            table.measure( SizeLimit::atMost(1000, 1000) );

            PT_UNIT_ASSERT_NEAR(table.preferredSize().width(), 80.0);
            PT_UNIT_ASSERT_NEAR(table.preferredSize().height(), 20.0);
        }

        void VerticalFill()
        {
            Application app;
            TestTable table;
            StubControl preferred( Gfx::SizeF(20, 40) );
            StubControl fill( Gfx::SizeF(20, 10) );

            table.setRow(0, TableLayout::Preferred);
            table.setRow(1, TableLayout::Fill);
            table.addItem(preferred, 0, 0);
            table.addItem(fill, 1, 0);

            table.measure( SizeLimit::exactly(200, 200) );

            PT_UNIT_ASSERT_NEAR(fill.preferredSize().height(), 160.0);
            PT_UNIT_ASSERT_NEAR(table.preferredSize().height(), 200.0);
        }

        void NestedFill()
        {
            Application app;
            TestTable table;
            StubControl preferred( Gfx::SizeF(20, 40) );
            TestFlow flow;
            StubControl inner( Gfx::SizeF(10, 10) );

            flow.addItem(inner);

            table.setRow(0, TableLayout::Preferred);
            table.setRow(1, TableLayout::Fill);
            table.setColumn(0, TableLayout::Fill);
            table.addItem(preferred, 0, 0);
            table.addItem(flow, 1, 0);

            table.measure( SizeLimit::exactly(200, 200) );

            PT_UNIT_ASSERT_NEAR(inner.lastLimit().maximumHeight(), 160.0);
            PT_UNIT_ASSERT(inner.lastLimit().maximumHeight() < 200.0);
        }

        void Wrap()
        {
            Application app;
            TestTable table;
            StubControl wrap(Gfx::SizeF(10, 10), 700);

            table.setColumn(0, TableLayout::Fixed, 30);
            table.setColumn(1, TableLayout::Fill);
            table.setRow(0, TableLayout::Preferred);
            table.addItem(wrap, 0, 1);

            table.measure( SizeLimit().withExactWidth(100)
                                      .withMaximumHeight(1000) );

            PT_UNIT_ASSERT_NEAR(wrap.lastLimit().maximumWidth(), 70.0);
            PT_UNIT_ASSERT_NEAR(table.preferredSize().height(), 10.0);
            PT_UNIT_ASSERT_NEAR(table.preferredSize().width(), 100.0);
        }

        void HiddenCell()
        {
            Application app;
            TestTable table;
            StubControl hidden( Gfx::SizeF(20, 80) );
            StubControl visible( Gfx::SizeF(20, 10) );

            table.addItem(hidden, 0, 0);
            table.addItem(visible, 1, 0);
            hidden.setShown(false);

            table.measure( SizeLimit::atMost(1000, 1000) );

            PT_UNIT_ASSERT_NEAR(table.preferredSize().height(), 10.0);
        }

        void TwoFillRows()
        {
            Application app;
            TestTable table;
            StubControl top( Gfx::SizeF(10, 10) );
            StubControl bottom( Gfx::SizeF(10, 10) );

            table.setRow(0, TableLayout::Fill);
            table.setRow(1, TableLayout::Fill);
            table.addItem(top, 0, 0);
            table.addItem(bottom, 1, 0);

            table.measure( SizeLimit::exactly(100, 101) );

            const double topH = top.preferredSize().height();
            const double bottomH = bottom.preferredSize().height();
            PT_UNIT_ASSERT_NEAR(topH + bottomH, 101.0);
            PT_UNIT_ASSERT(std::abs(topH - bottomH) <= 1.0);
        }

        void LeftoverClamp()
        {
            Application app;
            TestTable table;
            StubControl preferred( Gfx::SizeF(50, 80) );
            StubControl fill( Gfx::SizeF(50, 10) );

            table.setRow(0, TableLayout::Preferred);
            table.setRow(1, TableLayout::Fill);
            table.addItem(preferred, 0, 0);
            table.addItem(fill, 1, 0);

            table.measure( SizeLimit::exactly(40, 40) );
            table.layoutRect( Gfx::RectF(40, 40) );

            PT_UNIT_ASSERT(fill.lastResize().width() >= 0);
            PT_UNIT_ASSERT(fill.lastResize().height() >= 0);
        }

        void RemoveItem()
        {
            Application app;
            TestTable table;
            StubControl item( Gfx::SizeF(50, 50) );

            table.addItem(item, 0, 0);
            table.removeItem(item);
            PT_UNIT_ASSERT_NOTHROW( table.removeItem(item) );

            SizeLimit limit = SizeLimit::atMost(200, 200);
            table.measure(limit);
            PT_UNIT_ASSERT_NEAR(table.preferredSize().width(), 0.0);
            PT_UNIT_ASSERT_NEAR(table.preferredSize().height(), 0.0);

            table.addItem(item, 0, 0);
            table.measure(limit);
            PT_UNIT_ASSERT_NEAR(table.preferredSize().width(), 50.0);
            PT_UNIT_ASSERT_NEAR(table.preferredSize().height(), 50.0);
        }

        void UnboundedFill()
        {
            Application app;
            TestTable table;
            StubControl label( Gfx::SizeF(60, 24) );
            StubControl editor( Gfx::SizeF(120, 30) );

            table.setColumn(0, TableLayout::Preferred);
            table.setColumn(1, TableLayout::Fill);
            table.setRow(0, TableLayout::Fill);
            table.addItem(label, 0, 0);
            table.addItem(editor, 0, 1);

            table.measure( SizeLimit::unbounded() );

            PT_UNIT_ASSERT_NEAR(table.preferredSize().width(), 180.0);
            PT_UNIT_ASSERT_NEAR(table.preferredSize().height(), 30.0);
        }

        void AtMostFill()
        {
            Application app;
            TestTable table;
            StubControl label( Gfx::SizeF(60, 24) );
            StubControl editor( Gfx::SizeF(120, 30) );

            table.setColumn(0, TableLayout::Preferred);
            table.setColumn(1, TableLayout::Fill);
            table.setRow(0, TableLayout::Fill);
            table.addItem(label, 0, 0);
            table.addItem(editor, 0, 1);

            table.measure( SizeLimit::atMost(500, 400) );

            PT_UNIT_ASSERT_NEAR(table.preferredSize().width(), 180.0);
            PT_UNIT_ASSERT_NEAR(table.preferredSize().height(), 30.0);
        }

        void AtLeastFill()
        {
            Application app;
            TestTable table;
            StubControl label( Gfx::SizeF(60, 24) );
            StubControl editor( Gfx::SizeF(100, 30) );

            table.setColumn(0, TableLayout::Preferred);
            table.setColumn(1, TableLayout::Fill);
            table.setRow(0, TableLayout::Fill);
            table.addItem(label, 0, 0);
            table.addItem(editor, 0, 1);

            // Short content expands Fill tracks to satisfy floor
            table.measure( SizeLimit::atLeast(300, 200) );
            PT_UNIT_ASSERT_NEAR(table.preferredSize().width(), 300.0);
            PT_UNIT_ASSERT_NEAR(table.preferredSize().height(), 200.0);
            PT_UNIT_ASSERT_NEAR(editor.preferredSize().width(), 240.0);
            PT_UNIT_ASSERT_NEAR(editor.preferredSize().height(), 200.0);

            // Content exceeding floor grows without clipping
            StubControl big( Gfx::SizeF(400, 300) );
            table.removeItem(editor);
            table.addItem(big, 0, 1);
            table.measure( SizeLimit::atLeast(300, 200) );
            PT_UNIT_ASSERT_NEAR(table.preferredSize().width(), 460.0);
            PT_UNIT_ASSERT_NEAR(table.preferredSize().height(), 300.0);
        }

        void BoundedFill()
        {
            Application app;
            TestTable table;
            StubControl item( Gfx::SizeF(100, 40) );

            table.setColumn(0, TableLayout::Fill);
            table.setRow(0, TableLayout::Fill);
            table.addItem(item, 0, 0);

            // Below min -> expands to min
            table.measure( SizeLimit::bounded( Gfx::SizeF(200, 100), Gfx::SizeF(400, 300) ) );
            PT_UNIT_ASSERT_NEAR(table.preferredSize().width(), 200.0);
            PT_UNIT_ASSERT_NEAR(table.preferredSize().height(), 100.0);

            // Above max -> capped at max
            StubControl huge( Gfx::SizeF(600, 500) );
            table.removeItem(item);
            table.addItem(huge, 0, 0);
            table.measure( SizeLimit::bounded( Gfx::SizeF(200, 100), Gfx::SizeF(400, 300) ) );
            PT_UNIT_ASSERT_NEAR(table.preferredSize().width(), 400.0);
            PT_UNIT_ASSERT_NEAR(table.preferredSize().height(), 300.0);
        }

        void ChildPolicyInFillTrack()
        {
            Application app;
            TestTable table;
            StubControl fixedChild( Gfx::SizeF(200, 200) );
            fixedChild.setSizePolicy( SizePolicy::fixed(80, 24) );

            StubControl prefChild( Gfx::SizeF(60, 20) );
            prefChild.setSizePolicy( SizePolicy::preferred() );

            table.setColumn(0, TableLayout::Fill);
            table.setColumn(1, TableLayout::Fill);
            table.setRow(0, TableLayout::Fill);
            table.addItem(fixedChild, 0, 0);
            table.addItem(prefChild, 0, 1);

            table.measure( SizeLimit::exactly(400, 100) );
            table.layoutRect( Gfx::RectF(400, 100) );

            PT_UNIT_ASSERT_NEAR(fixedChild.lastResize().width(), 80.0);
            PT_UNIT_ASSERT_NEAR(fixedChild.lastResize().height(), 24.0);
            PT_UNIT_ASSERT_NEAR(prefChild.lastResize().width(), 60.0);
            PT_UNIT_ASSERT_NEAR(prefChild.lastResize().height(), 20.0);
        }
};

Unit::RegisterTest<TableLayoutTest> _registerTableLayoutTest;

} // namespace Forms

} // namespace Pt
