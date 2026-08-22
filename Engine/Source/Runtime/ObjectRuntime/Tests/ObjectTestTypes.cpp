#include "ObjectTestTypes.h"

namespace JetEngine::ObjectRuntime::Tests {

JET_OBJECT_IMPL(CountedObject, Object)
JET_OBJECT_IMPL(DestroyerObject, CountedObject)
JET_OBJECT_IMPL(SpawnerObject, CountedObject)
JET_OBJECT_IMPL(BaseThing, Object)
JET_OBJECT_IMPL(MiddleThing, BaseThing)
JET_OBJECT_IMPL(LeafThing, MiddleThing)
JET_OBJECT_IMPL(OtherBranchThing, BaseThing)
// No factory: this class is deliberately not constructible by name.
JET_OBJECT_IMPL_NO_FACTORY(UnconstructibleThing, BaseThing)

} // namespace JetEngine::ObjectRuntime::Tests
