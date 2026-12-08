/*
 * Copyright (C) 2026 Marc Boris Duerner
 * SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
 */

#include <Pt/Reflex/AttributeSet.h>
#include <Pt/Reflex/TypeManager.h>
#include <Pt/Reflex/Type.h>
#include <Pt/Unit/Assertion.h>
#include <Pt/Unit/TestSuite.h>
#include <Pt/Unit/RegisterTest.h>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace Pt {

namespace Reflex {

namespace {

struct Range
{
    int minimum;
    int maximum;
};


class Sample
{
    public:
        int read()
        { return _value; }

        int multiply(int factor)
        { return _value * factor; }

        int value() const
        { return _value; }

        void setValue(int value)
        { _value = value; }

    private:
        int _value = 7;
};


int readSample(Sample& sample)
{
    return sample.read();
}


void setSample(Sample& sample, int value)
{
    sample.setValue(value);
}


Pt::Any genericSample(Sample& sample, Argument& factor)
{
    return sample.multiply(Pt::any_cast<int>(factor.toAny()));
}


int increment(int value)
{
    return value + 1;
}


int constant()
{
    return 42;
}


struct ValueState
{
    int alive = 0;
    bool fail = false;
};


class CountedValue
{
    public:
        explicit CountedValue(ValueState& state)
        : _state(&state)
        {
            ++_state->alive;
        }

        CountedValue(const CountedValue& other)
        : _state(other._state)
        {
            if(_state->fail)
                throw std::runtime_error("copy failed");

            ++_state->alive;
        }

        ~CountedValue()
        {
            --_state->alive;
        }

    private:
        ValueState* _state;
};


template <typename T>
auto acceptsValue(int) -> decltype(std::declval<AttributeSet&>().add(
    "value", std::declval<T>()), std::true_type());

template <typename T>
std::false_type acceptsValue(...);

static_assert( ! decltype(acceptsValue<int*>(0))::value, "pointer values must be rejected");
static_assert( ! decltype(acceptsValue<const char*>(0))::value, "use owned strings");
static_assert( ! decltype(acceptsValue<const char (&)[5]>(0))::value,
              "string literals must not create borrowed values");
static_assert(std::is_same<decltype(std::declval<AttributeSet&>().find<int>("value")),
                           const int*>::value, "attribute lookup must be read-only");

} // namespace


class AttributeSetTest : public Pt::Unit::TestSuite
{
    public:
        AttributeSetTest()
        : Pt::Unit::TestSuite("Pt::Reflex::AttributeSetTest")
        {
            registerMethod("Empty", *this, &AttributeSetTest::Empty);
            registerMethod("Add", *this, &AttributeSetTest::Add);
            registerMethod("Duplicate", *this, &AttributeSetTest::Duplicate);
            registerMethod("Find", *this, &AttributeSetTest::Find);
            registerMethod("References", *this, &AttributeSetTest::References);
            registerMethod("Iterate", *this, &AttributeSetTest::Iterate);
            registerMethod("Copy", *this, &AttributeSetTest::Copy);
            registerMethod("CopyFailure", *this, &AttributeSetTest::CopyFailure);
            registerMethod("Remove", *this, &AttributeSetTest::Remove);
            registerMethod("RemoveFailure", *this, &AttributeSetTest::RemoveFailure);
            registerMethod("Lifetime", *this, &AttributeSetTest::Lifetime);
            registerMethod("Descriptors", *this, &AttributeSetTest::Descriptors);
            registerMethod("RegisterMethods", *this, &AttributeSetTest::RegisterMethods);
            registerMethod("RegisterProperties", *this, &AttributeSetTest::RegisterProperties);
            registerMethod("RegisterFunctions", *this, &AttributeSetTest::RegisterFunctions);
            registerMethod("Inherit", *this, &AttributeSetTest::Inherit);
        }

