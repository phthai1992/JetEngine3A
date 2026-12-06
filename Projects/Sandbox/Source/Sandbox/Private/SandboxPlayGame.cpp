#include "SandboxComponents.h"
#include "SandboxPlayGame.h"
#include "PlayInput.h"
#include "PlayInputBindings.h"
#include <cmath>
#include <cstdio>
namespace JetEngine::Sandbox {
using namespace GameFramework;
namespace {
class SandboxStill final : public PlayObject {
    JET_OBJECT_BODY(SandboxStill, PlayObject)
};
JET_OBJECT_IMPL(SandboxStill, PlayObject)
class SandboxInputMover final : public PlayObject {
    JET_OBJECT_BODY(SandboxInputMover, PlayObject)
public:
    std::uint64_t sample = 0, epoch = 0, effects = 0, updates = 0;
    std::uint32_t events = 0;
    bool moved = false;

protected:
    Core::RuntimeResult OnUpdate(float delta) override {
        auto view = Input();
        Application::InputSnapshot input;
        auto result = view.ReadSnapshot(input);
        if (!result)
            return result;
        sample = input.sampleSequence;
        epoch = input.inputEpoch;
        events = input.events.count;
        ++updates;
        auto local = Math::Transform::Identity();
        result = GetTransform(local);
        if (!result)
            return result;
        PlayInputBindings bindings;
        (void)bindings.BindAction("ascend", Application::InputButton::Space);
        (void)bindings.BindAction("drag", Application::InputButton::MouseLeft);
        (void)bindings.BindAxis("move_x", Application::InputButton::D, Application::InputButton::A);
        (void)bindings.BindAxis("move_y", Application::InputButton::W, Application::InputButton::S);
        float x = bindings.Axis("move_x", view) * 0.35f * delta;
        float y = bindings.Axis("move_y", view) * 0.35f * delta;
        if (bindings.ActionDown("ascend", view))
            y += 0.12f * delta;
        if (bindings.ActionDown("drag", view)) {
            const Math::Vec2 ptr = view.PointerDelta();
            x += ptr.x * 0.001f;
            y -= ptr.y * 0.001f;
        }
        if (input.focused) {
            for (std::uint32_t i = 0; i < input.contactCount; ++i) {
                x += input.contacts[i].deltaX * 0.001f;
                y -= input.contacts[i].deltaY * 0.001f;
            }
        }
        moved = x != 0 || y != 0;
        if (moved)
            ++effects;
        local.translation += Math::Vec3(x, y, 0);
        return SetTransform(local);
    }
};
JET_OBJECT_IMPL(SandboxInputMover, PlayObject)
class SandboxTimeTarget final : public PlayObject {
    JET_OBJECT_BODY(SandboxTimeTarget, PlayObject)
public:
    std::uint64_t updates = 0;

protected:
    Core::RuntimeResult OnPrepare() override {
        return GetTransform(base_);
    }
    Core::RuntimeResult OnUpdate(float delta) override {
        elapsed_ += delta;
        ++updates;
        auto local = base_;
        local.translation += Math::Vec3(0.04f * std::sin(elapsed_ * 1.1f), 0, 0);
        return SetTransform(local);
    }

private:
    Math::Transform base_ = Math::Transform::Identity();
    float elapsed_ = 0;
};
JET_OBJECT_IMPL(SandboxTimeTarget, PlayObject)
void Identity(char* text, std::size_t capacity, const char* role, PlayObjectRef ref,
              const char* extra) {
    const auto id = ref.Object();
    (void)std::snprintf(text, capacity, "project=Sandbox;role=%s;obj=%llu:%u:%u;world=%llu:%llu;%s",
                        role, static_cast<unsigned long long>(id.domain), id.index, id.generation,
                        static_cast<unsigned long long>(ref.WorldId()),
                        static_cast<unsigned long long>(ref.WorldGeneration()), extra);
}
}
Core::RuntimeResult SandboxPlayManager::Reset(PlayWorld world, PlayGame& game,
                                              PlayObjectRef prior) {
    const auto retained = probe_.IsValid() ? probe_ : prior;
    if (retained.IsValid()) {
        auto old = world_.Inspect(retained);
        auto borrow = world_.Find<SandboxStill>(retained);
        if (old || borrow || old.result.Code() != Core::RuntimeResultCode::Cancelled ||
            borrow.result.Code() != Core::RuntimeResultCode::Cancelled)
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                "Sandbox.Manager",
                                                "Closed World access did not expire.");
        std::array<char, 384> message{};
        Identity(message.data(), message.size(), "manager", retained, "result=ScopeExpired");
        auto logged = game.RecordDiagnostic("Play.Manager", message.data());
        if (!logged)
            return logged;
    }
    world_ = world;
    probe_ = {};
    phase_ = 0;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult SandboxPlayManager::Step(PlayGame& game) {
    std::array<char, 384> message{};
    if (phase_ == 0) {
        auto created = world_.Create<SandboxStill>({});
        if (!created)
            return created.result;
        probe_ = created.object;
        Identity(message.data(), message.size(), "manager", probe_, "result=Pending");
        ++phase_;
        return game.RecordDiagnostic("Play.Manager", message.data());
    }
    if (phase_ == 1) {
        auto found = world_.Find<SandboxStill>(probe_);
        if (!found)
            return found.result;
        if (found.state != PlayReferenceState::Ready || !found.borrow)
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                "Sandbox.Manager",
                                                "Probe was not prepared at the next boundary.");
        auto visited =
            found.With([](SandboxStill& object) { return object.SetVisible(false); });
        if (!visited)
            return visited;
        auto removed = world_.RequestDestroy(probe_);
        if (!removed)
            return removed.result;
        Identity(message.data(), message.size(), "manager", probe_, "result=Removed");
        ++phase_;
        return game.RecordDiagnostic("Play.Manager", message.data());
    }
    if (phase_ == 2) {
        auto observed = world_.Inspect(probe_);
        if (!observed)
            return observed.result;
        if (observed.state != PlayReferenceState::Expired)
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                "Sandbox.Manager",
                                                "Removed reference did not expire.");
        Identity(message.data(), message.size(), "manager", probe_, "result=Expired");
        ++phase_;
        return game.RecordDiagnostic("Play.Manager", message.data());
    }
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult SandboxPlayGame::OnConfigure(PlayTypeRegistry& types) {
    auto registration = RegisterSandboxComponents(types);
    if (!registration)
        return registration;
    auto result = types.Register<SandboxStill>();
    if (!result)
        return result;
    result = types.Register<SandboxInputMover>();
    if (!result)
        return result;
    return types.Register<SandboxTimeTarget>();
}
PlayLevelDesc SandboxPlayGame::StartupLevel() const {
    return {"SandboxPlayScene"};
}
Core::RuntimeResult SandboxPlayGame::OnLevelSetup(PlayWorld world) {
    frames_ = 0;
    reportedEffects_ = 0;
    auto result = manager_.Reset(world, *this, mover_);
    if (!result)
        return result;
    PlayVisual visual;
    result = world.StartupVisual(visual);
    if (!result)
        return result;
    PlaySpawnDesc camera;
    camera.transform.translation = Math::Vec3(0, 0, 0);
    auto viewpoint = world.Create<SandboxStill>(camera);
    if (!viewpoint)
        return viewpoint.result;
    result = world.SetViewpoint({viewpoint.object});
    if (!result)
        return result;
    for (std::uint32_t i = 0; i < 194; ++i) {
        PlaySpawnDesc desc;
        desc.visual = visual;
        if (i < 2)
            desc.transform.translation =
                i ? Math::Vec3(0.3f, -0.4f, -6) : Math::Vec3(-0.2f, 0.3f, -3);
        else {
            const auto index = i - 2;
            desc.transform.translation =
                Math::Vec3((static_cast<float>(index % 16) - 7.5f) * 0.16f,
                           (static_cast<float>(index / 16) - 5.5f) * 0.13f, -2);
            desc.transform.scale = Math::Vec3(0.08f, 0.08f, 0.08f);
        }
        desc.updateEnabled = i < 2;
        PlayCreateResult made;
        if (i == 0) {
            made = world.Create<SandboxInputMover>(desc);
            mover_ = made.object;
        } else if (i == 1) {
            made = world.Create<SandboxTimeTarget>(desc);
            target_ = made.object;
        } else
            made = world.Create<SandboxStill>(desc);
        if (!made)
            return made.result;
    }
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult SandboxPlayGame::OnFrame(float) {
    auto result = manager_.Step(*this);
    if (!result)
        return result;
    ++frames_;
    auto world = GetWorld();
    auto mover = world.Find<SandboxInputMover>(mover_);
    if (!mover)
        return mover.result;
    if (mover.borrow) {
        result = mover.With([&](SandboxInputMover& object) {
            PlayVisualStatus status;
            auto read = object.GetVisualStatus(status);
            if (!read)
                return read;
            if (frames_ > 4 && object.effects == reportedEffects_)
                return Core::RuntimeResult::Success();
            reportedEffects_ = object.effects;
            auto local = Math::Transform::Identity();
            read = object.GetTransform(local);
            if (!read)
                return read;
            std::array<char, 256> extra{};
            std::array<char, 512> message{};
            (void)std::snprintf(
                extra.data(), extra.size(),
                "input=%llu;epoch=%llu;events=%u;effects=%llu;moved=%u;updates=%llu;x=%.5f;y=%.5f;z=%.5f",
                static_cast<unsigned long long>(object.sample),
                static_cast<unsigned long long>(object.epoch), object.events,
                static_cast<unsigned long long>(object.effects), object.moved ? 1u : 0u,
                static_cast<unsigned long long>(object.updates),
                static_cast<float>(local.translation.x), static_cast<float>(local.translation.y),
                static_cast<float>(local.translation.z));
            Identity(message.data(), message.size(), "input", mover_, extra.data());
            return RecordDiagnostic("Play.Motion", message.data());
        });
        if (!result)
            return result;
    }
    if (frames_ <= 4) {
        auto target = world.Find<SandboxTimeTarget>(target_);
        if (!target)
            return target.result;
        if (target.borrow)
            return target.With([&](SandboxTimeTarget& object) {
                auto local = Math::Transform::Identity();
                auto read = object.GetTransform(local);
                if (!read)
                    return read;
                std::array<char, 160> extra{};
                std::array<char, 384> message{};
                (void)std::snprintf(extra.data(), extra.size(), "updates=%llu;x=%.5f;y=%.5f;z=%.5f",
                                    static_cast<unsigned long long>(object.updates),
                                    static_cast<float>(local.translation.x),
                                    static_cast<float>(local.translation.y),
                                    static_cast<float>(local.translation.z));
                Identity(message.data(), message.size(), "time", target_, extra.data());
                return RecordDiagnostic("Play.Motion", message.data());
            });
    }
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult SandboxPlayGame::OnLevelClosing(PlayEndReason) {
    // Gameplay borrows retained by this ordinary manager expire at close; no
    // object pointer or engine service is retained across a replacement.
    return RecordDiagnostic("Play.Manager", "project=Sandbox;result=Closing");
}
Core::Owned<PlayGame> CreateSandboxPlayGame() {
    return std::make_unique<SandboxPlayGame>();
}
}
