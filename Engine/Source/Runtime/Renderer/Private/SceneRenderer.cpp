#include "SceneRenderer.h"

#include <algorithm>
#include <array>
#include <new>

namespace JetEngine::Renderer {
namespace {

constexpr RenderBackend::Color ClearColor{0.025F, 0.045F, 0.09F, 1.0F};
bool Same(Asset::AssetScope a, Asset::AssetScope b) {
    return a.domain == b.domain && a.index == b.index && a.generation == b.generation;
}
bool Same(RenderCore::RenderContent a, RenderCore::RenderContent b) {
    return a == b;
}

} // namespace

SceneRenderer::SceneRenderer() = default;

SceneRenderer::~SceneRenderer() {
    Shutdown();
}

Core::RuntimeResult
SceneRenderer::QueryContent(const RenderCore::RenderContentQuery& query,
                            RenderCore::RenderContentObservation& output) const {
    if (observationThread_ != std::this_thread::get_id())
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::ThreadViolation,
                                             "Renderer.ContentObservation");
    if (!query.scope.IsValid() || !query.content.IsValid())
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidArgument,
                                             "Renderer.ContentObservation");
    RenderCore::RenderContentObservation observed;
    observed.scope = query.scope;
    observed.content = query.content;
    observed.deviceEpoch = backend_ ? backend_->Device().DeviceEpoch() : 0;
    observed.surfaceGeneration = surfaceGeneration_;
    if (!backend_ || !surfaceGeneration_ || !observed.deviceEpoch) {
        observed.state = RenderCore::RenderContentState::Unavailable;
        output = observed;
        return Core::RuntimeResult::Success();
    }
    const RenderCore::RenderContentObservation* found = nullptr;
    for (const auto& entry : observations_)
        if (Same(entry.content, query.content)) {
            found = &entry;
            break;
        }
    if (!found && Same(rejection_.scope, query.scope) && Same(rejection_.content, query.content))
        found = &rejection_;
    RenderCore::RenderResidencyObservation residency;
    bool claimed = false;
    if (auto* store = ActiveStore()) {
        auto r = store->Observe(query.content, query.scope, residency);
        if (!r)
            return r;
        claimed = residency.state != RenderCore::RenderResidencyState::NotRequested;
    }
    if (found && (!claimed && found != &rejection_)) {
        output = observed;
        return Core::RuntimeResult::Success();
    }
    if (found) {
        if (found->deviceEpoch == observed.deviceEpoch &&
            found->surfaceGeneration == surfaceGeneration_ &&
            (!claimed || found->generation == residency.generation)) {
            observed = *found;
            observed.scope = query.scope;
        } else {
            observed.state = RenderCore::RenderContentState::Unavailable;
        }
    }
    output = observed;
    return Core::RuntimeResult::Success();
}

void SceneRenderer::Feedback(RenderCore::RenderContent content, Asset::AssetScope scope,
                             RenderCore::RenderContentState state, Core::RuntimeResultCode code,
                             RenderCore::RenderObservationStage stage, std::uint64_t frame,
                             std::uint32_t slotOverride, std::uint32_t sectionOverride,
                             Asset::AssetId matOverride) {
    if (!scope.IsValid() || !content.IsValid())
        return;
    const std::uint64_t epoch = backend_ ? backend_->Device().DeviceEpoch() : 0;
    RenderCore::RenderResidencyObservation current;
    if (state == RenderCore::RenderContentState::Failed &&
        (!contentStore_ || !contentStore_->Observe(content, scope, current) ||
         current.state == RenderCore::RenderResidencyState::NotRequested)) {
        rejection_ = {scope,
                      content,
                      state,
                      code,
                      stage,
                      epoch,
                      surfaceGeneration_,
                      frame,
                      0,
                      slotOverride,
                      sectionOverride,
                      matOverride};
        return;
    }
    RenderCore::RenderContentObservation* entry = nullptr;
    for (auto& item : observations_)
        if (Same(item.content, content)) {
            entry = &item;
            break;
        }
    if (!entry)
        for (auto& item : observations_)
            if (!item.scope.IsValid()) {
                entry = &item;
                break;
            }
    if (!entry) {
        for (auto& item : observations_) {
            RenderCore::RenderResidencyObservation live;
            if (contentStore_ && contentStore_->Observe(item.content, live) &&
                live.generation != item.generation) {
                entry = &item;
                break;
            }
        }
    }
    if (!entry && (!rejection_.scope.IsValid() ||
                   (Same(rejection_.scope, scope) && Same(rejection_.content, content))))
        entry = &rejection_;
    if (!entry)
        return;
    RenderCore::RenderResidencyObservation live;
    if (contentStore_)
        (void)contentStore_->Observe(content, live);
    const auto failSlot = (slotOverride != 0xFFFFFFFFu) ? slotOverride : live.failingSlot;
    const auto failSection =
        (sectionOverride != 0xFFFFFFFFu) ? sectionOverride : live.failingSection;
    const auto failMat = (matOverride.IsValid()) ? matOverride : live.failingMaterial;
    *entry = {scope, content,         state,    code,        stage,  epoch, surfaceGeneration_,
              frame, live.generation, failSlot, failSection, failMat};
}

