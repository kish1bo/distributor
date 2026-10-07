#include "filesystem.h"
#include "console.h"
#include "kernel.h"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <iostream>
#include <set>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#endif

namespace {
    std::string toLowerCopy(std::string input) {
        std::transform(input.begin(), input.end(), input.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return input;
    }

    std::string trimWhitespace(std::string value) {
        const auto first = value.find_first_not_of(" \t\r\n");
        if (first == std::string::npos) return {};
        const auto last = value.find_last_not_of(" \t\r\n");
        return value.substr(first, last - first + 1);
    }

#ifdef _WIN32
    std::string quoteWindowsArgument(const std::string& argument) {
        std::string quoted = "\"";
        size_t backslashes = 0;
        for (char character : argument) {
            if (character == '\\') {
                ++backslashes;
            } else if (character == '"') {
                quoted.append(backslashes * 2 + 1, '\\');
                quoted += '"';
                backslashes = 0;
            } else {
                quoted.append(backslashes, '\\');
                backslashes = 0;
                quoted += character;
            }
        }
        quoted.append(backslashes * 2, '\\');
        quoted += '"';
        return quoted;
    }
#endif
}

FileSystem::FileSystem() {
    kernel = nullptr;
    root = detectRoot();
    cage = root / "jojo";

    fs::create_directories(cage);
}

FileSystem::FileSystem(Kernel* kernel) : FileSystem() {
    this->kernel = kernel;
    syncToPermissions();
}

fs::path FileSystem::detectRoot() const {
    fs::path cwd = fs::current_path();
    if (fs::exists(cwd / "src") && fs::exists(cwd / "build.bat")) {
        return fs::weakly_canonical(cwd);
    }
    if (fs::exists(cwd / "jojo" / "src") && fs::exists(cwd / "jojo" / "build.bat")) {
        return fs::weakly_canonical(cwd / "jojo");
    }
    return fs::weakly_canonical(cwd);
}

bool FileSystem::canAccessRootArea() const {
    return kernel && kernel->canAccessRootArea();
}

bool FileSystem::isLoggedIn() const {
    return kernel && kernel->getSystemState() != SystemState::LOGGED_OUT;
}

fs::path FileSystem::activeBoundary() const {
    return canAccessRootArea() ? root : cage;
}

bool FileSystem::isInsideBoundary(const fs::path& path, const fs::path& boundary) const {
    std::string pathStr = toLowerCopy(fs::weakly_canonical(path).lexically_normal().string());
    std::string boundaryStr = toLowerCopy(fs::weakly_canonical(boundary).lexically_normal().string());

    if (pathStr == boundaryStr) {
        return true;
    }

    if (pathStr.size() <= boundaryStr.size()) {
        return false;
    }

    if (pathStr.compare(0, boundaryStr.size(), boundaryStr) != 0) {
        return false;
    }

    char next = pathStr[boundaryStr.size()];
    return next == '\\' || next == '/';
}

fs::path FileSystem::resolvePath(const std::string& input) const {
    fs::path boundary = activeBoundary();
    if (input.empty() || input == ".") {
        return fs::weakly_canonical(current);
    }

    if (input == "/") {
        return fs::weakly_canonical(boundary);
    }

    fs::path raw(input);
    fs::path candidate;
    if (!input.empty() && (input[0] == '/' || input[0] == '\\')) {
        candidate = boundary / raw.relative_path();
    } else if (raw.is_absolute()) {
        candidate = raw;
    } else {
        candidate = current / raw;
    }
    return fs::weakly_canonical(candidate);
}

std::string FileSystem::extensionFromFormat(const std::string& format) const {
    if (format == "--txt") return ".txt";
    if (format == "--json") return ".json";
    if (format == "--csv") return ".csv";
    if (format == "--xml") return ".xml";
    if (format == "--md") return ".md";
    if (format == "--log") return ".log";
    return "";
}

std::string FileSystem::defaultContentForExtension(const std::string& extension) const {
    if (extension == ".json") {
        return "{\n  \"key\": \"value\"\n}\n";
    }
    if (extension == ".csv") {
        return "column1,column2\nvalue1,value2\n";
    }
    if (extension == ".xml") {
        return "<root>\n  <item>value</item>\n</root>\n";
    }
    return "";
}

void FileSystem::syncToPermissions() {
    fs::path boundary = activeBoundary();
    if (!fs::exists(current) || !fs::is_directory(current) || !isInsideBoundary(current, boundary)) {
        current = boundary;
    }
}

std::string FileSystem::currentPathLabel() const {
    const fs::path boundary = activeBoundary();
    const std::string relative = fs::relative(current, boundary).generic_string();
    return relative.empty() || relative == "." ? "/" : "/" + relative;
}

void FileSystem::registerCommands(Kernel* kernel) {
    if (!kernel) return;
    // register filesystem related commands; require logged-in user
    kernel->addCommand("where", [this](const Command& cmd) {
        if (cmd.args.empty()) {
            this->pwd();
            return;
        }
        std::string query = cmd.args[0];
        for (size_t index = 1; index < cmd.args.size(); ++index) query += " " + cmd.args[index];
        this->find(query);
    }, SystemState::GUEST);

    kernel->addCommand("ls", [this](const Command&){ this->ls(); }, SystemState::GUEST);
    kernel->addCommand("mkdir", [this](const Command& cmd){ this->mkdir(cmd.args.empty() ? "" : cmd.args[0]); }, SystemState::GUEST);
    kernel->addCommand("mkfile", [this](const Command& cmd){ std::string name = cmd.args.empty() ? "" : cmd.args[0]; std::string fmt = cmd.args.size() > 1 ? cmd.args[1] : ""; this->mkfile(name, fmt); }, SystemState::GUEST);
    kernel->addCommand("mktxt", [this](const Command& cmd){ this->mkfile(cmd.args.empty() ? "" : cmd.args[0], "--txt"); }, SystemState::GUEST);
    kernel->addCommand("mkjson", [this](const Command& cmd){ this->mkfile(cmd.args.empty() ? "" : cmd.args[0], "--json"); }, SystemState::GUEST);
    kernel->addCommand("mkcsv", [this](const Command& cmd){ this->mkfile(cmd.args.empty() ? "" : cmd.args[0], "--csv"); }, SystemState::GUEST);
    kernel->addCommand("mkxml", [this](const Command& cmd){ this->mkfile(cmd.args.empty() ? "" : cmd.args[0], "--xml"); }, SystemState::GUEST);
    kernel->addCommand("mkmd", [this](const Command& cmd){ this->mkfile(cmd.args.empty() ? "" : cmd.args[0], "--md"); }, SystemState::GUEST);
    kernel->addCommand("cd", [this](const Command& cmd){ this->cd(cmd.args.empty() ? "/" : cmd.args[0]); }, SystemState::GUEST);
    kernel->addCommand("rm", [this](const Command& cmd){ this->rm(cmd.args.empty() ? "" : cmd.args[0]); }, SystemState::GUEST);
    kernel->addCommand("rmdir", [this](const Command& cmd){ this->rmdir(cmd.args.empty() ? "" : cmd.args[0]); }, SystemState::GUEST);
    kernel->addCommand("read", [this](const Command& cmd){ this->readFile(cmd.args.empty() ? "" : cmd.args[0]); }, SystemState::GUEST);
    kernel->addCommand("write", [this](const Command& cmd){ if (cmd.args.size() < 2) { Console::errormsg("MISSING_ACTION","WRITE: file text required"); return; } std::string text; for (size_t i=1;i<cmd.args.size();++i){ if (i>1) text += " "; text += cmd.args[i]; } this->writeFile(cmd.args[0], text, false); }, SystemState::GUEST);
    kernel->addCommand("append", [this](const Command& cmd){ if (cmd.args.size() < 2) { Console::errormsg("MISSING_ACTION","APPEND: file text required"); return; } std::string text; for (size_t i=1;i<cmd.args.size();++i){ if (i>1) text += " "; text += cmd.args[i]; } this->writeFile(cmd.args[0], text, true); }, SystemState::GUEST);
    kernel->addCommand("git", [this](const Command& cmd) {
        if (cmd.args.empty() || toLowerCopy(cmd.args[0]) != "clone" || cmd.args.size() < 2 || cmd.args.size() > 3) {
            Console::errormsg("MISSING_ACTION", "Usage: git clone <repository-url> [directory]");
            return;
        }
        this->cloneRepository(cmd.args[1], cmd.args.size() == 3 ? cmd.args[2] : "");
    }, SystemState::GUEST, false, "git");
}

bool FileSystem::cloneRepository(const std::string& url, const std::string& destination) {
    if (!isLoggedIn()) {
        Console::errormsg("ACCES_DENIED", "GIT: login is required");
        return false;
    }

    const bool supportedUrl = url.rfind("https://", 0) == 0 ||
        url.rfind("http://", 0) == 0 || url.rfind("ssh://", 0) == 0 ||
        url.rfind("git://", 0) == 0 || url.rfind("file://", 0) == 0 ||
        (url.rfind("git@", 0) == 0 && url.find(':') != std::string::npos);
    if (!supportedUrl || url.size() <= 7 || url[0] == '-' ||
        url.find_first_of("\r\n") != std::string::npos) {
        Console::errormsg("INVALID_TARGET", "GIT: provide a valid HTTPS, SSH, Git, or file repository URL");
        return false;
    }

    std::string directoryName = destination;
    if (directoryName.empty()) {
        std::string repository = url;
        const size_t suffix = repository.find_first_of("?#");
        if (suffix != std::string::npos) repository.resize(suffix);
        const size_t separator = repository.find_last_of("/:");
        directoryName = separator == std::string::npos ? repository : repository.substr(separator + 1);
        if (directoryName.size() > 4 &&
            toLowerCopy(directoryName.substr(directoryName.size() - 4)) == ".git") {
            directoryName.resize(directoryName.size() - 4);
        }
    }
    if (directoryName.empty()) {
        Console::errormsg("MISSING_ACTION", "GIT: could not determine destination directory");
        return false;
    }

    syncToPermissions();
    const fs::path target = resolvePath(directoryName);
    if (!isInsideBoundary(target, activeBoundary())) {
        Console::errormsg("ACCES_DENIED", "GIT: destination is outside the accessible filesystem");
        return false;
    }
    if (fs::exists(target)) {
        Console::errormsg("ALREADY_EXISTS", "GIT: destination already exists");
        return false;
    }

#ifdef _WIN32
    char gitPath[MAX_PATH] = {};
    const DWORD gitPathLength = SearchPathA(nullptr, "git.exe", nullptr,
        static_cast<DWORD>(sizeof(gitPath)), gitPath, nullptr);
    if (gitPathLength == 0 || gitPathLength >= sizeof(gitPath)) {
        Console::errormsg("GIT_ERROR", "GIT: could not find git.exe; install Git and add it to PATH");
        return false;
    }

    const std::string executablePath(gitPath, gitPathLength);
    const std::string commandLine = quoteWindowsArgument(executablePath) + " clone -- " + quoteWindowsArgument(url) +
        " " + quoteWindowsArgument(target.string());
    std::vector<char> mutableCommand(commandLine.begin(), commandLine.end());
    mutableCommand.push_back('\0');
    STARTUPINFOA startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessA(executablePath.c_str(), mutableCommand.data(), nullptr, nullptr, TRUE, 0,
        nullptr, current.string().c_str(), &startup, &process)) {
        Console::errormsg("GIT_ERROR", "GIT: could not start git.exe (Windows error " +
            std::to_string(GetLastError()) + ")");
        return false;
    }

    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD exitCode = 1;
    const BOOL gotExitCode = GetExitCodeProcess(process.hProcess, &exitCode);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    if (!gotExitCode || exitCode != 0) {
        Console::errormsg("GIT_ERROR", "GIT: clone failed; verify the URL, network access, and credentials");
        return false;
    }
    Console::println("Repository cloned to " + fs::relative(target, activeBoundary()).generic_string());
    return true;
#else
    Console::errormsg("GIT_ERROR", "GIT: repository cloning is currently supported on Windows builds");
    return false;
#endif
}

