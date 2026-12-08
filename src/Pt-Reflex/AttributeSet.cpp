/*
 * Copyright (C) 2026 Marc Boris Duerner
 * SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
 */

#include <Pt/Reflex/AttributeSet.h>
#include <stdexcept>

namespace Pt {

namespace Reflex {

AttributeSet::AttributeSet()
{
}


AttributeSet::AttributeSet(const AttributeSet& other)
: _entries(other._entries)
{
}


AttributeSet::~AttributeSet()
{
}


AttributeSet& AttributeSet::operator=(const AttributeSet& other)
{
    if(this != &other)
    {
        AttributeSet copy(other);
        _entries.swap(copy._entries);
    }

    return *this;
}


bool AttributeSet::add(const std::string& name, const Pt::Any& value)
{
    if( contains(name) )
        return false;

    if( value.isRef() )
        throw std::invalid_argument("attribute values must not hold references");

    _entries.push_back(Entry(name, value));
    return true;
}


const Pt::Any* AttributeSet::find(const std::string& name) const
{
    for(ConstIterator entry = begin(); entry != end(); ++entry)
    {
        if(entry->name() == name)
            return &entry->value();
    }

    return nullptr;
}


bool AttributeSet::contains(const std::string& name) const
{
    return find(name) != nullptr;
}


bool AttributeSet::remove(const std::string& name)
{
    if( ! contains(name) )
        return false;

    std::vector<Entry> entries;
    entries.reserve(_entries.size() - 1);
    for(ConstIterator entry = begin(); entry != end(); ++entry)
    {
        if(entry->name() != name)
            entries.push_back(*entry);
    }

    _entries.swap(entries);
    return true;
}


void AttributeSet::clear()
{
    _entries.clear();
}


std::size_t AttributeSet::size() const
{
    return _entries.size();
}


bool AttributeSet::empty() const
{
    return _entries.empty();
}


AttributeSet::ConstIterator AttributeSet::begin() const
{
    return _entries.begin();
}


AttributeSet::ConstIterator AttributeSet::end() const
{
    return _entries.end();
}

} // namespace Reflex

} // namespace Pt