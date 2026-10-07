#include "keyboard.hpp"

void KeyboardDriver::pushKey(const std::string& key) { if (!key.empty()) buffer.push_back(key); }
bool KeyboardDriver::hasKey() const { return !buffer.empty(); }
std::string KeyboardDriver::readKey() {
    if (buffer.empty()) return {};
    std::string key = buffer.front();
    buffer.pop_front();
    return key;
}