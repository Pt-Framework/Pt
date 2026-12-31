/*
 * Copyright (C) 2026 Marc Boris Duerner
 * SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
 */

#ifndef PT_REFLEX_ATTRIBUTESET_H
#define PT_REFLEX_ATTRIBUTESET_H

#include <Pt/Reflex/Api.h>
#include <Pt/Any.h>
#include <string>
#include <vector>

namespace Pt {

namespace Reflex {

/** @brief Named metadata values owned by a reflection descriptor.

    An %AttributeSet associates case-sensitive names with copies of arbitrary
    copyable C++ values. Names identify attributes independently of their value
    types, so several attributes may hold values of the same type. Attribute
    types do not need registration with a %TypeManager.

    @code{.cpp}
    Pt::Reflex::AttributeSet attributes;
    attributes.add("minimum", 0);
    attributes.add("maximum", 100);
    const int* maximum = attributes.find<int>("maximum");
    @endcode

    Adding an existing name leaves its value unchanged. An empty %Pt::Any can
    serve as a named marker. Typed lookup returns null for an absent name, an
    empty value, or a different stored type; it performs no conversions.

    Values are copied using their normal C++ copy semantics. Pointer arguments
    are not accepted, and reference-holding %Pt::Any values are rejected. A
    value's own pointers and references are not deep-copied. Copying a set
    copies its values independently of the original set.

    Iteration follows insertion order and exposes only const entries. Treat
    returned pointers and iterators as invalid after any mutation, assignment,
    or destruction of their set. Concurrent reads require that no thread
    modifies the set; mutation is not synchronized.

    @ingroup Pt-Reflex-Attributes
*/
class PT_REFLEX_API AttributeSet
{
    public:
        /** @brief A named attribute value.
        */
        class Entry
        {
            public:
                /** @brief Creates an entry with copies of @a name and @a value.
                */
                Entry(const std::string& name, const Pt::Any& value)
                : _name(name)
                , _value(value)
                { }

                /** @brief Returns the attribute name.
                */
                const std::string& name() const
                { return _name; }

                /** @brief Sets the attribute name.
                */
                void setName(const std::string& name)
                { _name = name; }

                /** @brief Returns the stored value.
                */
                const Pt::Any& value() const
                { return _value; }

                /** @brief Sets a copy of @a value.
                */
                void setValue(const Pt::Any& value)
                {
                    if(&value != &_value)
                        _value = value;
                }

            private:
                std::string _name;
                Pt::Any _value;
        };

        /** @brief Read-only iterator in insertion order.
        */
        typedef std::vector<Entry>::const_iterator ConstIterator;

        /** @brief Creates an empty set without allocating storage.
        */
        AttributeSet();

        /** @brief Copies the names and values from @a other.
        */
        AttributeSet(const AttributeSet& other);

        /** @brief Destroys the stored names and values.
        */
        ~AttributeSet();

        /** @brief Replaces the set with a copy of @a other.

            The set is unchanged if copying throws.
        */
        AttributeSet& operator=(const AttributeSet& other);

        /** @brief Adds a copy of @a value under @a name.

            Returns false without copying @a value if @a name already exists.
            The set is unchanged if insertion throws.

            @throw %std::invalid_argument if a new @a value holds a reference.
        */
        bool add(const std::string& name, const Pt::Any& value);

        /** @brief Adds a copyable C++ value under @a name.

            Returns false without copying @a value if @a name already exists.
            Use %std::string for text instead of a character pointer.
        */
        template <typename T>
        bool add(const std::string& name, const T& value)
        {
            if( contains(name) )
                return false;

            return add(name, Pt::Any(value));
        }

        /** @brief Rejects pointer values that would store borrowed references.
        */
        template <typename T>
        bool add(const std::string& name, T* value) = delete;

        /** @brief Returns the value named @a name, or null if absent.
        */
        const Pt::Any* find(const std::string& name) const;

        /** @brief Returns the value of type @a T named @a name, or null.

            An empty value or a different stored type also returns null.
        */
        template <typename T>
        const T* find(const std::string& name) const
        {
            try
            {
                const Pt::Any* value = find(name);
                if( ! value || value->empty() )
                    return nullptr;

                return Pt::any_cast<const T*>(*value);
            }
            catch(const std::bad_cast&)
            {
                return nullptr;
            }
        }

        /** @brief Returns whether @a name exists, including an empty marker.
        */
        bool contains(const std::string& name) const;

        /** @brief Removes @a name and returns whether it existed.

            The remaining insertion order is preserved. The set is unchanged
            if copying a remaining value throws.
        */
        bool remove(const std::string& name);

        /** @brief Removes all attributes.
        */
        void clear();

        /** @brief Returns the number of attributes.
        */
        std::size_t size() const;

        /** @brief Returns whether the set has no attributes.
        */
        bool empty() const;

        /** @brief Returns an iterator to the first attribute.
        */
        ConstIterator begin() const;

        /** @brief Returns the end iterator.
        */
        ConstIterator end() const;

    private:
        std::vector<Entry> _entries;
};

} // namespace Reflex

} // namespace Pt

#endif