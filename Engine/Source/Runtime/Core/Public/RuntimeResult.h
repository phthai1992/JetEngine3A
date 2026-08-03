#pragma once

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
};

class RuntimeResult final {
public:
    static RuntimeResult Success() { return {}; }

    static RuntimeResult Failure(RuntimeResultCode code, std::string stage, std::string message) {
        return RuntimeResult(code, std::move(stage), std::move(message));
    }

    [[nodiscard]] bool Succeeded() const noexcept { return code_ == RuntimeResultCode::Success; }
    [[nodiscard]] explicit operator bool() const noexcept { return Succeeded(); }
    [[nodiscard]] RuntimeResultCode Code() const noexcept { return code_; }
    [[nodiscard]] const std::string& Stage() const noexcept { return stage_; }
    [[nodiscard]] const std::string& Message() const noexcept { return message_; }

private:
    RuntimeResult() = default;
    RuntimeResult(RuntimeResultCode code, std::string stage, std::string message)
        : code_(code), stage_(std::move(stage)), message_(std::move(message)) {}

    RuntimeResultCode code_ = RuntimeResultCode::Success;
    std::string stage_;
    std::string message_;
};

// Public APIs use Owned for transferred lifetime and Borrowed for call-scoped access.
template <typename T>
using Owned = std::unique_ptr<T>;

template <typename T>
class Borrowed final {
public:
    explicit Borrowed(T& value) noexcept : value_(&value) {}
    [[nodiscard]] T& Get() const noexcept { return *value_; }
    [[nodiscard]] T* operator->() const noexcept { return value_; }

private:
    T* value_;
};

} // namespace JetEngine::Core
