#pragma once
#include "LevelDocument.h"
#include "PlanDecodeContext.h"
#include "PlayLevel.h"
#include "PlayObject.h"
#include "ComponentTypeCodec.h"
#include <array>
namespace JetEngine::SceneFramework {
// Functions/ClassInfo are process-lifetime borrows. Registration copies keys
// and descriptors; no reflection, native symbols or provider pointers. Pure
// decode/dependencies have no gameplay authority. Construct is owner-thread
// admitted work and borrows config for this single call (must copy its values).
struct WorldTypeCodec final {
    const char* key = nullptr;
    std::uint32_t version = 0;
    const ObjectRuntime::ClassInfo* type = nullptr;
    Core::RuntimeResult (*decode)(WorldValue, PlanDecodeContext&, const void*&) = nullptr;
    Core::RuntimeResult (*dependencies)(WorldValue, const void*, CodecDependencies&) = nullptr;
    GameFramework::PlayCreateResult (*construct)(GameFramework::PlayLevel,
                                                 const GameFramework::PlaySpawnDesc&,
                                                 const void*) = nullptr;
};
class WorldTypeRegistry final {
public:
    WorldTypeRegistry() = default;
    WorldTypeRegistry(const WorldTypeRegistry&) = delete;
    WorldTypeRegistry& operator=(const WorldTypeRegistry&) = delete;
    Core::RuntimeResult Register(WorldTypeCodec);
    Core::RuntimeResult RegisterSceneObject();
    Core::RuntimeResult RegisterComponent(ComponentTypeCodec);
    Core::RuntimeResult RegisterBuiltinComponents();
    const ComponentTypeCodec* FindComponent(std::string_view, std::uint32_t) const noexcept;
    std::uint32_t ComponentCount() const noexcept {
        return componentCount_;
    }
    const ComponentTypeCodec& ComponentAt(std::uint32_t i) const noexcept {
        return components_[i].codec;
    }
    Core::RuntimeResult Decode(const LevelComponent&, const LevelDocument&, PlanDecodeContext&,
                               const ComponentTypeCodec*&, const void*&) const;
    const WorldTypeCodec* Find(std::string_view, std::uint32_t) const noexcept;
    std::uint32_t Count() const noexcept {
        return count_;
    }
    const WorldTypeCodec& At(std::uint32_t index) const noexcept {
        return entries_[index].codec;
    }
    Core::RuntimeResult Decode(const LevelObject&, const LevelDocument&, PlanDecodeContext&,
                               const WorldTypeCodec*&, const void*& config) const;

private:
    struct Entry {
        std::array<char, 97> key{};
        WorldTypeCodec codec{};
    };
    std::array<Entry, 128> entries_{};
    std::uint32_t count_ = 0;
    struct ComponentEntry {
        std::array<char, 97> key{};
        ComponentTypeCodec codec{};
    };
    std::array<ComponentEntry, 128> components_{};
    std::uint32_t componentCount_ = 0;
};
class SceneObject final : public GameFramework::PlayObject {
JET_OBJECT_BODY(SceneObject, GameFramework::PlayObject) public : SceneObject() = default;
};
}
