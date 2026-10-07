#pragma once
#include <filesystem>
#include <string>

namespace fs = std::filesystem;

class Kernel;

class FileSystem {
public:
    FileSystem();

    explicit FileSystem(Kernel* kernel);

    void pwd(const std::string& path = ".");
    void find(const std::string& query);
    void ls();
    void mkdir(const std::string& name);
    void mkfile(const std::string& name, const std::string& format);
    void cd(const std::string& path);
    void rmdir(const std::string& dir);
    void rm(const std::string& target);
    void readFile(const std::string& target);
    void writeFile(const std::string& target, const std::string& content, bool append);
    bool loadText(const std::string& target, std::string& content, std::string& error);
    bool isRegularFile(const std::string& target, std::string& error) const;
    bool saveText(const std::string& target, const std::string& content, std::string& error);
    bool setHidden(const std::string& target, bool hidden, std::string& error);
    bool isHidden(const fs::path& target) const;
    bool cloneRepository(const std::string& url, const std::string& destination);
    void syncToPermissions();
    std::string currentPathLabel() const;

    // register interactive commands into kernel
    void registerCommands(class Kernel* kernel);

private:
    Kernel* kernel;
    fs::path root;
    fs::path cage;
    fs::path current;

    fs::path detectRoot() const;
    bool canAccessRootArea() const;
    bool isLoggedIn() const;
    fs::path activeBoundary() const;
    bool isInsideBoundary(const fs::path& path, const fs::path& boundary) const;
    fs::path resolvePath(const std::string& input) const;
    fs::path hiddenMetadataPath() const;
    std::string extensionFromFormat(const std::string& format) const;
    std::string defaultContentForExtension(const std::string& extension) const;
};
