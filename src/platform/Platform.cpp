#include <afferoryta/platform/Platform.hpp>

#include <afferoryta/platform/HeadlessBackend.hpp>
#if defined(_WIN32)
#include <afferoryta/platform/Win32Backend.hpp>
#endif

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

std::unique_ptr<InputBackend> createDefaultBackend(const BackendOptions& options) {
    switch (options.kind) {
    case BackendKind::Headless:
        return std::make_unique<HeadlessBackend>();
    case BackendKind::Win32:
#if defined(_WIN32)
        return std::make_unique<Win32Backend>();
#else
        return nullptr;
#endif
    case BackendKind::Default:
        break;
    }
#if defined(_WIN32)
    return std::make_unique<Win32Backend>();
#else
    return std::make_unique<HeadlessBackend>();
#endif
}

bool hasNativeBackend() noexcept {
#if defined(_WIN32)
    return true;
#else
    return false;
#endif
}

std::string_view platformName() noexcept {
#if defined(_WIN32)
    return "windows";
#elif defined(__APPLE__)
    return "macos";
#elif defined(__linux__)
    return "linux";
#else
    return "unknown";
#endif
}

} // namespace afferoryta
