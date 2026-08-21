#pragma once

#include "kernel.h"

class NetworkMonitor {
public:
    void registerCommands(Kernel* kernel);

private:
    void status(const Command& command) const;
    void interfaces(const Command& command) const;
    void ping(const Command& command) const;
    void dns(const Command& command) const;
    void route(const Command& command) const;
    void connections(const Command& command) const;
    void help(const Command& command) const;
};