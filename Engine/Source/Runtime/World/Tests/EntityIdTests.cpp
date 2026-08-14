#include "TestFramework.h"

#include "EntityId.h"
#include "World.h"

namespace {

using JetEngine::World::EntityId;

// Braced initializers cannot be written inline inside JET_CHECK: the commas
// would split the macro argument, so every fixture below is a named value.
constexpr EntityId Make(std::uint32_t world, std::uint32_t index, std::uint32_t generation) {
    return EntityId{world, index, generation};
}

JET_TEST("A default-constructed entity identity is the single invalid identity") {
    const EntityId id{};
    JET_CHECK(id.world == 0);
    JET_CHECK(id.index == 0);
    JET_CHECK(id.generation == 0);
    JET_CHECK(!id.IsValid());
}

JET_TEST("Validity requires both a non-zero world tag and a non-zero generation") {
    // A generation without a world tag names an entity in no world at all --
    // exactly the silent failure the constructor precondition exists to stop.
    constexpr EntityId noWorldTag = Make(0, 0, 1);
    constexpr EntityId noWorldTagElsewhere = Make(0, 7, 3);
    JET_CHECK(!noWorldTag.IsValid());
    JET_CHECK(!noWorldTagElsewhere.IsValid());

    // A world tag without a generation names no occupancy of any slot.
    constexpr EntityId noGeneration = Make(1, 0, 0);
    constexpr EntityId noGenerationElsewhere = Make(9, 4, 0);
    JET_CHECK(!noGeneration.IsValid());
    JET_CHECK(!noGenerationElsewhere.IsValid());

    // Index zero is an ordinary slot; only world and generation gate validity.
    constexpr EntityId firstSlot = Make(1, 0, 1);
    constexpr EntityId laterSlot = Make(9, 4, 3);
    JET_CHECK(firstSlot.IsValid());
    JET_CHECK(laterSlot.IsValid());
}

JET_TEST("Entity identity equality compares all three fields") {
    constexpr EntityId reference = Make(4, 2, 7);
    constexpr EntityId same = Make(4, 2, 7);
    JET_CHECK(reference == same);
    JET_CHECK(!(reference != same));

    // Differing only by world tag: the case that makes a cross-world identity
    // detectable instead of an accidental hit on an unrelated entity.
    constexpr EntityId otherWorld = Make(5, 2, 7);
    JET_CHECK(reference != otherWorld);
    JET_CHECK(!(reference == otherWorld));

    constexpr EntityId otherIndex = Make(4, 3, 7);
    constexpr EntityId otherGeneration = Make(4, 2, 8);
    JET_CHECK(reference != otherIndex);
    JET_CHECK(reference != otherGeneration);

    const EntityId invalid{};
    const EntityId alsoInvalid{};
    JET_CHECK(invalid == alsoInvalid);
}

JET_TEST("Every identity a world issues is valid, carries its tag, and is distinct") {
    JetEngine::World::World world(JetEngine::World::WorldId{11}, 1);

    const EntityId first = world.CreateEntity();
    const EntityId second = world.CreateEntity();
    const EntityId third = world.CreateEntity();

    JET_CHECK(first.IsValid());
    JET_CHECK(second.IsValid());
    JET_CHECK(third.IsValid());

    JET_CHECK(first.world == 11);
    JET_CHECK(second.world == 11);
    JET_CHECK(third.world == 11);

    JET_CHECK(first != second);
    JET_CHECK(second != third);
    JET_CHECK(first != third);
}

} // namespace
