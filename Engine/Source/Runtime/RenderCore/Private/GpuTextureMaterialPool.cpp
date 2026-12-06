#include "GpuTextureMaterialPool.h"
#include "ShaderPackageContainer.h"

namespace JetEngine::RenderCore::Private {

Core::RuntimeResult GpuTextureMaterialPool::AcquireMaterial(Asset::AssetId id,
                                                            Asset::AssetAccess caller,
                                                            unsigned& out,
                                                            bool requestImmediately) {
    return ledger_.AcquireResourceSlot(materials_, id, Asset::kAssetTypeMaterial, caller, out,
                                       requestImmediately);
}

bool GpuTextureMaterialPool::FitsMaterials(
    const std::array<Asset::AssetId, Asset::kMaxMeshSlots>& ids,
    const std::array<Asset::ContentKey, Asset::kMaxMeshSlots>& keys,
    unsigned count) const noexcept {
    unsigned neededNewMats = 0;
    for (unsigned u = 0; u < count; ++u) {
        bool matFound = false;
        for (unsigned i = 0; i < 64; ++i) {
            if (materials_[i].active && materials_[i].descriptor.id == ids[u] &&
                materials_[i].descriptor.key == keys[u]) {
                matFound = true;
                break;
            }
        }
        if (!matFound)
            ++neededNewMats;
    }
    unsigned freeMats = 0;
    for (unsigned i = 0; i < 64; ++i) {
        if (!materials_[i].active)
            ++freeMats;
    }
    return freeMats >= neededNewMats;
}

Core::RuntimeResult GpuTextureMaterialPool::AcquireTemplate(const Asset::ContentKey& key,
                                                            unsigned& out) {
    for (unsigned i = 0; i < Asset::kMaxMaterialPackages; ++i) {
        if (templates_[i].active && templates_[i].key == key) {
            ++templates_[i].users;
            out = i;
            return Core::RuntimeResult::Success();
        }
    }
    for (unsigned i = 0; i < Asset::kMaxMaterialPackages; ++i) {
        if (!templates_[i].active) {
            auto& entry = templates_[i];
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

void GpuTextureMaterialPool::ReleaseTemplate(unsigned idx) noexcept {
    if (idx >= Asset::kMaxMaterialPackages || !templates_[idx].active)
        return;
    auto& entry = templates_[idx];
    if (entry.users > 0 && --entry.users > 0)
        return;
    if (entry.demand.IsValid()) {
        (void)ctx_.UploadAccess().ReleaseMaterialPackage(entry.demand);
        entry.demand = {};
    }
    if (entry.handle.IsValid()) {
        ctx_.resources.DestroyMaterialTemplate(entry.handle);
        entry.handle = {};
    }
    entry = {};
}

Core::RuntimeResult GpuTextureMaterialPool::ProgressTexture(GpuResourceSlot& texture) {
    if (texture.decoded)
        return Core::RuntimeResult::Success();
    Asset::AssetRequestStatus payload{};
    auto r = ledger_.PollCpuPayload(texture, payload);
    if (!r || payload.state != Asset::AssetRequestState::Ready)
        return r;
    ctx_.stage = RenderObservationStage::Upload;
    const auto* data = payload.payload->bytes.data + payload.payload->chunks[0].offset;
    RenderBackend::Texture2DDesc desc{};
    desc.width = ReadU32(data);
    desc.height = ReadU32(data + 4);
    desc.mipCount = ReadU32(data + 8);
    desc.srgb = ReadU32(data + 16) != 0;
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
        r = ctx_.resources.CreateTexture2DAsync(desc, texture.textureHandle, texture.upload);
        if (!r)
            return ctx_.IsFrameUploadDeferred(r) ? Core::RuntimeResult::Success() : r;
    }
    texture.gpuBytes = texBytes;
    texture.decoded = true;
    ledger_.ReleaseCpuPayload(texture);
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult GpuTextureMaterialPool::ProgressMaterial(unsigned matIdx) {
    auto& material = materials_[matIdx];
    if (material.decoded)
        return Core::RuntimeResult::Success();
    Asset::AssetRequestStatus payload{};
    auto r = ledger_.PollCpuPayload(material, payload);
    if (!r || payload.state != Asset::AssetRequestState::Ready)
        return r;
    ctx_.stage = RenderObservationStage::Decode;
    Asset::CookedMaterialDesc desc{};
    if (!Asset::DecodeCookedMaterial(*payload.payload, desc))
        return Fail(Core::RuntimeResultCode::Unsupported);
    const auto variant = static_cast<std::uint32_t>(desc.templateKind);
    const Asset::ContentKey pkgKey = desc.templateKey;
    for (std::size_t slot = 0; slot < Asset::kCookedMaterialTextureSlots; ++slot) {
        if ((desc.textureMask & (1u << slot)) != 0u && material.textureIndices[slot] == 64) {
            r = ledger_.AcquireResourceSlot(textures_, desc.textures[slot],
                                            Asset::kAssetTypeTexture, ctx_.UploadAccess(),
                                            material.textureIndices[slot]);
            if (!r)
                return r;
        }
    }
    Asset::CookedMaterialPackageDesc pkgDesc{};
    if (ctx_.UploadAccess().MaterialPackage(pkgKey, pkgDesc)) {
        if (pkgDesc.materialVariant != variant || pkgDesc.layoutVersion != 1)
            return Fail(Core::RuntimeResultCode::DataInvalid);
        if (material.templateIndex == Asset::kMaxMaterialPackages) {
            r = AcquireTemplate(pkgKey, material.templateIndex);
            if (!r)
                return r;
        }
        auto& tmpl = templates_[material.templateIndex];
        if (!tmpl.handle.IsValid()) {
            if (!tmpl.demand.IsValid()) {
                r = ctx_.UploadAccess().RequestMaterialPackage(pkgKey, tmpl.demand);
                if (!r)
                    return r;
            }
            Asset::MaterialPackageStatus pkgStatus{};
            ctx_.stage = RenderObservationStage::CpuPoll;
            r = ctx_.UploadAccess().PollMaterialPackage(tmpl.demand, pkgStatus);
            if (!r)
                return r;
            if (pkgStatus.state == Asset::AssetRequestState::Pending)
                return Core::RuntimeResult::Success();
            if (pkgStatus.state != Asset::AssetRequestState::Ready) {
                return pkgStatus.result ? Fail(Core::RuntimeResultCode::DataInvalid)
                                        : pkgStatus.result;
            }
            ctx_.stage = RenderObservationStage::Pipeline;
            Asset::ShaderBackendSlice slice{};
            r = Asset::SelectShaderBackendSlice(pkgStatus.bytes.data, pkgStatus.bytes.size,
                                                ctx_.resources.Capabilities().preferredShaderBackend, slice);
            if (!r) return r;
            RenderBackend::ShaderPackageDesc pkgDesc{slice.backendTag, slice.bytes, slice.byteSize};
            r = ctx_.resources.CreateMaterialTemplate(pkgDesc, tmpl.handle);
            if (!r)
                return r;
            (void)ctx_.UploadAccess().ReleaseMaterialPackage(tmpl.demand);
            tmpl.demand = {};
        }
    } else {
        Asset::CookedShaderVariant shader{};
        r = ctx_.UploadAccess().Shader(pkgKey, shader);
        if (!r)
            return r;
        if (shader.variant != variant || shader.layoutVersion != 1 || !shader.vertex ||
            !shader.fragment || (desc.version == 1 && shader.layoutKey != variant))
            return Fail(Core::RuntimeResultCode::DataInvalid);
        if (material.templateIndex == Asset::kMaxMaterialPackages) {
            r = AcquireTemplate(pkgKey, material.templateIndex);
            if (!r)
                return r;
        }
        auto& tmpl = templates_[material.templateIndex];
        if (!tmpl.handle.IsValid()) {
            ctx_.stage = RenderObservationStage::Pipeline;
            const std::array<std::uint8_t, 8> synthetic{
                'J', 'E', 'T', 'M', 'A', 'T', static_cast<std::uint8_t>(variant), 1};
            RenderBackend::ShaderPackageDesc pkgDesc{ctx_.resources.Capabilities().preferredShaderBackend, synthetic.data(), synthetic.size()};
            r = ctx_.resources.CreateMaterialTemplate(pkgDesc, tmpl.handle);
            if (!r)
                return r;
        }
    }
    material.materialDesc = desc;
    material.decoded = true;
    ledger_.ReleaseCpuPayload(material);
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult GpuTextureMaterialPool::ProgressMaterialTextures(unsigned matIdx) {
    auto& material = materials_[matIdx];
    if (!material.decoded)
        return Core::RuntimeResult::Success();
    for (unsigned ti : material.textureIndices) {
        if (ti < 64) {
            auto r = ProgressTexture(textures_[ti]);
            if (!r)
                return r;
        }
    }
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult GpuTextureMaterialPool::PollMaterialTextureUploads(unsigned matIdx,
                                                                       bool& pending) {
    auto& material = materials_[matIdx];
    if (!material.decoded)
        pending = true;
    for (unsigned ti : material.textureIndices) {
        if (ti < 64) {
            if (!textures_[ti].decoded)
                pending = true;
            auto r = ledger_.PollResourceUpload(textures_[ti], pending);
            if (!r)
                return r;
        }
    }
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult GpuTextureMaterialPool::EnsureMaterialInstance(unsigned matIdx) {
    auto& material = materials_[matIdx];
    if (material.materialInstance.IsValid())
        return Core::RuntimeResult::Success();
    if (!material.decoded || material.templateIndex >= Asset::kMaxMaterialPackages)
        return Core::RuntimeResult::Success();
    const auto tmpl = templates_[material.templateIndex].handle;
    if (!tmpl.IsValid())
        return Core::RuntimeResult::Success();
    ctx_.stage = RenderObservationStage::Bindings;
    const auto& desc = material.materialDesc;
    if (desc.templateKind == Asset::MaterialTemplateKind::UnlitColor) {
        return ctx_.resources.CreateMaterialInstance(tmpl, nullptr, 0, material.materialInstance);
    }
    if (desc.templateKind == Asset::MaterialTemplateKind::UnlitTextured) {
        const unsigned ti = material.textureIndices[0];
        if (ti >= 64 || !textures_[ti].decoded || !textures_[ti].textureHandle.IsValid() ||
            textures_[ti].upload.IsValid()) {
            return Core::RuntimeResult::Success();
        }
        const auto param = RenderBackend::MaterialParamValue::MakeTexture2D(
            "baseTexture", textures_[ti].textureHandle, RenderBackend::SamplerDesc{});
        return ctx_.resources.CreateMaterialInstance(tmpl, &param, 1, material.materialInstance);
    }

    for (std::size_t slot = 0; slot < Asset::kCookedMaterialTextureSlots; ++slot) {
        if ((desc.textureMask & (1u << slot)) == 0u)
            continue;
        const unsigned ti = material.textureIndices[slot];
        if (ti >= 64 || !textures_[ti].decoded || !textures_[ti].textureHandle.IsValid() ||
            textures_[ti].upload.IsValid()) {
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
    params[paramCount++] =
        RenderBackend::MaterialParamValue::MakeFloat("occlusionStrength", desc.occlusionStrength);

    constexpr std::array<const char*, Asset::kCookedMaterialTextureSlots> kPbrMapNames{
        "baseColorMap", "metallicRoughnessMap", "normalMap", "occlusionMap", "emissiveMap"};
    for (std::size_t slot = 0; slot < Asset::kCookedMaterialTextureSlots; ++slot) {
        if ((desc.textureMask & (1u << slot)) == 0u)
            continue;
        const unsigned ti = material.textureIndices[slot];
        params[paramCount++] = RenderBackend::MaterialParamValue::MakeTexture2D(
            kPbrMapNames[slot], textures_[ti].textureHandle, RenderBackend::SamplerDesc{});
    }
    const RenderBackend::MaterialInstanceOptions options{desc.alphaCutoff, desc.doubleSided};
    return ctx_.resources.CreateMaterialInstance(tmpl, params.data(), paramCount, options,
                                                 material.materialInstance);
}

bool GpuTextureMaterialPool::CanDropMaterial(unsigned matIdx) {
    if (matIdx >= 64 || materials_[matIdx].users != 1)
        return true;
    for (unsigned ti : materials_[matIdx].textureIndices) {
        if (ti < 64 && textures_[ti].users == 1 && !ledger_.CancelResourceUpload(textures_[ti]))
            return false;
    }
    return true;
}

void GpuTextureMaterialPool::DropResource(GpuResourceSlot& r) noexcept {
    ledger_.ReleaseCpuPayload(r);
    if (r.textureHandle.IsValid())
        ctx_.resources.DestroyTexture2D(r.textureHandle);
    if (r.materialInstance.IsValid())
        ctx_.resources.DestroyMaterialInstance(r.materialInstance);
    if (r.templateIndex < Asset::kMaxMaterialPackages)
        ReleaseTemplate(r.templateIndex);
    r = {};
}

void GpuTextureMaterialPool::ReleaseMaterial(unsigned matIdx) noexcept {
    if (matIdx >= 64 || !materials_[matIdx].active)
        return;
    if (--materials_[matIdx].users > 0)
        return;
    auto& material = materials_[matIdx];
    for (unsigned ti : material.textureIndices) {
        if (ti < 64 && !--textures_[ti].users)
            DropResource(textures_[ti]);
    }
    DropResource(material);
}

std::uint32_t GpuTextureMaterialPool::ActiveMaterialCount() const noexcept {
    std::uint32_t count = 0;
    for (const auto& m : materials_)
        count += m.active ? 1u : 0u;
    return count;
}

std::uint32_t GpuTextureMaterialPool::ActiveTextureCount() const noexcept {
    std::uint32_t count = 0;
    for (const auto& t : textures_)
        count += t.active ? 1u : 0u;
    return count;
}

void GpuTextureMaterialPool::AccumulateMaterialRetention(unsigned matIdx, std::uint64_t& gpuBytes,
                                                         std::uint32_t& reasons) const noexcept {
    if (matIdx >= 64)
        return;
    for (unsigned ti : materials_[matIdx].textureIndices) {
        if (ti < 64) {
            gpuBytes += textures_[ti].gpuBytes;
            if (textures_[ti].upload.IsValid())
                reasons |= static_cast<std::uint32_t>(GpuRetentionReason::PendingUpload);
        }
    }
}

} // namespace JetEngine::RenderCore::Private
