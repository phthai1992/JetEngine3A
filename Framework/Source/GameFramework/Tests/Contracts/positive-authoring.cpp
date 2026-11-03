#if __has_include("World.h") || __has_include("EngineRuntime.h") || __has_include("IGraphicsDevice.h")
#error Ordinary gameplay compilation acquired a native integration include root.
#endif
#include "../GameFrameworkPublicContractCompile.cpp"
