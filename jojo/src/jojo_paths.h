#pragma once

#include <filesystem>
#include <string>
#include <windows.h>

namespace JojoPaths {
    inline std::filesystem::path applicationDirectory() {
        wchar_t executablePath[MAX_PATH] = {};
        const DWORD length = GetModuleFileNameW(nullptr, executablePath, MAX_PATH);
        if (length > 0 && length < MAX_PATH) {
            return std::filesystem::path(executablePath).parent_path();
        }
        return std::filesystem::current_path();
    }

    inline std::filesystem::path modulesDirectory() {
        return applicationDirectory() / "modules";
    }

    inline std::filesystem::path installedModulesDirectory() {
        return modulesDirectory() / "installed";
    }

    inline std::filesystem::path moduleRepositoryDirectory() {
        return modulesDirectory() / "repository";
    }

    inline std::filesystem::path moduleCacheDirectory() {
        return modulesDirectory() / "cache";
    }

    inline std::filesystem::path userDatabase() {
        return applicationDirectory() / "data" / "users.txt";
    }

    inline std::filesystem::path startupConfiguration() {
        return applicationDirectory() / "config" / "startup.jojo";
    }

    inline std::filesystem::path moduleRepositoryUrl() {
        return modulesDirectory() / "repository.url";
    }
}
