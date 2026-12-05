#pragma once
// @je-contract: Docs/Architecture/Contracts/errors-and-numerics.md | @je-adr: 0018, 0030

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace JetEngine::Math {

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;

    constexpr Vec2() noexcept = default;
    constexpr Vec2(float x_, float y_) noexcept : x(x_), y(y_) {
    }
    explicit constexpr Vec2(float scalar) noexcept : x(scalar), y(scalar) {
    }

    constexpr float& operator[](std::size_t index) noexcept {
        return index == 0 ? x : y;
    }
    constexpr const float& operator[](std::size_t index) const noexcept {
        return index == 0 ? x : y;
    }

    constexpr Vec2 operator-() const noexcept {
        return Vec2(-x, -y);
    }

    constexpr Vec2& operator+=(const Vec2& rhs) noexcept {
        x += rhs.x;
        y += rhs.y;
        return *this;
    }
    constexpr Vec2& operator-=(const Vec2& rhs) noexcept {
        x -= rhs.x;
        y -= rhs.y;
        return *this;
    }
    constexpr Vec2& operator*=(float scalar) noexcept {
        x *= scalar;
        y *= scalar;
        return *this;
    }
    constexpr Vec2& operator/=(float scalar) noexcept {
        x /= scalar;
        y /= scalar;
        return *this;
    }

    [[nodiscard]] static constexpr float Dot(const Vec2& a, const Vec2& b) noexcept {
        return a.x * b.x + a.y * b.y;
    }

    [[nodiscard]] constexpr float LengthSquared() const noexcept {
        return Dot(*this, *this);
    }
    [[nodiscard]] float Length() const noexcept {
        return std::sqrt(LengthSquared());
    }

    [[nodiscard]] Vec2 Normalize() const noexcept {
        const float len = Length();
        if (len <= 0.0f || !std::isfinite(len)) {
            return Vec2(0.0f, 0.0f);
        }
        return Vec2(x / len, y / len);
    }
};

constexpr Vec2 operator+(const Vec2& a, const Vec2& b) noexcept {
    return Vec2(a.x + b.x, a.y + b.y);
}
constexpr Vec2 operator-(const Vec2& a, const Vec2& b) noexcept {
    return Vec2(a.x - b.x, a.y - b.y);
}
constexpr Vec2 operator*(const Vec2& v, float scalar) noexcept {
    return Vec2(v.x * scalar, v.y * scalar);
}
constexpr Vec2 operator*(float scalar, const Vec2& v) noexcept {
    return Vec2(scalar * v.x, scalar * v.y);
}
constexpr Vec2 operator*(const Vec2& a, const Vec2& b) noexcept {
    return Vec2(a.x * b.x, a.y * b.y);
}
constexpr Vec2 operator/(const Vec2& v, float scalar) noexcept {
    return Vec2(v.x / scalar, v.y / scalar);
}
constexpr Vec2 operator/(const Vec2& a, const Vec2& b) noexcept {
    return Vec2(a.x / b.x, a.y / b.y);
}
constexpr bool operator==(const Vec2& a, const Vec2& b) noexcept {
    return a.x == b.x && a.y == b.y;
}
constexpr bool operator!=(const Vec2& a, const Vec2& b) noexcept {
    return !(a == b);
}

