#include "GpuMeshPool.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace JetEngine::RenderCore::Private {

unsigned GpuMeshPool::Find(RenderContent c) const noexcept {
    for (unsigned i = 0; i < 64; ++i)
        if (tuples_[i].active && SameContent(tuples_[i].content, c))
            return i;
    return 64;
}

GpuMeshPool::Claim* GpuMeshPool::Scoped(unsigned index, Asset::AssetScope scope) noexcept {
    for (auto& c : claims_)
        if (c.active && c.entry == index && SameScope(c.access.Scope(), scope) &&
            ledger_.tupleLedger.Valid(c.token))
            return &c;
    return nullptr;
}

const GpuMeshPool::Claim* GpuMeshPool::Scoped(unsigned index,
                                              Asset::AssetScope scope) const noexcept {
    for (const auto& c : claims_)
        if (c.active && c.entry == index && SameScope(c.access.Scope(), scope) &&
            ledger_.tupleLedger.Valid(c.token))
            return &c;
    return nullptr;
}

bool GpuMeshPool::FitsMesh(Asset::AssetId meshId, Asset::ContentKey meshKey) const noexcept {
    for (unsigned i = 0; i < 64; ++i)
        if (meshes_[i].active && meshes_[i].descriptor.id == meshId &&
            meshes_[i].descriptor.key == meshKey)
            return true;
    for (unsigned i = 0; i < 64; ++i)
        if (!meshes_[i].active)
            return true;
    return false;
}

Core::RuntimeResult GpuMeshPool::ProgressMesh(GpuResourceSlot& mesh, unsigned meshIndex,
                                              const Tuple* selection) {
    if (mesh.decoded) {
        if (selection) {
            const auto& ms = meshSections_[meshIndex];
            if (!ms.valid || ms.layoutRevision != selection->layoutRevision ||
                ms.slotCount != selection->slotCount ||
                ms.usedSlotMask != selection->usedSlotMask)
                return Fail(Core::RuntimeResultCode::DataInvalid);
        } else if (meshSections_[meshIndex].valid) {
            ctx_.stage = RenderObservationStage::Decode;
            return Fail(Core::RuntimeResultCode::Unsupported);
        }
        return Core::RuntimeResult::Success();
    }
    Asset::AssetRequestStatus payload{};
    auto r = ledger_.PollCpuPayload(mesh, payload);
    if (!r || payload.state != Asset::AssetRequestState::Ready)
        return r;
    ctx_.stage = RenderObservationStage::Upload;
    if (!selection) {
        ctx_.stage = RenderObservationStage::Decode;
        if (payload.payload->chunkCount != 2 || payload.payload->bytes.size < 12 ||
            ReadU32(payload.payload->bytes.data + 8) != 1) {
            return Fail(Core::RuntimeResultCode::Unsupported);
        }
        ctx_.stage = RenderObservationStage::Upload;
    }
    if (selection) {
        Asset::MeshSectionsView decoded{};
        auto secRes = Asset::DecodeMeshSections(*payload.payload, decoded);
        if (!secRes)
            return Fail(Core::RuntimeResultCode::DataInvalid);
        if (decoded.layoutRevision != selection->layoutRevision ||
            decoded.slotCount != selection->slotCount ||
            decoded.usedSlotMask != selection->usedSlotMask)
            return Fail(Core::RuntimeResultCode::DataInvalid);
        auto& ms = meshSections_[meshIndex];
        ms.valid = true;
        ms.layoutRevision = decoded.layoutRevision;
        ms.slotCount = decoded.slotCount;
        ms.usedSlotMask = decoded.usedSlotMask;
        ms.sectionCount = decoded.sectionCount;
        ms.sections = decoded.sections;
    }
    const auto& v = payload.payload->chunks[0];
    const auto& i = payload.payload->chunks[1];
    if ((v.stride != 32 && v.stride != 48) || v.count == 0 || i.count == 0 ||
        (i.stride != 2 && i.stride != 4)) {
        ctx_.stage = RenderObservationStage::Decode;
        return Fail(Core::RuntimeResultCode::DataInvalid);
    }
    std::array<float, 3> boundsMin{0.0F, 0.0F, 0.0F};
    std::array<float, 3> boundsMax{0.0F, 0.0F, 0.0F};
    const auto* vbytes = payload.payload->bytes.data + v.offset;
    for (std::uint32_t vi = 0; vi < v.count; ++vi) {
        float pos[3]{};
        std::memcpy(pos, vbytes + static_cast<std::size_t>(vi) * v.stride, sizeof(pos));
        if (!std::isfinite(pos[0]) || !std::isfinite(pos[1]) || !std::isfinite(pos[2])) {
            ctx_.stage = RenderObservationStage::Decode;
            return Fail(Core::RuntimeResultCode::DataInvalid);
        }
        if (vi == 0) {
            boundsMin = {pos[0], pos[1], pos[2]};
            boundsMax = {pos[0], pos[1], pos[2]};
        } else {
            for (int axis = 0; axis < 3; ++axis) {
                if (pos[axis] < boundsMin[axis])
                    boundsMin[axis] = pos[axis];
                if (pos[axis] > boundsMax[axis])
                    boundsMax[axis] = pos[axis];
            }
        }
    }
    std::array<RenderBackend::MeshSectionRange, Asset::kMaxMeshSections> ranges{};
    std::uint32_t rangeCount = 1;
    if (selection) {
        const auto& ms = meshSections_[meshIndex];
        rangeCount = ms.sectionCount;
        for (std::uint32_t s = 0; s < rangeCount; ++s) {
            ranges[s] = {ms.sections[s].firstIndex, ms.sections[s].indexCount,
                         ms.sections[s].slotIndex};
        }
    } else {
        ranges[0] = {0u, i.count, 0u};
    }
    if (!mesh.meshHandle.IsValid()) {
        RenderBackend::MeshUploadDesc desc{};
        desc.vertexData = vbytes;
        desc.vertexBytes = static_cast<std::size_t>(v.length);
        desc.vertexStride = v.stride;
        desc.vertexCount = v.count;
        desc.indexData = payload.payload->bytes.data + i.offset;
        desc.indexBytes = static_cast<std::size_t>(i.length);
        desc.indexStride = i.stride;
        desc.indexCount = i.count;
        desc.sections = ranges.data();
        desc.sectionCount = rangeCount;
        desc.boundsMin = boundsMin;
        desc.boundsMax = boundsMax;
        r = ctx_.resources.CreateMeshAsync(desc, mesh.meshHandle, mesh.upload);
        if (!r)
            return ctx_.IsFrameUploadDeferred(r) ? Core::RuntimeResult::Success() : r;
    }
    mesh.gpuBytes = v.length + i.length;
    mesh.indexCount = i.count;
    mesh.indexStride = i.stride;
    mesh.decoded = true;
    ledger_.ReleaseCpuPayload(mesh);
    return Core::RuntimeResult::Success();
}

