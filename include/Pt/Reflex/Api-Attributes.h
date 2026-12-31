/*
 * Copyright (C) 2026 Marc Boris Duerner
 * SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
 */

#ifndef PT_REFLEX_API_ATTRIBUTES_H
#define PT_REFLEX_API_ATTRIBUTES_H

/** @addtogroup Pt-Reflex-Attributes

    @brief Attach named values to reflected types and declarations.

    A reflected declaration has its own %AttributeSet. %Type, %MethodInfo,
    %PropertyInfo, and %FunctionInfo expose that set through %attributes().
    Attribute names identify metadata independently of the stored C++ value
    types. Two attributes can therefore hold the same value type while
    describing different aspects of a declaration. Names are case-sensitive
    and unique within one set, not globally across a %TypeManager.

    @code{.cpp}
    struct Range
    {
        int minimum;
        int maximum;
    };

    void describeVolume(Pt::Reflex::PropertyInfo& property)
    {
        property.attributes().add("allowed", Range{0, 100});
        property.attributes().add("recommended", Range{20, 80});
    }

    const Range* recommendedRange(const Pt::Reflex::PropertyInfo& property)
    {
        return property.attributes().find<Range>("recommended");
    }
    @endcode

    An application agrees on attribute names and value types with its metadata
    consumers. In this example, a consumer can distinguish the allowed range
    from a recommended range even though both use %Range. A missing name or a
    different stored type makes typed lookup return null. %contains() and
    untyped %find() distinguish absence from a named empty %Pt::Any marker.
    Attribute values do not need registration as reflected types, and storing
    an attribute does not make its fields dynamically inspectable.

    @par Registration and Ownership

    @code{.cpp}
    Pt::Reflex::PropertyInfo* property = type.registerProperty(
        manager, "volume", &Device::volume, &Device::setVolume);
    if(property)
    {
        property->attributes().add("allowed", Range{0, 100});
    }
    @endcode

    The convenience overloads of %Type::registerMethod(),
    %Type::registerProperty(), and %TypeManager::registerFunction() return the
    descriptor they registered. This identifies the exact overload for
    annotation without a second signature lookup. Duplicate properties and
    functions return null; registering a matching method replaces the existing
    method according to the method table's existing rules. Returned descriptor
    pointers are non-owning and can become invalid when declarations are
    replaced, removed, or destroyed.

    Each set owns copies of its values. Passing pointers is not supported, and
    a %Pt::Any that holds a borrowed reference is rejected. Copying an attribute
    follows the value type's normal copy semantics, including the semantics of
    any pointers or references inside that value. Adding an existing name
    returns false without replacing its value. Complete metadata registration
    before publishing descriptors for concurrent read-only access.

    @par Inherited Declarations

    A type's attributes are local to that %Type; lookup does not search its
    base type. %Type::inherit() can share method and property descriptors
    between base and derived types. Those shared declarations expose the same
    attribute set, so changing one also changes the metadata seen through the
    other type. Replacing a method creates a distinct descriptor with an empty
    attribute set. No automatic attribute copying, merging, or derived-type
    overlay is performed.
*/

#endif