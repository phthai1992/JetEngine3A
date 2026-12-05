#pragma once
// @je-contract: Docs/Architecture/Contracts/rendering.md | @je-adr: 0009, 0031, 0034

#include "Core/Public/Math.h"
#include "RuntimeResult.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace JetEngine::RenderBackend {

inline constexpr std::uint32_t kMaxMeshSections = 32;
inline constexpr std::uint32_t kMaxTextureMips = 16;

// Handles are engine-owned, generation- and device-epoch-checked identifiers,
// never backend pointers. A handle remains valid only while the backend that
// created it is alive and until the matching Destroy operation is called.
template <typename Tag> class RenderHandle final {
public:
    constexpr RenderHandle() noexcept = default;
    constexpr RenderHandle(std::uint32_t index, std::uint32_t generation,
                           std::uint64_t deviceEpoch = 1) noexcept
        : index_(index), generation_(generation), deviceEpoch_(deviceEpoch) {
    }

    [[nodiscard]] constexpr bool IsValid() const noexcept {
        return index_ != InvalidIndex && generation_ != 0 && deviceEpoch_ != 0;
    }
    [[nodiscard]] constexpr std::uint32_t Index() const noexcept {
        return index_;
    }
    [[nodiscard]] constexpr std::uint32_t Generation() const noexcept {
        return generation_;
    }
    [[nodiscard]] constexpr std::uint64_t DeviceEpoch() const noexcept {
        return deviceEpoch_;
    }

    friend constexpr bool operator==(RenderHandle lhs, RenderHandle rhs) noexcept {
        return lhs.index_ == rhs.index_ && lhs.generation_ == rhs.generation_ &&
               lhs.deviceEpoch_ == rhs.deviceEpoch_;
    }
    friend constexpr bool operator!=(RenderHandle lhs, RenderHandle rhs) noexcept {
        return !(lhs == rhs);
    }

private:
    static constexpr std::uint32_t InvalidIndex = std::numeric_limits<std::uint32_t>::max();

    std::uint32_t index_ = InvalidIndex;
    std::uint32_t generation_ = 0;
    std::uint64_t deviceEpoch_ = 0;
};

struct MeshTag;
struct TextureTag;
struct MaterialTemplateTag;
struct MaterialInstanceTag;
struct EnvironmentTag;

using MeshHandle = RenderHandle<MeshTag>;
using TextureHandle = RenderHandle<TextureTag>;
using MaterialTemplateHandle = RenderHandle<MaterialTemplateTag>;
using MaterialInstanceHandle = RenderHandle<MaterialInstanceTag>;
using EnvironmentHandle = RenderHandle<EnvironmentTag>;

enum class SurfaceFormat : std::uint8_t {
    Unknown,
    R8G8B8A8Unorm,
    B8G8R8A8Unorm,
    R8G8B8A8Srgb,
};

struct Color final {
    float red = 0.0F;
    float green = 0.0F;
    float blue = 0.0F;
    float alpha = 1.0F;
};

// Engine-owned value describing one presentation surface generation. Carries
// no native OS window, swapchain, or backend pointer. Caller supplies width,
// height, and generation before LoadRenderSurface; backend fills colorFormat
// and imageCount on success.
struct RenderSurfaceDesc final {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    SurfaceFormat colorFormat = SurfaceFormat::Unknown;
    std::uint32_t imageCount = 0;
    std::uint64_t generation = 0;

    [[nodiscard]] bool HasDrawableExtent() const noexcept {
        return width > 0 && height > 0;
    }
    [[nodiscard]] bool IsUsable() const noexcept {
        return HasDrawableExtent() && colorFormat != SurfaceFormat::Unknown && imageCount > 0 &&
               generation > 0;
    }
};

struct MeshSectionRange final {
    std::uint32_t firstIndex = 0;
    std::uint32_t indexCount = 0;
    std::uint32_t slotIndex = 0;
};

// Borrowed upload descriptor for CreateMeshAsync. The backend copies all
// referenced vertex, index, and section data before CreateMeshAsync returns.
struct MeshUploadDesc final {
    const void* vertexData = nullptr;
    std::size_t vertexBytes = 0;
    std::uint32_t vertexStride = 32;
    std::uint32_t vertexCount = 0;

    const void* indexData = nullptr;
    std::size_t indexBytes = 0;
    std::uint32_t indexStride = 2;
    std::uint32_t indexCount = 0;