bool GpuMeshPool::CanDrop(const Tuple& t) {
    if (t.mesh < 64 && meshes_[t.mesh].users == 1 && !ledger_.CancelResourceUpload(meshes_[t.mesh]))
        return false;
    if (!t.isSelection) {
        return texMatPool_.CanDropMaterial(t.material);
    }
    for (std::uint8_t u = 0; u < t.uniqueMaterialCount; ++u) {
        if (!texMatPool_.CanDropMaterial(t.uniqueMaterials[u]))
            return false;
    }
    return true;
}

void GpuMeshPool::DropMeshSlot(GpuResourceSlot& r) noexcept {
    ledger_.ReleaseCpuPayload(r);
    if (r.meshHandle.IsValid())
        ctx_.resources.DestroyMesh(r.meshHandle);
    r = {};
}

void GpuMeshPool::DropTuple(unsigned index) noexcept {
    auto& t = tuples_[index];
    if (t.mesh < 64 && !--meshes_[t.mesh].users) {
        meshSections_[t.mesh] = {};
        DropMeshSlot(meshes_[t.mesh]);
    }
    if (!t.isSelection) {
        texMatPool_.ReleaseMaterial(t.material);
    } else {
        for (std::uint8_t u = 0; u < t.uniqueMaterialCount; ++u)
            texMatPool_.ReleaseMaterial(t.uniqueMaterials[u]);
    }
    t = {};
}

void GpuMeshPool::AttributeFailure(const Tuple& t, const Asset::AssetId& matId) noexcept {
    ctx_.failingSlot = 0xFFFFFFFFu;
    ctx_.failingSection = 0xFFFFFFFFu;
    ctx_.failingMaterial = matId;
    if (!t.isSelection)
        return;
    for (std::uint32_t s = 0; s < t.slotCount; ++s) {
        if ((t.usedSlotMask & (1u << s)) != 0u && t.slotMaterials[s] == matId) {
            ctx_.failingSlot = s;
            break;
        }
    }
    if (ctx_.failingSlot < t.slotCount && meshSections_[t.mesh].valid) {
        const auto& ms = meshSections_[t.mesh];
        for (std::uint32_t sec = 0; sec < ms.sectionCount; ++sec) {
            if (ms.sections[sec].slotIndex == ctx_.failingSlot) {
                ctx_.failingSection = sec;
                break;
            }
        }
    }
}

Core::RuntimeResult GpuMeshPool::Progress(unsigned index, GpuContentView& out) {
    auto& t = tuples_[index];
    auto& mesh = meshes_[t.mesh];
    ctx_.failingSlot = 0xFFFFFFFFu;
    ctx_.failingSection = 0xFFFFFFFFu;
    ctx_.failingMaterial = {};
    if (!t.isSelection) {
        auto r = ProgressMesh(mesh, t.mesh, nullptr);
        if (r)
            r = texMatPool_.ProgressMaterial(t.material);
        if (r)
            r = texMatPool_.ProgressMaterialTextures(t.material);
        GpuContentView view{};
        bool pending = !mesh.decoded;
        if (r)
            r = ledger_.PollResourceUpload(mesh, pending);
        if (r)
            r = texMatPool_.PollMaterialTextureUploads(t.material, pending);
        if (r && !pending)
            r = texMatPool_.EnsureMaterialInstance(t.material);
        const auto& mat = texMatPool_.MaterialAt(t.material);
        if (r && !mat.materialInstance.IsValid())
            pending = true;
        if (r) {
            view.mesh = mesh.meshHandle;
            view.indexCount = mesh.indexCount;
            view.materialInstance = mat.materialInstance;
            if (!pending)
                view.state = GpuResidency::Resident;
            out = view;
        }
        t.observation = {
            r ? (pending ? RenderResidencyState::Loading : RenderResidencyState::Resident)
              : RenderResidencyState::Failed,
            r.Code(),
            ctx_.stage,
            ctx_.epoch,
            t.generation,
            ctx_.failingSlot,
            ctx_.failingSection,
            ctx_.failingMaterial};
        return r;
    }

    auto r = ProgressMesh(mesh, t.mesh, &t);
    bool pending = !mesh.decoded || !meshSections_[t.mesh].valid;
    for (std::uint8_t u = 0; u < t.uniqueMaterialCount && r; ++u) {
        const unsigned mi = t.uniqueMaterials[u];
        auto mr = texMatPool_.ProgressMaterial(mi);
        if (mr)
            mr = texMatPool_.ProgressMaterialTextures(mi);
        if (!mr) {
            if (!meshSections_[t.mesh].valid && !mesh.decoded &&
                mesh.error == Core::RuntimeResultCode::Success && mesh.demand.IsValid()) {
                pending = true;
            } else {
                r = mr;
                AttributeFailure(t, texMatPool_.MaterialAt(mi).descriptor.id);
                break;
            }
        }
    }
    if (r)
        r = ledger_.PollResourceUpload(mesh, pending);
    for (std::uint8_t u = 0; u < t.uniqueMaterialCount && r; ++u) {
        const unsigned mi = t.uniqueMaterials[u];
        r = texMatPool_.PollMaterialTextureUploads(mi, pending);
        if (!r) {
            AttributeFailure(t, texMatPool_.MaterialAt(mi).descriptor.id);
            break;
        }
        auto ir = texMatPool_.EnsureMaterialInstance(mi);
        if (!ir) {
            r = ir;
            AttributeFailure(t, texMatPool_.MaterialAt(mi).descriptor.id);
            break;
        }
        if (!texMatPool_.MaterialAt(mi).materialInstance.IsValid())
            pending = true;
    }
    if (r) {
        const auto& ms = meshSections_[t.mesh];
        GpuContentView view{};
        view.mesh = mesh.meshHandle;
        view.indexCount = mesh.indexCount;
        view.isSectioned = true;
        view.layoutRevision = t.layoutRevision;
        view.slotCount = t.slotCount;
        view.usedSlotMask = t.usedSlotMask;
        view.sectionCount = ms.sectionCount;
        view.slotMaterials = t.slotMaterialIdx;
        for (std::uint32_t s = 0; s < ms.sectionCount; ++s) {
            const auto& src = ms.sections[s];
            const auto& mat = texMatPool_.MaterialAt(t.slotMaterialIdx[src.slotIndex]);
            auto& dst = view.sections[s];
            dst.firstIndex = src.firstIndex;
            dst.indexCount = src.indexCount;
            dst.slotIndex = src.slotIndex;
            dst.materialResource = t.slotMaterialIdx[src.slotIndex];
            dst.materialInstance = mat.materialInstance;
        }
        if (!pending)
            view.state = GpuResidency::Resident;
        out = view;
    }
    t.observation = {
        r ? (pending ? RenderResidencyState::Loading : RenderResidencyState::Resident)
          : RenderResidencyState::Failed,
        r.Code(),
        ctx_.stage,
        ctx_.epoch,
        t.generation,
        ctx_.failingSlot,
        ctx_.failingSection,
        ctx_.failingMaterial};
    return r;
}

