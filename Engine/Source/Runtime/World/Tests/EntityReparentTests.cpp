#include "TestFramework.h"
#include "World.h"
#include "WorldTestAccess.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace {
namespace Math = JetEngine::Math;
using namespace JetEngine::World;
using Code = JetEngine::Core::RuntimeResultCode;

Math::Transform Placement(float x = 0, float y = 0, float z = 0) {
    auto t = Math::Transform::Identity();
    t.translation = Math::Vec3(x, y, z);
    return t;
}
Math::Transform Local(const World& w, EntityId e) {
    auto t = Math::Transform::Identity();
    JET_CHECK(w.GetLocalTransform(e, t));
    return t;
}
Math::Mat4 Matrix(const World& w, EntityId e) {
    auto m = Math::Mat4::Identity();
    JET_CHECK(w.GetWorldMatrix(e, m));
    return m;
}
EntityId Parent(const World& w, EntityId e) {
    EntityId p;
    JET_CHECK(w.GetParent(e, p));
    return p;
}
void Near(const Math::Mat4& a, const Math::Mat4& b) {
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r) {
            const double x = a.Elem(c, r), y = b.Elem(c, r);
            JET_CHECK(std::isfinite(x) && std::isfinite(y));
            JET_CHECK(std::abs(x - y) <=
                      std::ldexp(1.0, -16) * std::max({1.0, std::abs(x), std::abs(y)}));
        }
}
void Exact(const Math::Transform& a, const Math::Transform& b) {
    for (int i = 0; i < 3; ++i) {
        JET_CHECK(float(a.translation[i]) == float(b.translation[i]));
        JET_CHECK(float(a.scale[i]) == float(b.scale[i]));
    }
    for (int i = 0; i < 4; ++i)
        JET_CHECK(float(a.rotation[i]) == float(b.rotation[i]));
}
void Rejected(World& w, EntityId child, EntityId parent, ReparentRule rule, Code code) {
    const auto before = Local(w, child);
    const auto link = Parent(w, child);
    const auto result = w.TryReparent(child, parent, rule);
    JET_CHECK(!result && result.Code() == code);
    Exact(Local(w, child), before);
    JET_CHECK(Parent(w, child) == link);
}
void Canonical(const Math::Transform& t) {
    const double x = t.rotation.x, y = t.rotation.y, z = t.rotation.z, q = t.rotation.w;
    JET_CHECK(std::abs(x * x + y * y + z * z + q * q - 1) < 1e-6);
    JET_CHECK(q > 0 || (q == 0 && (x > 0 || (x == 0 && (y > 0 || (y == 0 && z >= 0))))));
}

JET_TEST("Checked reparent KeepLocal preserves exact TRS and dirties the moved subtree") {
    World w(WorldId{510}, 1);
    const auto a = w.CreateEntity(), b = w.CreateEntity(), c = w.CreateEntity(),
               leaf = w.CreateEntity();
    auto local = Placement(2, 3, 4);
    local.rotation = Math::Quaternion::RotationZ(.4f);
    local.scale = Math::Vec3(2, 3, 4);
    JET_CHECK(w.SetLocalTransform(a, Placement(10)) && w.SetLocalTransform(b, Placement(30)));
    JET_CHECK(w.SetLocalTransform(c, local) && w.SetLocalTransform(leaf, Placement(1)));
    JET_CHECK(w.SetParent(c, a) && w.SetParent(leaf, c));
    w.UpdateTransforms();
    JET_CHECK(w.TryReparent(c, b, ReparentRule::KeepLocal));
    Exact(Local(w, c), local);
    w.UpdateTransforms();
    Near(Matrix(w, leaf),
         ToWorldMatrix(Placement(30)) * ToWorldMatrix(local) * ToWorldMatrix(Placement(1)));
    JET_CHECK(w.TryReparent(c, {}, ReparentRule::KeepLocal));
    JET_CHECK(!Parent(w, c).IsValid());
    Exact(Local(w, c), local);
}

