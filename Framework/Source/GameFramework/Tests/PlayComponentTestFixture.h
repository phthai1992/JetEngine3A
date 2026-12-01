#pragma once
#include "GameFrameworkTestFixture.h"
#include "ComponentBuilder.h"
#include "SceneComponent.h"
#include "../Private/PlayWorldState.h"
#include "../Private/PlaySessionAdapter.h"
#include "EngineRuntime.h"

// Private state controls isolate admission/lookup from the T022 dispatcher.
// They never claim that a manually advanced phase executed an author hook.
namespace JetEngine::GameFramework::Detail {
struct PlayComponentTestAccess {
    static PlayWorldState& State(PlayObject& o) {
        return *o.owner_;
    }
    static PlayAccessArena& Arena(PlayWorldState& w) {
        return w.arena_;
    }
    static AccessKey Key(PlayWorldState& w) {
        return w.key_;
    }
    static World::World& Native(PlayWorldState& w) {
        return *w.native_;
    }
    static PlaySessionAdapter& Adapter(PlayWorldState& w) {
        return *w.adapter_;
    }
    static Record& Owner(PlayWorldState& w, PlayObjectRef r) {
        return *w.Locate(r);
    }
    static ComponentRecord& Member(PlayWorldState& w, PlayComponentRef r) {
        return *w.LocateComponent(r);
    }
    static PlayComponentRef Hint(PlayComponentRef r, std::uint32_t hint) {
        r.hint_ = hint;
        return r;
    }
    static void Pending(PlayWorldState& w, PlayObjectRef r) {
        Owner(w, r).phase = RecordPhase::Pending;
        w.ready_ = false;
    }
    static void Ready(PlayWorldState& w, PlayComponentRef r) {
        auto& c = Member(w, r);
        c.phase = ComponentPhase::Ready;
        c.flags |= ComponentStarted;
    }
    static IssuerIdentity Issuer(PlayWorldState& w, PlayComponentRef r) {
        auto& c = Member(w, r);
        IssuerIdentity i;
        i.kind = IssuerKind::Component;
        i.owner = r.Owner().Object();
        i.component = r.Object();
        i.ownerHint = c.owner;
        return i;
    }
    static std::size_t Bytes(PlayWorldState& w) {
        return w.nativeBytes_;
    }
    static std::uint64_t Boundary(PlayWorldState& w) {
        return w.boundary_;
    }
    static void Boundary(PlayWorldState& w, std::uint64_t b, bool candidate) {
        w.boundary_ = b;
        w.candidate_ = candidate ? w.native_->PersistentLevel() : World::LevelId{};
    }
};
}
namespace JetEngine::GameFramework::Tests {
struct ComponentScenario {
    PlayObjectRef owner{}, other{};
    PlayComponentRef a{}, b{}, root{};
    PlayObject* receiver = nullptr;
    PlayWorld world;
    unsigned constructors = 0, destroyed = 0, composes = 0;
    std::array<unsigned, 5> hooks{};
    unsigned ownerPrepares = 0, ownerStarts = 0, frames = 0;
    unsigned ownerStops = 0, ownerReleases = 0;
    void* context = nullptr;
    PlayGame* game = nullptr;
    Core::RuntimeResult (*frame)(ComponentScenario&) = nullptr;
    Core::RuntimeResult (*configure)(PlayTypeRegistry&) = nullptr;
    Core::RuntimeResult (*compose)(ComponentBuilder&, ComponentScenario&) = nullptr;
    Core::RuntimeResult (*prepare)(PlayObject&, ComponentScenario&) = nullptr;
    Core::RuntimeResult (*start)(PlayObject&, ComponentScenario&) = nullptr;
    Core::RuntimeResult (*terminal)(PlayObject&, ComponentScenario&, bool release) = nullptr;
    Core::RuntimeResult (*componentHook)(PlayComponent&, ComponentScenario&, unsigned,
                                         float) = nullptr;
};
class TestComponent : public PlayComponent {
    JET_OBJECT_BODY(TestComponent, PlayComponent)
public:
    explicit TestComponent(ComponentScenario& s) : s_(s) {
        ++s.constructors;
    }
    ~TestComponent() override {
        ++s_.destroyed;
    }
    int value = 17;

protected:
    Core::RuntimeResult OnPrepare() override {
        return Call(0);
    }
    Core::RuntimeResult OnStart() override {
        return Call(1);
    }
    Core::RuntimeResult OnUpdate(float d) override {
        return Call(2, d);
    }
    Core::RuntimeResult OnStop(PlayEndReason) override {
        return Call(3);
    }
    Core::RuntimeResult OnRelease() override {
        return Call(4);
    }
    Core::RuntimeResult Call(unsigned h, float d = 0) {
        ++s_.hooks[h];
        return s_.componentHook ? s_.componentHook(*this, s_, h, d)
                                : Core::RuntimeResult::Success();
    }

private:
    ComponentScenario& s_;
};
class OtherTestComponent final : public PlayComponent {
    JET_OBJECT_BODY(OtherTestComponent, PlayComponent)
};
class TestSceneComponent final : public SceneComponent {
    JET_OBJECT_BODY(TestSceneComponent, SceneComponent)
public:
    explicit TestSceneComponent(ComponentScenario& s) : s_(s) {
        ++s_.constructors;
    }
    ~TestSceneComponent() override {
        ++s_.destroyed;
    }

private:
    Core::RuntimeResult Call(unsigned h, float d = 0) {
        ++s_.hooks[h];
        return s_.componentHook ? s_.componentHook(*this, s_, h, d)
                                : Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnPrepare() override {
        return Call(0);
    }
    Core::RuntimeResult OnStart() override {
        return Call(1);
    }
    Core::RuntimeResult OnUpdate(float d) override {
        return Call(2, d);
    }
    Core::RuntimeResult OnStop(PlayEndReason) override {
        return Call(3);
    }
    Core::RuntimeResult OnRelease() override {
        return Call(4);
    }
    ComponentScenario& s_;
};
class ComponentOwner final : public PlayObject {
    JET_OBJECT_BODY(ComponentOwner, PlayObject)
public:
    explicit ComponentOwner(ComponentScenario& s) : s_(s) {
        s.receiver = this;
    }

protected:
    Core::RuntimeResult OnCompose(ComponentBuilder& b) override {
        ++s_.composes;
        return s_.compose ? s_.compose(b, s_) : Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnPrepare() override {
        ++s_.ownerPrepares;
        return s_.prepare ? s_.prepare(*this, s_) : Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnStart() override {
        ++s_.ownerStarts;
        return s_.start ? s_.start(*this, s_) : Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnStop(PlayEndReason) override {
        ++s_.ownerStops;
        return s_.terminal ? s_.terminal(*this, s_, false) : Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnRelease() override {
        ++s_.ownerReleases;
        return s_.terminal ? s_.terminal(*this, s_, true) : Core::RuntimeResult::Success();
    }

private:
    ComponentScenario& s_;
};
inline JET_OBJECT_IMPL_NO_FACTORY(TestComponent, PlayComponent) inline JET_OBJECT_IMPL_NO_FACTORY(
    OtherTestComponent,
    PlayComponent) inline JET_OBJECT_IMPL_NO_FACTORY(TestSceneComponent,
                                                     SceneComponent) inline JET_OBJECT_IMPL_NO_FACTORY(ComponentOwner,
                                                                                                       PlayObject) inline ComponentScenario* componentSeed =
    nullptr;
class ComponentGame final : public PlayGame {
public:
    explicit ComponentGame(ComponentScenario& s) : s_(s) {
        s.game = this;
    }

protected:
    Core::RuntimeResult OnConfigure(PlayTypeRegistry& t) override {
        auto r = t.Register<ComponentOwner>();
        if (r)
            r = t.RegisterComponent<TestComponent>();
        if (r)
            r = t.RegisterComponent<SceneComponent>();
        if (r && s_.configure)
            r = s_.configure(t);
        return r;
    }
    Core::RuntimeResult OnLevelSetup(PlayWorld w) override {
        s_.world = w;
        auto made = w.Create<ComponentOwner>({}, s_);
        if (made)
            s_.owner = made.object;
        return made.result;
    }
    Core::RuntimeResult OnFrame(float) override {
        ++s_.frames;
        return s_.frame ? s_.frame(s_) : Core::RuntimeResult::Success();
    }

private:
    ComponentScenario& s_;
};
inline Core::Owned<PlayGame> MakeComponentGame() {
    return std::make_unique<ComponentGame>(*componentSeed);
}
inline Core::RuntimeResult OpenComponents(GameFrameworkFixture& f, ComponentScenario& s,
                                          const PlayLimits& l = {}) {
    componentSeed = &s;
    return f.Open(&MakeComponentGame, l);
}
}