void GpuMeshPool::RetireCompleted(std::uint64_t completedSerial) noexcept {
    for (auto& c : claims_) {
        if (c.active && (ctx_.closing || !c.access.IsOpen())) {
            if (c.entry < 64) {
                auto& t = tuples_[c.entry];
                t.committedRefs = (t.committedRefs >= c.committedSelectionRefs)
                                      ? (t.committedRefs - c.committedSelectionRefs)
                                      : 0u;
                t.provisionalRefs = (t.provisionalRefs >= c.provisionalSelectionRefs)
                                        ? (t.provisionalRefs - c.provisionalSelectionRefs)
                                        : 0u;
            }
            for (auto& r : reservations_)
                if (r.active && (&claims_[r.claim] == &c))
                    r = {};
            auto tk = c.token;
            c = {};
            (void)ledger_.tupleLedger.ReleaseClaim(tk);
        }
    }
    for (unsigned i = 0; i < 64; ++i) {
        auto& t = tuples_[i];
        if (t.provisionalRefs > 0 && !ctx_.closing)
            continue;
        if (t.active && t.isSelection && t.committedRefs == 0 && t.provisionalRefs == 0 &&
            t.observation.state != RenderResidencyState::Resident &&
            ledger_.tupleLedger.Unused(i, UINT64_MAX))
            t.retiring = true;
        if (t.active && !t.isSelection && t.observation.state != RenderResidencyState::Resident &&
            ledger_.tupleLedger.Unused(i, UINT64_MAX))
            t.retiring = true;
        if (!t.active || !t.retiring || !ledger_.tupleLedger.Unused(i, completedSerial))
            continue;
        ledger_.tupleLedger.Retire(i);
        if (CanDrop(t) && ledger_.tupleLedger.ReleaseEntry(i, completedSerial))
            DropTuple(i);
    }
}

void GpuMeshPool::DropScope(Asset::AssetScope scope) noexcept {
    for (auto& c : claims_) {
        if (c.active && SameScope(c.access.Scope(), scope)) {
            if (c.entry < 64) {
                auto& t = tuples_[c.entry];
                t.committedRefs = (t.committedRefs >= c.committedSelectionRefs)
                                      ? (t.committedRefs - c.committedSelectionRefs)
                                      : 0u;
                t.provisionalRefs = (t.provisionalRefs >= c.provisionalSelectionRefs)
                                        ? (t.provisionalRefs - c.provisionalSelectionRefs)
                                        : 0u;
            }
            for (auto& r : reservations_)
                if (r.active && (&claims_[r.claim] == &c))
                    r = {};
            auto tk = c.token;
            c = {};
            (void)ledger_.tupleLedger.ReleaseClaim(tk);
        }
    }
}

void GpuMeshPool::Trim() noexcept {
    for (unsigned i = 0; i < 64; ++i)
        if (tuples_[i].active && tuples_[i].provisionalRefs == 0 &&
            ledger_.tupleLedger.Unused(i, UINT64_MAX))
            tuples_[i].retiring = true;
}

void GpuMeshPool::Close() noexcept {
    for (auto& t : tuples_)
        if (t.active)
            t.retiring = true;
}

Core::RuntimeResult GpuMeshPool::Ensure(RenderContent content, Asset::AssetAccess access,
                                        GpuContentView& out) {
    auto result = EnsureInternal(content, access, out);
    if (!result) {
        if (Find(content) == 64) {
            rejected_ = true;
            rejectedContent_ = content;
            rejection_ = {RenderResidencyState::Failed, result.Code(), ctx_.stage, ctx_.epoch};
        }
    }
    return result;
}

