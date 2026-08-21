#pragma once

#include <memory>

namespace JetEngine::ObjectRuntime {

class Object;

// Fixture violation: shared ownership hides the lifetime this tier's contract
// exists to state, so no public header may expose it.
std::shared_ptr<Object> BorrowObject();

} // namespace JetEngine::ObjectRuntime
