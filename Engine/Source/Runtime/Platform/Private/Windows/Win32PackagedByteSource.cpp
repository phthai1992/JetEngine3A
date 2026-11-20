#include "PlatformPackagedBytes.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>

#include <algorithm>
#include <cstring>
#include <cwctype>
#include <limits>
#include <string>

namespace JetEngine::Platform {
namespace {

constexpr std::size_t kReadChunkBytes = 64 * 1024;

Core::RuntimeResult Failed(Core::RuntimeResultCode code, const char* message) {
    return Core::RuntimeResult::Failure(code,
                                        "Platform.Win32ByteSource",
                                        message,
                                        Core::RuntimeResultSeverity::Recoverable);
}

bool EqualsIgnoreCase(wchar_t a, wchar_t b) noexcept {
    return std::towlower(a) == std::towlower(b);
}

bool StartsWithPathPrefix(const std::wstring& path, const std::wstring& prefixWithSlash) noexcept {
    if (path.size() <= prefixWithSlash.size()) {
        return false;
    }
    for (std::size_t i = 0; i < prefixWithSlash.size(); ++i) {
        if (!EqualsIgnoreCase(path[i], prefixWithSlash[i])) {
            return false;
        }
    }
    return true;
}

bool EndsWithCookedSegment(const std::wstring& path) noexcept {
    constexpr wchar_t kCooked[] = L"cooked";
    constexpr std::size_t kLen = 6;
    if (path.size() < kLen) {
        return false;
    }
    const std::size_t start = path.size() - kLen;
    if (start > 0 && path[start - 1] != L'\\' && path[start - 1] != L'/') {
        return false;
    }
    for (std::size_t i = 0; i < kLen; ++i) {
        if (!EqualsIgnoreCase(path[start + i], kCooked[i])) {
            return false;
        }
    }
    return true;
}

std::wstring TrimTrailingSlashes(std::wstring value) {
    while (value.size() > 1 && (value.back() == L'\\' || value.back() == L'/')) {
        // Keep drive root like "C:\"
        if (value.size() == 3 && value[1] == L':') {
            break;
        }
        value.pop_back();
    }
    return value;
}

std::wstring Utf8ToWide(const char* input) {
    if (input == nullptr || *input == '\0') {
        return {};
    }
    const int length = static_cast<int>(std::strlen(input));
    const int required = MultiByteToWideChar(CP_UTF8, 0, input, length, nullptr, 0);
    if (required <= 0) {
        return {};
    }
    std::wstring result(static_cast<std::size_t>(required), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, input, length, result.data(), required);
    return result;
}

std::wstring CanonicalizePath(const std::wstring& input) {
    if (input.empty()) {
        return {};
    }
    const DWORD needed = GetFullPathNameW(input.c_str(), 0, nullptr, nullptr);
    if (needed == 0) {
        return {};
    }
    std::wstring buffer(static_cast<std::size_t>(needed), L'\0');
    const DWORD written = GetFullPathNameW(input.c_str(), needed, buffer.data(), nullptr);
    if (written == 0 || written >= needed) {
        return {};
    }
    buffer.resize(written);
    return TrimTrailingSlashes(std::move(buffer));
}

std::wstring GetFinalHandlePath(HANDLE handle) {
    const DWORD needed = GetFinalPathNameByHandleW(handle, nullptr, 0, FILE_NAME_NORMALIZED);
    if (needed == 0) {
        return {};
    }
    std::wstring buffer(static_cast<std::size_t>(needed), L'\0');
    const DWORD written =
        GetFinalPathNameByHandleW(handle, buffer.data(), needed, FILE_NAME_NORMALIZED);
    if (written == 0 || written >= needed) {
        return {};
    }
    buffer.resize(written);
    return TrimTrailingSlashes(std::move(buffer));
}

std::wstring ResolveExecutableDirectory() {
    std::wstring path(MAX_PATH, L'\0');
    for (;;) {
        const DWORD copied = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
        if (copied == 0) {
            return {};
        }
        if (copied < path.size()) {
            path.resize(copied);
            break;
        }
        if (path.size() >= 32768) {
            return {};
        }
        path.resize(path.size() * 2, L'\0');
    }
    const std::size_t slash = path.find_last_of(L"\\/");
    if (slash == std::wstring::npos) {
        return {};
    }
    return CanonicalizePath(path.substr(0, slash));
}

struct Win32ByteSourceContext final {
    std::wstring cookedRoot;
    std::wstring cookedRootPrefix;
    std::wstring finalCookedRootPrefix;
};

std::wstring ResolveFinalDirectoryPrefix(const std::wstring& directoryPath) {
    HANDLE dirHandle = CreateFileW(directoryPath.c_str(),
                                   FILE_READ_ATTRIBUTES,
                                   FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                   nullptr,
                                   OPEN_EXISTING,
                                   FILE_FLAG_BACKUP_SEMANTICS,
                                   nullptr);
    if (dirHandle == INVALID_HANDLE_VALUE) {
        return {};
    }
    std::wstring finalRoot = GetFinalHandlePath(dirHandle);
    CloseHandle(dirHandle);
    if (!finalRoot.empty() && finalRoot.back() != L'\\') {
        finalRoot.push_back(L'\\');
    }
    return finalRoot;
}

void DeleteWin32Context(void* ptr) {
    delete static_cast<Win32ByteSourceContext*>(ptr);
}

const char* StripOptionalCookedPrefix(const char* relativePath) noexcept {
    constexpr char kPrefix[] = "cooked/";
    constexpr std::size_t kPrefixLen = 7;
    const std::size_t len = std::strlen(relativePath);
    if (len > kPrefixLen) {
        bool matches = true;
        for (std::size_t i = 0; i < kPrefixLen; ++i) {
            const char c = relativePath[i];
            const char lower = (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
            if (lower != kPrefix[i]) {
                matches = false;
                break;
            }
        }
        if (matches) {
            return relativePath + kPrefixLen;
        }
    }
    return relativePath;
}

Core::RuntimeResult ReadWin32PackagedRange(void* rawContext,
                                           const char* relativePath,
                                           std::uint64_t offset,
                                           std::uint8_t* destination,
                                           std::size_t count,
                                           const std::atomic_bool& cancelled) {
    if (cancelled.load(std::memory_order_acquire)) {
        return Failed(Core::RuntimeResultCode::Cancelled, "Read cancelled before open.");
    }
    if (rawContext == nullptr || !IsPortablePackagedPath(relativePath) ||
        (count > 0 && destination == nullptr)) {
        return Failed(Core::RuntimeResultCode::InvalidArgument, "Invalid packaged read arguments.");
    }

    const auto& ctx = *static_cast<const Win32ByteSourceContext*>(rawContext);
    if (ctx.cookedRoot.empty()) {
        return Failed(Core::RuntimeResultCode::InitializationFailed, "Cooked root is unavailable.");
    }

    const char* innerRelative = StripOptionalCookedPrefix(relativePath);
    if (!IsPortablePackagedPath(innerRelative)) {
        return Failed(Core::RuntimeResultCode::InvalidArgument, "Invalid cooked relative path.");
    }

    std::wstring candidate = ctx.cookedRoot;
    candidate.push_back(L'\\');
    for (const char* p = innerRelative; *p != '\0'; ++p) {
        candidate.push_back(*p == '/' ? L'\\' : static_cast<wchar_t>(*p));
    }

    const std::wstring canonicalCandidate = CanonicalizePath(candidate);
    if (canonicalCandidate.empty() || !StartsWithPathPrefix(canonicalCandidate, ctx.cookedRootPrefix)) {
        return Failed(Core::RuntimeResultCode::InvalidArgument,
                      "Path escapes anchored Cooked directory.");
    }

    struct HandleGuard final {
        HANDLE value = INVALID_HANDLE_VALUE;
        ~HandleGuard() {
            if (value != INVALID_HANDLE_VALUE) {
                CloseHandle(value);
            }
        }
    } file;

    file.value = CreateFileW(canonicalCandidate.c_str(),
                             GENERIC_READ,
                             FILE_SHARE_READ,
                             nullptr,
                             OPEN_EXISTING,
                             FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN,
                             nullptr);
    if (file.value == INVALID_HANDLE_VALUE) {
        const DWORD err = GetLastError();
        if (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND) {
            return Failed(Core::RuntimeResultCode::NotFound, "Packaged file not found.");
        }
        return Failed(Core::RuntimeResultCode::IoFailure, "CreateFileW failed.");
    }

    // Fail-closed: verify regular disk file and canonical final path (resolving
    // symlinks/junctions) stays strictly under anchored Cooked/.
    if (GetFileType(file.value) != FILE_TYPE_DISK) {
        return Failed(Core::RuntimeResultCode::InvalidArgument,
                      "Packaged target must be a regular disk file.");
    }
    const std::wstring resolvedRootPrefix = !ctx.finalCookedRootPrefix.empty()
                                                ? ctx.finalCookedRootPrefix
                                                : ResolveFinalDirectoryPrefix(ctx.cookedRoot);
    const std::wstring finalFilePath = GetFinalHandlePath(file.value);
    if (resolvedRootPrefix.empty() || finalFilePath.empty() ||
        !StartsWithPathPrefix(finalFilePath, resolvedRootPrefix)) {
        return Failed(Core::RuntimeResultCode::InvalidArgument,
                      "Resolved file target escapes anchored Cooked directory.");
    }

    LARGE_INTEGER fileSize{};
    if (!GetFileSizeEx(file.value, &fileSize) || fileSize.QuadPart < 0) {
        return Failed(Core::RuntimeResultCode::IoFailure, "GetFileSizeEx failed.");
    }
    const auto totalBytes = static_cast<std::uint64_t>(fileSize.QuadPart);
    if (offset > totalBytes || count > totalBytes - offset ||
        offset > static_cast<std::uint64_t>((std::numeric_limits<LONGLONG>::max)())) {
        return Failed(Core::RuntimeResultCode::IoFailure, "Requested range exceeds file size.");
    }

    LARGE_INTEGER seekPos{};
    seekPos.QuadPart = static_cast<LONGLONG>(offset);
    if (!SetFilePointerEx(file.value, seekPos, nullptr, FILE_BEGIN)) {
        return Failed(Core::RuntimeResultCode::IoFailure, "SetFilePointerEx failed.");
    }

    std::size_t consumed = 0;
    while (consumed < count) {
        if (cancelled.load(std::memory_order_acquire)) {
            return Failed(Core::RuntimeResultCode::Cancelled, "Read cancelled during transfer.");
        }
        const auto chunk = static_cast<DWORD>(std::min<std::size_t>(count - consumed, kReadChunkBytes));
        DWORD bytesRead = 0;
        if (!ReadFile(file.value, destination + consumed, chunk, &bytesRead, nullptr) ||
            bytesRead == 0 || bytesRead > chunk) {
            return Failed(Core::RuntimeResultCode::IoFailure, "ReadFile failed or hit early EOF.");
        }
        consumed += bytesRead;
    }

    return Core::RuntimeResult::Success();
}

} // namespace

Core::Owned<PlatformByteReadWorker> CreatePlatformPackagedByteSource(
    PlatformByteSourceLimits limits,
    const char* rootDirectory,
    void* platformContext) {
    (void)platformContext;

    auto ctx = std::make_unique<Win32ByteSourceContext>();
    std::wstring baseDir = (rootDirectory != nullptr && *rootDirectory != '\0')
                               ? CanonicalizePath(Utf8ToWide(rootDirectory))
                               : ResolveExecutableDirectory();
    if (!baseDir.empty()) {
        if (EndsWithCookedSegment(baseDir)) {
            ctx->cookedRoot = baseDir;
        } else {
            ctx->cookedRoot = CanonicalizePath(baseDir + L"\\Cooked");
        }
        if (!ctx->cookedRoot.empty()) {
            ctx->cookedRootPrefix = ctx->cookedRoot;
            if (ctx->cookedRootPrefix.back() != L'\\') {
                ctx->cookedRootPrefix.push_back(L'\\');
            }
            ctx->finalCookedRootPrefix = ResolveFinalDirectoryPrefix(ctx->cookedRoot);
        }
    }

    auto worker = std::make_unique<PlatformByteReadWorker>(limits,
                                                           &ReadWin32PackagedRange,
                                                           ctx.get(),
                                                           &DeleteWin32Context);
    ctx.release();
    return worker;
}

} // namespace JetEngine::Platform
