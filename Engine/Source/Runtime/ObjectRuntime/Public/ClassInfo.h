#pragma once

#include "Object.h"

#include <cstddef>
#include <type_traits>

namespace JetEngine::ObjectRuntime {

// What a class *is*: its name, its base, its size, and optionally how to build
// one. Shared by every instance of that class and owned by the process -- every
// ClassInfo is a function-local static, so it outlives every table and every
// registry.
//
// **Identity is by address.** Two ClassInfo values name the same class if and
// only if they are the same object, which is why StaticClass() returns a
// reference rather than a value and why IsA/Cast compare pointers rather than
// names. A name is a lookup key for construction by name and a diagnostic
// label; it carries no identity.
//
// `create` being null is a normal state, not an error: a class that is not
// constructible from configuration simply has no factory, and asking for one by
// name is rejected exactly as an unknown name is.
//
// There is deliberately **no per-field information here** -- no property table,
// no field registration, no offsets, no serialization. That absence is the line
// between class-level identity, which this module builds, and property
// reflection, which ADR-0011 rejects outright. A class that loads from
// configuration parses it in a hand-written function.
struct ClassInfo final {
    const char* name = nullptr;
    const ClassInfo* parent = nullptr; // null at the root, which is Object
    std::size_t size = 0;              // sizeof the class, for diagnostics only
    Object* (*create)() = nullptr;     // null when the class is not constructible by name
};

// The four declared members and nothing else. A future attempt to hang
// per-field reflection data off this type becomes a deliberate, failing change
// rather than a silent one.
static_assert(sizeof(ClassInfo) == 3 * sizeof(void*) + sizeof(std::size_t),
              "ClassInfo carries exactly a name, a parent, a size, and a factory.");

// True when `info` is `target` or descends from it. Walks the parent chain
// comparing addresses; the chain terminates at Object, whose parent is null,
// and a cycle is impossible because each link is fixed at compile time by the
// declaration macro's second argument.
[[nodiscard]] inline bool ClassDescendsFrom(const ClassInfo* info,
                                            const ClassInfo& target) noexcept {
    for (; info != nullptr; info = info->parent) {
        if (info == &target) {
            return true;
        }
    }
    return false;
}

// Installs class-level identity in a class body. Place it as the first line of
// the body: it opens a public access section and leaves the class in one, so
// whatever follows is public unless the class says otherwise.
//
// `ParentClass` fixes the parent link at compile time, which is what makes the
// chain acyclic by construction and `Super` correct without a second source of
// truth.
#define JET_OBJECT_BODY(ThisClass, ParentClass)                                                    \
public:                                                                                            \
    using Super = ParentClass;                                                                     \
    using JetDeclaredClass = ThisClass;                                                            \
    static const ::JetEngine::ObjectRuntime::ClassInfo& StaticClass() noexcept;                    \
    [[nodiscard]] const ::JetEngine::ObjectRuntime::ClassInfo& GetClass()                          \
        const noexcept override {                                                                  \
        return StaticClass();                                                                      \
    }                                                                                              \
                                                                                                   \
public:

// Defines what JET_OBJECT_BODY declared, in exactly one translation unit. The
// class is constructible by name: its factory default-constructs one instance.
#define JET_OBJECT_IMPL(ThisClass, ParentClass)                                                    \
    const ::JetEngine::ObjectRuntime::ClassInfo& ThisClass::StaticClass() noexcept {               \
        static_assert(std::is_base_of<ParentClass, ThisClass>::value,                              \
                      #ThisClass " must derive from " #ParentClass ".");                           \
        static const ::JetEngine::ObjectRuntime::ClassInfo info{                                   \
            #ThisClass, &ParentClass::StaticClass(), sizeof(ThisClass),                            \
            +[]() -> ::JetEngine::ObjectRuntime::Object* { return new ThisClass(); }};             \
        return info;                                                                               \
    }

// The same, for a class that is deliberately not constructible from
// configuration -- one whose construction needs arguments, or whose lifetime
// belongs to some other owner. Its factory is null, so asking for it by name is
// rejected the same way an unknown name is. One declaration-site marker and one
// definition-site marker per class either way (FR-018).
#define JET_OBJECT_IMPL_NO_FACTORY(ThisClass, ParentClass)                                         \
    const ::JetEngine::ObjectRuntime::ClassInfo& ThisClass::StaticClass() noexcept {               \
        static_assert(std::is_base_of<ParentClass, ThisClass>::value,                              \
                      #ThisClass " must derive from " #ParentClass ".");                           \
        static const ::JetEngine::ObjectRuntime::ClassInfo info{                                   \
            #ThisClass, &ParentClass::StaticClass(), sizeof(ThisClass), nullptr};                  \
        return info;                                                                               \
    }

// Is this object a T, or anything derived from a T? Object is complete here --
// this header includes Object.h -- which is what a two-phase-lookup compiler
// requires for the member access below.
template <typename T> [[nodiscard]] bool IsA(const Object& object) noexcept {
    static_assert(std::is_base_of<Object, T>::value, "IsA<T> requires T to derive from Object.");
    return ClassDescendsFrom(&object.GetClass(), T::StaticClass());
}

// Null when the conversion does not hold -- never a non-null pointer to a
// wrongly-typed object, and never an exception. A null input is null output.
template <typename T> [[nodiscard]] T* Cast(Object* object) noexcept {
    static_assert(std::is_base_of<Object, T>::value, "Cast<T> requires T to derive from Object.");
    if (object == nullptr) {
        return nullptr;
    }
    return IsA<T>(*object) ? static_cast<T*>(object) : nullptr;
}

template <typename T> [[nodiscard]] const T* Cast(const Object* object) noexcept {
    static_assert(std::is_base_of<Object, T>::value, "Cast<T> requires T to derive from Object.");
    if (object == nullptr) {
        return nullptr;
    }
    return IsA<T>(*object) ? static_cast<const T*>(object) : nullptr;
}

} // namespace JetEngine::ObjectRuntime