    const MeshSectionRange* sections = nullptr;
    std::uint32_t sectionCount = 0;

    std::array<float, 3> boundsMin{0.0F, 0.0F, 0.0F};
    std::array<float, 3> boundsMax{0.0F, 0.0F, 0.0F};

    [[nodiscard]] bool IsValid() const noexcept {
        if (!vertexData || !indexData || (vertexStride != 32 && vertexStride != 48) ||
            vertexCount == 0 || indexCount == 0 || (indexStride != 2 && indexStride != 4) ||
            !sections || sectionCount == 0 || sectionCount > kMaxMeshSections) {
            return false;
        }
        if (vertexBytes != static_cast<std::size_t>(vertexCount) * vertexStride ||
            indexBytes != static_cast<std::size_t>(indexCount) * indexStride) {
            return false;
        }
        for (std::size_t axis = 0; axis < 3; ++axis) {
            if (!std::isfinite(boundsMin[axis]) || !std::isfinite(boundsMax[axis]) ||
                boundsMin[axis] > boundsMax[axis]) {
                return false;
            }
        }
        for (std::uint32_t s = 0; s < sectionCount; ++s) {
            const auto& sec = sections[s];
            if (sec.indexCount == 0 || sec.firstIndex > indexCount ||
                sec.indexCount > indexCount - sec.firstIndex) {
                return false;
            }
        }
        return true;
    }
};

struct TextureMipData final {
    const void* data = nullptr;
    std::size_t byteSize = 0;
    std::uint32_t rowBytes = 0;
};

// Borrowed RGBA8 2D texture upload descriptor for CreateTexture2DAsync.
// The backend copies all mip bytes before CreateTexture2DAsync returns.
struct Texture2DDesc final {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t mipCount = 1;
    bool srgb = false;
    const TextureMipData* mips = nullptr;

    [[nodiscard]] bool IsValid() const noexcept {
        if (width == 0 || height == 0 || mipCount == 0 || mipCount > kMaxTextureMips || !mips) {
            return false;
        }
        for (std::uint32_t m = 0; m < mipCount; ++m) {
            if (!mips[m].data || mips[m].byteSize == 0 || mips[m].rowBytes == 0) {
                return false;
            }
        }
        return true;
    }
};

enum class SamplerFilter : std::uint8_t { Nearest, Linear };
enum class SamplerAddress : std::uint8_t { Clamp, Repeat };

struct SamplerDesc final {
    SamplerFilter minFilter = SamplerFilter::Linear;
    SamplerFilter magFilter = SamplerFilter::Linear;
    SamplerAddress addressU = SamplerAddress::Repeat;
    SamplerAddress addressV = SamplerAddress::Repeat;
};

// OCP-ready material parameter binding descriptor. New material parameters
// (e.g., PBR scalars, vectors, or textures) extend by parameter name/type
// without changing IRenderResourceService or RenderDrawItem contracts.
enum class MaterialParamType : std::uint8_t {
    Float,
    Vec2,
    Vec3,
    Vec4,
    Mat4,
    Texture2D,
};

struct MaterialParamValue final {
    const char* name = nullptr;
    MaterialParamType type = MaterialParamType::Float;
    float floatValue = 0.0F;
    Math::Vec2 vec2Value{};
    Math::Vec3 vec3Value{};
    Math::Vec4 vec4Value{};
    Math::Mat4 mat4Value = Math::Mat4::Identity();
    TextureHandle texture{};
    SamplerDesc sampler{};

