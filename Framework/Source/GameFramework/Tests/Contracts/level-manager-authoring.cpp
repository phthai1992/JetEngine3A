#if __has_include("EngineRuntime.h") ||                                                            \
                  __has_include("World.h") || __has_include("LevelId.h") ||                        \
                                                            __has_include("toml++/toml.hpp")
#error Ordinary manager authoring acquired a native or parser include root.
#endif
#include "PlayLevelManager.h"
#include "PlayGame.h"
#include "PlayObject.h"
#include <type_traits>
using namespace JetEngine::GameFramework;
static_assert(std::is_same<decltype(std::declval<const PlayGame&>().GetLevelManager()),
                           PlayLevelManager>::value,
              "Identical game getter");
static_assert(std::is_same<decltype(std::declval<const PlayObject&>().GetLevelManager()),
                           PlayLevelManager>::value,
              "Identical object getter");
static_assert(noexcept(std::declval<const PlayGame&>().GetLevelManager()) &&
                  noexcept(std::declval<const PlayObject&>().GetLevelManager()),
              "Nonthrowing issuance");
static_assert(std::is_trivially_copyable<PlayLevelManager>::value,
              "Manager copies own/allocate nothing");
void AuthorAllManagerMembers(PlayLevelManager levels, JetEngine::Asset::AssetId asset,
                             PlayContentRequestId token) {
    levels.OpenLevel(asset);
    levels.LoadStreamLevel(asset);
    levels.PreloadStreamLevel(asset);
    levels.UnloadStreamLevel(asset);
    PlayLevelStatus status;
    levels.LevelStatus(asset, status);
    levels.RequestStatus(token, status);
    PlayStartupStatus startup;
    levels.StartupStatus(startup);
    PlayLevel level;
    levels.GetLevel(asset, level);
    levels.GetPersistentLevel(level);
    levels.SetLevelVisible(asset, false);
    PlayContentStatistics statistics;
    levels.ContentStatistics(statistics);
    levels.TrimContentCache();
}
