#include "StaticMeshComponent.h"

namespace {

void ForbiddenPrivateSlotMutation(JetEngine::GameFramework::StaticMeshComponent& mesh) {
    mesh.fixedLayout_ = false;
}

} // namespace

int main() {
    JetEngine::GameFramework::StaticMeshComponent mesh;
    ForbiddenPrivateSlotMutation(mesh);
    return 0;
}
