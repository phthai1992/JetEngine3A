// ClassInfo.h rather than Object.h: it includes Object.h and adds the
// definition this file needs to build the root class description.
#include "ClassInfo.h"

namespace JetEngine::ObjectRuntime {

// The root class description, written by hand rather than by the declaration
// macro: the macro's whole job is to link a class to its parent and to override
// GetClass(), and the root has no parent and nothing to override. Its factory is
// null because a bare Object carries no behaviour worth constructing by name.
const ClassInfo& Object::StaticClass() noexcept {
    static const ClassInfo info{"Object", nullptr, sizeof(Object), nullptr};
    return info;
}

} // namespace JetEngine::ObjectRuntime
