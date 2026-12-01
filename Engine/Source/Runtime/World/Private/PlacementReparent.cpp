#include "PlacementReparent.h"
#include "World.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace JetEngine::World {
namespace {
constexpr double tolerance = 1.0 / 65536.0;
using Matrix = std::array<std::array<double, 4>, 4>;
using Vector = std::array<double, 3>;

double Dot(const Vector& a, const Vector& b) noexcept {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}
Vector Cross(const Vector& a, const Vector& b) noexcept {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
bool Normalize(Vector& v) noexcept {
    const auto length = std::sqrt(Dot(v, v));
    if (length == 0 || !std::isfinite(length))
        return false;
    for (auto& x : v)
        x /= length;
    return true;
}
bool ReadAffine(const Math::Mat4& input, Matrix& out) noexcept {
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c) {
            out[r][c] = input.Elem(c, r);
            if (!std::isfinite(out[r][c]))
                return false;
        }
    return out[3][0] == 0 && out[3][1] == 0 && out[3][2] == 0 && out[3][3] == 1;
}
bool Near(const Matrix& a, const Matrix& b) noexcept {
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c)
            if (!std::isfinite(a[r][c]) || !std::isfinite(b[r][c]) ||
                std::abs(a[r][c] - b[r][c]) >
                    tolerance * std::max({1.0, std::abs(a[r][c]), std::abs(b[r][c])}))
                return false;
    return true;
}
bool InverseLinear(const Matrix& matrix, double (&inverse)[3][3]) noexcept {
    // Partial-pivot Gauss-Jordan. Infinity-norm reciprocal conditioning excludes
    // translation and is invariant under a common nonzero linear scale.
    double rows[3][6]{};
    double norm = 0;
    for (int r = 0; r < 3; ++r) {
        double sum = 0;
        for (int c = 0; c < 3; ++c) {
            rows[r][c] = matrix[r][c];
            sum += std::abs(rows[r][c]);
        }
        rows[r][r + 3] = 1;
        norm = std::max(norm, sum);
    }
    for (int c = 0; c < 3; ++c) {
        int pivot = c;
        for (int r = c + 1; r < 3; ++r)
            if (std::abs(rows[r][c]) > std::abs(rows[pivot][c]))
                pivot = r;
        if (rows[pivot][c] == 0)
            return false;
        for (int i = 0; i < 6; ++i)
            std::swap(rows[c][i], rows[pivot][i]);
        const auto divisor = rows[c][c];
        for (auto& x : rows[c])
            x /= divisor;
        for (int r = 0; r < 3; ++r)
            if (r != c) {
                const auto factor = rows[r][c];
                for (int i = 0; i < 6; ++i)
                    rows[r][i] -= factor * rows[c][i];
            }
    }
    double inverseNorm = 0;
    for (int r = 0; r < 3; ++r) {
        double sum = 0;
        for (int c = 0; c < 3; ++c) {
            inverse[r][c] = rows[r][c + 3];
            sum += std::abs(inverse[r][c]);
        }
        inverseNorm = std::max(inverseNorm, sum);
    }
    const double rcond = 1.0 / (norm * inverseNorm);
    return std::isfinite(rcond) && rcond > 1.0 / 131072.0;
}
void CompleteBasis(std::array<Vector, 3>& basis, const std::array<bool, 3>& present) noexcept {
    int known[3]{}, count = 0;
    for (int i = 0; i < 3; ++i)
        if (present[i])
            known[count++] = i;
    if (count == 0) {
        basis = {Vector{1, 0, 0}, Vector{0, 1, 0}, Vector{0, 0, 1}};
        return;
    }
    if (count == 1) {
        const int axis = known[0], next = (axis + 1) % 3, last = (axis + 2) % 3;
        int least = 0;
        for (int i = 1; i < 3; ++i)
            if (std::abs(basis[axis][i]) < std::abs(basis[axis][least]))
                least = i;
        Vector coordinate{};
        coordinate[least] = 1;
        const auto projection = Dot(coordinate, basis[axis]);
        for (int i = 0; i < 3; ++i)
            basis[next][i] = coordinate[i] - projection * basis[axis][i];
        Normalize(basis[next]);
        basis[last] = Cross(basis[axis], basis[next]);
        return;
    }
    // Pair checks precede this correction. Keep the first existing column and
    // orthogonalize the second; reconstruction rejects any excessive correction.
    const int a = known[0], b = known[1];
    const auto projection = Dot(basis[a], basis[b]);
    for (int i = 0; i < 3; ++i)
        basis[b][i] -= projection * basis[a][i];
    Normalize(basis[b]);
    if (count == 3) {
        basis[2] = Cross(basis[0], basis[1]);
        return;
    }
    const int missing = 3 - a - b;
    basis[missing] = Cross(basis[(missing + 1) % 3], basis[(missing + 2) % 3]);
}
bool RotationQuaternion(const std::array<Vector, 3>& b, Math::Quaternion& output) noexcept {
    // Columns of a right-handed orthonormal basis -> normalized quaternion.
    double q[4]{};
    const auto trace = b[0][0] + b[1][1] + b[2][2];
    if (trace > 0) {
        const auto s = 2 * std::sqrt(trace + 1);
        q[3] = s / 4;
        q[0] = (b[1][2] - b[2][1]) / s;
        q[1] = (b[2][0] - b[0][2]) / s;
        q[2] = (b[0][1] - b[1][0]) / s;
    } else {
        int i = 0;
        for (int j = 1; j < 3; ++j)
            if (b[j][j] > b[i][i])
                i = j;
        const int j = (i + 1) % 3, k = (i + 2) % 3;
        const auto s = 2 * std::sqrt(std::max(0.0, 1 + b[i][i] - b[j][j] - b[k][k]));
        if (s == 0)
            return false;
        q[i] = s / 4;
        q[j] = (b[i][j] + b[j][i]) / s;
        q[k] = (b[i][k] + b[k][i]) / s;
        q[3] = (b[j][k] - b[k][j]) / s;
    }
    double norm = 0;
    for (auto x : q)
        norm += x * x;
    norm = std::sqrt(norm);
    if (norm == 0 || !std::isfinite(norm))
        return false;
    float value[4]{};
    for (int i = 0; i < 4; ++i)
        value[i] = static_cast<float>(q[i] / norm);
    bool negate = value[3] < 0;
    if (value[3] == 0)
        for (int i = 0; i < 3; ++i)
            if (value[i] != 0) {
                negate = value[i] < 0;
                break;
            }
    if (negate)
        for (auto& x : value)
            x = -x;
    output = Math::Quaternion(value[0], value[1], value[2], value[3]);
    return true;
}
Core::RuntimeResult Failure(Core::RuntimeResultCode code) {
    return Core::RuntimeResult::Failure(code, "World.TryReparent", "Checked reparent rejected.",
                                        Core::RuntimeResultSeverity::Recoverable);
}
} // namespace

