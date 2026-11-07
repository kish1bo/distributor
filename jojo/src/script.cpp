#include "script.h"

#include <cctype>
#include <chrono>
#include <sstream>
#include <thread>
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
        for (size_t index = 0; index < value.size(); ++index) {
            const char character = value[index];
            if (character == '\\' && index + 1 < value.size() &&
                (value[index + 1] == '\\' || value[index + 1] == '"' ||
                 value[index + 1] == '\'' || value[index + 1] == ',')) {
                current += value[++index];
                continue;
            }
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

    std::string quoteArgument(const std::string& value) {
        std::string result = "\"";
        for (char character : value) {
            if (character == '\\' || character == '"') result += '\\';
            result += character;
        }
        return result + "\"";
    }

    std::string commandWithArguments(const std::string& name,
                                     const std::vector<std::string>& values) {
        std::string command = name;
        for (const auto& value : values) command += " " + quoteArgument(value);
        return command;
    }

    bool parseInteger(const std::string& text, unsigned long& value) {
        if (text.empty()) return false;
        try {
            size_t consumed = 0;
            value = std::stoul(text, &consumed);
            return consumed == text.size();
        } catch (const std::exception&) {
            return false;
        }
    }
}

ScriptEngine::ScriptEngine(ExecuteCommand executeCommand)
    : executeCommand(std::move(executeCommand)) {}

bool ScriptEngine::run(const std::string& source, std::string& error) const {
    budget = {};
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
    if (++budget.steps > 100000) { error = "script step limit exceeded"; return false; }

    if (line.rfind("sleep ", 0) == 0) {
        unsigned long milliseconds = 0;
        if (!parseInteger(trim(line.substr(6)), milliseconds) || milliseconds > 300000) {
            error = "sleep requires milliseconds between 0 and 300000";
            return false;
        }
        if (budget.sleptMs + milliseconds > 300000) { error = "total sleep limit (5 min) exceeded"; return false; }
        budget.sleptMs += milliseconds;
        std::this_thread::sleep_for(std::chrono::milliseconds(milliseconds));
        return true;
    }

    if (line.rfind("repeat ", 0) == 0) {
        const auto colon = line.find(':');
        if (colon == std::string::npos) { error = "repeat requires count: command"; return false; }
        unsigned long count = 0;
        if (!parseInteger(trim(line.substr(7, colon - 7)), count) || count > 10000) {
            error = "repeat count must be an integer between 0 and 10000";
            return false;
        }
        const std::string command = trim(line.substr(colon + 1));
        if (command.empty()) { error = "repeat requires a command"; return false; }
        for (unsigned long index = 0; index < count; ++index) {
            if (!executeLine(command, error)) return false;
        }
        return true;
    }

    if (line.rfind("assert ", 0) == 0) {
        const std::string condition = trim(line.substr(7));
        bool passed = false;
        if (condition == "true") passed = true;
        else if (condition == "false") passed = false;
        else if (condition.rfind("command ", 0) == 0) {
            passed = executeCommand(unquote(condition.substr(8)));
        } else {
            error = "assert supports true, false, or command \"...\"";
            return false;
        }
        if (!passed) {
            error = "assertion failed";
            return false;
        }
        return true;
    }

    if (line.rfind("set ", 0) == 0) {
        const std::string assignment = trim(line.substr(4));
        return executeCommand("export " + assignment);
    }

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
        std::vector<std::string> values;
        for (const auto& argument : args) values.push_back(unquote(argument));

        std::string command;
        if (function == "read" && values.size() == 1) command = commandWithArguments("read", values);
        else if (function == "write" && values.size() == 2) command = commandWithArguments("write", values);
        else if (function == "append" && values.size() == 2) command = commandWithArguments("append", values);
        else if (function == "ping" && values.size() == 1) command = commandWithArguments("ping", values);
        else if (function == "mkdir" && values.size() == 1) command = commandWithArguments("mkdir", values);
        else if (function == "mkfile" && values.size() == 1) command = commandWithArguments("mkfile", values);
        else if (function == "rm" && values.size() == 1) command = commandWithArguments("rm", values);
        else if (function == "rmdir" && values.size() == 1) command = commandWithArguments("rmdir", values);
        else if (function == "cd" && values.size() == 1) command = commandWithArguments("cd", values);
        else if (function == "find" && values.size() == 1) command = commandWithArguments("where", values);
        else if (function == "logout" && values.empty()) command = "logout";
        else if (function == "pwd" && values.empty()) command = "where";
        else if (function == "ls" && values.empty()) command = "ls";
        else if (function == "env" && values.size() == 1) command = commandWithArguments("env", values);
        else if (function == "export" && values.size() == 2) command = commandWithArguments("export", {values[0] + "=" + values[1]});
        else { error = "unknown function or invalid arguments"; return false; }
        return executeCommand(command);
    }

    return executeCommand(line);
}