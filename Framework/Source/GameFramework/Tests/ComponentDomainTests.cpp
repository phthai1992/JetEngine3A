#include "PlayComponentTestFixture.h"
#include "TestFramework.h"
#include "../Private/IComponentDomain.h"

#include <memory>

namespace JetEngine::GameFramework::Tests {
namespace {

class MockCustomComponent final : public PlayComponent {
    JET_OBJECT_BODY(MockCustomComponent, PlayComponent)
public:
    MockCustomComponent() = default;
};
JET_OBJECT_IMPL_NO_FACTORY(MockCustomComponent, PlayComponent)

struct MockDomainCounters final {
    std::uint32_t bindCount = 0;
    std::uint32_t unbindCount = 0;
    std::uint32_t prepareCount = 0;
    std::uint32_t endCount = 0;
    std::uint32_t ownerVisibilityCount = 0;
    bool lastVisibility = true;
    std::uint32_t levelCloseCount = 0;
};

class MockComponentDomain final : public Detail::IComponentDomain {
public:
    explicit MockComponentDomain(MockDomainCounters& counters) : counters_(counters) {
    }

    const ObjectRuntime::ClassInfo* HandledClass() const noexcept override {
        return &MockCustomComponent::StaticClass();
    }

    void BindWorld(const Detail::DomainBindContext&) noexcept override {
        ++counters_.bindCount;
    }

    void UnbindWorld() noexcept override {
        ++counters_.unbindCount;
    }

    Core::RuntimeResult OnComponentPrepare(Detail::ComponentRecord&) override {
        ++counters_.prepareCount;
        return Core::RuntimeResult::Success();
    }

    void OnComponentEnd(Detail::ComponentRecord&) noexcept override {
        ++counters_.endCount;
    }

    Core::RuntimeResult OnOwnerVisibilityChanged(std::uint32_t, bool visible) override {
        ++counters_.ownerVisibilityCount;
        counters_.lastVisibility = visible;
        return Core::RuntimeResult::Success();
    }

    void OnLevelClosing(World::LevelId) noexcept override {
        ++counters_.levelCloseCount;
    }

private:
    MockDomainCounters& counters_;
};

class MockDomainOwner final : public PlayObject {
    JET_OBJECT_BODY(MockDomainOwner, PlayObject)
public:
    MockDomainOwner(MockDomainCounters* counters, PlayComponentRef* outComp)
        : counters_(counters), outComp_(outComp) {
    }

protected:
    Core::RuntimeResult OnCompose(ComponentBuilder& builder) override {
        if (counters_) {
            auto& state = Detail::PlayComponentTestAccess::State(*this);
            // Register custom mock domain at slot 4 with zero edits to PlayWorldState.
            (void)state.RegisterDomain(4, std::make_unique<MockComponentDomain>(*counters_));
        }
        ComponentSpawnDesc desc{};
        desc.key = "custom";
        auto added = builder.AddComponent<MockCustomComponent>(desc);
        if (!added) {
            return added.result;
        }
        if (outComp_) {
            *outComp_ = added.component;
        }
        return Core::RuntimeResult::Success();
    }

private:
    MockDomainCounters* counters_ = nullptr;
    PlayComponentRef* outComp_ = nullptr;
};
JET_OBJECT_IMPL_NO_FACTORY(MockDomainOwner, PlayObject)

MockDomainCounters* gActiveCounters = nullptr;

class MockDomainGame final : public PlayGame {
public:
    MockDomainGame() = default;

protected:
    Core::RuntimeResult OnConfigure(PlayTypeRegistry& types) override {
        auto r = types.Register<MockDomainOwner>();
        if (r) {
            r = types.RegisterComponent<MockCustomComponent>();
        }
        return r;
    }

    Core::RuntimeResult OnLevelSetup(PlayWorld world) override {
        PlaySpawnDesc desc{};
        auto created = world.Create<MockDomainOwner>(desc, gActiveCounters, &component_);
        if (!created) {
            return created.result;
        }
        owner_ = created.object;
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult OnFrame(float) override {
        ++frame_;
        auto world = GetWorld();
        if (frame_ == 1) {
            auto found = world.Find<MockDomainOwner>(owner_);
            if (!found) {
                return found.result;
            }
            return found.borrow.Use([](MockDomainOwner& o) { return o.SetVisible(false); });
        }
        if (frame_ == 2) {
            auto found = world.Find<MockDomainOwner>(owner_);
            if (!found) {
                return found.result;
            }
            return found.borrow.Use([this](MockDomainOwner& o) {
                return o.RequestRemoveComponent(component_).result;
            });
        }
        return Core::RuntimeResult::Success();
    }

    PlayObjectRef owner_{};
    PlayComponentRef component_{};
    std::uint32_t frame_ = 0;
};

Core::Owned<PlayGame> CreateMockDomainGame() {
    return Core::Owned<PlayGame>(new MockDomainGame());
}

} // namespace

JET_TEST("Custom IComponentDomain registers and receives lifecycle hooks without PlayWorldState edits") {
    MockDomainCounters counters{};
    gActiveCounters = &counters;
    GameFrameworkFixture fx;
    JET_CHECK(fx.Open(&CreateMockDomainGame));
    JET_CHECK(counters.bindCount == 1u);
    JET_CHECK(counters.prepareCount == 1u);

    // Frame 1 toggles owner visibility -> domain receives OnOwnerVisibilityChanged.
    JET_CHECK(fx.Host().Tick(1.0 / 60.0));
    JET_CHECK(counters.ownerVisibilityCount == 1u);
    JET_CHECK(!counters.lastVisibility);

    // Frame 2 removes custom component -> domain receives OnComponentEnd.
    JET_CHECK(fx.Host().Tick(1.0 / 60.0));
    JET_CHECK(counters.endCount == 1u);

    // Shutdown -> domain receives UnbindWorld strictly once per bind (no double-unbind on dtor).
    JET_CHECK(fx.Close());
    JET_CHECK(counters.unbindCount == 1u);
    gActiveCounters = nullptr;
}

} // namespace JetEngine::GameFramework::Tests
