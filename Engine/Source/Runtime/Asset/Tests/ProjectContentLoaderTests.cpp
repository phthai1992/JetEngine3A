#include "ProjectContent.h"
#include "CookedFixtureSource.h"
#include "TestFramework.h"
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>
namespace {
using namespace JetEngine;
void PutLe32(std::vector<std::uint8_t>& b, std::size_t at, std::uint32_t v) {
    for (unsigned i = 0; i < 4; ++i)
        b[at + i] = static_cast<std::uint8_t>(v >> (8 * i));
}
std::vector<std::uint8_t> MakeLevelEnvelope(Asset::CookedPayloadDesc& desc, std::uint32_t seed,
                                            const Asset::CookedPayloadDesc* dep) {
    const std::size_t depBytes = dep ? 48u : 0u;
    std::vector<std::uint8_t> b(165 + depBytes, 0);
    std::memcpy(b.data(), "JETCOOK2", 8);
    PutLe32(b, 8, 2);
    PutLe32(b, 12, 96);
    desc = {};
    desc.id.bytes[0] = static_cast<std::uint8_t>(1 + (seed & 0xFFu));
    desc.id.bytes[1] = static_cast<std::uint8_t>(1 + ((seed >> 8) & 0xFFu));
    desc.key.bytes[0] = static_cast<std::uint8_t>(0x80u | (seed & 0x7Fu));
    desc.key.bytes[1] = static_cast<std::uint8_t>(1 + ((seed >> 7) & 0xFFu));
    desc.kind = Asset::AssetKind::LevelDocument;
    desc.byteSize = b.size();
    std::memcpy(b.data() + 16, desc.id.bytes.data(), 16);
    std::memcpy(b.data() + 32, desc.key.bytes.data(), 32);
    PutLe32(b, 64, static_cast<std::uint32_t>(b.size()));
    PutLe32(b, 72, 96);
    PutLe32(b, 80, 2);
    PutLe32(b, 84, static_cast<std::uint32_t>(Asset::AssetKind::LevelDocument));
    PutLe32(b, 96, 0x4c415644u);
    PutLe32(b, 100, 1);
    PutLe32(b, 104, 160);
    PutLe32(b, 112, 5);
    PutLe32(b, 124, 1);
    PutLe32(b, 128, Asset::kChunkTagDeps);
    PutLe32(b, 132, dep ? 1u : 0u);
    PutLe32(b, 136, 165);
    PutLe32(b, 144, static_cast<std::uint32_t>(depBytes));
    PutLe32(b, 152, 48);
    b[160] = 6;
    if (dep) {
        std::memcpy(b.data() + 165, dep->id.bytes.data(), 16);
        std::memcpy(b.data() + 165 + 16, dep->key.bytes.data(), 32);
    }
    desc.digest = Asset::ComputeSha256({b.data(), b.size()});
    return b;
}
class MapByteSource final : public Asset::IAssetByteSource {
public:
    std::unordered_map<std::string, std::vector<std::uint8_t>> files;
    Asset::ByteView slice{};
    std::uint32_t ticketCounter = 0;
    Core::RuntimeResult BeginRead(const Asset::ByteReadDesc& desc,
                                  Asset::ByteReadTicket& out) override {
        auto it = files.find(desc.relativePath ? desc.relativePath : "");
        if (it == files.end() || desc.offset > it->second.size() ||
            desc.byteCount > it->second.size() - desc.offset) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::IoFailure, "Test.MapBytes",
                                                "Missing or out of range",
                                                Core::RuntimeResultSeverity::Recoverable);
        }
        slice = {it->second.data() + desc.offset, desc.byteCount};
        out = MakeTicket(1, ++ticketCounter);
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
JET_TEST(
    "Typed project loading preserves distinct fixture geometry and frees its CPU reservations") {
    Tests::CookedFixtureSource source;
    Asset::ProjectContentLoader loader(source, 1, {});
    Tests::FixtureProjectRecords sandbox("Sandbox"), other("FixtureAlt");
    {
        Asset::LoadedProjectContent content;
        JET_CHECK(loader.LoadProject(sandbox.descriptor, content));
        JET_CHECK(content.count == 3 && content.payloads.size() == 3);
        JET_CHECK(content.payloads[0].View().chunks[0].count == 3);
        JET_CHECK(loader.Stats().currentBytes > 0);
    }
    JET_CHECK(loader.Stats().currentBytes == 0);
    {
        Asset::LoadedProjectContent content;
        JET_CHECK(loader.LoadProject(other.descriptor, content));
        JET_CHECK(content.count == 3 && content.payloads.size() == 3);
        JET_CHECK(content.payloads[0].View().chunks[0].count == 4);
    }
    JET_CHECK(loader.Stats().currentBytes == 0);
}
JET_TEST("Typed project loading rolls back partial failure and preserves published content") {
    Tests::CookedFixtureSource source;
    Asset::ProjectContentLoader loader(source, 1, {});
    Tests::FixtureProjectRecords project("Sandbox");
    Asset::LoadedProjectContent content;
    JET_CHECK(loader.LoadProject(project.descriptor, content));
    const auto before = loader.Stats().currentBytes;
    const auto identity = content.payloads[0].View().descriptor.id;
    project.descriptor.files[2].payload.digest.bytes[0] ^= 1;
    JET_CHECK(!loader.LoadProject(project.descriptor, content));
    JET_CHECK(loader.Stats().currentBytes == before);
    JET_CHECK(content.payloads[0].View().descriptor.id == identity);
}
JET_TEST("Typed project loading rejects a material paired with another texture identity") {
    Tests::CookedFixtureSource source;
    Asset::ProjectContentLoader loader(source, 1, {});
    Tests::FixtureProjectRecords a("Sandbox"), b("FixtureAlt");
    a.descriptor.files[1] = b.descriptor.files[1];
    Asset::LoadedProjectContent content;
    JET_CHECK(loader.LoadProject(a.descriptor, content).Code() ==
              Core::RuntimeResultCode::DataInvalid);
    JET_CHECK(loader.Stats().currentBytes == 0);
}
JET_TEST(
    "Typed project loading supports dynamic catalogs above 64 files and validates dependencies in O(N log N)") {
    constexpr std::uint32_t kCount = 256;
    MapByteSource source;
    std::vector<std::string> paths;
    std::vector<Asset::CookedFileDesc> files;
    paths.reserve(kCount);
    files.reserve(kCount);
    for (std::uint32_t i = 0; i < kCount; ++i) {
        Asset::CookedPayloadDesc desc{};
        const Asset::CookedPayloadDesc* dep = (i > 0) ? &files[i - 1].payload : nullptr;
        auto bytes = MakeLevelEnvelope(desc, i + 1, dep);
        paths.push_back("Cooked/level_" + std::to_string(i) + ".jec");
        source.files[paths.back()] = std::move(bytes);
        files.push_back({paths.back().c_str(), desc});
    }
    Asset::ProjectContentDesc catalog{};
    JET_CHECK(Asset::SetProjectCatalog(files.data(), files.size(), nullptr, 0, catalog));
    Asset::ProjectContentLoader loader(source, 77, {});
    {
        Asset::LoadedProjectContent content;
        JET_CHECK(loader.LoadProject(catalog, content));
        JET_CHECK(content.count == kCount && content.payloads.size() == kCount);
        JET_CHECK(content.payloads[kCount - 1].View().descriptor.id ==
                  files[kCount - 1].payload.id);
    }
    JET_CHECK(loader.Stats().currentBytes == 0);
    // Drop the root dependency (index 0) and ensure O(N log N) lookup rejects the dangling edge.
    Asset::ProjectContentDesc brokenCatalog{};
    JET_CHECK(
        Asset::SetProjectCatalog(files.data() + 1, files.size() - 1, nullptr, 0, brokenCatalog));
    Asset::LoadedProjectContent rejected;
    JET_CHECK(loader.LoadProject(brokenCatalog, rejected).Code() ==
              Core::RuntimeResultCode::DataInvalid);
    JET_CHECK(rejected.count == 0 && rejected.payloads.empty());
    JET_CHECK(loader.Stats().currentBytes == 0);
}
}
