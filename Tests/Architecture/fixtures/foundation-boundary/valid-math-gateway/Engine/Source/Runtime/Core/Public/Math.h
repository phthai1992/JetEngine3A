#pragma once

#include <cmath>
#include <cstddef>

namespace JetEngine::Math {
struct Vec2 { float x = 0.0f; float y = 0.0f; };
struct Vec3 { float x = 0.0f; float y = 0.0f; float z = 0.0f; };
struct alignas(16) Vec4 { float x = 0.0f; float y = 0.0f; float z = 0.0f; float w = 0.0f; };
struct alignas(16) Quaternion { float x = 0.0f; float y = 0.0f; float z = 0.0f; float w = 1.0f; };
struct Mat3 { Vec3 cols[3]; };
struct alignas(16) Mat4 { Vec4 cols[4]; };
struct Transform { Vec3 translation{}; Quaternion rotation{}; Vec3 scale{1.0f, 1.0f, 1.0f}; };
} // namespace JetEngine::Math
