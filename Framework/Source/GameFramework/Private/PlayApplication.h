#pragma once
#include "PlayTypes.h"
#include "PlayGame.h"
#include "Host/PlayLevelContent.h"
#include "InputSnapshot.h"
#include "IGameInstanceSource.h"
#include <array>
#include <exception>
#include <thread>

namespace JetEngine::GameFramework::Detail {
enum class Stage : std::uint8_t {
    Idle,
    Configure,
    LevelSetup,
    NativeConstruction,
    NativeBinding,
    Compose,
    Prepare,
    Start,
    GameFrame,
    Update,
    Visitor,
    GameClosing,
    Stop,
    Release,
    SessionShutdown,
    NativeRelease
};
enum class Operation : std::uint8_t {
    Create,
    Inspect,
    Find,
    Destroy,
    Mutate,
    Input,
    Borrow,
    Register,
    Diagnostic,
    RequestLevel,
    OwnRead,
    Compose
};
enum class ScopeKind : std::uint8_t { Free, Session, World, Level };
enum class ScopeState : std::uint8_t { Free, Opening, Open, Closing, Retired };
struct ScopeSlot final {
    ScopeKind kind = ScopeKind::Free;
    ScopeState state = ScopeState::Free;
    std::uint32_t generation = 1, parentSlot = UINT32_MAX, parentGeneration = 0,
                  ceilingSlot = UINT32_MAX;
    std::uint32_t levelIndex = UINT32_MAX, levelGeneration = 0;
    std::uint64_t domain = 0, world = 0, worldGeneration = 0, epoch = 0, terminalReserve = 8;
    PlaySessionAdapter* session = nullptr;
    PlayWorldState* provider = nullptr;
    void* nativeWorld = nullptr;
    const Application::InputSnapshot* input = nullptr;
    Stage stage = Stage::Idle, baseStage = Stage::Idle;
    bool active = false, retireOnRelease = false;
    std::uint32_t visitorDepth = 0;
};
struct CallbackOrigin final {
    AccessKey key{};
    IssuerIdentity issuer{};
};
class BorrowedIssuer;
// One application-owned allocation; values borrow it, never retain providers.
class PlayAccessArena final {
    friend class PlaySessionAdapter;
    friend class BorrowedIssuer;

public:
    explicit PlayAccessArena(const PlayLimits& limits)
        : owner_(std::this_thread::get_id()), limits_(limits) {
    }
    bool OnOwnerThread() const noexcept {
        return owner_ == std::this_thread::get_id();
    }
    bool HasSessions() const noexcept {
        if (!OnOwnerThread())
            return true;
        for (const auto& slot : slots_)
            if (slot.kind == ScopeKind::Session)
                return true;
        return false;
    }
    const PlayLimits& Limits() const noexcept {
        return limits_;
    }
    Core::RuntimeResult Acquire(ScopeKind, std::uint64_t domain, std::uint64_t world,
                                std::uint64_t generation, AccessKey& out);
    Core::RuntimeResult AcquireLevel(const AccessKey& parent, std::uint32_t level,
                                     std::uint32_t generation, AccessKey& out);
    std::uint64_t CurrentEpoch(const AccessKey&) const noexcept;
    void Release(const AccessKey&) noexcept;
    Core::RuntimeResultCode CheckCode(const AccessKey&, Operation,
                                      ScopeSlot** out = nullptr) const noexcept;
    Core::RuntimeResultCode CheckManagerEpoch(const AccessKey&,
                                              ScopeSlot** out = nullptr) const noexcept;
    AccessKey Capture(AccessKey) const noexcept;
    CallbackOrigin Origin() const noexcept {
        return OnOwnerThread() ? origin_ : CallbackOrigin{};
    }
    void SetOrigin(CallbackOrigin origin) noexcept {
        if (OnOwnerThread())
            origin_ = origin;
    }
    bool IsOpen(const AccessKey&) const noexcept;
    Core::RuntimeResult Enter(const AccessKey&, Stage, const Application::InputSnapshot*,
                              bool terminal = false);
    void Leave(const AccessKey&) noexcept;
    ScopeSlot* OwnedSlot(const AccessKey&) noexcept;
    static Core::RuntimeResult Result(Core::RuntimeResultCode, const char* stage = "Play.Access");

private:
    Core::RuntimeResultCode CheckIssuers(const AccessKey&, const ScopeSlot&,
                                         Operation) const noexcept;
    const std::thread::id owner_;
    const PlayLimits limits_;
    mutable std::array<ScopeSlot, 64> slots_{};
    CallbackOrigin origin_{};
    const BorrowedIssuer* borrowed_ =
        nullptr; // call-stack nodes; no retained provider or allocation
    // Root-owned diagnostic borrows survive storage-wise, never as authority.
    PlayLevelManager resetManager_{};
    PlayContentRequestId resetRequest_{};
    std::uint64_t resetSession_ = 0;
};
static_assert(sizeof(PlayAccessArena) <= 64 * 1024, "Application validation storage is bounded.");

// A saved borrow can name B while the outer callback belongs to A. Keep every
// active captured issuer in the intersection through nested owner/game getters.
class BorrowedIssuer final {
    friend class PlayAccessArena;

public:
    BorrowedIssuer(PlayAccessArena& arena, const AccessKey& key)
        : arena_(arena), key_(key), previous_(arena.borrowed_) {
        arena.borrowed_ = this;
    }
    ~BorrowedIssuer() {
        arena_.borrowed_ = previous_;
    }
    BorrowedIssuer(const BorrowedIssuer&) = delete;
    BorrowedIssuer& operator=(const BorrowedIssuer&) = delete;

private:
    PlayAccessArena& arena_;
    AccessKey key_;
    const BorrowedIssuer* previous_;
};

class Invocation final {
public:
    Invocation(PlayAccessArena& arena, const AccessKey& key, Stage stage,
               const Application::InputSnapshot* input = nullptr, bool terminal = false)
        : arena_(arena), key_(key), result_(arena.Enter(key, stage, input, terminal)),
          entered_(result_.Succeeded()) {
        if (entered_) {
            previous_ = arena_.Origin();
            auto issued = key_;
            issued.epoch = arena_.CurrentEpoch(key_);
            arena_.SetOrigin({issued, {}});
        }
    }
    ~Invocation() {
        if (entered_) {
            arena_.SetOrigin(previous_);
            arena_.Leave(key_);
        }
    }
    const Core::RuntimeResult& Result() const noexcept {
        return result_;
    }

private:
    PlayAccessArena& arena_;
    AccessKey key_;
    Core::RuntimeResult result_;
    bool entered_;
    CallbackOrigin previous_{};
};
// The outer object remains the issuer through nested visitors and game getters.
class CallbackIssuer final {
public:
    CallbackIssuer(PlayAccessArena& arena, ObjectRuntime::ObjectId object)
        : arena_(arena), previous_(arena.Origin()) {
        auto current = previous_;
        if (current.issuer.kind != IssuerKind::Component) {
            current.issuer = {};
            current.issuer.kind = IssuerKind::Owner;
            current.issuer.owner = object;
        }
        arena_.SetOrigin(current);
    }
    CallbackIssuer(PlayAccessArena& arena, IssuerIdentity component)
        : arena_(arena), previous_(arena.Origin()) {
        auto current = previous_;
        if (current.issuer.kind != IssuerKind::Component)
            current.issuer = component;
        arena_.SetOrigin(current);
    }
    ~CallbackIssuer() {
        arena_.SetOrigin(previous_);
    }

private:
    PlayAccessArena& arena_;
    CallbackOrigin previous_{};
};
// Constructor/binder/visitor guards inherit the current epoch. They never
// create lifecycle authority and restore the enclosing stage on every exit.
class StageOverride final {
public:
    StageOverride(PlayAccessArena& arena, const AccessKey& key, Stage stage)
        : slot_(arena.OwnedSlot(key)) {
        if (slot_) {
            previous_ = slot_->stage;
            slot_->stage = stage;
            visitor_ = stage == Stage::Visitor;
            if (visitor_)
                ++slot_->visitorDepth;
        }
    }
    ~StageOverride() {
        if (slot_) {
            if (visitor_)
                --slot_->visitorDepth;
            slot_->stage = previous_;
        }
    }

private:
    ScopeSlot* slot_;
    Stage previous_ = Stage::Idle;
    bool visitor_ = false;
};
class LevelCeiling final {
public:
    LevelCeiling(PlayAccessArena& arena, const AccessKey& parent, const AccessKey& level,
                 bool enabled)
        : slot_(enabled ? arena.OwnedSlot(parent) : nullptr) {
        if (slot_) {
            previous_ = slot_->ceilingSlot;
            slot_->ceilingSlot = level.slot;
        }
    }
    ~LevelCeiling() {
        if (slot_)
            slot_->ceilingSlot = previous_;
    }

private:
    ScopeSlot* slot_ = nullptr;
    std::uint32_t previous_ = UINT32_MAX;
};
class PlayApplication final : public EngineRuntime::IGameInstanceSource {
public:
    ~PlayApplication() override {
        if (providerLeased_ || arena_.HasSessions())
            std::terminate();
    }
    PlayApplication(PlayGameFactory factory, const PlayLimits& limits)
        : arena_(limits), factory_(factory) {
    }
    PlayApplication(PlayGameFactory factory, const PlayLimits& limits,
                    Core::Owned<IPlayLevelContentFactory> content,
                    EngineRuntime::SourceBootOptions boot)
        : arena_(limits), factory_(factory), contentFactory_(std::move(content)), boot_(boot),
          planPool_(new std::uint8_t[4 * 1024 * 1024]) {
    }
    Core::RuntimeResult Create(EngineRuntime::GameInstancePtr& out) override;
    EngineRuntime::SourceResourceRequirements ResourceRequirements() const noexcept override {
        return {contentFactory_ ? 4ULL * 1024 * 1024 : 0};
    }
    EngineRuntime::SourceBootOptions BootOptions() const noexcept override {
        return boot_;
    }

private:
    PlayAccessArena arena_;
    const PlayGameFactory factory_;
    Core::Owned<IPlayLevelContentFactory> contentFactory_;
    EngineRuntime::SourceBootOptions boot_{};
    Core::Owned<std::uint8_t[]> planPool_;
    bool providerLeased_ = false;
};
static_assert(sizeof(PlayApplication) <= 64 * 1024,
              "Application source and arena fit the validation reservation.");
}
