/*
  Copyright (C) 2004-2010 by Marc Boris Duerner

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
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
  Lesser General Public License for more details.

  You should have received a copy of the GNU Lesser General Public
  License along with this library; if not, write to the:
  Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
  Boston, MA 02110-1301 USA
*/

#ifndef PT_REFLEX_TYPEMANAGER_H
#define PT_REFLEX_TYPEMANAGER_H

#include <Pt/Reflex/Api.h>
#include <map>
#include <vector>
#include <string>
#include <typeinfo>

namespace Pt {

namespace Reflex {

class Type;
class Argument;
class ArgumentList;
class GenericType;
class FunctionInfo;
class TypeSpecifier;

class PT_REFLEX_API FunctionTable
{
    typedef std::vector<Pt::Reflex::FunctionInfo*> Container;

    public:
        class Iterator
        {
            public:
                Iterator()
                : _current(0)
                { }

                Iterator(const Iterator& other)
                : _current(other._current)
                {}

                explicit Iterator(Pt::Reflex::FunctionInfo** pos)
                : _current(pos)
                { }

                Iterator& operator=(const Iterator& other)
                {
                    _current = other._current;
                    return *this;
                }

                Iterator& operator++()
                {
                    _current++;
                    return *this;
                }

                Pt::Reflex::FunctionInfo& operator*()
                { return **_current; }

                Pt::Reflex::FunctionInfo* operator->()
                { return *_current; }

                bool operator!=(const Iterator& other) const
                { return _current != other._current; }

                bool operator==(const Iterator& other) const
                { return _current == other._current; }

            private:
                Pt::Reflex::FunctionInfo** _current;
        };

        class ConstIterator
        {
            public:
                ConstIterator()
                : _current(0)
                { }

                ConstIterator(const ConstIterator& other)
                : _current(other._current)
                {}

                explicit ConstIterator(const Pt::Reflex::FunctionInfo* const* pos)
                : _current(pos)
                { }

                ConstIterator& operator=(const ConstIterator& other)
                {
                    _current = other._current;
                    return *this;
                }

                ConstIterator& operator++()
                {
                    _current++;
                    return *this;
                }

                const Pt::Reflex::FunctionInfo& operator*()
                { return **_current; }

                const Pt::Reflex::FunctionInfo* operator->()
                { return *_current; }

                bool operator!=(const ConstIterator& other) const
                { return _current != other._current; }

                bool operator==(const ConstIterator& other) const
                { return _current == other._current; }

            private:
                const Pt::Reflex::FunctionInfo* const* _current;
        };

        FunctionTable();

        ~FunctionTable();

        Iterator begin();

        Iterator end();

        ConstIterator begin() const;

        ConstIterator end() const;

        std::size_t size() const;

        Pt::Reflex::FunctionInfo* find(const std::string& name);

        Pt::Reflex::FunctionInfo* find(const std::string& name, const Pt::Reflex::ArgumentList& args);

        Pt::Reflex::FunctionInfo* find(const std::string& name, Pt::Reflex::Type** args, std::size_t nargs);

        bool insert(Pt::Reflex::FunctionInfo* fi);

        bool remove(Pt::Reflex::FunctionInfo* fi);

    private:
        std::vector< Pt::Reflex::FunctionInfo* > _entries;
};


class PT_REFLEX_API TypeTable
{
    typedef std::vector<Pt::Reflex::Type*> Container;

    public:
        class Iterator
        {
            public:
                Iterator()
                : _current(0)
                { }

                Iterator(const Iterator& other)
                : _current(other._current)
                {}

                explicit Iterator(Pt::Reflex::Type** pos)
                : _current(pos)
                { }

                Iterator& operator=(const Iterator& other)
                {
                    _current = other._current;
                    return *this;
                }

                Iterator& operator++()
                {
                    _current++;
                    return *this;
                }

                Pt::Reflex::Type& operator*()
                { return **_current; }

                Pt::Reflex::Type* operator->()
                { return *_current; }

                bool operator!=(const Iterator& other) const
                { return _current != other._current; }

                bool operator==(const Iterator& other) const
                { return _current == other._current; }

            private:
                Pt::Reflex::Type** _current;
        };

        class ConstIterator
        {
            public:
                ConstIterator()
                : _current(0)
                { }

                ConstIterator(const ConstIterator& other)
                : _current(other._current)
                {}

