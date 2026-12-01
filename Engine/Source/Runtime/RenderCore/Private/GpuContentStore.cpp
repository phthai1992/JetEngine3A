#include "GpuContentStore.h"
#include "MeshSections.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <thread>
namespace JetEngine::RenderCore {
namespace {
Core::RuntimeResult Fail(Core::RuntimeResultCode c) {
    return RenderBackend::BackendFailure(c, "RenderCore.Residency");
}
bool Same(Asset::AssetScope a, Asset::AssetScope b) {
    return a.domain == b.domain && a.index == b.index && a.generation == b.generation;
}
bool Same(RenderContent a, RenderContent b) {
    return a == b;
}
std::uint32_t U32(const std::uint8_t* p) {
    return std::uint32_t(p[0]) | (std::uint32_t(p[1]) << 8) | (std::uint32_t(p[2]) << 16) |
           (std::uint32_t(p[3]) << 24);
}
std::uint64_t U64(const std::uint8_t* p) {
    return U32(p) | (std::uint64_t(U32(p + 4)) << 32);
}
}
struct GpuContentStore::Impl {
    struct TemplateEntry {
        bool active = false;
        unsigned users = 0;
        Asset::ContentKey key{};
        Asset::AssetDemand demand{};
        RenderBackend::MaterialTemplateHandle handle{};
    };
    struct Resource {
        bool active = false, decoded = false;
        unsigned users = 0;
        Asset::CookedPayloadDesc descriptor{};
        Asset::AssetDemand demand{};
        RenderBackend::MeshHandle meshHandle{};
        RenderBackend::TextureHandle textureHandle{};
        RenderBackend::MaterialInstanceHandle materialInstance{};
        RenderBackend::UploadTicket upload{};
        std::array<unsigned, Asset::kCookedMaterialTextureSlots> textureIndices{64, 64, 64, 64, 64};
        unsigned templateIndex = Asset::kMaxMaterialPackages, indexCount = 0, indexStride = 2;
        Asset::CookedMaterialDesc materialDesc{};
        std::uint64_t gpuBytes = 0;
        Core::RuntimeResultCode error = Core::RuntimeResultCode::Success;
    };
    struct Tuple {
        bool active = false, retiring = false, isSelection = false;
        RenderContent content{};
        unsigned mesh = 64, material = 64;
        std::uint32_t layoutRevision = 0, slotCount = 0, usedSlotMask = 0;
        Asset::AssetId selectionMesh{};
        Asset::ContentKey selectionMeshKey{};
        std::array<Asset::AssetId, Asset::kMaxMeshSlots> slotMaterials{};
        std::array<Asset::ContentKey, Asset::kMaxMeshSlots> slotMaterialKeys{};
        std::array<std::uint8_t, Asset::kMaxMeshSlots> slotMaterialIdx{};
        std::uint8_t uniqueMaterialCount = 0;
        std::array<std::uint8_t, Asset::kMaxMeshSlots> uniqueMaterials{};
        std::uint32_t committedRefs = 0, provisionalRefs = 0;
        std::uint64_t generation = 0;
        RenderResidencyObservation observation{};
    };
    struct MeshSectionsData {
        bool valid = false;
        std::uint32_t layoutRevision = 0, slotCount = 0, usedSlotMask = 0, sectionCount = 0;
        std::array<Asset::MeshSectionDesc, Asset::kMaxMeshSections> sections{};
    };
    struct Claim {
        bool active = false;
        unsigned entry = 64;
        std::uint32_t committedSelectionRefs = 0, provisionalSelectionRefs = 0;
        Asset::AssetAccess access{};
        ContentClaim token{};
    };
    struct Reservation {
        bool active = false;
        std::uint64_t generation = 0;
        unsigned tuple = 64, claim = 64;
        Asset::AssetAccess access{};
        bool provisionalTuple = false, provisionalClaim = false, provisionalMesh = false;
        std::uint8_t provisionalMaterialCount = 0;
        std::array<std::uint8_t, Asset::kMaxMeshSlots> provisionalMaterials{};
    };
    struct EnvEntry {
        bool active = false, retiring = false, decoded = false, resident = false;
        Asset::CookedPayloadDesc descriptor{};
        Asset::AssetDemand demand{};
        RenderBackend::EnvironmentHandle handle{};
        RenderBackend::UploadTicket upload{};
        float defaultIntensityLux = 30000.0F;
        std::uint64_t gpuBytes = 0;
        Core::RuntimeResultCode error = Core::RuntimeResultCode::Success;
    };
    struct EnvClaim {
        bool active = false;
        unsigned entry = 16;
        Asset::AssetAccess access{};
        ContentClaim token{};
    };
    RenderBackend::IRenderResourceService& resources;
    const RenderBackend::IRenderDiagnostics* diagnostics = nullptr;
    Asset::AssetSessionService* assets = nullptr;
    Asset::AssetScope uploadScope{};
    std::uint64_t epoch = 0, peak = 0, nextGeneration = 1, nextReservation = 1;
    std::array<Resource, 64> meshes{}, materials{}, textures{};
    std::array<EnvEntry, 16> environments{};
    std::array<EnvClaim, 16> envClaims{};
    std::array<TemplateEntry, Asset::kMaxMaterialPackages> templates{};
    std::array<MeshSectionsData, 64> meshSections{};
    std::array<Tuple, 64> tuples{};
    std::array<Claim, 64> claims{};
    std::array<Reservation, 64> reservations{};
    ContentPinLedger ledger;
    ContentPinLedger envLedger;
    const std::thread::id owner = std::this_thread::get_id();
    bool collecting = false, closing = false;
    bool rejected = false;
    RenderContent rejectedContent{};
    RenderResidencyObservation rejection{};
    RenderObservationStage stage = RenderObservationStage::Admission;
    std::uint32_t failingSlot = 0xFFFFFFFFu, failingSection = 0xFFFFFFFFu;
    Asset::AssetId failingMaterial{};
    explicit Impl(RenderBackend::IRenderResourceService& r,
                  const RenderBackend::IRenderDiagnostics* d)
        : resources(r), diagnostics(d), epoch(r.DeviceEpoch()) {
    }
    Asset::AssetAccess UploadAccess() const {
        return assets ? assets->Access(uploadScope) : Asset::AssetAccess{};
    }
    std::uint64_t Completed() const {
        if (diagnostics) {
            RenderBackend::RenderResourceStats stats;
            if (diagnostics->QueryResourceStats(stats))
                return stats.completedSerial;
        }
        return resources.CompletedSubmissionSerial();
    }
    unsigned Find(RenderContent c) const {
        for (unsigned i = 0; i < 64; ++i)
            if (tuples[i].active && Same(tuples[i].content, c))
                return i;
        return 64;
    }
    Claim* Scoped(unsigned index, Asset::AssetScope scope) {
        for (auto& c : claims)
            if (c.active && c.entry == index && Same(c.access.Scope(), scope) &&
                ledger.Valid(c.token))
                return &c;
        return nullptr;
    }
    Core::RuntimeResult ResourceFor(std::array<Resource, 64>& pool, Asset::AssetId id,
                                    Asset::AssetKind kind, Asset::AssetAccess caller, unsigned& out,
                                    bool requestImmediately = true) {
        Asset::CookedPayloadDesc descriptor;
        auto r = caller.Descriptor(id, descriptor);
        if (!r)
            return r;
        if (descriptor.kind != kind)
            return Fail(Core::RuntimeResultCode::DataInvalid);
        for (unsigned i = 0; i < 64; ++i)
            if (pool[i].active && pool[i].descriptor.id == id &&
                pool[i].descriptor.key == descriptor.key) {
                ++pool[i].users;
                out = i;
                return Core::RuntimeResult::Success();
            }
        for (unsigned i = 0; i < 64; ++i)
            if (!pool[i].active) {
                auto& value = pool[i];
                value = {};
                value.active = true;
                value.users = 1;
                value.descriptor = descriptor;
                if (requestImmediately) {
                    r = UploadAccess().Request(id, value.demand);
                    if (!r) {
                        value = {};
                        return r;
                    }
                }
                out = i;
                return Core::RuntimeResult::Success();
            }
        return Fail(Core::RuntimeResultCode::CapacityExceeded);
    }
    Core::RuntimeResult TemplateFor(const Asset::ContentKey& key, unsigned& out) {
        for (unsigned i = 0; i < Asset::kMaxMaterialPackages; ++i) {
            if (templates[i].active && templates[i].key == key) {
                ++templates[i].users;
                out = i;
                return Core::RuntimeResult::Success();
            }
        }
        for (unsigned i = 0; i < Asset::kMaxMaterialPackages; ++i) {
            if (!templates[i].active) {
                auto& entry = templates[i];
                entry = {};
                entry.active = true;
                entry.users = 1;
                entry.key = key;
                out = i;
                return Core::RuntimeResult::Success();
            }
        }
        return Fail(Core::RuntimeResultCode::CapacityExceeded);
    }
    void ReleaseTemplate(unsigned idx) {
        if (idx >= Asset::kMaxMaterialPackages || !templates[idx].active)
            return;
        auto& entry = templates[idx];
        if (entry.users > 0 && --entry.users > 0)
            return;
        if (entry.demand.IsValid()) {
            (void)UploadAccess().ReleaseMaterialPackage(entry.demand);
            entry.demand = {};
        }
        if (entry.handle.IsValid()) {
            resources.DestroyMaterialTemplate(entry.handle);
            entry.handle = {};
        }
        entry = {};
    }
    Core::RuntimeResult EnsureRequested(Resource& r) {
        if (!r.decoded && !r.demand.IsValid() && r.error == Core::RuntimeResultCode::Success)
            return UploadAccess().Request(r.descriptor.id, r.demand);
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult Payload(Resource& r, Asset::AssetRequestStatus& out) {
        if (r.error != Core::RuntimeResultCode::Success)
            return Fail(r.error);
        auto req = EnsureRequested(r);
        if (!req)
            return req;
        stage = RenderObservationStage::CpuPoll;
        auto result = UploadAccess().Poll(r.demand, out);
        if (!result)
            return result;
        if (out.state == Asset::AssetRequestState::Failed ||
            out.state == Asset::AssetRequestState::Cancelled)
            return out.result ? Fail(Core::RuntimeResultCode::DataInvalid) : out.result;
        return result;
    }
    void ReleaseCpu(Resource& r) {
        if (r.demand.IsValid()) {
            (void)UploadAccess().Release(r.demand);
            r.demand = {};
        }
    }
    Core::RuntimeResult PollUploads(Resource& r, bool& pending) {
        stage = RenderObservationStage::UploadCompletion;
        if (r.upload.IsValid()) {
            RenderBackend::UploadStatus s;
            auto result = resources.PollUpload(r.upload, s);
            if (!result)
                return result;
            if (s.state == RenderBackend::UploadState::Pending) {
                pending = true;
                return Core::RuntimeResult::Success();
            }
            if (s.state != RenderBackend::UploadState::Completed)
                return s.result ? Fail(Core::RuntimeResultCode::GraphicsFailure) : s.result;
            result = resources.ReleaseUpload(r.upload);
            if (!result)
                return result;
            r.upload = {};
        }
        return Core::RuntimeResult::Success();
    }
    bool Cancelled(Resource& r) {
        if (r.upload.IsValid()) {
            (void)resources.CancelUpload(r.upload);
            RenderBackend::UploadStatus s;
            auto result = resources.PollUpload(r.upload, s);
            if (!result || s.state == RenderBackend::UploadState::Pending)
                return false;
            if (!resources.ReleaseUpload(r.upload))
                return false;
            r.upload = {};
        }
        return true;
    }
    Core::RuntimeResult Mesh(Resource& mesh, unsigned meshIndex, const Tuple* selection) {
        if (mesh.decoded) {
            if (selection) {
                const auto& ms = meshSections[meshIndex];
                if (!ms.valid || ms.layoutRevision != selection->layoutRevision ||
                    ms.slotCount != selection->slotCount ||
                    ms.usedSlotMask != selection->usedSlotMask)
                    return Fail(Core::RuntimeResultCode::DataInvalid);
            } else if (meshSections[meshIndex].valid) {
                stage = RenderObservationStage::Decode;
                return Fail(Core::RuntimeResultCode::Unsupported);
            }
            return Core::RuntimeResult::Success();
        }
        Asset::AssetRequestStatus payload;
        auto r = Payload(mesh, payload);
        if (!r || payload.state != Asset::AssetRequestState::Ready)
            return r;
        stage = RenderObservationStage::Upload;
        if (!selection) {
            stage = RenderObservationStage::Decode;
            if (payload.payload->chunkCount != 2 || payload.payload->bytes.size < 12 ||
                U32(payload.payload->bytes.data + 8) != 1) {
                return Fail(Core::RuntimeResultCode::Unsupported);
            }
            stage = RenderObservationStage::Upload;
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
            auto& ms = meshSections[meshIndex];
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
            stage = RenderObservationStage::Decode;
            return Fail(Core::RuntimeResultCode::DataInvalid);
        }
        std::array<float, 3> boundsMin{0.0F, 0.0F, 0.0F};
        std::array<float, 3> boundsMax{0.0F, 0.0F, 0.0F};
        const auto* vbytes = payload.payload->bytes.data + v.offset;
        for (std::uint32_t vi = 0; vi < v.count; ++vi) {
            float pos[3]{};
            std::memcpy(pos, vbytes + static_cast<std::size_t>(vi) * v.stride, sizeof(pos));
            if (!std::isfinite(pos[0]) || !std::isfinite(pos[1]) || !std::isfinite(pos[2])) {
                stage = RenderObservationStage::Decode;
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
            const auto& ms = meshSections[meshIndex];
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
            r = resources.CreateMeshAsync(desc, mesh.meshHandle, mesh.upload);
            if (!r)
                return IsFrameUploadDeferred(r) ? Core::RuntimeResult::Success() : r;
        }
        mesh.gpuBytes = v.length + i.length;
        mesh.indexCount = i.count;
        mesh.indexStride = i.stride;
        mesh.decoded = true;
        ReleaseCpu(mesh);
        return Core::RuntimeResult::Success();
    }
    bool IsFrameUploadDeferred(const Core::RuntimeResult& r) const noexcept {
        if (r.Code() != Core::RuntimeResultCode::CapacityExceeded || !diagnostics)
            return false;
        if (r.Stage().find("FrameUploadBudget") == std::string::npos)
            return false;
        RenderBackend::RenderResourceStats stats{};
        return diagnostics->QueryResourceStats(stats) && stats.uploadBytesThisFrame > 0;
    }
    Core::RuntimeResult Texture(Resource& texture) {
        if (texture.decoded)
            return Core::RuntimeResult::Success();
        Asset::AssetRequestStatus payload;
        auto r = Payload(texture, payload);
        if (!r || payload.state != Asset::AssetRequestState::Ready)
            return r;
        stage = RenderObservationStage::Upload;
        const auto* data = payload.payload->bytes.data + payload.payload->chunks[0].offset;
        RenderBackend::Texture2DDesc desc{};
        desc.width = U32(data);
        desc.height = U32(data + 4);
        desc.mipCount = U32(data + 8);
        desc.srgb = U32(data + 16) != 0;
        std::array<RenderBackend::TextureMipData, RenderBackend::kMaxTextureMips> mips{};
        if (desc.mipCount == 0 || desc.mipCount > RenderBackend::kMaxTextureMips)
            return Fail(Core::RuntimeResultCode::Unsupported);
        std::uint64_t texBytes = 0;
        for (unsigned i = 0; i < desc.mipCount; ++i) {
            const auto& c = payload.payload->chunks[i + 1];
            mips[i] = {payload.payload->bytes.data + c.offset, static_cast<std::size_t>(c.length),
                       c.stride};
            texBytes += c.length;
        }
        desc.mips = mips.data();
        if (!texture.textureHandle.IsValid()) {
            r = resources.CreateTexture2DAsync(desc, texture.textureHandle, texture.upload);
            if (!r)
                return IsFrameUploadDeferred(r) ? Core::RuntimeResult::Success() : r;
        }
        texture.gpuBytes = texBytes;
        texture.decoded = true;
        ReleaseCpu(texture);
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult Material(Resource& material) {
        if (material.decoded)
            return Core::RuntimeResult::Success();
        Asset::AssetRequestStatus payload;
        auto r = Payload(material, payload);
        if (!r || payload.state != Asset::AssetRequestState::Ready)
            return r;
        stage = RenderObservationStage::Decode;
        Asset::CookedMaterialDesc desc{};
        if (!Asset::DecodeCookedMaterial(*payload.payload, desc))
            return Fail(Core::RuntimeResultCode::Unsupported);
        const auto variant = static_cast<std::uint32_t>(desc.templateKind);
        const Asset::ContentKey pkgKey = desc.templateKey;
        for (std::size_t slot = 0; slot < Asset::kCookedMaterialTextureSlots; ++slot) {
            if ((desc.textureMask & (1u << slot)) != 0u && material.textureIndices[slot] == 64) {
                r = ResourceFor(textures, desc.textures[slot], Asset::AssetKind::Texture,
                                UploadAccess(), material.textureIndices[slot]);
                if (!r)
                    return r;
            }
        }
        Asset::CookedMaterialPackageDesc pkgDesc{};
        if (UploadAccess().MaterialPackage(pkgKey, pkgDesc)) {
            if (pkgDesc.materialVariant != variant || pkgDesc.layoutVersion != 1)
                return Fail(Core::RuntimeResultCode::DataInvalid);
            if (material.templateIndex == Asset::kMaxMaterialPackages) {
                r = TemplateFor(pkgKey, material.templateIndex);
                if (!r)
                    return r;
            }
            auto& tmpl = templates[material.templateIndex];
            if (!tmpl.handle.IsValid()) {
                if (!tmpl.demand.IsValid()) {
                    r = UploadAccess().RequestMaterialPackage(pkgKey, tmpl.demand);
                    if (!r)
                        return r;
                }
                Asset::MaterialPackageStatus pkgStatus{};
                stage = RenderObservationStage::CpuPoll;
                r = UploadAccess().PollMaterialPackage(tmpl.demand, pkgStatus);
                if (!r)
                    return r;
                if (pkgStatus.state == Asset::AssetRequestState::Pending)
                    return Core::RuntimeResult::Success();
                if (pkgStatus.state != Asset::AssetRequestState::Ready) {
                    return pkgStatus.result ? Fail(Core::RuntimeResultCode::DataInvalid)
                                            : pkgStatus.result;
                }
                stage = RenderObservationStage::Pipeline;
                r = resources.CreateMaterialTemplate(pkgStatus.bytes.data, pkgStatus.bytes.size,
                                                     tmpl.handle);
                if (!r)
                    return r;
                (void)UploadAccess().ReleaseMaterialPackage(tmpl.demand);
                tmpl.demand = {};
            }
        } else {
            Asset::CookedShaderVariant shader{};
            r = UploadAccess().Shader(pkgKey, shader);
            if (!r)
                return r;
            if (shader.variant != variant || shader.layoutVersion != 1 || !shader.vertex ||
                !shader.fragment || (desc.version == 1 && shader.layoutKey != variant))
                return Fail(Core::RuntimeResultCode::DataInvalid);
            if (material.templateIndex == Asset::kMaxMaterialPackages) {
                r = TemplateFor(pkgKey, material.templateIndex);
                if (!r)
                    return r;
            }
            auto& tmpl = templates[material.templateIndex];
            if (!tmpl.handle.IsValid()) {
                stage = RenderObservationStage::Pipeline;
                const std::array<std::uint8_t, 8> synthetic{
                    'J', 'E', 'T', 'M', 'A', 'T', static_cast<std::uint8_t>(variant), 1};
                r = resources.CreateMaterialTemplate(synthetic.data(), synthetic.size(),
                                                     tmpl.handle);
                if (!r)
                    return r;
            }
        }
        material.materialDesc = desc;
        material.decoded = true;
        ReleaseCpu(material);
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult EnsureMaterialInstance(Resource& material) {
        if (material.materialInstance.IsValid())
            return Core::RuntimeResult::Success();
        if (!material.decoded || material.templateIndex >= Asset::kMaxMaterialPackages)
            return Core::RuntimeResult::Success();
        const auto tmpl = templates[material.templateIndex].handle;
        if (!tmpl.IsValid())
            return Core::RuntimeResult::Success();
        stage = RenderObservationStage::Bindings;
        const auto& desc = material.materialDesc;
        if (desc.templateKind == Asset::MaterialTemplateKind::UnlitColor) {
            return resources.CreateMaterialInstance(tmpl, nullptr, 0, material.materialInstance);
        }
        if (desc.templateKind == Asset::MaterialTemplateKind::UnlitTextured) {
            const unsigned ti = material.textureIndices[0];
            if (ti >= 64 || !textures[ti].decoded || !textures[ti].textureHandle.IsValid() ||
                textures[ti].upload.IsValid()) {
                return Core::RuntimeResult::Success();
            }
            const auto param = RenderBackend::MaterialParamValue::MakeTexture2D(
                "baseTexture", textures[ti].textureHandle, RenderBackend::SamplerDesc{});
            return resources.CreateMaterialInstance(tmpl, &param, 1, material.materialInstance);
        }

        // StandardPbrOpaque / StandardPbrMasked / StandardPbrTransparent
        for (std::size_t slot = 0; slot < Asset::kCookedMaterialTextureSlots; ++slot) {
            if ((desc.textureMask & (1u << slot)) == 0u)
                continue;
            const unsigned ti = material.textureIndices[slot];
            if (ti >= 64 || !textures[ti].decoded || !textures[ti].textureHandle.IsValid() ||
                textures[ti].upload.IsValid()) {
                return Core::RuntimeResult::Success();
            }
        }

        std::array<RenderBackend::MaterialParamValue, 11> params{};
        std::size_t paramCount = 0;
        params[paramCount++] = RenderBackend::MaterialParamValue::MakeVec4(
            "baseColorFactor",
            {desc.baseColorFactor[0], desc.baseColorFactor[1], desc.baseColorFactor[2],
             desc.baseColorFactor[3]});
        params[paramCount++] = RenderBackend::MaterialParamValue::MakeVec3(
            "emissiveFactor",
            {desc.emissiveFactor[0], desc.emissiveFactor[1], desc.emissiveFactor[2]});
        params[paramCount++] =
            RenderBackend::MaterialParamValue::MakeFloat("metallicFactor", desc.metallicFactor);
        params[paramCount++] =
            RenderBackend::MaterialParamValue::MakeFloat("roughnessFactor", desc.roughnessFactor);
        params[paramCount++] =
            RenderBackend::MaterialParamValue::MakeFloat("normalScale", desc.normalScale);
        params[paramCount++] = RenderBackend::MaterialParamValue::MakeFloat(
            "occlusionStrength", desc.occlusionStrength);

        constexpr std::array<const char*, Asset::kCookedMaterialTextureSlots> kPbrMapNames{
            "baseColorMap", "metallicRoughnessMap", "normalMap", "occlusionMap", "emissiveMap"};
        for (std::size_t slot = 0; slot < Asset::kCookedMaterialTextureSlots; ++slot) {
            if ((desc.textureMask & (1u << slot)) == 0u)
                continue;
            const unsigned ti = material.textureIndices[slot];
            params[paramCount++] = RenderBackend::MaterialParamValue::MakeTexture2D(
                kPbrMapNames[slot], textures[ti].textureHandle, RenderBackend::SamplerDesc{});
        }
        const RenderBackend::MaterialInstanceOptions options{desc.alphaCutoff, desc.doubleSided};
        return resources.CreateMaterialInstance(tmpl, params.data(), paramCount, options,
                                                material.materialInstance);
    }
    bool CanDrop(const Tuple& t) {
        if (t.mesh < 64 && meshes[t.mesh].users == 1 && !Cancelled(meshes[t.mesh]))
            return false;
        auto canDropMaterialTextures = [&](Resource& m) -> bool {
            for (unsigned ti : m.textureIndices) {
                if (ti < 64 && textures[ti].users == 1 && !Cancelled(textures[ti]))
                    return false;
            }
            return true;
        };
        if (!t.isSelection) {
            if (t.material < 64 && materials[t.material].users == 1) {
                if (!canDropMaterialTextures(materials[t.material]))
                    return false;
            }
            return true;
        }
        for (std::uint8_t u = 0; u < t.uniqueMaterialCount; ++u) {
            const unsigned mi = t.uniqueMaterials[u];
            if (mi < 64 && materials[mi].users == 1) {
                if (!canDropMaterialTextures(materials[mi]))
                    return false;
            }
        }
        return true;
    }
    void DropResource(Resource& r) {
        ReleaseCpu(r);
        if (r.meshHandle.IsValid())
            resources.DestroyMesh(r.meshHandle);
        if (r.textureHandle.IsValid())
            resources.DestroyTexture2D(r.textureHandle);
        if (r.materialInstance.IsValid())
            resources.DestroyMaterialInstance(r.materialInstance);
        if (r.templateIndex < Asset::kMaxMaterialPackages)
            ReleaseTemplate(r.templateIndex);
        r = {};
    }
    void Drop(unsigned index) {
        auto& t = tuples[index];
        if (t.mesh < 64 && !--meshes[t.mesh].users) {
            meshSections[t.mesh] = {};
            DropResource(meshes[t.mesh]);
        }
        auto dropMaterialTextures = [&](Resource& material) {
            for (unsigned ti : material.textureIndices) {
                if (ti < 64 && !--textures[ti].users)
                    DropResource(textures[ti]);
            }
        };
        if (!t.isSelection) {
            if (t.material < 64 && !--materials[t.material].users) {
                auto& material = materials[t.material];
                dropMaterialTextures(material);
                DropResource(material);
            }
        } else {
            for (std::uint8_t u = 0; u < t.uniqueMaterialCount; ++u) {
                const unsigned mi = t.uniqueMaterials[u];
                if (mi < 64 && !--materials[mi].users) {
                    auto& material = materials[mi];
                    dropMaterialTextures(material);
                    DropResource(material);
                }
            }
        }
        t = {};
    }
    unsigned FindEnv(Asset::AssetId id) const noexcept {
        for (unsigned i = 0; i < 16; ++i) {
            if (environments[i].active && environments[i].descriptor.id == id)
                return i;
        }
        return 16;
    }
    EnvClaim* ScopedEnv(unsigned index, Asset::AssetScope scope) noexcept {
        for (auto& c : envClaims) {
            if (c.active && c.entry == index && Same(c.access.Scope(), scope))
                return &c;
        }
        return nullptr;
    }
    void ReleaseEnvCpu(EnvEntry& e) noexcept {
        if (e.demand.IsValid()) {
            (void)UploadAccess().Release(e.demand);
            e.demand = {};
        }
    }
    bool EnvCancelled(EnvEntry& e) {
        if (!e.upload.IsValid())
            return true;
        RenderBackend::UploadStatus s{};
        if (!resources.PollUpload(e.upload, s))
            return false;
        if (s.state == RenderBackend::UploadState::Pending) {
            if (!resources.CancelUpload(e.upload) || !resources.PollUpload(e.upload, s) ||
                s.state == RenderBackend::UploadState::Pending)
                return false;
        }
        (void)resources.ReleaseUpload(e.upload);
        e.upload = {};
        return true;
    }
    void DropEnv(unsigned index) noexcept {
        auto& e = environments[index];
        ReleaseEnvCpu(e);
        if (e.handle.IsValid())
            resources.DestroyEnvironment(e.handle);
        e = {};
    }
    Core::RuntimeResult ProgressEnv(unsigned index, GpuEnvironmentView& out) {
        auto& e = environments[index];
        out = {};
        if (e.error != Core::RuntimeResultCode::Success) {
            return Fail(e.error);
        }
        if (e.resident && e.handle.IsValid()) {
            out.state = GpuResidency::Resident;
            out.environment = e.handle;
            out.defaultIntensityLux = e.defaultIntensityLux;
            return Core::RuntimeResult::Success();
        }
        if (e.upload.IsValid()) {
            RenderBackend::UploadStatus s{};
            auto pr = resources.PollUpload(e.upload, s);
            if (!pr) {
                e.error = pr.Code();
                return pr;
            }
            if (s.state == RenderBackend::UploadState::Pending) {
                out.state = GpuResidency::Loading;
                return Core::RuntimeResult::Success();
            }
            (void)resources.ReleaseUpload(e.upload);
            e.upload = {};
            if (s.state == RenderBackend::UploadState::Completed) {
                e.resident = true;
                out.state = GpuResidency::Resident;
                out.environment = e.handle;
                out.defaultIntensityLux = e.defaultIntensityLux;
                return Core::RuntimeResult::Success();
            }
            e.error = s.result ? Core::RuntimeResultCode::GraphicsFailure : s.result.Code();
            return Fail(e.error);
        }
        if (!e.demand.IsValid()) {
            if (!assets)
                return Fail(Core::RuntimeResultCode::Cancelled);
            auto req = UploadAccess().Request(e.descriptor.id, e.demand);
            if (!req) {
                e.error = req.Code();
                return req;
            }
        }
        Asset::AssetRequestStatus st{};
        auto pr = UploadAccess().Poll(e.demand, st);
        if (!pr) {
            e.error = pr.Code();
            return pr;
        }
        if (st.state != Asset::AssetRequestState::Ready) {
            if (st.state == Asset::AssetRequestState::Failed ||
                st.state == Asset::AssetRequestState::Cancelled) {
                ReleaseEnvCpu(e);
                e.error = st.result ? Core::RuntimeResultCode::DataInvalid : st.result.Code();
                return Fail(e.error);
            }
            out.state = GpuResidency::Loading;
            return Core::RuntimeResult::Success();
        }
        if (!st.payload) {
            ReleaseEnvCpu(e);
            e.error = Core::RuntimeResultCode::DataInvalid;
            return Fail(e.error);
        }
        Asset::CookedEnvironmentDesc cooked{};
        auto dr = Asset::DecodeCookedEnvironment(*st.payload, cooked);
        if (!dr) {
            ReleaseEnvCpu(e);
            e.error = dr.Code();
            return dr;
        }
        std::array<RenderBackend::CubemapFaceMipData, 16 * 6> iblFaces{};
        if (cooked.iblMipCount == 0 || cooked.iblMipCount > 16u) {
            ReleaseEnvCpu(e);
            e.error = Core::RuntimeResultCode::DataInvalid;
            return Fail(e.error);
        }
        std::size_t iblOff = 0;
        for (std::uint32_t m = 0; m < cooked.iblMipCount; ++m) {
            const std::uint32_t dim = std::max<std::uint32_t>(1u, cooked.iblSize >> m);
            const std::uint32_t rowBytes = dim * 4u;
            const std::size_t faceBytes = std::size_t(rowBytes) * dim;
            for (std::uint32_t f = 0; f < 6u; ++f) {
                iblFaces[m * 6u + f] = {cooked.iblMips.data + iblOff, faceBytes, rowBytes};
                iblOff += faceBytes;
            }
        }
        std::array<RenderBackend::CubemapFaceMipData, 6> skyFaces{};
        const std::uint32_t skyRow = cooked.skyboxSize * 4u;
        const std::size_t skyFaceBytes = std::size_t(skyRow) * cooked.skyboxSize;
        for (std::uint32_t f = 0; f < 6u; ++f) {
            skyFaces[f] = {cooked.skybox.data + f * skyFaceBytes, skyFaceBytes, skyRow};
        }
        RenderBackend::EnvironmentUploadDesc uploadDesc{};
        uploadDesc.format = RenderBackend::CubemapPixelFormat::R11G11B10F;
        uploadDesc.iblSize = cooked.iblSize;
        uploadDesc.iblMipCount = cooked.iblMipCount;
        uploadDesc.iblFaceMips = iblFaces.data();
        uploadDesc.skyboxSize = cooked.skyboxSize;
        uploadDesc.skyboxFaces = skyFaces.data();
        uploadDesc.defaultIntensityLux = cooked.defaultIntensityLux;
        for (std::size_t i = 0; i < 9; ++i) {
            uploadDesc.sh3Irradiance[i] =
                Math::Vec3(cooked.sh3Irradiance[i][0], cooked.sh3Irradiance[i][1],
                           cooked.sh3Irradiance[i][2]);
        }
        auto cr = resources.CreateEnvironmentAsync(uploadDesc, e.handle, e.upload);
        if (!cr) {
            if (IsFrameUploadDeferred(cr)) {
                out.state = GpuResidency::Loading;
                return Core::RuntimeResult::Success();
            }
            ReleaseEnvCpu(e);
            e.error = cr.Code();
            return cr;
        }
        e.defaultIntensityLux = cooked.defaultIntensityLux;
        e.gpuBytes = cooked.iblMips.size + cooked.skybox.size;
        e.decoded = true;
        ReleaseEnvCpu(e);

        RenderBackend::UploadStatus us{};
        if (resources.PollUpload(e.upload, us) &&
            us.state == RenderBackend::UploadState::Completed) {
            (void)resources.ReleaseUpload(e.upload);
            e.upload = {};
            e.resident = true;
            out.state = GpuResidency::Resident;
            out.environment = e.handle;
            out.defaultIntensityLux = e.defaultIntensityLux;
            return Core::RuntimeResult::Success();
        }
        out.state = GpuResidency::Loading;
        return Core::RuntimeResult::Success();
    }
    void AttributeFailure(const Tuple& t, const Asset::AssetId& matId) noexcept {
        failingSlot = 0xFFFFFFFFu;
        failingSection = 0xFFFFFFFFu;
        failingMaterial = matId;
        if (!t.isSelection)
            return;
        for (std::uint32_t s = 0; s < t.slotCount; ++s) {
            if ((t.usedSlotMask & (1u << s)) != 0u && t.slotMaterials[s] == matId) {
                failingSlot = s;
                break;
            }
        }
        if (failingSlot < t.slotCount && meshSections[t.mesh].valid) {
            const auto& ms = meshSections[t.mesh];
            for (std::uint32_t sec = 0; sec < ms.sectionCount; ++sec) {
                if (ms.sections[sec].slotIndex == failingSlot) {
                    failingSection = sec;
                    break;
                }
            }
        }
    }
    Core::RuntimeResult Progress(unsigned index, GpuContentView& out) {
        auto& t = tuples[index];
        auto& mesh = meshes[t.mesh];
        failingSlot = 0xFFFFFFFFu;
        failingSection = 0xFFFFFFFFu;
        failingMaterial = {};
        if (!t.isSelection) {
            auto& material = materials[t.material];
            auto r = Mesh(mesh, t.mesh, nullptr);
            if (r)
                r = Material(material);
            if (r && material.decoded) {
                for (unsigned ti : material.textureIndices) {
                    if (ti < 64 && r)
                        r = Texture(textures[ti]);
                }
            }
            GpuContentView view;
            bool pending = !mesh.decoded || !material.decoded;
            for (unsigned ti : material.textureIndices) {
                if (ti < 64 && !textures[ti].decoded)
                    pending = true;
            }
            if (r)
                r = PollUploads(mesh, pending);
            for (unsigned ti : material.textureIndices) {
                if (r && ti < 64)
                    r = PollUploads(textures[ti], pending);
            }
            if (r && !pending)
                r = EnsureMaterialInstance(material);
            if (r && !material.materialInstance.IsValid())
                pending = true;
            if (r) {
                view.mesh = mesh.meshHandle;
                view.indexCount = mesh.indexCount;
                view.materialInstance = material.materialInstance;
                if (!pending)
                    view.state = GpuResidency::Resident;
                out = view;
            }
            t.observation = {
                r ? (pending ? RenderResidencyState::Loading : RenderResidencyState::Resident)
                  : RenderResidencyState::Failed,
                r.Code(),
                stage,
                epoch,
                t.generation,
                failingSlot,
                failingSection,
                failingMaterial};
            return r;
        }
        auto r = Mesh(mesh, t.mesh, &t);
        bool pending = !mesh.decoded || !meshSections[t.mesh].valid;
        for (std::uint8_t u = 0; u < t.uniqueMaterialCount && r; ++u) {
            auto& mat = materials[t.uniqueMaterials[u]];
            auto mr = Material(mat);
            if (mr && mat.decoded) {
                for (unsigned ti : mat.textureIndices) {
                    if (ti < 64 && mr)
                        mr = Texture(textures[ti]);
                }
            }
            if (!mr) {
                if (!meshSections[t.mesh].valid && !mesh.decoded &&
                    mesh.error == Core::RuntimeResultCode::Success && mesh.demand.IsValid()) {
                    pending = true;
                } else {
                    r = mr;
                    AttributeFailure(t, mat.descriptor.id);
                    break;
                }
            }
        }
        if (r)
            r = PollUploads(mesh, pending);
        for (std::uint8_t u = 0; u < t.uniqueMaterialCount && r; ++u) {
            auto& mat = materials[t.uniqueMaterials[u]];
            if (!mat.decoded)
                pending = true;
            for (unsigned ti : mat.textureIndices) {
                if (ti < 64 && !textures[ti].decoded)
                    pending = true;
                if (ti < 64 && r) {
                    r = PollUploads(textures[ti], pending);
                    if (!r) {
                        AttributeFailure(t, mat.descriptor.id);
                        break;
                    }
                }
            }
            if (r) {
                auto ir = EnsureMaterialInstance(mat);
                if (!ir) {
                    r = ir;
                    AttributeFailure(t, mat.descriptor.id);
                    break;
                }
                if (!mat.materialInstance.IsValid())
                    pending = true;
            }
        }
        if (r) {
            const auto& ms = meshSections[t.mesh];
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
                const auto& mat = materials[t.slotMaterialIdx[src.slotIndex]];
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
            stage,
            epoch,
            t.generation,
            failingSlot,
            failingSection,
            failingMaterial};
        return r;
    }
};
GpuContentStore::GpuContentStore(RenderBackend::IRenderResourceService& resources,
                                 const RenderBackend::IRenderDiagnostics* diagnostics)
    : impl_(std::make_unique<Impl>(resources, diagnostics)) {
    static_assert(sizeof(Impl) < 1024 * 1024,
                  "Residency service fits the existing metadata reservation.");
    impl_->ledger.SetDefaultResource(this);
    impl_->ledger.SetReleaseObserver(
        +[](void* p) noexcept { static_cast<GpuContentStore*>(p)->Collect(); }, this);
    impl_->envLedger.SetDefaultResource(this);
    impl_->envLedger.SetReleaseObserver(
        +[](void* p) noexcept { static_cast<GpuContentStore*>(p)->Collect(); }, this);
}
GpuContentStore::GpuContentStore(RenderBackend::IRenderResourceService& r,
                                 const RenderBackend::IRenderDiagnostics* d, std::size_t&)
    : GpuContentStore(r, d) {
}
GpuContentStore::~GpuContentStore() {
    Close();
    if (HasPins() || Stats().tuples || Stats().environments)
        std::terminate();
}
Core::RuntimeResult GpuContentStore::InitializeLifetime(Asset::AssetSessionService& assets) {
    auto& s = *impl_;
    if (s.assets)
        return Fail(Core::RuntimeResultCode::InvalidTransition);
    auto r = assets.OpenScope(s.uploadScope);
    if (r) {
        s.assets = &assets;
        s.closing = false;
    }
    return r;
}
std::uint64_t GpuContentStore::DeviceEpoch() const noexcept {
    return impl_->epoch;
}
std::size_t GpuContentStore::MetadataBytes() const noexcept {
    return sizeof(Impl);
}
bool GpuContentStore::HasPins() const noexcept {
    return impl_->ledger.HasPins() || impl_->envLedger.HasPins();
}
bool GpuContentStore::IsClosed() const noexcept {
    return !impl_->assets;
}
GpuContentStats GpuContentStore::Stats() const noexcept {
    GpuContentStats out;
    auto& s = *impl_;
    for (unsigned i = 0; i < 64; ++i)
        if (s.tuples[i].active) {
            ++out.tuples;
            out.heldUnclaimed += s.ledger.HeldWithoutClaim(i);
            out.fencedUnclaimed += s.ledger.FenceWithoutClaim(i, s.Completed());
        }
    for (const auto& m : s.meshes)
        out.meshes += m.active;
    for (const auto& m : s.materials)
        out.materials += m.active;
    for (const auto& t : s.textures)
        out.textures += t.active;
    for (unsigned i = 0; i < 16; ++i)
        if (s.environments[i].active) {
            ++out.environments;
            out.heldUnclaimed += s.envLedger.HeldWithoutClaim(i);
            out.fencedUnclaimed += s.envLedger.FenceWithoutClaim(i, s.Completed());
        }
    for (const auto& c : s.claims)
        out.claims += c.active;
    for (const auto& c : s.envClaims)
        out.claims += c.active;
    out.peakTuples = s.peak;
    return out;
}
Core::RuntimeResult GpuContentStore::ObserveRetention(GpuRetentionObservation& out) const {
    auto& s = *impl_;
    if (s.owner != std::this_thread::get_id())
        return Fail(Core::RuntimeResultCode::ThreadViolation);
    GpuRetentionObservation obs{};
    obs.deviceEpoch = s.resources.DeviceEpoch();
    obs.stats = Stats();
    RenderBackend::RenderResourceStats gpu{};
    std::uint64_t completed = s.resources.CompletedSubmissionSerial();
    if (s.diagnostics && s.diagnostics->QueryResourceStats(gpu)) {
        obs.submittedWatermark = gpu.submittedSerial;
        obs.completedWatermark = gpu.completedSerial;
        obs.gpuAllocatedBytes = gpu.allocatedBytes;
        obs.gpuRetiringBytes = gpu.retiringBytes;
        completed = gpu.completedSerial;
    } else {
        obs.completedWatermark = completed;
    }
    auto hasPending = [](const Impl::Resource& res) {
        return res.upload.IsValid();
    };
    for (unsigned i = 0; i < 64; ++i) {
        const auto& t = s.tuples[i];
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
        if (s.ledger.EntryInfo(i, entryGen, claims, pins, fence, retiring, ledgerActive)) {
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
            item.estimatedGpuBytes += s.meshes[t.mesh].gpuBytes;
            item.resourceUsers += s.meshes[t.mesh].users;
            if (hasPending(s.meshes[t.mesh]))
                item.reasons |= static_cast<std::uint32_t>(GpuRetentionReason::PendingUpload);
        }
        if (!t.isSelection) {
            if (t.material < 64) {
                for (unsigned ti : s.materials[t.material].textureIndices) {
                    if (ti < 64) {
                        item.estimatedGpuBytes += s.textures[ti].gpuBytes;
                        if (hasPending(s.textures[ti]))
                            item.reasons |=
                                static_cast<std::uint32_t>(GpuRetentionReason::PendingUpload);
                    }
                }
            }
        } else {
            for (std::uint8_t u = 0; u < t.uniqueMaterialCount; ++u) {
                const auto mi = t.uniqueMaterials[u];
                if (mi < 64) {
                    for (unsigned ti : s.materials[mi].textureIndices) {
                        if (ti < 64) {
                            item.estimatedGpuBytes += s.textures[ti].gpuBytes;
                            if (hasPending(s.textures[ti]))
                                item.reasons |=
                                    static_cast<std::uint32_t>(GpuRetentionReason::PendingUpload);
                        }
                    }
                }
            }
        }
        obs.reasons |= item.reasons;
        obs.entries[obs.entryCount++] = item;
    }
    out = obs;
    return Core::RuntimeResult::Success();
}
void GpuContentStore::Collect() noexcept {
    auto& s = *impl_;
    if (s.owner != std::this_thread::get_id() || s.collecting)
        return;
    s.collecting = true;
    for (auto& c : s.claims)
        if (c.active && (s.closing || !c.access.IsOpen())) {
            if (c.entry < 64) {
                auto& t = s.tuples[c.entry];
                if (t.committedRefs >= c.committedSelectionRefs)
                    t.committedRefs -= c.committedSelectionRefs;
                else
                    t.committedRefs = 0;
                if (t.provisionalRefs >= c.provisionalSelectionRefs)
                    t.provisionalRefs -= c.provisionalSelectionRefs;
                else
                    t.provisionalRefs = 0;
            }
            for (auto& r : s.reservations)
                if (r.active && (&s.claims[r.claim] == &c))
                    r = {};
            auto tk = c.token;
            c = {};
            (void)s.ledger.ReleaseClaim(tk);
        }
    auto completed = s.Completed();
    for (unsigned i = 0; i < 64; ++i) {
        auto& t = s.tuples[i];
        if (t.provisionalRefs > 0 && !s.closing)
            continue;
        if (t.active && t.isSelection && t.committedRefs == 0 && t.provisionalRefs == 0 &&
            t.observation.state != RenderResidencyState::Resident && s.ledger.Unused(i, UINT64_MAX))
            t.retiring = true;
        if (t.active && !t.isSelection && t.observation.state != RenderResidencyState::Resident &&
            s.ledger.Unused(i, UINT64_MAX))
            t.retiring = true;
        if (!t.active || !t.retiring || !s.ledger.Unused(i, completed))
            continue;
        s.ledger.Retire(i);
        if (s.CanDrop(t) && s.ledger.ReleaseEntry(i, completed))
            s.Drop(i);
    }
    for (auto& ec : s.envClaims)
        if (ec.active && (s.closing || !ec.access.IsOpen())) {
            auto tk = ec.token;
            ec = {};
            (void)s.envLedger.ReleaseClaim(tk);
        }
    for (unsigned i = 0; i < 16; ++i) {
        auto& e = s.environments[i];
        if (e.active && !e.resident && s.envLedger.Unused(i, UINT64_MAX))
            e.retiring = true;
        if (!e.active || !e.retiring || !s.envLedger.Unused(i, completed))
            continue;
        s.envLedger.Retire(i);
        if (s.EnvCancelled(e) && s.envLedger.ReleaseEntry(i, completed))
            s.DropEnv(i);
    }
    if (s.closing && !HasPins() && !Stats().tuples && !Stats().environments && s.assets) {
        (void)s.assets->CloseScope(s.uploadScope);
        s.uploadScope = {};
        s.assets = nullptr;
    }
    s.collecting = false;
}
void GpuContentStore::Trim() noexcept {
    auto& s = *impl_;
    if (s.owner != std::this_thread::get_id())
        return;
    Collect();
    for (unsigned i = 0; i < 64; ++i)
        if (s.tuples[i].active && s.tuples[i].provisionalRefs == 0 &&
            s.ledger.Unused(i, UINT64_MAX))
            s.tuples[i].retiring = true;
    for (unsigned i = 0; i < 16; ++i)
        if (s.environments[i].active && s.envLedger.Unused(i, UINT64_MAX))
            s.environments[i].retiring = true;
    Collect();
}
void GpuContentStore::Reconcile(const RenderContent* contents, const Asset::AssetScope* scopes,
                                std::size_t count) noexcept {
    auto& s = *impl_;
    if (s.owner != std::this_thread::get_id() || count > 64 || (count && (!contents || !scopes)))
        return;
    for (auto& claim : s.claims)
        if (claim.active) {
            if (claim.committedSelectionRefs || claim.provisionalSelectionRefs)
                continue;
            bool live = false;
            for (std::size_t i = 0; i < count; ++i)
                if (Same(claim.access.Scope(), scopes[i]) &&
                    Same(s.tuples[claim.entry].content, contents[i])) {
                    live = true;
                    break;
                }
            if (!live) {
                claim.active = false;
                (void)s.ledger.ReleaseClaim(claim.token);
            }
        }
    Collect();
}
void GpuContentStore::DropScope(Asset::AssetScope scope) noexcept {
    auto& s = *impl_;
    if (s.owner != std::this_thread::get_id())
        return;
    for (auto& c : s.claims)
        if (c.active && Same(c.access.Scope(), scope)) {
            if (c.entry < 64) {
                auto& t = s.tuples[c.entry];
                if (t.committedRefs >= c.committedSelectionRefs)
                    t.committedRefs -= c.committedSelectionRefs;
                else
                    t.committedRefs = 0;
                if (t.provisionalRefs >= c.provisionalSelectionRefs)
                    t.provisionalRefs -= c.provisionalSelectionRefs;
                else
                    t.provisionalRefs = 0;
            }
            for (auto& r : s.reservations)
                if (r.active && (&s.claims[r.claim] == &c))
                    r = {};
            auto tk = c.token;
            c = {};
            (void)s.ledger.ReleaseClaim(tk);
        }
    for (auto& ec : s.envClaims)
        if (ec.active && Same(ec.access.Scope(), scope)) {
            auto tk = ec.token;
            ec = {};
            (void)s.envLedger.ReleaseClaim(tk);
        }
    Trim();
}
void GpuContentStore::Close() noexcept {
    auto& s = *impl_;
    s.closing = true;
    for (auto& t : s.tuples)
        if (t.active)
            t.retiring = true;
    for (auto& e : s.environments)
        if (e.active)
            e.retiring = true;
    Collect();
}
Core::RuntimeResult GpuContentStore::Ensure(RenderContent content, Asset::AssetAccess access,
                                            GpuContentView& out) {
    auto result = EnsureInternal(content, access, out);
    if (!result) {
        auto& s = *impl_;
        if (s.Find(content) == 64) {
            s.rejected = true;
            s.rejectedContent = content;
            s.rejection = {RenderResidencyState::Failed, result.Code(), s.stage, s.epoch};
        }
    }
    return result;
}
Core::RuntimeResult GpuContentStore::EnsureInternal(RenderContent content,
                                                    Asset::AssetAccess access,
                                                    GpuContentView& out) {
    auto& s = *impl_;
    if (s.owner != std::this_thread::get_id())
        return Fail(Core::RuntimeResultCode::ThreadViolation);
    s.stage = RenderObservationStage::Admission;
    if (!content.IsValid() || !access.IsValid())
        return Fail(Core::RuntimeResultCode::InvalidArgument);
    if (!access.IsOpen())
        return Fail(Core::RuntimeResultCode::Cancelled);
    if (s.closing || !s.assets || s.epoch != s.resources.DeviceEpoch())
        return Fail(Core::RuntimeResultCode::Cancelled);
    auto cap = s.resources.Capabilities();
    if (!cap.indexedDraws || !cap.texturesRGBA8 || !cap.samplers || !cap.materialTemplates ||
        !cap.trackedUploads)
        return Fail(Core::RuntimeResultCode::Unsupported);
    Collect();
    if (content.IsSelection()) {
        const unsigned index = s.Find(content);
        if (index == 64)
            return Fail(Core::RuntimeResultCode::NotFound);
        const auto& t = s.tuples[index];
        if (!t.isSelection || t.retiring || t.committedRefs == 0)
            return Fail(Core::RuntimeResultCode::InvalidTransition);
        auto* c = s.Scoped(index, access.Scope());
        if (!c || c->committedSelectionRefs == 0)
            return Fail(Core::RuntimeResultCode::Cancelled);
        return s.Progress(index, out);
    }
    unsigned index = s.Find(content);
    if (index == 64) {
        for (unsigned i = 0; i < 64; ++i)
            if (!s.tuples[i].active) {
                index = i;
                break;
            }
        if (index == 64) {
            Trim();
            for (unsigned i = 0; i < 64; ++i)
                if (!s.tuples[i].active) {
                    index = i;
                    break;
                }
        }
        if (index == 64)
            return Fail(Core::RuntimeResultCode::CapacityExceeded);
    }
    auto& t = s.tuples[index];
    if (!t.active && s.nextGeneration == UINT64_MAX)
        return Fail(Core::RuntimeResultCode::CapacityExceeded);
    if (t.retiring)
        return Fail(Core::RuntimeResultCode::CapacityExceeded);
    if (!s.Scoped(index, access.Scope())) {
        Impl::Claim* claim = nullptr;
        for (auto& c : s.claims)
            if (!c.active) {
                claim = &c;
                break;
            }
        if (!claim)
            return Fail(Core::RuntimeResultCode::CapacityExceeded);
        ContentClaim token;
        auto r = s.ledger.Claim(index, access.Scope(), token);
        if (!r)
            return r;
        claim->active = true;
        claim->entry = index;
        claim->access = access;
        claim->token = token;
        if (!t.active) {
            t.active = true;
            t.generation = s.nextGeneration++;
            t.content = content;
            s.stage = RenderObservationStage::CpuRequest;
            r = s.ResourceFor(s.meshes, content.mesh, Asset::AssetKind::Mesh, access, t.mesh);
            if (r)
                r = s.ResourceFor(s.materials, content.material, Asset::AssetKind::Material, access,
                                  t.material);
            if (!r) {
                claim->active = false;
                (void)s.ledger.ReleaseClaim(claim->token);
                t.retiring = true;
                Collect();
                return r;
            }
            s.ledger.SetResource(index, this);
            s.peak = std::max<std::uint64_t>(s.peak, Stats().tuples);
        }
    }
    return s.Progress(index, out);
}
Core::RuntimeResult GpuContentStore::Observe(RenderContent c,
                                             RenderResidencyObservation& out) const {
    auto& s = *impl_;
    if (s.owner != std::this_thread::get_id())
        return Fail(Core::RuntimeResultCode::ThreadViolation);
    if (!c.IsValid())
        return Fail(Core::RuntimeResultCode::InvalidArgument);
    auto i = s.Find(c);
    RenderResidencyObservation result;
    result.deviceEpoch = s.resources.DeviceEpoch();
    if (s.epoch != result.deviceEpoch)
        result.state = RenderResidencyState::Unavailable;
    else if (i < 64)
        result = s.tuples[i].observation;
    else if (s.rejected && Same(c, s.rejectedContent))
        result = s.rejection;
    out = result;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult GpuContentStore::Observe(RenderContent c, Asset::AssetScope scope,
                                             RenderResidencyObservation& out) const {
    auto& s = *impl_;
    if (s.owner != std::this_thread::get_id())
        return Fail(Core::RuntimeResultCode::ThreadViolation);
    auto i = s.Find(c);
    auto* claim = i < 64 ? s.Scoped(i, scope) : nullptr;
    if (!claim || !claim->access.IsOpen()) {
        out = {};
        out.deviceEpoch = s.resources.DeviceEpoch();
        return Core::RuntimeResult::Success();
    }
    return Observe(c, out);
}
Core::RuntimeResult GpuContentStore::Pin(const RenderContent* contents,
                                         const Asset::AssetScope* scopes, std::size_t count,
                                         Asset::AssetScope packetScope, ContentPin& out) {
    auto& s = *impl_;
    if (s.owner != std::this_thread::get_id())
        return Fail(Core::RuntimeResultCode::ThreadViolation);
    if (count > 64 || (count && (!contents || !scopes)))
        return Fail(Core::RuntimeResultCode::InvalidArgument);
    std::array<ContentClaim, 64> tokens{};
    for (std::size_t n = 0; n < count; ++n) {
        auto i = s.Find(contents[n]);
        auto* c = i < 64 ? s.Scoped(i, scopes[n]) : nullptr;
        if (!c || !c->access.IsOpen())
            return Fail(Core::RuntimeResultCode::Cancelled);
        tokens[n] = c->token;
    }
    return s.ledger.PinMany(tokens.data(), count, packetScope, out);
}
Core::RuntimeResult GpuContentStore::EnsurePinned(RenderContent c, const ContentPin& pin,
                                                  GpuContentView& out) {
    auto& s = *impl_;
    if (s.owner != std::this_thread::get_id())
        return Fail(Core::RuntimeResultCode::ThreadViolation);
    auto i = s.Find(c);
    if (i == 64 || !s.ledger.Includes(pin, i) || s.epoch != s.resources.DeviceEpoch())
        return Fail(Core::RuntimeResultCode::Cancelled);
    return s.Progress(i, out);
}
Core::RuntimeResult GpuContentStore::Submitted(const ContentPin& pin, std::uint64_t serial) {
    auto r = impl_->ledger.Submit(pin, serial);
    if (!r)
        r = impl_->envLedger.Submit(pin, serial);
    return r;
}
Core::RuntimeResult GpuContentStore::Retain(const ContentPin& pin, ContentPin& out) {
    auto r = impl_->ledger.Duplicate(pin, out);
    if (!r)
        r = impl_->envLedger.Duplicate(pin, out);
    return r;
}
Core::RuntimeResult GpuContentStore::EnsureEnvironment(Asset::AssetId environmentId,
                                                       Asset::AssetAccess access,
                                                       GpuEnvironmentView& out) {
    auto& s = *impl_;
    out = {};
    if (s.owner != std::this_thread::get_id())
        return Fail(Core::RuntimeResultCode::ThreadViolation);
    if (s.closing || !s.assets || !access.IsOpen() || s.epoch != s.resources.DeviceEpoch())
        return Fail(Core::RuntimeResultCode::Cancelled);
    if (!environmentId.IsValid())
        return Fail(Core::RuntimeResultCode::InvalidArgument);
    Collect();
    unsigned idx = s.FindEnv(environmentId);
    if (idx == 16) {
        Asset::CookedPayloadDesc desc{};
        auto lr = access.Descriptor(environmentId, desc);
        if (!lr)
            return lr;
        if (desc.kind != Asset::AssetKind::Environment)
            return Fail(Core::RuntimeResultCode::DataInvalid);
        for (unsigned i = 0; i < 16; ++i) {
            if (!s.environments[i].active) {
                idx = i;
                break;
            }
        }
        if (idx == 16)
            return Fail(Core::RuntimeResultCode::CapacityExceeded);
        auto& e = s.environments[idx];
        e = {};
        e.active = true;
        e.descriptor = desc;
        s.envLedger.SetResource(idx, this);
    } else if (s.environments[idx].retiring) {
        s.environments[idx].retiring = false;
    }
    if (!s.ScopedEnv(idx, access.Scope())) {
        unsigned slot = 16;
        for (unsigned i = 0; i < 16; ++i) {
            if (!s.envClaims[i].active) {
                slot = i;
                break;
            }
        }
        if (slot == 16)
            return Fail(Core::RuntimeResultCode::CapacityExceeded);
        ContentClaim token{};
        if (auto cr = s.envLedger.Claim(idx, access.Scope(), token); !cr)
            return cr;
        s.envClaims[slot] = {true, idx, access, token};
    }
    return s.ProgressEnv(idx, out);
}
Core::RuntimeResult GpuContentStore::ResolveEnvironment(Asset::AssetId environmentId,
                                                        GpuEnvironmentView& out) const {
    auto& s = *impl_;
    out = {};
    if (s.owner != std::this_thread::get_id())
        return Fail(Core::RuntimeResultCode::ThreadViolation);
    const unsigned idx = s.FindEnv(environmentId);
    if (idx == 16)
        return Fail(Core::RuntimeResultCode::NotFound);
    const auto& e = s.environments[idx];
    if (e.error != Core::RuntimeResultCode::Success) {
        return Fail(e.error);
    }
    if (e.resident && e.handle.IsValid()) {
        out.state = GpuResidency::Resident;
        out.environment = e.handle;
        out.defaultIntensityLux = e.defaultIntensityLux;
    } else {
        out.state = GpuResidency::Loading;
    }
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult GpuContentStore::PinEnvironment(Asset::AssetId environmentId,
                                                    Asset::AssetScope scope, ContentPin& outPin) {
    auto& s = *impl_;
    if (s.owner != std::this_thread::get_id())
        return Fail(Core::RuntimeResultCode::ThreadViolation);
    const unsigned idx = s.FindEnv(environmentId);
    auto* c = idx < 16 ? s.ScopedEnv(idx, scope) : nullptr;
    if (!c || !c->access.IsOpen())
        return Fail(Core::RuntimeResultCode::Cancelled);
    return s.envLedger.PinMany(&c->token, 1, scope, outPin);
}
GpuContentStorePool::GpuContentStorePool(RenderBackend::IRenderResourceService& r,
                                         Asset::AssetSessionService& a,
                                         const RenderBackend::IRenderDiagnostics* d)
    : resources_(r), assets_(a), diagnostics_(d) {
}
GpuContentStorePool::~GpuContentStorePool() {
    if (!Shutdown())
        std::terminate();
}
Core::RuntimeResult GpuContentStorePool::Select(Asset::AssetScope scope, GpuContentStore*& out) {
    if (!assets_.Access(scope).IsOpen())
        return Fail(Core::RuntimeResultCode::Cancelled);
    if (!store_) {
        try {
            store_ = std::make_unique<GpuContentStore>(resources_, diagnostics_);
        } catch (...) {
            return Fail(Core::RuntimeResultCode::CapacityExceeded);
        }
    }
    if (store_->IsClosed()) {
        auto r = store_->InitializeLifetime(assets_);
        if (!r)
            return r;
    }
    scope_ = scope;
    store_->Collect();
    out = store_.get();
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult GpuContentStorePool::PinCurrent(ContentPin& out) {
    return store_ ? store_->Pin(nullptr, nullptr, 0, scope_, out)
                  : Fail(Core::RuntimeResultCode::InvalidTransition);
}
GpuContentStore* GpuContentStorePool::Resolve(const ContentPin& pin) const noexcept {
    return store_ && pin && pin.operator->() == store_.get() ? store_.get() : nullptr;
}
void GpuContentStorePool::DropScope(Asset::AssetScope scope) noexcept {
    if (store_) {
        store_->DropScope(scope);
        const auto st = store_->Stats();
        if (!st.tuples && !st.environments)
            store_->Close();
    }
    if (Same(scope, scope_))
        scope_ = {};
}
bool GpuContentStorePool::Shutdown() noexcept {
    if (!store_)
        return true;
    store_->Close();
    const auto st = store_->Stats();
    return !store_->HasPins() && !st.tuples && !st.environments;
}
std::size_t GpuContentStorePool::MetadataBytes() const noexcept {
    return sizeof(*this) + (store_ ? store_->MetadataBytes() : 0);
}
Core::RuntimeResult GpuContentStore::ReserveSelection(const GpuSelectionSpec& spec,
                                                      Asset::AssetAccess access,
                                                      RenderSelectionId& outSelection,
                                                      GpuSelectionTicket& outTicket) {
    auto& s = *impl_;
    if (s.owner != std::this_thread::get_id())
        return Fail(Core::RuntimeResultCode::ThreadViolation);
    if (!access.IsValid())
        return Fail(Core::RuntimeResultCode::InvalidArgument);
    if (!access.IsOpen() || s.closing || !s.assets || s.epoch != s.resources.DeviceEpoch())
        return Fail(Core::RuntimeResultCode::Cancelled);
    auto cap = s.resources.Capabilities();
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
    {
        auto mr = access.Descriptor(spec.mesh, meshDesc);
        if (!mr)
            return mr;
    }
    if (meshDesc.kind != Asset::AssetKind::Mesh || meshDesc.key != spec.meshKey)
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
        if (matDesc.kind != Asset::AssetKind::Material)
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
    Collect();

    unsigned resIdx = 64;
    for (unsigned i = 0; i < 64; ++i)
        if (!s.reservations[i].active) {
            resIdx = i;
            break;
        }
    if (resIdx == 64 || s.nextReservation == UINT64_MAX)
        return Fail(Core::RuntimeResultCode::CapacityExceeded);

    unsigned tupleIdx = 64;
    for (unsigned i = 0; i < 64; ++i) {
        const auto& t = s.tuples[i];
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
            if (!s.tuples[i].active) {
                tupleIdx = i;
                break;
            }
        if (tupleIdx == 64) {
            Trim();
            for (unsigned i = 0; i < 64; ++i)
                if (!s.tuples[i].active) {
                    tupleIdx = i;
                    break;
                }
        }
        if (tupleIdx == 64 || s.nextGeneration == UINT64_MAX)
            return Fail(Core::RuntimeResultCode::CapacityExceeded);
    }

    unsigned claimIdx = 64;
    if (auto* existingClaim = s.Scoped(tupleIdx, access.Scope())) {
        claimIdx = static_cast<unsigned>(existingClaim - s.claims.data());
    } else {
        for (unsigned i = 0; i < 64; ++i)
            if (!s.claims[i].active) {
                claimIdx = i;
                break;
            }
    }
    if (claimIdx == 64) {
        Trim();
        for (unsigned i = 0; i < 64; ++i)
            if (!s.claims[i].active) {
                claimIdx = i;
                break;
            }
    }
    if (claimIdx == 64)
        return Fail(Core::RuntimeResultCode::CapacityExceeded);

    if (needNewTuple) {
        auto fitsPools = [&]() -> bool {
            bool meshFound = false;
            for (unsigned i = 0; i < 64; ++i)
                if (s.meshes[i].active && s.meshes[i].descriptor.id == spec.mesh &&
                    s.meshes[i].descriptor.key == spec.meshKey) {
                    meshFound = true;
                    break;
                }
            unsigned freeMeshes = 0;
            for (unsigned i = 0; i < 64; ++i)
                if (!s.meshes[i].active)
                    ++freeMeshes;
            if (!meshFound && freeMeshes == 0)
                return false;
            unsigned neededNewMats = 0;
            for (unsigned u = 0; u < uniqueCount; ++u) {
                bool matFound = false;
                for (unsigned i = 0; i < 64; ++i)
                    if (s.materials[i].active && s.materials[i].descriptor.id == uniqueIds[u] &&
                        s.materials[i].descriptor.key == uniqueKeys[u]) {
                        matFound = true;
                        break;
                    }
                if (!matFound)
                    ++neededNewMats;
            }
            unsigned freeMats = 0;
            for (unsigned i = 0; i < 64; ++i)
                if (!s.materials[i].active)
                    ++freeMats;
            return freeMats >= neededNewMats;
        };
        if (!fitsPools()) {
            Trim();
            if (!fitsPools())
                return Fail(Core::RuntimeResultCode::CapacityExceeded);
        }
    }

    const bool needNewClaim = !s.claims[claimIdx].active;
    if (needNewClaim) {
        ContentClaim token{};
        auto r = s.ledger.Claim(tupleIdx, access.Scope(), token);
        if (!r)
            return r;
        auto& cl = s.claims[claimIdx];
        cl = {};
        cl.active = true;
        cl.entry = tupleIdx;
        cl.access = access;
        cl.token = token;
    }

    auto& res = s.reservations[resIdx];
    res = {};
    res.active = true;
    res.generation = s.nextReservation++;
    res.tuple = tupleIdx;
    res.claim = claimIdx;
    res.access = access;
    res.provisionalTuple = needNewTuple;
    res.provisionalClaim = needNewClaim;

    auto& t = s.tuples[tupleIdx];
    if (needNewTuple) {
        t = {};
        t.active = true;
        t.isSelection = true;
        t.generation = s.nextGeneration++;
        const RenderSelectionId id{reinterpret_cast<std::uintptr_t>(this), tupleIdx,
                                   static_cast<std::uint32_t>(t.generation)};
        t.content = {{}, {}, id};
        t.layoutRevision = spec.layoutRevision;
        t.slotCount = spec.slotCount;
        t.usedSlotMask = spec.usedSlotMask;
        t.selectionMesh = spec.mesh;
        t.selectionMeshKey = spec.meshKey;
        t.slotMaterialIdx.fill(64);
        const auto mr =
            s.ResourceFor(s.meshes, spec.mesh, Asset::AssetKind::Mesh, access, t.mesh, false);
        if (!mr) {
            if (needNewClaim) {
                auto tk = s.claims[claimIdx].token;
                s.claims[claimIdx] = {};
                (void)s.ledger.ReleaseClaim(tk);
            }
            t = {};
            res = {};
            return mr;
        }
        res.provisionalMesh = true;
        for (unsigned u = 0; u < uniqueCount; ++u) {
            unsigned matIdx = 64;
            const auto r = s.ResourceFor(s.materials, uniqueIds[u], Asset::AssetKind::Material,
                                         access, matIdx, false);
            if (!r) {
                --s.meshes[t.mesh].users;
                if (s.meshes[t.mesh].users == 0) {
                    s.meshSections[t.mesh] = {};
                    s.DropResource(s.meshes[t.mesh]);
                }
                for (unsigned p = 0; p < u; ++p) {
                    const auto pm = t.uniqueMaterials[p];
                    if (!--s.materials[pm].users)
                        s.DropResource(s.materials[pm]);
                }
                if (needNewClaim) {
                    auto tk = s.claims[claimIdx].token;
                    s.claims[claimIdx] = {};
                    (void)s.ledger.ReleaseClaim(tk);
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
            for (unsigned u = 0; u < uniqueCount; ++u)
                if (uniqueIds[u] == spec.materials[slot]) {
                    t.slotMaterialIdx[slot] = t.uniqueMaterials[u];
                    break;
                }
        }
        t.observation = {RenderResidencyState::Loading, Core::RuntimeResultCode::Success,
                         RenderObservationStage::Admission, s.epoch, t.generation};
        s.ledger.SetResource(tupleIdx, this);
        s.peak = std::max<std::uint64_t>(s.peak, Stats().tuples);
    }
    ++t.provisionalRefs;
    ++s.claims[claimIdx].provisionalSelectionRefs;
    outSelection = t.content.selection;
    outTicket = {reinterpret_cast<std::uintptr_t>(this), tupleIdx, t.generation, res.generation};
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult GpuContentStore::CommitSelection(GpuSelectionTicket ticket) {
    auto& s = *impl_;
    if (s.owner != std::this_thread::get_id())
        return Fail(Core::RuntimeResultCode::ThreadViolation);
    if (!ticket.IsValid() || ticket.domain != reinterpret_cast<std::uintptr_t>(this))
        return Fail(Core::RuntimeResultCode::InvalidArgument);
    Impl::Reservation* found = nullptr;
    for (auto& res : s.reservations)
        if (res.active && res.generation == ticket.ticketGeneration && res.tuple == ticket.entry) {
            found = &res;
            break;
        }
    if (!found)
        return Fail(Core::RuntimeResultCode::NotFound);
    auto& t = s.tuples[found->tuple];
    auto& cl = s.claims[found->claim];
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
Core::RuntimeResult GpuContentStore::CancelSelection(GpuSelectionTicket ticket) noexcept {
    auto& s = *impl_;
    if (s.owner != std::this_thread::get_id())
        return Fail(Core::RuntimeResultCode::ThreadViolation);
    if (!ticket.IsValid() || ticket.domain != reinterpret_cast<std::uintptr_t>(this))
        return Fail(Core::RuntimeResultCode::InvalidArgument);
    Impl::Reservation* found = nullptr;
    for (auto& res : s.reservations)
        if (res.active && res.generation == ticket.ticketGeneration && res.tuple == ticket.entry) {
            found = &res;
            break;
        }
    if (!found)
        return Fail(Core::RuntimeResultCode::NotFound);
    auto& cl = s.claims[found->claim];
    auto& t = s.tuples[found->tuple];
    if (!t.active || t.generation != ticket.entryGeneration)
        return Fail(Core::RuntimeResultCode::NotFound);
    if (cl.provisionalSelectionRefs > 0)
        --cl.provisionalSelectionRefs;
    if (t.provisionalRefs > 0)
        --t.provisionalRefs;
    if (cl.active && cl.provisionalSelectionRefs == 0 && cl.committedSelectionRefs == 0) {
        auto tk = cl.token;
        cl = {};
        (void)s.ledger.ReleaseClaim(tk);
    }
    if (t.active && t.provisionalRefs == 0 && t.committedRefs == 0) {
        s.ledger.Retire(found->tuple);
        if (s.CanDrop(t) && s.ledger.ReleaseEntry(found->tuple, s.Completed()))
            s.Drop(found->tuple);
        else
            t.retiring = true;
    }
    *found = {};
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult GpuContentStore::ReleaseSelection(RenderSelectionId id,
                                                      Asset::AssetScope scope) noexcept {
    auto& s = *impl_;
    if (s.owner != std::this_thread::get_id())
        return Fail(Core::RuntimeResultCode::ThreadViolation);
    if (!id.IsValid() || !scope.IsValid())
        return Fail(Core::RuntimeResultCode::InvalidArgument);
    const unsigned idx = s.Find({{}, {}, id});
    if (idx == 64)
        return Fail(Core::RuntimeResultCode::NotFound);
    auto* cl = s.Scoped(idx, scope);
    if (!cl || cl->committedSelectionRefs == 0)
        return Fail(Core::RuntimeResultCode::NotFound);
    --cl->committedSelectionRefs;
    auto& t = s.tuples[idx];
    if (t.committedRefs > 0)
        --t.committedRefs;
    if (cl->committedSelectionRefs == 0 && cl->provisionalSelectionRefs == 0) {
        auto tk = cl->token;
        *cl = {};
        (void)s.ledger.ReleaseClaim(tk);
    }
    Collect();
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult GpuContentStore::ReacquireSelection(RenderSelectionId id,
                                                        Asset::AssetAccess access,
                                                        GpuSelectionTicket& outTicket) {
    auto& s = *impl_;
    if (s.owner != std::this_thread::get_id())
        return Fail(Core::RuntimeResultCode::ThreadViolation);
    if (!id.IsValid() || !access.IsValid())
        return Fail(Core::RuntimeResultCode::InvalidArgument);
    if (!access.IsOpen() || s.closing || !s.assets || s.epoch != s.resources.DeviceEpoch())
        return Fail(Core::RuntimeResultCode::Cancelled);
    Collect();
    const unsigned tupleIdx = s.Find({{}, {}, id});
    if (tupleIdx == 64)
        return Fail(Core::RuntimeResultCode::NotFound);
    auto& t = s.tuples[tupleIdx];
    if (!t.active || t.retiring || !t.isSelection)
        return Fail(Core::RuntimeResultCode::InvalidTransition);
    unsigned resIdx = 64;
    for (unsigned i = 0; i < 64; ++i)
        if (!s.reservations[i].active) {
            resIdx = i;
            break;
        }
    if (resIdx == 64 || s.nextReservation == UINT64_MAX)
        return Fail(Core::RuntimeResultCode::CapacityExceeded);
    unsigned claimIdx = 64;
    bool newClaim = false;
    if (auto* existing = s.Scoped(tupleIdx, access.Scope()))
        claimIdx = static_cast<unsigned>(existing - s.claims.data());
    else {
        for (unsigned i = 0; i < 64; ++i)
            if (!s.claims[i].active) {
                claimIdx = i;
                break;
            }
        if (claimIdx == 64)
            return Fail(Core::RuntimeResultCode::CapacityExceeded);
        ContentClaim token{};
        auto r = s.ledger.Claim(tupleIdx, access.Scope(), token);
        if (!r)
            return r;
        auto& cl = s.claims[claimIdx];
        cl = {};
        cl.active = true;
        cl.entry = tupleIdx;
        cl.access = access;
        cl.token = token;
        newClaim = true;
    }
    auto& res = s.reservations[resIdx];
    res = {};
    res.active = true;
    res.generation = s.nextReservation++;
    res.tuple = tupleIdx;
    res.claim = claimIdx;
    res.access = access;
    res.provisionalClaim = newClaim;
    ++t.provisionalRefs;
    ++s.claims[claimIdx].provisionalSelectionRefs;
    outTicket = {reinterpret_cast<std::uintptr_t>(this), tupleIdx, t.generation, res.generation};
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult GpuContentStore::DescribeSelection(RenderSelectionId id,
                                                       GpuSelectionInfo& out) const {
    auto& s = *impl_;
    if (s.owner != std::this_thread::get_id())
        return Fail(Core::RuntimeResultCode::ThreadViolation);
    if (!id.IsValid())
        return Fail(Core::RuntimeResultCode::InvalidArgument);
    const unsigned idx = s.Find({{}, {}, id});
    if (idx == 64)
        return Fail(Core::RuntimeResultCode::NotFound);
    const auto& t = s.tuples[idx];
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
    info.observation.deviceEpoch = s.resources.DeviceEpoch();
    if (s.epoch != info.observation.deviceEpoch)
        info.observation.state = RenderResidencyState::Unavailable;
    out = info;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult GpuContentStore::DescribeSelection(RenderSelectionId id,
                                                       Asset::AssetScope scope,
                                                       GpuSelectionInfo& out) const {
    auto& s = *impl_;
    if (s.owner != std::this_thread::get_id())
        return Fail(Core::RuntimeResultCode::ThreadViolation);
    if (!id.IsValid() || !scope.IsValid())
        return Fail(Core::RuntimeResultCode::InvalidArgument);
    const unsigned idx = s.Find({{}, {}, id});
    if (idx == 64)
        return Fail(Core::RuntimeResultCode::NotFound);
    const auto* cl = s.Scoped(idx, scope);
    if (!cl || !cl->access.IsOpen())
        return Fail(Core::RuntimeResultCode::NotFound);
    return DescribeSelection(id, out);
}
}