void SceneRenderer::BindBackend(RenderBackend::IRenderBackend& backend) noexcept {
    if (!backend_ && !initialized_) {
        backend_ = &backend;
    }
}

Core::RuntimeResult SceneRenderer::Initialize(RenderBackend::IRenderBackend& backend,
                                              const RenderBackend::RenderSurfaceDesc& surface) {
    if (initialized_ || (backend_ && backend_ != &backend)) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                            "Renderer.SceneRenderer.Initialize",
                                            "Scene renderer is already initialized.");
    }
    if (contentStores_ && contentStores_->HasPins())
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidTransition,
                                             "Renderer.PinnedService");
    backend_ = &backend;
    initialized_ = true;
    if (assets_ && !contentStores_)
        contentStores_ = std::make_unique<RenderCore::GpuContentStorePool>(
            backend.Resources(), backend.Uploads(), *assets_, &backend.Diagnostics());
    contentStore_ = nullptr;

    auto result = LoadSurface(surface);
    if (!result) {
        Shutdown();
    }
    return result;
}

Core::RuntimeResult SceneRenderer::LoadSurface(const RenderBackend::RenderSurfaceDesc& surface) {
    if (!backend_ || !surface.IsUsable())
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidArgument,
                                             "Renderer.LoadSurface");
    surfaceGeneration_ = surface.generation;
    contentSurface_ = surface;
    return Core::RuntimeResult::Success();
}

void SceneRenderer::UnloadSurface(std::uint64_t surfaceGeneration) noexcept {
    if (!backend_ || surfaceGeneration != surfaceGeneration_) {
        return;
    }
    for (auto& entry : observations_)
        if (entry.scope.IsValid()) {
            entry.state = RenderCore::RenderContentState::Unavailable;
            entry.stage = RenderCore::RenderObservationStage::Surface;
        }
    if (rejection_.scope.IsValid()) {
        rejection_.state = RenderCore::RenderContentState::Unavailable;
        rejection_.stage = RenderCore::RenderObservationStage::Surface;
    }
    surfaceGeneration_ = 0;
}