        void Empty()
        {
            AttributeSet attributes;
            PT_UNIT_ASSERT( attributes.empty() );
            PT_UNIT_ASSERT(attributes.size() == 0);
            PT_UNIT_ASSERT(attributes.begin() == attributes.end());
            PT_UNIT_ASSERT(attributes.find("missing") == nullptr);
            PT_UNIT_ASSERT( ! attributes.contains("missing") );
            PT_UNIT_ASSERT( ! attributes.remove("missing") );
        }

        void Add()
        {
            AttributeSet attributes;
            {
                Range range = {0, 100};
                PT_UNIT_ASSERT( attributes.add("allowed", range) );
                range.maximum = 1;
            }

            PT_UNIT_ASSERT( attributes.add("recommended", Range{20, 80}) );
            PT_UNIT_ASSERT( attributes.add("label", std::string("Volume")) );
            PT_UNIT_ASSERT(attributes.size() == 3);
            PT_UNIT_ASSERT(attributes.find<Range>("allowed")->maximum == 100);
            PT_UNIT_ASSERT(attributes.find<Range>("recommended")->minimum == 20);
            PT_UNIT_ASSERT(*attributes.find<std::string>("label") == "Volume");
        }

        void Duplicate()
        {
            AttributeSet attributes;
            PT_UNIT_ASSERT( attributes.add("value", 42) );
            PT_UNIT_ASSERT( ! attributes.add("value", 99) );
            PT_UNIT_ASSERT( ! attributes.add("value", std::string("different")) );
            PT_UNIT_ASSERT(attributes.size() == 1);
            PT_UNIT_ASSERT(*attributes.find<int>("value") == 42);
            PT_UNIT_ASSERT( attributes.add("Value", 1) );

            ValueState state;
            CountedValue value(state);
            Pt::Any owned(value);
            state.fail = true;
            PT_UNIT_ASSERT( ! attributes.add("value", value) );
            PT_UNIT_ASSERT( ! attributes.add("value", owned) );
        }

        void Find()
        {
            AttributeSet attributes;
            attributes.add("value", 42);
            attributes.add("marker", Pt::Any());
            PT_UNIT_ASSERT(attributes.find<int>("missing") == nullptr);
            PT_UNIT_ASSERT(attributes.find<double>("value") == nullptr);
            PT_UNIT_ASSERT(attributes.find<int>("marker") == nullptr);
            PT_UNIT_ASSERT( attributes.contains("marker") );
            PT_UNIT_ASSERT( attributes.find("marker")->empty() );
            PT_UNIT_ASSERT(attributes.find("value")->type() == typeid(int));
        }

        void References()
        {
            AttributeSet attributes;
            int value = 42;
            Pt::Any reference(&value);
            bool rejected = false;
            try
            {
                attributes.add("reference", reference);
            }
            catch(const std::invalid_argument&)
            {
                rejected = true;
            }

            PT_UNIT_ASSERT(rejected);
            PT_UNIT_ASSERT( attributes.empty() );
            attributes.add("value", 42);
            PT_UNIT_ASSERT( ! attributes.add("value", reference) );
        }

        void Iterate()
        {
            AttributeSet attributes;
            attributes.add("second", 2);
            attributes.add("first", 1);
            const AttributeSet& view = attributes;
            AttributeSet::ConstIterator entry = view.begin();
            PT_UNIT_ASSERT(entry->name() == "second");
            PT_UNIT_ASSERT(Pt::any_cast<int>(entry->value()) == 2);
            ++entry;
            PT_UNIT_ASSERT(entry->name() == "first");
            ++entry;
            PT_UNIT_ASSERT(entry == view.end());
        }

