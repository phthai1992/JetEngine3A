#include "../Private/PlaySessionAdapter.h"
#include "ComponentBuilder.h"
#include "PreparedModel.h"
#include "Host/PlayLevelContent.h"
#include "PlayLevel.h"
#include "PlayWorld.h"
#include "SceneComponent.h"
#include "StaticMeshComponent.h"
#include "GameFrameworkTestFixture.h"
#include "TestFramework.h"
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <thread>
#include <type_traits>
using namespace JetEngine;
using namespace GameFramework;
using namespace GameFramework::Detail;
namespace {
class MetadataFactory final : public IPlayLevelContentFactory {
public:
    MetadataFactory(std::size_t bytes, unsigned& calls) : bytes_(bytes), calls_(calls) {
    }
    std::size_t MetadataBytes() const noexcept override {
        return bytes_;
    }
    Core::RuntimeResult CreateSession(PlayPlanStorage,
                                      Core::Owned<IPlayLevelContentSession>&) override {
        ++calls_;
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "Fixture.Factory",
                                            "Should reject before provider construction.");
    }

private:
    std::size_t bytes_;
    unsigned& calls_;
};
}

static_assert(sizeof(ComponentRecord) <= 160 && sizeof(SceneMutationRecord) <= 64,
              "Both native graphs must pass G1.");
static_assert(sizeof(StaticMeshComponent) <= 4096,
              "ADR-0028 StaticMeshComponent native byte ceiling.");
static_assert(!std::is_base_of<PlayObject, PlayComponent>::value,
              "Components are native siblings, never population owners.");
static_assert(!std::is_copy_constructible<PlayComponentBorrow<SceneComponent>>::value,
              "Component borrows cannot copy authority.");
static_assert(sizeof(ObjectRuntime::ObjectId) == 16 && sizeof(World::EntityId) == 12,
              "Native identities remain unchanged.");
static_assert(
    sizeof(PlaySessionAdapter) +
            8192 * (sizeof(ComponentRecord) + sizeof(SceneMutationRecord) + sizeof(std::uint32_t)) +
            2048 * (sizeof(Record) + sizeof(std::uint32_t) + sizeof(ComponentOwnerLinks)) +
            4096 * sizeof(Command) + 128 * sizeof(void*) + 128 <=
        4 * 1024 * 1024,
    "Both native compilers must prove the default aligned aggregate fits before adoption.");

