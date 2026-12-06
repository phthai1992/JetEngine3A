#pragma once
#include "PlayApplication.h"
#include "PlayObject.h"
#include "ObjectTable.h"
#include "World.h"
#include "IGameInstance.h"
#include "GameContentStatus.h"
#include "PlayComponentState.h"
#include <array>
#include <memory>
#include <optional>

namespace JetEngine::GameFramework::Detail {
class PlayDispatcher;
class PlayAdmission;
class PlayComponentDispatcher;
// Only the two World witnesses retain component detail; never copied per member.
struct ComponentFailureWitness final {
    PlayComponentRef component{};
    std::uint64_t serial = 0;
    ComponentFailureStage stage = ComponentFailureStage::None;
    bool current = false, emitted = false;
    ComponentKey key{}; // Owned first-detail key survives native reaping.
};
enum class RecordPhase : std::uint8_t { Pending, Prepared, Ready, Ending, Retiring };
enum class Hook : std::uint8_t {
    Configure,
    Setup,
    Prepare,
    Start,
    Frame,
    Update,
    Closing,
    Stop,
    Release,
    Shutdown
};
struct FailureSummary final {
    bool present = false, truncated = false;
    Core::RuntimeResultCode code = Core::RuntimeResultCode::Success;
    Core::RuntimeResultSeverity severity = Core::RuntimeResultSeverity::Fatal;
    Hook hook = Hook::Prepare;
    ObjectRuntime::ObjectId object{};
    const ObjectRuntime::ClassInfo* type = nullptr;
    std::uint64_t session = 0, world = 0, worldGeneration = 0, additional = 0;
    PlayEndReason reason = PlayEndReason::None;
    std::array<char, 49> stage{};
    std::array<char, 193> message{};
};
struct Record final {
    bool occupied = false, prepareEntered = false, startAttempted = false, started = false,
         composed = false;
    bool stopAttempted = false, releaseAttempted = false, pendingPreparation = false;
    bool update = false, desiredUpdate = false, visible = true, commandQueued = false;
    ObjectRuntime::ObjectId id{};
    PlayObject* object = nullptr;
    const ObjectRuntime::ClassInfo* type = nullptr;
    World::LevelId level{};
    World::EntityId entity{};
    RecordPhase phase = RecordPhase::Pending;
    Math::Transform transform = Math::Transform::Identity();
    PlayVisual visual{};
    PlayVisualStatus visualStatus{};
    PlayEndReason reason = PlayEndReason::None;
    std::uint64_t sequence = 0, due = 0;
    std::size_t bytes = 0;
    FailureSummary failure{};
    std::uint64_t modelBatchId = 0;
    std::uint32_t modelNodeCount = 0, reservedModelComponents = 0;
    std::size_t reservedModelBytes = 0;
};
enum class WorkKind : std::uint8_t { Owner, Component };
struct Command final {
    std::uint32_t record = UINT32_MAX;
    WorkKind kind = WorkKind::Owner;
};
inline bool ReserveWork(Command* commands, std::uint32_t& count, std::uint32_t capacity,
                        WorkKind kind, std::uint32_t record) noexcept {
    if (count >= capacity || !commands)
        return false;
    commands[count++] = {record, kind};
    return true;
}
class PlayWorldState final {
    friend struct PlayInternalAccess;

public:
    PlayWorldState(PlayAccessArena&, const PlayLimits&);
    ~PlayWorldState() noexcept;
    static PlayWorldState* ResolveKey(const AccessKey&, Operation, Core::RuntimeResult&);
    static std::size_t ArrayBytes(const PlayLimits&) noexcept;
    std::size_t MetadataBytes() const noexcept {
        return metadataBytes_;
    }
    Core::RuntimeResult Initialize(const EngineRuntime::GameInstanceContext&);
    Core::RuntimeResult Bind(World::World&, Asset::AssetAccess);
    void Unbind() noexcept;
    PlayWorld IssuedView() const noexcept;
    Core::RuntimeResult RegisterType(const ObjectRuntime::ClassInfo&, bool component = false);
    Core::RuntimeResult RegisterBuiltInComponentType(const ObjectRuntime::ClassInfo&);
    using Factory = Core::Owned<ObjectRuntime::Object> (*)(void*);
    PlayComponentCreateResult CreateComponent(PlayObjectRef, const ObjectRuntime::ClassInfo&,
                                              std::size_t, const ComponentSpawnDesc&, Factory,
                                              void*, bool root = false);
    bool BindComponent(ObjectRuntime::Object&, ObjectRuntime::ObjectId, std::uint32_t) noexcept;
    bool ComponentAdmissionAllowed(const PlayComponent&, ObjectRuntime::ObjectId) const noexcept;
    AccessKey ComponentKeyFor(const PlayComponent&) const noexcept;
    ComponentKey CopiedComponentKey(const PlayComponent&) const noexcept;
    PlayWorld ComponentView(const PlayComponent&) const noexcept;
    PlayLevel ComponentLevel(const PlayComponent&) const noexcept;
    PlayInputView ComponentInput(const PlayComponent&) const noexcept;
    PlayLevelManager ComponentManager(const PlayComponent&) const noexcept;
    AccessKey OwnerComponentKey(const PlayObject&) const noexcept;
    PlayComponentRef ComponentReference(std::uint32_t) const noexcept;
    PlayComponentRef RootComponent(PlayObjectRef) const noexcept;
    PlayComponentRef RootComponentFor(const PlayObject&) const noexcept;
    Core::RuntimeResult CloseComponents(ObjectRuntime::ObjectCloseAccess);
    PlayComponentInspectResult InspectComponent(PlayObjectRef, PlayComponentRef,
                                                const ObjectRuntime::ClassInfo* = nullptr) const;
    PlayComponentInspectResult FindComponent(PlayObjectRef, PlayComponentRef, std::string_view,
                                             bool, const ObjectRuntime::ClassInfo&,
                                             PlayComponentBorrowAccess&);
    PlayComponentListResult ListComponents(PlayObjectRef, const ObjectRuntime::ClassInfo&,
                                           PlayComponentRef*, std::size_t) const;
    Core::RuntimeResult VisitComponent(PlayComponentRef, const ObjectRuntime::ClassInfo&,
                                       Core::RuntimeResult (*)(ObjectRuntime::Object&, void*),
                                       void*);
    Core::RuntimeResult SetComponentUpdate(PlayComponent&, bool);
    Core::RuntimeResult CheckScene(const SceneComponent&, Operation, ComponentRecord*&) const;
    Core::RuntimeResult ReadSceneLocal(const SceneComponent&, Math::Transform&) const;
    Core::RuntimeResult WriteSceneLocal(SceneComponent&, const Math::Transform&);
    Core::RuntimeResult ReadSceneWorld(const SceneComponent&, Math::Mat4&) const;
    Core::RuntimeResult ReadSceneParent(const SceneComponent&, PlayComponentRef&) const;
    ComponentOperationResult AttachScene(SceneComponent&, PlayComponentRef, SceneAttachmentRule);
    Core::RuntimeResult QueryComponentOperation(const AccessKey&, PlayObjectRef,
                                                ComponentOperationToken,
                                                ComponentOperationStatus&) const;
    void ApplySceneMutation(std::uint32_t);
    void SnapshotScene(ComponentRecord&) noexcept;
    PlayRequestResult RemoveComponent(const AccessKey&, PlayObjectRef, PlayComponentRef,
                                      ComponentRemovalPolicy);
    Core::RuntimeResult Compose(Record&);
    PlayComponentCreateResult ConstructComponent(
        ComponentBuilder&, PlayObjectRef, const ObjectRuntime::ClassInfo&,
        const ComponentSpawnDesc&,
        PlayComponentCreateResult (*)(ComponentBuilder&, const ComponentSpawnDesc&, const void*),
        const void*);
    void RememberComponent(PlayComponentRef, ComponentFailureStage, const Core::RuntimeResult&);
    Core::RuntimeResult ComponentDiagnostic(PlayObjectRef, PlayComponentRef,
                                            ComponentDiagnosticStatus&) const;
    Core::RuntimeResult InitialPlacement(PlayObjectRef, PlayComponentRef,
                                         const ScenePlacementDesc&);
    Core::RuntimeResult ReferenceByKey(PlayObjectRef, std::string_view, PlayComponentRef&) const;
    Core::RuntimeResult DetachComponents(Record&);
    void ReapComponents() noexcept;
    void ComponentStatistics(PlayContentStatistics&) const noexcept;
    PlayCreateResult Create(const ObjectRuntime::ClassInfo&, std::size_t, const PlaySpawnDesc&,
                            Factory, void*, World::LevelId level = {},
                            Factory rootFactory = nullptr, bool allowDefaultModelOwner = false);
    PlayCreateResult CreateNamed(std::string_view, const PlaySpawnDesc&, World::LevelId level = {});
    Core::RuntimeResult ResolveModelLevelSlot(PlayLevelRef, std::uint32_t& outSlot,
                                              bool requireReady = true) const;
    Core::RuntimeResult FindPreparedModel(PlayLevelRef, Asset::AssetId, PreparedModelRef&);
    Core::RuntimeResult GetPreparedModelInfo(PlayLevelRef, PreparedModelRef, PreparedModelInfo&);
    PlayModelCreateResult CreateModel(PlayLevelRef, PreparedModelRef, const PlayModelDesc&);
    void ReleaseRecordModelReservation(Record&) noexcept;
    void CancelRecordModelBatch(Record&) noexcept;
    bool AdmissionAllowed(const PlayObject&, ObjectRuntime::ObjectId) const noexcept;
    PlayObjectRef Reference(const Record&) const noexcept;
    PlayWorld ActorView(const PlayObject&) const noexcept;
    PlayLevel ActorLevel(const PlayObject&) const noexcept;
    PlayLevelManager ActorManager(const PlayObject&) const noexcept;
    PlayLevel RootLevel(const AccessKey&) const noexcept;
    PlayLevel LevelView(World::LevelId, AccessKey issued = {}) const noexcept;
    Core::RuntimeResult AddLevelScope(World::LevelId);
    AccessKey ObjectKey(const PlayObject&) const noexcept;
    bool Belongs(PlayObjectRef, PlayLevelRef) const noexcept;
    World::LevelId NativeLevel(PlayLevelRef) const noexcept;
    Core::RuntimeResult DeclaredSlot(std::string_view, std::uint32_t&) const;
    PlayContentResult RequestContent(std::string_view, EngineRuntime::LevelTarget);
    Core::RuntimeResult ContentStatus(std::string_view, PlayLevelStatus&) const;
    Core::RuntimeResult ContentStatus(std::uint32_t, PlayLevelStatus&) const;
    Core::RuntimeResult ContentStatus(PlayContentRequestId, PlayLevelStatus&) const;
    Core::RuntimeResult AssetContentStatus(Asset::AssetId, PlayLevelStatus&) const;
    Core::RuntimeResult DeclaredLevel(std::string_view, PlayLevel&) const;

