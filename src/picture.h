#pragma once
#include "imgui.h"
#include "imgui_impl_opengl3.h"
#include <SDL.h>
#include <SDL_opengl.h>
#include <cstdio>
#include <string>
#include <vector>

// Draws the app into a file instead of a window, to check a change or make a picture for the README.
struct PictureRun
{
    struct Step { double time; float x, y; int button; };

    std::string file;
    std::vector<Step> steps;
    std::string typed; // sent after the last step, with Enter at the end
    int typed_frame = 0;
    bool types_now = false;
    bool drops_now = false;
    std::string dropped;
    size_t next = 0;

    bool IsOn() const { return !file.empty(); }

    void ReadInput(const char* text)
    {
        Step step;
        int down = 0, used = 0;
        while (sscanf(text, "%lf,%f,%f,%d%n", &step.time, &step.x, &step.y, &down, &used) == 4)
        {
            step.button = down;
            steps.push_back(step);
            text += used;
            if (*text != ';')
                break;
            ++text;
        }
    }

    void SendInput()
    {
        ImGuiIO& io = ImGui::GetIO();
        for (; next < steps.size() && steps[next].time <= ImGui::GetTime(); ++next)
        {
            io.AddMousePosEvent(steps[next].x, steps[next].y);
            io.AddMouseButtonEvent(0, steps[next].button == 1);
            io.AddMouseButtonEvent(1, steps[next].button == 2);
            drops_now |= steps[next].button == 6; // the file given with --picture-drop
            types_now |= steps[next].button == 3; // in place of a button: type the text here and not at the end
            if (steps[next].button == 4 || steps[next].button == 5)
                io.AddMouseWheelEvent(0.0f, steps[next].button == 4 ? 1.0f : -1.0f);
        }
        if (typed.empty() || (!types_now && (next < steps.size() || (!steps.empty() && ImGui::GetTime() < steps.back().time + 0.3))))
            return;
        ++typed_frame;
        if (typed_frame == 1)
            io.AddInputCharactersUTF8(typed.c_str());
        else if (typed_frame == 10 || typed_frame == 11)
            io.AddKeyEvent(ImGuiKey_Enter, typed_frame == 10);
    }

    bool IsTime() const { return ImGui::GetTime() > (steps.empty() ? 3.0 : steps.back().time + (typed.empty() ? 0.7 : 1.8)); }

    bool Save(int width, int height) const
    {
        // A hidden window has no pixels to read, so this goes through a texture.
        const auto gen = (PFNGLGENFRAMEBUFFERSPROC)SDL_GL_GetProcAddress("glGenFramebuffers");
        const auto bind = (PFNGLBINDFRAMEBUFFERPROC)SDL_GL_GetProcAddress("glBindFramebuffer");
        const auto attach = (PFNGLFRAMEBUFFERTEXTURE2DPROC)SDL_GL_GetProcAddress("glFramebufferTexture2D");
        if (!gen || !bind || !attach)
            return false;
        GLuint frame = 0, texture = 0;
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        gen(1, &frame);
        bind(GL_FRAMEBUFFER, frame);
        attach(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
        glViewport(0, 0, width, height);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(0, width, height, 24, SDL_PIXELFORMAT_RGB24);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        for (int y = 0; y < height; ++y)
            glReadPixels(0, height - 1 - y, width, 1, GL_RGB, GL_UNSIGNED_BYTE, (char*)surface->pixels + y * surface->pitch);
        const bool saved = SDL_SaveBMP(surface, file.c_str()) == 0;
        SDL_FreeSurface(surface);
        bind(GL_FRAMEBUFFER, 0);
        return saved;
    }
};
