#if __has_include("World.h") ||                                                                    \
                  __has_include("EngineRuntime.h") ||                                              \
                                __has_include("IGraphicsDevice.h") ||                              \
                                              __has_include("LevelId.h") ||                        \
                                                            __has_include("toml++/toml.hpp")
#error Ordinary gameplay compilation acquired a native integration include root.
#endif
#include "../GameFrameworkPublicContractCompile.cpp"

static_assert(std::is_trivially_copyable<JetEngine::GameFramework::PlayLevel>::value,
              "Level copies never allocate or retain native owners.");
static_assert(std::is_trivially_copyable<JetEngine::GameFramework::PlayLevelManager>::value,
              "Invocation-bound managers never allocate or retain native owners.");
