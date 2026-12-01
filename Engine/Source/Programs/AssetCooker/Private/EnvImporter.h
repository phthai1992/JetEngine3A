#pragma once

#include "ImportCommon.h"

#include <filesystem>
#include <string>

namespace JetEngine::AssetCooker {

[[nodiscard]] bool IsSupportedEnvironmentExtension(const std::filesystem::path& path);

[[nodiscard]] Core::RuntimeResult ImportEnvironment(const ImportOptions& options,
                                                    ImportReport& outReport);

[[nodiscard]] Core::RuntimeResult ReimportEnvironmentFile(const ReimportOptions& options,
                                                          const std::string& assetContentPath,
                                                          ReimportReport& outReport);

// Deterministically generates Engine/Content/Environments/DefaultDaylight.jetenv (or custom path).
[[nodiscard]] Core::RuntimeResult
GenerateDefaultEnvironment(const std::filesystem::path& outputPath);

} // namespace JetEngine::AssetCooker
