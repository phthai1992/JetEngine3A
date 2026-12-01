#pragma once

#include "ClassInfo.h"
#include "Object.h"
#include "ObjectId.h"
#include "ObjectTable.h"

namespace JetEngine::ObjectRuntime::Tests {

// A counted object: every instance increments a caller-supplied tally on
// construction and decrements it on destruction, and records the order in which
// destructors ran. That is what lets a test prove an object was destroyed
// exactly once, at the moment the contract says, and in the order teardown
// promises -- none of which is observable from the identity alone.
class CountedObject : public Object {
    JET_OBJECT_BODY(CountedObject, Object)

public:
    // Shared tally, borrowed for the object's whole life. The owner of the
    // tally must outlive the table that owns the objects.
    struct Tally final {
        int live = 0;
        int constructed = 0;
        int destroyed = 0;
        // Labels of the objects destroyed, in destruction order.
        int destructionOrder[32] = {};
        int destructionOrderCount = 0;
    };

    CountedObject() = default;

    ~CountedObject() override {
        if (tally_ == nullptr) {
            return;
        }
        --tally_->live;
        ++tally_->destroyed;
        if (tally_->destructionOrderCount <
            static_cast<int>(sizeof(tally_->destructionOrder) / sizeof(int))) {
            tally_->destructionOrder[tally_->destructionOrderCount++] = label_;
        }
    }

    void Attach(Tally& tally, int label) noexcept {
        tally_ = &tally;
        label_ = label;
        ++tally_->live;
        ++tally_->constructed;
    }

    [[nodiscard]] int Label() const noexcept {
        return label_;
    }

protected:
    Tally* tally_ = nullptr;
    int label_ = 0;
};

// Destroys another object from its own destructor. This is what makes the
// re-entrancy rule observable: a request appended while the flush is walking
// must be serviced by that same flush, not deferred to the next one, because
// an owner's dependents must not outlive it by a frame.
class DestroyerObject final : public CountedObject {
    JET_OBJECT_BODY(DestroyerObject, CountedObject)

public:
    DestroyerObject() = default;

    ~DestroyerObject() override {
        if (table_ != nullptr && target_.IsValid()) {
            (void)table_->Destroy(target_);
        }
    }

    // Borrowed for this object's whole life; the table outlives it by
    // construction, since the table is what destroys it.
    void AimAt(ObjectTable& table, ObjectId target) noexcept {
        table_ = &table;
        target_ = target;
    }

private:
    ObjectTable* table_ = nullptr;
    ObjectId target_{};
};

// Creates another object from its own destructor, optionally several levels
// deep. Creation from a destructor is a documented, supported use -- ReleaseSlot
// clears the slot *before* running the destructor precisely so that the dying
// object's own slot may be handed to something that destructor creates -- and
// teardown is where it matters, because an object that appears while the table
// is tearing down has no later moment in which anything could release it.
class SpawnerObject final : public CountedObject {
    JET_OBJECT_BODY(SpawnerObject, CountedObject)

public:
    SpawnerObject() = default;

    ~SpawnerObject() override {
        if (table_ == nullptr || tally_ == nullptr || depth_ <= 0) {
            return;
        }
        const ObjectId spawnedId = table_->Create<SpawnerObject>();
        auto* spawned = Cast<SpawnerObject>(table_->Resolve(spawnedId));
        if (spawned == nullptr) {
            return;
        }
        spawned->Attach(*tally_, label_ + 1);
        spawned->SpawnFrom(*table_, depth_ - 1);
    }

    // Borrowed for this object's whole life; the table outlives it by
    // construction, since the table is what destroys it.
    void SpawnFrom(ObjectTable& table, int depth) noexcept {
        table_ = &table;
        depth_ = depth;
    }

private:
    ObjectTable* table_ = nullptr;
    int depth_ = 0;
};

// A three-level hierarchy plus an unrelated branch, for the type questions.
// Deliberately behaviour-free: what is under test is class identity, not what
// these do.
class BaseThing : public Object {
    JET_OBJECT_BODY(BaseThing, Object)
public:
    BaseThing() = default;
};

class MiddleThing : public BaseThing {
    JET_OBJECT_BODY(MiddleThing, BaseThing)
public:
    MiddleThing() = default;
};

class LeafThing final : public MiddleThing {
    JET_OBJECT_BODY(LeafThing, MiddleThing)
public:
    LeafThing() = default;
};

// A sibling branch: derives from the same root, shares no ancestor with
// MiddleThing or LeafThing below Object.
class OtherBranchThing final : public BaseThing {
    JET_OBJECT_BODY(OtherBranchThing, BaseThing)
public:
    OtherBranchThing() = default;
};

// Deliberately not constructible from configuration: its factory is null, so
// asking for it by name is rejected exactly as an unknown name is. World will
// be such a class when ADR-0011 stage 3 arrives.
class UnconstructibleThing final : public BaseThing {
    JET_OBJECT_BODY(UnconstructibleThing, BaseThing)
public:
    UnconstructibleThing() = default;
};

} // namespace JetEngine::ObjectRuntime::Tests