    static MaterialParamValue MakeFloat(const char* paramName, float value) noexcept {
        MaterialParamValue out{};
        out.name = paramName;
        out.type = MaterialParamType::Float;
        out.floatValue = value;
        return out;
    }
    static MaterialParamValue MakeVec2(const char* paramName, const Math::Vec2& value) noexcept {
        MaterialParamValue out{};
        out.name = paramName;
        out.type = MaterialParamType::Vec2;
        out.vec2Value = value;
        return out;
    }
    static MaterialParamValue MakeVec3(const char* paramName, const Math::Vec3& value) noexcept {
        MaterialParamValue out{};
        out.name = paramName;
        out.type = MaterialParamType::Vec3;
        out.vec3Value = value;
        return out;
    }
    static MaterialParamValue MakeVec4(const char* paramName, const Math::Vec4& value) noexcept {
        MaterialParamValue out{};
        out.name = paramName;
        out.type = MaterialParamType::Vec4;
        out.vec4Value = value;
        return out;
    }
    static MaterialParamValue MakeMat4(const char* paramName, const Math::Mat4& value) noexcept {
        MaterialParamValue out{};
        out.name = paramName;
        out.type = MaterialParamType::Mat4;
        out.mat4Value = value;
        return out;
    }
    static MaterialParamValue MakeTexture2D(const char* paramName, TextureHandle tex,
                                            SamplerDesc smp = {}) noexcept {
        MaterialParamValue out{};
        out.name = paramName;
        out.type = MaterialParamType::Texture2D;
        out.texture = tex;
        out.sampler = smp;
        return out;
    }
};

struct MaterialInstanceOptions final {
    float alphaCutoff = 0.5F;
    bool doubleSided = false;
};

enum class CubemapPixelFormat : std::uint8_t {
    R11G11B10F,
};

struct CubemapFaceMipData final {
    const void* data = nullptr;
    std::size_t byteSize = 0;
    std::uint32_t rowBytes = 0;
};

struct EnvironmentUploadDesc final {
    CubemapPixelFormat format = CubemapPixelFormat::R11G11B10F;
    std::uint32_t iblSize = 0;
    std::uint32_t iblMipCount = 0;
    const CubemapFaceMipData* iblFaceMips = nullptr; // iblMipCount * 6 (mip-major, face-minor)
    std::uint32_t skyboxSize = 0;
    const CubemapFaceMipData* skyboxFaces = nullptr; // 6 faces
    std::array<Math::Vec3, 9> sh3Irradiance{};
    float defaultIntensityLux = 30000.0F;

    [[nodiscard]] bool IsValid() const noexcept {
        if (iblSize == 0 || iblMipCount == 0 || iblMipCount > kMaxTextureMips || !iblFaceMips ||
            skyboxSize == 0 || !skyboxFaces || !std::isfinite(defaultIntensityLux) ||
            defaultIntensityLux < 0.0F) {
            return false;
        }
        for (const auto& c : sh3Irradiance) {
            if (!std::isfinite(c.x) || !std::isfinite(c.y) || !std::isfinite(c.z)) {
                return false;
            }
        }
        for (std::uint32_t i = 0; i < iblMipCount * 6u; ++i) {
            if (!iblFaceMips[i].data || iblFaceMips[i].byteSize == 0 ||
                iblFaceMips[i].rowBytes == 0) {
                return false;
            }
        }
        for (std::uint32_t f = 0; f < 6u; ++f) {
            if (!skyboxFaces[f].data || skyboxFaces[f].byteSize == 0 ||
                skyboxFaces[f].rowBytes == 0) {
                return false;
            }
        }
        return true;
    }
};

enum class RenderQualityProfile : std::uint8_t {
    DesktopDefault,
    MobileDefault,
};

enum class ToneMappingMode : std::uint8_t {
    AcesFilmic = 0,
    Linear = 1,
};

struct RenderSkyLightState final {
    EnvironmentHandle environment{};
    float intensityLux = 30000.0F;
    float yawRadians = 0.0F;
    Color solidColor{0.025F, 0.045F, 0.09F, 1.0F};
    bool showSkybox = true;
    bool enabled = false;
};

enum class RenderLightType : std::uint8_t {
    Directional = 0,
    Point = 1,
    Spot = 2,
};

inline constexpr std::size_t kMaxScenePunctualLights = 32;
inline constexpr std::size_t kMaxSceneLights = 33;

struct RenderLightItem final {
    std::uint64_t objectId = 0;
    RenderLightType type = RenderLightType::Point;
    Math::Vec3 position{0.0F, 0.0F, 0.0F};
    Math::Vec3 direction{0.0F, 0.0F, -1.0F};
    Math::Vec3 color{1.0F, 1.0F, 1.0F};
    float intensity = 1000.0F;
    float falloffRadius = 10.0F;
    float innerConeRadians = 0.35F;
    float outerConeRadians = 0.65F;
    std::int32_t priority = 0;
    bool castShadows = false;
    float shadowDistance = 60.0F;
};