fs::path FileSystem::hiddenMetadataPath() const {
    return activeBoundary() / ".jojo_hidden";
}

bool FileSystem::isHidden(const fs::path& target) const {
    std::ifstream in(hiddenMetadataPath());
    if (!in) return false;
    fs::path relative = fs::relative(fs::weakly_canonical(target), activeBoundary());
    std::string wanted = relative.generic_string();
    std::string line;
    while (std::getline(in, line)) {
        line = trimWhitespace(line);
        if (line == wanted || (wanted.size() > line.size() &&
            wanted.compare(0, line.size(), line) == 0 && wanted[line.size()] == '/')) return true;
    }
    return false;
}

bool FileSystem::setHidden(const std::string& target, bool hidden, std::string& error) {
    if (!isLoggedIn()) { error = "NANO: access denied"; return false; }
    if (target.empty()) { error = "NANO: file name required"; return false; }
    syncToPermissions();
    fs::path targetPath = resolvePath(target);
    if (!isInsideBoundary(targetPath, activeBoundary())) { error = "NANO: access denied"; return false; }
    if (!fs::exists(targetPath)) { error = "NANO: file not found"; return false; }
    if (targetPath.filename() == ".jojo_hidden") { error = "NANO: invalid hidden target"; return false; }

    fs::path metadata = hiddenMetadataPath();
    std::set<std::string> entries;
    std::ifstream in(metadata);
    std::string line;
    while (std::getline(in, line)) {
        line = trimWhitespace(line);
        if (!line.empty()) entries.insert(line);
    }
    std::string relative = fs::relative(targetPath, activeBoundary()).generic_string();
    if (hidden) entries.insert(relative);
    else entries.erase(relative);

    std::ofstream out(metadata, std::ios::trunc);
    if (!out) { error = "NANO: cannot update hidden metadata"; return false; }
    for (const auto& entry : entries) out << entry << "\n";
    return true;
}

