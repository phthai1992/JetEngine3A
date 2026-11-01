#pragma once
#include "IAssetByteSource.h"
#include <atomic>
#include <memory>

namespace JetEngine::Launcher::Private {
struct CookedByteSourceLimits final {
    std::uint32_t maxRequests=128,maxChunkBytes=1024*1024;
    std::uint64_t maxReservedChunkBytes=8ULL*1024*1024,maxCpuAllocationBytes=256ULL*1024*1024;
};
struct CookedByteSourceStats final {
    std::uint32_t outstanding=0,peakOutstanding=0;
    std::uint64_t reservedBytes=0,peakReservedBytes=0,metadataBytes=0;
};
// An exact request-local range reader, private to this host. Production uses
// public IFileSystem; owning tests inject a source-independent delayed reader.
using CookedRangeReader=Core::RuntimeResult(*)(void*,const char*,std::uint64_t,std::uint8_t*,std::size_t,const std::atomic_bool&);
class CookedByteReadWorker final : public Asset::IAssetByteSource {
public:
    CookedByteReadWorker(CookedByteSourceLimits limits,CookedRangeReader reader,void* context=nullptr);
    ~CookedByteReadWorker();
    Core::RuntimeResult BeginRead(const Asset::ByteReadDesc&,Asset::ByteReadTicket&) override;
    Core::RuntimeResult Poll(Asset::ByteReadTicket,Asset::ByteReadCompletion&) override;
    Core::RuntimeResult Cancel(Asset::ByteReadTicket) override;
    Core::RuntimeResult Release(Asset::ByteReadTicket) override;
    [[nodiscard]] CookedByteSourceStats Stats() const;
    void StopAndJoin();
    [[nodiscard]] Core::RuntimeResult Restart();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace JetEngine::Launcher::Private
