#include "AuthoringOperations.h"
#include "AuthoringMoveOps.h"
#include "CookedPayload.h"
#include "HostFilePath.h"
#include "HostJson.h"
#include "JetMeshCodec.h"
#include <toml++/toml.hpp>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <random>
#include <set>
#include <sstream>
#include <vector>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#endif
namespace JetEngine::SceneFramework::Host {
namespace fs = std::filesystem;
using Detail::DocKind;
using Detail::Format;
using Detail::IsDocumentExtension;
using Detail::MakeProjectResolver;
using Detail::NewId;

Core::RuntimeResult WriteChanged(const fs::path& path, std::string_view bytes, bool noOverwrite) {
    if (noOverwrite && fs::exists(path))
        return DocumentError("Destination exists; refusing overwrite");
    if (fs::is_regular_file(HostFilePath(path)) &&
        fs::file_size(HostFilePath(path)) == bytes.size()) {
        std::ifstream input(HostFilePath(path), std::ios::binary);
        std::array<char, 4096> chunk{};
        std::size_t at = 0;
        bool same = true;
        while (at < bytes.size()) {
            auto n = std::min(chunk.size(), bytes.size() - at);
            if (!input.read(chunk.data(), static_cast<std::streamsize>(n)) ||
                std::memcmp(chunk.data(), bytes.data() + at, n)) {
                same = false;
                break;
            }
            at += n;
        }
        if (same)
            return Core::RuntimeResult::Success();
    }
    std::error_code ec;
    fs::create_directories(HostFilePath(path.parent_path()), ec);
    if (ec)
        return DocumentError("Create output directory", Core::RuntimeResultCode::IoFailure);
    auto temporary = path;
    temporary += "." + Asset::ToString(NewId()) + ".tmp";
    {
        std::ofstream file(HostFilePath(temporary), std::ios::binary | std::ios::trunc);
        file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        file.flush();
        if (!file)
            return DocumentError("Write temporary output", Core::RuntimeResultCode::IoFailure);
    }
#if defined(_WIN32)
    DWORD flags = MOVEFILE_WRITE_THROUGH;
    if (!noOverwrite)
        flags |= MOVEFILE_REPLACE_EXISTING;
    if (!MoveFileExW(HostFilePath(temporary).c_str(), HostFilePath(path).c_str(), flags)) {
        fs::remove(temporary, ec);
        return DocumentError("Atomic output publication", Core::RuntimeResultCode::IoFailure);
    }
#else
    if (noOverwrite && fs::exists(path)) {
        fs::remove(temporary, ec);
        return DocumentError("Destination exists; refusing overwrite");
    }
    fs::rename(temporary, path, ec);
    if (ec)
        return DocumentError("Atomic output publication", Core::RuntimeResultCode::IoFailure);
#endif
    return Core::RuntimeResult::Success();
}

namespace {
namespace J = JsonDetail;
using FileHashes = std::map<std::string, std::string>;
void Must(Core::RuntimeResult r) {
    if (!r)
        throw std::runtime_error(r.Stage() + ": " + r.Message());
}
J::Json Text(std::string value) {
    J::Json j;
    j.type = J::Json::Text;
    j.text = std::move(value);
    return j;
}
J::Json Number(std::size_t value) {
    J::Json j;
    j.type = J::Json::Number;
    j.text = std::to_string(value);
    return j;
}
J::Json Array() {
    J::Json j;
    j.type = J::Json::Array;
    return j;
}
J::Json Object() {
    J::Json j;
    j.type = J::Json::Table;
    return j;
}
void Fields(const J::Json& j, std::initializer_list<const char*> names) {
    if (j.type != J::Json::Table || j.table.size() != names.size())
        throw std::runtime_error("Migration JSON fields");
    for (auto name : names)
        (void)j.At(name);
}
J::Json ParseJson(std::string_view text) {
    if (text.substr(0, 3) == "\xef\xbb\xbf")
        text.remove_prefix(3);
    if (text.size() > 16 * 1024 * 1024)
        throw std::runtime_error("Migration JSON size");
    J::JsonReader reader{text};
    reader.stringLimit = 1024 * 1024;
    auto j = reader.Read();
    reader.Space();
    if (reader.at != text.size())
        throw std::runtime_error("Migration JSON trailing bytes");
    return j;
}
std::string Sha(std::string_view bytes) {
    return Asset::ToString(
        Asset::ComputeSha256({reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()}));
}
std::string FileBytes(const fs::path& path) {
    const auto n = fs::file_size(HostFilePath(path));
    if (n > 64 * 1024 * 1024)
        throw std::runtime_error("Migration file size cap");
    std::ifstream in(HostFilePath(path), std::ios::binary);
    std::string bytes(static_cast<std::size_t>(n), '\0');
    if (!in || (n && !in.read(bytes.data(), static_cast<std::streamsize>(n)))) {
        throw std::runtime_error("Migration input read: " + path.generic_u8string());
    }
    return bytes;
}
std::string FileHash(const fs::path& path) {
    return fs::exists(HostFilePath(path)) ? Sha(FileBytes(path)) : std::string{};
}
std::string RootPath(const fs::path& root) {
    return LogicalFilePath(fs::weakly_canonical(HostFilePath(root))).generic_u8string();
}
bool SamePath(const fs::path& a, const fs::path& b) {
    auto x = RootPath(a), y = RootPath(b);
    std::transform(x.begin(), x.end(), x.begin(),
                   [](unsigned char c) { return char(std::tolower(c)); });
    std::transform(y.begin(), y.end(), y.begin(),
                   [](unsigned char c) { return char(std::tolower(c)); });
    return x == y;
}
fs::path TargetPath(const fs::path& root, const std::string& relative) {
    fs::path out;
    Must(CheckedPath(root, relative, out,
                     relative != "Project.psd1" && relative != "Config/DefaultEngine.ini"));
    return out;
}
void GeneratedPath(const fs::path& path) {
    bool generated = false;
    for (const auto& part : LogicalFilePath(fs::weakly_canonical(HostFilePath(path)))) {
        if (part == "Saved" || part == "Intermediate" || part == "DerivedData")
            generated = true;
    }
    if (!generated)
        throw std::runtime_error("Migration journal requires an ignored output root");
}
void JournalPath(const fs::path& root, const fs::path& path) {
    GeneratedPath(path);
    auto candidate = RootPath(path);
    std::transform(candidate.begin(), candidate.end(), candidate.begin(),
                   [](unsigned char c) { return char(std::tolower(c)); });
    for (const auto* folder : {"Content", "Config"}) {
        auto source = RootPath(root / folder) + "/";
        std::transform(source.begin(), source.end(), source.begin(),
                       [](unsigned char c) { return char(std::tolower(c)); });
        if (candidate.substr(0, source.size()) == source)
            throw std::runtime_error("Migration journal cannot enter authored source");
    }
}
FileHashes Inventory(const fs::path& root) {
    FileHashes out;
    std::set<std::string> folded;
    auto add = [&](const fs::path& path) {
        if (fs::is_symlink(path) || !fs::is_regular_file(path))
            throw std::runtime_error("Migration source symlink/non-file");
        auto relative = LogicalFilePath(path)
                            .lexically_relative(LogicalFilePath(HostFilePath(root)))
                            .generic_u8string();
        auto lower = relative;
        std::transform(lower.begin(), lower.end(), lower.begin(),
                       [](unsigned char c) { return char(std::tolower(c)); });
        if (!folded.insert(lower).second || out.size() >= 4096)
            throw std::runtime_error("Migration source collision/count");
        out.emplace(relative, FileHash(path));
    };
    for (const auto* folder : {"Content", "Config"}) {
        if (fs::exists(HostFilePath(root) / folder)) {
            for (const auto& entry :
                 fs::recursive_directory_iterator(HostFilePath(root) / folder)) {
                if (entry.is_symlink())
                    throw std::runtime_error("Migration source symlink");
                if (entry.is_regular_file())
                    add(entry.path());
            }
        }
    }
    if (fs::exists(HostFilePath(root) / "Project.psd1"))
        add(HostFilePath(root) / "Project.psd1");
    return out;
}
J::Json HashRecords(const FileHashes& hashes) {
    auto list = Array();
    for (const auto& pair : hashes) {
        auto j = Object();
        j.table["Path"] = Text(pair.first);
        j.table["Hash"] = Text(pair.second);
        list.array.push_back(std::move(j));
    }
    return list;
}
void AddOutput(J::Json& outputs, const fs::path& root, const std::string& relative,
               std::string after, bool newOnly) {
    auto path = TargetPath(root, relative);
    if (newOnly && fs::exists(path))
        throw std::runtime_error("Migration destination exists: " + relative);
    auto before = fs::exists(path) ? FileBytes(path) : std::string{};
    auto j = Object();
    j.table["Path"] = Text(relative);
    j.table["BeforeHash"] = Text(fs::exists(path) ? Sha(before) : std::string{});
    j.table["AfterHash"] = Text(Sha(after));
    j.table["Before"] = Text(std::move(before));
    j.table["After"] = Text(std::move(after));
    outputs.array.push_back(std::move(j));
}
J::Json PlanChecked(const fs::path& root, std::string_view text) {
    auto plan = ParseJson(text);
    Fields(plan, {"SchemaVersion", "ProjectRoot", "Mode", "RootMode", "TargetMode", "Inputs",
                  "Mappings", "Outputs"});
    if (plan.At("SchemaVersion").UInt() != 1 ||
        !SamePath(root, fs::u8path(plan.At("ProjectRoot").String())) ||
        plan.At("TargetMode").String() != "LevelDocument" ||
        (plan.At("Mode").String() != "Project" && plan.At("Mode").String() != "World")) {
        throw std::runtime_error("Migration plan schema/project/mode");
    }
    std::set<std::string> owned, newIds;
    const auto& mappings = plan.At("Mappings");
    if (mappings.type != J::Json::Array || mappings.array.empty() || mappings.array.size() > 64 ||
        (plan.At("Mode").String() == "World" && mappings.array.size() != 1)) {
        throw std::runtime_error("Migration plan mapping count");
    }
    for (const auto& m : mappings.array) {
        Fields(m, {"Source", "Destination", "WorldId", "LevelId"});
        const auto dest = m.At("Destination").String();
        Asset::AssetId old, fresh;
        Must(ReadIdentity(root, m.At("Source").String(), Asset::AssetKind::WorldDocument, old));
        if (Asset::ToString(old) != m.At("WorldId").String() ||
            !CanonicalId(m.At("LevelId").String(), fresh) || fresh == old ||
            DocKind(dest) != Asset::AssetKind::LevelDocument || !IsDocumentExtension(dest) ||
            !owned.insert(dest).second || !newIds.insert(Asset::ToString(fresh)).second) {
            throw std::runtime_error("Migration plan identity/ownership");
        }
    }
    if (plan.At("Mode").String() == "Project") {
        owned.insert("Project.psd1");
        owned.insert("Config/DefaultEngine.ini");
    }
    if (plan.At("Outputs").array.size() != owned.size())
        throw std::runtime_error("Migration output ownership count");
    for (const auto& e : plan.At("Outputs").array) {
        const auto path = e.At("Path").String();
        if (!owned.count(path) ||
            (path.substr(0, 8) == "Content/" && !e.At("BeforeHash").String().empty())) {
            throw std::runtime_error("Migration cannot replace existing source populations/Worlds");
        }
    }
    const auto& inputs = plan.At("Inputs");
    const auto& outputs = plan.At("Outputs");
    if (inputs.type != J::Json::Array || outputs.type != J::Json::Array || outputs.array.empty() ||
        outputs.array.size() > 132) {
        throw std::runtime_error("Migration plan lists");
    }
    std::set<std::string> paths;
    for (const auto& e : outputs.array) {
        Fields(e, {"Path", "BeforeHash", "AfterHash", "Before", "After"});
        auto relative = e.At("Path").String();
        (void)TargetPath(root, relative);
        auto folded = relative;
        std::transform(folded.begin(), folded.end(), folded.begin(),
                       [](unsigned char c) { return char(std::tolower(c)); });
        if (!paths.insert(folded).second ||
            Sha(e.At("After").String()) != e.At("AfterHash").String() ||
            (!e.At("BeforeHash").String().empty() &&
             Sha(e.At("Before").String()) != e.At("BeforeHash").String())) {
            throw std::runtime_error("Migration plan output hash/collision");
        }
    }
    return plan;
}
void CheckReceiptArtifacts(const J::Json& receipt) {
    auto check = [&](const J::Json& f) {
        Fields(f, {"Path", "Hash"});
        const auto path = fs::u8path(f.At("Path").String());
        if (!path.is_absolute() || FileHash(path) != f.At("Hash").String() ||
            f.At("Hash").String().empty()) {
            throw std::runtime_error("Changed checked artifact/codec: " + path.generic_u8string());
        }
    };
    check(receipt.At("Checker"));
    for (auto key : {"Artifacts", "CodecSources"}) {
        const auto& list = receipt.At(key);
        if (list.type != J::Json::Array || list.array.empty())
            throw std::runtime_error("Missing checked artifacts/codec identities");
        for (const auto& f : list.array)
            check(f);
    }
}
void CheckReceiptBinding(const fs::path& root, std::string_view planText, const J::Json& receipt,
                         bool verifyArtifacts = true) {
    if (receipt.At("Status").String() != "Passed" || receipt.At("CheckerExitCode").UInt() != 0 ||
        !SamePath(root, fs::u8path(receipt.At("ProjectRoot").String())) ||
        receipt.At("PlanHash").String() != Sha(planText)) {
        throw std::runtime_error("Missing/stale migration validation receipt");
    }
    if (verifyArtifacts)
        CheckReceiptArtifacts(receipt);
}
void ValidateReceipt(const fs::path& root, std::string_view planText,
                     std::string_view receiptText) {
    auto receipt = ParseJson(receiptText);
    Fields(receipt, {"SchemaVersion", "Status", "CheckerExitCode", "ProjectRoot", "PlanHash",
                     "Checker", "Artifacts", "CodecSources"});
    if (receipt.At("SchemaVersion").UInt() != 1)
        throw std::runtime_error("Migration receipt schema");
    CheckReceiptBinding(root, planText, receipt);
}

constexpr const char* UpgradeOperation = "LevelUpgradeV3";
std::string UpgradeLevel(const fs::path& root, std::string_view before, std::uint32_t& version) {
    SourceDocument source;
    Must(ParseSource(before, Asset::AssetKind::LevelDocument, MakeProjectResolver(root), source));
    WorldValue body;
    Must(DecodeWorldValue({source.body.data(), source.body.size()}, body));
    LevelDocument level;
    Must(DecodeLevelDocument(body, level));
    version = level.semanticVersion;
    if (version != 1 && version != 2)
        throw std::runtime_error("Upgrade requires Level semantic version 1 or 2");
    auto table = toml::parse(source.canonical).table();
    auto* objects = table["objects"].as_array();
    auto* dependencies = table["dependencies"].as_array();
    if (!objects || !dependencies)
        throw std::runtime_error("Upgrade Level structure");
    std::set<std::string> declared;
    for (const auto& dep : *dependencies)
        declared.insert(*dep.value<std::string>());
    auto require = [&](const std::string& p) {
        if (declared.insert(p).second)
            dependencies->push_back(p);
    };
    for (auto& item : *objects) {
        auto& object = *item.as_table();
        toml::array components;
        if (object.contains("components"))
            throw std::runtime_error("Upgrade component key conflict");
        if (auto* visual = object["visual"].as_table()) {
            const auto mesh = *(*visual)["mesh"].value<std::string>(),
                       material = *(*visual)["material"].value<std::string>();
            require(mesh);
            require(material);
            components.push_back(toml::table{{"key", "legacy_visual"},
                                             {"type", "jet.mesh"},
                                             {"dataVersion", 1},
                                             {"scene", toml::table{{"parent", "@root"}}},
                                             {"data", *visual}});
            object.erase("visual");
        }
        if (level.viewpoint.present &&
            object["id"].value<std::string>() == Asset::ToString(level.viewpoint.object)) {
            auto lens = *table["viewpoint"].as_table();
            lens.erase("object");
            components.push_back(toml::table{{"key", "legacy_camera"},
                                             {"type", "jet.camera"},
                                             {"dataVersion", 1},
                                             {"scene", toml::table{{"parent", "@root"}}},
                                             {"data", std::move(lens)}});
        }
        if (!components.empty())
            object.insert("components", std::move(components));
    }
    if (level.viewpoint.present) {
        table.insert_or_assign("viewpoint",
                               toml::table{{"object", Asset::ToString(level.viewpoint.object)},
                                           {"component", "legacy_camera"}});
    }
    table.insert_or_assign("version", 3);
    SourceDocument checked;
    Must(ParseSource(Format(table), Asset::AssetKind::LevelDocument, MakeProjectResolver(root),
                     checked));
    return checked.canonical;
}
J::Json UpgradePlanChecked(const fs::path& root, std::string_view text) {
    auto plan = ParseJson(text);
    Fields(plan, {"SchemaVersion", "Operation", "ProjectRoot", "Source", "SourceSemanticVersion",
                  "TargetSemanticVersion", "AssetId", "Inputs", "Outputs"});
    if (plan.At("SchemaVersion").UInt() != 2 || plan.At("Operation").String() != UpgradeOperation ||
        !SamePath(root, fs::u8path(plan.At("ProjectRoot").String())) ||
        plan.At("TargetSemanticVersion").UInt() != 3) {
        throw std::runtime_error("Level upgrade plan schema/operation/project");
    }
    const auto source = plan.At("Source").String();
    if (!PortableSourcePath(source) || source.size() < 9 ||
        source.substr(source.size() - 9) != ".jetlevel") {
        throw std::runtime_error("Level upgrade source path");
    }
    Asset::AssetId id;
    Must(ReadIdentity(root, source, Asset::AssetKind::LevelDocument, id));
    if (Asset::ToString(id) != plan.At("AssetId").String())
        throw std::runtime_error("Level upgrade identity changed");
    const auto& outputs = plan.At("Outputs");
    if (outputs.type != J::Json::Array || outputs.array.size() != 1)
        throw std::runtime_error("Level upgrade owns exactly its source");
    const auto& e = outputs.array[0];
    Fields(e, {"Path", "BeforeHash", "AfterHash", "Before", "After"});
    if (e.At("Path").String() != source ||
        e.At("BeforeHash").String() != Sha(e.At("Before").String()) ||
        e.At("AfterHash").String() != Sha(e.At("After").String())) {
        throw std::runtime_error("Level upgrade preimage/after-image hash");
    }
    std::uint32_t version = 0;
    const auto after = UpgradeLevel(root, e.At("Before").String(), version);
    if (plan.At("SourceSemanticVersion").UInt() != version || after != e.At("After").String()) {
        throw std::runtime_error("Level upgrade output differs from deterministic conversion");
    }
    const auto& inputs = plan.At("Inputs");
    if (inputs.type != J::Json::Array || inputs.array.empty() || inputs.array.size() > 4096) {
        throw std::runtime_error("Level upgrade input inventory");
    }
    bool hasSource = false;
    std::set<std::string> paths;
    for (const auto& f : inputs.array) {
        Fields(f, {"Path", "Hash"});
        auto path = f.At("Path").String();
        Asset::ContentKey digest;
        if (!paths.insert(path).second ||
            !Asset::TryParseContentKey(f.At("Hash").String(), digest)) {
            throw std::runtime_error("Level upgrade input hash/duplicate");
        }
        if (path == source)
            hasSource = f.At("Hash").String() == e.At("BeforeHash").String();
    }
    if (!hasSource)
        throw std::runtime_error("Level upgrade missing source preimage");
    return plan;
}
void ValidateUpgradeReceipt(const fs::path& root, std::string_view planText,
                            std::string_view receiptText, bool verifyArtifacts = true) {
    auto receipt = ParseJson(receiptText);
    Fields(receipt, {"SchemaVersion", "Operation", "Source", "Status", "CheckerExitCode",
                     "ProjectRoot", "PlanHash", "Checker", "Artifacts", "CodecSources"});
    const auto plan = UpgradePlanChecked(root, planText);
    if (receipt.At("SchemaVersion").UInt() != 2 ||
        receipt.At("Operation").String() != UpgradeOperation ||
        receipt.At("Source").String() != plan.At("Source").String()) {
        throw std::runtime_error("Level upgrade receipt schema/operation/source");
    }
    CheckReceiptBinding(root, planText, receipt, verifyArtifacts);
}
J::Json CheckedTransactionPlan(const fs::path& root, std::string_view text, bool upgrade) {
    return upgrade ? UpgradePlanChecked(root, text) : PlanChecked(root, text);
}
void CheckTransactionReceipt(const fs::path& root, std::string_view plan, std::string_view receipt,
                             bool upgrade) {
    if (upgrade)
        ValidateUpgradeReceipt(root, plan, receipt);
    else
        ValidateReceipt(root, plan, receipt);
}
std::string MigrationTemporary(const J::Json& plan, const J::Json& edit) {
    return edit.At("Path").String() + "." + Sha(J::Serialize(plan)).substr(0, 16) +
           ".migration.tmp";
}
fs::path TemporaryPath(const fs::path& root, const J::Json& plan, const J::Json& edit) {
    auto path = TargetPath(root, edit.At("Path").String());
    path += "." + Sha(J::Serialize(plan)).substr(0, 16) + ".migration.tmp";
    return path;
}
bool CheckTemporary(const fs::path& root, const J::Json& plan, const J::Json& edit) {
    const auto path = TemporaryPath(root, plan, edit);
    if (!fs::exists(path))
        return false;
    const auto bytes = FileBytes(path), after = edit.At("After").String();
    if (bytes.size() > after.size() || after.compare(0, bytes.size(), bytes) != 0) {
        throw std::runtime_error("Migration temporary conflict; preserving foreign bytes");
    }
    return true;
}
void PublishMigrationFile(const fs::path& root, const J::Json& plan, const J::Json& edit) {
    const auto target = TargetPath(root, edit.At("Path").String()),
               temp = TemporaryPath(root, plan, edit);
    (void)CheckTemporary(root, plan, edit);
    std::error_code ec;
    fs::create_directories(temp.parent_path(), ec);
    if (ec)
        throw std::runtime_error("Migration temporary directory");
    const auto bytes = edit.At("After").String();
    {
        std::ofstream stream(HostFilePath(temp), std::ios::binary | std::ios::trunc);
        stream.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        stream.flush();
        if (!stream)
            throw std::runtime_error("Migration temporary write");
    }
    if (FileHash(target) != edit.At("BeforeHash").String())
        throw std::runtime_error("Migration publication preimage changed");
#if defined(_WIN32)
    DWORD flags = MOVEFILE_WRITE_THROUGH;
    if (!edit.At("BeforeHash").String().empty())
        flags |= MOVEFILE_REPLACE_EXISTING;
    if (!MoveFileExW(HostFilePath(temp).c_str(), HostFilePath(target).c_str(), flags)) {
        throw std::runtime_error("Migration file publication failed");
    }
#else
    if (edit.At("BeforeHash").String().empty() && fs::exists(target))
        throw std::runtime_error("Migration destination appeared");
    fs::rename(temp, target, ec);
    if (ec)
        throw std::runtime_error("Migration file publication failed");
#endif
}
void ValidateInputs(const fs::path& root, const J::Json& plan, std::size_t completed,
                    std::size_t flight) {
    FileHashes expected;
    for (const auto& f : plan.At("Inputs").array) {
        Fields(f, {"Path", "Hash"});
        if (!expected.emplace(f.At("Path").String(), f.At("Hash").String()).second)
            throw std::runtime_error("Duplicate migration input");
    }
    const auto& edits = plan.At("Outputs").array;
    for (std::size_t i = 0; i < edits.size(); ++i) {
        if (i < completed || i == flight) {
            const auto& e = edits[i];
            auto relative = e.At("Path").String(), now = FileHash(TargetPath(root, relative)),
                 after = e.At("AfterHash").String(), before = e.At("BeforeHash").String();
            if (now == after)
                expected[relative] = after;
            else if (now != before)
                throw std::runtime_error("Migration conflict: " + relative);
            if (i == flight && CheckTemporary(root, plan, e)) {
                auto temporary = MigrationTemporary(plan, e);
                expected[temporary] = FileHash(TemporaryPath(root, plan, e));
            }
        }
    }
    if (Inventory(root) != expected)
        throw std::runtime_error("Migration input/preimage inventory changed; plan again");
}
fs::path LockPath(const fs::path& root) {
    return HostFilePath(root) / "Saved/LevelMigration/active.json";
}
void CheckLock(const fs::path& root, const fs::path& journal) {
    const auto lock = LockPath(root);
    if (!fs::exists(lock))
        return;
    auto previous = ParseJson(FileBytes(lock));
    auto other = fs::u8path(previous.At("Journal").String());
    if (SamePath(other, journal))
        return;
    auto old = ParseJson(FileBytes(other));
    auto state = old.At("State").String();
    if (state != "Committed" && state != "RolledBack") {
        throw std::runtime_error("Overlapping migration requires explicit recovery: " +
                                 other.generic_u8string());
    }
}
void SaveJournal(const fs::path& path, J::Json& journal, const char* state) {
    journal.table["State"] = Text(state);
    Must(WriteChanged(path, J::Serialize(journal) + "\n"));
}
void AdvanceJournal(const fs::path& root, const fs::path& journalPath, J::Json& journal,
                    std::size_t stopAfter, bool upgrade) {
    const auto planText = journal.At("Plan").String();
    auto plan = CheckedTransactionPlan(root, planText, upgrade);
    CheckTransactionReceipt(root, planText, journal.At("Validation").String(), upgrade);
    auto& edits = plan.At("Outputs").array;
    auto done = static_cast<std::size_t>(journal.At("Completed").UInt()),
         flight = static_cast<std::size_t>(journal.At("InFlight").UInt());
    if (done > edits.size() || flight > edits.size())
        throw std::runtime_error("Migration journal range");
    ValidateInputs(root, plan, done, flight);
    for (std::size_t i = 0; i < edits.size(); ++i) {
        if (!edits[i].At("BeforeHash").String().empty()) {
            const auto backup =
                journalPath.parent_path() / "backups" / (std::to_string(i) + ".bin");
            if (!fs::exists(backup))
                Must(WriteChanged(backup, edits[i].At("Before").String(), true));
            if (FileHash(backup) != edits[i].At("BeforeHash").String())
                throw std::runtime_error("Migration backup changed");
        }
    }
    SaveJournal(journalPath, journal, "Applying");
    for (std::size_t i = done; i < edits.size(); ++i) {
        const auto& e = edits[i];
        const auto relative = e.At("Path").String();
        auto path = TargetPath(root, relative);
        auto now = FileHash(path), before = e.At("BeforeHash").String(),
             after = e.At("AfterHash").String();
        if (i == flight && now == after) {
            if (CheckTemporary(root, plan, e))
                fs::remove(TemporaryPath(root, plan, e));
        } else {
            if (now != before)
                throw std::runtime_error("Migration preimage conflict: " + relative);
            journal.table["InFlight"] = Number(i);
            SaveJournal(journalPath, journal, "Applying");
            PublishMigrationFile(root, plan, e);
        }
        journal.table["Completed"] = Number(i + 1);
        journal.table["InFlight"] = Number(edits.size());
        SaveJournal(journalPath, journal, "Applying");
        if (i + 1 >= stopAfter)
            throw std::runtime_error(
                "Injected migration interruption; explicit resume/rollback required");
    }
    Must(ValidateProject(root));
    SaveJournal(journalPath, journal, "Committed");
}
} // namespace

Core::RuntimeResult ReadMigrationMapping(std::string_view text,
                                         std::vector<MigrationMapping>& out) try {
    auto j = ParseJson(text);
    Fields(j, {"SchemaVersion", "Worlds"});
    if (j.At("SchemaVersion").UInt() != 1 || j.At("Worlds").type != J::Json::Array ||
        j.At("Worlds").array.empty() || j.At("Worlds").array.size() > 64) {
        throw std::runtime_error("Migration mapping schema/count");
    }
    std::vector<MigrationMapping> next;
    std::set<std::string> sources, destinations;
    for (const auto& pair : j.At("Worlds").array) {
        Fields(pair, {"Source", "Destination"});
        MigrationMapping m{pair.At("Source").String(), pair.At("Destination").String()};
        if (!PortableSourcePath(m.source) || !PortableSourcePath(m.destination) ||
            DocKind(m.source) != Asset::AssetKind::WorldDocument ||
            DocKind(m.destination) != Asset::AssetKind::LevelDocument ||
            !IsDocumentExtension(m.destination) || !sources.insert(m.source).second ||
            !destinations.insert(m.destination).second) {
            throw std::runtime_error("Migration mapping paths/duplicates");
        }
        next.push_back(std::move(m));
    }
    out = std::move(next);
    return Core::RuntimeResult::Success();
} catch (const std::exception& e) {
    return DocumentError(e.what());
}

Core::RuntimeResult PlanMigration(const fs::path& root,
                                  const std::vector<MigrationMapping>& mappings, bool project,
                                  std::string& out) try {
    if (mappings.empty() || mappings.size() > 64 || (!project && mappings.size() != 1))
        throw std::runtime_error("Migration mapping count");
    std::vector<SourceEntry> entries;
    StartupConfig startup;
    Must(ValidateProject(root, &entries, &startup));
    if (project && startup.levelRoot)
        throw std::runtime_error("Project already uses Level roots");
    const auto inputs = Inventory(root);
    J::Json plan = Object(), outputs = Array(), mappingRecords = Array();
    plan.table["SchemaVersion"] = Number(1);
    plan.table["ProjectRoot"] = Text(RootPath(root));
    plan.table["Mode"] = Text(project ? "Project" : "World");
    plan.table["RootMode"] = Text(startup.levelRoot ? "LevelDocument" : "WorldDocument");
    plan.table["TargetMode"] = Text("LevelDocument");
    plan.table["Inputs"] = HashRecords(inputs);
    std::map<std::string, std::string> mapped;
    std::set<std::string> destinations, identities;
    for (const auto& e : entries)
        identities.insert(Asset::ToString(e.id));
    std::vector<std::string> oldRoots;
    std::string metadata;
    if (project) {
        Must(ReadText(root / "Project.psd1", metadata));
        Must(ParseProjectRoots(metadata, false, oldRoots));
    }
    std::set<std::string> shipping{startup.GamePath()};
    shipping.insert(oldRoots.begin(), oldRoots.end());
    std::vector<std::string> additional;
    for (const auto& m : mappings) {
        auto destination = TargetPath(root, m.destination);
        auto folded = m.destination;
        std::transform(folded.begin(), folded.end(), folded.begin(),
                       [](unsigned char c) { return char(std::tolower(c)); });
        if (!PortableSourcePath(m.source) || DocKind(m.source) != Asset::AssetKind::WorldDocument ||
            DocKind(m.destination) != Asset::AssetKind::LevelDocument ||
            !IsDocumentExtension(m.destination) ||
            !mapped.emplace(m.source, m.destination).second ||
            !destinations.insert(folded).second || fs::exists(destination)) {
            throw std::runtime_error("Ambiguous/existing migration source/destination");
        }
        SourceDocument source;
        Must(ReadSource(root, m.source, source));
        WorldValue value;
        Must(DecodeWorldValue({source.body.data(), source.body.size()}, value));
        WorldDocument world;
        Must(DecodeWorldDocument(value, world));
        if (world.viewpoint.present && world.viewpoint.slot != 0)
            throw std::runtime_error("Cross-Level viewpoint requires manual remediation");
        auto wt = toml::parse(FileBytes(TargetPath(root, m.source)));
        if (!wt)
            throw std::runtime_error("World source TOML");
        auto persistent = wt.table()["persistentLevel"].value<std::string>();
        if (!persistent)
            throw std::runtime_error("World persistent source");
        SourceDocument population;
        Must(ReadSource(root, *persistent, population));
        WorldValue lv;
        Must(DecodeWorldValue({population.body.data(), population.body.size()}, lv));
        LevelDocument level;
        Must(DecodeLevelDocument(lv, level));
        if (world.viewpoint.present) {
            bool found = false;
            for (unsigned i = 0; i < level.objects.Size(); ++i) {
                LevelObject object;
                Must(DecodeLevelObject(level.objects.At(i), object));
                if (object.localId == world.viewpoint.object)
                    found = true;
            }
            if (!found)
                throw std::runtime_error("Viewpoint is not local to persistent population");
        }
        Asset::AssetId fresh;
        do {
            fresh = NewId();
        } while (!identities.insert(Asset::ToString(fresh)).second);
        auto table = toml::parse(population.canonical).table();
        table.insert_or_assign("version", 2);
        table.insert_or_assign("assetId", Asset::ToString(fresh));
        table.insert_or_assign("name", std::string(world.name.data(), world.nameBytes));
        table.erase("viewpoint");
        table.erase("initialStreamingLevels");
        toml::array initial;
        if (auto* slots = wt.table()["levels"].as_array()) {
            for (const auto& slot : *slots) {
                const auto* t = slot.as_table();
                if (!t)
                    throw std::runtime_error("World slot source");
                auto path = (*t)["asset"].value<std::string>(),
                     state = (*t)["startup"].value<std::string>();
                if (!path || !state)
                    throw std::runtime_error("World slot source fields");
                if (*state == "active")
                    initial.push_back(*path);
                else if (project && shipping.count(m.source))
                    additional.push_back(*path);
            }
        }
        if (initial.size() > 3)
            throw std::runtime_error("Migration initial set exceeds main plus three");
        if (!initial.empty())
            table.insert_or_assign("initialStreamingLevels", std::move(initial));
        if (world.viewpoint.present) {
            auto* vp = wt.table()["viewpoint"].as_table();
            auto copy = *vp;
            copy.erase("level");
            table.insert_or_assign("viewpoint", std::move(copy));
        }
        SourceDocument checked;
        Must(ParseSource(Format(table), Asset::AssetKind::LevelDocument, MakeProjectResolver(root),
                         checked));
        Asset::AssetId old;
        Must(ReadIdentity(root, m.source, Asset::AssetKind::WorldDocument, old));
        AddOutput(outputs, root, m.destination, checked.canonical, true);
        auto record = Object();
        record.table["Source"] = Text(m.source);
        record.table["Destination"] = Text(m.destination);
        record.table["WorldId"] = Text(Asset::ToString(old));
        record.table["LevelId"] = Text(Asset::ToString(fresh));
        mappingRecords.array.push_back(std::move(record));
    }
    if (project) {
        for (const auto& required : shipping)
            if (!mapped.count(required))
                throw std::runtime_error("Unmapped shipping World: " + required);
        if (!startup.EditorPath().empty() && !mapped.count(startup.EditorPath()))
            throw std::runtime_error("Unmapped editor World");
        for (const auto& path : oldRoots)
            additional.push_back(mapped.at(path));
        std::sort(additional.begin(), additional.end());
        additional.erase(std::unique(additional.begin(), additional.end()), additional.end());
        additional.erase(
            std::remove(additional.begin(), additional.end(), mapped.at(startup.GamePath())),
            additional.end());
        std::string nextMetadata;
        Must(ConvertProjectRoots(metadata, additional, nextMetadata));
        AddOutput(outputs, root, "Project.psd1", nextMetadata, false);
        auto ini = "[Levels]\nGameDefaultLevel=" + mapped.at(startup.GamePath()) + "\n";
        if (!startup.EditorPath().empty())
            ini += "EditorStartupLevel=" + mapped.at(startup.EditorPath()) + "\n";
        AddOutput(outputs, root, "Config/DefaultEngine.ini", ini, false);
    }
    plan.table["Mappings"] = std::move(mappingRecords);
    plan.table["Outputs"] = std::move(outputs);
    auto text = J::Serialize(plan) + "\n";
    (void)PlanChecked(root, text);
    out = std::move(text);
    return Core::RuntimeResult::Success();
} catch (const std::exception& e) {
    return DocumentError(e.what());
}

namespace {
Core::RuntimeResult ApplyTransaction(const fs::path& root, std::string_view planText,
                                     std::string_view validation, const fs::path& journalPath,
                                     std::size_t stopAfter, bool upgrade) try {
    JournalPath(root, journalPath);
    if (fs::exists(journalPath))
        throw std::runtime_error("Migration journal already exists; recover explicitly");
    auto plan = CheckedTransactionPlan(root, planText, upgrade);
    ValidateInputs(root, plan, 0, plan.At("Outputs").array.size());
    CheckTransactionReceipt(root, planText, validation, upgrade);
    CheckLock(root, journalPath);
    auto journal = Object();
    journal.table["SchemaVersion"] = Number(upgrade ? 2 : 1);
    if (upgrade)
        journal.table["Operation"] = Text(UpgradeOperation);
    journal.table["ProjectRoot"] = Text(RootPath(root));
    journal.table["Plan"] = Text(std::string(planText));
    journal.table["Validation"] = Text(std::string(validation));
    journal.table["Completed"] = Number(0);
    journal.table["InFlight"] = Number(plan.At("Outputs").array.size());
    SaveJournal(journalPath, journal, "Prepared");
    auto lock = Object();
    lock.table["Journal"] = Text(RootPath(journalPath));
    Must(WriteChanged(LockPath(root), J::Serialize(lock) + "\n"));
    SaveJournal(journalPath, journal, "Validated");
    try {
        AdvanceJournal(root, journalPath, journal, stopAfter, upgrade);
    } catch (...) {
        SaveJournal(journalPath, journal, "RecoveryRequired");
        throw;
    }
    return Core::RuntimeResult::Success();
} catch (const std::exception& e) {
    return DocumentError(e.what(), Core::RuntimeResultCode::IoFailure);
}
} // namespace

Core::RuntimeResult SaveMigrationPlan(const fs::path& root, const fs::path& output,
                                      std::string_view text) try {
    JournalPath(root, output);
    (void)PlanChecked(root, text);
    return WriteChanged(output, text, true);
} catch (const std::exception& e) {
    return DocumentError(e.what());
}

namespace {
Core::RuntimeResult RecoverTransaction(const fs::path& root, const fs::path& path, bool rollback,
                                       bool upgrade) try {
    JournalPath(root, path);
    auto journal = ParseJson(FileBytes(path));
    if (upgrade) {
        Fields(journal, {"SchemaVersion", "Operation", "ProjectRoot", "Plan", "Validation", "State",
                         "Completed", "InFlight"});
        if (journal.At("Operation").String() != UpgradeOperation)
            throw std::runtime_error("Level upgrade journal operation");
    } else {
        Fields(journal, {"SchemaVersion", "ProjectRoot", "Plan", "Validation", "State", "Completed",
                         "InFlight"});
    }
    if (journal.At("SchemaVersion").UInt() != (upgrade ? 2u : 1u) ||
        !SamePath(root, fs::u8path(journal.At("ProjectRoot").String()))) {
        throw std::runtime_error("Migration journal owner/schema");
    }
    auto state = journal.At("State").String();
    if (state == "Committed" || state == "RolledBack")
        throw std::runtime_error("Migration transaction is already terminal");
    if (state == "RollingBack" && !rollback)
        throw std::runtime_error("Interrupted rollback must finish rollback");
    CheckLock(root, path);
    auto plan = CheckedTransactionPlan(root, journal.At("Plan").String(), upgrade);
    if (upgrade && rollback)
        ValidateUpgradeReceipt(root, journal.At("Plan").String(), journal.At("Validation").String(),
                               false);
    if (!rollback) {
        try {
            AdvanceJournal(root, path, journal, SIZE_MAX, upgrade);
        } catch (...) {
            SaveJournal(path, journal, "RecoveryRequired");
            throw;
        }
        return Core::RuntimeResult::Success();
    }
    const auto& edits = plan.At("Outputs").array;
    const auto done = journal.At("Completed").UInt(), flight = journal.At("InFlight").UInt();
    if (done > edits.size() || flight > edits.size())
        throw std::runtime_error("Migration journal range");
    for (std::size_t i = 0; i < edits.size(); ++i) {
        if (i < done || i == flight) {
            const auto& e = edits[i];
            const auto now = FileHash(TargetPath(root, e.At("Path").String()));
            if (now != e.At("AfterHash").String() && now != e.At("BeforeHash").String()) {
                throw std::runtime_error("Rollback conflict; preserving user edit: " +
                                         e.At("Path").String());
            }
            if (!e.At("BeforeHash").String().empty() &&
                FileHash(path.parent_path() / "backups" / (std::to_string(i) + ".bin")) !=
                    e.At("BeforeHash").String()) {
                throw std::runtime_error("Rollback backup changed");
            }
        }
    }
    if (flight < edits.size())
        (void)CheckTemporary(root, plan, edits[flight]);
    SaveJournal(path, journal, "RollingBack");
    if (flight < edits.size() && CheckTemporary(root, plan, edits[flight]))
        fs::remove(TemporaryPath(root, plan, edits[flight]));
    for (std::size_t i = edits.size(); i > 0; --i) {
        if (i - 1 < done || i - 1 == flight) {
            const auto& e = edits[i - 1];
            const auto target = TargetPath(root, e.At("Path").String());
            if (FileHash(target) != e.At("AfterHash").String())
                continue;
            if (e.At("BeforeHash").String().empty()) {
                std::error_code ec;
                if (!fs::remove(target, ec) || ec)
                    throw std::runtime_error("Rollback remove owned output");
            } else {
                Must(WriteChanged(target, FileBytes(path.parent_path() / "backups" /
                                                    (std::to_string(i - 1) + ".bin"))));
            }
        }
    }
    SaveJournal(path, journal, "RolledBack");
    return Core::RuntimeResult::Success();
} catch (const std::exception& e) {
    return DocumentError(e.what(), Core::RuntimeResultCode::IoFailure);
}
} // namespace

Core::RuntimeResult ApplyMigration(const fs::path& root, std::string_view plan,
                                   std::string_view receipt, const fs::path& journal,
                                   std::size_t stopAfter) {
    return ApplyTransaction(root, plan, receipt, journal, stopAfter, false);
}
Core::RuntimeResult RecoverMigration(const fs::path& root, const fs::path& journal, bool rollback) {
    return RecoverTransaction(root, journal, rollback, false);
}
Core::RuntimeResult PlanComponentMigration(const fs::path& root, std::string_view source,
                                           std::string& out) try {
    Must(ValidateProject(root));
    const auto inputs = Inventory(root);
    auto plan = Object(), outputs = Array();
    std::uint32_t version = 0;
    const auto before = FileBytes(TargetPath(root, std::string(source))),
               after = UpgradeLevel(root, before, version);
    Asset::AssetId id;
    Must(ReadIdentity(root, source, Asset::AssetKind::LevelDocument, id));
    plan.table["SchemaVersion"] = Number(2);
    plan.table["Operation"] = Text(UpgradeOperation);
    plan.table["ProjectRoot"] = Text(RootPath(root));
    plan.table["Source"] = Text(std::string(source));
    plan.table["SourceSemanticVersion"] = Number(version);
    plan.table["TargetSemanticVersion"] = Number(3);
    plan.table["AssetId"] = Text(Asset::ToString(id));
    plan.table["Inputs"] = HashRecords(inputs);
    AddOutput(outputs, root, std::string(source), after, false);
    plan.table["Outputs"] = std::move(outputs);
    auto text = J::Serialize(plan) + "\n";
    (void)UpgradePlanChecked(root, text);
    out = std::move(text);
    return Core::RuntimeResult::Success();
} catch (const std::exception& e) {
    return DocumentError(e.what());
}

Core::RuntimeResult SaveComponentMigrationPlan(const fs::path& root, const fs::path& path,
                                               std::string_view text) try {
    JournalPath(root, path);
    (void)UpgradePlanChecked(root, text);
    return WriteChanged(path, text, true);
} catch (const std::exception& e) {
    return DocumentError(e.what());
}

Core::RuntimeResult ApplyComponentMigration(const fs::path& root, std::string_view plan,
                                            std::string_view receipt, const fs::path& journal,
                                            std::size_t stopAfter) {
    return ApplyTransaction(root, plan, receipt, journal, stopAfter, true);
}
Core::RuntimeResult RecoverComponentMigration(const fs::path& root, const fs::path& journal,
                                              bool rollback) {
    return RecoverTransaction(root, journal, rollback, true);
}
} // namespace JetEngine::SceneFramework::Host