void FileSystem::find(const std::string& query) {
    if (!isLoggedIn()) {
        Console::errormsg("ACCES_DENIED", "WHERE: access denied");
        return;
    }
    syncToPermissions();
    std::string needle = toLowerCopy(query);
    Console::println("\033[1;36m+---------------- WHERE ----------------+\033[0m");
    Console::println("\033[1;36m| Search: \033[0m" + (query.empty() ? "*" : query));
    Console::println("\033[1;36m+---------------------------------------+\033[0m");

    size_t count = 0;
    fs::path boundary = activeBoundary();
    try {
        for (const auto& entry : fs::recursive_directory_iterator(boundary)) {
            if (isHidden(entry.path()) || entry.path().filename() == ".jojo_hidden") continue;
            std::string name = toLowerCopy(entry.path().filename().string());
            if (!needle.empty() && needle != "." && name.find(needle) == std::string::npos) continue;
            std::string relative = fs::relative(entry.path(), boundary).generic_string();
            Console::println(std::string("  \033[33m") +
                (entry.is_directory() ? "DIR " : "FILE") +
                "\033[0m  " + relative);
            ++count;
        }
    } catch (const fs::filesystem_error&) {
        Console::errormsg("IO_ERROR", "WHERE: could not scan the filesystem");
        return;
    }
    if (count == 0) Console::println("  \033[90mNo matching entries.\033[0m");
    Console::println("\033[1;36m+---------------------------------------+\033[0m");
    Console::println("Found: " + std::to_string(count));
}