Core::RuntimeResult GpuMeshPool::EnsureInternal(RenderContent content, Asset::AssetAccess access,
                                                GpuContentView& out) {
    if (ctx_.owner != std::this_thread::get_id())
        return Fail(Core::RuntimeResultCode::ThreadViolation);
    ctx_.stage = RenderObservationStage::Admission;
    if (!content.IsValid() || !access.IsValid())
        return Fail(Core::RuntimeResultCode::InvalidArgument);
    if (!access.IsOpen())
        return Fail(Core::RuntimeResultCode::Cancelled);
    if (ctx_.closing || !ctx_.assets || ctx_.epoch != ctx_.resources.DeviceEpoch())
        return Fail(Core::RuntimeResultCode::Cancelled);
    auto cap = ctx_.resources.Capabilities();
    if (!cap.indexedDraws || !cap.texturesRGBA8 || !cap.samplers || !cap.materialTemplates ||
        !cap.trackedUploads)
        return Fail(Core::RuntimeResultCode::Unsupported);
    ctx_.RequestCollect();
    if (content.IsSelection()) {
        const unsigned index = Find(content);
        if (index == 64)
            return Fail(Core::RuntimeResultCode::NotFound);
        const auto& t = tuples_[index];
        if (!t.isSelection || t.retiring || t.committedRefs == 0)
            return Fail(Core::RuntimeResultCode::InvalidTransition);
        auto* c = Scoped(index, access.Scope());
        if (!c || c->committedSelectionRefs == 0)
            return Fail(Core::RuntimeResultCode::Cancelled);
        return Progress(index, out);
    }
    unsigned index = Find(content);
    if (index == 64) {
        for (unsigned i = 0; i < 64; ++i)
            if (!tuples_[i].active) {
                index = i;
                break;
            }
        if (index == 64) {
            ctx_.RequestTrim();
            for (unsigned i = 0; i < 64; ++i)
                if (!tuples_[i].active) {
                    index = i;
                    break;
                }
        }
        if (index == 64)
            return Fail(Core::RuntimeResultCode::CapacityExceeded);
    }
    auto& t = tuples_[index];
    if (!t.active && nextGeneration_ == UINT64_MAX)
        return Fail(Core::RuntimeResultCode::CapacityExceeded);
    if (t.retiring)
        return Fail(Core::RuntimeResultCode::CapacityExceeded);
    if (!Scoped(index, access.Scope())) {
        Claim* claim = nullptr;
        for (auto& c : claims_)
            if (!c.active) {
                claim = &c;
                break;
            }
        if (!claim)
            return Fail(Core::RuntimeResultCode::CapacityExceeded);
        ContentClaim token{};
        auto r = ledger_.tupleLedger.Claim(index, access.Scope(), token);
        if (!r)
            return r;
        claim->active = true;
        claim->entry = index;
        claim->access = access;
        claim->token = token;
        if (!t.active) {
            t.active = true;
            t.generation = nextGeneration_++;
            t.content = content;
            ctx_.stage = RenderObservationStage::CpuRequest;
            r = ledger_.AcquireResourceSlot(meshes_, content.mesh, Asset::kAssetTypeMesh, access,
                                            t.mesh);
            if (r)
                r = texMatPool_.AcquireMaterial(content.material, access, t.material);
            if (!r) {
                claim->active = false;
                (void)ledger_.tupleLedger.ReleaseClaim(claim->token);
                t.retiring = true;
                ctx_.RequestCollect();
                return r;
            }
            ledger_.tupleLedger.SetResource(index, ctx_.ownerStore);
            peak_ = std::max<std::uint64_t>(peak_, ActiveTupleCount());
        }
    }
    return Progress(index, out);
}

