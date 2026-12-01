#include "AssetSessionService.h"
#include "CookedFixtureSource.h"
#include "TestFramework.h"
using namespace JetEngine;
namespace {
class LevelIo final : public Asset::IAssetByteSource {
public:
    Tests::CookedFixtureSource bytes;
    bool hold = true;
    unsigned cancels = 0, releases = 0;
    Core::RuntimeResult BeginRead(const Asset::ByteReadDesc& d,
                                  Asset::ByteReadTicket& out) override {
        return bytes.BeginRead(d, out);
    }
    Core::RuntimeResult Poll(Asset::ByteReadTicket t, Asset::ByteReadCompletion& out) override {
        if (hold) {
            out = {};
            return Core::RuntimeResult::Success();
        }
        return bytes.Poll(t, out);
    }
    Core::RuntimeResult Cancel(Asset::ByteReadTicket t) override {
        ++cancels;
        return bytes.Cancel(t);
    }
    Core::RuntimeResult Release(Asset::ByteReadTicket t) override {
        ++releases;
        return bytes.Release(t);
    }
};
}
JET_TEST(
    "Level A close cannot cancel shared B IO and final cancellation remains charged until acknowledgement") {
    LevelIo io;
    Tests::FixtureProjectRecords catalog("Sandbox");
    Asset::AssetSessionService assets(&io, 21000, &catalog.descriptor);
    JET_CHECK(assets.Initialize());
    Asset::AssetScope a, b;
    JET_CHECK(assets.OpenScope(a) && assets.OpenScope(b));
    auto aa = assets.Access(a), bb = assets.Access(b);
    Asset::AssetDemand x, y;
    JET_CHECK(aa.Request(catalog.descriptor.files[0].payload.id, x));
    JET_CHECK(bb.Request(catalog.descriptor.files[0].payload.id, y));
    JET_CHECK(assets.Pump());
    auto charge = assets.Stats().allocatedBytes;
    JET_CHECK(assets.CloseScope(a));
    JET_CHECK(io.cancels == 0 && assets.Stats().demands == 1 &&
              assets.Stats().allocatedBytes == charge);
    Asset::AssetRequestStatus status;
    JET_CHECK(!aa.Poll(x, status));
    JET_CHECK(bb.Poll(y, status) && status.state == Asset::AssetRequestState::Pending);
    JET_CHECK(assets.CloseScope(b));
    JET_CHECK(io.cancels == 1 && io.releases == 0 && assets.Stats().pending == 1 &&
              assets.Stats().allocatedBytes == charge);
    io.hold = false;
    JET_CHECK(assets.Pump());
    JET_CHECK(io.releases == 1 && assets.Stats().pending == 0 &&
              assets.Stats().allocatedBytes == assets.Stats().metadataBytes);
    JET_CHECK(assets.Shutdown());
}
JET_TEST(
    "Captured shared Level preparation publishes to B after A closes and never to an expired demand") {
    Tests::CookedFixtureSource io;
    Tests::FixtureProjectRecords catalog("Sandbox");
    Asset::AssetSessionService assets(&io, 21001, &catalog.descriptor);
    JET_CHECK(assets.Initialize());
    Asset::AssetScope a, b;
    JET_CHECK(assets.OpenScope(a) && assets.OpenScope(b));
    Asset::AssetDemand x, y;
    JET_CHECK(assets.Access(a).Request(catalog.descriptor.files[0].payload.id, x) &&
              assets.Access(b).Request(catalog.descriptor.files[0].payload.id, y));
    JET_CHECK(assets.Pump(true));
    Asset::AssetSessionService::PreparationWork capture;
    JET_CHECK(assets.CapturePreparation(capture));
    auto charge = assets.Stats().allocatedBytes;
    JET_CHECK(assets.CloseScope(a));
    JET_CHECK(assets.Stats().allocatedBytes == charge);
    Asset::AssetSessionService::Prepare(capture);
    JET_CHECK(assets.ApplyPreparation(capture));
    Asset::AssetRequestStatus status;
    JET_CHECK(assets.Access(b).Poll(y, status) && status.state == Asset::AssetRequestState::Ready);
    JET_CHECK(!assets.Access(a).Poll(x, status));
    JET_CHECK(assets.CloseScope(b) && assets.Shutdown());
}
JET_TEST(
    "US3 Preload without objects, deferred corrupt material rejection before upload, and post-eviction reload share exact charges") {
    Tests::CookedFixtureSource io;
    Tests::FixtureProjectRecords catalog("Sandbox");
    std::vector<Asset::CookedFileDesc> brokenFiles(catalog.descriptor.Files().begin(),
                                                   catalog.descriptor.Files().end());
    std::vector<Asset::CookedShaderVariant> brokenShaders(catalog.descriptor.Shaders().begin(),
                                                          catalog.descriptor.Shaders().end());
    std::size_t corruptMatIdx = brokenFiles.size();
    for (std::size_t i = 0; i < brokenFiles.size(); ++i)
        if (brokenFiles[i].payload.kind == Asset::AssetKind::Material) {
            corruptMatIdx = i;
            break;
        }
    JET_CHECK(corruptMatIdx < brokenFiles.size() && !brokenFiles.empty());
    brokenFiles[corruptMatIdx].payload.digest.bytes[0] ^= 0xFFu;
    Asset::ProjectContentDesc brokenDesc{};
    JET_CHECK(Asset::SetProjectCatalog(brokenFiles.data(), brokenFiles.size(), brokenShaders.data(),
                                       brokenShaders.size(), brokenDesc));
    Asset::AssetSessionService assets(&io, 21002, &brokenDesc);
    JET_CHECK(assets.Initialize());
    Asset::AssetScope preloadScope, ownerScope;
    JET_CHECK(assets.OpenScope(preloadScope) && assets.OpenScope(ownerScope));
    Asset::AssetDemand aliveMesh{}, badMat{};
    JET_CHECK(assets.Access(ownerScope).Request(brokenFiles[0].payload.id, aliveMesh));
    while (true) {
        Asset::AssetRequestStatus s;
        JET_CHECK(assets.Pump() && assets.Access(ownerScope).Poll(aliveMesh, s));
        if (s.state == Asset::AssetRequestState::Ready)
            break;
    }
    const auto baselineBytes = assets.Stats().allocatedBytes;
    JET_CHECK(assets.Access(preloadScope).Request(brokenFiles[corruptMatIdx].payload.id, badMat));
    JET_CHECK(assets.Pump(true));
    Asset::AssetSessionService::PreparationWork work;
    JET_CHECK(assets.CapturePreparation(work));
    Asset::AssetSessionService::Prepare(work);
    JET_CHECK(assets.ApplyPreparation(work));
    Asset::AssetRequestStatus badStatus;
    JET_CHECK(assets.Access(preloadScope).Poll(badMat, badStatus));
    JET_CHECK(badStatus.state == Asset::AssetRequestState::Failed &&
              badStatus.result.Code() == Core::RuntimeResultCode::DataInvalid &&
              !badStatus.payload);
    JET_CHECK(assets.Access(preloadScope).Release(badMat));
    JET_CHECK(assets.TrimCache());
    JET_CHECK(assets.Stats().allocatedBytes == baselineBytes);
    JET_CHECK(assets.CloseScope(preloadScope) && assets.CloseScope(ownerScope));
    JET_CHECK(assets.TrimCache());
    JET_CHECK(assets.Stats().allocatedBytes == assets.Stats().metadataBytes);
    Asset::AssetScope laterScope;
    JET_CHECK(assets.OpenScope(laterScope));
    Asset::AssetDemand afterEvict{};
    JET_CHECK(assets.Access(laterScope).Request(brokenFiles[0].payload.id, afterEvict));
    for (int i = 0; i < 32; ++i) {
        Asset::AssetRequestStatus s;
        JET_CHECK(assets.Pump() && assets.Access(laterScope).Poll(afterEvict, s));
        if (s.state == Asset::AssetRequestState::Ready)
            break;
    }
    Asset::AssetRequestStatus reloaded;
    JET_CHECK(assets.Access(laterScope).Poll(afterEvict, reloaded) &&
              reloaded.state == Asset::AssetRequestState::Ready && reloaded.payload);
    JET_CHECK(assets.CloseScope(laterScope) && assets.Shutdown());
}
