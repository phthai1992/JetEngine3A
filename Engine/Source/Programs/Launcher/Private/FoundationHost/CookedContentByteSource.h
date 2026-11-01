#pragma once
#include "CookedByteReadWorker.h"
namespace JetEngine::Launcher::Private {
// Host owns this object longer than its users and destroys it before file IO.
Core::Owned<CookedByteReadWorker> CreateCookedContentByteSource(CookedByteSourceLimits limits);
}