        void Copy()
        {
            AttributeSet original;
            original.add("range", Range{0, 100});
            AttributeSet copy(original);
            AttributeSet assigned;
            assigned.add("old", 1);
            assigned = original;
            PT_UNIT_ASSERT( ! assigned.contains("old") );
            PT_UNIT_ASSERT(copy.find<Range>("range") != original.find<Range>("range"));
            original.clear();
            PT_UNIT_ASSERT(copy.find<Range>("range")->maximum == 100);
            PT_UNIT_ASSERT(assigned.find<Range>("range")->maximum == 100);
            assigned = assigned;
            PT_UNIT_ASSERT( assigned.contains("range") );
        }

        void CopyFailure()
        {
            ValueState state;
            {
                AttributeSet source;
                source.add("counted", CountedValue(state));
                AttributeSet destination;
                destination.add("original", 42);
                state.fail = true;
                bool rejected = false;
                try
                {
                    destination = source;
                }
                catch(const std::runtime_error&)
                {
                    rejected = true;
                }

                PT_UNIT_ASSERT(rejected);
                PT_UNIT_ASSERT(destination.size() == 1);
                PT_UNIT_ASSERT(*destination.find<int>("original") == 42);
                PT_UNIT_ASSERT(source.size() == 1);
                PT_UNIT_ASSERT(state.alive == 1);
                rejected = false;
                try
                {
                    destination.add("counted", *source.find<CountedValue>("counted"));
                }
                catch(const std::runtime_error&)
                {
                    rejected = true;
                }

                PT_UNIT_ASSERT(rejected);
                PT_UNIT_ASSERT(destination.size() == 1);
            }
            PT_UNIT_ASSERT(state.alive == 0);
        }

        void Remove()
        {
            AttributeSet attributes;
            attributes.add("first", 1);
            attributes.add("second", 2);
            attributes.add("third", 3);
            PT_UNIT_ASSERT( attributes.remove("second") );
            PT_UNIT_ASSERT( ! attributes.remove("second") );
            PT_UNIT_ASSERT(attributes.size() == 2);
            AttributeSet::ConstIterator entry = attributes.begin();
            PT_UNIT_ASSERT(entry->name() == "first");
            ++entry;
            PT_UNIT_ASSERT(entry->name() == "third");
            attributes.clear();
            PT_UNIT_ASSERT( attributes.empty() );
        }

        void Lifetime()
        {
            ValueState state;
            {
                AttributeSet attributes;
                attributes.add("first", CountedValue(state));
                attributes.add("second", CountedValue(state));
                PT_UNIT_ASSERT(state.alive == 2);
                AttributeSet copy(attributes);
                PT_UNIT_ASSERT(state.alive == 4);
                attributes.remove("first");
                PT_UNIT_ASSERT(state.alive == 3);
                attributes.clear();
                PT_UNIT_ASSERT(state.alive == 2);
            }
            PT_UNIT_ASSERT(state.alive == 0);
        }

        void RemoveFailure()
        {
            ValueState state;
            AttributeSet attributes;
            attributes.add("counted", CountedValue(state));
            attributes.add("marker", Pt::Any());
            state.fail = true;
            bool rejected = false;
            try
            {
                attributes.remove("marker");
            }
            catch(const std::runtime_error&)
            {
                rejected = true;
            }

            PT_UNIT_ASSERT(rejected);
            PT_UNIT_ASSERT(attributes.size() == 2);
            PT_UNIT_ASSERT( attributes.contains("marker") );
            PT_UNIT_ASSERT( attributes.contains("counted") );
            PT_UNIT_ASSERT(state.alive == 1);
            state.fail = false;
            PT_UNIT_ASSERT( attributes.remove("marker") );
            PT_UNIT_ASSERT(attributes.size() == 1);
        }

