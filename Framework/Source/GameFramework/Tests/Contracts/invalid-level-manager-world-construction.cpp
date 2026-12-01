#include "PlayLevelManager.h"
#include "PlayWorld.h"
void RejectWorldConversion(JetEngine::GameFramework::PlayWorld world) {
    JetEngine::GameFramework::PlayLevelManager forbidden(world);
}