JET_TEST(
    "Checked reparent KeepWorld uses current placement and preserves descendants through detach") {
    World w(WorldId{511}, 1);
    const auto a = w.CreateEntity(), b = w.CreateEntity(), c = w.CreateEntity(),
               leaf = w.CreateEntity();
    auto old = Placement(3, 4, 5);
    old.rotation = Math::Quaternion::RotationY(.5f);
    old.scale = Math::Vec3(2, 2, 2);
    auto target = Placement(20, -2, 7);
    target.rotation = Math::Quaternion::RotationZ(-.7f);
    target.scale = Math::Vec3(3, 3, 3);
    auto local = Placement(1, 2, 3);
    local.rotation = Math::Quaternion::RotationX(.2f);
    local.scale = Math::Vec3(1, 2, 3);
    JET_CHECK(w.SetLocalTransform(a, old) && w.SetParent(c, a) && w.SetLocalTransform(c, local) &&
              w.SetParent(leaf, c));
    w.UpdateTransforms();
    old.translation = Math::Vec3(9, 8, 7);
    JET_CHECK(w.SetLocalTransform(a, old) &&
              w.SetLocalTransform(b, target)); // deliberately unsettled
    const auto expected = ToWorldMatrix(old) * ToWorldMatrix(local);
    JET_CHECK(w.TryReparent(c, b, ReparentRule::KeepWorld));
    JET_CHECK(Parent(w, c) == b);
    Canonical(Local(w, c));
    w.UpdateTransforms();
    Near(Matrix(w, c), expected);
    Near(Matrix(w, leaf), expected);
    JET_CHECK(w.TryReparent(c, {}, ReparentRule::KeepWorld));
    w.UpdateTransforms();
    Near(Matrix(w, c), expected);
}

JET_TEST("Checked reparent rejects rotated nonuniform shear without changing placement or parent") {
    World w(WorldId{512}, 1);
    const auto old = w.CreateEntity(), target = w.CreateEntity(), c = w.CreateEntity();
    auto p = Placement();
    p.rotation = Math::Quaternion::RotationZ(.785398163f);
    p.scale = Math::Vec3(2, 1, 1);
    JET_CHECK(w.SetLocalTransform(target, p) && w.SetParent(c, old));
    w.UpdateTransforms();
    const auto before = Matrix(w, c);
    Rejected(w, c, target, ReparentRule::KeepWorld, Code::InvalidArgument);
    w.UpdateTransforms();
    Near(Matrix(w, c), before);
    // Legacy assignment remains local-preserving and deliberately accepts this graph.
    JET_CHECK(w.SetParent(c, target));
    Exact(Local(w, c), Math::Transform::Identity());
}

JET_TEST(
    "Checked reparent rcond is strict at 2^-17 and excludes translation and uniform magnitude") {
    for (float scale :
         {std::ldexp(1.f, -18), std::ldexp(1.f, -17), std::nextafter(std::ldexp(1.f, -17), 1.f)}) {
        World w(WorldId{513}, 1);
        const auto p = w.CreateEntity(), c = w.CreateEntity();
        auto t = Placement();
        t.scale = Math::Vec3(scale, 1, 1);
        JET_CHECK(w.SetLocalTransform(p, t));
        if (scale <= std::ldexp(1.f, -17))
            Rejected(w, c, p, ReparentRule::KeepWorld, Code::InvalidArgument);
        else {
            JET_CHECK(w.TryReparent(c, p, ReparentRule::KeepWorld));
            w.UpdateTransforms();
            Near(Matrix(w, c), Math::Mat4::Identity());
        }
    }
    for (float magnitude : {1e-20f, 1e20f}) {
        World w(WorldId{514}, 1);
        const auto p = w.CreateEntity(), c = w.CreateEntity();
        auto t = Placement();
        t.scale = Math::Vec3(magnitude, magnitude, magnitude);
        JET_CHECK(w.SetLocalTransform(p, t) && w.TryReparent(c, p, ReparentRule::KeepWorld));
        w.UpdateTransforms();
        Near(Matrix(w, c), Math::Mat4::Identity());
    }
    World w(WorldId{515}, 1);
    const auto p = w.CreateEntity(), c = w.CreateEntity();
    auto t = Placement(1e20f, -1e20f, 1e20f);
    JET_CHECK(w.SetLocalTransform(p, t) && w.SetLocalTransform(c, t) &&
              w.TryReparent(c, p, ReparentRule::KeepWorld));
    w.UpdateTransforms();
    Near(Matrix(w, c), ToWorldMatrix(t));
}