        void Descriptors()
        {
            BasicType<int> integer("int");
            BasicType<Sample> type("Sample");
            TypeManager manager;
            manager.registerType(integer);
            MethodInfo* method = type.registerMethod(manager, "read", &Sample::read);
            PropertyInfo* property = type.registerProperty(manager, "value",
                                                           &Sample::value, &Sample::setValue);
            FunctionInfo* function = manager.registerFunction("increment", &increment);
            PT_UNIT_ASSERT(method != nullptr);
            PT_UNIT_ASSERT(property != nullptr);
            PT_UNIT_ASSERT(function != nullptr);
            type.attributes().add("label", std::string("type"));
            method->attributes().add("label", std::string("method"));
            property->attributes().add("label", std::string("property"));
            function->attributes().add("label", std::string("function"));

            const Type& typeView = type;
            const MethodInfo& methodView = *method;
            const PropertyInfo& propertyView = *property;
            const FunctionInfo& functionView = *function;
            PT_UNIT_ASSERT(*typeView.attributes().find<std::string>("label") == "type");
            PT_UNIT_ASSERT(*methodView.attributes().find<std::string>("label") == "method");
            PT_UNIT_ASSERT(*propertyView.attributes().find<std::string>("label") == "property");
            PT_UNIT_ASSERT(*functionView.attributes().find<std::string>("label") == "function");
        }

        void RegisterMethods()
        {
            BasicType<int> integer("int");
            BasicType<Sample> type("Sample");
            TypeManager manager;
            manager.registerType(integer);
            MethodInfo* noArgs = type.registerMethod(manager, "read", &Sample::read);
            MethodInfo* withArgs = type.registerMethod(manager, "read", &Sample::multiply);
            MethodInfo* proxy = type.registerMethod(manager, "proxy", &readSample);
            MethodInfo* generic = type.registerMethod("generic", &genericSample, integer, integer);
            PT_UNIT_ASSERT(noArgs != nullptr);
            PT_UNIT_ASSERT(withArgs != nullptr);
            PT_UNIT_ASSERT(proxy != nullptr);
            PT_UNIT_ASSERT(generic != nullptr);
            noArgs->attributes().add("arity", 0);
            withArgs->attributes().add("arity", 1);
            Type* parameters[] = {&integer};
            PT_UNIT_ASSERT(type.methods().find("read", nullptr, 0) == noArgs);
            PT_UNIT_ASSERT(type.methods().find("read", parameters, 1) == withArgs);
            PT_UNIT_ASSERT(type.methods().find("proxy", nullptr, 0) == proxy);
            PT_UNIT_ASSERT(type.methods().find("generic", parameters, 1) == generic);
            PT_UNIT_ASSERT(*noArgs->attributes().find<int>("arity") == 0);
            PT_UNIT_ASSERT(*withArgs->attributes().find<int>("arity") == 1);

            Sample sample;
            Argument factor(Pt::Any(3), integer);
            ArgumentList args(&factor, 1);
            PT_UNIT_ASSERT(Pt::any_cast<int>(noArgs->call(&sample, ArgumentList())) == 7);
            PT_UNIT_ASSERT(Pt::any_cast<int>(withArgs->call(&sample, args)) == 21);
            PT_UNIT_ASSERT(Pt::any_cast<int>(proxy->call(&sample, ArgumentList())) == 7);
            PT_UNIT_ASSERT(Pt::any_cast<int>(generic->call(&sample, args)) == 21);
        }

        void RegisterProperties()
        {
            BasicType<int> integer("int");
            BasicType<Sample> type("Sample");
            TypeManager manager;
            manager.registerType(integer);
            PropertyInfo* member = type.registerProperty(manager, "member",
                                                         &Sample::value, &Sample::setValue);
            PropertyInfo* proxy = type.registerProperty(manager, "proxy", &readSample, &setSample);
            PT_UNIT_ASSERT(member != nullptr);
            PT_UNIT_ASSERT(proxy != nullptr);
            member->attributes().add("range", Range{0, 100});
            proxy->attributes().add("range", Range{20, 80});
            PT_UNIT_ASSERT(type.property("member") == member);
            PT_UNIT_ASSERT(type.property("proxy") == proxy);
            PT_UNIT_ASSERT(type.registerProperty(manager, "member",
                                                &Sample::value, &Sample::setValue) == nullptr);
            PT_UNIT_ASSERT(type.registerProperty(manager, "proxy",
                                                &readSample, &setSample) == nullptr);
            PT_UNIT_ASSERT(type.property("member") == member);
            PT_UNIT_ASSERT(member->attributes().find<Range>("range")->maximum == 100);
            PT_UNIT_ASSERT(proxy->attributes().find<Range>("range")->minimum == 20);
            Sample sample;
            PT_UNIT_ASSERT(Pt::any_cast<int>(member->get(&sample)) == 7);
            PT_UNIT_ASSERT(Pt::any_cast<int>(proxy->get(&sample)) == 7);
        }

