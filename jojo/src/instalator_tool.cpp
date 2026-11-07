#include "instalator_tool.h"
#include "console.h"
#include "kernel.h"
#include "jojo_paths.h"
#include <fstream>
#include <iostream>
#include <filesystem>
#include <thread>
#include <chrono>
#include <algorithm>
#include <map>
#include <sstream>
#include <cctype>
#include <functional>
#ifdef _WIN32
#include <windows.h>
#endif

namespace fs = std::filesystem;

struct PackageInfo {
    std::string name;
    std::string version;
    std::string url;
    std::string description;
    std::string entry;
};

static fs::path packageDataDirectory() {
    return JojoPaths::moduleRepositoryDirectory();
}

static bool downloadFile(const std::string& url, const fs::path& targetPath);
static std::string toLower(const std::string& value);

static std::string trim(const std::string& value) {
    size_t start = 0;
    while (start < value.size() && std::isspace(static_cast<unsigned char>(value[start]))) {
        start++;
    }
    size_t end = value.size();
    while (end > start && std::isspace(static_cast<unsigned char>(value[end - 1]))) {
        end--;
    }
    return value.substr(start, end - start);
}

static bool parseJsonString(const std::string& content, size_t& pos, std::string& output) {
    output.clear();
    while (pos < content.size() && std::isspace(static_cast<unsigned char>(content[pos]))) {
        pos++;
    }
    if (pos >= content.size() || content[pos] != '"') {
        return false;
    }
    pos++;
    while (pos < content.size()) {
        char ch = content[pos++];
        if (ch == '\\') {
            if (pos >= content.size()) {
                return false;
            }
            output.push_back(content[pos++]);
            continue;
        }
        if (ch == '"') {
            return true;
        }
        output.push_back(ch);
    }
    return false;
}

static bool skipWhitespace(const std::string& content, size_t& pos) {
    while (pos < content.size() && std::isspace(static_cast<unsigned char>(content[pos]))) {
        pos++;
    }
    return pos < content.size();
}

static bool parseJsonObject(const std::string& content, size_t& pos, std::map<std::string, std::string>& object) {
    object.clear();
    if (!skipWhitespace(content, pos) || content[pos] != '{') {
        return false;
    }
    pos++;
    while (true) {
        if (!skipWhitespace(content, pos)) {
            return false;
        }
        if (content[pos] == '}') {
            pos++;
            return true;
        }
        std::string key;
        if (!parseJsonString(content, pos, key)) {
            return false;
        }
        if (!skipWhitespace(content, pos) || content[pos] != ':') {
            return false;
        }
        pos++;
        std::string value;
        if (!parseJsonString(content, pos, value)) {
            return false;
        }
        object[key] = value;
        if (!skipWhitespace(content, pos)) {
            return false;
        }
        if (content[pos] == '}') {
            pos++;
            return true;
        }
        if (content[pos] != ',') {
            return false;
        }
        pos++;
    }
}

static bool parsePackageIndex(const std::string& content, std::vector<PackageInfo>& packages) {
    packages.clear();
    size_t pos = 0;
    if (!skipWhitespace(content, pos) || pos >= content.size() || content[pos] != '[') {
        return false;
    }
    pos++;
    while (true) {
        if (!skipWhitespace(content, pos)) {
            return false;
        }
        if (content[pos] == ']') {
            pos++;
            return true;
        }
        std::map<std::string, std::string> object;
        if (!parseJsonObject(content, pos, object)) {
            return false;
        }
        PackageInfo pkg;
        pkg.name = object["name"];
        pkg.version = object["version"];
        pkg.url = object["url"];
        pkg.description = object["description"];
        pkg.entry = object["entry"];
        if (pkg.name.empty() || pkg.version.empty() || pkg.url.empty()) return false;
        packages.push_back(pkg);
        if (!skipWhitespace(content, pos)) {
            return false;
        }
        if (content[pos] == ',') {
            pos++;
            continue;
        }
        if (content[pos] == ']') {
            pos++;
            return true;
        }
        return false;
    }
}

