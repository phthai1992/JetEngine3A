#include "StaticMeshComponent.h"
#include "PlayLevel.h"
#include "PreparedModel.h"

using namespace JetEngine::GameFramework;

void InvalidNativeMeshModelAccess(PlayLevel& level, StaticMeshComponent& component) {
    (void)component.NativeEntity();
    (void)level.NativeWorld();
    (void)component.selection_;
}
