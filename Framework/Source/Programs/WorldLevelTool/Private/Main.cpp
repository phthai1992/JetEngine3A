#include "WorldLevelCooker.h"
#include <iostream>
#include <map>
#include <set>
#include "HostJson.h"
using namespace JetEngine;
int main(int argc, char** argv) {
    using namespace SceneFramework::Host;
    try {
        if (argc < 2)
            throw std::runtime_error(
                "expected create-starter/new-level/new-model/duplicate/move/validate/canonicalize/cook");
        std::string command = argv[1];
        std::map<std::string, std::string> args;
        for (int i = 2; i < argc;) {
            std::string key = argv[i++];
            if (key.substr(0, 2) != "--")
                throw std::runtime_error("invalid CLI argument");
            std::string value;
            if (key == "--dry-run" || key == "--apply" || key == "--include-optin-models")
                value = "true";
            else {
                if (i == argc)
                    throw std::runtime_error("missing CLI argument value");
                value = argv[i++];
            }
            if (!args.emplace(key, value).second)
                throw std::runtime_error("duplicate CLI argument");
        }
        if (command == "migrate-level") {
            if (!args.count("--project-root"))
                throw std::runtime_error("migration project root required");
            auto root = std::filesystem::weakly_canonical(args.at("--project-root"));
            if (!std::filesystem::is_directory(root))
                throw std::runtime_error("project root missing");
            if (args.count("--dry-run") + args.count("--apply") + args.count("--resume") +
                    args.count("--rollback") !=
                1)
                throw std::runtime_error("migration modes are mutually exclusive");
            auto result = Core::RuntimeResult::Success();
            if (args.count("--resume") || args.count("--rollback")) {
                if (args.size() != 2)
                    throw std::runtime_error("recovery takes only root and journal");
                result = RecoverComponentMigration(
                    root, args.at(args.count("--resume") ? "--resume" : "--rollback"),
                    args.count("--rollback") != 0);
            } else {
                std::set<std::string> allowed{"--project-root", "--source", "--schema"};
                if (args.count("--dry-run")) {
                    allowed.insert("--dry-run");
                    allowed.insert("--out");
                } else
                    for (auto k : {"--apply", "--plan", "--validation", "--journal"})
                        allowed.insert(k);
                if (args.size() != allowed.size())
                    throw std::runtime_error("migration missing/unknown argument");
                for (const auto& pair : args)
                    if (!allowed.count(pair.first) || pair.second.empty())
                        throw std::runtime_error("migration unknown/empty argument");
                if (args.at("--schema") != "3")
                    throw std::runtime_error("migrate-level requires schema 3");
                if (args.count("--dry-run")) {
                    std::string plan;
                    result = PlanComponentMigration(root, args.at("--source"), plan);
                    if (result)
                        result = SaveComponentMigrationPlan(root, args.at("--out"), plan);
                } else {
                    std::string plan, receipt;
                    result = ReadText(args.at("--plan"), plan);
                    if (result)
                        result = ReadText(args.at("--validation"), receipt);
                    if (result) {
                        JsonDetail::JsonReader reader{plan};
                        reader.stringLimit = 1024 * 1024;
                        auto j = reader.Read();
                        if (j.At("Source").String() != args.at("--source"))
                            throw std::runtime_error("migration source differs from saved plan");
                        result = ApplyComponentMigration(root, plan, receipt, args.at("--journal"));
                    }
                }
            }
            if (!result) {
                std::cerr << "[WorldLevelTool.Migration] " << result.Message() << '\n';
                return 2;
            }
            std::cout << "WorldLevelTool migrate-level succeeded\n";
            return 0;
        }
        if (command == "migrate-world" || command == "migrate-project") {
            if (!args.count("--project-root"))
                throw std::runtime_error("migration project root required");
            auto root = std::filesystem::weakly_canonical(args.at("--project-root"));
            if (!std::filesystem::is_directory(root))
                throw std::runtime_error("project root missing");
            auto modes = args.count("--dry-run") + args.count("--apply") + args.count("--resume") +
                         args.count("--rollback");
            if (modes != 1)
                throw std::runtime_error("migration modes are mutually exclusive");
            auto result = Core::RuntimeResult::Success();
            if (args.count("--resume") || args.count("--rollback")) {
                if (args.size() != 2)
                    throw std::runtime_error("recovery takes only root and journal");
                result = RecoverMigration(
                    root, args.at(args.count("--resume") ? "--resume" : "--rollback"),
                    args.count("--rollback") != 0);
            } else {
                const bool project = command == "migrate-project";
                std::vector<MigrationMapping> mapping;
                if (project) {
                    std::string text;
                    if (!args.count("--mapping"))
                        throw std::runtime_error("explicit schema-1 mapping required");
                    result = ReadText(args.at("--mapping"), text);
                    if (result)
                        result = ReadMigrationMapping(text, mapping);
                } else {
                    if (!args.count("--source") || !args.count("--destination"))
                        throw std::runtime_error("migration source and destination required");
                    mapping.push_back({args.at("--source"), args.at("--destination")});
                }
                std::set<std::string> keys{"--project-root"};
                if (project)
                    keys.insert("--mapping");
                else {
                    keys.insert("--source");
                    keys.insert("--destination");
                }
                if (args.count("--dry-run")) {
                    keys.insert("--dry-run");
                    keys.insert("--out");
                } else {
                    for (auto k : {"--apply", "--plan", "--validation", "--journal"})
                        keys.insert(k);
                }
                if (args.size() != keys.size())
                    throw std::runtime_error("migration missing/unknown argument");
                for (const auto& pair : args)
                    if (!keys.count(pair.first) || pair.second.empty())
                        throw std::runtime_error("migration unknown/empty argument");
                if (result && args.count("--dry-run")) {
                    std::string text;
                    result = PlanMigration(root, mapping, project, text);
                    if (result) {
                        auto output = std::filesystem::weakly_canonical(args.at("--out"));
                        bool ignored = false;
                        for (const auto& part : output)
                            if (part == "Saved" || part == "Intermediate" || part == "DerivedData")
                                ignored = true;
                        if (!ignored)
                            throw std::runtime_error("migration plan requires ignored output root");
                        result = SaveMigrationPlan(root, output, text);
                    }
                } else if (result) {
                    std::string plan, receipt;
                    result = ReadText(args.at("--plan"), plan);
                    if (result)
                        result = ReadText(args.at("--validation"), receipt);
                    if (result) {
                        JsonDetail::JsonReader reader{plan};
                        reader.stringLimit = 1024 * 1024;
                        auto j = reader.Read();
                        if (j.At("Mode").String() != (project ? "Project" : "World") ||
                            j.At("Mappings").array.size() != mapping.size())
                            throw std::runtime_error("migration selection differs from plan");
                        for (std::size_t n = 0; n < mapping.size(); ++n)
                            if (j.At("Mappings").array[n].At("Source").String() !=
                                    mapping[n].source ||
                                j.At("Mappings").array[n].At("Destination").String() !=
                                    mapping[n].destination)
                                throw std::runtime_error(
                                    "migration mappings differ from saved plan");
                        result = ApplyMigration(root, plan, receipt, args.at("--journal"));
                    }
                }
            }
            if (!result) {
                std::cerr << "[WorldLevelTool.Migration] " << result.Message() << '\n';
                return 2;
            }
            std::cout << "WorldLevelTool " << command << " succeeded\n";
            return 0;
        }
        std::set<std::string> allowed = {"--project-root"};
        if (command == "create-starter") {
            allowed.insert("--mesh-path");
            allowed.insert("--material-path");
        } else if (command == "new-level" || command == "new-model") {
            allowed.insert("--path");
            allowed.insert("--name");
        } else if (command == "duplicate" || command == "move") {
            allowed.insert("--source");
            allowed.insert("--destination");
        } else if (command == "canonicalize")
            allowed.insert("--path");
        else if (command == "cook") {
            allowed.insert("--platform");
            allowed.insert("--asset-manifest");
            allowed.insert("--out");
            if (args.count("--include-optin-models"))
                allowed.insert("--include-optin-models");
        } else if (command != "validate")
            throw std::runtime_error("unknown command");
        std::uint32_t schema = 2;
        if ((command == "new-level" || command == "create-starter") && args.count("--schema")) {
            const auto& rawSchema = args.at("--schema");
            if (rawSchema != "3" && rawSchema != "4" && rawSchema != "5")
                throw std::runtime_error("explicit schema must be 3, 4, or 5");
            schema = rawSchema == "5" ? 5u : (rawSchema == "4" ? 4u : 3u);
            allowed.insert("--schema");
        }
        if (args.size() != allowed.size())
            throw std::runtime_error("missing/unknown CLI argument");
        for (auto& pair : args)
            if (!allowed.count(pair.first) || pair.second.empty())
                throw std::runtime_error("unknown/empty CLI argument");
        auto root = std::filesystem::weakly_canonical(args.at("--project-root"));
        if (!std::filesystem::is_directory(root))
            throw std::runtime_error("project root directory missing");
        auto result = Core::RuntimeResult::Success();
        if (command == "validate") {
            std::vector<std::string> warnings;
            result = ValidateProject(root, nullptr, nullptr, &warnings);
            for (const auto& w : warnings)
                std::cerr << "[WorldLevelTool.Warning] " << w << '\n';
        } else if (command == "new-level")
            result = NewLevel(root, args.at("--path"), args.at("--name"), schema);
        else if (command == "new-model")
            result = NewModel(root, args.at("--path"), args.at("--name"));
        else if (command == "canonicalize")
            result = Canonicalize(root, args.at("--path"));
        else if (command == "duplicate")
            result = Duplicate(root, args.at("--source"), args.at("--destination"));
        else if (command == "move")
            result = Move(root, args.at("--source"), args.at("--destination"));
        else if (command == "create-starter") {
            result =
                CreateStarter(root, args.at("--mesh-path"), args.at("--material-path"), schema);
        } else {
            auto output = std::filesystem::weakly_canonical(args.at("--out"));
            bool ignored = false;
            for (const auto& part : output)
                if (part == "Intermediate" || part == "DerivedData" || part == "Saved")
                    ignored = true;
            if (!ignored)
                throw std::runtime_error(
                    "cook output requires Intermediate/DerivedData/Saved root");
            result = CookProject(root, args.at("--platform"), args.at("--asset-manifest"), output,
                                 args.count("--include-optin-models") > 0);
        }
        if (!result) {
            std::cerr << "[WorldLevelTool." << command << "] " << root.generic_string() << ": "
                      << result.Stage() << ": " << result.Message() << '\n';
            return 2;
        }
        std::cout << "WorldLevelTool " << command << " succeeded\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "[WorldLevelTool.DataInvalid] " << e.what() << '\n';
        return 2;
    }
}
