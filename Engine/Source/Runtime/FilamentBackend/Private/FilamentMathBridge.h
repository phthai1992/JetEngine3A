#pragma once

#include "Core/Public/Math.h"

#include <filament/Box.h>
#include <math/mat4.h>
#include <math/vec2.h>
#include <math/vec3.h>
#include <math/vec4.h>

#include <array>
#include <cstring>
#include <type_traits>

namespace JetEngine::FilamentBackend::Private {

static_assert(sizeof(Math::Mat4) == 64, "JetEngine::Math::Mat4 must be 64 bytes.");
static_assert(sizeof(Math::Mat4) == sizeof(filament::math::mat4f),
              "JetEngine::Math::Mat4 must match filament::math::mat4f size.");
static_assert(alignof(Math::Mat4) == 16, "JetEngine::Math::Mat4 must be 16-byte aligned.");
static_assert(alignof(Math::Mat4) >= alignof(filament::math::mat4f),
              "JetEngine::Math::Mat4 alignment must satisfy filament::math::mat4f.");
static_assert(std::is_trivially_copyable_v<Math::Mat4>,
              "JetEngine::Math::Mat4 must be trivially copyable for zero-overhead bridge.");

inline filament::math::mat4f ToFilamentMat4f(const Math::Mat4& m) noexcept {
    filament::math::mat4f out;
    std::memcpy(&out, &m, sizeof(out));
    return out;
}

inline Math::Mat4 FromFilamentMat4f(const filament::math::mat4f& m) noexcept {
    Math::Mat4 out = Math::Mat4::Identity();
    std::memcpy(&out, &m, sizeof(out));
    return out;
}

inline filament::math::mat4 ToFilamentMat4d(const Math::Mat4& m) noexcept {
    const filament::math::mat4f mf = ToFilamentMat4f(m);
    return filament::math::mat4(mf);
}

inline filament::math::float2 ToFilamentFloat2(const Math::Vec2& v) noexcept {
    return filament::math::float2{v.x, v.y};
}

inline filament::math::float3 ToFilamentFloat3(const Math::Vec3& v) noexcept {
    return filament::math::float3{v.x, v.y, v.z};
}

inline filament::math::float4 ToFilamentFloat4(const Math::Vec4& v) noexcept {
    return filament::math::float4{v.x, v.y, v.z, v.w};
}

inline filament::Box ToFilamentBox(const std::array<float, 3>& boundsMin,
                                   const std::array<float, 3>& boundsMax) noexcept {
    filament::Box box{};
    box.set(filament::math::float3{boundsMin[0], boundsMin[1], boundsMin[2]},
            filament::math::float3{boundsMax[0], boundsMax[1], boundsMax[2]});
    return box;
}

} // namespace JetEngine::FilamentBackend::Private