[[nodiscard]] constexpr float Dot(const Vec2& a, const Vec2& b) noexcept {
    return Vec2::Dot(a, b);
}
[[nodiscard]] constexpr float LengthSquared(const Vec2& v) noexcept {
    return v.LengthSquared();
}
[[nodiscard]] inline float Length(const Vec2& v) noexcept {
    return v.Length();
}
[[nodiscard]] inline Vec2 Normalize(const Vec2& v) noexcept {
    return v.Normalize();
}

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    constexpr Vec3() noexcept = default;
    constexpr Vec3(float x_, float y_, float z_) noexcept : x(x_), y(y_), z(z_) {
    }
    explicit constexpr Vec3(float scalar) noexcept : x(scalar), y(scalar), z(scalar) {
    }

    constexpr float& operator[](std::size_t index) noexcept {
        return index == 0 ? x : (index == 1 ? y : z);
    }
    constexpr const float& operator[](std::size_t index) const noexcept {
        return index == 0 ? x : (index == 1 ? y : z);
    }

    constexpr Vec3 operator-() const noexcept {
        return Vec3(-x, -y, -z);
    }

    constexpr Vec3& operator+=(const Vec3& rhs) noexcept {
        x += rhs.x;
        y += rhs.y;
        z += rhs.z;
        return *this;
    }
    constexpr Vec3& operator-=(const Vec3& rhs) noexcept {
        x -= rhs.x;
        y -= rhs.y;
        z -= rhs.z;
        return *this;
    }
    constexpr Vec3& operator*=(float scalar) noexcept {
        x *= scalar;
        y *= scalar;
        z *= scalar;
        return *this;
    }
    constexpr Vec3& operator/=(float scalar) noexcept {
        x /= scalar;
        y /= scalar;
        z /= scalar;
        return *this;
    }

    [[nodiscard]] static constexpr float Dot(const Vec3& a, const Vec3& b) noexcept {
        return a.x * b.x + a.y * b.y + a.z * b.z;
    }

    [[nodiscard]] static constexpr Vec3 Cross(const Vec3& a, const Vec3& b) noexcept {
        return Vec3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
    }

    [[nodiscard]] constexpr float LengthSquared() const noexcept {
        return Dot(*this, *this);
    }
    [[nodiscard]] float Length() const noexcept {
        return std::sqrt(LengthSquared());
    }

    [[nodiscard]] Vec3 Normalize() const noexcept {
        const float len = Length();
        if (len <= 0.0f || !std::isfinite(len)) {
            return Vec3(0.0f, 0.0f, 0.0f);
        }
        return Vec3(x / len, y / len, z / len);
    }
};

constexpr Vec3 operator+(const Vec3& a, const Vec3& b) noexcept {
    return Vec3(a.x + b.x, a.y + b.y, a.z + b.z);
}
constexpr Vec3 operator-(const Vec3& a, const Vec3& b) noexcept {
    return Vec3(a.x - b.x, a.y - b.y, a.z - b.z);
}
constexpr Vec3 operator*(const Vec3& v, float scalar) noexcept {
    return Vec3(v.x * scalar, v.y * scalar, v.z * scalar);
}
constexpr Vec3 operator*(float scalar, const Vec3& v) noexcept {
    return Vec3(scalar * v.x, scalar * v.y, scalar * v.z);
}
constexpr Vec3 operator*(const Vec3& a, const Vec3& b) noexcept {
    return Vec3(a.x * b.x, a.y * b.y, a.z * b.z);
}
constexpr Vec3 operator/(const Vec3& v, float scalar) noexcept {
    return Vec3(v.x / scalar, v.y / scalar, v.z / scalar);
}
constexpr Vec3 operator/(const Vec3& a, const Vec3& b) noexcept {
    return Vec3(a.x / b.x, a.y / b.y, a.z / b.z);
}
constexpr bool operator==(const Vec3& a, const Vec3& b) noexcept {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}
constexpr bool operator!=(const Vec3& a, const Vec3& b) noexcept {
    return !(a == b);
}

[[nodiscard]] constexpr float Dot(const Vec3& a, const Vec3& b) noexcept {
    return Vec3::Dot(a, b);
}
[[nodiscard]] constexpr Vec3 Cross(const Vec3& a, const Vec3& b) noexcept {
    return Vec3::Cross(a, b);
}
[[nodiscard]] constexpr float LengthSquared(const Vec3& v) noexcept {
    return v.LengthSquared();
}
[[nodiscard]] inline float Length(const Vec3& v) noexcept {
    return v.Length();
}
[[nodiscard]] inline Vec3 Normalize(const Vec3& v) noexcept {
    return v.Normalize();
}

