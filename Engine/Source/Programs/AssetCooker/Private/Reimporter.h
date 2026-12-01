#pragma once

#include "ImportCommon.h"
#include "RuntimeResult.h"

namespace JetEngine::AssetCooker {

[[nodiscard]] Core::RuntimeResult ReimportAsset(const ReimportOptions& options,
                                                ReimportReport& outReport);

} // namespace JetEngine::AssetCooker