JET_TEST("Checked reparent reflection sign selects largest scale with X then Y then Z ties") {
    const Math::Vec3 scales[] = {Math::Vec3(-2, 2, 2), Math::Vec3(1, -3, 3), Math::Vec3(1, 2, -4)};
    for (int axis = 0; axis < 3; ++axis) {
        World w(WorldId{516}, 1);
        const auto p = w.CreateEntity(), c = w.CreateEntity();
        auto t = Placement(1, 2, 3);
        t.scale = scales[axis];
        JET_CHECK(w.SetLocalTransform(c, t) && w.TryReparent(c, p, ReparentRule::KeepWorld));
        const auto out = Local(w, c);
        for (int i = 0; i < 3; ++i)
            JET_CHECK((float(out.scale[i]) < 0) == (i == axis));
        Canonical(out);
        w.UpdateTransforms();
        Near(Matrix(w, c), ToWorldMatrix(t));
    }
}

JET_TEST(
    "Checked reparent completes each exact-zero axis pattern deterministically and preserves tiny nonzero axes") {
    for (unsigned mask = 0; mask < 8; ++mask) {
        World w(WorldId{517}, 1);
        const auto p = w.CreateEntity(), a = w.CreateEntity(), b = w.CreateEntity();
        auto t = Placement(2, 3, 4);
        t.rotation = Math::Quaternion::RotationZ(.4f);
        t.scale = Math::Vec3(mask & 1 ? 1.f : 0.f, mask & 2 ? 2.f : 0.f, mask & 4 ? 3.f : 0.f);
        JET_CHECK(w.SetLocalTransform(a, t) && w.SetLocalTransform(b, t));
        JET_CHECK(w.TryReparent(a, p, ReparentRule::KeepWorld) &&
                  w.TryReparent(b, p, ReparentRule::KeepWorld));
        Exact(Local(w, a), Local(w, b));
        Canonical(Local(w, a));
        if (mask == 0)
            Exact(Local(w, a), [&] {
                auto z = Placement(2, 3, 4);
                z.scale = Math::Vec3(0, 0, 0);
                return z;
            }());
        w.UpdateTransforms();
        Near(Matrix(w, a), ToWorldMatrix(t));
    }
    World w(WorldId{518}, 1);
    const auto p = w.CreateEntity(), c = w.CreateEntity();
    auto t = Placement();
    t.scale = Math::Vec3(1e-30f, 2, 3);
    JET_CHECK(w.SetLocalTransform(c, t) && w.TryReparent(c, p, ReparentRule::KeepWorld));
    JET_CHECK(float(Local(w, c).scale.x) > 0);
    JET_CHECK(std::abs(float(Local(w, c).scale.x) / 1e-30f - 1) < 1e-5f);
}

JET_TEST("Checked reparent tests tiny nonzero columns for shear before completing missing axes") {
    World w(WorldId{519}, 1);
    const auto old = w.CreateEntity(), p = w.CreateEntity(), c = w.CreateEntity();
    auto t = Placement();
    t.scale = Math::Vec3(2, 1, 1);
    JET_CHECK(w.SetLocalTransform(old, t));
    t = Placement();
    t.rotation = Math::Quaternion::RotationZ(.6f);
    t.scale = Math::Vec3(1e-30f, 1, 1);
    JET_CHECK(w.SetLocalTransform(c, t) && w.SetParent(c, old));
    Rejected(w, c, p, ReparentRule::KeepWorld, Code::InvalidArgument);
}

JET_TEST(
    "Checked reparent missing-axis completion uses the least-aligned coordinate with XYZ ties") {
    for (int axis = 0; axis < 3; ++axis) {
        World w(WorldId{526}, 1);
        const auto p = w.CreateEntity(), c = w.CreateEntity();
        auto t = Placement();
        t.scale = Math::Vec3(0, 0, 0);
        t.scale[axis] = 1;
        JET_CHECK(w.SetLocalTransform(c, t) && w.TryReparent(c, p, ReparentRule::KeepWorld));
        auto expected = Math::Mat4::Identity();
        if (axis == 1) {
            expected.Col(0) = Math::Vec4(0, 0, -1, 0);
            expected.Col(2) = Math::Vec4(1, 0, 0, 0);
        }
        Near(Math::Mat4::Rotation(Local(w, c).rotation), expected);
    }
}

JET_TEST("Checked reparent canonicalizes half-turn quaternion sign") {
    World w(WorldId{520}, 1);
    const auto p = w.CreateEntity(), c = w.CreateEntity();
    auto t = Placement();
    t.rotation = Math::Quaternion(-1, 0, 0, 0);
    JET_CHECK(w.SetLocalTransform(c, t) && w.TryReparent(c, p, ReparentRule::KeepWorld));
    Canonical(Local(w, c));
    JET_CHECK(float(Local(w, c).rotation.x) > 0);
    JET_CHECK(float(Local(w, c).rotation.w) == 0);
}

