#include "ShaderPackageContainer.h"
#include <cstring>
#include <algorithm>

namespace JetEngine::Asset {

[[nodiscard]] Core::RuntimeResult EncodeShaderPackageContainer(const ShaderBackendChunkInput* chunks,
                                                              std::size_t chunkCount,
                                                              std::vector<std::uint8_t>& outBytes) {
    if (!chunks || chunkCount == 0 || chunkCount > kMaxShaderPackageBackends) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument, "Asset.EncodeShaderPackageContainer", "Invalid chunks.");
    }
    
    std::size_t payloadSize = 0;
    for (std::size_t i = 0; i < chunkCount; ++i) {
        if (chunks[i].backendTag == 0 || !chunks[i].bytes || chunks[i].byteSize == 0) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument, "Asset.EncodeShaderPackageContainer", "Invalid chunk data.");
        }
        for (std::size_t j = i + 1; j < chunkCount; ++j) {
            if (chunks[i].backendTag == chunks[j].backendTag) {
                 return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument, "Asset.EncodeShaderPackageContainer", "Duplicate backend tag.");
            }
        }
        payloadSize += chunks[i].byteSize;
    }

    std::size_t directorySize = chunkCount * 16;
    std::size_t totalSize = 16 + directorySize + payloadSize;
    outBytes.resize(totalSize);

    std::uint32_t* header = reinterpret_cast<std::uint32_t*>(outBytes.data());
    header[0] = kShaderPackageMagic;
    header[1] = kShaderPackageVersion;
    header[2] = static_cast<std::uint32_t>(chunkCount);
    header[3] = 0;

    std::uint8_t* dirPtr = outBytes.data() + 16;
    std::uint8_t* payloadPtr = dirPtr + directorySize;
    std::size_t currentOffset = 16 + directorySize;
    
    for (std::size_t i = 0; i < chunkCount; ++i) {
        std::uint32_t* dirEntry = reinterpret_cast<std::uint32_t*>(dirPtr + i * 16);
        dirEntry[0] = chunks[i].backendTag;
        dirEntry[1] = static_cast<std::uint32_t>(currentOffset);
        dirEntry[2] = static_cast<std::uint32_t>(chunks[i].byteSize);
        dirEntry[3] = 0;
        
        std::memcpy(payloadPtr, chunks[i].bytes, chunks[i].byteSize);
        payloadPtr += chunks[i].byteSize;
        currentOffset += chunks[i].byteSize;
    }
    
    return Core::RuntimeResult::Success();
}

[[nodiscard]] Core::RuntimeResult SelectShaderBackendSlice(const std::uint8_t* packageBytes,
                                                           std::size_t packageSize,
                                                           std::uint32_t preferredBackendTag,
                                                           ShaderBackendSlice& outSlice) {
    if (!packageBytes || packageSize == 0) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid, "Asset.SelectShaderBackendSlice", "Invalid package.");
    }

    if (packageSize >= 4) {
        std::uint32_t magic;
        std::memcpy(&magic, packageBytes, 4);
        if (magic == kShaderPackageMagic) {
            if (packageSize < 16) {
                return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid, "Asset.SelectShaderBackendSlice", "Header too small.");
            }
            std::uint32_t version;
            std::memcpy(&version, packageBytes + 4, 4);
            std::uint32_t entryCount;
            std::memcpy(&entryCount, packageBytes + 8, 4);
            
            const std::uint64_t directoryEnd = 16ull + static_cast<std::uint64_t>(entryCount) * 16ull;
            if (version != kShaderPackageVersion || entryCount < 1 || entryCount > kMaxShaderPackageBackends ||
                static_cast<std::uint64_t>(packageSize) < directoryEnd) {
                return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid, "Asset.SelectShaderBackendSlice", "Invalid header/entryCount.");
            }
            
            bool found = false;
            ShaderBackendSlice matched{};
            for (std::uint32_t i = 0; i < entryCount; ++i) {
                std::uint32_t backendTag = 0, byteOffset = 0, byteSize = 0, crc = 0;
                std::memcpy(&backendTag, packageBytes + 16 + i * 16, 4);
                std::memcpy(&byteOffset, packageBytes + 16 + i * 16 + 4, 4);
                std::memcpy(&byteSize, packageBytes + 16 + i * 16 + 8, 4);
                std::memcpy(&crc, packageBytes + 16 + i * 16 + 12, 4);
                (void)crc;
                
                const std::uint64_t endOffset =
                    static_cast<std::uint64_t>(byteOffset) + static_cast<std::uint64_t>(byteSize);
                if (static_cast<std::uint64_t>(byteOffset) < directoryEnd || byteSize == 0 ||
                    endOffset > static_cast<std::uint64_t>(packageSize)) {
                    return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid, "Asset.SelectShaderBackendSlice", "Invalid directory entry.");
                }
                
                if (!found && backendTag == preferredBackendTag) {
                    matched = {backendTag, packageBytes + byteOffset, byteSize};
                    found = true;
                }
            }
            if (found) {
                outSlice = matched;
                return Core::RuntimeResult::Success();
            }
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported, "Asset.SelectShaderBackendSlice", "Backend not found.");
        }
    }
    
    if (packageSize >= 8) {
        if (std::memcmp(packageBytes, "SREV_TAM", 8) == 0 && preferredBackendTag == 0x414C4946) {
             outSlice = {preferredBackendTag, packageBytes, packageSize};
             return Core::RuntimeResult::Success();
        }
        if (std::memcmp(packageBytes, "SREV_TAM", 8) == 0 && preferredBackendTag != 0x414C4946) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported, "Asset.SelectShaderBackendSlice", "Legacy filamat unsupported for requested backend.");
        }
    }
    
    return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid, "Asset.SelectShaderBackendSlice", "Invalid format.");
}

} // namespace JetEngine::Asset
