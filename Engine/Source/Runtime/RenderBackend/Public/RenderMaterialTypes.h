#pragma once
// @je-contract: Docs/Architecture/Contracts/rendering.md | @je-adr: 0031, 0034, 0039

#include "RenderHandle.h"
#include "RenderSurfaceTypes.h"
#include "Core/Public/Math.h"
#include <array>
#include <cstring>
#include <cstddef>

namespace JetEngine::RenderBackend {

struct ShaderPackageDesc {
    std::uint32_t backendTag = kShaderBackendFilament;
    const std::uint8_t* bytes = nullptr;
    std::size_t byteSize = 0;
};

enum class SamplerFilter : std::uint8_t { Nearest, Linear };
enum class SamplerAddress : std::uint8_t { Clamp, Repeat };
using SamplerWrap = SamplerAddress;

struct SamplerDesc final {
    SamplerFilter minFilter = SamplerFilter::Linear;
    SamplerFilter magFilter = SamplerFilter::Linear;
    SamplerAddress addressU = SamplerAddress::Repeat;
    SamplerAddress addressV = SamplerAddress::Repeat;
};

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

enum class MaterialAlphaMode : std::uint8_t { Opaque, Masked, Translucent };

struct MaterialInstanceOptions final {
    float alphaCutoff = 0.5F;
    bool doubleSided = false;
};

inline constexpr std::size_t kMaxDrawCustomParams = 8;

struct MaterialParameterBlock final {
    std::array<MaterialParamValue, kMaxDrawCustomParams> params{};
    std::uint32_t count = 0;

    [[nodiscard]] bool Set(const MaterialParamValue& value) noexcept {
        if (value.name == nullptr || value.name[0] == '\0') {
            return false;
        }
        for (std::uint32_t i = 0; i < count; ++i) {
            if (params[i].name != nullptr && std::strcmp(params[i].name, value.name) == 0) {
                params[i] = value;
                return true;
            }
        }
        if (count < kMaxDrawCustomParams) {
            params[count++] = value;
            return true;
        }
        return false;
    }
    void Clear() noexcept { count = 0; }
};

} // namespace JetEngine::RenderBackend
