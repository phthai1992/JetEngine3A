#include "StaticMeshComponent.h"
#include "PlayLevel.h"
#include "PreparedModel.h"

using namespace JetEngine::GameFramework;

void InvalidProviderSeatAccess(PlayLevel& level, StaticMeshComponent& component) {
    (void)level.ReservePreparedModelBatch(0, 0, PlayModelDesc{});
    (void)component.world_;
}
