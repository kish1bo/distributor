#include "mouse.hpp"

void MouseDriver::moveTo(int x, int y) { current.x = x; current.y = y; }
void MouseDriver::setButtons(bool left, bool right) {
    current.leftButton = left;
    current.rightButton = right;
}
MouseState MouseDriver::state() const { return current; }