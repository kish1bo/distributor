#define UNICODE
#define _UNICODE
#include "kernel.h"
#include "console.h"
#include "filesystem.h"
#include "sysctl.h"
#include "instalator_tool.h"
#include "nano.h"
#include "script.h"
#include "network_monitor.h"
#include "jojo_paths.h"
#include <fstream>
#include <functional>
#include <algorithm>
#include <cctype>
#include <ctime>
#include <cstdlib>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>
#include <windows.h>
#include <tlhelp32.h>

namespace {
    class CoutRedirect {
    public:
        CoutRedirect() : old(std::cout.rdbuf(buffer.rdbuf())) {}
        ~CoutRedirect() { std::cout.rdbuf(old); }
        std::string str() const { return buffer.str(); }
    private:
        std::ostringstream buffer;
        std::streambuf* old;
    };

    std::string formatClock(long long seconds) {
        long long h = seconds / 3600;
        long long m = (seconds % 3600) / 60;
        long long s = seconds % 60;

        std::ostringstream out;
        out << std::setw(2) << std::setfill('0') << h << ":"
            << std::setw(2) << std::setfill('0') << m << ":"
            << std::setw(2) << std::setfill('0') << s;
        return out.str();
    }

    class SystemUptime {
    private:
        time_t programStart;
        time_t loginTime;
        bool loggedIn;

    public:
        SystemUptime()
            : programStart(time(nullptr)), loginTime(0), loggedIn(false) {}

        void onLogin() {
            loginTime = time(nullptr);
            loggedIn = true;
        }

        void onLogout() {
            loginTime = 0;
            loggedIn = false;
        }

        std::string systemUptime() const {
            long long s = static_cast<long long>(difftime(time(nullptr), programStart));
            return formatClock(s);
        }

        std::string sessionUptime() const {
            if (!loggedIn) return "00:00:00";
            long long s = static_cast<long long>(difftime(time(nullptr), loginTime));
            return formatClock(s);
        }
    
        time_t currentTime() const {
            return time(nullptr);
        }
    };

    // forward declaration: toLower is defined later in this translation unit
    std::string toLower(std::string input);

    namespace origin {
        bool multiplicationOverflows(long long left, long long right) {
            const auto minimum = std::numeric_limits<long long>::min();
            const auto maximum = std::numeric_limits<long long>::max();
            if (left > 0) {
                return right > 0 ? left > maximum / right : right < minimum / left;
            }
            if (left < 0) {
                return right > 0 ? left < minimum / right :
                    (right < 0 && left < maximum / right);
            }
            return false;
        }

        void echo(const Command& cmd) {
            if (cmd.args.empty() || cmd.args.size() > 2) {
                Console::errormsg("MISSING_ACTION", "Usage: echo <text> [count]");
                return;
            }
            int count = 1;
            if (cmd.args.size() == 2) {
                try {
                    size_t consumed = 0;
                    count = std::stoi(cmd.args[1], &consumed);
                    if (consumed != cmd.args[1].size() || count < 0 || count > 10000) {
                        throw std::out_of_range("count");
                    }
                } catch (const std::exception&) {
                    Console::errormsg("INVALID_TARGET", "ECHO: count must be an integer from 0 to 10000");
                    return;
                }
            }
            for (int index = 0; index < count; ++index) Console::println(cmd.args[0]);
        }

        void calc(const Command& cmd) {
            if (cmd.args.size() != 3) {
                Console::errormsg("MISSING_ACTION", "Usage: calc <integer> <+|-|*|/> <integer>");
                return;
            }
            try {
                size_t leftConsumed = 0;
                size_t rightConsumed = 0;
                const long long left = std::stoll(cmd.args[0], &leftConsumed);
                const long long right = std::stoll(cmd.args[2], &rightConsumed);
                if (leftConsumed != cmd.args[0].size() || rightConsumed != cmd.args[2].size()) {
                    Console::errormsg("INVALID_TARGET", "CALC: operands must be integers");
                    return;
                }
                long long result = 0;
                if (cmd.args[1] == "+") {
                    if ((right > 0 && left > std::numeric_limits<long long>::max() - right) ||
                        (right < 0 && left < std::numeric_limits<long long>::min() - right)) {
                        Console::errormsg("INVALID_TARGET", "CALC: integer overflow");
                        return;
                    }
                    result = left + right;
                } else if (cmd.args[1] == "-") {
                    if ((right < 0 && left > std::numeric_limits<long long>::max() + right) ||
                        (right > 0 && left < std::numeric_limits<long long>::min() + right)) {
                        Console::errormsg("INVALID_TARGET", "CALC: integer overflow");
                        return;
                    }
                    result = left - right;
                } else if (cmd.args[1] == "*") {
                    if (multiplicationOverflows(left, right)) {
                        Console::errormsg("INVALID_TARGET", "CALC: integer overflow");
                        return;
                    }
                    result = left * right;
                } else if (cmd.args[1] == "/") {
                    if (right == 0) {
                        Console::errormsg("INVALID_TARGET", "CALC: division by zero");
                        return;
                    }
                    if (left == std::numeric_limits<long long>::min() && right == -1) {
                        Console::errormsg("INVALID_TARGET", "CALC: integer overflow");
                        return;
                    }
                    result = left / right;
                } else {
                    Console::errormsg("INVALID_TARGET", "CALC: unsupported operator");
                    return;
                }
                Console::println("answer is " + std::to_string(result));
            } catch (const std::exception&) {
                Console::errormsg("INVALID_TARGET", "CALC: operands must be integers");
            }
        }
    }

    namespace logs{
        bool loggingAccess = true; // Set to true to enable logging, false to disable
        void log(const std::string& message) {
            if (loggingAccess) {
                try {
                        const auto logPath = JojoPaths::applicationDirectory() / "data" / "log" / "history.log";
                        std::filesystem::create_directories(logPath.parent_path());
                        std::ofstream logFile(logPath, std::ios::app);
                    if (logFile.is_open()) {
                        time_t now = time(nullptr);
                        char timeBuffer[20];
                        strftime(timeBuffer, sizeof(timeBuffer), "%Y-%m-%d %H:%M:%S", localtime(&now));
                        logFile << "[" << timeBuffer << "] " << message << "\n";
                    }
                } catch (...) {
                    // ignore logging errors
                }
            }
        }
        void logaccess(const Command& cmd) {
            if (cmd.args.empty()) {
                Console::errormsg("MISSING_ACTION", "Usage: logaccess <true|false>");
                return;
            }
            if (!g_kernel) return;
            if (!g_kernel->canAccessRootArea()) {
                Console::errormsg("ACCES_DENIED", "you don't have a permissions");
                return;
            }
            std::string v = toLower(cmd.args[0]);
            if (v == "true" || v == "1") loggingAccess = true;
            else if (v == "false" || v == "0") loggingAccess = false;
            else Console::errormsg("MISSING_ACTION", "Usage: logaccess <true|false>");
        }
    };

    std::string toLower(std::string input) {
        std::transform(input.begin(), input.end(), input.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return input;
    }

    bool endsWith(const std::string& value, const std::string& suffix) {
        if (suffix.size() > value.size()) {
            return false;
        }
        return std::equal(suffix.rbegin(), suffix.rend(), value.rbegin());
    }
}

// Global pointer to allow tools to interact with the running kernel
Kernel* g_kernel = nullptr;

    ULONGLONG fileTimeToULL(const FILETIME& ft) {
        ULARGE_INTEGER value;
        value.LowPart = ft.dwLowDateTime;
        value.HighPart = ft.dwHighDateTime;
        return value.QuadPart;
    }

    bool isProcessNameMatch(const std::string& inputName, const std::string& exeName) {
        std::string input = toLower(inputName);
        std::string exe = toLower(exeName);
        if (input == exe) {
            return true;
        }
        if (!endsWith(input, ".exe") && (input + ".exe") == exe) {
            return true;
        }
        return false;
    }

