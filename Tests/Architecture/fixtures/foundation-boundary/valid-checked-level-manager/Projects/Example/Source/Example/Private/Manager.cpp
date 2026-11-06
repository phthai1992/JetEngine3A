#include "PlayGame.h"
#include "PlayLevelManager.h"
namespace Example {
static constexpr unsigned maxLevels=16;
struct Gameplay {
    void OnFrame(JetEngine::GameFramework::PlayGame& game){auto levels=game.GetLevelManager();}
};
// Explicit application-root diagnostic storage is not an ambient singleton.
struct ApplicationRoot { JetEngine::GameFramework::PlayLevelManager expiredProbe; };
}