void FileSystem::pwd(const std::string& path) {
    if (!isLoggedIn()) {
        Console::errormsg("MISSING_ACTION", "PWD: access denied");
        return;
    }
    syncToPermissions();

    fs::path boundary = activeBoundary();
    fs::path visible = current;
    if (path == "..") {
        visible = fs::weakly_canonical(current.parent_path());
        if (!isInsideBoundary(visible, boundary)) {
            visible = boundary;
        }
    } else if (path == "/") {
        visible = boundary;
    }

    std::string relative = fs::relative(visible, boundary).string();
    if (relative.empty() || relative == ".") {
        std::cout << "/\n";
    } else {
        std::cout << "/" << relative << "\n";
    }
}

void FileSystem::ls() {
    if (!isLoggedIn()) {
        Console::errormsg("MISSING_ACTION", "LS: access denied");
        return;
    }
    syncToPermissions();

    std::vector<std::string> entries;
    for (const auto& entry : fs::directory_iterator(current)) {
        if (entry.path().filename() == ".jojo_hidden") continue;
        entries.push_back(entry.path().filename().string());
    }
    std::sort(entries.begin(), entries.end());

    if (entries.empty()) {
        std::cout << "(empty)\n";
        return;
    }

    for (const auto& name : entries) {
        std::cout << name << "\n";
    }
}

void FileSystem::mkdir(const std::string& name) {
    if (!isLoggedIn()) {
        Console::errormsg("ACCES_DENIED", "MKDIR: access denied");
        return;
    }
    if (name.empty()) {
        Console::errormsg("MISSING_ACTION", "MKDIR: name required");
        return;
    }
    syncToPermissions();

    fs::path target = resolvePath(name);
    if (!isInsideBoundary(target, activeBoundary())) {
        Console::errormsg("ACCES_DENIED", "MKDIR: access denied");
        return;
    }
    if (fs::exists(target)) {
        Console::errormsg("ALREADY_EXISTS", "MKDIR: target already exists");
        return;
    }

    if (!fs::create_directory(target)) {
        Console::errormsg("IO_ERROR", "MKDIR: failed to create directory");
    }
}