    bool queryProcessUptimeSeconds(const std::string& processName,
        long long& seconds,
        int& matchCount,
        std::string& matchedExe,
        std::string& error) {
        matchCount = 0;
        matchedExe.clear();

        HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snapshot == INVALID_HANDLE_VALUE) {
            error = "snapshot_failed";
            return false;
        }

        PROCESSENTRY32 entry;
        entry.dwSize = sizeof(entry);

        ULONGLONG oldestCreate = 0;
        int readableMatches = 0;

        if (Process32First(snapshot, &entry)) {
            do {
                std::wstring exe = entry.szExeFile;
                char exeBuffer[260];
                WideCharToMultiByte(CP_ACP, 0, exe.c_str(), -1, exeBuffer, sizeof(exeBuffer), NULL, NULL);
                std::string exeName = exeBuffer;
                if (!isProcessNameMatch(processName, exeName)) {
                    continue;
                }

                matchCount++;
                HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ProcessID);
                if (!proc) {
                    continue;
                }

                FILETIME create;
                FILETIME exit;
                FILETIME kernel;
                FILETIME user;
                if (GetProcessTimes(proc, &create, &exit, &kernel, &user)) {
                    ULONGLONG createTicks = fileTimeToULL(create);
                    if (oldestCreate == 0 || createTicks < oldestCreate) {
                        oldestCreate = createTicks;
                        matchedExe = exeName;
                    }
                    readableMatches++;
                }
                CloseHandle(proc);
            } while (Process32Next(snapshot, &entry));
        }

        CloseHandle(snapshot);

        if (matchCount == 0) {
            error = "not_found";
            return false;
        }
        if (readableMatches == 0 || oldestCreate == 0) {
            error = "access_denied";
            return false;
        }

        FILETIME now;
        GetSystemTimeAsFileTime(&now);
        ULONGLONG nowTicks = fileTimeToULL(now);
        seconds = static_cast<long long>((nowTicks - oldestCreate) / 10000000ULL);
        return true;
    }

    std::string cpuArchName(WORD arch) {
        switch (arch) {
        case PROCESSOR_ARCHITECTURE_AMD64:
            return "x64";
        case PROCESSOR_ARCHITECTURE_INTEL:
            return "x86";
        case PROCESSOR_ARCHITECTURE_ARM64:
            return "ARM64";
        default:
            return "unknown";
        }
    }

    double bytesToGiB(ULONGLONG bytes) {
        return static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0);
    }

    std::string detectWindowsVersion() {
        using RtlGetVersionFn = LONG(WINAPI*)(OSVERSIONINFOW*);
        HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
        if (ntdll) {
            auto rtlGetVersion = reinterpret_cast<RtlGetVersionFn>(
                GetProcAddress(ntdll, "RtlGetVersion"));
            if (rtlGetVersion) {
                OSVERSIONINFOW osInfo{};
                osInfo.dwOSVersionInfoSize = sizeof(osInfo);
                if (rtlGetVersion(&osInfo) == 0) {
                    std::ostringstream out;
                    out << "Windows "
                        << osInfo.dwMajorVersion << "."
                        << osInfo.dwMinorVersion
                        << " (build " << osInfo.dwBuildNumber << ")";
                    return out.str();
                }
            }
        }

        OSVERSIONINFOEXA fallback{};
        fallback.dwOSVersionInfoSize = sizeof(fallback);
        if (GetVersionExA(reinterpret_cast<OSVERSIONINFOA*>(&fallback))) {
            std::ostringstream out;
            out << "Windows "
                << fallback.dwMajorVersion << "."
                << fallback.dwMinorVersion
                << " (build " << fallback.dwBuildNumber << ")";
            return out.str();
        }

        return "Windows";
    }

Kernel::Kernel() : currentUser(nullptr), systemState(SystemState::LOGGED_OUT), moduleExecutionDepth(0) {
    environment["SHELL"] = "jojo";
    environment["TERM"] = "jojo-console";
    environment["VERSION"] = kProgramVersion;
    if (const char* path = std::getenv("PATH")) environment["PATH"] = path;
    // attempt to load persisted users; fall back to defaults
    loadUsers();
    if (users.empty()) {
        users = {
            {"roman", hashPassword("1234"), true, false},
            {"natalia", hashPassword("4321"), false, false},
            {"guest", hashPassword("guest"), false, false}
        };
        if (!saveUsers()) {
            Console::errormsg("IO_ERROR", "Could not initialize the user database");
        }
    }

    fileSystem = std::make_unique<FileSystem>(this);
    initCommands();
}

Kernel::~Kernel() = default;
Sysctl sysctl;
InstalatorTool instl;
SystemUptime uptime;
NetworkMonitor networkMonitor;

std::string Kernel::hashPassword(const std::string& password) {
    return std::to_string(std::hash<std::string>{}(password));
}

void Kernel::boot() {
    Console::titlebar("");
    if (fileSystem) {
        fileSystem->syncToPermissions();
    }
    SYSTEM_INFO sysInfo;
    GetNativeSystemInfo(&sysInfo);
    logs::log("System booted. Version: " + std::string(kProgramVersion) + ", Windows: " + detectWindowsVersion() + ", Arch: " + cpuArchName(sysInfo.wProcessorArchitecture));
    const auto installedDirectory = JojoPaths::installedModulesDirectory();
    try {
        std::filesystem::create_directories(installedDirectory);
        for (const auto& entry : std::filesystem::directory_iterator(installedDirectory)) {
            if (entry.is_regular_file() && entry.path().extension() == ".pkg" &&
                !loadModulePackage(entry.path().string())) {
                logs::log("Installed module failed to load: " + entry.path().string());
            }
        }
    } catch (const std::filesystem::filesystem_error& error) {
        logs::log("Module scan failed during boot: " + std::string(error.what()));
        Console::errormsg("MODULE_ERROR", "Could not scan installed modules: " + std::string(error.what()));
    }
    loadConfig();
}

