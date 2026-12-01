#include "ViewMatrices.h"

#include <algorithm>
#include <cmath>

namespace JetEngine::RenderCore {
namespace {
Core::RuntimeResult Invalid(const char* stage) {
    return Core::RuntimeResult::Failure(
        Core::RuntimeResultCode::InvalidArgument, stage,
        "Input or resulting matrix fails numerical validation (NV1).",
        Core::RuntimeResultSeverity::Recoverable);
}

bool PublishFinite(const double (&values)[4][4], Math::Mat4& output) {
    auto candidate = Math::Mat4::Identity();
    for (int row = 0; row < 4; ++row) {
        for (int column = 0; column < 4; ++column) {
            const float value = static_cast<float>(values[row][column]);
            if (!std::isfinite(value)) {
                return false;
            }
            candidate.SetElem(column, row, value);
        }
    }
    output = candidate;
    return true;
}
} // namespace

Core::RuntimeResult TryMakeViewFromWorld(const Math::Mat4& world, Math::Mat4& output) {
    constexpr const char* stage = "RenderCore.TryMakeViewFromWorld";
    double augmented[3][6] = {};
    double translation[3] = {};
    double norm = 0.0;
    for (int row = 0; row < 4; ++row) {
        double rowSum = 0.0;
        for (int column = 0; column < 4; ++column) {
            const double value = static_cast<float>(world.Elem(column, row));
            if (!std::isfinite(value)) {
                return Invalid(stage);
            }
            if (row == 3) {
                if (std::fabs(value - (column == 3 ? 1.0 : 0.0)) > 1e-6) {
                    return Invalid(stage);
                }
            } else if (column < 3) {
                augmented[row][column] = value;
                rowSum += std::fabs(value);
            } else {
                translation[row] = value;
            }
        }
        if (row < 3) {
            augmented[row][row + 3] = 1.0;
            norm = std::max(norm, rowSum);
        }
    }
    // Binary64 partial-pivot Gauss-Jordan over the linear part only. This
    // implements NV1's classification oracle, independent of translation.
    for (int column = 0; column < 3; ++column) {
        int pivot = column;
        for (int row = column + 1; row < 3; ++row) {
            if (std::fabs(augmented[row][column]) > std::fabs(augmented[pivot][column])) {
                pivot = row;
            }
        }
        if (augmented[pivot][column] == 0.0) {
            return Invalid(stage);
        }
        for (int index = 0; index < 6; ++index) {
            std::swap(augmented[column][index], augmented[pivot][index]);
        }
        const double divisor = augmented[column][column];
        for (double& value : augmented[column]) {
            value /= divisor;
        }
        for (int row = 0; row < 3; ++row) {
            if (row == column) {
                continue;
            }
            const double factor = augmented[row][column];
            for (int index = 0; index < 6; ++index) {
                augmented[row][index] -= factor * augmented[column][index];
            }
        }
    }
    double inverseNorm = 0.0;
    double values[4][4] = {};
    values[3][3] = 1.0;
    for (int row = 0; row < 3; ++row) {
        double rowSum = 0.0;
        for (int column = 0; column < 3; ++column) {
            const double value = augmented[row][column + 3];
            values[row][column] = value;
            values[row][3] -= value * translation[column];
            rowSum += std::fabs(value);
        }
        inverseNorm = std::max(inverseNorm, rowSum);
    }
    const double rcond = 1.0 / (norm * inverseNorm);
    if (!std::isfinite(rcond) || rcond <= 0x1p-17 || !PublishFinite(values, output)) {
        return Invalid(stage);
    }
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult TryMakePerspective(float fov, float aspect, float nearPlane, float farPlane,
                                       Math::Mat4& output) {
    constexpr const char* stage = "RenderCore.TryMakePerspective";
    constexpr double pi = 3.14159265358979323846264338327950288;
    if (!std::isfinite(fov) || fov <= 0.0f || static_cast<double>(fov) >= pi ||
        !std::isfinite(aspect) || aspect <= 0.0f || !std::isfinite(nearPlane) ||
        !std::isfinite(farPlane) || nearPlane <= 0.0f || nearPlane >= farPlane) {
        return Invalid(stage);
    }
    const double cotangent = 1.0 / std::tan(static_cast<double>(fov) * 0.5);
    const double n = static_cast<double>(nearPlane);
    const double f = static_cast<double>(farPlane);
    const double depthRange = f - n;
    double values[4][4] = {};
    values[0][0] = cotangent / static_cast<double>(aspect);
    values[1][1] = cotangent;
    values[2][2] = -(f + n) / depthRange;
    values[2][3] = -(2.0 * f * n) / depthRange;
    values[3][2] = -1.0;
    if (!PublishFinite(values, output)) {
        return Invalid(stage);
    }
    return Core::RuntimeResult::Success();
}
} // namespace JetEngine::RenderCore