        void RegisterFunctions()
        {
            BasicType<int> integer("int");
            TypeManager manager;
            manager.registerType(integer);
            FunctionInfo* noArgs = manager.registerFunction("function", &constant);
            FunctionInfo* withArgs = manager.registerFunction("function", &increment);
            PT_UNIT_ASSERT(noArgs != nullptr);
            PT_UNIT_ASSERT(withArgs != nullptr);
            noArgs->attributes().add("arity", 0);
            withArgs->attributes().add("arity", 1);
            Type* parameters[] = {&integer};
            PT_UNIT_ASSERT(manager.function("function", nullptr, 0) == noArgs);
            PT_UNIT_ASSERT(manager.function("function", parameters, 1) == withArgs);
            PT_UNIT_ASSERT(manager.registerFunction("function", &constant) == nullptr);
            PT_UNIT_ASSERT(manager.registerFunction("function", &increment) == nullptr);
            PT_UNIT_ASSERT(*noArgs->attributes().find<int>("arity") == 0);
            PT_UNIT_ASSERT(*withArgs->attributes().find<int>("arity") == 1);
            Argument argument(Pt::Any(3), integer);
            ArgumentList args(&argument, 1);
            PT_UNIT_ASSERT(Pt::any_cast<int>(noArgs->call(ArgumentList())) == 42);
            PT_UNIT_ASSERT(Pt::any_cast<int>(withArgs->call(args)) == 4);
        }

        void Inherit()
        {
            BasicType<int> integer("int");
            BasicType<Sample> base("Base");
            BasicType<Sample> derived("Derived");
            TypeManager manager;
            manager.registerType(integer);
            base.attributes().add("baseOnly", true);
            MethodInfo* baseMethod = base.registerMethod(manager, "read", &Sample::read);
            PropertyInfo* baseProperty = base.registerProperty(manager, "value",
                                                               &Sample::value, &Sample::setValue);
            baseMethod->attributes().add("baseOnly", true);
            baseProperty->attributes().add("baseOnly", true);
            derived.inherit(manager, base);
            PT_UNIT_ASSERT( derived.attributes().empty() );
            MethodInfo* inherited = derived.methods().find("read", nullptr, 0);
            PT_UNIT_ASSERT(inherited == baseMethod);
            PT_UNIT_ASSERT(derived.property("value") == baseProperty);
            inherited->attributes().add("shared", true);
            derived.property("value")->attributes().add("shared", true);
            PT_UNIT_ASSERT( baseMethod->attributes().contains("shared") );
            PT_UNIT_ASSERT( baseProperty->attributes().contains("shared") );

            MethodInfo* replacement = derived.registerMethod(manager, "read", &readSample);
            PT_UNIT_ASSERT(replacement != baseMethod);
            PT_UNIT_ASSERT( replacement->attributes().empty() );
            replacement->attributes().add("derivedOnly", true);
            PT_UNIT_ASSERT( ! baseMethod->attributes().contains("derivedOnly") );
            PT_UNIT_ASSERT( baseMethod->attributes().contains("baseOnly") );
        }
};

static Pt::Unit::RegisterTest<AttributeSetTest> registerAttributeSetTest;

} // namespace Reflex

} // namespace Pt