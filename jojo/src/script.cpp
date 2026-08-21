#include "script.h"

#include <cctype>
#include <sstream>
#include <vector>

namespace {
    std::string trim(std::string value) {
        const auto first = value.find_first_not_of(" \t\r\n");
        if (first == std::string::npos) return {};
        const auto last = value.find_last_not_of(" \t\r\n");
        return value.substr(first, last - first + 1);
    }

    std::vector<std::string> arguments(const std::string& value) {
        std::vector<std::string> result;
        std::string current;
        char quote = 0;
        bool escaped = false;
        for (char character : value) {
            if (escaped) { current += character; escaped = false; continue; }
            if (character == '\\') { escaped = true; continue; }
            if (quote != 0) {
                if (character == quote) quote = 0;
                else current += character;
                continue;
            }
            if (character == '"' || character == '\'') { quote = character; continue; }
            if (character == ',') { result.push_back(trim(current)); current.clear(); }
            else current += character;
        }
        if (!current.empty() || !result.empty()) result.push_back(trim(current));
        return result;
    }

    std::string unquote(std::string value) {
        value = trim(value);
        if (value.size() >= 2 && ((value.front() == '"' && value.back() == '"') ||
            (value.front() == '\'' && value.back() == '\''))) {
            return value.substr(1, value.size() - 2);
        }
        return value;
    }
}

ScriptEngine::ScriptEngine(ExecuteCommand executeCommand)
    : executeCommand(std::move(executeCommand)) {}

bool ScriptEngine::run(const std::string& source, std::string& error) const {
    std::istringstream input(source);
    std::string line;
    size_t lineNumber = 0;
    while (std::getline(input, line)) {
        ++lineNumber;
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        if (!executeLine(line, error)) {
            error = "script line " + std::to_string(lineNumber) + ": " + error;
            return false;
        }
    }
    return true;
}

bool ScriptEngine::executeLine(const std::string& line, std::string& error) const {
    const auto colon = line.find(':');
    if (line.rfind("if ", 0) == 0 && colon != std::string::npos) {
        const std::string condition = trim(line.substr(3, colon - 3));
        const std::string command = trim(line.substr(colon + 1));
        bool value = false;
        if (condition == "true") value = true;
        else if (condition == "false") value = false;
        else if (condition.rfind("command ", 0) == 0) {
            value = executeCommand(unquote(condition.substr(8)));
        } else {
            error = "unknown condition; use true, false, or command \"...\"";
            return false;
        }
        return !value || executeLine(command, error);
    }

    if (line.rfind("j.", 0) == 0) {
        const auto open = line.find('(');
        if (open == std::string::npos || line.back() != ')') {
            error = "expected j.name(arguments)";
            return false;
        }
        const std::string function = line.substr(2, open - 2);
        const auto args = arguments(line.substr(open + 1, line.size() - open - 2));
        std::string command;
        if (function == "read" && args.size() == 1) command = "read \"" + unquote(args[0]) + "\"";
        else if (function == "write" && args.size() == 2) command = "write \"" + unquote(args[0]) + "\" \"" + unquote(args[1]) + "\"";
        else if (function == "append" && args.size() == 2) command = "append \"" + unquote(args[0]) + "\" \"" + unquote(args[1]) + "\"";
        else if (function == "ping" && args.size() == 1) command = "ping \"" + unquote(args[0]) + "\"";
        else if (function == "logout" && args.empty()) command = "logout";
        else if (function == "pwd" && args.empty()) command = "where";
        else if (function == "ls" && args.empty()) command = "ls";
        else { error = "unknown function or invalid arguments"; return false; }
        return executeCommand(command);
    }

    return executeCommand(line);
}