bool Detail::ValidReparentLocal(const Math::Transform& t) noexcept {
    double norm = 0;
    for (int i = 0; i < 3; ++i)
        if (!std::isfinite(float(t.translation[i])) || !std::isfinite(float(t.scale[i])))
            return false;
    for (int i = 0; i < 4; ++i) {
        const double x = t.rotation[i];
        if (!std::isfinite(x))
            return false;
        norm += x * x;
    }
    Matrix matrix{};
    return std::abs(norm - 1) <= 0.0001 && ReadAffine(ToWorldMatrix(t), matrix);
}
bool Detail::KeepWorldLocal(const Math::Mat4& parentWorld, const Math::Mat4& childWorld,
                            Math::Transform& output) noexcept {
    Matrix parent{}, child{}, local{};
    double inverse[3][3]{};
    if (!ReadAffine(parentWorld, parent) || !ReadAffine(childWorld, child) ||
        !InverseLinear(parent, inverse))
        return false;
    local[3][3] = 1;
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 4; ++c)
            for (int k = 0; k < 3; ++k)
                local[r][c] += inverse[r][k] * (c == 3 ? child[k][3] - parent[k][3] : child[k][c]);
    std::array<Vector, 3> basis{};
    std::array<double, 3> lengths{};
    std::array<bool, 3> present{};
    for (int c = 0; c < 3; ++c) {
        for (int r = 0; r < 3; ++r)
            basis[c][r] = local[r][c];
        lengths[c] = std::sqrt(Dot(basis[c], basis[c]));
        if (!std::isfinite(lengths[c]))
            return false;
        present[c] = lengths[c] != 0; // exact zero only; even tiny columns take the shear test
        if (present[c])
            for (auto& x : basis[c])
                x /= lengths[c];
    }
    for (int a = 0; a < 3; ++a)
        for (int b = a + 1; b < 3; ++b)
            if (present[a] && present[b] && std::abs(Dot(basis[a], basis[b])) > tolerance)
                return false;
    if (present[0] && present[1] && present[2] && Dot(Cross(basis[0], basis[1]), basis[2]) < 0) {
        int axis = 0;
        for (int i = 1; i < 3; ++i)
            if (lengths[i] > lengths[axis])
                axis = i;
        lengths[axis] = -lengths[axis];
        for (auto& x : basis[axis])
            x = -x;
    }
    CompleteBasis(basis, present);
    auto candidate = Math::Transform::Identity();
    if (!RotationQuaternion(basis, candidate.rotation))
        return false;
    for (int i = 0; i < 3; ++i) {
        const auto scale = static_cast<float>(lengths[i]),
                   translation = static_cast<float>(local[i][3]);
        if (!std::isfinite(scale) || !std::isfinite(translation) || (present[i] && scale == 0))
            return false;
        candidate.scale[i] = scale;
        candidate.translation[i] = translation;
    }
    Matrix reconstructed{}, final{};
    const auto localMatrix = ToWorldMatrix(candidate);
    if (!ValidReparentLocal(candidate) || !ReadAffine(localMatrix, reconstructed) ||
        !Near(reconstructed, local))
        return false;
    // Validate the actual binary32 World product too, including translation.
    if (!ReadAffine(parentWorld * localMatrix, final) || !Near(final, child))
        return false;
    output = candidate;
    return true;
}

