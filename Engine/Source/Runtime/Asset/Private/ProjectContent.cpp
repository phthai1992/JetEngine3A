#include "ProjectContent.h"
#include "MeshSections.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <new>
#include <thread>

namespace JetEngine::Asset {
namespace {
Core::RuntimeResult Fail(Core::RuntimeResultCode code) {
    return Core::RuntimeResult::Failure(code, "Asset.TypedLoad", "Load rejected.",
                                        Core::RuntimeResultSeverity::Recoverable);
}
}
bool IsValidMaterialPackagePath(const char* path) noexcept {
    if (!IsPortableCookedPath(path)) {
        return false;
    }
    const std::size_t len = std::strlen(path);
    constexpr char kPrefix[] = "Materials/";
    constexpr char kSuffix[] = ".filamat";
    constexpr std::size_t kPrefixLen = sizeof(kPrefix) - 1;
    constexpr std::size_t kSuffixLen = sizeof(kSuffix) - 1;
    if (len <= kPrefixLen + kSuffixLen || len >= 256) {
        return false;
    }
    if (std::memcmp(path, kPrefix, kPrefixLen) != 0) {
        return false;
    }
    if (std::memcmp(path + len - kSuffixLen, kSuffix, kSuffixLen) != 0) {
        return false;
    }
    if (path[len - kSuffixLen - 1] == '/') {
        return false;
    }
    return true;
}
bool IsValidMaterialPackageDesc(const CookedMaterialPackageDesc& desc) noexcept {
    return desc.key.IsValid() && desc.digest.IsValid() && desc.byteSize > 0 &&
           desc.materialVariant != 0 && desc.layoutVersion != 0 &&
           IsValidMaterialPackagePath(desc.path);
}
struct LoadedCookedPayload::Storage {
    std::unique_ptr<std::uint8_t[]> bytes;
    CookedPayloadView view;
    std::uint64_t charged = 0;
    ProjectContentStats* stats = nullptr;
    ~Storage() {
        if (stats) {
            stats->currentBytes -= charged;
        }
    }
};
struct ProjectContentLoader::Impl {
    IAssetByteSource& source;
    std::uint64_t session;
    ProjectContentLimits limits;
    ProjectContentStats stats;
    std::thread::id owner = std::this_thread::get_id();
    Impl(IAssetByteSource& bytes, std::uint64_t generation, ProjectContentLimits cfg)
        : source(bytes), session(generation), limits(cfg) {
    }
};
LoadedCookedPayload::LoadedCookedPayload() = default;
LoadedCookedPayload::~LoadedCookedPayload() = default;
LoadedCookedPayload::LoadedCookedPayload(LoadedCookedPayload&&) noexcept = default;
LoadedCookedPayload& LoadedCookedPayload::operator=(LoadedCookedPayload&&) noexcept = default;
const CookedPayloadView& LoadedCookedPayload::View() const noexcept {
    static const CookedPayloadView empty;
    return storage_ ? storage_->view : empty;
}
ProjectContentLoader::ProjectContentLoader(IAssetByteSource& bytes, std::uint64_t session,
                                           ProjectContentLimits limits)
    : impl_(std::make_unique<Impl>(bytes, session, limits)) {
}
ProjectContentLoader::~ProjectContentLoader() = default;
ProjectContentStats ProjectContentLoader::Stats() const noexcept {
    return impl_->stats;
}
Core::RuntimeResult ProjectContentLoader::Load(const CookedFileDesc& file,
                                               LoadedCookedPayload& output) {
    auto& self = *impl_;
    const auto size = file.payload.byteSize;
    if (!self.session || !IsPortableCookedPath(file.path) || size < 96 ||
        !self.limits.readChunkBytes) {
        return Fail(Core::RuntimeResultCode::InvalidArgument);
    }
    if (size > self.limits.validation.maxPayloadBytes ||
        size > SIZE_MAX - 63 - sizeof(LoadedCookedPayload::Storage)) {
        return Fail(Core::RuntimeResultCode::CapacityExceeded);
    }
    const auto charged = ((size + 63) & ~std::uint64_t(63)) + sizeof(LoadedCookedPayload::Storage);
    if (charged > self.limits.maxCpuBytes - self.stats.currentBytes) {
        return Fail(Core::RuntimeResultCode::CapacityExceeded);
    }
    LoadedCookedPayload candidate;
    self.stats.currentBytes += charged;
    try {
        candidate.storage_ = std::make_unique<LoadedCookedPayload::Storage>();
        candidate.storage_->bytes = std::make_unique<std::uint8_t[]>(
            static_cast<std::size_t>(charged - sizeof(LoadedCookedPayload::Storage)));
    } catch (const std::bad_alloc&) {
        self.stats.currentBytes -= charged;
        return Fail(Core::RuntimeResultCode::CapacityExceeded);
    }
    candidate.storage_->charged = charged;
    candidate.storage_->stats = &self.stats;
    self.stats.peakBytes = std::max(self.stats.peakBytes, self.stats.currentBytes);
    for (std::uint64_t offset = 0; offset < size;) {
        const auto count = static_cast<std::uint32_t>(
            std::min<std::uint64_t>(size - offset, self.limits.readChunkBytes));
        ByteReadTicket ticket;
        auto result = self.source.BeginRead({file.path, offset, count, self.session}, ticket);
        if (!result) {
            return result;
        }
        ByteReadCompletion completion;
        for (;;) {
            result = self.source.Poll(ticket, completion);
            if (!result) {
                (void)self.source.Cancel(ticket);
                return result;
            }
            if (completion.state != ByteReadState::Pending) {
                break;
            }
            std::this_thread::yield();
        }
        if (completion.state != ByteReadState::Ready || completion.bytes.size != count) {
            (void)self.source.Release(ticket);
            return completion.result ? Fail(Core::RuntimeResultCode::IoFailure) : completion.result;
        }
        std::memcpy(candidate.storage_->bytes.get() + offset, completion.bytes.data, count);
        result = self.source.Release(ticket);
        if (!result) {
            return result;
        }
        offset += count;
    }
    auto result =
        ValidateCookedPayload({candidate.storage_->bytes.get(), static_cast<std::size_t>(size)},
                              file.payload, self.limits.validation, candidate.storage_->view);
    if (!result) {
        return result;
    }
    output = std::move(candidate);
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult ProjectContentLoader::LoadProject(const ProjectContentDesc& content,
                                                      LoadedProjectContent& output) {
    auto& self = *impl_;
    if (self.owner != std::this_thread::get_id()) {
        return Fail(Core::RuntimeResultCode::ThreadViolation);
    }
    const auto begin = std::chrono::steady_clock::now();
    LoadedProjectContent candidate;
    Core::RuntimeResult result = Core::RuntimeResult::Success();
    if (!content.ValidCatalog())
        return Fail(Core::RuntimeResultCode::DataInvalid);
    const auto files = content.Files();
    try {
        candidate.payloads.resize(files.size());
    } catch (const std::bad_alloc&) {
        return Fail(Core::RuntimeResultCode::CapacityExceeded);
    }
    candidate.count = static_cast<std::uint32_t>(files.size());
    for (std::size_t index = 0; index < files.size(); ++index) {
        if (!content.counted && files[index].payload.kind != static_cast<AssetKind>(index + 1)) {
            result = Fail(Core::RuntimeResultCode::DataInvalid);
            break;
        }
        result = Load(files[index], candidate.payloads[index]);
        if (!result) {
            break;
        }
    }
    if (result) {
        struct PayloadIndexEntry final {
            AssetId id{};
            ContentKey key{};
            AssetTypeId typeId{};
        };
        auto lessByIdKey = [](const PayloadIndexEntry& a, const PayloadIndexEntry& b) noexcept {
            if (a.id.bytes != b.id.bytes)
                return a.id.bytes < b.id.bytes;
            return a.key.bytes < b.key.bytes;
        };
        auto lessByAssetId = [](const AssetId& a, const AssetId& b) noexcept {
            return a.bytes < b.bytes;
        };
        std::vector<PayloadIndexEntry> byIdKey;
        std::vector<AssetId> textureIds;
        try {
            byIdKey.reserve(candidate.count);
            for (std::size_t j = 0; j < candidate.count; ++j) {
                const auto& desc = candidate.payloads[j].View().descriptor;
                const AssetTypeId tid = desc.ResolvedTypeId();
                byIdKey.push_back({desc.id, desc.key, tid});
                if (tid == kAssetTypeTexture) {
                    textureIds.push_back(desc.id);
                }
            }
        } catch (const std::bad_alloc&) {
            result = Fail(Core::RuntimeResultCode::CapacityExceeded);
        }
        if (result) {
            std::sort(byIdKey.begin(), byIdKey.end(), lessByIdKey);
            std::sort(textureIds.begin(), textureIds.end(), lessByAssetId);
            auto verifyDepChunk = [&](AssetTypeId ownerType, const CookedPayloadView& view,
                                      const CookedChunk& deps) -> bool {
                for (std::uint32_t d = 0; d < deps.count; ++d) {
                    const auto* row = view.bytes.data + deps.offset + std::uint64_t(d) * 48;
                    PayloadIndexEntry needle{};
                    std::memcpy(needle.id.bytes.data(), row, 16);
                    std::memcpy(needle.key.bytes.data(), row + 16, 32);
                    bool matched = false;
                    for (auto it = std::lower_bound(byIdKey.begin(), byIdKey.end(), needle,
                                                    lessByIdKey);
                         it != byIdKey.end() && it->id == needle.id && it->key == needle.key;
                         ++it) {
                        if (ownerType == kAssetTypeMesh)
                            matched = (it->typeId == kAssetTypeMaterial);
                        else if (ownerType == kAssetTypeWorldDoc)
                            matched = (it->typeId == kAssetTypeLevelDoc);
                        else if (ownerType == kAssetTypeLevelDoc)
                            matched = (it->typeId == kAssetTypeMesh ||
                                       it->typeId == kAssetTypeTexture ||
                                       it->typeId == kAssetTypeMaterial ||
                                       it->typeId == kAssetTypeLevelDoc ||
                                       it->typeId == kAssetTypeModelDoc);
                        else if (ownerType == kAssetTypeModelDoc)
                            matched = (it->typeId == kAssetTypeMesh ||
                                       it->typeId == kAssetTypeMaterial);
                        else
                            matched = it->typeId.IsValid();
                        if (matched)
                            break;
                    }
                    if (!matched) {
                        return false;
                    }
                }
                return true;
            };
            for (std::size_t i = 0; i < candidate.count; ++i) {
                const auto& view = candidate.payloads[i].View();
                const AssetTypeId ownerType = view.descriptor.ResolvedTypeId();
                if (ownerType == kAssetTypeMesh && view.chunkCount == 5 &&
                    view.chunks[4].tag == kChunkTagDeps) {
                    if (!verifyDepChunk(ownerType, view, view.chunks[4])) {
                        result = Fail(Core::RuntimeResultCode::DataInvalid);
                        break;
                    }
                } else if (ownerType == kAssetTypeWorldDoc || ownerType == kAssetTypeLevelDoc ||
                           ownerType == kAssetTypeModelDoc) {
                    if (!verifyDepChunk(ownerType, view, view.chunks[1])) {
                        result = Fail(Core::RuntimeResultCode::DataInvalid);
                        break;
                    }
                } else if (ownerType != kAssetTypeMaterial) {
                    for (std::uint32_t c = 0; c < view.chunkCount; ++c) {
                        if (view.chunks[c].tag == kChunkTagDeps) {
                            if (!verifyDepChunk(ownerType, view, view.chunks[c])) {
                                result = Fail(Core::RuntimeResultCode::DataInvalid);
                                break;
                            }
                        }
                    }
                    if (!result)
                        break;
                }
                const auto& material = view;
                if (ownerType != kAssetTypeMaterial)
                    continue;
                const auto& chunk = material.chunks[0];
                if (chunk.length != 64)
                    continue;
                AssetId texId{};
                std::memcpy(texId.bytes.data(), material.bytes.data + chunk.offset + 48, 16);
                if (!std::binary_search(textureIds.begin(), textureIds.end(), texId,
                                        lessByAssetId)) {
                    result = Fail(Core::RuntimeResultCode::DataInvalid);
                    break;
                }
            }
        }
    }
    self.stats.blockingMicroseconds +=
        static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(
                                       std::chrono::steady_clock::now() - begin)
                                       .count());
    if (!result) {
        return result;
    }
    output = std::move(candidate);
    return Core::RuntimeResult::Success();
}
}
