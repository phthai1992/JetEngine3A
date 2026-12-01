#pragma once
#include "PlayWorldState.h"
namespace JetEngine::GameFramework::Detail {
struct AdmissionBinding final {
    PlayWorldState* world;
    std::uint32_t record;
};
class PlayAdmission final {
public:
    static bool Bind(ObjectRuntime::Object&, ObjectRuntime::ObjectId, void*) noexcept;
    static bool ValidPlacement(const Math::Transform&) noexcept;
};
}
