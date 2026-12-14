#pragma once
#include "Input.h"

namespace roundpc {

class Window {
    static LRESULT CALLBACK procedure(HWND handle, UINT message, WPARAM wp, LPARAM lp);
    LRESULT dispatch(UINT message, WPARAM wp, LPARAM lp);
    HWND native = nullptr;
    Game& game;
    Controller* controller;
    bool fullscreen = false, minimized = false, active = false, resizing = false;
    bool pauseOnReturn = false;
    WINDOWPLACEMENT placement{};
    RECT formerBounds{};
    void focusLost();
    void toggle();
public:
    bool closing = false;
    Input input;
    explicit Window(Game& model, Controller* controls = nullptr);
    ~Window();
    HWND handle() const { return native; }
    bool suspended() const { return !active || minimized || resizing; }
    void syncDisplay();
    void pauseIfNeeded();
    bool dimensions(int& width, int& height) const;
};

int diagnostics(bool inputOnly);

} // namespace roundpc