struct alignas(16) Vec4 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 0.0f;

    constexpr Vec4() noexcept = default;
    constexpr Vec4(float x_, float y_, float z_, float w_) noexcept : x(x_), y(y_), z(z_), w(w_) {
    }
    constexpr Vec4(const Vec3& v, float w_) noexcept : x(v.x), y(v.y), z(v.z), w(w_) {
    }
    explicit constexpr Vec4(float scalar) noexcept : x(scalar), y(scalar), z(scalar), w(scalar) {
    }

    constexpr float& operator[](std::size_t index) noexcept {
        return index == 0 ? x : (index == 1 ? y : (index == 2 ? z : w));
    }
    constexpr const float& operator[](std::size_t index) const noexcept {
        return index == 0 ? x : (index == 1 ? y : (index == 2 ? z : w));
    }

    [[nodiscard]] constexpr Vec3 Xyz() const noexcept {
        return Vec3(x, y, z);
    }

    constexpr Vec4 operator-() const noexcept {
        return Vec4(-x, -y, -z, -w);
    }

    constexpr Vec4& operator+=(const Vec4& rhs) noexcept {
        x += rhs.x;
        y += rhs.y;
        z += rhs.z;
        w += rhs.w;
        return *this;
    }
    constexpr Vec4& operator-=(const Vec4& rhs) noexcept {
        x -= rhs.x;
        y -= rhs.y;
        z -= rhs.z;
        w -= rhs.w;
        return *this;
    }
    constexpr Vec4& operator*=(float scalar) noexcept {
        x *= scalar;
        y *= scalar;
        z *= scalar;
        w *= scalar;
        return *this;
    }
    constexpr Vec4& operator/=(float scalar) noexcept {
        x /= scalar;
        y /= scalar;
        z /= scalar;
        w /= scalar;
        return *this;
    }

    [[nodiscard]] static constexpr float Dot(const Vec4& a, const Vec4& b) noexcept {
        return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
    }

    [[nodiscard]] constexpr float LengthSquared() const noexcept {
        return Dot(*this, *this);
    }
    [[nodiscard]] float Length() const noexcept {
        return std::sqrt(LengthSquared());
    }

    [[nodiscard]] Vec4 Normalize() const noexcept {
        const float len = Length();
        if (len <= 0.0f || !std::isfinite(len)) {
            return Vec4(0.0f, 0.0f, 0.0f, 0.0f);
        }
        return Vec4(x / len, y / len, z / len, w / len);
    }
};

static_assert(sizeof(Vec4) == 16 && alignof(Vec4) == 16,
              "Vec4 must be 16 bytes and 16-byte aligned.");

constexpr Vec4 operator+(const Vec4& a, const Vec4& b) noexcept {
    return Vec4(a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w);
}
constexpr Vec4 operator-(const Vec4& a, const Vec4& b) noexcept {
    return Vec4(a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w);
}
constexpr Vec4 operator*(const Vec4& v, float scalar) noexcept {
    return Vec4(v.x * scalar, v.y * scalar, v.z * scalar, v.w * scalar);
}
constexpr Vec4 operator*(float scalar, const Vec4& v) noexcept {
    return Vec4(scalar * v.x, scalar * v.y, scalar * v.z, scalar * v.w);
}
constexpr Vec4 operator*(const Vec4& a, const Vec4& b) noexcept {
    return Vec4(a.x * b.x, a.y * b.y, a.z * b.z, a.w * b.w);
}
constexpr Vec4 operator/(const Vec4& v, float scalar) noexcept {
    return Vec4(v.x / scalar, v.y / scalar, v.z / scalar, v.w / scalar);
}
constexpr Vec4 operator/(const Vec4& a, const Vec4& b) noexcept {
    return Vec4(a.x / b.x, a.y / b.y, a.z / b.z, a.w / b.w);
}
constexpr bool operator==(const Vec4& a, const Vec4& b) noexcept {
    return a.x == b.x && a.y == b.y && a.z == b.z && a.w == b.w;
}
constexpr bool operator!=(const Vec4& a, const Vec4& b) noexcept {
    return !(a == b);
}

[[nodiscard]] constexpr float Dot(const Vec4& a, const Vec4& b) noexcept {
    return Vec4::Dot(a, b);
}
[[nodiscard]] constexpr float LengthSquared(const Vec4& v) noexcept {
    return v.LengthSquared();
}
[[nodiscard]] inline float Length(const Vec4& v) noexcept {
    return v.Length();
}
[[nodiscard]] inline Vec4 Normalize(const Vec4& v) noexcept {
    return v.Normalize();
}

struct alignas(16) Quaternion {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 1.0f;

    constexpr Quaternion() noexcept = default;
    constexpr Quaternion(float x_, float y_, float z_, float w_) noexcept
        : x(x_), y(y_), z(z_), w(w_) {
    }

    constexpr float& operator[](std::size_t index) noexcept {
        return index == 0 ? x : (index == 1 ? y : (index == 2 ? z : w));
    }
    constexpr const float& operator[](std::size_t index) const noexcept {
        return index == 0 ? x : (index == 1 ? y : (index == 2 ? z : w));
    }

    [[nodiscard]] static constexpr Quaternion Identity() noexcept {
        return Quaternion(0.0f, 0.0f, 0.0f, 1.0f);
    }

