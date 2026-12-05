#pragma once
// @je-contract: Docs/Architecture/Contracts/object-runtime.md | @je-adr: 0011, 0012, 0013

#include "ClassInfo.h"

#include <cstddef>
#include <string_view>
#include <vector>

namespace JetEngine::ObjectRuntime {

// The name-to-class map that lets configuration name a type and get an
// instance. An ordinary object, owned by the engine session beside the table.
//
// **Population is explicit.** Nothing self-registers through a static
// initializer: that would be hidden global state, its initialisation order
// across translation units would be undefined, and two tests could not then
// hold independent registries. The declaration macros install class identity
// and the factory; they register nothing anywhere (research R6).
//
// A ClassInfo outlives every registry by construction -- each one is a
// function-local static owned by the process -- so storing a pointer here
// carries no lifetime question.
//
// Not thread-safe, and with no thread affinity of its own. The engine drives it
// from the frame thread.
class ClassRegistry final {
public:
    ClassRegistry() = default;

    ClassRegistry(const ClassRegistry&) = delete;
    ClassRegistry& operator=(const ClassRegistry&) = delete;
    ClassRegistry(ClassRegistry&&) = delete;
    ClassRegistry& operator=(ClassRegistry&&) = delete;

    // Registering two *different* classes under one name is a rejection, not a
    // silent replacement: a duplicate name would mean two classes answering to
    // it, and which one a configuration string reached would depend on
    // registration order. Registering the same class again under its own name
    // is a no-op that reports success, so a caller may register
    // unconditionally without tracking whether it already has.
    //
    // A class with no name is rejected: it could never be found.
    bool Register(const ClassInfo& info);

    // Null for a name that was never registered, which the table turns into the
    // invalid identity.
    [[nodiscard]] const ClassInfo* Find(std::string_view name) const noexcept;

    [[nodiscard]] std::size_t Count() const noexcept {
        return entries_.size();
    }

private:
    // Linear: a registry holds the handful of classes a project names in
    // configuration, and insertion order is worth keeping for diagnostics.
    std::vector<const ClassInfo*> entries_;
};

} // namespace JetEngine::ObjectRuntime
