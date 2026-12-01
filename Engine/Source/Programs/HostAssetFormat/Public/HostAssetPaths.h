#pragma once

#include <cstddef>
#include <string_view>

namespace JetEngine::HostAssetFormat {

inline constexpr std::size_t kMaxImportSourceBytes = 1024;
inline constexpr std::size_t kMaxContentAssetPathBytes = 260;

// Empty importSource is permitted for procedurally authored assets.
// Non-empty importSource must be <= 1024 bytes, use normalized '/' separators
// (no '\'), and contain no NUL or ASCII control characters.
[[nodiscard]] bool IsValidImportSource(std::string_view importSource) noexcept;

// Validates a portable Content-relative asset path matching "Content/.../*<extension>":
// - starts with "Content/" and ends with requiredExtension
// - total length <= 260 bytes
// - non-empty filename stem before requiredExtension
// - portable path segments (no '\', no empty segments, no '.' or '..', ASCII [a-zA-Z0-9._-])
[[nodiscard]] bool IsValidContentAssetPath(std::string_view path,
                                           std::string_view requiredExtension) noexcept;
[[nodiscard]] bool IsValidContentMaterialPath(std::string_view path) noexcept;
[[nodiscard]] bool IsValidContentTexturePath(std::string_view path) noexcept;

} // namespace JetEngine::HostAssetFormat
