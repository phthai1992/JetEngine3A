#include "../../../Engine/Source/Runtime/EngineRuntime/Private/BoundedWorkExecutor.h"
int main() {
    using Executor = JetEngine::EngineRuntime::Private::BoundedWorkExecutor;
    Executor executor(2);
    unsigned value[2] = {};
    for (auto& element : value) {
        Executor::Work work;
        work.context = &element;
        work.prepare = [](void* p) {
            ++*static_cast<unsigned*>(p);
        };
        work.access[0] = {reinterpret_cast<std::uintptr_t>(&element), sizeof(element), true};
        if (!executor.Admit(work))
            return 1;
    }
    executor.Fence();
    return value[0] == 1 && value[1] == 1 ? 0 : 2;
}
