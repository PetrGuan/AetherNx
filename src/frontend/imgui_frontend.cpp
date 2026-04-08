#include "imgui_frontend.h"

#include "common/log.h"

#include <imgui.h>
#include "backends/imgui_impl_sdl2.h"
#include <imgui_impl_opengl3.h>

#include <SDL2/SDL.h>

// OpenGL on macOS
#ifdef __APPLE__
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>
#else
#include <GL/glew.h>
#include <GL/gl.h>
#endif

namespace aethernx {

bool ImGuiFrontend::init(const char* title, int width, int height) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) {
        LOG_ERROR(Frontend, "SDL_Init failed: {}", SDL_GetError());
        return false;
    }

    // Use OpenGL 3.2 core profile (max supported on macOS)
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);

    SDL_WindowFlags window_flags = (SDL_WindowFlags)(SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    window_ = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, width, height, window_flags);
    if (!window_) {
        LOG_ERROR(Frontend, "SDL_CreateWindow failed: {}", SDL_GetError());
        SDL_Quit();
        return false;
    }

    gl_context_ = SDL_GL_CreateContext(window_);
    if (!gl_context_) {
        LOG_ERROR(Frontend, "SDL_GL_CreateContext failed: {}", SDL_GetError());
        SDL_DestroyWindow(window_);
        SDL_Quit();
        return false;
    }

    SDL_GL_MakeCurrent(window_, gl_context_);
    SDL_GL_SetSwapInterval(1); // Enable vsync

#ifndef __APPLE__
    // Init GLEW on non-macOS platforms
    glewExperimental = GL_TRUE;
    GLenum glew_err = glewInit();
    if (glew_err != GLEW_OK) {
        LOG_ERROR(Frontend, "glewInit failed: {}", (const char*)glewGetErrorString(glew_err));
        SDL_GL_DeleteContext(gl_context_);
        SDL_DestroyWindow(window_);
        SDL_Quit();
        return false;
    }
#endif

    // Setup Dear ImGui context
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    // Setup Dear ImGui style
    ImGui::StyleColorsDark();

    // Setup Platform/Renderer backends
    ImGui_ImplSDL2_InitForOpenGL(window_, gl_context_);
    ImGui_ImplOpenGL3_Init("#version 150");

    LOG_INFO(Frontend, "ImGui frontend initialized ({}x{})", width, height);
    return true;
}

void ImGuiFrontend::shutdown() {
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();

    if (gl_context_) {
        SDL_GL_DeleteContext(gl_context_);
        gl_context_ = nullptr;
    }
    if (window_) {
        SDL_DestroyWindow(window_);
        window_ = nullptr;
    }
    SDL_Quit();
    LOG_INFO(Frontend, "ImGui frontend shut down");
}

void ImGuiFrontend::beginFrame() {
    // Poll events
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        ImGui_ImplSDL2_ProcessEvent(&event);
        if (event.type == SDL_QUIT) {
            should_close_ = true;
        }
        if (event.type == SDL_WINDOWEVENT &&
            event.window.event == SDL_WINDOWEVENT_CLOSE &&
            event.window.windowID == SDL_GetWindowID(window_)) {
            should_close_ = true;
        }
    }

    // Start the Dear ImGui frame
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    ImGui::NewFrame();

    drawMenuBar();
    if (show_about_) {
        drawAboutWindow();
    }
    hex_viewer_.draw();
}

void ImGuiFrontend::endFrame() {
    ImGui::Render();

    int display_w, display_h;
    SDL_GL_GetDrawableSize(window_, &display_w, &display_h);
    glViewport(0, 0, display_w, display_h);
    glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    SDL_GL_SwapWindow(window_);
}

void ImGuiFrontend::drawMenuBar() {
    if (ImGui::BeginMainMenuBar()) {
        if (ImGui::BeginMenu("File")) {
            if (ImGui::MenuItem("Load ROM...", "Ctrl+O")) {
                // ROM loading is triggered via command line arg or loadRom() call
                // A file dialog would go here in the future
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Exit")) {
                should_close_ = true;
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Emulation")) {
            ImGui::BeginDisabled(true);
            ImGui::MenuItem("Settings...");
            ImGui::EndDisabled();
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Help")) {
            if (ImGui::MenuItem("About")) {
                show_about_ = true;
            }
            ImGui::EndMenu();
        }
        ImGui::EndMainMenuBar();
    }
}

void ImGuiFrontend::drawAboutWindow() {
    ImGui::SetNextWindowSize(ImVec2(400, 220), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(400, 250), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("About AetherNx", &show_about_)) {
        ImGui::Text("AetherNx v0.1.0");
        ImGui::Separator();
        ImGui::Text("Next-generation Nintendo Switch emulator");
        ImGui::Spacing();
        ImGui::Text("Hardware Target: %s", hw_config_.name().c_str());
        ImGui::Text("CPU Cores: %u", hw_config_.cpu_core_count);
        ImGui::Text("RAM: %u MB", static_cast<unsigned>(hw_config_.ram_size / (1024 * 1024)));
        ImGui::Spacing();
        ImGui::Separator();
        if (ImGui::Button("Close")) {
            show_about_ = false;
        }
    }
    ImGui::End();
}

void ImGuiFrontend::loadRom(const std::filesystem::path& path) {
    if (!keys_loaded_) {
        if (keys_path_.empty() || !rom_loader_.loadKeys(keys_path_)) {
            LOG_ERROR(Frontend, "Failed to load keys from {}", keys_path_.string());
            return;
        }
        keys_loaded_ = true;
    }

    LOG_INFO(Frontend, "Loading ROM: {}", path.string());
    loaded_rom_ = rom_loader_.loadXci(path);

    if (loaded_rom_.valid) {
        LOG_INFO(Frontend, "ROM loaded successfully! Title ID: {}", loaded_rom_.title_id);
        hex_viewer_.setData(loaded_rom_.main_nso.textSegment(), "main .text");
    } else {
        LOG_ERROR(Frontend, "Failed to load ROM: {}", path.string());
    }
}

} // namespace aethernx
