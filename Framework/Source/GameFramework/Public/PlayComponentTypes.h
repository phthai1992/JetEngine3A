#pragma once
#include "PlayTypes.h"
#include <array>
#include <optional>
#include <string_view>

namespace JetEngine::ObjectRuntime {
struct ClassInfo;
}
namespace JetEngine::GameFramework {
namespace Detail {
class PlayComponentState;
struct PlayComponentTestAccess;
}
class PlayComponent;
class SceneComponent;
class ComponentBuilder;

// Copied immutable text. A key confers no identity or command authority.
class ComponentKey final {
public:
    static constexpr std::size_t MaxLength = 64;
    std::string_view View() const noexcept {
        return bytes_.data();
    }
    bool Empty() const noexcept {
        return bytes_[0] == '\0';
    }
    static bool TryCopy(std::string_view text, ComponentKey& out) noexcept {
        if (text.empty() || text.size() > MaxLength || text[0] < 'a' || text[0] > 'z')
            return false;
        for (char c : text)
            if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'))
                return false;
        ComponentKey next;
        for (std::size_t i = 0; i < text.size(); ++i)
            next.bytes_[i] = text[i];
        out = next;
        return true;
    }
    static ComponentKey Root() noexcept {
        ComponentKey key;
        key.bytes_[0] = '@';
        key.bytes_[1] = 'r';
        key.bytes_[2] = 'o';
        key.bytes_[3] = 'o';
        key.bytes_[4] = 't';
        return key;
    }
    friend bool operator==(const ComponentKey& a, const ComponentKey& b) noexcept {
        return a.View() == b.View();
    }

private:
    std::array<char, MaxLength + 1> bytes_{};
};

// Inert, non-serializable identities; neither the ref nor its hint pins storage.
class PlayComponentRef final {
public:
    bool IsValid() const noexcept {
        return object_.IsValid() && owner_.IsValid() && object_.domain == owner_.Object().domain;
    }
    ObjectRuntime::ObjectId Object() const noexcept {
        return object_;
    }
    PlayObjectRef Owner() const noexcept {
        return owner_;
    }
    friend bool operator==(PlayComponentRef a, PlayComponentRef b) noexcept {
        return a.object_ == b.object_ && a.owner_ == b.owner_;
    }
    friend bool operator!=(PlayComponentRef a, PlayComponentRef b) noexcept {
        return !(a == b);
    }

private:
    friend class Detail::PlayComponentState;
    friend class Detail::PlayWorldState;
    friend struct Detail::PlayComponentTestAccess;
    ObjectRuntime::ObjectId object_{};
    PlayObjectRef owner_{};
    std::uint32_t hint_ = UINT32_MAX;
};
enum class ComponentRemovalPolicy : std::uint8_t { RejectChildren, Cascade };
enum class SceneAttachmentRule : std::uint8_t { KeepLocal, KeepWorld };
enum class ComponentOperationState : std::uint8_t { Queued, Succeeded, Failed, Cancelled };
enum class ComponentFailureStage : std::uint8_t {
    None,
    Registration,
    Admission,
    Compose,
    Prepare,
    Start,
    Update,
    Stop,
    Release,
    Access,
    Attachment,
    Visual
};
struct ScenePlacementDesc final {
    PlayComponentRef parent{};
    Math::Transform local = Math::Transform::Identity();
};
struct ComponentSpawnDesc final {
    std::string_view key; // call-borrowed; admission must copy before return
    bool updateEnabled = false;
    std::optional<ScenePlacementDesc> scene;
};
struct PlayComponentCreateResult final {
    Core::RuntimeResult result = Core::RuntimeResult::Success();
    PlayComponentRef component{};
    explicit operator bool() const noexcept {
        return result.Succeeded();
    }
};
struct PlayComponentInspectResult final {
    Core::RuntimeResult result = Core::RuntimeResult::Success();
    PlayComponentRef component{};
    PlayReferenceState state = PlayReferenceState::Expired;
    explicit operator bool() const noexcept {
        return result.Succeeded();
    }
};
struct PlayComponentListResult final {
    Core::RuntimeResult result = Core::RuntimeResult::Success();
    std::size_t required = 0, written = 0;
    // CapacityExceeded exposes required; it writes no partial output.
    explicit operator bool() const noexcept {
        return result.Succeeded();
    }
};
struct ComponentOperationToken final {
    PlayComponentRef component{};
    std::uint64_t sequence = 0;
    bool IsValid() const noexcept {
        return component.IsValid() && sequence;
    }
};
struct ComponentOperationStatus final {
    ComponentOperationToken operation{};
    ComponentOperationState state = ComponentOperationState::Queued;
    Core::RuntimeResultCode code = Core::RuntimeResultCode::Success;
};
struct ComponentOperationResult final {
    Core::RuntimeResult result = Core::RuntimeResult::Success();
    ComponentOperationToken operation{};
    PlayRequestDisposition disposition = PlayRequestDisposition::Accepted;
    explicit operator bool() const noexcept {
        return result.Succeeded();
    }
};
struct ComponentDiagnosticStatus final {
    PlayComponentRef component{};
    ComponentKey key{};
    const ObjectRuntime::ClassInfo* type = nullptr; // process-lifetime metadata, never an instance
    std::array<char, 97> authoredTypeKey{};
    ComponentFailureStage stage = ComponentFailureStage::None;
    Core::RuntimeResultCode code = Core::RuntimeResultCode::Success;
    PlayEndReason reason = PlayEndReason::None;
    bool detailRetained = false;
    std::uint64_t registryDomain = 0, failureSerial = 0;
};
}