void FileSystem::mkfile(const std::string& name, const std::string& format) {
    if (!isLoggedIn()) {
        Console::errormsg("ACCES_DENIED", "MKFILE: access denied");
        return;
    }
    if (name.empty()) {
        Console::errormsg("MISSING_ACTION", "MKFILE: name required");
        return;
    }
    syncToPermissions();

    fs::path fileName = fs::path(name);
    if (!format.empty()) {
        std::string extension = extensionFromFormat(format);
        if (extension.empty()) {
            Console::errormsg("INVALID_FORMAT", "MKFILE: use --txt|--json|--csv|--xml|--md|--log");
            return;
        }

        if (fileName.has_extension()) {
            if (toLowerCopy(fileName.extension().string()) != extension) {
                Console::errormsg("INVALID_FORMAT", "MKFILE: extension does not match format");
                return;
            }
        } else {
            fileName += extension;
        }
    } else if (!fileName.has_extension()) {
        fileName += ".txt";
    }

    fs::path targetPath = resolvePath(fileName.string());
    if (!isInsideBoundary(targetPath, activeBoundary())) {
        Console::errormsg("ACCES_DENIED", "MKFILE: access denied");
        return;
    }
    if (fs::exists(targetPath)) {
        Console::errormsg("ALREADY_EXISTS", "MKFILE: file already exists");
        return;
    }

    std::ofstream out(targetPath, std::ios::out | std::ios::trunc);
    if (!out) {
        Console::errormsg("IO_ERROR", "MKFILE: could not create file");
        return;
    }

    std::string defaultContent = defaultContentForExtension(
        toLowerCopy(targetPath.extension().string()));
    if (!defaultContent.empty()) {
        out << defaultContent;
    }
}

void FileSystem::cd(const std::string& path) {
    if (!isLoggedIn()) {
        Console::errormsg("ACCES_DENIED", "CD: access denied");
        return;
    }
    syncToPermissions();

    fs::path target = resolvePath(path.empty() ? "/" : path);
    if (!fs::exists(target) || !fs::is_directory(target)) {
        Console::errormsg("NO_DIRECTORY", "CD: no such file or directory");
        return;
    }
    if (!isInsideBoundary(target, activeBoundary())) {
        Console::errormsg("ACCES_DENIED", "CD: access denied");
        return;
    }

    current = target;
}

void FileSystem::rm(const std::string& target) {
    if (!isLoggedIn()) {
        Console::errormsg("ACCES_DENIED", "RM: access denied");
        return;
    }
    if (target.empty()) {
        Console::errormsg("MISSING_ACTION", "RM: target required");
        return;
    }
    syncToPermissions();

    fs::path targetPath = resolvePath(target);
    if (!isInsideBoundary(targetPath, activeBoundary())) {
        Console::errormsg("ACCES_DENIED", "RM: access denied");
        return;
    }
    if (!fs::exists(targetPath)) {
        Console::errormsg("NO_FILE", "RM: file not found");
        return;
    }
    if (fs::is_directory(targetPath)) {
        Console::errormsg("INVALID_TARGET", "RM: target is a directory, use rmdir");
        return;
    }

    if (!fs::remove(targetPath)) {
        Console::errormsg("IO_ERROR", "RM: remove failed");
    }
}

void FileSystem::rmdir(const std::string& dir) {
    if (!isLoggedIn()) {
        Console::errormsg("ACCES_DENIED", "RMDIR: access denied");
        return;
    }
    if (dir.empty()) {
        Console::errormsg("MISSING_ACTION", "RMDIR: directory required");
        return;
    }
    syncToPermissions();

    fs::path dirPath = resolvePath(dir);
    if (!isInsideBoundary(dirPath, activeBoundary())) {
        Console::errormsg("ACCES_DENIED", "RMDIR: access denied");
        return;
    }
    if (dirPath == activeBoundary()) {
        Console::errormsg("ACCES_DENIED", "RMDIR: cannot remove access root");
        return;
    }
    if (!fs::exists(dirPath) || !fs::is_directory(dirPath)) {
        Console::errormsg("NO_DIRECTORY", "RMDIR: directory not found");
        return;
    }

    if (fs::remove_all(dirPath) == 0) {
        Console::errormsg("IO_ERROR", "RMDIR: remove failed");
    }
}