RenderBackend::SubmitResult SceneRenderer::Render(const RenderCore::RenderScene& scene,
                                                  std::uint64_t frameNumber,
                                                  std::uint64_t& outSubmissionSerial,
                                                  const RenderCore::ContentPin& pins) {
    outSubmissionSerial = 0;
    if (!backend_ || !initialized_ || surfaceGeneration_ == 0) {
        return {RenderBackend::SubmitStatus::Failed,
                Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                             "Renderer.SceneRenderer.Render",
                                             "Renderer surface is not loaded.")};
    }
    const std::uint64_t epoch = backend_->Device().DeviceEpoch();
    observationFrame_ = frameNumber;
    if (contentScope_.IsValid() &&
        (contentScope_.domain != scene.scope.domain || contentScope_.index != scene.scope.index ||
         contentScope_.generation != scene.scope.generation)) {
        CloseContent();
    }
    struct PinsGuard {
        const RenderCore::ContentPin*& target;
        ~PinsGuard() {
            target = nullptr;
        }
    } guard{renderingPins_};
    renderingPins_ = pins ? &pins : nullptr;
    if (pins) {
        if (epoch != 0 && pins->DeviceEpoch() != epoch) {
            return {RenderBackend::SubmitStatus::Failed,
                    RenderBackend::BackendFailure(Core::RuntimeResultCode::Cancelled,
                                                  "Renderer.PacketEpoch")};
        }
        auto selected = SelectContentScope(scene.scope, &pins);
        if (!selected)
            return {RenderBackend::SubmitStatus::Failed, selected};
    }

    contentStats_ = {scene.items.size(), 0, 0, 0};
    drawItems_.clear();
    materialInstances_.clear();
    drawItemMaterialOffsets_.clear();

    if (std::any_of(scene.items.begin(), scene.items.end(),
                    [](const auto& item) { return item.content.IsMixedOrPartial(); })) {
        return {RenderBackend::SubmitStatus::Failed,
                RenderBackend::BackendFailure(Core::RuntimeResultCode::DataInvalid,
                                              "Renderer.ContentReference")};
    }

    const bool hasValidContent =
        std::any_of(scene.items.begin(), scene.items.end(),
                    [](const auto& item) { return item.content.IsValid(); });

    if (hasValidContent) {
        auto prep = PrepareDrawItems(scene, frameNumber);
        if (!prep)
            return {RenderBackend::SubmitStatus::Failed, prep};
    } else {
        contentStats_.loading = scene.items.size();
    }

    // Bind borrowed material slices after materialInstances_ has finished growing.
    for (std::size_t i = 0; i < drawItems_.size(); ++i) {
        drawItems_[i].materials = materialInstances_.data() + drawItemMaterialOffsets_[i];
    }

    RenderBackend::RenderFrameView frameView{};
    frameView.view = scene.view.view;
    frameView.projection = scene.view.projection;
    frameView.viewportWidth = contentSurface_.width;
    frameView.viewportHeight = contentSurface_.height;
    frameView.surfaceGeneration = surfaceGeneration_;
    frameView.frameNumber = frameNumber;
    frameView.deviceEpoch = epoch;
    frameView.clearColor = ClearColor;
    frameView.exposureEv100 = scene.view.exposureEv100;
    frameView.toneMapping = scene.view.toneMapping;

    if (scene.skyLight.enabled) {
        frameView.skyLight.enabled = true;
        frameView.skyLight.intensityLux = scene.skyLight.intensityLux;
        frameView.skyLight.yawRadians = scene.skyLight.yawRadians;
        frameView.skyLight.solidColor = scene.skyLight.solidColor;
        frameView.skyLight.showSkybox = scene.skyLight.showSkybox;
        if (scene.skyLight.environmentAsset.IsValid() && activeEnvironmentHandle_.IsValid() &&
            activeEnvironmentPin_ &&
            (activeEnvironmentAsset_ == scene.skyLight.environmentAsset ||
             pendingEnvironmentAsset_ == scene.skyLight.environmentAsset)) {
            frameView.skyLight.environment = activeEnvironmentHandle_;
        } else {
            frameView.skyLight.environment = {};
        }
    } else {
        frameView.skyLight = {};
    }

    const std::size_t lightCount =
        (std::min)(scene.lightCount, RenderBackend::kMaxSceneLights);
    for (std::size_t i = 0; i < lightCount; ++i) {
        const RenderCore::RenderSceneLight& src = scene.lights[i];
        RenderBackend::RenderLightItem& dst = lightItems_[i];
        dst.objectId = src.objectId;
        dst.type = src.type;
        dst.position = src.position;
        dst.direction = src.direction;
        dst.color = src.color;
        dst.intensity = src.intensity;
        dst.falloffRadius = src.falloffRadius;
        dst.innerConeRadians = src.innerConeRadians;
        dst.outerConeRadians = src.outerConeRadians;
        dst.priority = src.priority;
        dst.castShadows = src.castShadows;
        dst.shadowDistance = src.shadowDistance;
    }

    RenderBackend::RenderSceneSubmission submission{};
    submission.view = frameView;
    submission.items = drawItems_.data();
    submission.itemCount = drawItems_.size();
    submission.lights = lightCount > 0 ? lightItems_.data() : nullptr;
    submission.lightCount = lightCount;

    auto submitted = backend_->Submitter().SubmitScene(submission, outSubmissionSerial);
    if (submitted.status == RenderBackend::SubmitStatus::Submitted) {
        if (contentStore_) {
            if (activeEnvironmentPin_) {
                (void)contentStore_->Submitted(activeEnvironmentPin_, outSubmissionSerial);
            }
            if (pendingEnvironmentPin_) {
                (void)contentStore_->Submitted(pendingEnvironmentPin_, outSubmissionSerial);
            }
        }
        if (!drawItems_.empty()) {
            contentStats_.batches = 1;
        }
    }
    return submitted;
}

