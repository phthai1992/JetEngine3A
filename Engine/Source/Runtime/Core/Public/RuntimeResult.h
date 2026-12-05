#pragma once
// @je-contract: Docs/Architecture/Contracts/errors-and-numerics.md | @je-adr: 0018, 0030

#include <memory>
#include <string>
#include <utility>

namespace JetEngine::Core {

enum class RuntimeResultCode {
    Success,
    InvalidTransition,
    InvalidArgument,
    InitializationFailed,
    SurfaceUnavailable,
    GraphicsFailure,
    GameFailure,
    ThreadViolation,
    InjectedFailure,
    Unsupported,
    Cancelled,
    NotFound,
    IoFailure,
    DataInvalid,
    CapacityExceeded,
};

// Set by the operation that fails, never derived from the code -- the same
// code can be Fatal in one stage and Recoverable in another (a surface load
// failure during startup versus during a resize is the clearest example).
enum class RuntimeResultSeverity {
    // The session is intact; the caller reports the failure and continues.
    Recoverable,
    // An invariant required by the session is broken; ordered teardown of
    // whatever succeeded is warranted, in reverse order.
    Fatal,
};

class RuntimeResult final {
public:
    static RuntimeResult Success() {
        return {};
    }

    static RuntimeResult Failure(RuntimeResultCode code, std::string stage, std::string message,
                                 RuntimeResultSeverity severity = RuntimeResultSeverity::Fatal) {
        return RuntimeResult(code, std::move(stage), std::move(message), severity);
    }

    [[nodiscard]] bool Succeeded() const noexcept {
        return code_ == RuntimeResultCode::Success;
    }
    [[nodiscard]] explicit operator bool() const noexcept {
        return Succeeded();
    }
    [[nodiscard]] RuntimeResultCode Code() const noexcept {
        return code_;
    }
    [[nodiscard]] const std::string& Stage() const noexcept {
        return stage_;
    }
    [[nodiscard]] const std::string& Message() const noexcept {
        return message_;
    }
    // Meaningless on a successful result; always Fatal there by construction.
    [[nodiscard]] RuntimeResultSeverity Severity() const noexcept {
        return severity_;
    }

private:
    RuntimeResult() = default;
    RuntimeResult(RuntimeResultCode code, std::string stage, std::string message,
                  RuntimeResultSeverity severity)
        : code_(code), stage_(std::move(stage)), message_(std::move(message)), severity_(severity) {
    }

    RuntimeResultCode code_ = RuntimeResultCode::Success;
    std::string stage_;
    std::string message_;
    RuntimeResultSeverity severity_ = RuntimeResultSeverity::Fatal;
};

// Public APIs use Owned for transferred lifetime and Borrowed for call-scoped access.
template <typename T> using Owned = std::unique_ptr<T>;

template <typename T> class Borrowed final {
public:
    explicit Borrowed(T& value) noexcept : value_(&value) {
    }
    [[nodiscard]] T& Get() const noexcept {
        return *value_;
    }
    [[nodiscard]] T* operator->() const noexcept {
        return value_;
    }

private:
    T* value_;
};

} // namespace JetEngine::Core
