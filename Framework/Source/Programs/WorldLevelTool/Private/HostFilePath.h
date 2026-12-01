#pragma once
#include <filesystem>
namespace JetEngine::SceneFramework::Host {
// Host-private filesystem spelling. Source/cooked relative paths retain their
// portable <=240-byte contract; an absolute workspace/evidence prefix is not
// part of that limit. No native path or API reaches Runtime/public headers.
inline std::filesystem::path HostFilePath(const std::filesystem::path& path) {
#if defined(_WIN32)
    auto value = std::filesystem::absolute(path).lexically_normal().native();
    if (value.compare(0, 4, L"\\\\?\\") == 0)
        return std::filesystem::path(value);
    if (value.compare(0, 2, L"\\\\") == 0)
        return std::filesystem::path(L"\\\\?\\UNC\\" + value.substr(2));
    return std::filesystem::path(L"\\\\?\\" + value);
#else
    return path;
#endif
}
inline std::filesystem::path SidecarPath(std::filesystem::path path) {
    path += ".meta";
    return path;
}
inline std::filesystem::path LogicalFilePath(const std::filesystem::path& path) {
#if defined(_WIN32)
    auto value = path.native();
    if (value.compare(0, 8, L"\\\\?\\UNC\\") == 0)
        return std::filesystem::path(L"\\\\" + value.substr(8));
    if (value.compare(0, 4, L"\\\\?\\") == 0)
        return std::filesystem::path(value.substr(4));
#endif
    return path;
}
}
