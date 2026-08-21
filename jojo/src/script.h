#pragma once

#include <functional>
#include <string>

class ScriptEngine {
public:
    using ExecuteCommand = std::function<bool(const std::string&)>;

    explicit ScriptEngine(ExecuteCommand executeCommand);
    bool run(const std::string& source, std::string& error) const;

private:
    ExecuteCommand executeCommand;
    bool executeLine(const std::string& line, std::string& error) const;
};