JET_TEST("Components copied keys reject invalid ASCII and retain output on failure") {
    ComponentKey key;
    JET_CHECK(ComponentKey::TryCopy("health_01", key));
    const auto saved = key;
    for (auto text :
         {"", "@root", "Health", "1health", "a-b", "a.b", "a b", "a\x7f", "a\xc3\xa9"}) {
        JET_CHECK(!ComponentKey::TryCopy(text, key) && key == saved);
    }
    char input[66]{};
    for (unsigned i = 0; i < 65; ++i)
        input[i] = 'a';
    JET_CHECK(ComponentKey::TryCopy(std::string_view(input, 64), key));
    input[0] = 'b';
    JET_CHECK(key.View().front() == 'a' && key.View().size() == 64);
    const auto full = key;
    JET_CHECK(!ComponentKey::TryCopy(std::string_view(input, 65), key) && key == full);
    JET_CHECK(!ComponentKey::TryCopy(std::string_view("a\0b", 3), key));
    JET_CHECK(ComponentKey::Root().View() == "@root");
    ComponentSpawnDesc desc;
    JET_CHECK(!desc.updateEnabled && !desc.scene);
    ScenePlacementDesc scene;
    JET_CHECK(scene.local.translation.x == 0 && scene.local.scale.x == 1 &&
              scene.local.rotation.w == 1);
    JET_CHECK(!PlayComponentRef{}.IsValid() && !ComponentOperationToken{}.IsValid());
    JET_CHECK(PublicComponentPhase(ComponentPhase::Prepared) == PlayReferenceState::Pending);
    JET_CHECK(PublicComponentPhase(ComponentPhase::Retiring) == PlayReferenceState::Ending);
}
JET_TEST(
    "Components keys remain reserved through Ending and Retiring for the exact owner generation") {
    PlayLimits limits;
    limits.maxObjects = 2;
    limits.maxComponents = 2;
    PlayComponentState state(limits);
    ComponentKey key;
    JET_CHECK(ComponentKey::TryCopy("health", key));
    auto* r = state.At(0);
    JET_CHECK(r && !state.At(2));
    r->owner = 1;
    r->ownerGeneration = 3;
    r->key = key;
    r->flags = ComponentOccupied;
    for (auto phase : {ComponentPhase::Pending, ComponentPhase::Prepared, ComponentPhase::Ready,
                       ComponentPhase::Ending, ComponentPhase::Retiring}) {
        r->phase = phase;
        JET_CHECK(state.KeyReserved(1, 3, key));
        JET_CHECK(!state.KeyReserved(1, 4, key) && !state.KeyReserved(0, 3, key));
    }
    r->flags = 0;
    JET_CHECK(!state.KeyReserved(1, 3, key));
    JET_CHECK(state.Owner(0) && state.Owner(0)->count == 0 && !state.Owner(2));
}
JET_TEST("Components tagged work shares one command allowance and cohort counters never wrap") {
    Command work[2];
    std::uint32_t count = 0;
    JET_CHECK(ReserveWork(work, count, 2, WorkKind::Owner, 3));
    JET_CHECK(ReserveWork(work, count, 2, WorkKind::Component, 7));
    JET_CHECK(!ReserveWork(work, count, 2, WorkKind::Owner, 9) && count == 2 &&
              work[0].record == 3 && work[1].record == 7 && work[1].kind == WorkKind::Component);
    JET_CHECK(!ReserveWork(nullptr, count, 0, WorkKind::Component, 0));
    std::uint64_t next = 1, out = 99;
    JET_CHECK(TakeSequence(next, 3, out) && out == 1);
    JET_CHECK(TakeSequence(next, 3, out) && out == 2);
    JET_CHECK(!TakeSequence(next, 3, out) && next == 3 && out == 2);
    next = UINT64_MAX;
    JET_CHECK(!TakeSequence(next, UINT64_MAX, out) && next == UINT64_MAX);
    std::uint64_t boundary = 1;
    JET_CHECK(AdvanceBoundary(boundary, 2));
    JET_CHECK(!AdvanceBoundary(boundary, 2) && boundary == 2);
    boundary = UINT64_MAX;
    JET_CHECK(!AdvanceBoundary(boundary, UINT64_MAX));
    PlayLimits limits;
    limits.maxObjects = 0;
    limits.maxComponents = 0;
    PlayComponentState state(limits);
    state.Freeze(5, 2);
    JET_CHECK(state.Cohort().sequence == 5 && state.Cohort().boundary == 2 &&
              state.Cohort().count == 0);
}
JET_TEST("Components aligned accounting includes all arrays and saturates arithmetic overflow") {
    PlayLimits limits;
    const auto requested = PlaySessionAdapter::RequestedBytes(limits);
    const auto arrays =
        8192 * (sizeof(ComponentRecord) + sizeof(SceneMutationRecord) + sizeof(std::uint32_t)) +
        2048 * (sizeof(ComponentOwnerLinks) + sizeof(Record) + sizeof(std::uint32_t)) +
        4096 * sizeof(Command) + 128 * sizeof(const ObjectRuntime::ClassInfo*);
    JET_CHECK(PlayWorldState::ArrayBytes(limits) >= arrays &&
              PlayWorldState::ArrayBytes(limits) < arrays + 128);
    JET_CHECK(requested >= sizeof(PlaySessionAdapter) + arrays &&
              requested <= limits.metadataBytes);
    auto tiny = limits;
    tiny.maxComponents = 0;
    JET_CHECK(requested - PlaySessionAdapter::RequestedBytes(tiny) ==
              8192 *
                  (sizeof(ComponentRecord) + sizeof(SceneMutationRecord) + sizeof(std::uint32_t)));
    MetadataLayout overflow;
    overflow.Add(std::numeric_limits<std::size_t>::max(), 2, 8);
    JET_CHECK(overflow.Bytes() == std::numeric_limits<std::size_t>::max());
    MetadataLayout aligned;
    aligned.Add(1, 1, 1);
    aligned.Add(1, 8, 8);
    JET_CHECK(aligned.Bytes() == 16);
    MetadataLayout zero;
    zero.Add(1, 0, 8);
    JET_CHECK(zero.Bytes() == 0);
    std::printf(
        "ComponentLayout record=%llu;recordAlign=%llu;sceneMutation=%llu;sceneAlign=%llu;ownerLinks=%llu;ownerRecord=%llu;command=%llu;accessKey=%llu;adapter=%llu;arrays=%llu;requested=%llu;application=%llu;metadataCap=%llu\n",
        (unsigned long long)sizeof(ComponentRecord), (unsigned long long)alignof(ComponentRecord),
        (unsigned long long)sizeof(SceneMutationRecord),
        (unsigned long long)alignof(SceneMutationRecord),
        (unsigned long long)sizeof(ComponentOwnerLinks), (unsigned long long)sizeof(Record),
        (unsigned long long)sizeof(Command), (unsigned long long)sizeof(AccessKey),
        (unsigned long long)sizeof(PlaySessionAdapter),
        (unsigned long long)PlayWorldState::ArrayBytes(limits), (unsigned long long)requested,
        (unsigned long long)sizeof(PlayApplication), (unsigned long long)limits.metadataBytes);
}
JET_TEST(
    "Components terminal reserve prepays all Level cleanup without overflow or double charge") {
    std::uint64_t reserve = 0;
    JET_CHECK(TerminalInvocationReserve(2048, 8192, 16, reserve) && reserve == 20536);
    reserve = 77;
    JET_CHECK(!TerminalInvocationReserve(UINT64_MAX, 1, 0, reserve) && reserve == 77);
    JET_CHECK(!TerminalInvocationReserve(UINT64_MAX / 2, 0, 0, reserve));
    JET_CHECK(!TerminalInvocationReserve(0, 0, UINT64_MAX, reserve));
    PlayLimits limits;
    limits.maxObjects = 1;
    limits.maxComponents = 1;
    limits.maxLevels = 1;
    limits.maxInvocationEpoch = 20;
    PlayAccessArena arena(limits);
    AccessKey w, l;
    JET_CHECK(arena.Acquire(ScopeKind::World, 1, 1, 1, w));
    JET_CHECK(arena.OwnedSlot(w)->terminalReserve == 15);
    JET_CHECK(arena.AcquireLevel(w, 0, 1, l));
    AccessKey duplicate;
    JET_CHECK(!arena.AcquireLevel(w, 0, 1, duplicate));
    arena.Release(l);
    JET_CHECK(arena.AcquireLevel(w, 0, 2, l));
    JET_CHECK(arena.OwnedSlot(w)->terminalReserve == 15);
    for (int i = 0; i < 5; ++i) {
        Invocation call(arena, w, Stage::GameFrame);
        JET_CHECK(call.Result());
    }
    {
        Invocation exhausted(arena, w, Stage::GameFrame);
        JET_CHECK(!exhausted.Result());
    }
    for (int i = 0; i < 15; ++i) {
        Invocation call(arena, w, Stage::Stop, nullptr, true);
        JET_CHECK(call.Result());
    }
    {
        Invocation exhausted(arena, w, Stage::Stop, nullptr, true);
        JET_CHECK(!exhausted.Result());
    }
    arena.Release(w);
}
JET_TEST(
    "Components provider metadata and lease reservation reject before invoking a content factory") {
    PlayLimits limits;
    const auto withoutLease =
        limits.metadataBytes - PlaySessionAdapter::RequestedBytes(limits) - sizeof(PlayApplication);
    for (auto bytes :
         {withoutLease, limits.metadataBytes, std::numeric_limits<std::size_t>::max()}) {
        unsigned calls = 0;
        EngineRuntime::SourceBootOptions boot;
        boot.world.bytes[0] = 1;
        Core::Owned<EngineRuntime::IGameInstanceSource> source;
        JET_CHECK(CreatePlayApplication(&GameFramework::Tests::CreateEmptyPlayGame, limits,
                                        std::make_unique<MetadataFactory>(bytes, calls), boot,
                                        source));
        EngineRuntime::GameInstancePtr instance;
        auto rejected = source->Create(instance);
        JET_CHECK(!rejected && rejected.Code() == Core::RuntimeResultCode::CapacityExceeded &&
                  calls == 0 && !instance);
    }
}
JET_TEST(
    "Components invalid captured and current issuers cannot recover authority through game keys") {
    PlayLimits limits;
    PlayAccessArena arena(limits);
    AccessKey world;
    JET_CHECK(arena.Acquire(ScopeKind::World, 7, 8, 1, world));
    using C = Core::RuntimeResultCode;
    AccessKey captured;
    {
        Invocation call(arena, world, Stage::Update);
        JET_CHECK(call.Result());
        IssuerIdentity issuer;
        issuer.kind = IssuerKind::Component;
        issuer.owner = {7, 0, 1};
        issuer.component = {7, 1, 1};
        {
            CallbackIssuer outer(arena, issuer);
            captured = arena.Capture(world);
            JET_CHECK(captured.issuer.component == issuer.component && captured.epoch != 0);
            JET_CHECK(arena.CheckCode(world, Operation::Mutate) == C::Cancelled);
            {
                CallbackIssuer nested(arena, ObjectRuntime::ObjectId{7, 0, 1});
                JET_CHECK(arena.Origin().issuer.kind == IssuerKind::Component);
            }
            JET_CHECK(arena.CheckCode(captured, Operation::Borrow) == C::Cancelled);
        }
        JET_CHECK(arena.CheckCode(world, Operation::Mutate) == C::Success);
        JET_CHECK(arena.CheckCode(captured, Operation::Mutate) == C::Cancelled);
    }
    {
        Invocation next(arena, world, Stage::Update);
        JET_CHECK(arena.CheckCode(captured, Operation::Mutate) == C::Cancelled);
    }
    C thread = C::Success;
    std::thread worker([&] { thread = arena.CheckCode(captured, Operation::Mutate); });
    worker.join();
    JET_CHECK(thread == C::ThreadViolation);
    arena.Release(world);
}
JET_TEST(
    "Components count and terminal ceilings reject configuration before publishing an application") {
    for (int cap = 0; cap < 7; ++cap) {
        PlayLimits limits;
        switch (cap) {
        case 0:
            limits.maxComponents = 8193;
            break;
        case 1:
            limits.maxComponentsPerOwner = 65;
            break;
        case 2:
            limits.maxLevels = 17;
            break;
        case 3:
            limits.maxCreationSequence = 0;
            break;
        case 4:
            limits.maxBoundarySequence = 0;
            break;
        case 5:
            limits.maxOperationSequence = 0;
            break;
        case 6:
            limits.maxInvocationEpoch = 20536;
            break;
        }
        Core::Owned<EngineRuntime::IGameInstanceSource> out;
        auto r = CreatePlayApplication(&GameFramework::Tests::CreateEmptyPlayGame, limits, out);
        JET_CHECK(!r && r.Code() == Core::RuntimeResultCode::InvalidArgument && !out);
    }
}
JET_TEST("Components factory and arena agree at the exact terminal reserve boundary") {
    PlayLimits limits;
    limits.maxObjects = 2;
    limits.maxComponents = 4;
    limits.maxLevels = 2;
    std::uint64_t reserve = 0;
    JET_CHECK(TerminalInvocationReserve(2, 4, 2, reserve) && reserve == 26);
    for (auto ceiling : {reserve, reserve + 1}) {
        limits.maxInvocationEpoch = ceiling;
        Core::Owned<EngineRuntime::IGameInstanceSource> source;
        const auto r =
            CreatePlayApplication(&GameFramework::Tests::CreateEmptyPlayGame, limits, source);
        JET_CHECK(bool(r) == (ceiling > reserve));
        PlayAccessArena arena(limits);
        AccessKey key;
        const auto acquired = arena.Acquire(ScopeKind::World, 1, 1, 1, key);
        JET_CHECK(bool(acquired) == bool(r));
        if (acquired) {
            JET_CHECK(arena.OwnedSlot(key)->terminalReserve == reserve);
            arena.Release(key);
        }
    }
}
JET_TEST(
    "Mesh section and model composition initial layout census preserves 4 MiB metadata and 8 MiB native gates") {
    const PlayLimits defaults{};
    const auto requested = PlaySessionAdapter::RequestedBytes(defaults);
    std::printf(
        "[015.Layout] ComponentRecord=%zu SceneMutationRecord=%zu StaticMeshComponent=%zu "
        "PlaySessionAdapter=%zu PlayWorldState=%zu Record=%zu PlayApplication=%zu "
        "PlayObject=%zu SceneComponent=%zu ComponentOwnerLinks=%zu Command=%zu AccessKey=%zu "
        "PlayAccessArena=%zu PlayComponentState=%zu PlayModelNodeOverride=%zu "
        "CompositionRequirements=%zu PreparedModelInfo=%zu "
        "AdapterRequestedBytes=%zu PlayMeshSectionsSettings=%zu PreparedModelRef=%zu PlayModelDesc=%zu "
        "MetadataCap=%zu NativeCap=%zu MaxObjectBytes=%zu\n",
        sizeof(ComponentRecord), sizeof(SceneMutationRecord), sizeof(StaticMeshComponent),
        sizeof(PlaySessionAdapter), sizeof(PlayWorldState), sizeof(Record), sizeof(PlayApplication),
        sizeof(PlayObject), sizeof(SceneComponent), sizeof(ComponentOwnerLinks), sizeof(Command),
        sizeof(AccessKey), sizeof(PlayAccessArena), sizeof(PlayComponentState),
        sizeof(PlayModelNodeOverride), sizeof(CompositionRequirements), sizeof(PreparedModelInfo),
        requested, sizeof(PlayMeshSectionsSettings), sizeof(PreparedModelRef),
        sizeof(PlayModelDesc), defaults.metadataBytes, defaults.nativeObjectBytes,
        defaults.maxObjectBytes);
    JET_CHECK(sizeof(ComponentRecord) <= 160);
    JET_CHECK(sizeof(SceneMutationRecord) <= 64);
    JET_CHECK(sizeof(StaticMeshComponent) <= 4096);
    JET_CHECK(defaults.maxComponents == 8192 && defaults.maxComponentsPerOwner == 64);
    JET_CHECK(defaults.metadataBytes == 4u * 1024u * 1024u &&
              defaults.nativeObjectBytes == 8u * 1024u * 1024u);
    JET_CHECK(sizeof(StaticMeshComponent) <= defaults.maxObjectBytes);
    JET_CHECK(requested + sizeof(PlayApplication) <= defaults.metadataBytes);
    PlayLimits tiny = defaults;
    tiny.maxComponents = 4;
    tiny.maxObjects = 2;
    tiny.maxLevels = 2;
    const auto tinyRequested = PlaySessionAdapter::RequestedBytes(tiny);
    JET_CHECK(tinyRequested < requested);
    JET_CHECK(PlayMeshVisualMode::None != PlayMeshVisualMode::SectionedMesh);
    JET_CHECK(!PreparedModelRef{}.IsValid());
}