Core::RuntimeResult World::TryReparent(EntityId child, EntityId parent, ReparentRule rule) {
    using Code = Core::RuntimeResultCode;
    if (rule != ReparentRule::KeepLocal && rule != ReparentRule::KeepWorld)
        return Failure(Code::InvalidArgument);
    if (settlementInFlight_)
        return Failure(Code::InvalidTransition);
    const bool detach = parent == EntityId{};
    auto* target = FindAliveSlot(child);
    auto* newParent = detach ? nullptr : FindAliveSlot(parent);
    if (!target || (!detach && !newParent) || target->pendingDestroy ||
        (newParent && newParent->pendingDestroy) || !CanAdmitToLevel(target->level) ||
        (newParent && !IsLevelOpen(newParent->level)))
        return Failure(Code::Cancelled);
    if (newParent && (child == parent || target->level != newParent->level))
        return Failure(Code::InvalidArgument);
    for (auto* ancestor = newParent; ancestor; ancestor = FindAliveSlot(ancestor->transform.parent))
        if (ancestor->transform.parent == child)
            return Failure(Code::InvalidArgument);
    auto candidate = target->transform.local;
    if (!Detail::ValidReparentLocal(candidate))
        return Failure(Code::InvalidArgument);
    if (rule == ReparentRule::KeepWorld) {
        SettlementWork work;
        auto result = CaptureSettlement(work);
        if (!result)
            return result;
        Prepare(work);
        result = ApplySettlement(work);
        if (!result)
            return result;
        const auto parentWorld = newParent ? newParent->transform.world : Math::Mat4::Identity();
        if (!Detail::KeepWorldLocal(parentWorld, target->transform.world, candidate))
            return Failure(Code::InvalidArgument);
    }
    // All validation/allocation is complete. The remaining commit cannot fail.
    target->transform.local = candidate;
    target->transform.parent = parent;
    target->transform.dirty = true;
    Touch();
    return Core::RuntimeResult::Success();
}
} // namespace JetEngine::World
