#include "PlayComponent.h"
class Unbound final : public JetEngine::GameFramework::PlayComponent {
    JET_OBJECT_BODY(Unbound, JetEngine::GameFramework::PlayComponent)
};
void Invalid(Unbound& component) {
    component.world_ = nullptr;
    component.owner_ = {};
    component.nativeReleaseReady_ = true;
}
