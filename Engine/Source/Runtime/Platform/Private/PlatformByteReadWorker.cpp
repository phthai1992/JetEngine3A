#include "PlatformPackagedBytes.h"

#include <algorithm>
#include <array>
#include <condition_variable>
#include <cstring>
#include <exception>
#include <mutex>
#include <new>
#include <thread>

namespace JetEngine::Platform {
namespace {

Core::RuntimeResult Error(Core::RuntimeResultCode code, const char* stage) {
    return Core::RuntimeResult::Failure(code,
                                        stage,
                                        "Rejected.",
                                        Core::RuntimeResultSeverity::Recoverable);
}

} // namespace

bool IsPortablePackagedPath(const char* path) noexcept {
    if (path == nullptr || *path == '\0' || std::strlen(path) > 512) {
        return false;
    }
    const char* segment = path;
    for (const char* current = path;; ++current) {
        const auto ch = static_cast<unsigned char>(*current);
        if (ch == '/' || ch == 0) {
            const auto length = current - segment;
            if (length == 0 || (length == 1 && *segment == '.') ||
                (length == 2 && segment[0] == '.' && segment[1] == '.')) {
                return false;
            }
            if (ch == 0) {
                return true;
            }
            segment = current + 1;
        } else if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                     (ch >= '0' && ch <= '9') || ch == '.' || ch == '_' || ch == '-')) {
            return false;
        }
    }
}

struct PlatformByteReadWorker::Impl {
    enum class State : std::uint8_t { Free, Queued, Reading, Ready, Failed, Cancelled };

    struct alignas(64) Block {
        std::uint8_t bytes[64]{};
    };

    struct Job {
        State state = State::Free;
        std::atomic_bool cancel{false};
        std::uint64_t generation = 1;
        std::array<char, 513> path{};
        std::uint64_t offset = 0;
        std::uint64_t session = 0;
        std::uint64_t reserved = 0;
        std::uint32_t count = 0;
        std::unique_ptr<Block[]> buffer;
        Core::RuntimeResult result = Core::RuntimeResult::Success();
    };

    PlatformByteSourceLimits limits{};
    PlatformRangeReader read = nullptr;
    void* context = nullptr;
    void (*contextDeleter)(void*) = nullptr;
    const std::thread::id owner = std::this_thread::get_id();
    mutable std::mutex mutex;
    std::mutex shutdownMutex;
    std::condition_variable changed;
    std::unique_ptr<Job[]> jobs;
    std::thread worker;
    PlatformByteSourceStats stats{};
    bool stopping = false;
    bool valid = false;

    Impl(PlatformByteSourceLimits cfg,
         PlatformRangeReader function,
         void* value,
         void (*deleter)(void*))
        : limits(cfg), read(function), context(value), contextDeleter(deleter) {
        stats.metadataBytes = sizeof(Impl) + sizeof(PlatformByteReadWorker) +
                              std::uint64_t(sizeof(Job)) * cfg.maxRequests;
        if (!read || !cfg.maxRequests || cfg.maxRequests > 128 || !cfg.maxChunkBytes ||
            !cfg.maxReservedChunkBytes || stats.metadataBytes > cfg.maxCpuAllocationBytes) {
            return;
        }
        try {
            jobs = std::make_unique<Job[]>(cfg.maxRequests);
            worker = std::thread([this] { Run(); });
            valid = true;
        } catch (const std::exception&) {
            jobs.reset();
        }
    }

    ~Impl() {
        Stop();
        if (contextDeleter != nullptr && context != nullptr) {
            contextDeleter(context);
            context = nullptr;
        }
    }

    [[nodiscard]] bool OnOwner() const noexcept { return std::this_thread::get_id() == owner; }

    Job* Find(PlatformByteReadTicket ticket) {
        if (!ticket.IsValid() || ticket.Value() > limits.maxRequests) {
            return nullptr;
        }
        auto& job = jobs[static_cast<std::size_t>(ticket.Value() - 1)];
        return job.state != State::Free && job.generation == ticket.Generation() ? &job : nullptr;
    }

    Job* Queued() {
        for (std::uint32_t index = 0; index < limits.maxRequests; ++index) {
            if (jobs[index].state == State::Queued) {
                return &jobs[index];
            }
        }
        return nullptr;
    }