    PlayInspectResult Inspect(PlayObjectRef,
                              const ObjectRuntime::ClassInfo* requested = nullptr) const;
    Core::RuntimeResult ReadTransform(const PlayObject&, Math::Transform&) const;
    Core::RuntimeResult WriteTransform(PlayObject&, const Math::Transform&);
    PlayInputView InputView(const PlayObject&) const noexcept;
    bool OnOwnerThread() const noexcept {
        return arena_.OnOwnerThread();
    }
    bool ValidateIssuer(const IssuerIdentity&, bool allowEnding = false) const noexcept;
    PlayRequestResult RequestDestroy(PlayObjectRef);
    PlayRequestResult RequestSelf(PlayObject&);
    bool AcceptDestroy(PlayObject&) noexcept;
    Core::RuntimeResult SetUpdate(PlayObject&, bool);
    Core::RuntimeResult SetVisibility(PlayObject&, bool);
    PlayInspectResult Find(PlayObjectRef, const ObjectRuntime::ClassInfo&, PlayBorrowAccess&);
    Core::RuntimeResult Visit(PlayObjectRef, const ObjectRuntime::ClassInfo&,
                              Core::RuntimeResult (*)(ObjectRuntime::Object&, void*), void*);

    // Fixed-slot component domain registry (ADR-0035) ---------------------
    bool RegisterDomain(ComponentDomainSlot slot,
                        std::unique_ptr<IComponentDomain> domain) noexcept;
    [[nodiscard]] IComponentDomain* FindDomain(ComponentDomainSlot slot) noexcept;
    [[nodiscard]] const IComponentDomain* FindDomain(ComponentDomainSlot slot) const noexcept;