bool Kernel::loadModulePackage(const std::string& packagePath) {
    std::ifstream input(packagePath);
    if (!input) return false;

    struct ModuleCommandDefinition {
        std::string name;
        std::string description;
        std::vector<std::string> body;
    };
    std::string moduleName;
    std::string moduleVersion = "1.0.0";
    std::string moduleDescription;
    std::vector<ModuleCommandDefinition> moduleCommands;
    ModuleCommandDefinition* currentCommand = nullptr;
    std::string line;
    while (std::getline(input, line)) {
        const auto first = line.find_first_not_of(" \t\r\n");
        if (first == std::string::npos || line[first] == '#') continue;
        const auto last = line.find_last_not_of(" \t\r\n");
        line = line.substr(first, last - first + 1);
        if (line.rfind("module ", 0) == 0) {
            moduleName = line.substr(7);
            currentCommand = nullptr;
            continue;
        }
        if (line.rfind("version ", 0) == 0) {
            moduleVersion = line.substr(8);
            currentCommand = nullptr;
            continue;
        }
        if (line.rfind("description ", 0) == 0) {
            moduleDescription = line.substr(12);
            currentCommand = nullptr;
            continue;
        }
        if (line.rfind("command ", 0) == 0) {
            std::string definition = line.substr(8);
            const auto separator = definition.find_first_of(" \t");
            ModuleCommandDefinition command;
            command.name = definition.substr(0, separator);
            if (separator != std::string::npos) {
                const auto descriptionStart = definition.find_first_not_of(" \t", separator);
                if (descriptionStart != std::string::npos) command.description = definition.substr(descriptionStart);
            }
            moduleCommands.push_back(std::move(command));
            currentCommand = &moduleCommands.back();
            continue;
        }
        if (line == "end") {
            currentCommand = nullptr;
            continue;
        }
        if (currentCommand) {
            if (line.rfind("run ", 0) == 0) line = line.substr(4);
            currentCommand->body.push_back(line);
            continue;
        }
        logs::log("Module manifest has an unknown directive: " + line);
        return false;
    }

    moduleName = toLower(moduleName);
    if (moduleName.empty() || moduleCommands.empty() || modules.count(moduleName) != 0) return false;

    std::unordered_map<std::string, bool> seenCommands;
    for (const auto& command : moduleCommands) {
        const std::string commandName = toLower(command.name);
        if (commandName.empty() || !seenCommands.emplace(commandName, true).second) return false;
        if (!std::all_of(commandName.begin(), commandName.end(), [](unsigned char character) {
            return std::isalnum(character) || character == '_' || character == '-';
        })) return false;
        const auto existing = commands.find(commandName);
        if (existing != commands.end() &&
            !(moduleName == "network-monitor" && existing->second.moduleName == moduleName)) {
            logs::log("Module '" + moduleName + "' rejected because command '" + commandName + "' is already registered.");
            return false;
        }
    }

    if (moduleName == "network-monitor") registerNetworkMonitor();
    ModuleInfo info{moduleName, moduleVersion, packagePath, {}};
    for (const auto& command : moduleCommands) {
        const std::string commandName = toLower(command.name);
        const std::string description = command.description;
        const std::vector<std::string> body = command.body;
        if (commands.find(commandName) == commands.end()) {
            addCommand(commandName, [this, moduleName, description, body](const Command& commandArgs) {
                if (body.empty()) {
                    Console::println("\033[1;32m[" + moduleName + "]\033[0m " + description);
                    return;
                }
                if (moduleExecutionDepth >= 16) {
                    Console::errormsg("MODULE_ERROR", "Maximum nested module call depth reached");
                    return;
                }
                struct InvocationGuard {
                    std::unordered_map<std::string, std::string>& environment;
                    unsigned int& depth;
                    std::unordered_map<std::string, std::string> previousEnvironment;
                    ~InvocationGuard() {
                        environment = std::move(previousEnvironment);
                        --depth;
                    }
                };
                auto savedEnvironment = environment;
                environment["MODULE_NAME"] = moduleName;
                environment["MODULE_ARGC"] = std::to_string(commandArgs.args.size());
                for (size_t index = 0; index < commandArgs.args.size(); ++index) {
                    environment["MODULE_ARG_" + std::to_string(index + 1)] = commandArgs.args[index];
                }
                std::ostringstream source;
                for (const auto& scriptLine : body) source << scriptLine << '\n';
                ++moduleExecutionDepth;
                InvocationGuard guard{environment, moduleExecutionDepth, std::move(savedEnvironment)};
                ScriptEngine script([this](const std::string& scriptLine) {
                    return executeLine(scriptLine);
                });
                std::string error;
                try {
                    if (!script.run(source.str(), error)) {
                        Console::errormsg("MODULE_ERROR", moduleName + ": " + error);
                    }
                } catch (const std::exception& exception) {
                    Console::errormsg("MODULE_ERROR", moduleName + ": " + exception.what());
                }
            }, SystemState::GUEST, false, moduleName);
        }
        info.commandNames.push_back(commandName);
    }
    modules.emplace(moduleName, std::move(info));
    logs::log("Module '" + moduleName + "' loaded (" + moduleVersion + "): " + moduleDescription);
    Console::println("\033[1;32mModule loaded: " + moduleName + " @ " + moduleVersion + "\033[0m");
    return true;
}

void Kernel::registerNetworkMonitor() {
    networkMonitor.registerCommands(this);
}

void Kernel::initCommands() {
    commands.clear();
    modules.clear();
    // core commands
    addCommand("login", [this](const Command& cmd) { cmdLogin(cmd); }, SystemState::LOGGED_OUT);
    addCommand("logout", [this](const Command& cmd) { cmdLogout(cmd); }, SystemState::GUEST);
    addCommand("help", [this](const Command& cmd) { cmdHelp(cmd); }, SystemState::LOGGED_OUT);
    addCommand("echo", origin::echo, SystemState::LOGGED_OUT);
    addCommand("calc", origin::calc, SystemState::LOGGED_OUT);
    addCommand("whoiam", [this](const Command& cmd) { cmdWhoiam(cmd); }, SystemState::GUEST);
    addCommand("passwd", [this](const Command& cmd) { cmdPasswd(cmd); }, SystemState::GUEST);
    addCommand("read", [this](const Command& cmd) { cmdRead(cmd); }, SystemState::GUEST);
    addCommand("cat", [this](const Command& cmd) { cmdRead(cmd); }, SystemState::GUEST);
    addCommand("write", [this](const Command& cmd) { cmdWrite(cmd); }, SystemState::GUEST);
    addCommand("append", [this](const Command& cmd) { cmdAppend(cmd); }, SystemState::GUEST);
    addCommand("nano", [this](const Command& cmd) { cmdNano(cmd); }, SystemState::GUEST);
    addCommand("root", [this](const Command& cmd) { cmdRoot(cmd); }, SystemState::ADMIN);
    addCommand("ps", [this](const Command& cmd) { cmdProcesses(cmd); }, SystemState::GUEST);
    addCommand("processes", [this](const Command& cmd) { cmdProcesses(cmd); }, SystemState::GUEST);
    addCommand("time", [this](const Command& cmd) { timeof(cmd); }, SystemState::GUEST);
    addCommand("jojo", [this](const Command& cmd) { cmdJojo(cmd); }, SystemState::LOGGED_OUT);
    addCommand("procctl", [this](const Command& cmd) { cmdProcctl(cmd); }, SystemState::GUEST, true);
    addCommand("logaccess", [this](const Command& cmd) {logs::logaccess(cmd);}, SystemState::GUEST, true);
    addCommand("user", [this](const Command& cmd) { cmdUser(cmd); }, SystemState::GUEST);
    addCommand("env", [this](const Command& cmd) { cmdEnv(cmd); }, SystemState::GUEST);
    addCommand("export", [this](const Command& cmd) { cmdExport(cmd); }, SystemState::GUEST);
    addCommand("unset", [this](const Command& cmd) { cmdUnset(cmd); }, SystemState::GUEST);
    addCommand("modules", [this](const Command& cmd) { cmdModules(cmd); }, SystemState::GUEST);
    addCommand("module", [this](const Command& cmd) { cmdModule(cmd); }, SystemState::GUEST);

    // let modules register their own commands
    if (fileSystem) fileSystem->registerCommands(this);
    // sysctl and instalator are global module objects
    sysctl.sysctl_init();
    // actual module registration
    instl.registerCommands(this);
    sysctl.registerCommands(this);
}

