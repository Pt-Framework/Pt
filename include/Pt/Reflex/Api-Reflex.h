/*
 * Copyright (C) 2026 Marc Boris Duerner
 * SPDX-License-Identifier: LGPL-2.1-or-later WITH mif-exception
 */

#ifndef PT_REFLEX_API_REFLEX_H
#define PT_REFLEX_API_REFLEX_H

/** @defgroup Pt-Reflex Reflection

    @brief C++ type descriptions, reflective invocation, and named metadata.

    Reflection describes C++ declarations as objects that a program can
    examine and use at run time. A %Type describes a named type and provides
    constructor, method, and property tables. %ConstructorInfo creates an
    object in caller-provided storage, %MethodInfo invokes an operation on an
    existing object, and %PropertyInfo reads or writes an object's value through
    registered accessors. %FunctionInfo describes a free function rather than
    a member of a particular type.

    A %TypeManager is the catalog used to resolve names and C++ type identities.
    Register the types used in argument lists and return values before defining
    methods or functions that refer to them. %BasicType supplies the size and
    object lifetime operations for a copyable C++ type. A derived type descriptor
    can override %Type::define() to register its constructors, methods, and
    properties; registering an ordinary type does not itself call %define().
    %GenericType supplies descriptors for parameterized type specializations.

    An %Argument pairs a %Pt::Any value with its reflected %Type. Reflective
    calls use an %ArgumentList so that signature lookup and invocation have
    both the values and their type descriptions. Wrappers for C++ member
    functions, free functions, and accessor proxies adapt these descriptions
    to existing C++ code without requiring changes to the reflected classes.

    Types, methods, properties, and free functions also carry named attributes.
    These values describe declarations rather than individual object instances.
    Their names and value types are chosen by the metadata producer and
    consumer; reflection neither interprets the values nor automatically
    applies validation, serialization, or user-interface policies.
*/

/** @defgroup Pt-Reflex-Attributes Declaration Attributes

    @ingroup Pt-Reflex
*/

#endif