Core::RuntimeResult GpuMeshPool::Observe(RenderContent c, RenderResidencyObservation& out) const {
    if (ctx_.owner != std::this_thread::get_id())
        return Fail(Core::RuntimeResultCode::ThreadViolation);
    if (!c.IsValid())
        return Fail(Core::RuntimeResultCode::InvalidArgument);
    auto i = Find(c);
    RenderResidencyObservation result{};
    result.deviceEpoch = ctx_.resources.DeviceEpoch();
    if (ctx_.epoch != result.deviceEpoch)
        result.state = RenderResidencyState::Unavailable;
    else if (i < 64)
        result = tuples_[i].observation;
    else if (rejected_ && SameContent(c, rejectedContent_))
        result = rejection_;
    out = result;
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult GpuMeshPool::Observe(RenderContent c, Asset::AssetScope scope,
                                         RenderResidencyObservation& out) const {
    if (ctx_.owner != std::this_thread::get_id())
        return Fail(Core::RuntimeResultCode::ThreadViolation);
    auto i = Find(c);
    const auto* claim = i < 64 ? Scoped(i, scope) : nullptr;
    if (!claim || !claim->access.IsOpen()) {
        out = {};
        out.deviceEpoch = ctx_.resources.DeviceEpoch();
        return Core::RuntimeResult::Success();
    }
    return Observe(c, out);
}

Core::RuntimeResult GpuMeshPool::Pin(const RenderContent* contents,
                                     const Asset::AssetScope* scopes, std::size_t count,
                                     Asset::AssetScope packetScope, ContentPin& out) {
    if (ctx_.owner != std::this_thread::get_id())
        return Fail(Core::RuntimeResultCode::ThreadViolation);
    if (count > 64 || (count && (!contents || !scopes)))
        return Fail(Core::RuntimeResultCode::InvalidArgument);
    std::array<ContentClaim, 64> tokens{};
    for (std::size_t n = 0; n < count; ++n) {
        auto i = Find(contents[n]);
        auto* c = i < 64 ? Scoped(i, scopes[n]) : nullptr;
        if (!c || !c->access.IsOpen())
            return Fail(Core::RuntimeResultCode::Cancelled);
        tokens[n] = c->token;
    }
    return ledger_.tupleLedger.PinMany(tokens.data(), count, packetScope, out);
}

Core::RuntimeResult GpuMeshPool::EnsurePinned(RenderContent c, const ContentPin& pin,
                                              GpuContentView& out) {
    if (ctx_.owner != std::this_thread::get_id())
        return Fail(Core::RuntimeResultCode::ThreadViolation);
    auto i = Find(c);
    if (i == 64 || !ledger_.tupleLedger.Includes(pin, i) ||
        ctx_.epoch != ctx_.resources.DeviceEpoch())
        return Fail(Core::RuntimeResultCode::Cancelled);
    return Progress(i, out);
}

void GpuMeshPool::Reconcile(const RenderContent* contents, const Asset::AssetScope* scopes,
                            std::size_t count) noexcept {
    if (ctx_.owner != std::this_thread::get_id() || count > 64 || (count && (!contents || !scopes)))
        return;
    for (auto& claim : claims_) {
        if (claim.active) {
            if (claim.committedSelectionRefs || claim.provisionalSelectionRefs)
                continue;
            bool live = false;
            for (std::size_t i = 0; i < count; ++i) {
                if (SameScope(claim.access.Scope(), scopes[i]) &&
                    SameContent(tuples_[claim.entry].content, contents[i])) {
                    live = true;
                    break;
                }
            }
            if (!live) {
                claim.active = false;
                (void)ledger_.tupleLedger.ReleaseClaim(claim.token);
            }
        }
    }
    ctx_.RequestCollect();
}

Core::RuntimeResult GpuMeshPool::ReserveSelection(const GpuSelectionSpec& spec,
                                                  Asset::AssetAccess access,
                                                  RenderSelectionId& outSelection,
                                                  GpuSelectionTicket& outTicket) {
    if (ctx_.owner != std::this_thread::get_id())
        return Fail(Core::RuntimeResultCode::ThreadViolation);
    if (!access.IsValid())
        return Fail(Core::RuntimeResultCode::InvalidArgument);
    if (!access.IsOpen() || ctx_.closing || !ctx_.assets ||
        ctx_.epoch != ctx_.resources.DeviceEpoch())
        return Fail(Core::RuntimeResultCode::Cancelled);
    auto cap = ctx_.resources.Capabilities();
    if (!cap.indexedDraws || !cap.texturesRGBA8 || !cap.samplers || !cap.materialTemplates ||
        !cap.trackedUploads)
        return Fail(Core::RuntimeResultCode::Unsupported);
    if (!spec.mesh.IsValid() || !spec.meshKey.IsValid() ||
        spec.layoutRevision != Asset::kJetCook3MeshLayoutVersion || spec.slotCount == 0 ||
        spec.slotCount > Asset::kMaxMeshSlots || spec.usedSlotMask == 0 ||
        (spec.slotCount < 32 && (spec.usedSlotMask >> spec.slotCount) != 0u)) {
        return Fail(Core::RuntimeResultCode::InvalidArgument);
    }
    if (spec.layout &&
        (spec.layout->assetId != spec.mesh || spec.layout->contentKey != spec.meshKey ||
         spec.layout->layoutRevision != spec.layoutRevision ||
         spec.layout->slotCount != spec.slotCount ||
         spec.layout->usedSlotMask != spec.usedSlotMask)) {
        return Fail(Core::RuntimeResultCode::DataInvalid);
    }
    Asset::CookedPayloadDesc meshDesc{};
    if (auto mr = access.Descriptor(spec.mesh, meshDesc); !mr)
        return mr;
    if (meshDesc.ResolvedTypeId() != Asset::kAssetTypeMesh || meshDesc.key != spec.meshKey)
        return Fail(Core::RuntimeResultCode::DataInvalid);

    std::array<Asset::ContentKey, Asset::kMaxMeshSlots> matKeys{};
    std::array<Asset::AssetId, Asset::kMaxMeshSlots> uniqueIds{};
    std::array<Asset::ContentKey, Asset::kMaxMeshSlots> uniqueKeys{};
    unsigned uniqueCount = 0;
    for (std::uint32_t i = 0; i < spec.slotCount; ++i) {
        if ((spec.usedSlotMask & (1u << i)) == 0)
            continue;
        if (!spec.materials[i].IsValid())
            return Fail(Core::RuntimeResultCode::DataInvalid);
        Asset::CookedPayloadDesc matDesc{};
        auto mr = access.Descriptor(spec.materials[i], matDesc);
        if (!mr)
            return mr;
        if (matDesc.ResolvedTypeId() != Asset::kAssetTypeMaterial)
            return Fail(Core::RuntimeResultCode::DataInvalid);
        matKeys[i] = matDesc.key;
        bool seen = false;
        for (unsigned u = 0; u < uniqueCount; ++u) {
            if (uniqueIds[u] == spec.materials[i]) {
                if (uniqueKeys[u] != matDesc.key)
                    return Fail(Core::RuntimeResultCode::DataInvalid);
                seen = true;
                break;
            }
        }
        if (!seen) {
            uniqueIds[uniqueCount] = spec.materials[i];
            uniqueKeys[uniqueCount] = matDesc.key;
            ++uniqueCount;
        }
    }
    ctx_.RequestCollect();

    unsigned resIdx = 64;
    for (unsigned i = 0; i < 64; ++i)
        if (!reservations_[i].active) {
            resIdx = i;
            break;
        }
    if (resIdx == 64 || nextReservation_ == UINT64_MAX)
        return Fail(Core::RuntimeResultCode::CapacityExceeded);

    unsigned tupleIdx = 64;
    for (unsigned i = 0; i < 64; ++i) {
        const auto& t = tuples_[i];
        if (!t.active || t.retiring || !t.isSelection || t.selectionMesh != spec.mesh ||
            t.selectionMeshKey != spec.meshKey || t.layoutRevision != spec.layoutRevision ||
            t.slotCount != spec.slotCount || t.usedSlotMask != spec.usedSlotMask)
            continue;
        bool sameSlots = true;
        for (std::uint32_t slot = 0; slot < spec.slotCount; ++slot) {
            if ((spec.usedSlotMask & (1u << slot)) == 0)
                continue;
            if (t.slotMaterials[slot] != spec.materials[slot] ||
                t.slotMaterialKeys[slot] != matKeys[slot]) {
                sameSlots = false;
                break;
            }
        }
        if (sameSlots) {
            tupleIdx = i;
            break;
        }
    }

    const bool needNewTuple = (tupleIdx == 64);
    if (needNewTuple) {
        for (unsigned i = 0; i < 64; ++i)
            if (!tuples_[i].active) {
                tupleIdx = i;
                break;
            }
        if (tupleIdx == 64) {
            ctx_.RequestTrim();
            for (unsigned i = 0; i < 64; ++i)
                if (!tuples_[i].active) {
                    tupleIdx = i;
                    break;
                }
        }
        if (tupleIdx == 64 || nextGeneration_ == UINT64_MAX)
            return Fail(Core::RuntimeResultCode::CapacityExceeded);
    }

    unsigned claimIdx = 64;
    if (auto* existingClaim = Scoped(tupleIdx, access.Scope())) {
        claimIdx = static_cast<unsigned>(existingClaim - claims_.data());
    } else {
        for (unsigned i = 0; i < 64; ++i)
            if (!claims_[i].active) {
                claimIdx = i;
                break;
            }
    }
    if (claimIdx == 64) {
        ctx_.RequestTrim();
        for (unsigned i = 0; i < 64; ++i)
            if (!claims_[i].active) {
                claimIdx = i;
                break;
            }
    }
    if (claimIdx == 64)
        return Fail(Core::RuntimeResultCode::CapacityExceeded);

    if (needNewTuple) {
        auto fitsPools = [&]() -> bool {
            return FitsMesh(spec.mesh, spec.meshKey) &&
                   texMatPool_.FitsMaterials(uniqueIds, uniqueKeys, uniqueCount);
        };
        if (!fitsPools()) {
            ctx_.RequestTrim();
            if (!fitsPools())
                return Fail(Core::RuntimeResultCode::CapacityExceeded);
        }
    }

    const bool needNewClaim = !claims_[claimIdx].active;
    if (needNewClaim) {
        ContentClaim token{};
        auto r = ledger_.tupleLedger.Claim(tupleIdx, access.Scope(), token);
        if (!r)
            return r;
        auto& cl = claims_[claimIdx];
        cl = {};
        cl.active = true;
        cl.entry = tupleIdx;
        cl.access = access;
        cl.token = token;
    }

    auto& res = reservations_[resIdx];
    res = {};
    res.active = true;
    res.generation = nextReservation_++;
    res.tuple = tupleIdx;
    res.claim = claimIdx;
    res.access = access;
    res.provisionalTuple = needNewTuple;
    res.provisionalClaim = needNewClaim;

    const auto domain = reinterpret_cast<std::uintptr_t>(ctx_.ownerStore);
    auto& t = tuples_[tupleIdx];
    if (needNewTuple) {
        t = {};
        t.active = true;
        t.isSelection = true;
        t.generation = nextGeneration_++;
        const RenderSelectionId id{domain, tupleIdx, static_cast<std::uint32_t>(t.generation)};
        t.content = {{}, {}, id};
        t.layoutRevision = spec.layoutRevision;
        t.slotCount = spec.slotCount;
        t.usedSlotMask = spec.usedSlotMask;
        t.selectionMesh = spec.mesh;
        t.selectionMeshKey = spec.meshKey;
        t.slotMaterialIdx.fill(64);
        const auto mr = ledger_.AcquireResourceSlot(meshes_, spec.mesh, Asset::kAssetTypeMesh,
                                                    access, t.mesh, false);
        if (!mr) {
            if (needNewClaim) {
                auto tk = claims_[claimIdx].token;
                claims_[claimIdx] = {};
                (void)ledger_.tupleLedger.ReleaseClaim(tk);
            }
            t = {};
            res = {};
            return mr;
        }
        res.provisionalMesh = true;
        for (unsigned u = 0; u < uniqueCount; ++u) {
            unsigned matIdx = 64;
            const auto r = texMatPool_.AcquireMaterial(uniqueIds[u], access, matIdx, false);
            if (!r) {
                if (!--meshes_[t.mesh].users) {
                    meshSections_[t.mesh] = {};
                    DropMeshSlot(meshes_[t.mesh]);
                }
                for (unsigned p = 0; p < u; ++p)
                    texMatPool_.ReleaseMaterial(t.uniqueMaterials[p]);
                if (needNewClaim) {
                    auto tk = claims_[claimIdx].token;
                    claims_[claimIdx] = {};
                    (void)ledger_.tupleLedger.ReleaseClaim(tk);
                }
                t = {};
                res = {};
                return r;
            }
            t.uniqueMaterials[u] = static_cast<std::uint8_t>(matIdx);
            res.provisionalMaterials[u] = static_cast<std::uint8_t>(matIdx);
            ++t.uniqueMaterialCount;
            ++res.provisionalMaterialCount;
        }
        for (std::uint32_t slot = 0; slot < spec.slotCount; ++slot) {
            if ((spec.usedSlotMask & (1u << slot)) == 0)
                continue;
            t.slotMaterials[slot] = spec.materials[slot];
            t.slotMaterialKeys[slot] = matKeys[slot];
            for (unsigned u = 0; u < uniqueCount; ++u) {
                if (uniqueIds[u] == spec.materials[slot]) {
                    t.slotMaterialIdx[slot] = t.uniqueMaterials[u];
                    break;
                }
            }
        }
        t.observation = {RenderResidencyState::Loading, Core::RuntimeResultCode::Success,
                         RenderObservationStage::Admission, ctx_.epoch, t.generation};
        ledger_.tupleLedger.SetResource(tupleIdx, ctx_.ownerStore);
        peak_ = std::max<std::uint64_t>(peak_, ActiveTupleCount());
    }
    ++t.provisionalRefs;
    ++claims_[claimIdx].provisionalSelectionRefs;
    outSelection = t.content.selection;
    outTicket = {domain, tupleIdx, t.generation, res.generation};
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult GpuMeshPool::CommitSelection(GpuSelectionTicket ticket) {
    if (ctx_.owner != std::this_thread::get_id())
        return Fail(Core::RuntimeResultCode::ThreadViolation);
    if (!ticket.IsValid() || ticket.domain != reinterpret_cast<std::uintptr_t>(ctx_.ownerStore))
        return Fail(Core::RuntimeResultCode::InvalidArgument);
    Reservation* found = nullptr;
    for (auto& res : reservations_)
        if (res.active && res.generation == ticket.ticketGeneration && res.tuple == ticket.entry) {
            found = &res;
            break;
        }
    if (!found)
        return Fail(Core::RuntimeResultCode::NotFound);
    auto& t = tuples_[found->tuple];
    auto& cl = claims_[found->claim];
    if (!t.active || t.generation != ticket.entryGeneration)
        return Fail(Core::RuntimeResultCode::NotFound);
    if (t.provisionalRefs > 0)
        --t.provisionalRefs;
    ++t.committedRefs;
    if (cl.provisionalSelectionRefs > 0)
        --cl.provisionalSelectionRefs;
    ++cl.committedSelectionRefs;
    *found = {};
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult GpuMeshPool::CancelSelection(GpuSelectionTicket ticket) noexcept {
    if (ctx_.owner != std::this_thread::get_id())
        return Fail(Core::RuntimeResultCode::ThreadViolation);
    if (!ticket.IsValid() || ticket.domain != reinterpret_cast<std::uintptr_t>(ctx_.ownerStore))
        return Fail(Core::RuntimeResultCode::InvalidArgument);
    Reservation* found = nullptr;
    for (auto& res : reservations_)
        if (res.active && res.generation == ticket.ticketGeneration && res.tuple == ticket.entry) {
            found = &res;
            break;
        }
    if (!found)
        return Fail(Core::RuntimeResultCode::NotFound);
    auto& cl = claims_[found->claim];
    auto& t = tuples_[found->tuple];
    if (!t.active || t.generation != ticket.entryGeneration)
        return Fail(Core::RuntimeResultCode::NotFound);
    if (cl.provisionalSelectionRefs > 0)
        --cl.provisionalSelectionRefs;
    if (t.provisionalRefs > 0)
        --t.provisionalRefs;
    if (cl.active && cl.provisionalSelectionRefs == 0 && cl.committedSelectionRefs == 0) {
        auto tk = cl.token;
        cl = {};
        (void)ledger_.tupleLedger.ReleaseClaim(tk);
    }
    if (t.active && t.provisionalRefs == 0 && t.committedRefs == 0) {
        ledger_.tupleLedger.Retire(found->tuple);
        if (CanDrop(t) && ledger_.tupleLedger.ReleaseEntry(found->tuple, ctx_.CompletedSerial()))
            DropTuple(found->tuple);
        else
            t.retiring = true;
    }
    *found = {};
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult GpuMeshPool::ReleaseSelection(RenderSelectionId id,
                                                  Asset::AssetScope scope) noexcept {
    if (ctx_.owner != std::this_thread::get_id())
        return Fail(Core::RuntimeResultCode::ThreadViolation);
    if (!id.IsValid() || !scope.IsValid())
        return Fail(Core::RuntimeResultCode::InvalidArgument);
    const unsigned idx = Find({{}, {}, id});
    if (idx == 64)
        return Fail(Core::RuntimeResultCode::NotFound);
    auto* cl = Scoped(idx, scope);
    if (!cl || cl->committedSelectionRefs == 0)
        return Fail(Core::RuntimeResultCode::NotFound);
    --cl->committedSelectionRefs;
    auto& t = tuples_[idx];
    if (t.committedRefs > 0)
        --t.committedRefs;
    if (cl->committedSelectionRefs == 0 && cl->provisionalSelectionRefs == 0) {
        auto tk = cl->token;
        *cl = {};
        (void)ledger_.tupleLedger.ReleaseClaim(tk);
    }
    ctx_.RequestCollect();
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult GpuMeshPool::ReacquireSelection(RenderSelectionId id,
                                                    Asset::AssetAccess access,
                                                    GpuSelectionTicket& outTicket) {
    if (ctx_.owner != std::this_thread::get_id())
        return Fail(Core::RuntimeResultCode::ThreadViolation);
    if (!id.IsValid() || !access.IsValid())
        return Fail(Core::RuntimeResultCode::InvalidArgument);
    if (!access.IsOpen() || ctx_.closing || !ctx_.assets ||
        ctx_.epoch != ctx_.resources.DeviceEpoch())
        return Fail(Core::RuntimeResultCode::Cancelled);
    ctx_.RequestCollect();
    const unsigned tupleIdx = Find({{}, {}, id});
    if (tupleIdx == 64)
        return Fail(Core::RuntimeResultCode::NotFound);
    auto& t = tuples_[tupleIdx];
    if (!t.active || t.retiring || !t.isSelection)
        return Fail(Core::RuntimeResultCode::InvalidTransition);
    unsigned resIdx = 64;
    for (unsigned i = 0; i < 64; ++i)
        if (!reservations_[i].active) {
            resIdx = i;
            break;
        }
    if (resIdx == 64 || nextReservation_ == UINT64_MAX)
        return Fail(Core::RuntimeResultCode::CapacityExceeded);
    unsigned claimIdx = 64;
    bool newClaim = false;
    if (auto* existing = Scoped(tupleIdx, access.Scope())) {
        claimIdx = static_cast<unsigned>(existing - claims_.data());
    } else {
        for (unsigned i = 0; i < 64; ++i)
            if (!claims_[i].active) {
                claimIdx = i;
                break;
            }
        if (claimIdx == 64)
            return Fail(Core::RuntimeResultCode::CapacityExceeded);
        ContentClaim token{};
        auto r = ledger_.tupleLedger.Claim(tupleIdx, access.Scope(), token);
        if (!r)
            return r;
        auto& cl = claims_[claimIdx];
        cl = {};
        cl.active = true;
        cl.entry = tupleIdx;
        cl.access = access;
        cl.token = token;
        newClaim = true;
    }
    auto& res = reservations_[resIdx];
    res = {};
    res.active = true;
    res.generation = nextReservation_++;
    res.tuple = tupleIdx;
    res.claim = claimIdx;
    res.access = access;
    res.provisionalClaim = newClaim;
    ++t.provisionalRefs;
    ++claims_[claimIdx].provisionalSelectionRefs;
    outTicket = {reinterpret_cast<std::uintptr_t>(ctx_.ownerStore), tupleIdx, t.generation,
                 res.generation};
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult GpuMeshPool::DescribeSelection(RenderSelectionId id,
                                                   GpuSelectionInfo& out) const {
    if (ctx_.owner != std::this_thread::get_id())
        return Fail(Core::RuntimeResultCode::ThreadViolation);
    if (!id.IsValid())
        return Fail(Core::RuntimeResultCode::InvalidArgument);
    const unsigned idx = Find({{}, {}, id});
    if (idx == 64)
        return Fail(Core::RuntimeResultCode::NotFound);
    const auto& t = tuples_[idx];
    if (!t.isSelection)
        return Fail(Core::RuntimeResultCode::NotFound);
    GpuSelectionInfo info{};
    info.id = id;
    info.mesh = t.selectionMesh;
    info.meshKey = t.selectionMeshKey;
    info.meshResource = t.mesh;
    info.layoutRevision = t.layoutRevision;
    info.slotCount = t.slotCount;
    info.usedSlotMask = t.usedSlotMask;
    info.materialResources.fill(64);
    for (std::uint32_t i = 0; i < t.slotCount; ++i) {
        if ((t.usedSlotMask & (1u << i)) != 0) {
            info.materialIds[i] = t.slotMaterials[i];
            info.materialKeys[i] = t.slotMaterialKeys[i];
            info.materialResources[i] = t.slotMaterialIdx[i];
        }
    }
    info.observation = t.observation;
    info.observation.deviceEpoch = ctx_.resources.DeviceEpoch();
    if (ctx_.epoch != info.observation.deviceEpoch)
        info.observation.state = RenderResidencyState::Unavailable;
    out = info;
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult GpuMeshPool::DescribeSelection(RenderSelectionId id, Asset::AssetScope scope,
                                                   GpuSelectionInfo& out) const {
    if (ctx_.owner != std::this_thread::get_id())
        return Fail(Core::RuntimeResultCode::ThreadViolation);
    if (!id.IsValid() || !scope.IsValid())
        return Fail(Core::RuntimeResultCode::InvalidArgument);
    const unsigned idx = Find({{}, {}, id});
    if (idx == 64)
        return Fail(Core::RuntimeResultCode::NotFound);
    const auto* cl = Scoped(idx, scope);
    if (!cl || !cl->access.IsOpen())
        return Fail(Core::RuntimeResultCode::NotFound);
    return DescribeSelection(id, out);
}

void GpuMeshPool::FillStats(GpuContentStats& stats, std::uint64_t completedSerial) const noexcept {
    for (unsigned i = 0; i < 64; ++i) {
        if (tuples_[i].active) {
            ++stats.tuples;
            stats.heldUnclaimed += ledger_.tupleLedger.HeldWithoutClaim(i);
            stats.fencedUnclaimed += ledger_.tupleLedger.FenceWithoutClaim(i, completedSerial);
        }
    }
    for (const auto& m : meshes_)
        stats.meshes += m.active ? 1u : 0u;
    for (const auto& c : claims_)
        stats.claims += c.active ? 1u : 0u;
    stats.peakTuples = peak_;
}

void GpuMeshPool::FillRetentionEntries(GpuRetentionObservation& obs,
                                       std::uint64_t completed) const noexcept {
    for (unsigned i = 0; i < 64; ++i) {
        const auto& t = tuples_[i];
        if (!t.active)
            continue;
        GpuRetentionEntry item{};
        item.content = t.content;
        item.entryIndex = i;
        item.tupleGeneration = t.generation;
        item.completedFence = completed;
        std::uint32_t entryGen = 0, claims = 0, pins = 0;
        std::uint64_t fence = 0;
        bool retiring = false, ledgerActive = false;
        if (ledger_.tupleLedger.EntryInfo(i, entryGen, claims, pins, fence, retiring,
                                          ledgerActive)) {
            item.entryGeneration = entryGen;
            item.claims = claims;
            item.pins = pins;
            item.submittedFence = fence;
        }
        if (fence > obs.submittedWatermark)
            obs.submittedWatermark = fence;
        if (claims > 0 || t.committedRefs > 0 || t.provisionalRefs > 0)
            item.reasons |= static_cast<std::uint32_t>(GpuRetentionReason::ScopeClaim);
        if (pins > 0)
            item.reasons |= static_cast<std::uint32_t>(GpuRetentionReason::HeldPacket);
        if (fence > completed)
            item.reasons |= static_cast<std::uint32_t>(GpuRetentionReason::IncompleteFence);
        if (t.retiring || retiring)
            item.reasons |= static_cast<std::uint32_t>(GpuRetentionReason::Retiring);
        if (claims == 0 && pins == 0 && fence <= completed && !t.retiring && t.committedRefs == 0 &&
            t.provisionalRefs == 0)
            item.reasons |= static_cast<std::uint32_t>(GpuRetentionReason::ReusableCache);
        if (t.mesh < 64) {
            item.estimatedGpuBytes += meshes_[t.mesh].gpuBytes;
            item.resourceUsers += meshes_[t.mesh].users;
            if (meshes_[t.mesh].upload.IsValid())
                item.reasons |= static_cast<std::uint32_t>(GpuRetentionReason::PendingUpload);
        }
        if (!t.isSelection) {
            texMatPool_.AccumulateMaterialRetention(t.material, item.estimatedGpuBytes,
                                                    item.reasons);
        } else {
            for (std::uint8_t u = 0; u < t.uniqueMaterialCount; ++u) {
                texMatPool_.AccumulateMaterialRetention(t.uniqueMaterials[u],
                                                        item.estimatedGpuBytes, item.reasons);
            }
        }
        obs.reasons |= item.reasons;
        obs.entries[obs.entryCount++] = item;
    }
}

std::uint32_t GpuMeshPool::ActiveTupleCount() const noexcept {
    std::uint32_t count = 0;
    for (const auto& t : tuples_)
        count += t.active ? 1u : 0u;
    return count;
}

} // namespace JetEngine::RenderCore::Private
