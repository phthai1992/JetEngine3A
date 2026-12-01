#include "ClassRegistry.h"

namespace JetEngine::ObjectRuntime {

bool ClassRegistry::Register(const ClassInfo& info) {
    if (info.name == nullptr || *info.name == '\0') {
        return false;
    }
    const std::string_view name{info.name};
    for (const ClassInfo* entry : entries_) {
        if (std::string_view{entry->name} != name) {
            continue;
        }
        // Class identity is by address, so the same class registering itself
        // again is idempotent, while a second class wanting the same name is
        // the collision this rejection exists to prevent.
        return entry == &info;
    }
    entries_.push_back(&info);
    return true;
}

const ClassInfo* ClassRegistry::Find(std::string_view name) const noexcept {
    for (const ClassInfo* entry : entries_) {
        if (std::string_view{entry->name} == name) {
            return entry;
        }
    }
    return nullptr;
}

} // namespace JetEngine::ObjectRuntime