bool SceneRenderer::Shutdown() noexcept {
    if (!backend_) {
        return true;
    }
    CloseContent();
    if (contentStores_ && !contentStores_->Shutdown())
        return false;
    drawItems_.clear();
    materialInstances_.clear();
    drawItemMaterialOffsets_.clear();
    initialized_ = false;
    surfaceGeneration_ = 0;
    backend_ = nullptr;
    return true;
}

void SceneRenderer::ClearActiveEnvironment() noexcept {
    activeEnvironmentPin_.reset();
    activeEnvironmentAsset_ = {};
    activeEnvironmentHandle_ = {};
    pendingEnvironmentPin_.reset();
    pendingEnvironmentAsset_ = {};
}

void SceneRenderer::PinEnvironmentForFrame(const RenderCore::RenderScene& scene) noexcept {
    if (!scene.skyLight.enabled || !scene.skyLight.environmentAsset.IsValid()) {
        ClearActiveEnvironment();
        return;
    }
    if (!backend_ || !assets_ || !scene.scope.IsValid()) {
        ClearActiveEnvironment();
        return;
    }
    if (!contentStore_ || contentScope_.domain != scene.scope.domain ||
        contentScope_.index != scene.scope.index ||
        contentScope_.generation != scene.scope.generation) {
        if (!SelectContentScope(scene.scope)) {
            ClearActiveEnvironment();
            return;
        }
    }

    RenderCore::GpuEnvironmentView envView{};
    const auto ensureResult = contentStore_->EnsureEnvironment(
        scene.skyLight.environmentAsset, assets_->Access(scene.scope), envView);
    if (!ensureResult) {
        // Admission/decode failure: non-blocking solidColor fallback.
        ClearActiveEnvironment();
        return;
    }

    if (envView.state == RenderCore::GpuResidency::Resident && envView.environment.IsValid()) {
        RenderCore::ContentPin newPin;
        if (contentStore_->PinEnvironment(scene.skyLight.environmentAsset, scene.scope, newPin) &&
            newPin) {
            activeEnvironmentPin_ = std::move(newPin);
            activeEnvironmentAsset_ = scene.skyLight.environmentAsset;
            activeEnvironmentHandle_ = envView.environment;
            pendingEnvironmentPin_.reset();
            pendingEnvironmentAsset_ = {};
        } else {
            ClearActiveEnvironment();
        }
        return;
    }

    // Uploading across frames: keep pending environment pinned, and retain the
    // previous ready environment pinned (fence-safe swap fallback) until ready.
    RenderCore::ContentPin pendingPin;
    if (contentStore_->PinEnvironment(scene.skyLight.environmentAsset, scene.scope, pendingPin) &&
        pendingPin) {
        pendingEnvironmentPin_ = std::move(pendingPin);
        pendingEnvironmentAsset_ = scene.skyLight.environmentAsset;
    } else {
        pendingEnvironmentPin_.reset();
        pendingEnvironmentAsset_ = {};
    }

    if (activeEnvironmentAsset_.IsValid() && activeEnvironmentHandle_.IsValid() &&
        activeEnvironmentPin_) {
        RenderCore::GpuEnvironmentView prevView{};
        if (contentStore_->ResolveEnvironment(activeEnvironmentAsset_, prevView) &&
            prevView.state == RenderCore::GpuResidency::Resident &&
            prevView.environment.IsValid()) {
            activeEnvironmentHandle_ = prevView.environment;
            return;
        }
    }
    activeEnvironmentPin_.reset();
    activeEnvironmentAsset_ = {};
    activeEnvironmentHandle_ = {};
}

