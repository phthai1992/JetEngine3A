#pragma once
#include "ProjectContent.h"
#include <cstdlib>
#include <algorithm>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
namespace JetEngine::Tests {
// Test-only immediate source, separate from the production host worker.
class CookedFixtureSource final : public Asset::IAssetByteSource {
public:
    Core::RuntimeResult BeginRead(const Asset::ByteReadDesc& desc,
                                  Asset::ByteReadTicket& output) override {
        if (live_) {
            return Fail(Core::RuntimeResultCode::CapacityExceeded);
        }
        const char* value = std::getenv("JETENGINE_COOKED_FIXTURES");
        const std::string root = value ? value : "DerivedData/CookedFixtures";
        std::string path = desc.relativePath ? desc.relativePath : "";
        if (path.compare(0, 7, "Cooked/") == 0) {
            path.erase(0, 7);
        }
        std::ifstream file(root + "/" + path, std::ios::binary);
        if (!file) {
            return Fail(Core::RuntimeResultCode::NotFound);
        }
        file.seekg(static_cast<std::streamoff>(desc.offset));
        bytes_.resize(desc.byteCount);
        file.read(reinterpret_cast<char*>(bytes_.data()), desc.byteCount);
        if (static_cast<std::size_t>(file.gcount()) != desc.byteCount) {
            bytes_.clear();
            return Fail(Core::RuntimeResultCode::IoFailure);
        }
        live_ = true;
        cancelled_ = false;
        output = MakeTicket(1, generation_);
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult Poll(Asset::ByteReadTicket ticket,
                             Asset::ByteReadCompletion& output) override {
        if (!Valid(ticket)) {
            return Fail(Core::RuntimeResultCode::InvalidArgument);
        }
        output.state = cancelled_ ? Asset::ByteReadState::Cancelled : Asset::ByteReadState::Ready;
        output.result =
            cancelled_ ? Fail(Core::RuntimeResultCode::Cancelled) : Core::RuntimeResult::Success();
        output.bytes =
            cancelled_ ? Asset::ByteView{} : Asset::ByteView{bytes_.data(), bytes_.size()};
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult Cancel(Asset::ByteReadTicket ticket) override {
        if (!Valid(ticket)) {
            return Fail(Core::RuntimeResultCode::InvalidArgument);
        }
        cancelled_ = true;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult Release(Asset::ByteReadTicket ticket) override {
        if (!Valid(ticket)) {
            return Fail(Core::RuntimeResultCode::InvalidArgument);
        }
        live_ = false;
        bytes_.clear();
        ++generation_;
        return Core::RuntimeResult::Success();
    }

private:
    bool Valid(Asset::ByteReadTicket ticket) const {
        return live_ && Owns(ticket) && ticket.Value() == 1 && ticket.Generation() == generation_;
    }
    static Core::RuntimeResult Fail(Core::RuntimeResultCode code) {
        return Core::RuntimeResult::Failure(code, "Fixture.Read", "Rejected.",
                                            Core::RuntimeResultSeverity::Recoverable);
    }
    std::uint64_t generation_ = 1;
    bool live_ = false, cancelled_ = false;
    std::vector<std::uint8_t> bytes_;
};
struct FixtureProjectRecords {
    std::array<std::string, 3> paths;
    Asset::ProjectContentDesc descriptor;
    explicit FixtureProjectRecords(const char* project) {
        const char* value = std::getenv("JETENGINE_COOKED_FIXTURES");
        const std::string root = value ? value : "DerivedData/CookedFixtures";
        std::ifstream index(root + "/index.txt");
        std::string path, id, key, digest;
        unsigned kind = 0;
        std::uint64_t size = 0;
        while (index >> path >> kind >> id >> key >> digest >> size) {
            if (path.compare(0, std::string(project).size() + 1, std::string(project) + "/") != 0 ||
                kind < 1 || kind > 3) {
                continue;
            }
            const auto slot = kind - 1;
            paths[slot] = "Cooked/" + path;
            auto& file = descriptor.files[slot];
            file.path = paths[slot].c_str();
            (void)Asset::TryParseAssetId(id, file.payload.id);
            (void)Asset::TryParseContentKey(key, file.payload.key);
            (void)Asset::TryParseContentKey(digest, file.payload.digest);
            file.payload.kind = static_cast<Asset::AssetKind>(kind);
            file.payload.byteSize = size;
        }
        std::ifstream material(root + "/" + std::string(project) + "/material.jec",
                               std::ios::binary);
        std::vector<std::uint8_t> encoded{std::istreambuf_iterator<char>(material),
                                          std::istreambuf_iterator<char>()};
        Asset::CookedPayloadView view;
        if (Asset::ValidateCookedPayload({encoded.data(), encoded.size()},
                                         descriptor.files[2].payload, {}, view)) {
            const auto* data = encoded.data() + view.chunks[0].offset;
            auto& shader = descriptor.shaders[0];
            std::copy_n(data + 16, 32, shader.key.bytes.begin());
            shader.variant = data[8];
            shader.layoutKey = shader.variant;
            shader.vertex = shader.variant == 2 ? "UnlitTextured.vert" : "UnlitColor.vert";
            shader.fragment = shader.variant == 2 ? "UnlitTextured.frag" : "UnlitColor.frag";
            descriptor.shaderCount = 1;
        }
    }
};
}
