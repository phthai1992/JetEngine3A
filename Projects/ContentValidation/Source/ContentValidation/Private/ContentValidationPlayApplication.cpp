#include "ContentValidationPlayApplication.h"
#include "ContentValidationPlayGame.h"
#include "Host/PlayApplication.h"
namespace JetEngine::ContentValidation {
Core::RuntimeResult CreateContentValidationPlayApplication(Core::Owned<EngineRuntime::IGameInstanceSource>& out) {
    return GameFramework::CreatePlayApplication(&CreateContentValidationPlayGame,{},out);
}
}
