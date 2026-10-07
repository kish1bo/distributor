#pragma once

#include <deque>
#include <string>

class KeyboardDriver {
public:
    void pushKey(const std::string& key);
    bool hasKey() const;
    std::string readKey();

private:
    std::deque<std::string> buffer;
};