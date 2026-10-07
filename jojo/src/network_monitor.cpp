#include "network_monitor.h"

#include "console.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>

namespace {
    bool safeHost(const std::string& host) {
        if (host.empty() || host.size() > 253) return false;
        for (unsigned char character : host) {
            if (std::isalnum(character) || character == '.' || character == ':' || character == '-') continue;
            return false;
        }
        return true;
    }

    std::string runCommand(const std::string& command) {
        std::array<char, 512> buffer{};
        std::string output;
        FILE* pipe = _popen(command.c_str(), "r");
        if (!pipe) return "Unable to start diagnostic command.\n";
        while (fgets(buffer.data(), static_cast<int>(buffer.size()), pipe)) output += buffer.data();
        _pclose(pipe);
        return output.empty() ? "No data returned.\n" : output;
    }

    void printPanel(const std::string& title, const std::string& body) {
        Console::println("\033[1;36m+======================================================+\033[0m");
        Console::println("\033[1;36m| NETWORK MONITOR :: " + title + "\033[0m");
        Console::println("\033[1;36m+------------------------------------------------------+\033[0m");
        Console::print(body);
        if (body.empty() || body.back() != '\n') Console::println("");
        Console::println("\033[1;36m+======================================================+\033[0m");
    }
}

void NetworkMonitor::registerCommands(Kernel* kernel) {
    if (!kernel) return;
    kernel->addCommand("netstatus", [this](const Command& command) { status(command); }, SystemState::GUEST, false, "network-monitor");
    kernel->addCommand("netinterfaces", [this](const Command& command) { interfaces(command); }, SystemState::GUEST, false, "network-monitor");
    kernel->addCommand("netping", [this](const Command& command) { ping(command); }, SystemState::GUEST, false, "network-monitor");
    kernel->addCommand("ping", [this](const Command& command) { ping(command); }, SystemState::GUEST, false, "network-monitor");
    kernel->addCommand("netdns", [this](const Command& command) { dns(command); }, SystemState::GUEST, false, "network-monitor");
    kernel->addCommand("netroute", [this](const Command& command) { route(command); }, SystemState::GUEST, false, "network-monitor");
    kernel->addCommand("netconnections", [this](const Command& command) { connections(command); }, SystemState::GUEST, false, "network-monitor");
    kernel->addCommand("nethelp", [this](const Command& command) { help(command); }, SystemState::GUEST, false, "network-monitor");
}

void NetworkMonitor::status(const Command& command) const {
    (void)command;
    printPanel("STATUS", runCommand("ipconfig /all"));
}

void NetworkMonitor::interfaces(const Command& command) const {
    (void)command;
    printPanel("INTERFACES", runCommand("ipconfig /all"));
}

void NetworkMonitor::ping(const Command& command) const {
    if (command.args.empty() || !safeHost(command.args[0])) {
        Console::errormsg("NETPING", "Usage: netping <hostname-or-ip>");
        return;
    }
    printPanel("PING " + command.args[0], runCommand("ping -n 4 " + command.args[0]));
}

void NetworkMonitor::dns(const Command& command) const {
    if (command.args.empty() || !safeHost(command.args[0])) {
        Console::errormsg("NETDNS", "Usage: netdns <hostname-or-ip>");
        return;
    }
    printPanel("DNS " + command.args[0], runCommand("nslookup " + command.args[0]));
}

void NetworkMonitor::route(const Command& command) const {
    (void)command;
    printPanel("ROUTING TABLE", runCommand("route print"));
}

void NetworkMonitor::connections(const Command& command) const {
    (void)command;
    printPanel("TCP CONNECTIONS", runCommand("netstat -ano -p tcp"));
}

void NetworkMonitor::help(const Command& command) const {
    (void)command;
    printPanel("COMMANDS",
        "netstatus                 Show adapter status\n"
        "netinterfaces             Show full adapter details\n"
        "netping <host>            Send four ICMP echo requests\n"
        "netdns <host>             Resolve a host using DNS\n"
        "netroute                  Show the routing table\n"
        "netconnections            Show active TCP connections\n");
}