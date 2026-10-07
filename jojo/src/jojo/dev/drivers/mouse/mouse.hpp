#pragma once

struct MouseState {
    int x = 0;
    int y = 0;
    bool leftButton = false;
    bool rightButton = false;
};

class MouseDriver {
public:
    void moveTo(int x, int y);
    void setButtons(bool left, bool right);
    MouseState state() const;

private:
    MouseState current;
};