                explicit ConstIterator(const Pt::Reflex::Type* const* pos)
                : _current(pos)
                { }

                ConstIterator& operator=(const ConstIterator& other)
                {
                    _current = other._current;
                    return *this;
                }

                ConstIterator& operator++()
                {
                    _current++;
                    return *this;
                }

                const Pt::Reflex::Type& operator*()
                { return **_current; }

                const Pt::Reflex::Type* operator->()
                { return *_current; }

                bool operator!=(const ConstIterator& other) const
                { return _current != other._current; }

                bool operator==(const ConstIterator& other) const
                { return _current == other._current; }

            private:
                const Pt::Reflex::Type* const* _current;
        };

        TypeTable();

        ~TypeTable();

        Iterator begin();

        Iterator end();

        ConstIterator begin() const;

        ConstIterator end() const;

        std::size_t size() const;

        Pt::Reflex::Type* find(const std::type_info& ti);

        Pt::Reflex::Type* find(const std::string& name);

        bool insert(Pt::Reflex::Type* fi);

        bool remove(Pt::Reflex::Type* fi);

    private:
        std::vector< Pt::Reflex::Type* > _entries;
};


class PT_REFLEX_API TypeManager
{
    typedef std::map<std::string, GenericType*> GenericsMap;

    public:
        TypeManager();

        TypeManager(TypeManager& parent);

        TypeManager(const TypeManager&) = delete;

        TypeManager& operator=(const TypeManager&) = delete;

        virtual ~TypeManager();

        virtual void* alloc(std::size_t bytes)
        {
            return ::operator new(bytes);
        }

        virtual void dealloc(void* p, std::size_t bytes)
        {
            return ::operator delete(p);
        }

        /** @brief Returns the parent manager, or null if this is a root manager.
        */
        TypeManager* parent()
        { return _parent; }

        /** @brief Returns the parent manager, or null if this is a root manager.
        */
        const TypeManager* parent() const
        { return _parent; }

        Type* getType(const std::type_info& ti);

        Type* getType(const std::string& typeName);

        Type* getType(const TypeSpecifier& typeSpec);

        GenericType* getGeneric(const std::string& baseName);

        bool registerType(Type& type);

        void registerType(Type& type, GenericType& gen, Type& t1);

        /** @brief Detaches @a type without deleting it.

            The caller becomes responsible for a type with refs() == 0.
        */
        bool unregisterType(Type& type);

        /** @brief Detaches @a type and deletes it if the manager owns it (refs() == 0).
        */
        bool removeType(Type& type);

        void registerType(GenericType& type);

        bool registerFunction(Pt::Reflex::FunctionInfo* fi);

        /** @brief Detaches @a fi without deleting it.

            The caller becomes responsible for a function with refs() == 0.
        */
        bool unregisterFunction(Pt::Reflex::FunctionInfo* fi);

        /** @brief Detaches @a fi and deletes it if the manager owns it (refs() == 0).
        */
        bool removeFunction(Pt::Reflex::FunctionInfo* fi);

        Pt::Reflex::FunctionInfo* function(const std::string& name);

        Pt::Reflex::FunctionInfo* function(const std::string& name, const Pt::Reflex::ArgumentList& args);

        Pt::Reflex::FunctionInfo* function(const std::string& name, Pt::Reflex::Type** args, std::size_t nargs);

        /** @brief Registers a function and returns its non-owning descriptor.

            Returns null if its signature is already registered. Removing or
            destroying the declaration can invalidate the returned pointer.
        */
        template <typename R, typename... As>
        FunctionInfo* registerFunction(const char* name, R (*func)(As...));

        TypeTable& types()
        { return _ttab; }

        const TypeTable& types() const
        { return _ttab; }

        FunctionTable& functions()
        { return _functions; }

        const FunctionTable& functions() const
        { return _functions; }

    private:
        TypeManager* _parent;
        GenericsMap _gtypes;
        TypeTable _ttab;
        FunctionTable _functions;
};

} // namespace

} // namespace

#include <Pt/Reflex/Function.h>

namespace Pt {

namespace Reflex {

template <typename R, typename... As>
inline FunctionInfo* TypeManager::registerFunction(const char* name, R (*func)(As...))
{
    Function<R, As...>* fi = new Function<R, As...>(*this, name, func);
    if( ! TypeManager::registerFunction(fi) )
    {
        delete fi;
        return nullptr;
    }

    return fi;
}

}

}

#endif