void SceneRenderer::CloseContent() noexcept {
    if (!backend_)
        return;
    ClearActiveEnvironment();
    contentStore_ = nullptr;
    if (contentStores_)
        contentStores_->DropScope(contentScope_);
    contentScope_ = {};
    observations_ = {};
    rejection_ = {};
}

Core::RuntimeResult SceneRenderer::SelectContentScope(Asset::AssetScope scope,
                                                      const RenderCore::ContentPin* pins) {
    if (!backend_ || !assets_ || !scope.IsValid())
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidArgument,
                                             "Renderer.Scope");
    if (!contentStores_)
        contentStores_ = std::make_unique<RenderCore::GpuContentStorePool>(
            backend_->Resources(), backend_->Uploads(), *assets_, &backend_->Diagnostics());
    const bool changed = contentScope_.domain != scope.domain ||
                         contentScope_.index != scope.index ||
                         contentScope_.generation != scope.generation;
    RenderCore::GpuContentStore* selected = nullptr;
    if (pins) {
        selected = contentStores_->Resolve(*pins);
        auto qualified = pins->Scope();
        if (!selected || qualified.domain != scope.domain || qualified.index != scope.index ||
            qualified.generation != scope.generation)
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::Cancelled,
                                                 "Renderer.PinScope");
    }
    if (changed || (selected && selected != contentStore_))
        CloseContent();
    if (!selected && contentStore_ && !changed)
        return Core::RuntimeResult::Success();
    if (!selected) {
        auto result = contentStores_->Select(scope, selected);
        if (!result)
            return result;
    }
    if (selected->DeviceEpoch() != backend_->Device().DeviceEpoch())
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::Cancelled,
                                             "Renderer.PinEpoch");
    contentStore_ = selected;
    contentScope_ = scope;
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult SceneRenderer::PinFrame(const RenderCore::RenderScene& scene,
                                            RenderCore::ContentPin& output,
                                            std::uint64_t frameNumber) {
    if (std::any_of(scene.items.begin(), scene.items.end(),
                    [](const auto& item) { return item.content.IsMixedOrPartial(); })) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::DataInvalid,
                                             "Renderer.ContentReference");
    }
    if (scene.items.empty() ||
        std::none_of(scene.items.begin(), scene.items.end(),
                     [](const auto& item) { return item.content.IsValid(); })) {
        if (contentStore_)
            contentStore_->Reconcile(nullptr, nullptr, 0);
        output.reset();
        PinEnvironmentForFrame(scene);
        return Core::RuntimeResult::Success();
    }
    auto selected = SelectContentScope(scene.scope);
    if (!selected)
        return selected;
    PinEnvironmentForFrame(scene);
    std::array<RenderCore::RenderContent, 64> seen{};
    std::array<Asset::AssetScope, 64> scopes{};
    std::size_t count = 0;
    for (const auto& item : scene.items) {
        if (item.content.IsNone())
            continue;
        if (!item.content.IsValid())
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::DataInvalid,
                                                 "Renderer.ContentReference");
        auto scope = item.scope.IsValid() ? item.scope : scene.scope;
        bool exists = false;
        for (std::size_t i = 0; i < count; ++i)
            exists |= Same(seen[i], item.content) && Same(scopes[i], scope);
        if (exists)
            continue;
        if (count == 64) {
            Feedback(item.content, scope, RenderCore::RenderContentState::Failed,
                     Core::RuntimeResultCode::CapacityExceeded,
                     RenderCore::RenderObservationStage::Admission, frameNumber);
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::CapacityExceeded,
                                                 "Renderer.FramePins");
        }
        seen[count] = item.content;
        scopes[count++] = scope;
    }
    contentStore_->Reconcile(seen.data(), scopes.data(), count);
    for (std::size_t i = 0; i < count; ++i) {
        RenderCore::GpuContentView view;
        RenderCore::RenderContentObservation prior;
        const bool ready = QueryContent({scopes[i], seen[i]}, prior) &&
                           prior.state == RenderCore::RenderContentState::Ready;
        auto result = contentStore_->Ensure(seen[i], assets_->Access(scopes[i]), view);
        RenderCore::RenderResidencyObservation progress;
        (void)contentStore_->Observe(seen[i], progress);
        Feedback(seen[i], scopes[i],
                 !result ? RenderCore::RenderContentState::Failed
                 : ready && view.state == RenderCore::GpuResidency::Resident
                     ? RenderCore::RenderContentState::Ready
                     : RenderCore::RenderContentState::Loading,
                 result.Code(), progress.stage, frameNumber);
        if (!result)
            return result;
    }
    return contentStore_->Pin(seen.data(), scopes.data(), count, scene.scope, output);
}

