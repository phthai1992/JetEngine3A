#include "GpuContentStore.h"

#include "GpuEnvironmentPool.h"
#include "GpuMeshPool.h"
#include "GpuResidencyLedger.h"
#include "GpuTextureMaterialPool.h"
#include "IGpuResourcePool.h"

#include <array>
#include <exception>
#include <thread>

namespace JetEngine::RenderCore {

struct GpuContentStore::Impl final {
    Private::GpuStoreContext ctx;
    Private::GpuResidencyLedger ledger;
    Private::GpuTextureMaterialPool texMatPool;
    Private::GpuMeshPool meshPool;
    Private::GpuEnvironmentPool envPool;
    std::array<Private::IGpuResourcePool*, 3> pools;

    Impl(RenderBackend::IRenderResourceService& r, RenderBackend::IRenderUploadService& u,
         const RenderBackend::IRenderDiagnostics* d) noexcept
        : ctx(r, u, d), ledger(ctx), texMatPool(ctx, ledger), meshPool(ctx, ledger, texMatPool),
          envPool(ctx, ledger), pools{&texMatPool, &meshPool, &envPool} {
    }
};

GpuContentStore::GpuContentStore(RenderBackend::IRenderResourceService& resources,
                                 RenderBackend::IRenderUploadService& uploads,
                                 const RenderBackend::IRenderDiagnostics* diagnostics)
    : impl_(std::make_unique<Impl>(resources, uploads, diagnostics)) {
    static_assert(sizeof(Impl) < 1024 * 1024,
                  "Residency service fits the existing metadata reservation.");
    impl_->ctx.ownerStore = this;
    impl_->ctx.collectFn = +[](void* p) noexcept { static_cast<GpuContentStore*>(p)->Collect(); };
    impl_->ctx.trimFn = +[](void* p) noexcept { static_cast<GpuContentStore*>(p)->Trim(); };
    impl_->ledger.BindOwner(
        this, +[](void* p) noexcept { static_cast<GpuContentStore*>(p)->Collect(); });
}

GpuContentStore::GpuContentStore(RenderBackend::IRenderResourceService& r,
                                 RenderBackend::IRenderUploadService& u,
                                 const RenderBackend::IRenderDiagnostics* d, std::size_t&)
    : GpuContentStore(r, u, d) {
}

GpuContentStore::~GpuContentStore() {
    Close();
    if (HasPins() || Stats().tuples || Stats().environments)
        std::terminate();
}

Core::RuntimeResult GpuContentStore::InitializeLifetime(Asset::AssetSessionService& assets) {
    auto& ctx = impl_->ctx;
    if (ctx.assets)
        return Private::Fail(Core::RuntimeResultCode::InvalidTransition);
    auto r = assets.OpenScope(ctx.uploadScope);
    if (r) {
        ctx.assets = &assets;
        ctx.closing = false;
    }
    return r;
}

std::uint64_t GpuContentStore::DeviceEpoch() const noexcept {
    return impl_->ctx.epoch;
}

std::size_t GpuContentStore::MetadataBytes() const noexcept {
    return sizeof(Impl);
}

bool GpuContentStore::HasPins() const noexcept {
    return impl_->ledger.HasPins();
}

bool GpuContentStore::IsClosed() const noexcept {
    return !impl_->ctx.assets;
}

GpuContentStats GpuContentStore::Stats() const noexcept {
    GpuContentStats out{};
    const auto completed = impl_->ctx.CompletedSerial();
    impl_->meshPool.FillStats(out, completed);
    out.materials = impl_->texMatPool.ActiveMaterialCount();
    out.textures = impl_->texMatPool.ActiveTextureCount();
    impl_->envPool.FillStats(out, completed);
    return out;
}

Core::RuntimeResult GpuContentStore::ObserveRetention(GpuRetentionObservation& out) const {
    const auto& ctx = impl_->ctx;
    if (ctx.owner != std::this_thread::get_id())
        return Private::Fail(Core::RuntimeResultCode::ThreadViolation);
    GpuRetentionObservation obs{};
    obs.deviceEpoch = ctx.resources.DeviceEpoch();
    obs.stats = Stats();
    RenderBackend::RenderResourceStats gpu{};
    std::uint64_t completed = ctx.uploads.CompletedSubmissionSerial();
    if (ctx.diagnostics && ctx.diagnostics->QueryResourceStats(gpu)) {
        obs.submittedWatermark = gpu.submittedSerial;
        obs.completedWatermark = gpu.completedSerial;
        obs.gpuAllocatedBytes = gpu.allocatedBytes;
        obs.gpuRetiringBytes = gpu.retiringBytes;
        completed = gpu.completedSerial;
    } else {
        obs.completedWatermark = completed;
    }
    impl_->meshPool.FillRetentionEntries(obs, completed);
    out = obs;
    return Core::RuntimeResult::Success();
}

void GpuContentStore::Collect() noexcept {
    auto& ctx = impl_->ctx;
    if (ctx.owner != std::this_thread::get_id() || ctx.collecting)
        return;
    ctx.collecting = true;
    const auto completed = ctx.CompletedSerial();
    for (auto* pool : impl_->pools)
        pool->RetireCompleted(completed);
    if (ctx.closing && !HasPins() && !impl_->meshPool.ActiveTupleCount() &&
        !impl_->envPool.ActiveEnvironmentCount() && ctx.assets) {
        (void)ctx.assets->CloseScope(ctx.uploadScope);
        ctx.uploadScope = {};
        ctx.assets = nullptr;
    }
    ctx.collecting = false;
}

void GpuContentStore::Trim() noexcept {
    if (impl_->ctx.owner != std::this_thread::get_id())
        return;
    Collect();
    for (auto* pool : impl_->pools)
        pool->Trim();
    Collect();
}

void GpuContentStore::Reconcile(const RenderContent* contents, const Asset::AssetScope* scopes,
                                std::size_t count) noexcept {
    impl_->meshPool.Reconcile(contents, scopes, count);
}

void GpuContentStore::DropScope(Asset::AssetScope scope) noexcept {
    if (impl_->ctx.owner != std::this_thread::get_id())
        return;
    for (auto* pool : impl_->pools)
        pool->DropScope(scope);
    Trim();
}

void GpuContentStore::Close() noexcept {
    impl_->ctx.closing = true;
    for (auto* pool : impl_->pools)
        pool->Close();
    Collect();
}

Core::RuntimeResult GpuContentStore::Ensure(RenderContent content, Asset::AssetAccess access,
                                            GpuContentView& out) {
    return impl_->meshPool.Ensure(content, access, out);
}

Core::RuntimeResult GpuContentStore::EnsureInternal(RenderContent content,
                                                    Asset::AssetAccess access,
                                                    GpuContentView& out) {
    return impl_->meshPool.EnsureInternal(content, access, out);
}

Core::RuntimeResult GpuContentStore::Observe(RenderContent c,
                                             RenderResidencyObservation& out) const {
    return impl_->meshPool.Observe(c, out);
}

Core::RuntimeResult GpuContentStore::Observe(RenderContent c, Asset::AssetScope scope,
                                             RenderResidencyObservation& out) const {
    return impl_->meshPool.Observe(c, scope, out);
}

Core::RuntimeResult GpuContentStore::Pin(const RenderContent* contents,
                                         const Asset::AssetScope* scopes, std::size_t count,
                                         Asset::AssetScope packetScope, ContentPin& out) {
    return impl_->meshPool.Pin(contents, scopes, count, packetScope, out);
}

Core::RuntimeResult GpuContentStore::EnsurePinned(RenderContent c, const ContentPin& pin,
                                                  GpuContentView& out) {
    return impl_->meshPool.EnsurePinned(c, pin, out);
}

Core::RuntimeResult GpuContentStore::Submitted(const ContentPin& pin, std::uint64_t serial) {
    return impl_->ledger.Submitted(pin, serial);
}

Core::RuntimeResult GpuContentStore::Retain(const ContentPin& pin, ContentPin& out) {
    return impl_->ledger.Retain(pin, out);
}

Core::RuntimeResult GpuContentStore::EnsureEnvironment(Asset::AssetId environmentId,
                                                       Asset::AssetAccess access,
                                                       GpuEnvironmentView& out) {
    return impl_->envPool.EnsureEnvironment(environmentId, access, out);
}

Core::RuntimeResult GpuContentStore::ResolveEnvironment(Asset::AssetId environmentId,
                                                        GpuEnvironmentView& out) const {
    return impl_->envPool.ResolveEnvironment(environmentId, out);
}

Core::RuntimeResult GpuContentStore::PinEnvironment(Asset::AssetId environmentId,
                                                    Asset::AssetScope scope, ContentPin& outPin) {
    return impl_->envPool.PinEnvironment(environmentId, scope, outPin);
}

Core::RuntimeResult GpuContentStore::ReserveSelection(const GpuSelectionSpec& spec,
                                                      Asset::AssetAccess access,
                                                      RenderSelectionId& outSelection,
                                                      GpuSelectionTicket& outTicket) {
    return impl_->meshPool.ReserveSelection(spec, access, outSelection, outTicket);
}

Core::RuntimeResult GpuContentStore::CommitSelection(GpuSelectionTicket ticket) {
    return impl_->meshPool.CommitSelection(ticket);
}

Core::RuntimeResult GpuContentStore::CancelSelection(GpuSelectionTicket ticket) noexcept {
    return impl_->meshPool.CancelSelection(ticket);
}

Core::RuntimeResult GpuContentStore::ReleaseSelection(RenderSelectionId id,
                                                      Asset::AssetScope scope) noexcept {
    return impl_->meshPool.ReleaseSelection(id, scope);
}

Core::RuntimeResult GpuContentStore::ReacquireSelection(RenderSelectionId id,
                                                        Asset::AssetAccess access,
                                                        GpuSelectionTicket& outTicket) {
    return impl_->meshPool.ReacquireSelection(id, access, outTicket);
}

Core::RuntimeResult GpuContentStore::DescribeSelection(RenderSelectionId id,
                                                       GpuSelectionInfo& out) const {
    return impl_->meshPool.DescribeSelection(id, out);
}

Core::RuntimeResult GpuContentStore::DescribeSelection(RenderSelectionId id,
                                                       Asset::AssetScope scope,
                                                       GpuSelectionInfo& out) const {
    return impl_->meshPool.DescribeSelection(id, scope, out);
}

GpuContentStorePool::GpuContentStorePool(RenderBackend::IRenderResourceService& r,
                                         RenderBackend::IRenderUploadService& u,
                                         Asset::AssetSessionService& a,
                                         const RenderBackend::IRenderDiagnostics* d)
    : resources_(r), uploads_(u), assets_(a), diagnostics_(d) {
}

GpuContentStorePool::~GpuContentStorePool() {
    if (!Shutdown())
        std::terminate();
}

Core::RuntimeResult GpuContentStorePool::Select(Asset::AssetScope scope, GpuContentStore*& out) {
    if (!assets_.Access(scope).IsOpen())
        return Private::Fail(Core::RuntimeResultCode::Cancelled);
    if (!store_) {
        try {
            store_ = std::make_unique<GpuContentStore>(resources_, uploads_, diagnostics_);
        } catch (...) {
            return Private::Fail(Core::RuntimeResultCode::CapacityExceeded);
        }
    }
    if (store_->IsClosed()) {
        auto r = store_->InitializeLifetime(assets_);
        if (!r)
            return r;
    }
    scope_ = scope;
    store_->Collect();
    out = store_.get();
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult GpuContentStorePool::PinCurrent(ContentPin& out) {
    return store_ ? store_->Pin(nullptr, nullptr, 0, scope_, out)
                  : Private::Fail(Core::RuntimeResultCode::InvalidTransition);
}

GpuContentStore* GpuContentStorePool::Resolve(const ContentPin& pin) const noexcept {
    return store_ && pin && pin.operator->() == store_.get() ? store_.get() : nullptr;
}

void GpuContentStorePool::DropScope(Asset::AssetScope scope) noexcept {
    if (store_) {
        store_->DropScope(scope);
        const auto st = store_->Stats();
        if (!st.tuples && !st.environments)
            store_->Close();
    }
    if (Private::SameScope(scope, scope_))
        scope_ = {};
}

bool GpuContentStorePool::Shutdown() noexcept {
    if (!store_)
        return true;
    store_->Close();
    const auto st = store_->Stats();
    return !store_->HasPins() && !st.tuples && !st.environments;
}

std::size_t GpuContentStorePool::MetadataBytes() const noexcept {
    return sizeof(*this) + (store_ ? store_->MetadataBytes() : 0);
}

} // namespace JetEngine::RenderCore