    template <typename T>
    [[nodiscard]] T* Domain(ComponentDomainSlot slot) noexcept {
        return static_cast<T*>(FindDomain(slot));
    }
    template <typename T>
    [[nodiscard]] const T* Domain(ComponentDomainSlot slot) const noexcept {
        return static_cast<const T*>(FindDomain(slot));
    }

    [[nodiscard]] ComponentDomainSlot
    ResolveDomainSlot(const ObjectRuntime::ClassInfo& type) const noexcept;
    void BindDomains() noexcept;
    void UnbindDomains() noexcept;
    Core::RuntimeResult NotifyDomainPrepare(ComponentRecord& record);
    void NotifyDomainEnd(ComponentRecord& record) noexcept;
    Core::RuntimeResult NotifyDomainOwnerPrepare(std::uint32_t ownerIndex);
    Core::RuntimeResult NotifyDomainOwnerVisibility(std::uint32_t ownerIndex, bool visible);
    Core::RuntimeResult NotifyDomainOwnerTransformChanging(std::uint32_t ownerIndex,
                                                           const Math::Transform& local) const;
    Core::RuntimeResult NotifyDomainOwnerValidateVisual(PlayVisual visual) const;
    Core::RuntimeResult NotifyDomainOwnerReserveVisual(PlayVisual visual, bool apply);
    void NotifyDomainOwnerDetaching(std::uint32_t ownerIndex) noexcept;
    void NotifyDomainLevelClosing(World::LevelId level) noexcept;

