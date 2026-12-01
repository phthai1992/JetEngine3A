#include "PlayObject.h"
#include "PlayTypes.h"
#include "StaticMeshComponent.h"

#include <array>

namespace {

using namespace JetEngine;
using namespace GameFramework;

[[maybe_unused]] Core::RuntimeResult InspectAndMutateSlots(StaticMeshComponent& mesh,
                                                           const Asset::AssetId& overrideMat) {
    PlayMeshSectionsStatus sections{};
    if (auto r = mesh.GetSectionedMeshStatus(sections); !r) {
        return r;
    }
    if (sections.visual.state == PlayVisualState::Failed &&
        sections.visual.failingSlot != 0xFFFFFFFFu &&
        sections.visual.failingOrigin == PlayMaterialOverrideOrigin::InstanceOverride &&
        sections.visual.failingMaterial.IsValid()) {
        return Core::RuntimeResult::Failure(sections.visual.code, "Author.SlotDiagnostic",
                                            "Observed failing used slot diagnostic.",
                                            Core::RuntimeResultSeverity::Recoverable);
    }

    std::array<PlayMaterialSlotState, Asset::kMaxMeshSlots> states{};
    const PlayMaterialSlotListResult list = mesh.GetSlotStates(states.data(), states.size());
    if (!list) {
        return list.result;
    }
    if (list.written == 0 || !states[0].key.IsValid()) {
        return Core::RuntimeResult::Success();
    }

    PlayVisualStatus status{};
    if (auto r = mesh.GetVisualStatus(status); !r) {
        return r;
    }
    if (status.failingSection != 0xFFFFFFFFu) {
        (void)status.failingSlot;
    }

    if (auto r = mesh.SetMaterialOverride(states[0].key.View(), overrideMat); !r) {
        return r;
    }
    PlayMaterialOverrideBatch batch{};
    batch.entries[0] = {states[0].key, overrideMat};
    batch.count = 1;
    if (auto r = mesh.SetMaterialOverrides(batch); !r) {
        return r;
    }
    if (auto r = mesh.ResetMaterialOverride(states[0].key.View()); !r) {
        return r;
    }
    return mesh.ClearMaterialOverrides();
}

} // namespace

int main() {
    return 0;
}
