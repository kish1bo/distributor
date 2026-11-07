#pragma once

inline constexpr const char* kProgramVersion = "0.3.4";

#include <functional>
#include <memory>
#include <list>
#include <string>
#include <unordered_map>
#include <vector>

struct User {
    std::string username;
    std::string passwordHash;
    bool isAdmin;
    bool hasRoot;
};

struct Command {
    std::string name;
    std::vector<std::string> args;
};

enum class SystemState {
    LOGGED_OUT,
    GUEST,
    USER,
    ROOT,
    ADMIN
};

class FileSystem;

class Kernel {
private:
    struct CommandEntry {
        std::function<void(const Command&)> handler;
        SystemState minState;
        bool requireRoot;
        std::string moduleName;
    };
    struct ModuleInfo {
        std::string name;
        std::string version;
        std::string packagePath;
        std::vector<std::string> commandNames;
    };
    std::unordered_map<std::string, CommandEntry> commands;
    std::unordered_map<std::string, ModuleInfo> modules;
    std::list<User> users;
    User* currentUser;
    SystemState systemState;
    std::unique_ptr<FileSystem> fileSystem;
    std::unordered_map<std::string, std::string> environment;
    unsigned int moduleExecutionDepth;

    // Command handlers
    void cmdLogin(const Command& cmd);
    void cmdLogout(const Command& cmd);
    void cmdHelp(const Command& cmd);
    void cmdWhoiam(const Command& cmd);
    void cmdRoot(const Command& cmd);
    void cmdRead(const Command& cmd);
    void cmdUser(const Command& cmd);
    void cmdWrite(const Command& cmd);
    void cmdAppend(const Command& cmd);
    void cmdNano(const Command& cmd);
    void cmdProcesses(const Command& cmd);
    void cmdJojo(const Command& cmd);
    void timeof(const Command& cmd);
    void printVersionPage() const;
    void cmdProcctl(const Command& cmd);
    void cmdEnv(const Command& cmd);
    void cmdExport(const Command& cmd);
    void cmdUnset(const Command& cmd);
    void cmdPasswd(const Command& cmd);
    void cmdModules(const Command& cmd);
    void cmdModule(const Command& cmd);

    // Utility functions
    std::string hashPassword(const std::string& password);
    bool login(const std::string& username, const std::string& password);
    Command parseCommand(const std::string& input);
    User* findUser(const std::string& username);
    std::string commandTail(const Command& cmd, size_t start = 1) const;
    std::string currentRoleName() const;
    std::string expandEnvironment(const std::string& input) const;
    bool authorizeCommand(const CommandEntry& entry) const;
    bool unloadModule(const std::string& name);

public:
    Kernel();
    ~Kernel();
    bool addUser(const std::string& username, const std::string& password, bool isAdmin = false);
    void loadUsers();
    bool saveUsers();
    void loadConfig();
    bool loadModulePackage(const std::string& packagePath);
    bool unloadModulePackage(const std::string& name);
    void registerNetworkMonitor();
    bool userExists(const std::string& login) const;
    void boot();
    void run();
    bool executeLine(const std::string& input);
    void initCommands();
    void handleCommand(const Command& cmd);

    // register a command with minimum state and whether root access is required
    void addCommand(const std::string& name, std::function<void(const Command&)> handler,
                    SystemState minState = SystemState::LOGGED_OUT, bool requireRoot = false,
                    const std::string& moduleName = "core");

    bool isRootUser() const;
    bool canAccessRootArea() const;
    std::string currentUsername() const;
    std::string currentRoleLabel() const;
    std::string currentPathLabel() const;
    SystemState getSystemState() const { return systemState; }
};

// global kernel pointer (set from main)
extern Kernel* g_kernel;