    [[nodiscard]] static Quaternion RotationX(float radians) noexcept {
        const float half = radians * 0.5f;
        return Quaternion(std::sin(half), 0.0f, 0.0f, std::cos(half));
    }

    [[nodiscard]] static Quaternion RotationY(float radians) noexcept {
        const float half = radians * 0.5f;
        return Quaternion(0.0f, std::sin(half), 0.0f, std::cos(half));
    }

    [[nodiscard]] static Quaternion RotationZ(float radians) noexcept {
        const float half = radians * 0.5f;
        return Quaternion(0.0f, 0.0f, std::sin(half), std::cos(half));
    }

    [[nodiscard]] static Quaternion RotationAxisAngle(const Vec3& axis, float radians) noexcept {
        const float len = axis.Length();
        if (len <= 0.0f || !std::isfinite(len)) {
            return Identity();
        }
        const float half = radians * 0.5f;
        const float s = std::sin(half) / len;
        return Quaternion(axis.x * s, axis.y * s, axis.z * s, std::cos(half));
    }

    [[nodiscard]] static constexpr Vec3 Rotate(const Quaternion& q, const Vec3& v) noexcept {
        const Vec3 qv(q.x, q.y, q.z);
        const Vec3 t = 2.0f * Vec3::Cross(qv, v);
        return v + q.w * t + Vec3::Cross(qv, t);
    }

    [[nodiscard]] constexpr Quaternion Conjugate() const noexcept {
        return Quaternion(-x, -y, -z, w);
    }

    [[nodiscard]] constexpr float LengthSquared() const noexcept {
        return x * x + y * y + z * z + w * w;
    }

    [[nodiscard]] float Length() const noexcept {
        return std::sqrt(LengthSquared());
    }

    [[nodiscard]] Quaternion Normalize() const noexcept {
        const float len = Length();
        if (len <= 0.0f || !std::isfinite(len)) {
            return Identity();
        }
        return Quaternion(x / len, y / len, z / len, w / len);
    }

    constexpr Quaternion operator-() const noexcept {
        return Quaternion(-x, -y, -z, -w);
    }
};

static_assert(sizeof(Quaternion) == 16 && alignof(Quaternion) == 16,
              "Quaternion must be 16 bytes and 16-byte aligned.");

constexpr Quaternion operator*(const Quaternion& a, const Quaternion& b) noexcept {
    return Quaternion(a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
                      a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
                      a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
                      a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z);
}

constexpr bool operator==(const Quaternion& a, const Quaternion& b) noexcept {
    return a.x == b.x && a.y == b.y && a.z == b.z && a.w == b.w;
}
constexpr bool operator!=(const Quaternion& a, const Quaternion& b) noexcept {
    return !(a == b);
}

[[nodiscard]] constexpr Vec3 Rotate(const Quaternion& q, const Vec3& v) noexcept {
    return Quaternion::Rotate(q, v);
}

struct Mat3 {
    Vec3 cols[3] = {
        Vec3(1.0f, 0.0f, 0.0f),
        Vec3(0.0f, 1.0f, 0.0f),
        Vec3(0.0f, 0.0f, 1.0f),
    };

    constexpr Mat3() noexcept = default;
    constexpr Mat3(const Vec3& col0, const Vec3& col1, const Vec3& col2) noexcept
        : cols{col0, col1, col2} {
    }

    [[nodiscard]] static constexpr Mat3 Identity() noexcept {
        return Mat3();
    }

    [[nodiscard]] static constexpr Mat3 Rotation(const Quaternion& q) noexcept {
        const float xx = q.x * q.x;
        const float yy = q.y * q.y;
        const float zz = q.z * q.z;
        const float xy = q.x * q.y;
        const float xz = q.x * q.z;
        const float yz = q.y * q.z;
        const float wx = q.w * q.x;
        const float wy = q.w * q.y;
        const float wz = q.w * q.z;
        return Mat3(Vec3(1.0f - 2.0f * (yy + zz), 2.0f * (xy + wz), 2.0f * (xz - wy)),
                    Vec3(2.0f * (xy - wz), 1.0f - 2.0f * (xx + zz), 2.0f * (yz + wx)),
                    Vec3(2.0f * (xz + wy), 2.0f * (yz - wx), 1.0f - 2.0f * (xx + yy)));
    }

