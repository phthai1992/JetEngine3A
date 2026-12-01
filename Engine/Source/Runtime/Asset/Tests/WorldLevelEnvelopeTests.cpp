#include "ProjectContent.h"
#include "AssetSessionService.h"
#include "TestFramework.h"
#include <vector>
#include <cstring>
#include <algorithm>
using namespace JetEngine;
namespace {
void Put32(std::vector<std::uint8_t>& b, unsigned at, std::uint32_t v) {
    for (unsigned i = 0; i < 4; ++i)
        b[at + i] = static_cast<std::uint8_t>(v >> (8 * i));
}
std::vector<std::uint8_t> Envelope(Asset::CookedPayloadDesc& d) {
    std::vector<std::uint8_t> b(165);
    std::memcpy(b.data(), "JETCOOK2", 8);
    Put32(b, 8, 2);
    Put32(b, 12, 96);
    d.id.bytes[0] = 1;
    d.key.bytes[0] = 2;
    d.kind = Asset::AssetKind::WorldDocument;
    d.byteSize = b.size();
    b[16] = 1;
    b[32] = 2;
    Put32(b, 64, 165);
    Put32(b, 72, 96);
    Put32(b, 80, 2);
    Put32(b, 84, 4);
    Put32(b, 96, 0x4c415644);
    Put32(b, 100, 1);
    Put32(b, 104, 160);
    Put32(b, 112, 5);
    Put32(b, 124, 1);
    Put32(b, 128, 0x53504544);
    Put32(b, 136, 165);
    Put32(b, 152, 48);
    b[160] = 6;
    d.digest = Asset::ComputeSha256({b.data(), b.size()});
    return b;
}
namespace {
class DefinitionBytes final : public Asset::IAssetByteSource {
public:
    std::vector<std::uint8_t> bytes;
    Asset::ByteView slice{};
    unsigned reads = 0;
    Core::RuntimeResult BeginRead(const Asset::ByteReadDesc& d,
                                  Asset::ByteReadTicket& out) override {
        ++reads;
        if (d.offset > bytes.size() || d.byteCount > bytes.size() - d.offset)
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::IoFailure, "Test.Bytes",
                                                "Bounds", Core::RuntimeResultSeverity::Recoverable);
        slice = {bytes.data() + d.offset, d.byteCount};
        out = MakeTicket(1, reads);
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult Poll(Asset::ByteReadTicket, Asset::ByteReadCompletion& out) override {
        out.state = Asset::ByteReadState::Ready;
        out.bytes = slice;
        out.result = Core::RuntimeResult::Success();
        return out.result;
    }
    Core::RuntimeResult Cancel(Asset::ByteReadTicket) override {
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult Release(Asset::ByteReadTicket) override {
        return Core::RuntimeResult::Success();
    }
};
}
JET_TEST(
    "Generic Level catalog edges validate ID key and kind without demanding referenced Level bytes") {
    for (unsigned mode = 0; mode < 4; ++mode) {
        DefinitionBytes io;
        Asset::CookedPayloadDesc root;
        io.bytes = Envelope(root);
        auto& b = io.bytes;
        b.resize(213);
        Put32(b, 64, 213);
        Put32(b, 84, 5);
        Put32(b, 132, 1);
        Put32(b, 144, 48);
        b[165] = 3;
        b[181] = 4;
        root.kind = Asset::AssetKind::LevelDocument;
        root.byteSize = b.size();
        root.digest = Asset::ComputeSha256({b.data(), b.size()});
        std::array<Asset::CookedFileDesc, 2> files{};
        files[0].path = "Cooked/root.jec";
        files[0].payload = root;
        files[1].path = "Cooked/child.jec";
        files[1].payload = root;
        files[1].payload.id.bytes[0] = 3;
        files[1].payload.key.bytes[0] = 4;
        if (mode == 1)
            files[1].payload.id.bytes[0] = 9;
        if (mode == 2)
            files[1].payload.key.bytes[0] = 9;
        if (mode == 3)
            files[1].payload.kind = Asset::AssetKind::WorldDocument;
        Asset::ProjectContentDesc catalog;
        JET_CHECK(Asset::SetProjectCatalog(files.data(), files.size(), nullptr, 0, catalog));
        Asset::AssetSessionService assets(&io, 23000 + mode, &catalog);
        JET_CHECK(assets.Initialize());
        Asset::AssetScope scope;
        JET_CHECK(assets.OpenScope(scope));
        auto access = assets.Access(scope);
        Asset::AssetDemand demand;
        JET_CHECK(access.Request(root.id, demand));
        Asset::AssetRequestStatus status;
        for (unsigned i = 0; i < 8; ++i) {
            JET_CHECK(assets.Pump());
            JET_CHECK(access.Poll(demand, status));
            if (status.state != Asset::AssetRequestState::Pending)
                break;
        }
        JET_CHECK(status.state ==
                  (mode == 0 ? Asset::AssetRequestState::Ready : Asset::AssetRequestState::Failed));
        JET_CHECK(io.reads == 1 && assets.Stats().demands == 1);
        JET_CHECK(assets.CloseScope(scope) && assets.Shutdown());
    }
}
}
JET_TEST(
    "Counted catalogs validate bounds before borrowing and preserve legacy three file meaning") {
    Asset::ProjectContentDesc out;
    auto old = out.files.data();
    JET_CHECK(out.Files().size() == 3 && out.Files().data == old);
    JET_CHECK(Asset::kMaxProjectCatalogAssets == 16384);
    std::vector<Asset::CookedFileDesc> files(Asset::kMaxProjectCatalogAssets + 1);
    JET_CHECK(Asset::SetProjectCatalog(files.data(), 65, nullptr, 0, out));
    JET_CHECK(out.Files().size() == 65 && out.ValidCatalog());
    JET_CHECK(
        Asset::SetProjectCatalog(files.data(), Asset::kMaxProjectCatalogAssets, nullptr, 0, out));
    JET_CHECK(out.Files().size() == Asset::kMaxProjectCatalogAssets && out.ValidCatalog());
    JET_CHECK(!Asset::SetProjectCatalog(files.data(), Asset::kMaxProjectCatalogAssets + 1, nullptr,
                                        0, out));
    JET_CHECK(out.Files().size() == Asset::kMaxProjectCatalogAssets);
    JET_CHECK(!Asset::SetProjectCatalog(files.data(), Asset::kMaxProjectCatalogAssets + 1, nullptr,
                                        0, nullptr, 0, out));
    JET_CHECK(out.Files().size() == Asset::kMaxProjectCatalogAssets);
    JET_CHECK(!Asset::SetProjectCatalog(nullptr, 1, nullptr, 0, out));
    Asset::ProjectContentDesc direct;
    direct.counted = true;
    direct.countedFiles = {files.data(), Asset::kMaxProjectCatalogAssets + 1};
    JET_CHECK(!direct.ValidCatalog());
}
JET_TEST(
    "JETCOOK2 exact envelope and canonical scalar bounds reject corruption without output mutation") {
    Asset::CookedPayloadDesc d;
    auto b = Envelope(d);
    Asset::CookedPayloadView view;
    JET_CHECK(Asset::ValidateCookedPayload({b.data(), b.size()}, d, {}, view));
    JET_CHECK(view.chunkCount == 2);
    view.chunkCount = 77;
    b[160] = 99;
    d.digest = Asset::ComputeSha256({b.data(), b.size()});
    JET_CHECK(!Asset::ValidateCookedPayload({b.data(), b.size()}, d, {}, view));
    JET_CHECK(view.chunkCount == 77);
    b = Envelope(d);
    Put32(b, 136, 164);
    d.digest = Asset::ComputeSha256({b.data(), b.size()});
    JET_CHECK(!Asset::ValidateCookedPayload({b.data(), b.size()}, d, {}, view));
    b = Envelope(d);
    b[7] = '1';
    d.digest = Asset::ComputeSha256({b.data(), b.size()});
    JET_CHECK(!Asset::ValidateCookedPayload({b.data(), b.size()}, d, {}, view));
}

JET_TEST("JETCOOK2 dependencies are exact bounded ordered nonzero records") {
    Asset::CookedPayloadDesc d;
    auto b = Envelope(d);
    b.resize(213);
    Put32(b, 64, 213);
    Put32(b, 132, 1);
    Put32(b, 144, 48);
    b[165] = 3;
    b[181] = 4;
    d.byteSize = b.size();
    d.digest = Asset::ComputeSha256({b.data(), b.size()});
    Asset::CookedPayloadView view;
    JET_CHECK(Asset::ValidateCookedPayload({b.data(), b.size()}, d, {}, view));
    auto original = b;
    b.resize(261);
    std::copy_n(original.data() + 165, 48, b.data() + 213);
    Put32(b, 64, 261);
    Put32(b, 132, 2);
    Put32(b, 144, 96);
    d.byteSize = b.size();
    d.digest = Asset::ComputeSha256({b.data(), b.size()});
    view.chunkCount = 77;
    JET_CHECK(!Asset::ValidateCookedPayload({b.data(), b.size()}, d, {}, view));
    JET_CHECK(view.chunkCount == 77);
    b = original;
    b[181] = 0;
    d.byteSize = b.size();
    d.digest = Asset::ComputeSha256({b.data(), b.size()});
    JET_CHECK(!Asset::ValidateCookedPayload({b.data(), b.size()}, d, {}, view));
}

JET_TEST(
    "JETCOOK2 nested DVAL golden bytes reject truncation unknown tags and duplicate nested keys generically") {
    const char* hex =
        "06020000000a000000636f6d706f6e656e747305010000000602000000030000006b6579040600000063616d657261050000007363656e650601000000090000007472616e73666f726d06010000000b0000007472616e736c6174696f6e050300000003000000a09999b93f0300000000000000000300000000000000000700000076657273696f6e020300000000000000";
    std::vector<std::uint8_t> body;
    auto digit = [](char c) {
        return c >= 'a' ? c - 'a' + 10 : c - '0';
    };
    for (unsigned i = 0; hex[i]; i += 2)
        body.push_back(static_cast<std::uint8_t>((digit(hex[i]) << 4) | digit(hex[i + 1])));
    JET_CHECK(Asset::ToString(Asset::ComputeSha256({body.data(), body.size()})) ==
              "8140e694eb6919e933334e842e293770decb99304163a121dbe087be861c19c1");
    auto validate = [&](const std::vector<std::uint8_t>& nested) {
        Asset::CookedPayloadDesc d;
        auto bytes = Envelope(d);
        bytes.resize(160);
        bytes.insert(bytes.end(), nested.begin(), nested.end());
        Put32(bytes, 64, static_cast<std::uint32_t>(bytes.size()));
        Put32(bytes, 112, static_cast<std::uint32_t>(nested.size()));
        Put32(bytes, 136, static_cast<std::uint32_t>(bytes.size()));
        d.byteSize = bytes.size();
        d.digest = Asset::ComputeSha256({bytes.data(), bytes.size()});
        Asset::CookedPayloadView out;
        out.chunkCount = 77;
        auto r = Asset::ValidateCookedPayload({bytes.data(), bytes.size()}, d, {}, out);
        if (!r)
            JET_CHECK(out.chunkCount == 77);
        return bool(r);
    };
    JET_CHECK(validate(body));
    auto bad = body;
    bad.pop_back();
    JET_CHECK(!validate(bad));
    bad = body;
    bad[23] = 99;
    JET_CHECK(!validate(bad));
    // Arbitrary nested tables: envelope validation knows no gameplay semantics.
    std::vector<std::uint8_t> duplicate = {5, 1, 0,   0, 0, 6, 2, 0, 0, 0,   1, 0,
                                           0, 0, 'a', 1, 0, 1, 0, 0, 0, 'a', 1, 0};
    JET_CHECK(!validate(duplicate));
}
