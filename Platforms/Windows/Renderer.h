#pragma once
#include "Platform.h"
#include <memory>

namespace roundpc {

struct Capture {
    unsigned width = 0, height = 0;
    std::vector<BYTE> rgba;
};

// Pass a null window for the offscreen diagnostic renderer.
class Renderer {
    class Device;
    std::unique_ptr<Device> gpu;
public:
    explicit Renderer(HWND window);
    ~Renderer();
    bool software() const;
    void draw(const Game& game, const Press& canvas, int width, int height);
    HRESULT present();
    Capture capture(const std::wstring& pngFile);
};

} // namespace roundpc