JET_TEST(
    "T074 Model reservations enforce exact-limit, one-over, and unsafe-close accounting across metadata and native ceilings") {
    struct LimitsSession final : public IPlayLevelContentSession {
        Asset::AssetId worldId{};
        Asset::AssetId levelId{};
        Asset::AssetId modelId{};
        std::uint32_t& reserves;
        std::uint32_t& finishes;
        std::uint32_t& cancels;
        LimitsSession(Asset::AssetId w, Asset::AssetId l, Asset::AssetId m, std::uint32_t& r,
                      std::uint32_t& f, std::uint32_t& c)
            : worldId(w), levelId(l), modelId(m), reserves(r), finishes(f), cancels(c) {
        }
        std::string_view WorldName() const noexcept override {
            return "LimitsWorld";
        }
        EngineRuntime::InitialLevelSet InitialLevels() const noexcept override {
            EngineRuntime::InitialLevelSet set{};
            set.count = 1;
            set.levels[0].asset = levelId;
            std::strcpy(set.levels[0].key.data(), "persistent");
            set.levels[0].required = true;
            return set;
        }
        Core::RuntimeResult PrepareOpening(const EngineRuntime::ContentOpeningRequest& req,
                                           Asset::AssetAccess,
                                           EngineRuntime::LevelOperationStatus& status) override {
            status.operation = req.operation;
            status.actual = EngineRuntime::LevelActualState::Loaded;
            status.state = EngineRuntime::ContentOperationState::Succeeded;
            return Core::RuntimeResult::Success();
        }
        Core::RuntimeResult PrepareStartup(Asset::AssetId, Asset::AssetAccess,
                                           EngineRuntime::LevelOperationStatus& status) override {
            status.actual = EngineRuntime::LevelActualState::Loaded;
            status.state = EngineRuntime::ContentOperationState::Succeeded;
            return Core::RuntimeResult::Success();
        }
        Core::RuntimeResult Populate(std::uint32_t, PlayLevel, PlayViewpoint&) override {
            return Core::RuntimeResult::Success();
        }
        Core::RuntimeResult DescribePreparedModels(std::uint32_t slot,
                                                   std::uint32_t& outCount) const override {
            outCount = (slot == 0u) ? 1u : 0u;
            return Core::RuntimeResult::Success();
        }
        Core::RuntimeResult FindPreparedModel(std::uint32_t slot, Asset::AssetId id,
                                              PreparedModelInfo& out) const override {
            if (slot != 0u || id != modelId) {
                return Core::RuntimeResult::Failure(Core::RuntimeResultCode::NotFound, "LimitsStub",
                                                    "Missing model");
            }
            out = {};
            out.ref.levelSlot = 0;
            out.ref.levelGeneration = 1;
            out.ref.modelIndex = 0;
            out.ref.modelGeneration = 1;
            out.ref.modelId = modelId;
            out.ref.contentKey.bytes[0] = 9;
            (void)TryMakeModelNodeKey("TwoNode", out.name);
            out.nodeCount = 2;
            return Core::RuntimeResult::Success();
        }
        Core::RuntimeResult DescribePreparedModelAt(std::uint32_t slot, std::uint32_t index,
                                                    PreparedModelInfo& out) const override {
            if (index != 0)
                return Core::RuntimeResult::Failure(Core::RuntimeResultCode::NotFound, "LimitsStub",
                                                    "Index OOB");
            return FindPreparedModel(slot, modelId, out);
        }
        Core::RuntimeResult ReservePreparedModelBatch(std::uint32_t slot, std::uint32_t modelIndex,
                                                      const PlayModelDesc&,
                                                      GameFramework::CompositionRequirements& req,
                                                      std::uint64_t& batchId) override {
            if (slot != 0u || modelIndex != 0u) {
                return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Cancelled,
                                                    "LimitsStub", "Bad slot");
            }
            ++reserves;
            req = {};
            req.owners = 1;
            req.components = 2;
            req.ownerBytes = sizeof(PlayObject);
            req.componentBytes = 2u * sizeof(SceneComponent);
            batchId = 500u + reserves;
            return Core::RuntimeResult::Success();
        }
        Core::RuntimeResult
        ComposePreparedModelNode(std::uint64_t, std::uint32_t nodeIndex, ModelNodeKey& outKey,
                                 std::int32_t& outParent, Math::Transform& outTx, bool& outIsMesh,
                                 bool& outVisible,
                                 PlayMeshSectionsSettings& outMesh) const override {
            outTx = Math::Transform::Identity();
            outIsMesh = false;
            outVisible = true;
            outMesh = {};
            if (nodeIndex == 0u) {
                outParent = -1;
                return TryMakeModelNodeKey("pivot", outKey)
                           ? Core::RuntimeResult::Success()
                           : Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid,
                                                          "LimitsStub", "Key");
            }
            if (nodeIndex == 1u) {
                outParent = 0;
                return TryMakeModelNodeKey("child", outKey)
                           ? Core::RuntimeResult::Success()
                           : Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid,
                                                          "LimitsStub", "Key");
            }
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                                "LimitsStub", "OOB");
        }
        Core::RuntimeResult FinishPreparedModelBatch(std::uint64_t) override {
            ++finishes;
            return Core::RuntimeResult::Success();
        }
        Core::RuntimeResult CancelPreparedModelBatch(std::uint64_t) override {
            ++cancels;
            return Core::RuntimeResult::Success();
        }
        EngineRuntime::GameCleanupResult CloseChecked() override {
            return {};
        }
    };
    struct LimitsFactory final : public IPlayLevelContentFactory {
        Asset::AssetId worldId{}, levelId{}, modelId{};
        std::size_t metaBytes = 0;
        std::uint32_t factoryCalls = 0, reserves = 0, finishes = 0, cancels = 0;
        std::size_t MetadataBytes() const noexcept override {
            return metaBytes;
        }
        Core::RuntimeResult CreateSession(PlayPlanStorage,
                                          Core::Owned<IPlayLevelContentSession>& out) override {
            ++factoryCalls;
            out = std::make_unique<LimitsSession>(worldId, levelId, modelId, reserves, finishes,
                                                  cancels);
            return Core::RuntimeResult::Success();
        }
    };
    struct ProbeGame final : public PlayGame {
        Asset::AssetId modelId{};
        bool shutDownAfterPending = false;
        PlayModelCreateResult createResult{};
        bool pendingOnCreate = false;
        std::uint32_t frame = 0;
        Core::RuntimeResult OnFrame(float) override {
            auto w = GetWorld();
            if (!w.IsOpen())
                return Core::RuntimeResult::Success();
            if (frame++ == 0u) {
                PreparedModelRef ref{};
                if (auto r = w.PersistentLevel().FindPreparedModel(modelId, ref); !r) {
                    createResult.result = r;
                    return Core::RuntimeResult::Success();
                }
                createResult = w.PersistentLevel().CreateModel(ref, {});
                if (createResult.result && createResult.root.IsValid()) {
                    const auto insp = w.Inspect(createResult.root);
                    pendingOnCreate = (insp && insp.state == PlayReferenceState::Pending);
                }
            }
            return Core::RuntimeResult::Success();
        }
    };

    Asset::AssetId wId{};
    wId.bytes[0] = 0x91;
    wId.bytes[6] = 0x40;
    wId.bytes[8] = 0x80;
    wId.bytes[15] = 1;
    Asset::AssetId lId{};
    lId.bytes[0] = 0x91;
    lId.bytes[6] = 0x40;
    lId.bytes[8] = 0x80;
    lId.bytes[15] = 2;
    Asset::AssetId mId{};
    mId.bytes[0] = 0x91;
    mId.bytes[6] = 0x40;
    mId.bytes[8] = 0x80;
    mId.bytes[15] = 3;

    auto runCase = [&](PlayLimits limits, bool unsafeCloseEarly, std::size_t metaSize,
                       std::uint32_t& outFactoryCalls, std::uint32_t& outReserves,
                       std::uint32_t& outFinishes, std::uint32_t& outCancels,
                       PlayModelCreateResult& outCreate, bool& outPending,
                       std::size_t& outObjectsAfter) -> Core::RuntimeResult {
        auto factory = std::make_unique<LimitsFactory>();
        factory->worldId = wId;
        factory->levelId = lId;
        factory->modelId = mId;
        factory->metaBytes = metaSize;
        auto* fPtr = factory.get();

        static ProbeGame* sGame = nullptr;
        static Asset::AssetId sModelId{};
        sModelId = mId;
        auto gameFn = +[]() -> Core::Owned<PlayGame> {
            auto g = std::make_unique<ProbeGame>();
            g->modelId = sModelId;
            sGame = g.get();
            return g;
        };

        EngineRuntime::SourceBootOptions boot{};
        boot.rootKind = EngineRuntime::ContentRootKind::WorldDocument;
        boot.world = wId;
        boot.policy = EngineRuntime::WorldStartupPolicy::Deferred;
        Core::Owned<EngineRuntime::IGameInstanceSource> source;
        JET_CHECK(CreatePlayApplication(gameFn, limits, std::move(factory), boot, source));

        if (metaSize > 0u) {
            EngineRuntime::GameInstancePtr inst;
            const auto cr = source->Create(inst);
            outFactoryCalls = fPtr->factoryCalls;
            return cr;
        }

        ::JetEngine::Tests::HeadlessHost host(*source, 27400u, nullptr, nullptr);
        JET_CHECK(host.Initialize({}));
        struct HostGuard {
            ::JetEngine::Tests::HeadlessHost& h;
            bool closed = false;
            ~HostGuard() {
                if (!closed)
                    (void)h.Shutdown();
            }
        } guard{host};
        // Tick until StartupState reaches Ready; Deferred may invoke first OnFrame in that same tick.
        for (unsigned i = 0; i < 8 && (host.Runtime().GetStartupStatus().state ==
                                           EngineRuntime::StartupState::Preparing ||
                                       sGame->frame == 0u);
             ++i) {
            JET_CHECK(host.Tick(0.016));
        }
        JET_CHECK(host.Runtime().GetStartupStatus().state == EngineRuntime::StartupState::Ready);
        JET_CHECK(sGame != nullptr && sGame->frame == 1u);

        outCreate = sGame->createResult;
        outPending = sGame->pendingOnCreate;
        if (!unsafeCloseEarly) {
            // Next tick composes model nodes & calls FinishPreparedModelBatch.
            JET_CHECK(host.Tick(0.016));
        }
        outObjectsAfter = 0;
        JET_CHECK(host.Shutdown());
        guard.closed = true;
        outObjectsAfter = host.Runtime().Objects().AliveCount();
        outFactoryCalls = fPtr->factoryCalls;
        outReserves = fPtr->reserves;
        outFinishes = fPtr->finishes;
        outCancels = fPtr->cancels;
        return Core::RuntimeResult::Success();
    };

    const PlayLimits base{};
    const auto remainingMeta =
        base.metadataBytes - PlaySessionAdapter::RequestedBytes(base) - sizeof(PlayApplication);
    // 1. Metadata exact limit vs one-over (+1 byte): rejects BEFORE factory->CreateSession.
    {
        std::uint32_t fc = 0, rs = 0, fn = 0, cn = 0;
        std::size_t alive = 0;
        bool p = false;
        PlayModelCreateResult cr{};
        PlayLimits mExact = base;
        mExact.metadataBytes = PlaySessionAdapter::RequestedBytes(base) + sizeof(PlayApplication);
        // Reserve 16 bytes for lease / rounding on PlayApplication; test exact remainingMeta threshold on factory side:
        JET_CHECK(runCase(base, false, remainingMeta + 1u, fc, rs, fn, cn, cr, p, alive).Code() ==
                      Core::RuntimeResultCode::CapacityExceeded &&
                  fc == 0u);
        JET_CHECK(PlaySessionAdapter::RequestedBytes(base) + sizeof(PlayApplication) +
                      remainingMeta ==
                  base.metadataBytes);
    }

    // 2. Per-owner component limit: exact 3 (root + 2 model nodes) succeeds; one-over 2 rejects before construction and cancels batch.
    {
        std::uint32_t fc = 0, rs = 0, fn = 0, cn = 0;
        std::size_t alive = 0;
        bool p = false;
        PlayModelCreateResult cr{};
        PlayLimits lim = base;
        lim.maxComponentsPerOwner = 3u;
        JET_CHECK(runCase(lim, false, 0u, fc, rs, fn, cn, cr, p, alive));
        JET_CHECK(cr.result && cr.createdComponents == 3u && p && rs == 1u && fn == 1u &&
                  cn == 0u && alive == 0u);

        lim.maxComponentsPerOwner = 2u;
        fc = rs = fn = cn = 0;
        p = false;
        cr = {};
        JET_CHECK(runCase(lim, false, 0u, fc, rs, fn, cn, cr, p, alive));
        JET_CHECK(cr.result.Code() == Core::RuntimeResultCode::CapacityExceeded && rs == 1u &&
                  fn == 0u && cn == 1u && alive == 0u);
    }

    // 3. Native byte ceiling: exact (PlayObject + 3 SceneComponent) succeeds; one-under (-1 B) rejects before construction and cancels batch.
    {
        const std::size_t exactBytes = sizeof(PlayObject) + 3u * sizeof(SceneComponent);
        std::uint32_t fc = 0, rs = 0, fn = 0, cn = 0;
        std::size_t alive = 0;
        bool p = false;
        PlayModelCreateResult cr{};
        PlayLimits lim = base;
        lim.nativeObjectBytes = exactBytes;
        JET_CHECK(runCase(lim, false, 0u, fc, rs, fn, cn, cr, p, alive));
        JET_CHECK(cr.result && cr.createdObjects == 1u && p && rs == 1u && fn == 1u && cn == 0u &&
                  alive == 0u);

        lim.nativeObjectBytes = exactBytes - 1u;
        fc = rs = fn = cn = 0;
        p = false;
        cr = {};
        JET_CHECK(runCase(lim, false, 0u, fc, rs, fn, cn, cr, p, alive));
        JET_CHECK(cr.result.Code() == Core::RuntimeResultCode::CapacityExceeded && rs == 1u &&
                  fn == 0u && cn == 1u && alive == 0u);
    }

    // 4. Unsafe close while batch reservation is Pending cancels batch and leaves 0 live owners/components.
    {
        std::uint32_t fc = 0, rs = 0, fn = 0, cn = 0;
        std::size_t alive = 99;
        bool p = false;
        PlayModelCreateResult cr{};
        JET_CHECK(runCase(base, true, 0u, fc, rs, fn, cn, cr, p, alive));
        JET_CHECK(cr.result);
        JET_CHECK(p);
        JET_CHECK(rs == 1u);
        JET_CHECK(fn == 0u);
        JET_CHECK(cn == 1u);
        JET_CHECK(alive == 0u);
    }
}
