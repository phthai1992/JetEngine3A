#pragma once

#include "BuildConfig.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include <array>
#include <cstring>
#include <memory>

namespace JetEngine::Core {

enum class DiagnosticOutcome { Success, Skipped, Failure };
enum class DiagnosticRetentionClass { Automatic, Ordinary, Critical };

// Inline owned text: Record never allocates for strings or retains a caller pointer.
template <std::size_t Capacity> class DiagnosticText final {
    static_assert(Capacity > 0, "Diagnostic text requires a terminator slot");

public:
    DiagnosticText() = default;
    DiagnosticText(const char* value) {
        Assign(value);
    }
    bool Assign(const char* value) noexcept {
        std::size_t i = 0;
        if (value)
            while (i + 1 < Capacity && value[i]) {
                data_[i] = value[i];
                ++i;
            }
        data_[i] = 0;
        return value && value[i] != 0;
    }
    const char* c_str() const noexcept {
        return data_;
    }
    bool empty() const noexcept {
        return data_[0] == 0;
    }
    std::size_t size() const noexcept {
        std::size_t i = 0;
        while (data_[i])
            ++i;
        return i;
    }
    operator std::string() const {
        return std::string(data_);
    }
    bool operator==(const char* other) const {
        return std::string_view(data_) == std::string_view(other ? other : "");
    }
    bool operator==(const std::string& other) const {
        return std::string_view(data_) == other;
    }
    bool operator!=(const char* other) const {
        return !(*this == other);
    }
    friend bool operator==(const char* left, const DiagnosticText& right) {
        return right == left;
    }

private:
    char data_[Capacity]{};
};

struct RuntimeDiagnostic final {
    std::uint64_t sequence = 0;
    std::uint64_t sessionGeneration = 0;
    std::uint64_t surfaceGeneration = 0;
    std::uint64_t worldGeneration = 0;
    DiagnosticText<32> stage;
    // Caller-supplied phase name so Core gains no dependency on the module
    // that owns the FramePhase vocabulary; empty when the event is not
    // attributed to a specific frame phase.
    DiagnosticText<16> phaseName;
    DiagnosticText<96> message;
    // True when a game authored this event rather than the engine. A game
    // owns state the engine host cannot observe -- an entity identity belongs
    // to the game that created it -- so its events are reported separately
    // instead of being mistaken for engine lifecycle stages.
    DiagnosticOutcome outcome = DiagnosticOutcome::Success;
    bool gameAuthored = false;
    bool critical = false;
};

struct DiagnosticRetentionStats final {
    std::uint64_t ordinaryAccepted = 0, criticalAccepted = 0;
    std::uint64_t ordinaryDropped = 0, criticalDropped = 0, truncated = 0, criticalTruncated = 0;
    std::uint64_t interval = 1;
    bool Inconclusive() const noexcept {
        return criticalDropped != 0 || criticalTruncated != 0;
    }
};

class DiagnosticRecorder final {
    friend struct DiagnosticRecorderTestAccess;

public:
    DiagnosticRecorder() {
        events_.reserve(5120);
    }
    const DiagnosticRetentionStats& Retention() const noexcept {
        return retention_;
    }
    void Record(const char* stage, DiagnosticOutcome outcome = DiagnosticOutcome::Success,
                std::uint64_t sessionGeneration = 0, std::uint64_t surfaceGeneration = 0,
                const char* message = nullptr, const char* phaseName = "",
                std::uint64_t worldGeneration = 0, bool gameAuthored = false,
                DiagnosticRetentionClass retentionClass = DiagnosticRetentionClass::Automatic);
    // Owner acknowledges a successfully exported complete interval summary.
    bool AcknowledgeExport(std::uint64_t throughSequence) noexcept;
    void Clear() noexcept;
    void SetFrame(std::uint64_t frame) noexcept {
        frame_ = frame;
    }
    [[nodiscard]] const std::vector<RuntimeDiagnostic>& Events() const noexcept {
        return events_;
    }

private:
    std::uint64_t nextSequence_ = 1, frame_ = 0, recordRevision_ = 1, acknowledgedRevision_ = 0;
    std::vector<RuntimeDiagnostic> events_;
    DiagnosticRetentionStats retention_{};
    std::size_t ordinaryCount_ = 0, criticalCount_ = 0;
};

// Collection copies into two bounded export blocks; only the host drains them.
// Sink failure/drop is sticky evidence loss, never an implicit successful export.
class DiagnosticExportQueue final {
    friend struct DiagnosticExportQueueTestAccess;
    struct Block {
        std::array<char, 256 * 1024> bytes{};
        std::size_t size = 0;
    };

public:
    using Sink = bool (*)(const char*, std::size_t, void*);
    DiagnosticExportQueue() : blocks_(std::make_unique<std::array<Block, 2>>()) {
    }
    bool Enqueue(const char* bytes, std::size_t size) noexcept {
        if (!bytes || !size || size > 256 * 1024 || count_ == 2) {
            Increment(dropped_);
            return false;
        }
        auto& block = (*blocks_)[(head_ + count_) % 2];
        std::memcpy(block.bytes.data(), bytes, size);
        block.size = size;
        ++count_;
        return true;
    }
    bool DrainOne(Sink sink, void* context) {
        if (!count_)
            return true;
        auto& block = (*blocks_)[head_];
        bool written = false;
        try {
            written = sink && sink(block.bytes.data(), block.size, context);
        } catch (...) {
            written = false;
        }
        if (!written)
            Increment(failed_);
        block.size = 0;
        head_ = (head_ + 1) % 2;
        --count_;
        return written;
    }
    std::uint64_t Dropped() const noexcept {
        return dropped_;
    }
    std::uint64_t Failed() const noexcept {
        return failed_;
    }
    bool Inconclusive() const noexcept {
        return dropped_ || failed_;
    }

private:
    static void Increment(std::uint64_t& value) noexcept {
        if (value != UINT64_MAX)
            ++value;
    }
    std::unique_ptr<std::array<Block, 2>> blocks_;
    std::size_t head_ = 0, count_ = 0;
    std::uint64_t dropped_ = 0, failed_ = 0;
};
static_assert(5120 * sizeof(RuntimeDiagnostic) + 2 * (256 * 1024 + sizeof(std::size_t)) +
                      sizeof(DiagnosticRecorder) <
                  2 * 1024 * 1024,
              "Diagnostic retention/export exceeds its 2 MiB budget");

} // namespace JetEngine::Core
