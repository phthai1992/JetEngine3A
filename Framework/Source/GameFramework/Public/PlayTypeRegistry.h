#pragma once
#include "PlayObject.h"
namespace JetEngine::GameFramework {
class PlayTypeRegistry final {
    friend class Detail::PlaySessionAdapter;
public:
    PlayTypeRegistry()=default;
    // Explicit descriptors from host codec registration; still checked by the
    // same configure invocation and admission/type bounds as Register<T>.
    Core::RuntimeResult RegisterClass(const ObjectRuntime::ClassInfo& info){return RegisterErased(info);}
    template<class T> Core::RuntimeResult Register() {
        static_assert(std::is_base_of<PlayObject,T>::value,"Register requires PlayObject.");
        static_assert(std::is_same<typename T::JetDeclaredClass,T>::value,"Type needs its own JET_OBJECT_BODY.");
        return RegisterErased(T::StaticClass());
    }
private:
    Core::RuntimeResult RegisterErased(const ObjectRuntime::ClassInfo&);
    Detail::AccessKey key_{};
};
}
