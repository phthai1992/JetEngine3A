#pragma once
// @je-contract: Docs/Architecture/Contracts/components.md | @je-adr: 0027, 0035, 0040
#include "PlayComponentTypes.h"
#include "ClassInfo.h"
#include <tuple>
#include <utility>

namespace JetEngine::GameFramework {
// Call-borrowed Compose capability. It grants no World/input/travel authority.
class ComponentBuilder final {
    friend class Detail::PlayWorldState;
    friend class IPlayLevelContentSession;

public:
    ComponentBuilder(const ComponentBuilder&) = delete;
    ComponentBuilder& operator=(const ComponentBuilder&) = delete;
    template <class T, class... Args>
    PlayComponentCreateResult AddComponent(const ComponentSpawnDesc& desc, Args&&... args) {
        static_assert(std::is_base_of<PlayComponent, T>::value, "Add requires PlayComponent.");
        static_assert(std::is_same<typename T::JetDeclaredClass, T>::value,
                      "Type needs its own JET_OBJECT_BODY.");
        auto values = std::forward_as_tuple(std::forward<Args>(args)...);
        using A = decltype(values);
        return AddErased(
            T::StaticClass(), sizeof(T), desc,
            +[](void* data) -> Core::Owned<ObjectRuntime::Object> {
                return std::apply(
                    [](auto&&... a) -> Core::Owned<ObjectRuntime::Object> {
                        return Core::Owned<ObjectRuntime::Object>(
                            new T(std::forward<decltype(a)>(a)...));
                    },
                    std::move(*static_cast<A*>(data)));
            },
            &values);
    }
    PlayComponentRef Root() const noexcept;
    template <class T, class... Args>
    PlayComponentCreateResult AddRoot(std::string_view key, Args&&... args) {
        ComponentSpawnDesc desc{};
        desc.key = key;
        return AddComponent<T>(desc, std::forward<Args>(args)...);
    }
    template <class T, class... Args>
    PlayComponentCreateResult AddChild(PlayComponentRef parent, std::string_view key,
                                       const Math::Transform& localTransform, Args&&... args) {
        ComponentSpawnDesc desc{};
        desc.key = key;
        desc.scene = ScenePlacementDesc{parent, localTransform};
        return AddComponent<T>(desc, std::forward<Args>(args)...);
    }
    template <class T, class... Args>
    PlayComponentCreateResult AddToRoot(std::string_view key,
                                        const Math::Transform& localTransform =
                                            Math::Transform::Identity(),
                                        Args&&... args) {
        return AddChild<T>(Root(), key, localTransform, std::forward<Args>(args)...);
    }
    Core::RuntimeResult ReferenceByKey(std::string_view, PlayComponentRef&) const;
    Core::RuntimeResult SetScenePlacement(PlayComponentRef, const ScenePlacementDesc&);

private:
    ComponentBuilder() = default;
    using Factory = Core::Owned<ObjectRuntime::Object> (*)(void*);
    PlayComponentCreateResult AddErased(const ObjectRuntime::ClassInfo&, std::size_t,
                                        const ComponentSpawnDesc&, Factory, void*);
    Detail::AccessKey key_{};
    PlayObjectRef owner_{};
};
}