void FileSystem::readFile(const std::string& target) {
    if (!isLoggedIn()) {
        Console::errormsg("ACCES_DENIED", "READ: access denied");
        return;
    }
    if (target.empty()) {
        Console::errormsg("MISSING_ACTION", "READ: file name required");
        return;
    }
    syncToPermissions();

    fs::path targetPath = resolvePath(target);
    if (!isInsideBoundary(targetPath, activeBoundary())) {
        Console::errormsg("ACCES_DENIED", "READ: access denied");
        return;
    }
    if (!fs::exists(targetPath) || fs::is_directory(targetPath)) {
        Console::errormsg("NO_FILE", "READ: file not found");
        return;
    }

    std::ifstream in(targetPath, std::ios::in);
    if (!in) {
        Console::errormsg("IO_ERROR", "READ: cannot open file");
        return;
    }

    std::string line;
    while (std::getline(in, line)) {
        std::cout << line << "\n";
    }
}

void FileSystem::writeFile(const std::string& target, const std::string& content, bool append) {
    if (!isLoggedIn()) {
        Console::errormsg("ACCES_DENIED", "WRITE: access denied");
        return;
    }
    if (target.empty()) {
        Console::errormsg("MISSING_ACTION", "WRITE: file name required");
        return;
    }
    if (content.empty()) {
        Console::errormsg("MISSING_ACTION", "WRITE: text required");
        return;
    }
    syncToPermissions();

    fs::path targetPath = resolvePath(target);
    if (!isInsideBoundary(targetPath, activeBoundary())) {
        Console::errormsg("ACCES_DENIED", "WRITE: access denied");
        return;
    }
    if (fs::exists(targetPath) && fs::is_directory(targetPath)) {
        Console::errormsg("INVALID_TARGET", "WRITE: target is a directory");
        return;
    }

    fs::path parent = targetPath.parent_path();
    if (!parent.empty() && !fs::exists(parent)) {
        Console::errormsg("NO_DIRECTORY", "WRITE: parent directory does not exist");
        return;
    }

    std::ios::openmode mode = std::ios::out;
    mode |= append ? std::ios::app : std::ios::trunc;
    std::ofstream out(targetPath, mode);
    if (!out) {
        Console::errormsg("IO_ERROR", "WRITE: cannot open file");
        return;
    }

    out << content << "\n";
    if (!out.good()) {
        Console::errormsg("IO_ERROR", "WRITE: write failed");
    }
}

bool FileSystem::loadText(const std::string& target, std::string& content, std::string& error) {
    if (!isLoggedIn()) { error = "NANO: access denied"; return false; }
    if (target.empty()) { error = "NANO: file name required"; return false; }
    syncToPermissions();
    fs::path targetPath = resolvePath(target);
    if (!isInsideBoundary(targetPath, activeBoundary())) { error = "NANO: access denied"; return false; }
    if (!fs::exists(targetPath)) { content.clear(); return true; }
    if (fs::is_directory(targetPath)) { error = "NANO: target is a directory"; return false; }
    std::ifstream in(targetPath, std::ios::binary);
    if (!in) { error = "NANO: cannot open file"; return false; }
    content.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return true;
}

bool FileSystem::isRegularFile(const std::string& target, std::string& error) const {
    if (!isLoggedIn()) { error = "NANO: access denied"; return false; }
    if (target.empty()) { error = "NANO: file name required"; return false; }
    const fs::path targetPath = resolvePath(target);
    if (!isInsideBoundary(targetPath, activeBoundary())) {
        error = "NANO: access denied";
        return false;
    }
    if (!fs::exists(targetPath)) {
        error = "NANO: file not found";
        return false;
    }
    if (!fs::is_regular_file(targetPath)) {
        error = "NANO: target is not a regular file";
        return false;
    }
    error.clear();
    return true;
}

bool FileSystem::saveText(const std::string& target, const std::string& content, std::string& error) {
    if (!isLoggedIn()) { error = "NANO: access denied"; return false; }
    if (target.empty()) { error = "NANO: file name required"; return false; }
    syncToPermissions();
    fs::path targetPath = resolvePath(target);
    if (!isInsideBoundary(targetPath, activeBoundary())) { error = "NANO: access denied"; return false; }
    if (fs::exists(targetPath) && fs::is_directory(targetPath)) { error = "NANO: target is a directory"; return false; }
    if (!targetPath.parent_path().empty() && !fs::exists(targetPath.parent_path())) {
        error = "NANO: parent directory does not exist";
        return false;
    }
    std::ofstream out(targetPath, std::ios::binary | std::ios::trunc);
    if (!out) { error = "NANO: cannot save file"; return false; }
    out << content;
    if (!out.good()) { error = "NANO: write failed"; return false; }
    return true;
}