Command Kernel::parseCommand(const std::string& input) {
    Command cmd;
    std::vector<std::string> tokens;
    std::string current;
    bool inQuotes = false;
    char quoteChar = 0;
    for (size_t i = 0; i < input.size(); ++i) {
        const char ch = input[i];
        if (ch == '\\' && i + 1 < input.size() &&
            (input[i + 1] == '"' || input[i + 1] == '\'' || input[i + 1] == '\\')) {
            current.push_back(input[++i]);
            continue;
        }

        if (inQuotes) {
            if (ch == quoteChar) {
                inQuotes = false;
                quoteChar = 0;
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

    if (!tokens.empty()) {
        cmd.name = toLower(tokens[0]);
        cmd.args.assign(tokens.begin() + 1, tokens.end());
    }

    return cmd;
}

std::string Kernel::expandEnvironment(const std::string& input) const {
    std::string expanded;
    for (size_t index = 0; index < input.size();) {
        if (input[index] != '$') {
            expanded += input[index++];
            continue;
        }
        size_t start = index + 1;
        size_t end = start;
        bool braced = start < input.size() && input[start] == '{';
        if (braced) {
            start++;
            end = input.find('}', start);
            if (end == std::string::npos) { expanded += input[index++]; continue; }
        } else {
            while (end < input.size() && (std::isalnum(static_cast<unsigned char>(input[end])) || input[end] == '_')) ++end;
        }
        const auto found = environment.find(input.substr(start, end - start));
        if (found != environment.end()) expanded += found->second;
        index = braced ? end + 1 : end;
    }
    return expanded;
}

bool Kernel::userExists(const std::string& login) const { //check if user with given name exists
    return std::any_of(users.begin(), users.end(),
        [&](const User& u) { return u.username == login; });
}

void Kernel::run() { //main loop of the kernel
    std::string input;
    while (true) {
        std::cout << Console::buildPrompt("", systemState, currentUser);
        if (!std::getline(std::cin, input)) break;   // EOF / закритий stdin
        if (input == "exit") break;
        if (input.empty()) continue;
        executeLine(input);
    }
}

bool Kernel::executeLine(const std::string& input) {
    const std::string expandedInput = expandEnvironment(input);
    std::vector<std::pair<std::string, std::string>> parts;
    size_t start = 0;
    bool inQuotes = false;
    char quote = 0;
    for (size_t index = 0; index < expandedInput.size(); ++index) {
        const char character = expandedInput[index];
        if ((character == '"' || character == '\'') && (index == 0 || expandedInput[index - 1] != '\\')) {
            if (inQuotes && character == quote) inQuotes = false;
            else if (!inQuotes) { inQuotes = true; quote = character; }
        }
        if (inQuotes || index + 1 >= expandedInput.size()) continue;
        if ((expandedInput[index] == '&' && expandedInput[index + 1] == '&') ||
            (expandedInput[index] == '|' && expandedInput[index + 1] == '|')) {
            parts.emplace_back(expandedInput.substr(start, index - start), expandedInput.substr(index, 2));
            start = index + 2;
            ++index;
        }
    }
    parts.emplace_back(expandedInput.substr(start), "");

    bool result = false;
    bool shouldRun = true;
    for (const auto& part : parts) {
        if (shouldRun) {
            Command command = parseCommand(part.first);
            const auto found = commands.find(command.name);
            if (command.name.empty()) {
                result = false;
            } else if (found == commands.end()) {
                Console::errormsg("UNKNOWN_COMMAND", "Type 'help' for available commands.");
                result = false;
            } else if (!authorizeCommand(found->second)) {
                result = false;
            } else {
                std::string outputPath;
                std::vector<std::string> cleanArgs;
                for (size_t index = 0; index < command.args.size(); ++index) {
                    if (command.args[index] == "-to" && index + 1 < command.args.size()) outputPath = command.args[++index];
                    else cleanArgs.push_back(command.args[index]);
                }
                command.args = std::move(cleanArgs);
                const int errorsBefore = Console::errorCount();
                std::string captured;
                {
                    std::unique_ptr<CoutRedirect> redirect;
                    if (!outputPath.empty()) redirect = std::make_unique<CoutRedirect>();
                    try {
                        handleCommand(command);
                    } catch (const std::exception& e) {
                        Console::errormsg("INTERNAL", e.what());
                    }
                    if (redirect) captured = redirect->str();
                }
                if (!outputPath.empty()) {
                    std::string error;
                    if (!fileSystem->saveText(outputPath, captured, error))
                        Console::errormsg("IO_ERROR", error);
                }
                result = Console::errorCount() == errorsBefore;
            }
        }
        if (part.second == "&&") shouldRun = result;
        else if (part.second == "||") shouldRun = !result;
        else shouldRun = true;
    }
    return result;
}

bool Kernel::login(const std::string& username, const std::string& password) { //attempt to login with given credentials
    std::string hashed = hashPassword(password);

    for (auto& user : users) {
        if (user.username == username && user.passwordHash == hashed) {
            currentUser = &user;
            if (user.isAdmin) {
                systemState = SystemState::ADMIN;
            } else if (toLower(user.username) == "guest") {
                systemState = SystemState::GUEST;
                logs::log("User '" + currentUsername() + "' logged in as guest.");
            } else if (user.hasRoot) {
                systemState = SystemState::ROOT;
            } else {
                systemState = SystemState::USER;
            }

            if (fileSystem) {
                fileSystem->syncToPermissions();
            }

            Console::clear();
            Console::titlebar("");
            Console::colortxt("Login successful. Welcome, ", "green");
            if (systemState == SystemState::ADMIN) {
                Console::colortxt(username, "red");
            } else if (isRootUser()) {
                Console::colortxt(username, "yellow");
            } else if (systemState == SystemState::GUEST) {
                Console::colortxt(username, "cyan");
            } else {
                Console::colortxt(username, "green");
            }
            if (isRootUser()) {
                Console::print(" (root)");
            }
            Console::println("");
            uptime.onLogin();
            return true;
        }
    }

    Console::errormsg("NO_MEMBER_FOUND", "Invalid username or password.");
    logs::log("A failed login attempt for user '" + username + "'.");
    return false;
}

void Kernel::handleCommand(const Command& cmd) { //handle incoming commands
    if (cmd.name.empty()) {
        return;
    }
    auto it = commands.find(cmd.name);
    if (it == commands.end()) {
        Console::errormsg("UNKNOWN_COMMAND", "Type 'help' for available commands.");
        return;
    }

    if (!authorizeCommand(it->second)) return;
    it->second.handler(cmd);
}

void Kernel::addCommand(const std::string& name, std::function<void(const Command&)> handler,
                       SystemState minState, bool requireRoot, const std::string& moduleName) {
    CommandEntry entry{std::move(handler), minState, requireRoot, moduleName};
    const auto inserted = commands.emplace(toLower(name), std::move(entry));
    if (!inserted.second) {
        logs::log("Command registration rejected because '" + toLower(name) + "' is already registered.");
    }
}

bool Kernel::authorizeCommand(const CommandEntry& entry) const {
    if (entry.requireRoot && !canAccessRootArea()) {
        Console::errormsg("ACCES_DENIED", "Please login with a user with root/admin rights.");
        return false;
    }
    if (static_cast<int>(systemState) < static_cast<int>(entry.minState)) {
        Console::errormsg("MISSING_ACTION", "Please login first.");
        return false;
    }
    return true;
}

void Kernel::cmdLogin(const Command& cmd) { //handle login command
    if (systemState != SystemState::LOGGED_OUT) {
        Console::errormsg("MISSING_ACTION", "Use 'logout' first.");
        return;
    }

    if (cmd.args.size() < 2) {
        Console::errormsg("", "Usage: login <username> <password>");
        return;
    }

    if (login(cmd.args[0], cmd.args[1])) {
        logs::log("User '" + currentUsername() + "' logged in.");
    }
}

void Kernel::cmdLogout(const Command& cmd) { //handle logout command
    (void)cmd;
    if (systemState == SystemState::LOGGED_OUT) {
        Console::errormsg("MISSING_ACTION", "Not logged in.");
        return;
    }

    const std::string loggedOutUser = currentUsername();
    currentUser = nullptr;
    systemState = SystemState::LOGGED_OUT;
    uptime.onLogout();
    if (fileSystem) {
        fileSystem->syncToPermissions();
    }

    logs::log("User '" + loggedOutUser + "' logged out.");
    Console::clear();
    Console::titlebar("");
    Console::println("Logged out successfully.");
}

void Kernel::cmdHelp(const Command& cmd) {
    Console::println("Available commands:");
    Console::println("  login <username> <password> - Login to the system");
    Console::println("  logout - Logout from the system");
    Console::println("  help [-e] - Show this help message");
    Console::println("  whoiam - Show who is logged in");
    Console::println("  passwd <current-password> <new-password> - Change your password");
    Console::println("  echo <text> [count] - Print text up to 10000 times");
    Console::println("  calc <integer> <+|-|*|/> <integer> - Calculate using integers");
    Console::println("  root grant|revoke <username> - Manage root rights (admin only)");
    Console::println("  root list - Show users with root rights");
    Console::println("  modules [info <name>] - List loaded package modules");
    Console::println("  module load|unload <file-or-name> - Manage modules (root/admin)");
    Console::println("  user add <username> <password> [--admin] - Create a new user (admin/root only)");
    Console::println("  user del <username> - Delete a user (admin/root only)");
    Console::println("  user list - List users (admin/root only)");
    Console::println("  where [text] - Search all visible files and directories");
    Console::println("  cd <directory> - Change directory");
    Console::println("  ls - List directory contents");
    Console::println("  mkdir <name> - Create directory");
    Console::println("  mkfile <name> [--txt|--json|--csv|--xml|--md|--log] - Create file");
    Console::println("  mktxt|mkjson|mkcsv|mkxml|mkmd <name> - Quick file creation");
    Console::println("  read <file> - Read file content");
    Console::println("  write <file> <text...> - Overwrite file");
    Console::println("  append <file> <text...> - Append to file");
    Console::println("  nano <file> [--hide|--unhide] - Open and optionally hide a file");
    Console::println("  nano hide|unhide <file> - Change file visibility in where");
    Console::println("  rm <file> - Remove file");
    Console::println("  rmdir <directory> - Remove directory recursively");
    Console::println("  ps - List running processes (duplicates shown as xN)");
    Console::println("  time sys - Show system + session uptime");
    Console::println("  time <process> --process - Show process uptime");
    Console::println("  jojo --version - Show system information");
    Console::println("  instalator - Open installer tool");
    Console::println("  install <name|#index> - Install package by name or catalog index");
    Console::println("  systemctl <command> [args] - Manage services");
    Console::println("  git clone <url> [directory] - Clone a Git repository into the current directory");
    Console::println("  exit - Exit the terminal");
    Console::println("  env [NAME] - Show environment variables");
    Console::println("  export NAME=value - Set an environment variable");
    Console::println("  unset NAME - Remove an environment variable");
    Console::println("  <command> -to <file> - Write command output to a file");

    if (!cmd.args.empty() && cmd.args[0] == "-e") {
        Console::println("MISSING_ACTION - Missing required action");
        Console::println("NO_MEMBER_FOUND - No user found with given name");
        Console::println("ROOT: admin only - Command requires admin privileges");
        Console::println("UNKNOWN_COMMAND - Command not recognized");
        Console::println("ACCES_DENIED - You don't have permission to do this");
        Console::println("INVALID_TARGET - The specified target cannot be used for action");
        Console::println("ALREADY_EXISTS - The specified item already exists");
    }
}

void Kernel::cmdModules(const Command& cmd) {
    if (cmd.args.size() == 2 && toLower(cmd.args[0]) == "info") {
        const auto module = modules.find(toLower(cmd.args[1]));
        if (module == modules.end()) {
            Console::errormsg("NO_MODULE", "Module not found");
            return;
        }
        Console::println(module->second.name + " @ " + module->second.version);
        Console::println("Package: " + module->second.packagePath);
        Console::println("Commands:");
        for (const auto& command : module->second.commandNames) Console::println("  " + command);
        return;
    }
    if (!cmd.args.empty()) {
        Console::errormsg("MISSING_ACTION", "Usage: modules [info <name>]");
        return;
    }
    if (modules.empty()) {
        Console::println("No package modules loaded.");
        return;
    }
    std::vector<std::string> names;
    names.reserve(modules.size());
    for (const auto& module : modules) names.push_back(module.first);
    std::sort(names.begin(), names.end());
    Console::println("Loaded modules:");
    for (const auto& name : names) {
        const auto& module = modules.at(name);
        Console::println("  " + module.name + " @ " + module.version +
            " (" + std::to_string(module.commandNames.size()) + " commands)");
    }
}

void Kernel::cmdModule(const Command& cmd) {
    if (cmd.args.size() != 2) {
        Console::errormsg("MISSING_ACTION", "Usage: module load <file.pkg> | module unload <name>");
        return;
    }
    if (!canAccessRootArea()) {
        Console::errormsg("ACCES_DENIED", "Loading or unloading modules requires root/admin rights");
        return;
    }
    const std::string action = toLower(cmd.args[0]);
    if (action == "load") {
        if (!loadModulePackage(cmd.args[1])) {
            Console::errormsg("INVALID_PACKAGE", "Module could not be loaded; check its manifest and command names");
        }
        return;
    }
    if (action == "unload") {
        instl.uninstall(cmd.args[1]);
        return;
    }
    Console::errormsg("MISSING_ACTION", "Usage: module load <file.pkg> | module unload <name>");
}

bool Kernel::unloadModule(const std::string& name) {
    const std::string key = toLower(name);
    auto module = modules.find(key);
    if (module == modules.end()) return false;
    const auto installedDirectory = std::filesystem::weakly_canonical(
        JojoPaths::installedModulesDirectory());
    const auto packagePath = std::filesystem::weakly_canonical(module->second.packagePath);
    const auto relativePackage = packagePath.lexically_relative(installedDirectory);
    if (!relativePackage.empty() && *relativePackage.begin() != "..") {
        std::error_code error;
        if (!std::filesystem::remove(packagePath, error) || error) {
            logs::log("Could not remove installed module package '" + key + "': " + error.message());
            return false;
        }
    }
    for (auto command = commands.begin(); command != commands.end();) {
        if (command->second.moduleName == key) command = commands.erase(command);
        else ++command;
    }
    logs::log("Module '" + key + "' unloaded.");
    modules.erase(module);
    return true;
}

bool Kernel::unloadModulePackage(const std::string& name) {
    return unloadModule(name);
}

void Kernel::cmdEnv(const Command& cmd) {
    if (!cmd.args.empty()) {
        const auto found = environment.find(cmd.args[0]);
        if (found != environment.end()) Console::println(found->first + "=" + found->second);
        return;
    }
    for (const auto& variable : environment) Console::println(variable.first + "=" + variable.second);
}

void Kernel::cmdPasswd(const Command& cmd) {
    if (!currentUser || systemState == SystemState::LOGGED_OUT) {
        Console::errormsg("ACCES_DENIED", "PASSWD: login is required");
        return;
    }
    if (cmd.args.size() != 2) {
        Console::errormsg("MISSING_ACTION", "Usage: passwd <current-password> <new-password>");
        return;
    }
    if (currentUser->passwordHash != hashPassword(cmd.args[0])) {
        Console::errormsg("ACCES_DENIED", "PASSWD: current password is incorrect");
        return;
    }
    if (cmd.args[1].size() < 8 || cmd.args[1].find_first_of("\r\n") != std::string::npos) {
        Console::errormsg("INVALID_TARGET", "PASSWD: new password must contain at least 8 characters");
        return;
    }

    const std::string oldPasswordHash = currentUser->passwordHash;
    currentUser->passwordHash = hashPassword(cmd.args[1]);
    if (!saveUsers()) {
        currentUser->passwordHash = oldPasswordHash;
        Console::errormsg("IO_ERROR", "PASSWD: could not save the new password");
        return;
    }
    Console::println("Password updated.");
    logs::log("User '" + currentUsername() + "' changed their password.");
}

void Kernel::cmdExport(const Command& cmd) {
    if (cmd.args.empty()) { cmdEnv(cmd); return; }
    const std::string assignment = cmd.args[0];
    const auto separator = assignment.find('=');
    if (separator == std::string::npos || separator == 0) {
        Console::errormsg("MISSING_ACTION", "Usage: export NAME=value");
        return;
    }
    environment[assignment.substr(0, separator)] = assignment.substr(separator + 1);
}

void Kernel::cmdUnset(const Command& cmd) {
    if (cmd.args.empty()) {
        Console::errormsg("MISSING_ACTION", "Usage: unset NAME");
        return;
    }
    environment.erase(cmd.args[0]);
}

void Kernel::cmdWhoiam(const Command& cmd) { //show current user and role
    (void)cmd;
    if (systemState == SystemState::LOGGED_OUT || currentUser == nullptr) {
        Console::errormsg("MISSING_ACTION", "You're not logged in.");
        return;
    }

    Console::print("Now logged in: ");
    if (systemState == SystemState::ADMIN) {
        Console::colortxt(currentUser->username, "red");
    } else if (isRootUser()) {
        Console::colortxt(currentUser->username, "yellow");
    } else if (systemState == SystemState::GUEST) {
        Console::colortxt(currentUser->username, "cyan");
    } else {
        Console::colortxt(currentUser->username, "green");
    }
    Console::print(" (");
    Console::print(currentRoleName());
    Console::println(")");
    logs::log("User '" + currentUsername() + "' checked whoiam.");
}

void Kernel::cmdRoot(const Command& cmd) { //grant or revoke root rights to user, or list users with root rights (admin only)
    if (systemState != SystemState::ADMIN) {
        Console::errormsg("ACCES_DENIED", "ROOT: admin only");
        return;
    }

    if (cmd.args.empty()) {
        Console::errormsg("MISSING_ACTION", "Usage: root grant|revoke <username> | root list");
        return;
    }

    std::string action = toLower(cmd.args[0]);
    if (action == "list") {
        Console::println("Users with root rights:");
        bool hasAny = false;
        for (const auto& user : users) {
            if (user.hasRoot && !user.isAdmin) {
                Console::println("  " + user.username);
                hasAny = true;
            }
        }
        if (!hasAny) {
            Console::println("  (none)");
        }
        return;
    }

    if (cmd.args.size() < 2) {
        Console::errormsg("MISSING_ACTION", "Usage: root grant|revoke <username>");
        return;
    }

    User* target = findUser(cmd.args[1]);
    if (!target) {
        Console::errormsg("NO_MEMBER_FOUND", "ROOT: user not found");
        return;
    }
    if (target->isAdmin) {
        Console::errormsg("INVALID_TARGET", "ROOT: admin already has full access");
        return;
    }
    if (toLower(target->username) == "guest") {
        Console::errormsg("INVALID_TARGET", "ROOT: guest cannot receive root");
        return;
    }

    if (action == "grant") {
        if (target->hasRoot) {
            Console::errormsg("ALREADY_EXISTS", "ROOT: user already has root");
            return;
        }
        target->hasRoot = true;
        if (!saveUsers()) {
            target->hasRoot = false;
            Console::errormsg("IO_ERROR", "ROOT: could not persist root access");
            return;
        }
        Console::println("ROOT: access granted to " + target->username);
        logs::log("Admin " + currentUsername() + " granted root to " + target->username);
        return;
    }

    if (action == "revoke") {
        if (!target->hasRoot) {
            Console::errormsg("MISSING_ACTION", "ROOT: user does not have root");
            return;
        }
        target->hasRoot = false;
        if (!saveUsers()) {
            target->hasRoot = true;
            Console::errormsg("IO_ERROR", "ROOT: could not persist root access");
            return;
        }
        Console::println("ROOT: access revoked from " + target->username);
        logs::log("Admin " + currentUsername() + " revoked root from " + target->username);
        return;
    }

    Console::errormsg("MISSING_ACTION", "Usage: root grant|revoke <username> | root list");
}

void Kernel::cmdUser(const Command& cmd) {
    if (cmd.args.empty()) {
        Console::errormsg("MISSING_ACTION", "Usage: user add|del|list ...");
        return;
    }

    std::string action = toLower(cmd.args[0]);
    if (action == "list") {
        if (!canAccessRootArea()) {
            Console::errormsg("ACCES_DENIED", "user list requires admin/root rights");
            return;
        }
        Console::println("Users:");
        for (const auto& u : users) {
            std::string marker;
            if (u.isAdmin) marker = " (admin)";
            else if (u.hasRoot) marker = " (root)";
            Console::println("  " + u.username + marker);
        }
        return;
    }

    if (action == "add") {
        if (!canAccessRootArea()) {
            Console::errormsg("ACCES_DENIED", "user add requires admin/root rights");
            return;
        }
        if (cmd.args.size() < 3) {
            Console::errormsg("MISSING_ACTION", "Usage: user add <username> <password> [--admin]");
            return;
        }
        std::string username = cmd.args[1];
        std::string password = cmd.args[2];
        bool isAdmin = false;
        if (cmd.args.size() > 3 && (cmd.args[3] == "--admin" || toLower(cmd.args[3]) == "admin")) {
            isAdmin = true;
        }
        if (isAdmin && systemState != SystemState::ADMIN) {
            Console::errormsg("ACCES_DENIED", "Only an admin can create another admin account");
            return;
        }
        if (!addUser(username, password, isAdmin)) {
            Console::errormsg("INVALID_TARGET", "User could not be created; check the name and whether it already exists");
            return;
        }
        Console::println("User added: " + username);
        return;
    }

    if (action == "del" || action == "delete") {
        if (!canAccessRootArea()) {
            Console::errormsg("ACCES_DENIED", "user del requires admin/root rights");
            return;
        }
        if (cmd.args.size() < 2) {
            Console::errormsg("MISSING_ACTION", "Usage: user del <username>");
            return;
        }
        std::string username = cmd.args[1];
        if (toLower(username) == "guest") {
            Console::errormsg("INVALID_TARGET", "guest cannot be deleted");
            return;
        }
        auto it = std::find_if(users.begin(), users.end(), [&](const User& u){ return u.username == username; });
        if (it == users.end()) {
            Console::errormsg("NO_MEMBER_FOUND", "User not found");
            return;
        }
        if (currentUser == &*it) {
            Console::errormsg("INVALID_TARGET", "You cannot delete the currently logged-in account");
            return;
        }
        User removed = *it;
        users.erase(it);
        if (!saveUsers()) {
            users.push_back(std::move(removed));
            Console::errormsg("IO_ERROR", "User data could not be saved");
            return;
        }
        Console::println("User deleted: " + username);
        return;
    }

    Console::errormsg("UNKNOWN_COMMAND", "user subcommand not recognized");
}

void Kernel::cmdRead(const Command& cmd) { //read and cat do the same thing
    if (cmd.args.empty()) {
        Console::errormsg("MISSING_ACTION", "Usage: read <file>");
        return;
    }
    fileSystem->readFile(cmd.args[0]);
    logs::log("File '" + cmd.args[0] + "' was read.");
}

void Kernel::cmdWrite(const Command& cmd) { //overwrite file
    if (cmd.args.size() < 2) {
        Console::errormsg("MISSING_ACTION", "Usage: write <file> <text...");
        return;
    }

    std::string text = commandTail(cmd, 1);
    if (text.empty()) {
        Console::errormsg("MISSING_ACTION", "Usage: write <file> <text...");
        return;
    }

    fileSystem->writeFile(cmd.args[0], text, false);
    logs::log("File '" + cmd.args[0] + "' overwritten.");
}

void Kernel::cmdAppend(const Command& cmd) { //append to file
    if (cmd.args.size() < 2) {
        Console::errormsg("MISSING_ACTION", "Usage: append <file> <text...");
        return;
    }

    std::string text = commandTail(cmd, 1);
    if (text.empty()) {
        Console::errormsg("MISSING_ACTION", "Usage: append <file> <text...");
        return;
    }

    fileSystem->writeFile(cmd.args[0], text, true);
    logs::log(currentRoleName() + " appended to " + cmd.args[0]);
}

void Kernel::cmdNano(const Command& cmd) {
    if (cmd.args.empty()) {
        Console::errormsg("MISSING_ACTION", "Usage: nano <file> [--hide|--unhide|-as_script]");
        return;
    }

    std::string path = cmd.args[0];
    bool visibilityChange = false;
    bool hide = false;
    bool runAsScript = false;
    if (path == "hide" || path == "unhide") {
        if (cmd.args.size() < 2) {
            Console::errormsg("MISSING_ACTION", "Usage: nano hide|unhide <file>");
            return;
        }
        path = cmd.args[1];
        visibilityChange = true;
        hide = cmd.args[0] == "hide";
    } else if (cmd.args.size() > 1 && (cmd.args[1] == "--hide" || cmd.args[1] == "--unhide")) {
        visibilityChange = true;
        hide = cmd.args[1] == "--hide";
    }
    for (const auto& argument : cmd.args) {
        if (argument == "-as_script" || argument == "--as-script") runAsScript = true;
    }

    if (runAsScript) {
        std::string source;
        std::string error;
        if (!fileSystem->isRegularFile(path, error)) {
            Console::errormsg("SCRIPT", error);
            return;
        }
        if (!fileSystem->loadText(path, source, error)) {
            Console::errormsg("SCRIPT", error);
            return;
        }
        ScriptEngine engine([this](const std::string& line) { return executeLine(line); });
        if (!engine.run(source, error)) Console::errormsg("SCRIPT", error);
        else Console::println("Script completed: " + path);
        return;
    }

    if (visibilityChange) {
        std::string error;
        if (!fileSystem->setHidden(path, hide, error)) {
            Console::errormsg("NANO", error);
            return;
        }
        Console::println(std::string("NANO: file ") + (hide ? "hidden from" : "visible to") + " where.");
        if (cmd.args[0] == "hide" || cmd.args[0] == "unhide") return;
    }

    NanoEditor editor;
    editor.edit(path,
        [this](const std::string& path, std::string& content, std::string& error) {
            return fileSystem->loadText(path, content, error);
        },
        [this](const std::string& path, const std::string& content, std::string& error) {
            return fileSystem->saveText(path, content, error);
        });
    logs::log("File '" + path + "' opened in nano.");
}

void Kernel::cmdProcesses(const Command& cmd) { //list running processes, showing duplicates as xN
    (void)cmd;

    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);

    if (snapshot == INVALID_HANDLE_VALUE) {
        Console::errormsg("PROCESS_ERROR", "Failed to query process list.");
        return;
    }

    PROCESSENTRY32W entry;
    entry.dwSize = sizeof(PROCESSENTRY32W);

    std::map<std::string, int> counts;
    std::unordered_map<std::string, std::string> displayName;

    if (Process32FirstW(snapshot, &entry)) {

        do {
            std::wstring exe = entry.szExeFile;

            char exeBuffer[260];

            WideCharToMultiByte(
                CP_UTF8,
                0,
                exe.c_str(),
                -1,
                exeBuffer,
                sizeof(exeBuffer),
                NULL,
                NULL
            );

            std::string name = exeBuffer;

            std::string key = toLower(name);

            counts[key]++;

            if (displayName.find(key) == displayName.end()) {
                displayName[key] = name;
            }

        } while (Process32NextW(snapshot, &entry));
    }

    CloseHandle(snapshot);

    if (counts.empty()) {
        Console::println("No running processes found.");
        return;
    }

    for (const auto& item : counts) {

        const std::string& key = item.first;
        int count = item.second;

        std::cout << displayName[key];

        if (count > 1) {
            std::cout << " x" << count;
        }

        std::cout << "\n";
    }
    logs::log("Process list viewed.");
}

void Kernel::cmdJojo(const Command& cmd) {
    if (!cmd.args.empty() && cmd.args[0] == "--version") {
        printVersionPage();
        return;
    }

    Console::errormsg("MISSING_ACTION", "Usage: jojo --version");
}

void Kernel::timeof(const Command& cmd) { //time sys shows system uptime and session uptime, time <process> --process shows process uptime
    if (!cmd.args.empty() && cmd.args.back() == "--process") {
        if (cmd.args.size() < 2) {
            Console::errormsg("MISSING_ACTION", "Usage: time <process> --process");
            return;
        }

        std::string processName = cmd.args[0];
        long long seconds = 0;
        int matches = 0;
        std::string exeName;
        std::string error;
        if (!queryProcessUptimeSeconds(processName, seconds, matches, exeName, error)) {
            if (error == "not_found") {
                Console::errormsg("NO_PROCESS", "Process not found.");
            } else if (error == "access_denied") {
                Console::errormsg("ACCES_DENIED", "Access denied for process info.");
            } else {
                Console::errormsg("PROCESS_ERROR", "Failed to query process list.");
            }
            return;
        }

        Console::print("process ");
        Console::print(exeName);
        Console::print(" uptime: ");
        std::cout << formatClock(seconds) << "\n";
        if (matches > 1) {
            Console::println("Note: multiple processes matched; showing longest running.");
        }
        return;
    }

    if (!cmd.args.empty() && cmd.args[0] == "sys") {
        Console::print("from start: ");
        std::cout << uptime.systemUptime() << "\n";
        if (systemState == SystemState::LOGGED_OUT) {
            Console::println("no active session");
            return;
        }
        Console::print("session: ");
        std::cout << uptime.sessionUptime() << "\n";
        return;
    }

    Console::errormsg("MISSING_ACTION", "Usage: time sys | time <process> --process");
}

void Kernel::printVersionPage() const { //print version information
    char computerNameBuffer[MAX_COMPUTERNAME_LENGTH + 1] = {};
    DWORD computerNameSize = MAX_COMPUTERNAME_LENGTH + 1;
    std::string computerName = "unknown";
    if (GetComputerNameA(computerNameBuffer, &computerNameSize)) {
        computerName.assign(computerNameBuffer, computerNameSize);
    }

    SYSTEM_INFO systemInfo{};
    GetNativeSystemInfo(&systemInfo);

    MEMORYSTATUSEX memoryStatus{};
    memoryStatus.dwLength = sizeof(memoryStatus);
    bool hasMemoryInfo = GlobalMemoryStatusEx(&memoryStatus) != 0;

    std::string osVersion = detectWindowsVersion();

    std::ostringstream ramOut;
    if (hasMemoryInfo) {
        ramOut << std::fixed << std::setprecision(2) << bytesToGiB(memoryStatus.ullTotalPhys) << " GB";
    } else {
        ramOut << "unknown";
    }

    std::string userInfo = "not logged in";
    if (currentUser) {
        userInfo = currentUser->username + " (" + currentRoleName() + ")";
    }

    Console::clear();
    Console::println("\033[1;36m+======================================================+\033[0m");
    Console::println("\033[1;36m|                 J O J O   O S                        |\033[0m");
    Console::println("\033[1;36m|                                                      |\033[0m");
    Console::println("\033[1;33m|                 JJJJJJJJJJJ                          |\033[0m");
    Console::println("\033[1;33m|                       J                              |\033[0m");
    Console::println("\033[1;33m|                       J                              |\033[0m");
    Console::println("\033[1;33m|                 J     J                              |\033[0m");
    Console::println("\033[1;33m|                  JJJJJ                               |\033[0m");
    Console::println("\033[1;36m|                                                      |\033[0m");
    Console::println("\033[1;36m+======================================================+\033[0m");
    Console::println("\033[1mProgram\033[0m");
    Console::println(std::string("  Version          : v") + kProgramVersion);
    Console::println("  Runtime mode     : normal");
    Console::println("");
    Console::println("\033[1mComputer\033[0m");
    Console::println("  Host name        : " + computerName);
    Console::println("  OS               : " + osVersion);
    Console::println("  CPU arch         : " + cpuArchName(systemInfo.wProcessorArchitecture));
    Console::println("  Logical cores    : " + std::to_string(systemInfo.dwNumberOfProcessors));
    Console::println("  RAM              : " + ramOut.str());
    Console::println("  Color palette    : \033[48;2;255;85;85m  \033[0m \033[48;2;255;165;0m  \033[0m \033[48;2;255;221;87m  \033[0m \033[48;2;90;200;250m  \033[0m \033[48;2;114;137;218m  \033[0m \033[48;2;186;85;211m  \033[0m \033[48;2;255;255;255m  \033[0m");
    Console::println("");
    Console::println("\033[1mSession\033[0m");
    Console::println("  Current user     : " + userInfo);
    Console::println("  System uptime    : " + uptime.systemUptime());
    if (systemState == SystemState::LOGGED_OUT) {
        Console::println("  Logged session uptime   : none");
    } else {
        Console::println("  Logged session uptime   : " + uptime.sessionUptime());
    }
    Console::println("");
    Console::println("Use 'help' to see available commands.");
}

User* Kernel::findUser(const std::string& username) { //find user by name and return pointer to it, or nullptr if not found
    for (auto& user : users) {
        if (user.username == username) {
            return &user;
        }
    }
    return nullptr;
}

std::string Kernel::commandTail(const Command& cmd, size_t start) const { //get the part of the command after the first N tokens, used for write and append text
    if (cmd.args.size() <= start) {
        return "";
    }

    std::ostringstream out;
    for (size_t i = start; i < cmd.args.size(); ++i) {
        if (i > start) {
            out << " ";
        }
        out << cmd.args[i];
    }
    return out.str();
}

bool Kernel::isRootUser() const { //check if current user has root rights (but is not admin, since admin has separate full access)
    return systemState != SystemState::LOGGED_OUT &&
        currentUser != nullptr && currentUser->hasRoot && !currentUser->isAdmin;
}

bool Kernel::addUser(const std::string& username, const std::string& password, bool isAdmin) {
    if (username.empty() || password.empty() ||
        username.find_first_of(":\r\n") != std::string::npos ||
        userExists(username) ||
        std::any_of(users.begin(), users.end(), [&](const User& user) {
            return toLower(user.username) == toLower(username);
        })) return false;

    User u;
    u.username = username;
    u.passwordHash = hashPassword(password);
    u.isAdmin = isAdmin;
    u.hasRoot = false;
    users.push_back(u);
    if (!saveUsers()) {
        users.pop_back();
        return false;
    }
    logs::log("New user added: " + username + (isAdmin ? " (admin)" : ""));
    return true;
}

std::string Kernel::currentPathLabel() const {
    return fileSystem ? fileSystem->currentPathLabel() : "/";
}

void Kernel::loadConfig() {
    const auto configPath = JojoPaths::startupConfiguration();
    if (!std::filesystem::exists(configPath)) return;

    std::ifstream input(configPath);
    if (!input) {
        Console::errormsg("CONFIG_ERROR", "Could not read startup configuration: " + configPath.string());
        return;
    }
    std::string line;
    size_t lineNumber = 0;
    while (std::getline(input, line)) {
        ++lineNumber;
        const auto first = line.find_first_not_of(" \t\r\n");
        if (first == std::string::npos || line[first] == '#') continue;
        if (!executeLine(line.substr(first))) {
            logs::log("Startup configuration command failed at line " +
                std::to_string(lineNumber) + ".");
        }
    }
}

void Kernel::loadUsers() {
    users.clear();
    try {
        const std::filesystem::path p = JojoPaths::userDatabase();
        std::ifstream in(p);
        if (!in) return;
        std::string line;
        while (std::getline(in, line)) {
            if (line.empty()) continue;
            // format: username:passwordHash:isAdmin:hasRoot
            std::vector<std::string> parts;
            std::istringstream ss(line);
            std::string tok;
            while (std::getline(ss, tok, ':')) parts.push_back(tok);
            if (parts.size() >= 2) {
                User u;
                u.username = parts[0];
                u.passwordHash = parts[1];
                u.isAdmin = (parts.size() > 2 && parts[2] == "1");
                u.hasRoot = (parts.size() > 3 && parts[3] == "1");
                users.push_back(u);
            }
        }
        logs::log("User data loaded. " + std::to_string(users.size()) + " users found.");
    } catch (const std::filesystem::filesystem_error& error) {
        logs::log("User database could not be read: " + std::string(error.what()));
    }
}

bool Kernel::saveUsers() {
    std::filesystem::path temporaryPath;
    try {
        std::filesystem::path dir = JojoPaths::userDatabase().parent_path();
        std::filesystem::create_directories(dir);
        std::filesystem::path p = dir / "users.txt";
        temporaryPath = p;
        temporaryPath += ".tmp";
        std::ofstream out(temporaryPath, std::ios::trunc);
        if (!out) return false;
        for (const auto& u : users) {
            out << u.username << ":" << u.passwordHash << ":" << (u.isAdmin ? "1" : "0") << ":" << (u.hasRoot ? "1" : "0") << "\n";
        }
        out.flush();
        if (!out) {
            out.close();
            std::filesystem::remove(temporaryPath);
            return false;
        }
        out.close();
#ifdef _WIN32
        if (!MoveFileExW(temporaryPath.c_str(), p.c_str(),
            MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            std::filesystem::remove(temporaryPath);
            return false;
        }
#else
        std::filesystem::rename(temporaryPath, p);
#endif
    } catch (...) {
        if (!temporaryPath.empty()) {
            std::error_code ignored;
            std::filesystem::remove(temporaryPath, ignored);
        }
        return false;
    }
    logs::log("New user data saved.");
    return true;
}

void Kernel::cmdProcctl(const Command& cmd) {
    // check if package enabled flag exists
    std::filesystem::path flag = JojoPaths::applicationDirectory() / "data" / "process_control_enabled";
    if (!std::filesystem::exists(flag)) {
        Console::errormsg("ACCES_DENIED", "Process control package not installed.");
        return;
    }

    if (cmd.args.empty()) {
        Console::println("Usage: procctl start <exe-path> | procctl kill <pid>");
        return;
    }

    std::string action = cmd.args[0];
    if (action == "start") {
        if (cmd.args.size() < 2) {
            Console::errormsg("MISSING_ACTION", "Usage: procctl start <exe-path>");
            return;
        }
        std::string exe = cmd.args[1];
        STARTUPINFOA si{};
        PROCESS_INFORMATION pi{};
        si.cb = sizeof(si);
        BOOL ok = CreateProcessA(nullptr, const_cast<char*>(exe.c_str()), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi);
        if (!ok) {
            Console::errormsg("PROCESS_ERROR", "Failed to start process.");
            return;
        }
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        Console::println("Process started: " + exe);
        logs::log("Process started via procctl: " + exe);
        return;
    }

    if (action == "kill") {
        if (cmd.args.size() < 2) {
            Console::errormsg("MISSING_ACTION", "Usage: procctl kill <pid>");
            return;
        }
        const std::string& arg = cmd.args[1];
        unsigned long pid = 0;
        size_t used = 0;
        try { pid = std::stoul(arg, &used); } catch (...) { used = 0; }
        if (used != arg.size() || pid == 0) {
            Console::errormsg("INVALID_TARGET", "Usage: procctl kill <pid>");
            return;
        }
        HANDLE proc = OpenProcess(PROCESS_TERMINATE, FALSE, static_cast<DWORD>(pid));
        if (!proc) {
            Console::errormsg("PROCESS_ERROR", "Failed to open process.");
            return;
        }
        if (!TerminateProcess(proc, 1)) {
            CloseHandle(proc);
            Console::errormsg("PROCESS_ERROR", "Failed to terminate process.");
            return;
        }
        CloseHandle(proc);
        Console::println("Process " + std::to_string(pid) + " terminated.");
        logs::log("Process killed via procctl: PID " + std::to_string(pid));
        return;
    }

    Console::errormsg("UNKNOWN_COMMAND", "procctl command not recognized.");
}

bool Kernel::canAccessRootArea() const { //check if user can access root area, which is either admin or has root rights
    return systemState == SystemState::ADMIN || systemState == SystemState::ROOT;
}

std::string Kernel::currentUsername() const { //get current username or empty string if not logged in
    return currentUser ? currentUser->username : "";
}

std::string Kernel::currentRoleName() const { //get current role name
    if (systemState == SystemState::ADMIN) return "admin";
    if (systemState == SystemState::ROOT) return "root";
    if (systemState == SystemState::GUEST) return "guest";
    if (systemState == SystemState::USER) return "user";
    return "logged_out";
}

std::string Kernel::currentRoleLabel() const { //get current role label for display, e.g. in prompt
    return currentRoleName();
}