Core::RuntimeResult SceneRenderer::PrepareDrawItems(const RenderCore::RenderScene& scene,
                                                    std::uint64_t frameNumber) {
    using Code = Core::RuntimeResultCode;
    auto failed = [&](RenderCore::RenderContent content, const Core::RuntimeResult& result,
                      RenderCore::RenderObservationStage stage) {
        Feedback(content, scene.scope, RenderCore::RenderContentState::Failed, result.Code(), stage,
                 frameNumber);
        return result;
    };

    RenderCore::RenderContent firstValid{};
    for (const auto& item : scene.items)
        if (item.content.IsValid()) {
            firstValid = item.content;
            break;
        }
    auto selected = SelectContentScope(scene.scope, renderingPins_);
    if (!selected)
        return failed(firstValid, selected, RenderCore::RenderObservationStage::Scope);

    std::size_t groupCount = 0;
    for (const auto& item : scene.items) {
        if (item.content.IsMixedOrPartial())
            return RenderBackend::BackendFailure(Code::DataInvalid, "Renderer.ContentReference");
        if (item.content.IsNone()) {
            ++contentStats_.loading;
            continue;
        }
        if (!item.content.IsValid())
            return RenderBackend::BackendFailure(Code::DataInvalid, "Renderer.ContentReference");
        bool exists = false;
        for (std::size_t g = 0; g < groupCount; ++g) {
            if (Same(resolvedGroups_[g].content, item.content)) {
                exists = true;
                break;
            }
        }
        if (!exists) {
            if (groupCount == resolvedGroups_.size())
                return failed(
                    item.content,
                    RenderBackend::BackendFailure(Code::CapacityExceeded, "Renderer.Groups"),
                    RenderCore::RenderObservationStage::Admission);
            resolvedGroups_[groupCount] = {};
            resolvedGroups_[groupCount++].content = item.content;
            Feedback(item.content, item.scope.IsValid() ? item.scope : scene.scope,
                     RenderCore::RenderContentState::Loading, Code::Success,
                     RenderCore::RenderObservationStage::Admission, frameNumber);
        }
    }

    if (!renderingPins_) {
        std::array<RenderCore::RenderContent, 64> c{};
        std::array<Asset::AssetScope, 64> scopes{};
        std::size_t n = 0;
        for (const auto& item : scene.items) {
            if (!item.content.IsValid())
                continue;
            auto scope = item.scope.IsValid() ? item.scope : scene.scope;
            bool found = false;
            for (std::size_t i = 0; i < n; ++i)
                found |= Same(c[i], item.content) && Same(scopes[i], scope);
            if (found)
                continue;
            if (n == 64)
                return RenderBackend::BackendFailure(Code::CapacityExceeded,
                                                     "Renderer.ScopeClaims");
            c[n] = item.content;
            scopes[n++] = scope;
        }
        contentStore_->Reconcile(c.data(), scopes.data(), n);
    }

    for (std::size_t g = 0; g < groupCount; ++g) {
        auto& group = resolvedGroups_[g];
        const auto matches = [&](const auto& item) {
            return Same(item.content, group.content);
        };
        const auto count = static_cast<std::size_t>(
            std::count_if(scene.items.begin(), scene.items.end(), matches));
        if (!count)
            continue;
        const auto source = std::find_if(scene.items.begin(), scene.items.end(), matches);
        const auto scope = source->scope.IsValid() ? source->scope : scene.scope;
        auto notifyGroup = [&](RenderCore::RenderContentState state, Code code,
                               RenderCore::RenderObservationStage stage,
                               std::uint32_t slot = 0xFFFFFFFFu, std::uint32_t sec = 0xFFFFFFFFu,
                               Asset::AssetId mat = {}) {
            std::array<Asset::AssetScope, 64> notified{};
            std::size_t nn = 0;
            for (const auto& item : scene.items) {
                if (!Same(item.content, group.content))
                    continue;
                const auto sc = item.scope.IsValid() ? item.scope : scene.scope;
                bool dup = false;
                for (std::size_t k = 0; k < nn; ++k)
                    if (Same(notified[k], sc)) {
                        dup = true;
                        break;
                    }
                if (!dup && nn < notified.size()) {
                    notified[nn++] = sc;
                    Feedback(group.content, sc, state, code, stage, frameNumber, slot, sec, mat);
                }
            }
        };

        auto result =
            renderingPins_
                ? contentStore_->EnsurePinned(group.content, *renderingPins_, group.view)
                : contentStore_->Ensure(group.content, assets_->Access(scope), group.view);
        RenderCore::RenderResidencyObservation progress;
        (void)contentStore_->Observe(group.content, progress);
        if (!result) {
            notifyGroup(RenderCore::RenderContentState::Failed, result.Code(), progress.stage,
                        progress.failingSlot, progress.failingSection, progress.failingMaterial);
            return failed(group.content, result, progress.stage);
        }
        if (group.view.state != RenderCore::GpuResidency::Resident) {
            notifyGroup(RenderCore::RenderContentState::Loading, Code::Success, progress.stage);
            contentStats_.loading += count;
            continue;
        }

        const std::uint32_t secCount = group.view.isSectioned ? group.view.sectionCount : 1u;
        if (secCount == 0 || secCount > kMaxSections)
            return failed(group.content,
                          RenderBackend::BackendFailure(Code::DataInvalid, "Renderer.Sections"),
                          RenderCore::RenderObservationStage::Decode);

        group.materialOffset = static_cast<std::uint32_t>(materialInstances_.size());
        group.materialCount = secCount;
        try {
            if (group.view.isSectioned) {
                for (std::uint32_t s = 0; s < secCount; ++s) {
                    materialInstances_.push_back(group.view.sections[s].materialInstance);
                }
            } else {
                materialInstances_.push_back(group.view.materialInstance);
            }
        } catch (const std::bad_alloc&) {
            return failed(group.content,
                          RenderBackend::BackendFailure(Code::CapacityExceeded, "Renderer.Draws"),
                          RenderCore::RenderObservationStage::Submission);
        }
        group.resident = true;
        notifyGroup(RenderCore::RenderContentState::Ready, Code::Success,
                    RenderCore::RenderObservationStage::Submission);
    }

    // Build reusable flat draw list preserving scene item order.
    for (const auto& item : scene.items) {
        if (!item.content.IsValid())
            continue;
        for (std::size_t g = 0; g < groupCount; ++g) {
            const auto& group = resolvedGroups_[g];
            if (!Same(group.content, item.content))
                continue;
            if (!group.resident)
                break;
            try {
                RenderBackend::RenderDrawItem draw{};
                draw.objectId = item.objectId;
                draw.worldTransform = item.world;
                draw.mesh = group.view.mesh;
                draw.materialCount = group.materialCount;
                if (item.customParamCount > 0 &&
                    static_cast<std::size_t>(item.customParamOffset) + static_cast<std::size_t>(item.customParamCount) <= scene.customParams.size()) {
                    draw.customParams = &scene.customParams[item.customParamOffset];
                    draw.customParamCount = item.customParamCount;
                }
                drawItems_.push_back(draw);
                drawItemMaterialOffsets_.push_back(group.materialOffset);
                ++contentStats_.rendered;
            } catch (const std::bad_alloc&) {
                return failed(
                    item.content,
                    RenderBackend::BackendFailure(Code::CapacityExceeded, "Renderer.Draws"),
                    RenderCore::RenderObservationStage::Submission);
            }
            break;
        }
    }

    return Core::RuntimeResult::Success();
}