// One drawable submission item consumed by ISceneSubmitter::SubmitScene.
// `materials` is a borrowed slice of `materialCount` handles paired 1:1 with
// the mesh's section ranges for the duration of SubmitScene.
struct RenderDrawItem final {
    std::uint64_t objectId = 0;
    Math::Mat4 worldTransform = Math::Mat4::Identity();
    MeshHandle mesh{};
    const MaterialInstanceHandle* materials = nullptr;
    std::uint32_t materialCount = 0;
};

struct RenderFrameView final {
    Math::Mat4 view = Math::Mat4::Identity();
    Math::Mat4 projection = Math::Mat4::Identity();
    std::uint32_t viewportWidth = 0;
    std::uint32_t viewportHeight = 0;
    std::uint64_t surfaceGeneration = 0;
    std::uint64_t frameNumber = 0;
    std::uint64_t deviceEpoch = 0;
    Color clearColor{0.025F, 0.045F, 0.09F, 1.0F};
    float exposureEv100 = 13.5F;
    ToneMappingMode toneMapping = ToneMappingMode::AcesFilmic;
    RenderSkyLightState skyLight{};
};

// Immutable per-frame scene submission descriptor passed to ISceneSubmitter::SubmitScene.
// `items` and `lights` slices are borrowed for the duration of SubmitScene only.
struct RenderSceneSubmission final {
    RenderFrameView view{};
    const RenderDrawItem* items = nullptr;
    std::size_t itemCount = 0;
    const RenderLightItem* lights = nullptr;
    std::size_t lightCount = 0;
};

enum class SubmitStatus : std::uint8_t {
    Submitted,
    Skipped,
    Failed,
};

struct SubmitResult final {
    SubmitStatus status = SubmitStatus::Skipped;
    Core::RuntimeResult result = Core::RuntimeResult::Success();
};

struct UploadTicket final {
    std::uint64_t deviceEpoch = 0;
    std::uint64_t serial = 0;

    [[nodiscard]] constexpr bool IsValid() const noexcept {
        return deviceEpoch != 0 && serial != 0;
    }
    friend constexpr bool operator==(UploadTicket lhs, UploadTicket rhs) noexcept {
        return lhs.deviceEpoch == rhs.deviceEpoch && lhs.serial == rhs.serial;
    }
    friend constexpr bool operator!=(UploadTicket lhs, UploadTicket rhs) noexcept {
        return !(lhs == rhs);
    }
};

enum class UploadState : std::uint8_t {
    Pending,
    Completed,
    Failed,
    Cancelled,
};

struct UploadStatus final {
    UploadState state = UploadState::Pending;
    Core::RuntimeResult result = Core::RuntimeResult::Success();
};

struct RenderCapabilities final {
    bool indexedDraws = false;
    bool texturesRGBA8 = false;
    bool samplers = false;
    bool materialTemplates = false;
    bool trackedUploads = false;
    std::uint32_t maxTextureDimension = 0;
    std::uint64_t maxUploadBytes = 0;
};

enum class DeviceHealth : std::uint8_t {
    Unknown,
    Ready,
    Lost,
    Failed,
};

// Explicit resource and memory budget ledger. `retiringBytes` is a subset of
// `allocatedBytes` and must never be double-counted.
struct RenderResourceStats final {
    std::uint64_t allocatedBytes = 0;
    std::uint64_t residentBytes = 0;
    std::uint64_t uploadingBytes = 0;
    std::uint64_t retiringBytes = 0;
    std::uint64_t reservedBytes = 0;
    std::uint64_t peakAllocatedBytes = 0;
    std::uint64_t peakRetiringBytes = 0;
    std::uint64_t uploadBytesThisFrame = 0;
    std::uint64_t cpuUploadCopyBytes = 0;
    std::uint64_t peakCpuUploadCopyBytes = 0;
    std::uint64_t cpuMappedStagingBytes = 0;
    std::uint64_t metadataBytes = 0;
    std::uint64_t submittedSerial = 0;
    std::uint64_t completedSerial = 0;
    std::uint32_t resources = 0;
    std::uint32_t pendingUploads = 0;
};

inline Core::RuntimeResult
BackendFailure(Core::RuntimeResultCode code, const char* stage,
               const char* message = "Render backend operation rejected.") {
    return Core::RuntimeResult::Failure(code, stage, message,
                                        Core::RuntimeResultSeverity::Recoverable);
}

} // namespace JetEngine::RenderBackend
