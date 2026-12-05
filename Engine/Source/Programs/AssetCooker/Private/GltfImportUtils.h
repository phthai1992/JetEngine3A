#pragma once
#include "GltfImporter.h"
#include <array>
#include <cstdint>
#include <filesystem>
#include <string_view>
#include <vector>

struct cgltf_data;
struct cgltf_sampler;
struct cgltf_image;

namespace JetEngine::AssetCooker::Detail {

struct Vec3 final {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

Vec3 Sub(Vec3 a, Vec3 b) noexcept;
Vec3 Add(Vec3 a, Vec3 b) noexcept;
Vec3 Scale(Vec3 a, float s) noexcept;
float Dot(Vec3 a, Vec3 b) noexcept;
Vec3 Cross(Vec3 a, Vec3 b) noexcept;
float LengthSq(Vec3 a) noexcept;
float Length(Vec3 a) noexcept;
Vec3 NormalizeOr(Vec3 a, Vec3 fallback) noexcept;
std::array<float, 4> OrthogonalTangent(Vec3 n) noexcept;
bool IsFinite3(const float v[3]) noexcept;
bool IsFinite2(const float v[2]) noexcept;
bool IsFinite4(const float v[4]) noexcept;

bool IsDataUri(std::string_view uri) noexcept;
bool IsUnsafeOrRemoteUri(std::string_view uri);
Core::RuntimeResult ResolveSafeExternalUri(const std::filesystem::path& sourceDir,
                                           std::string_view uri,
                                           std::filesystem::path& outResolved);
bool DecodeBase64(std::string_view input, std::vector<std::uint8_t>& outBytes);
Core::RuntimeResult ValidateAllExternalUris(const cgltf_data* data,
                                            const std::filesystem::path& sourceDir);
Core::RuntimeResult CheckUnsupportedExtensions(const cgltf_data* data);

HostAssetFormat::JetTexFilterMode MapFilterMode(const cgltf_sampler* sampler) noexcept;
HostAssetFormat::JetTexWrapMode MapWrapMode(int wrap) noexcept;
Core::RuntimeResult ReadGltfImageBytes(const cgltf_image& image,
                                       const std::filesystem::path& sourceDir,
                                       std::vector<std::uint8_t>& outBytes);

void ComputeMikkTangents(std::vector<HostAssetFormat::JetMeshVertex>& vertices,
                         std::vector<std::uint32_t>& indices);
void DecomposeMatrixToTrs(const float m[16], std::array<float, 3>& outT,
                          std::array<float, 4>& outR, std::array<float, 3>& outS);

} // namespace JetEngine::AssetCooker::Detail