Core::RuntimeResult SceneRenderer::Submitted(const RenderCore::ContentPin& pin,
                                             std::uint64_t serial) {
    auto* store = ActiveStore();
    return pin && store ? store->Submitted(pin, serial) : Core::RuntimeResult::Success();
}

void SceneRenderer::TrimContent() noexcept {
    if (auto* store = ActiveStore())
        store->Trim();
}

Core::RuntimeResult SceneRenderer::ReserveSelection(const RenderCore::GpuSelectionSpec& spec,
                                                    Asset::AssetScope scope,
                                                    RenderCore::RenderSelectionId& outSelection,
                                                    RenderCore::GpuSelectionTicket& outTicket) {
    if (!backend_ || !assets_ || !scope.IsValid())
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidArgument,
                                             "Renderer.Selection");
    if (!contentStores_)
        contentStores_ = std::make_unique<RenderCore::GpuContentStorePool>(
            backend_->Resources(), backend_->Uploads(), *assets_, &backend_->Diagnostics());
    RenderCore::GpuContentStore* store = nullptr;
    auto r = contentStores_->Select(scope, store);
    if (!r)
        return r;
    if (store->DeviceEpoch() != backend_->Device().DeviceEpoch())
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::Cancelled,
                                             "Renderer.Selection");
    return store->ReserveSelection(spec, assets_->Access(scope), outSelection, outTicket);
}

