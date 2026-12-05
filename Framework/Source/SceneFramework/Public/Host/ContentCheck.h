#pragma once
#include "MeshSections.h"
#include "WorldTypeRegistry.h"
namespace JetEngine::SceneFramework::Host {
using MeshSectionsVisitor = Core::RuntimeResult (*)(void* ctx, const Asset::MeshSectionsView&);
using MeshSectionsProvider = Core::RuntimeResult (*)(void* user, const Asset::AssetId& meshId,
                                                     void* ctx, MeshSectionsVisitor visit);
using CookedPayloadVisitor = Core::RuntimeResult (*)(void* ctx, const Asset::CookedPayloadView&);
using CookedPayloadProvider = Core::RuntimeResult (*)(void* user, const Asset::AssetId& id,
                                                      Asset::AssetKind expectedKind, void* ctx,
                                                      CookedPayloadVisitor visit);
// Pure owner-thread preflight shares production PreparedLevel validation and
// charged storage. Retains no configuration, constructs no gameplay, preserves
// output on failure. Catalog/registry/pool are call borrows.
Core::RuntimeResult PreflightCookedLevel(const Asset::CookedPayloadView&,
                                         const Asset::ProjectContentDesc&, const WorldTypeRegistry&,
                                         PlanPool&, const GameFramework::PlayLimits&,
                                         GameFramework::CompositionRequirements&);
Core::RuntimeResult PreflightCookedLevel(const Asset::CookedPayloadView&,
                                         const Asset::ProjectContentDesc&, const WorldTypeRegistry&,
                                         PlanPool&, const GameFramework::PlayLimits&,
                                         GameFramework::CompositionRequirements&,
                                         MeshSectionsProvider, void* user);
Core::RuntimeResult PreflightCookedLevel(const Asset::CookedPayloadView&,
                                         const Asset::ProjectContentDesc&, const WorldTypeRegistry&,
                                         PlanPool&, const GameFramework::PlayLimits&,
                                         GameFramework::CompositionRequirements&,
                                         MeshSectionsProvider, void* user, CookedPayloadProvider,
                                         void* assetUser);
}
#if defined(JETENGINE_HOST_CONTENT_CHECK)
#include "Host/HostContentCheckRunner.h"
#endif
