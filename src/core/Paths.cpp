#include "core/Paths.h"

#include <filesystem>
#include <system_error>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace {
namespace fs = std::filesystem;

fs::path executableDir() {
#ifdef _WIN32
    wchar_t buffer[MAX_PATH] = {};
    const DWORD n = GetModuleFileNameW(nullptr, buffer, MAX_PATH);
    if (n > 0 && n < MAX_PATH) return fs::path(buffer).parent_path();
#endif
    std::error_code error;
    return fs::current_path(error);
}

bool present(const fs::path& p) {
    std::error_code error;
    return fs::exists(p, error);
}
}  // namespace

const std::string& assetDir() {
    static const std::string dir = present(fs::path(ASSETS_DIR) / "shaders")
                                       ? std::string(ASSETS_DIR)
                                       : (executableDir() / "assets").string() + "/";
    return dir;
}

const std::string& uiFontPath() {
    static const std::string path = present(fs::path(UI_FONT_PATH))
                                        ? std::string(UI_FONT_PATH)
                                        : (executableDir() / "assets" / "fonts" / "Roboto-Medium.ttf").string();
    return path;
}