    void Run() {
        std::unique_lock<std::mutex> lock(mutex);
        for (;;) {
            changed.wait(lock, [&] { return stopping || Queued() != nullptr; });
            auto* job = Queued();
            if (!job) {
                if (stopping) {
                    return;
                }
                continue;
            }
            job->state = State::Reading;
            lock.unlock();
            auto result = Core::RuntimeResult::Success();
            try {
                result = read(context,
                              job->path.data(),
                              job->offset,
                              reinterpret_cast<std::uint8_t*>(job->buffer.get()),
                              job->count,
                              job->cancel);
            } catch (const std::exception&) {
                result = Error(Core::RuntimeResultCode::IoFailure, "Platform.Byte.Read");
            }
            lock.lock();
            if (job->cancel.load(std::memory_order_acquire)) {
                job->result = Error(Core::RuntimeResultCode::Cancelled, "Platform.Byte.Read");
                job->state = State::Cancelled;
            } else if (result) {
                job->result = Core::RuntimeResult::Success();
                job->state = State::Ready;
            } else {
                job->result = Error(result.Code(), "Platform.Byte.Read");
                job->state = State::Failed;
            }
            changed.notify_all();
        }
    }

    void Stop() {
        std::lock_guard<std::mutex> shutdown(shutdownMutex);
        {
            std::lock_guard<std::mutex> lock(mutex);
            stopping = true;
            if (jobs) {
                for (std::uint32_t index = 0; index < limits.maxRequests; ++index) {
                    auto& job = jobs[index];
                    if (job.state == State::Free) {
                        continue;
                    }
                    job.cancel.store(true, std::memory_order_release);
                    if (job.state != State::Reading) {
                        job.state = State::Cancelled;
                        job.result = Error(Core::RuntimeResultCode::Cancelled, "Platform.Byte.Stop");
                    }
                }
            }
            changed.notify_all();
        }
        if (worker.joinable()) {
            worker.join();
        }
    }
};

PlatformByteReadWorker::PlatformByteReadWorker(PlatformByteSourceLimits limits,
                                               PlatformRangeReader reader,
                                               void* context,
                                               void (*contextDeleter)(void*))
    : impl_(std::make_unique<Impl>(limits, reader, context, contextDeleter)) {}

PlatformByteReadWorker::~PlatformByteReadWorker() = default;