    [[nodiscard]] constexpr Mat3 Transpose() const noexcept {
        return Mat3(Vec3(cols[0].x, cols[1].x, cols[2].x), Vec3(cols[0].y, cols[1].y, cols[2].y),
                    Vec3(cols[0].z, cols[1].z, cols[2].z));
    }

    [[nodiscard]] constexpr float Elem(int col, int row) const noexcept {
        return cols[static_cast<std::size_t>(col)][static_cast<std::size_t>(row)];
    }

    constexpr void SetElem(int col, int row, float value) noexcept {
        cols[static_cast<std::size_t>(col)][static_cast<std::size_t>(row)] = value;
    }

    [[nodiscard]] constexpr const Vec3& Col(int col) const noexcept {
        return cols[static_cast<std::size_t>(col)];
    }
    [[nodiscard]] constexpr Vec3& Col(int col) noexcept {
        return cols[static_cast<std::size_t>(col)];
    }

    constexpr Vec3& operator[](std::size_t col) noexcept {
        return cols[col];
    }
    constexpr const Vec3& operator[](std::size_t col) const noexcept {
        return cols[col];
    }
};

constexpr Vec3 operator*(const Mat3& m, const Vec3& v) noexcept {
    return m.cols[0] * v.x + m.cols[1] * v.y + m.cols[2] * v.z;
}

constexpr Mat3 operator*(const Mat3& a, const Mat3& b) noexcept {
    return Mat3(a * b.cols[0], a * b.cols[1], a * b.cols[2]);
}

constexpr bool operator==(const Mat3& a, const Mat3& b) noexcept {
    return a.cols[0] == b.cols[0] && a.cols[1] == b.cols[1] && a.cols[2] == b.cols[2];
}
constexpr bool operator!=(const Mat3& a, const Mat3& b) noexcept {
    return !(a == b);
}

struct alignas(16) Mat4 {
    Vec4 cols[4] = {
        Vec4(1.0f, 0.0f, 0.0f, 0.0f),
        Vec4(0.0f, 1.0f, 0.0f, 0.0f),
        Vec4(0.0f, 0.0f, 1.0f, 0.0f),
        Vec4(0.0f, 0.0f, 0.0f, 1.0f),
    };

    constexpr Mat4() noexcept = default;
    constexpr Mat4(const Vec4& col0, const Vec4& col1, const Vec4& col2, const Vec4& col3) noexcept
        : cols{col0, col1, col2, col3} {
    }

    [[nodiscard]] static constexpr Mat4 Identity() noexcept {
        return Mat4();
    }

    [[nodiscard]] static constexpr Mat4 Translation(const Vec3& t) noexcept {
        return Mat4(Vec4(1.0f, 0.0f, 0.0f, 0.0f), Vec4(0.0f, 1.0f, 0.0f, 0.0f),
                    Vec4(0.0f, 0.0f, 1.0f, 0.0f), Vec4(t.x, t.y, t.z, 1.0f));
    }

    [[nodiscard]] static constexpr Mat4 Rotation(const Quaternion& q) noexcept {
        const Mat3 r = Mat3::Rotation(q);
        return Mat4(Vec4(r.cols[0], 0.0f), Vec4(r.cols[1], 0.0f), Vec4(r.cols[2], 0.0f),
                    Vec4(0.0f, 0.0f, 0.0f, 1.0f));
    }

    [[nodiscard]] static constexpr Mat4 Scale(const Vec3& s) noexcept {
        return Mat4(Vec4(s.x, 0.0f, 0.0f, 0.0f), Vec4(0.0f, s.y, 0.0f, 0.0f),
                    Vec4(0.0f, 0.0f, s.z, 0.0f), Vec4(0.0f, 0.0f, 0.0f, 1.0f));
    }

