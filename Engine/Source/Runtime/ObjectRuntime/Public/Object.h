#pragma once
// @je-contract: Docs/Architecture/Contracts/object-runtime.md | @je-adr: 0011, 0012, 0013

#include "ObjectId.h"

namespace JetEngine::ObjectRuntime {

// Declared, not included: a reference return needs no complete type, and
// keeping the edge one-way lets ClassInfo.h include *this* header. The type
// questions IsA<T> and Cast<T> live there and need Object complete at the
// point they are defined -- a forward declaration compiles under MSVC, which
// defers the lookup, and is correctly rejected by clang.
struct ClassInfo;
class ObjectTable;
enum class ObjectAdmissionMode { Owned, External };

// The common base of everything in this tier. An object exists only inside an
// ObjectTable: either the table owns it (Create<T>) or the table names and
// types an instance someone else owns (Register). There is no supported way to
// produce one no table knows about.
//
// Non-copyable and non-movable, because an object's identity names a table slot
// that holds *this* instance: copying would produce a second instance answering
// to one identity, and moving would leave the slot pointing at a hollow one.
// References between objects are ObjectId values resolved on use, never
// pointers, and never a strong or weak pointer type -- with explicit ownership
// that distinction has nothing to express.
//
// **An object must not use its own identity inside its constructor.** The table
// stamps the identity after construction returns, so Id() yields the invalid
// identity there and becomes valid the moment creation returns (research R10).
//
// Destruction runs the virtual destructor at a safe point. A destructor may
// request the destruction of other objects; those requests are serviced in the
// same flush.
class Object {
public:
    virtual ~Object() = default;

    Object(const Object&) = delete;
    Object& operator=(const Object&) = delete;
    Object(Object&&) = delete;
    Object& operator=(Object&&) = delete;

    // The identity the table assigned. Invalid until creation returns, and
    // invalid again from the moment a registered instance is unregistered.
    [[nodiscard]] ObjectId Id() const noexcept {
        return id_;
    }

    // The root of every parent chain: null parent, null factory.
    static const ClassInfo& StaticClass() noexcept;
    [[nodiscard]] virtual const ClassInfo& GetClass() const noexcept {
        return StaticClass();
    }

protected:
    Object() = default;
    // Native admission only; no author lifecycle or allocation. Candidate is
    // unpublished and Id() is invalid. Legacy objects accept both modes.
    virtual bool AcceptAdmission(ObjectAdmissionMode, ObjectId) const noexcept {
        return true;
    }
    // Called after request bookkeeping is reserved, before pending publication.
    // Override must not allocate or dispatch user callbacks.
    virtual bool AcceptDestroyRequest() noexcept {
        return true;
    }

private:
    // The table is the only thing permitted to stamp an identity: it is the
    // only party that knows which slot this instance occupies.
    friend class ObjectTable;

    ObjectId id_{};
    const ObjectTable* owner_ = nullptr;
};

} // namespace JetEngine::ObjectRuntime