    // Internal to GameFramework/Private coordinators and domains only -----
    bool ReserveCommand(std::uint32_t) noexcept;
    bool ReserveComponentCommand(std::uint32_t) noexcept;
    Core::RuntimeResult MutableActor(PlayObject&, Record*&);
    Record* Locate(PlayObjectRef) const noexcept;
    bool SameScope(PlayObjectRef) const noexcept;
    bool BindCandidate(ObjectRuntime::Object&, ObjectRuntime::ObjectId, std::uint32_t) noexcept;
    ComponentRecord* LocateComponent(PlayComponentRef) const noexcept;
    PlayAccessArena& arena_;
    const PlayLimits limits_;
    PlayComponentState components_;
    Core::Owned<Record[]> records_;
    Core::Owned<std::uint32_t[]> order_;
    Core::Owned<Command[]> commands_;
    Core::Owned<const ObjectRuntime::ClassInfo*[]> types_;
    std::array<const ObjectRuntime::ClassInfo*, 8> builtInTypes_{};
    std::uint32_t orderCount_ = 0, commandCount_ = 0, typeCount_ = 0, builtInTypeCount_ = 0,
                  pendingCount_ = 0;
    std::uint32_t reservedModelComponents_ = 0;
    std::size_t nativeBytes_ = 0, metadataBytes_ = 0, reservedModelBytes_ = 0;
    bool inModelComposition_ = false, inCreateModel_ = false;
    std::uint64_t nextSequence_ = 1, boundary_ = 0, cohort_ = 0;
    std::uint64_t nextOperation_ = 1;
    std::array<std::uint64_t, 5> hookAttempts_{};
    std::optional<ObjectRuntime::ObjectAccess> objects_;
    EngineRuntime::EngineRuntime* engine_ = nullptr;
    PlaySessionAdapter* adapter_ = nullptr;
    EngineRuntime::IGameDiagnosticSink* diagnostics_ = nullptr;
    EngineRuntime::IGameVisualStatus* visualStatus_ = nullptr;
    EngineRuntime::IGameMeshSelectionAccess* meshSelections_ = nullptr;
    const Asset::ProjectContentDesc* content_ = nullptr;
    World::World* native_ = nullptr;
    Asset::AssetAccess assets_{};
    std::array<Asset::AssetAccess, 16> levelAssets_{};
    AccessKey key_{};
    EngineRuntime::RuntimeSessionGeneration session_ = 0;
    std::array<std::unique_ptr<IComponentDomain>, kMaxComponentDomains> domains_{};
    bool domainsBound_ = false;
    FailureSummary failure_{};
    FailureSummary cleanupFailure_{};
    ComponentFailureWitness componentFailure_{}, componentCleanupFailure_{};
    bool ready_ = false, closing_ = false, closingHookAttempted_ = false;
    bool streaming_ = false;
    std::array<AccessKey, 16> levelKeys_{};
    World::LevelId candidate_{};
    std::array<std::uint64_t, 16> closeRank_{};
};
}
