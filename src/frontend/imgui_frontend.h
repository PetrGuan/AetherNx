#pragma once

#include "core/hardware/hardware_config.h"

struct SDL_Window;
using SDL_GLContext = void*;

namespace aethernx {

class ImGuiFrontend {
public:
    bool init(const char* title, int width, int height);
    void shutdown();
    void beginFrame();
    void endFrame();
    bool shouldClose() const { return should_close_; }

    void setHardwareConfig(const HardwareConfig& config) { hw_config_ = config; }

private:
    void drawMenuBar();
    void drawAboutWindow();

    SDL_Window* window_ = nullptr;
    SDL_GLContext gl_context_ = nullptr;
    bool should_close_ = false;
    bool show_about_ = false;
    HardwareConfig hw_config_ = HardwareConfig::Switch1();
};

} // namespace aethernx