static std::vector<PackageInfo> loadPackageIndex() {
    std::vector<PackageInfo> packages;
    const auto cacheDirectory = JojoPaths::moduleCacheDirectory();
    std::error_code directoryError;
    fs::create_directories(cacheDirectory, directoryError);
    if (directoryError) return packages;

    std::string repositoryUrl;
    {
        std::ifstream configured(JojoPaths::moduleRepositoryUrl());
        if (configured) std::getline(configured, repositoryUrl);
        repositoryUrl = trim(repositoryUrl);
    }
    fs::path indexPath = cacheDirectory / "packages.json";
    const fs::path downloadedIndex = cacheDirectory / "packages.json.tmp";
    if (!repositoryUrl.empty() && downloadFile(repositoryUrl, downloadedIndex)) {
#ifdef _WIN32
        if (!MoveFileExW(downloadedIndex.c_str(), indexPath.c_str(),
            MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            Console::errormsg("REPOSITORY_ERROR", "Could not update the cached module index (Windows error " +
                std::to_string(GetLastError()) + ").");
            fs::remove(downloadedIndex, directoryError);
        }
#else
        fs::rename(downloadedIndex, indexPath, directoryError);
        if (directoryError) {
            fs::remove(downloadedIndex, directoryError);
            Console::errormsg("REPOSITORY_ERROR", "Could not update the cached module index.");
        }
#endif
    } else if (!repositoryUrl.empty()) {
        fs::remove(downloadedIndex, directoryError);
        Console::errormsg("REPOSITORY_ERROR", "Could not fetch module index from " + repositoryUrl +
            (fs::exists(indexPath) ? "; using the last cached index" : ""));
    }
    if (!fs::exists(indexPath)) indexPath = packageDataDirectory() / "index.json";
    if (!fs::exists(indexPath)) return packages;
    std::ifstream in(indexPath, std::ios::binary);
    if (!in) return packages;
    std::ostringstream contents;
    contents << in.rdbuf();
    if (!parsePackageIndex(contents.str(), packages)) {
        Console::errormsg("REPOSITORY_ERROR", "Module index is invalid JSON: " + indexPath.string());
        packages.clear();
        return packages;
    }
    if (!repositoryUrl.empty()) {
        const auto baseEnd = repositoryUrl.find_last_of('/');
        const std::string base = baseEnd == std::string::npos ?
            repositoryUrl : repositoryUrl.substr(0, baseEnd + 1);
        for (auto& package : packages) {
            if (package.url.find("://") == std::string::npos && !base.empty()) {
                package.url = base + package.url;
            }
        }
    } else {
        for (auto& package : packages) {
            if (package.url.find("://") == std::string::npos) {
                package.url = "file://" + (packageDataDirectory() / package.url).string();
            }
        }
    }
    std::sort(packages.begin(), packages.end(), [](const PackageInfo& left, const PackageInfo& right) {
        const std::string leftName = toLower(left.name);
        const std::string rightName = toLower(right.name);
        if (leftName != rightName) return leftName < rightName;
        if (left.name != right.name) return left.name < right.name;
        if (left.version != right.version) return left.version < right.version;
        return left.url < right.url;
    });
    return packages;
}

static std::vector<std::string> loadInstalledPackages() {
    std::vector<std::string> installed;
    fs::path installedPath = JojoPaths::installedModulesDirectory() / "installed_modules.txt";
    std::ifstream in(installedPath);
    if (!in) {
        return installed;
    }
    std::string line;
    while (std::getline(in, line)) {
        line = trim(line);
        if (!line.empty()) {
            installed.push_back(line);
        }
    }
    return installed;
}

static bool saveInstalledPackages(const std::vector<std::string>& installed) {
    fs::path installedPath = JojoPaths::installedModulesDirectory() / "installed_modules.txt";
    std::error_code error;
    fs::create_directories(installedPath.parent_path(), error);
    if (error) return false;
    std::ofstream out(installedPath, std::ios::trunc);
    if (!out) {
        return false;
    }
    for (const auto& item : installed) {
        out << item << "\n";
    }
    return true;
}

static bool isAlreadyInstalled(const std::vector<std::string>& installed, const std::string& name) {
    return std::find(installed.begin(), installed.end(), name) != installed.end();
}

static std::string toLower(const std::string& value) {
    std::string result(value);
    std::transform(result.begin(), result.end(), result.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return result;
}

static std::vector<std::string> tokenize(const std::string& line) {
    std::vector<std::string> tokens;
    std::string current;
    bool inQuotes = false;
    char quoteChar = 0;
    for (size_t i = 0; i < line.size(); ++i) {
        const char ch = line[i];
        if (ch == '\\' && i + 1 < line.size() &&
            (line[i + 1] == '"' || line[i + 1] == '\'' || line[i + 1] == '\\')) {
            current.push_back(line[++i]);
            continue;
        }
        if (inQuotes) {
            if (ch == quoteChar) {
                inQuotes = false;
                tokens.push_back(current);
                current.clear();
            } else {
                current.push_back(ch);
            }
            continue;
        }
        if (ch == '"' || ch == '\'') {
            inQuotes = true;
            quoteChar = ch;
            continue;
        }
        if (std::isspace(static_cast<unsigned char>(ch))) {
            if (!current.empty()) {
                tokens.push_back(current);
                current.clear();
            }
            continue;
        }
        current.push_back(ch);
    }
    if (!current.empty()) {
        tokens.push_back(current);
    }
    return tokens;
}

static fs::path resolvePackageSource(const std::string& url) {
    if (url.rfind("file://", 0) == 0) {
        std::string pathPart = url.substr(7);
        if (pathPart.rfind("./", 0) == 0 || pathPart.rfind(".\\", 0) == 0) {
            return fs::weakly_canonical(fs::current_path() / pathPart.substr(2));
        }
        return fs::weakly_canonical(pathPart);
    }
    if (url.rfind("http://", 0) == 0 || url.rfind("https://", 0) == 0) {
        return fs::path();
    }
    return fs::weakly_canonical(fs::current_path() / url);
}

static bool downloadFile(const std::string& url, const fs::path& targetPath) {
    if (url.rfind("file://", 0) == 0 || (!url.empty() && url.find("://") == std::string::npos)) {
        fs::path source = resolvePackageSource(url);
        if (!fs::exists(source)) {
            return false;
        }
        try {
            fs::create_directories(targetPath.parent_path());
            fs::copy_file(source, targetPath, fs::copy_options::overwrite_existing);
            return true;
        } catch (...) {
            return false;
        }
    }

#ifdef _WIN32
    using URLDownloadToFileAFunc = HRESULT(WINAPI*)(LPUNKNOWN, LPCSTR, LPCSTR, DWORD, void*);
    HMODULE hUrlmon = LoadLibraryA("urlmon.dll");
    if (!hUrlmon) {
        return false;
    }
    auto dllFunc = reinterpret_cast<URLDownloadToFileAFunc>(GetProcAddress(hUrlmon, "URLDownloadToFileA"));
    if (!dllFunc) {
        FreeLibrary(hUrlmon);
        return false;
    }
    HRESULT hr = dllFunc(nullptr, url.c_str(), targetPath.string().c_str(), 0, nullptr);
    FreeLibrary(hUrlmon);
    return SUCCEEDED(hr);
#else
    (void)url;
    (void)targetPath;
    return false;
#endif
}

static std::string filenameFromUrl(const std::string& url, const std::string& name, const std::string& version) {
    (void)url;
    auto safePart = [](const std::string& value) {
        std::string safe;
        for (unsigned char character : value) {
            if (std::isalnum(character) || character == '-' || character == '_' || character == '.') {
                safe += static_cast<char>(character);
            }
        }
        return safe;
    };
    return safePart(name) + "-" + safePart(version) + ".pkg";
}

void InstalatorTool::listAvailable() const {
    auto packages = loadPackageIndex();
    auto installed = loadInstalledPackages();
    Console::println("Available packages:");
    if (packages.empty()) {
        Console::println("  No packages found. Configure a repository with 'repo set <URL>'.");
        return;
    }
    for (size_t index = 0; index < packages.size(); ++index) {
        const auto& pkg = packages[index];
        Console::print("  #" + std::to_string(index + 1) + " " + pkg.name + " @ " + pkg.version + " - ");
        Console::print(pkg.description.empty() ? "No description." : pkg.description);
        if (isAlreadyInstalled(installed, pkg.name)) {
            Console::print(" [installed]");
        }
        Console::println("");
    }
}

void InstalatorTool::listInstalled() const {
    auto installed = loadInstalledPackages();
    Console::println("Installed packages:");
    if (installed.empty()) {
        Console::println("  (none)");
        return;
    }
    for (const auto& pkg : installed) {
        Console::println("  " + pkg);
    }
}

void InstalatorTool::search(const std::string& filter) const {
    auto packages = loadPackageIndex();
    if (packages.empty()) {
        Console::println("No package repository available.");
        return;
    }
    std::string query = toLower(filter);
    bool found = false;
    for (size_t index = 0; index < packages.size(); ++index) {
        const auto& pkg = packages[index];
        if (toLower(pkg.name).find(query) != std::string::npos || toLower(pkg.description).find(query) != std::string::npos) {
            Console::println("  #" + std::to_string(index + 1) + " " + pkg.name + " @ " + pkg.version + " - " + pkg.description);
            found = true;
        }
    }
    if (!found) {
        Console::println("No packages matched '" + filter + "'.");
    }
}

void InstalatorTool::showInfo(const std::string& package) const {
    auto packages = loadPackageIndex();
    for (const auto& pkg : packages) {
        if (pkg.name == package) {
            Console::println("Name: " + pkg.name);
            Console::println("Version: " + pkg.version);
            Console::println("URL: " + pkg.url);
            Console::println("Description: " + pkg.description);
            if (!pkg.entry.empty()) {
                Console::println("Entry: " + pkg.entry);
            }
            return;
        }
    }
    Console::errormsg("NO_PACKAGE", "Package '" + package + "' not found in repository.");
}

void InstalatorTool::configureRepository(const std::vector<std::string>& args) const {
    if (g_kernel && !g_kernel->canAccessRootArea()) {
        Console::errormsg("ACCES_DENIED", "Changing the module repository requires root/admin rights.");
        return;
    }
    if (args.empty() || toLower(args[0]) == "show") {
        std::ifstream configured(JojoPaths::moduleRepositoryUrl());
        std::string url;
        if (configured && std::getline(configured, url) && !trim(url).empty()) {
            Console::println("Module index: " + trim(url));
        } else {
            Console::println("No remote module index configured.");
            Console::println("Start package_server.py, then run: repo set http://127.0.0.1:8080/index.json");
        }
        return;
    }
    if (args.size() != 2 || toLower(args[0]) != "set") {
        Console::errormsg("MISSING_ACTION", "Usage: repo show | repo set <index-url-or-GitHub-repository-url>");
        return;
    }

    std::string url = trim(args[1]);
    constexpr const char* githubPrefix = "https://github.com/";
    if (url.rfind(githubPrefix, 0) == 0) {
        std::string repositoryPath = url.substr(std::char_traits<char>::length(githubPrefix));
        while (!repositoryPath.empty() && repositoryPath.back() == '/') repositoryPath.pop_back();
        if (repositoryPath.size() >= 4 &&
            repositoryPath.substr(repositoryPath.size() - 4) == ".git") repositoryPath.resize(repositoryPath.size() - 4);
        const auto treeMarker = repositoryPath.find("/tree/");
        if (treeMarker == std::string::npos) {
            url = "https://raw.githubusercontent.com/" + repositoryPath + "/main/index.json";
        } else {
            const std::string ownerAndRepo = repositoryPath.substr(0, treeMarker);
            const std::string branchAndPath = repositoryPath.substr(treeMarker + 6);
            const auto branchEnd = branchAndPath.find('/');
            const std::string branch = branchAndPath.substr(0, branchEnd);
            const std::string subdirectory = branchEnd == std::string::npos ? "" : branchAndPath.substr(branchEnd + 1);
            url = "https://raw.githubusercontent.com/" + ownerAndRepo + "/" + branch + "/";
            if (!subdirectory.empty()) url += subdirectory + "/";
            url += "index.json";
        }
    }
    if (url.rfind("https://", 0) != 0 && url.rfind("http://", 0) != 0) {
        Console::errormsg("INVALID_TARGET", "Repository URL must use HTTPS or HTTP.");
        return;
    }

    const auto repositoryFile = JojoPaths::moduleRepositoryUrl();
    std::error_code error;
    fs::create_directories(repositoryFile.parent_path(), error);
    if (error) {
        Console::errormsg("IO_ERROR", "Could not create modules directory: " + error.message());
        return;
    }
    std::ofstream output(repositoryFile, std::ios::trunc);
    if (!output) {
        Console::errormsg("IO_ERROR", "Could not save module repository URL.");
        return;
    }
    output << url << "\n";
    output.close();
    fs::remove(JojoPaths::moduleCacheDirectory() / "packages.json", error);
    Console::println("Module repository set to " + url);
}

void InstalatorTool::install(const std::vector<std::string>& args) {
    if (g_kernel && !g_kernel->canAccessRootArea()) {
        Console::errormsg("ACCES_DENIED", "Package installation requires root/admin rights.");
        return;
    }
    if (args.size() != 1) {
        Console::println("Usage: install <name|#index>");
        return;
    }

    const std::string selector = args[0];
    auto packages = loadPackageIndex();
    const PackageInfo* selected = nullptr;
    if (!selector.empty() && selector.front() == '#') {
        const std::string indexText = selector.substr(1);
        if (indexText.empty() || !std::all_of(indexText.begin(), indexText.end(),
            [](unsigned char character) { return std::isdigit(character); })) {
            Console::errormsg("INVALID_TARGET", "Use a positive catalog index such as '#2'.");
            return;
        }
        unsigned long long index = 0;
        try {
            size_t consumed = 0;
            index = std::stoull(indexText, &consumed);
            if (consumed != indexText.size()) {
                Console::errormsg("INVALID_TARGET", "Catalog index must be a positive integer.");
                return;
            }
        } catch (const std::exception&) {
            Console::errormsg("INVALID_TARGET", "Catalog index must be a positive integer.");
            return;
        }
        if (index == 0 || index > packages.size()) {
            Console::errormsg("INVALID_TARGET", "Catalog index is out of range; run 'list' to see available indexes.");
            return;
        }
        selected = &packages[static_cast<size_t>(index - 1)];
    } else {
        const std::string packageName = toLower(selector);
        for (const auto& pkg : packages) {
            if (toLower(pkg.name) == packageName) {
                selected = &pkg;
                break;
            }
        }
        if (!selected) {
            Console::errormsg("NO_PACKAGE", "Package '" + packageName + "' not found in repository.");
            return;
        }
    }
    const std::string packageName = toLower(selected->name);
    auto installed = loadInstalledPackages();
    if (isAlreadyInstalled(installed, packageName)) {
        Console::println("Package '" + packageName + "' is already installed.");
        return;
    }
    if (!std::all_of(selected->name.begin(), selected->name.end(), [](unsigned char character) {
        return std::isalnum(character) || character == '-' || character == '_';
    })) {
        Console::errormsg("INVALID_PACKAGE", "Package name contains unsafe characters.");
        return;
    }
    const std::string moduleName = toLower(selected->entry.empty() ? selected->name : selected->entry);
    if (toLower(moduleName) != toLower(selected->name)) {
        Console::errormsg("INVALID_PACKAGE", "Package name must match its module manifest name.");
        return;
    }

    Console::println("Preparing installation of '" + selected->name + "'...");
    fs::path packageDir = JojoPaths::installedModulesDirectory();
    std::error_code directoryError;
    fs::create_directories(packageDir, directoryError);
    if (directoryError) {
        Console::errormsg("IO_ERROR", "Could not create module directory: " + directoryError.message());
        return;
    }
    const std::string filename = filenameFromUrl(selected->url, selected->name, selected->version);
    fs::path destination = packageDir / filename;

    Console::println("Downloading package from " + selected->url + "...");
    if (!downloadFile(selected->url, destination)) {
        Console::errormsg("DOWNLOAD_FAILED", "Failed to download package from " + selected->url);
        fs::remove(destination, directoryError);
        return;
    }

    if (!g_kernel || !g_kernel->loadModulePackage(destination.string())) {
        Console::errormsg("INVALID_PACKAGE", "Package has no valid module manifest or its commands conflict.");
        fs::remove(destination);
        return;
    }

    installed.push_back(moduleName);
    if (!saveInstalledPackages(installed)) {
        g_kernel->unloadModulePackage(moduleName);
        Console::errormsg("IO_ERROR", "Failed to record installed package metadata.");
        return;
    }

    Console::println("Package '" + selected->name + "' installed to " + destination.string() + ".");
}

void InstalatorTool::uninstall(const std::string& package) {
    if (g_kernel && !g_kernel->canAccessRootArea()) {
        Console::errormsg("ACCES_DENIED", "Package removal requires root/admin rights.");
        return;
    }
    const std::string moduleName = toLower(package);
    if (moduleName.empty()) {
        Console::println("Usage: uninstall <package>");
        return;
    }

    auto installed = loadInstalledPackages();
    if (!isAlreadyInstalled(installed, moduleName)) {
        if (g_kernel && g_kernel->unloadModulePackage(moduleName)) {
            Console::println("Module unloaded: " + moduleName);
            return;
        }
        Console::errormsg("NO_PACKAGE", "Package '" + moduleName + "' is not installed.");
        return;
    }

    const auto previousInstalled = installed;
    installed.erase(std::remove(installed.begin(), installed.end(), moduleName), installed.end());
    if (!saveInstalledPackages(installed)) {
        Console::errormsg("IO_ERROR", "Failed to update installed packages list.");
        return;
    }

    if (g_kernel && !g_kernel->unloadModulePackage(moduleName)) {
        if (!saveInstalledPackages(previousInstalled)) {
            Console::errormsg("IO_ERROR", "Module remains installed and installed-package state could not be restored.");
            return;
        }
        Console::errormsg("MODULE_ERROR", "Module could not be unloaded; the installed package was retained.");
        return;
    }
    if (!g_kernel) {
        const fs::path packageDirectory = JojoPaths::installedModulesDirectory();
        for (const auto& entry : fs::directory_iterator(packageDirectory)) {
            if (!entry.is_regular_file() || entry.path().extension() != ".pkg") continue;
            std::ifstream manifest(entry.path());
            std::string line;
            if (std::getline(manifest, line) && toLower(trim(line)) == "module " + moduleName) {
                std::error_code error;
                if (!fs::remove(entry.path(), error) || error) {
                    saveInstalledPackages(previousInstalled);
                    Console::errormsg("IO_ERROR", "Could not remove module package: " + error.message());
                    return;
                }
                break;
            }
        }
    }
    Console::println("Package '" + moduleName + "' has been uninstalled.");
}

void InstalatorTool::run() {
    Console::titlebar("Instalator");
    Console::println("Welcome to the Instalator Tool. Type 'help' for commands.");
    std::string input;
    while (true) {
        Console::print("instalator> ");
        std::getline(std::cin, input);
        if (input.empty()) {
            continue;
        }

        auto tokens = tokenize(input);
        if (tokens.empty()) {
            continue;
        }

        std::string command = toLower(tokens[0]);
        if (command == "exit") {
            break;
        }
        if (command == "help") {
            Console::println("Available commands:");
            Console::println("  list - List available repository packages");
            Console::println("  list installed - Show installed packages");
            Console::println("  search <term> - Search available packages");
            Console::println("  info <package> - Show package details");
            Console::println("  repo show|set <URL> - Configure the module index");
            Console::println("  install <name|#index> - Install by package name or catalog index");
            Console::println("  uninstall <package> - Remove an installed package");
            Console::println("  exit - Exit the installer");
            continue;
        }
        if (command == "list") {
            if (tokens.size() > 1 && toLower(tokens[1]) == "installed") {
                listInstalled();
            } else {
                listAvailable();
            }
            continue;
        }
        if (command == "search") {
            if (tokens.size() < 2) {
                Console::println("Usage: search <term>");
                continue;
            }
            search(tokens[1]);
            continue;
        }
        if (command == "info") {
            if (tokens.size() < 2) {
                Console::println("Usage: info <package>");
                continue;
            }
            if (command == "repo" || command == "repository") {
                configureRepository(std::vector<std::string>(tokens.begin() + 1, tokens.end()));
                continue;
            }
            showInfo(tokens[1]);
            continue;
        }
        if (command == "install") {
            install(std::vector<std::string>(tokens.begin() + 1, tokens.end()));
            continue;
        }
        if (command == "uninstall") {
            if (tokens.size() < 2) {
                Console::println("Usage: uninstall <package>");
                continue;
            }
            uninstall(tokens[1]);
            continue;
        }

        Console::errormsg("UNKNOWN_COMMAND", "Type 'help' for available commands.");
    }
}

void InstalatorTool::registerCommands(Kernel* kernel) {
    if (!kernel) return;
    kernel->addCommand("instalator", [this](const Command&){ this->run(); }, SystemState::GUEST);
    kernel->addCommand("install", [this](const Command& cmd){ this->install(cmd.args); }, SystemState::GUEST, true, "package-manager");
    kernel->addCommand("uninstall", [this](const Command& cmd){ if (cmd.args.empty()) { Console::println("Usage: uninstall <package>"); return; } this->uninstall(cmd.args[0]); }, SystemState::GUEST, true, "package-manager");
    kernel->addCommand("list", [this](const Command& cmd){ if (!cmd.args.empty() && toLower(cmd.args[0]) == "installed") { this->listInstalled(); } else { this->listAvailable(); } }, SystemState::GUEST);
    kernel->addCommand("search", [this](const Command& cmd){ if (cmd.args.empty()) { Console::println("Usage: search <term>"); return; } this->search(cmd.args[0]); }, SystemState::GUEST);
    kernel->addCommand("info", [this](const Command& cmd){ if (cmd.args.empty()) { Console::println("Usage: info <package>"); return; } this->showInfo(cmd.args[0]); }, SystemState::GUEST);
    kernel->addCommand("repo", [this](const Command& cmd){ this->configureRepository(cmd.args); }, SystemState::GUEST, true, "package-manager");
}