Core::RuntimeResult PlatformByteReadWorker::BeginRead(const PlatformByteReadDesc& desc,
                                                      PlatformByteReadTicket& output) {
    auto& self = *impl_;
    if (!self.OnOwner()) {
        return Error(Core::RuntimeResultCode::ThreadViolation, "Platform.Byte.Begin");
    }
    if (!self.valid) {
        return Error(Core::RuntimeResultCode::InitializationFailed, "Platform.Byte.Begin");
    }
    if (!IsPortablePackagedPath(desc.relativePath) || !desc.byteCount || !desc.sessionGeneration ||
        desc.offset > UINT64_MAX - desc.byteCount) {
        return Error(Core::RuntimeResultCode::InvalidArgument, "Platform.Byte.Begin");
    }
    std::lock_guard<std::mutex> lock(self.mutex);
    if (self.stopping) {
        return Error(Core::RuntimeResultCode::InvalidTransition, "Platform.Byte.Begin");
    }
    const auto reserved = (std::uint64_t(desc.byteCount) + 63) & ~std::uint64_t(63);
    if (desc.byteCount > self.limits.maxChunkBytes ||
        self.stats.outstanding >= self.limits.maxRequests ||
        reserved > self.limits.maxReservedChunkBytes - self.stats.reservedBytes ||
        reserved > self.limits.maxCpuAllocationBytes - self.stats.metadataBytes -
                       self.stats.reservedBytes) {
        return Error(Core::RuntimeResultCode::CapacityExceeded, "Platform.Byte.Begin");
    }
    std::uint32_t index = 0;
    for (; index < self.limits.maxRequests; ++index) {
        if (self.jobs[index].state == Impl::State::Free && self.jobs[index].generation != 0) {
            break;
        }
    }
    if (index == self.limits.maxRequests) {
        return Error(Core::RuntimeResultCode::CapacityExceeded, "Platform.Byte.Begin");
    }
    auto& job = self.jobs[index];
    // Reserve the actual alignment-rounded allocation before allocating/queuing.
    self.stats.reservedBytes += reserved;
    try {
        job.buffer = std::make_unique<Impl::Block[]>(static_cast<std::size_t>(reserved / 64));
    } catch (const std::bad_alloc&) {
        self.stats.reservedBytes -= reserved;
        return Error(Core::RuntimeResultCode::CapacityExceeded, "Platform.Byte.Begin");
    }
    std::memcpy(job.path.data(), desc.relativePath, std::strlen(desc.relativePath) + 1);
    job.offset = desc.offset;
    job.count = desc.byteCount;
    job.session = desc.sessionGeneration;
    job.reserved = reserved;
    job.cancel.store(false, std::memory_order_release);
    job.result = Core::RuntimeResult::Success();
    job.state = Impl::State::Queued;
    ++self.stats.outstanding;
    self.stats.peakOutstanding = std::max(self.stats.peakOutstanding, self.stats.outstanding);
    self.stats.peakReservedBytes = std::max(self.stats.peakReservedBytes, self.stats.reservedBytes);
    output = MakeTicket(index + 1, job.generation);
    self.changed.notify_one();
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult PlatformByteReadWorker::Poll(PlatformByteReadTicket ticket,
                                                 PlatformByteReadCompletion& output) {
    auto& self = *impl_;
    if (!self.OnOwner()) {
        return Error(Core::RuntimeResultCode::ThreadViolation, "Platform.Byte.Poll");
    }
    if (!self.valid || !Owns(ticket)) {
        return Error(Core::RuntimeResultCode::InvalidArgument, "Platform.Byte.Poll");
    }
    std::lock_guard<std::mutex> lock(self.mutex);
    auto* job = self.Find(ticket);
    if (!job) {
        return Error(Core::RuntimeResultCode::InvalidArgument, "Platform.Byte.Poll");
    }
    PlatformByteReadCompletion result{};
    if (job->state == Impl::State::Ready) {
        result.state = PlatformByteReadState::Ready;
        result.bytes = {reinterpret_cast<const std::uint8_t*>(job->buffer.get()), job->count};
    } else if (job->state == Impl::State::Failed) {
        result.state = PlatformByteReadState::Failed;
        result.result = job->result;
    } else if (job->state == Impl::State::Cancelled) {
        result.state = PlatformByteReadState::Cancelled;
        result.result = job->result;
    }
    output = std::move(result);
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult PlatformByteReadWorker::Cancel(PlatformByteReadTicket ticket) {
    auto& self = *impl_;
    if (!self.OnOwner()) {
        return Error(Core::RuntimeResultCode::ThreadViolation, "Platform.Byte.Cancel");
    }
    if (!self.valid || !Owns(ticket)) {
        return Error(Core::RuntimeResultCode::InvalidArgument, "Platform.Byte.Cancel");
    }
    std::lock_guard<std::mutex> lock(self.mutex);
    auto* job = self.Find(ticket);
    if (!job) {
        return Error(Core::RuntimeResultCode::InvalidArgument, "Platform.Byte.Cancel");
    }
    job->cancel.store(true, std::memory_order_release);
    if (job->state != Impl::State::Reading) {
        job->state = Impl::State::Cancelled;
        job->result = Error(Core::RuntimeResultCode::Cancelled, "Platform.Byte.Cancel");
    }
    self.changed.notify_one();
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult PlatformByteReadWorker::Release(PlatformByteReadTicket ticket) {
    auto& self = *impl_;
    if (!self.OnOwner()) {
        return Error(Core::RuntimeResultCode::ThreadViolation, "Platform.Byte.Release");
    }
    if (!self.valid || !Owns(ticket)) {
        return Error(Core::RuntimeResultCode::InvalidArgument, "Platform.Byte.Release");
    }
    std::lock_guard<std::mutex> lock(self.mutex);
    auto* job = self.Find(ticket);
    if (!job) {
        return Error(Core::RuntimeResultCode::InvalidArgument, "Platform.Byte.Release");
    }
    if (job->state == Impl::State::Reading || job->state == Impl::State::Queued) {
        return Error(Core::RuntimeResultCode::InvalidTransition, "Platform.Byte.Release");
    }
    job->buffer.reset();
    self.stats.reservedBytes -= job->reserved;
    --self.stats.outstanding;
    job->reserved = 0;
    job->state = Impl::State::Free;
    job->generation = job->generation == UINT64_MAX ? 0 : job->generation + 1;
    return Core::RuntimeResult::Success();
}

PlatformByteSourceStats PlatformByteReadWorker::Stats() const {
    if (!impl_->OnOwner()) {
        return {};
    }
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->stats;
}

void PlatformByteReadWorker::StopAndJoin() { impl_->Stop(); }

Core::RuntimeResult PlatformByteReadWorker::Restart() {
    auto& self = *impl_;
    if (!self.OnOwner()) {
        return Error(Core::RuntimeResultCode::ThreadViolation, "Platform.Byte.Start");
    }
    std::lock_guard<std::mutex> shutdown(self.shutdownMutex);
    std::lock_guard<std::mutex> lock(self.mutex);
    if (!self.valid) {
        return Error(Core::RuntimeResultCode::InitializationFailed, "Platform.Byte.Start");
    }
    if (self.worker.joinable()) {
        return Core::RuntimeResult::Success();
    }
    if (self.stats.outstanding) {
        return Error(Core::RuntimeResultCode::InvalidTransition, "Platform.Byte.Start");
    }
    self.stopping = false;
    try {
        self.worker = std::thread([&self] { self.Run(); });
    } catch (const std::exception&) {
        self.stopping = true;
        return Error(Core::RuntimeResultCode::InitializationFailed, "Platform.Byte.Start");
    }
    return Core::RuntimeResult::Success();
}

} // namespace JetEngine::Platform