Core::RuntimeResult SceneRenderer::CommitSelection(RenderCore::GpuSelectionTicket ticket) {
    auto* store = contentStores_ ? contentStores_->Current() : nullptr;
    if (!backend_ || !store)
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidTransition,
                                             "Renderer.Selection");
    return store->CommitSelection(ticket);
}

Core::RuntimeResult SceneRenderer::CancelSelection(RenderCore::GpuSelectionTicket ticket) noexcept {
    auto* store = contentStores_ ? contentStores_->Current() : nullptr;
    if (!backend_ || !store)
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidTransition,
                                             "Renderer.Selection");
    return store->CancelSelection(ticket);
}

Core::RuntimeResult SceneRenderer::ReleaseSelection(RenderCore::RenderSelectionId id,
                                                    Asset::AssetScope scope) noexcept {
    auto* store = contentStores_ ? contentStores_->Current() : nullptr;
    if (!backend_ || !store)
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidTransition,
                                             "Renderer.Selection");
    return store->ReleaseSelection(id, scope);
}

Core::RuntimeResult SceneRenderer::ReacquireSelection(RenderCore::RenderSelectionId id,
                                                      Asset::AssetScope scope,
                                                      RenderCore::GpuSelectionTicket& outTicket) {
    if (!backend_ || !assets_ || !scope.IsValid())
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidArgument,
                                             "Renderer.Selection");
    if (!contentStores_)
        contentStores_ = std::make_unique<RenderCore::GpuContentStorePool>(
            backend_->Resources(), backend_->Uploads(), *assets_, &backend_->Diagnostics());
    RenderCore::GpuContentStore* store = nullptr;
    auto r = contentStores_->Select(scope, store);
    if (!r)
        return r;
    if (store->DeviceEpoch() != backend_->Device().DeviceEpoch())
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::Cancelled,
                                             "Renderer.Selection");
    return store->ReacquireSelection(id, assets_->Access(scope), outTicket);
}

Core::RuntimeResult SceneRenderer::DescribeSelection(RenderCore::RenderSelectionId id,
                                                     RenderCore::GpuSelectionInfo& out) const {
    auto* store = contentStores_ ? contentStores_->Current() : nullptr;
    if (!backend_ || !store)
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::NotFound,
                                             "Renderer.Selection");
    return store->DescribeSelection(id, out);
}

Core::RuntimeResult SceneRenderer::DescribeSelection(RenderCore::RenderSelectionId id,
                                                     Asset::AssetScope scope,
                                                     RenderCore::GpuSelectionInfo& out) const {
    auto* store = contentStores_ ? contentStores_->Current() : nullptr;
    if (!backend_ || !store)
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::NotFound,
                                             "Renderer.Selection");
    return store->DescribeSelection(id, scope, out);
}

} // namespace JetEngine::Renderer