JET_TEST(
    "Checked reparent rejects singular nonfinite overflow and unrepresentable local values atomically") {
    for (int mode = 0; mode < 5; ++mode) {
        World w(WorldId{521}, 1);
        const auto p = w.CreateEntity(), c = w.CreateEntity();
        auto t = Placement();
        if (mode == 0)
            t.scale = Math::Vec3(0, 1, 1);
        if (mode == 1)
            t.translation = Math::Vec3(std::numeric_limits<float>::infinity(), 0, 0);
        if (mode == 2)
            t.rotation = Math::Quaternion(0, 0, std::numeric_limits<float>::quiet_NaN(), 1);
        if (mode == 3)
            t.scale = Math::Vec3(1e-20f, 1e-20f, 1e-20f);
        if (mode == 4)
            t.scale = Math::Vec3(1e20f, 1e20f, 1e20f);
        JET_CHECK(w.SetLocalTransform(p, t));
        auto child = Placement();
        if (mode == 3)
            child.translation = Math::Vec3(1e30f, 0, 0);
        if (mode == 4)
            child.scale = Math::Vec3(1e-30f, 1, 1); // must reject, not round a nonzero axis to zero
        JET_CHECK(w.SetLocalTransform(c, child));
        Rejected(w, c, p, ReparentRule::KeepWorld, Code::InvalidArgument);
    }
}

JET_TEST(
    "Checked reparent rejects cycles foreign Levels stale and closing participants while legacy pending parenting survives") {
    World w(WorldId{522}, 1), foreign(WorldId{523}, 1);
    const auto a = w.CreateEntity(), b = w.CreateEntity(), c = w.CreateEntity();
    JET_CHECK(w.SetParent(b, a) && w.SetParent(c, b));
    Rejected(w, a, c, ReparentRule::KeepLocal, Code::InvalidArgument);
    Rejected(w, b, b, ReparentRule::KeepWorld, Code::InvalidArgument);
    Rejected(w, c, foreign.CreateEntity(), ReparentRule::KeepWorld, Code::Cancelled);
    LevelId level;
    JET_CHECK(WorldTestAccess::CreateLevel(w, {}, level));
    const auto other = w.CreateEntity(level);
    Rejected(w, c, other, ReparentRule::KeepLocal, Code::InvalidArgument);
    auto stale = w.CreateEntity();
    JET_CHECK(w.DestroyEntity(stale));
    WorldTestAccess::FlushPendingRelease(w);
    JET_CHECK(w.CreateEntity().index == stale.index);
    Rejected(w, c, stale, ReparentRule::KeepWorld, Code::Cancelled);
    JET_CHECK(w.DestroyEntity(b));
    Rejected(w, c, b, ReparentRule::KeepLocal, Code::Cancelled);
    Rejected(w, b, a, ReparentRule::KeepWorld, Code::Cancelled);
    JET_CHECK(w.SetParent(c, b));
    Rejected(w, c, a, static_cast<ReparentRule>(255), Code::InvalidArgument);
    JET_CHECK(WorldTestAccess::CloseLevel(w, level));
    JET_CHECK(w.TryReparent(other, {}, ReparentRule::KeepLocal).Code() == Code::Cancelled);
    WorldTestAccess::EndPlay(w);
    Rejected(w, c, a, ReparentRule::KeepLocal, Code::Cancelled);
}

JET_TEST("Checked reparent rejects outstanding settlement and resumes after fenced apply") {
    World w(WorldId{524}, 1);
    const auto p = w.CreateEntity(), c = w.CreateEntity();
    World::SettlementWork work;
    JET_CHECK(w.CaptureSettlement(work));
    Rejected(w, c, p, ReparentRule::KeepWorld, Code::InvalidTransition);
    World::Prepare(work);
    JET_CHECK(w.ApplySettlement(work));
    JET_CHECK(w.TryReparent(c, p, ReparentRule::KeepWorld));
}

JET_TEST("Checked reparent capture budget exhaustion preserves the complete logical placement") {
    World w(WorldId{525}, 1);
    const auto p = w.CreateEntity(), c = w.CreateEntity();
    for (unsigned i = 0; i < 32768; ++i)
        JET_CHECK(w.CreateEntity().IsValid());
    Rejected(w, c, p, ReparentRule::KeepWorld, Code::CapacityExceeded);
}
} // namespace