    [[nodiscard]] static Mat4 Inverse(const Mat4& m) noexcept {
        double aug[4][8] = {};
        for (int row = 0; row < 4; ++row) {
            for (int col = 0; col < 4; ++col) {
                const float element = m.Elem(col, row);
                if (!std::isfinite(element)) {
                    return Identity();
                }
                aug[row][col] = static_cast<double>(element);
            }
            aug[row][row + 4] = 1.0;
        }
        for (int col = 0; col < 4; ++col) {
            int pivot = col;
            double best = std::fabs(aug[col][col]);
            for (int row = col + 1; row < 4; ++row) {
                const double candidate = std::fabs(aug[row][col]);
                if (candidate > best) {
                    best = candidate;
                    pivot = row;
                }
            }
            if (best == 0.0 || !std::isfinite(best)) {
                return Identity();
            }
            if (pivot != col) {
                for (int k = 0; k < 8; ++k) {
                    std::swap(aug[col][k], aug[pivot][k]);
                }
            }
            const double invPivot = 1.0 / aug[col][col];
            if (!std::isfinite(invPivot)) {
                return Identity();
            }
            for (int k = 0; k < 8; ++k) {
                aug[col][k] *= invPivot;
            }
            for (int row = 0; row < 4; ++row) {
                if (row == col) {
                    continue;
                }
                const double factor = aug[row][col];
                for (int k = 0; k < 8; ++k) {
                    aug[row][k] -= factor * aug[col][k];
                }
            }
        }
        Mat4 result = Identity();
        for (int row = 0; row < 4; ++row) {
            for (int col = 0; col < 4; ++col) {
                const float value = static_cast<float>(aug[row][col + 4]);
                if (!std::isfinite(value)) {
                    return Identity();
                }
                result.SetElem(col, row, value);
            }
        }
        return result;
    }

    [[nodiscard]] constexpr Mat4 Transpose() const noexcept {
        return Mat4(Vec4(cols[0].x, cols[1].x, cols[2].x, cols[3].x),
                    Vec4(cols[0].y, cols[1].y, cols[2].y, cols[3].y),
                    Vec4(cols[0].z, cols[1].z, cols[2].z, cols[3].z),
                    Vec4(cols[0].w, cols[1].w, cols[2].w, cols[3].w));
    }

    [[nodiscard]] constexpr float Elem(int col, int row) const noexcept {
        return cols[static_cast<std::size_t>(col)][static_cast<std::size_t>(row)];
    }

    constexpr void SetElem(int col, int row, float value) noexcept {
        cols[static_cast<std::size_t>(col)][static_cast<std::size_t>(row)] = value;
    }

    [[nodiscard]] constexpr const Vec4& Col(int col) const noexcept {
        return cols[static_cast<std::size_t>(col)];
    }
    [[nodiscard]] constexpr Vec4& Col(int col) noexcept {
        return cols[static_cast<std::size_t>(col)];
    }

    constexpr Vec4& operator[](std::size_t col) noexcept {
        return cols[col];
    }
    constexpr const Vec4& operator[](std::size_t col) const noexcept {
        return cols[col];
    }

    [[nodiscard]] const float* Data() const noexcept {
        return &cols[0].x;
    }
    [[nodiscard]] float* Data() noexcept {
        return &cols[0].x;
    }
};

static_assert(sizeof(Mat4) == 64 && alignof(Mat4) == 16,
              "Mat4 must be 64 bytes and 16-byte aligned.");

constexpr Vec4 operator*(const Mat4& m, const Vec4& v) noexcept {
    return m.cols[0] * v.x + m.cols[1] * v.y + m.cols[2] * v.z + m.cols[3] * v.w;
}

constexpr Mat4 operator*(const Mat4& a, const Mat4& b) noexcept {
    return Mat4(a * b.cols[0], a * b.cols[1], a * b.cols[2], a * b.cols[3]);
}

constexpr bool operator==(const Mat4& a, const Mat4& b) noexcept {
    return a.cols[0] == b.cols[0] && a.cols[1] == b.cols[1] && a.cols[2] == b.cols[2] &&
           a.cols[3] == b.cols[3];
}
constexpr bool operator!=(const Mat4& a, const Mat4& b) noexcept {
    return !(a == b);
}

struct Transform {
    Vec3 translation{0.0f, 0.0f, 0.0f};
    Quaternion rotation{};
    Vec3 scale{1.0f, 1.0f, 1.0f};

    constexpr Transform() noexcept = default;
    constexpr Transform(const Vec3& translation_, const Quaternion& rotation_,
                        const Vec3& scale_) noexcept
        : translation(translation_), rotation(rotation_), scale(scale_) {
    }

    [[nodiscard]] static constexpr Transform Identity() noexcept {
        return Transform{};
    }
};

constexpr bool operator==(const Transform& a, const Transform& b) noexcept {
    return a.translation == b.translation && a.rotation == b.rotation && a.scale == b.scale;
}
constexpr bool operator!=(const Transform& a, const Transform& b) noexcept {
    return !(a == b);
}

} // namespace JetEngine::Math
