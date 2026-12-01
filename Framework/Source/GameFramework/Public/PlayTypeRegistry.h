#pragma once
#include "PlayObject.h"
#include "PlayComponent.h"
namespace JetEngine::GameFramework {
class PlayTypeRegistry final {
    friend class Detail::PlaySessionAdapter;

public:
    PlayTypeRegistry() = default;
    // Explicit descriptors from host codec registration; still checked by the
    // same configure invocation and admission/type bounds as Register<T>.
    Core::RuntimeResult RegisterClass(const ObjectRuntime::ClassInfo& info) {
        return RegisterErased(info);
    }
    Core::RuntimeResult RegisterComponentClass(const ObjectRuntime::ClassInfo& info) {
        return RegisterComponentErased(info);
    }
    template <class T> Core::RuntimeResult RegisterComponent() {
        static_assert(std::is_base_of<PlayComponent, T>::value,
                      "RegisterComponent requires PlayComponent.");
        static_assert(std::is_same<typename T::JetDeclaredClass, T>::value,
                      "Type needs its own JET_OBJECT_BODY.");
        static_assert(!std::is_abstract<T>::value && !std::is_same<T, PlayComponent>::value,
                      "Register a concrete component type.");
        return RegisterComponentErased(T::StaticClass());
    }
    template <class T> Core::RuntimeResult Register() {
        static_assert(std::is_base_of<PlayObject, T>::value, "Register requires PlayObject.");
        static_assert(std::is_same<typename T::JetDeclaredClass, T>::value,
                      "Type needs its own JET_OBJECT_BODY.");
        return RegisterErased(T::StaticClass());
    }

private:
    Core::RuntimeResult RegisterErased(const ObjectRuntime::ClassInfo&);
    Core::RuntimeResult RegisterComponentErased(const ObjectRuntime::ClassInfo&);
    Detail::AccessKey key_{};
};
}
