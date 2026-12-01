#pragma once
#include "AuthoringOperations.h"
namespace JetEngine::SceneFramework::Host {
Core::RuntimeResult CookProject(const std::filesystem::path& projectRoot, std::string_view platform,
                                const std::filesystem::path& technicalManifest,
                                const std::filesystem::path& output,
                                bool includeOptInModels = false);
}
