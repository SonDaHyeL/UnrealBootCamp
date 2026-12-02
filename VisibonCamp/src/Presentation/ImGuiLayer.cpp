#include "ImGuiLayer.h"

#include <filesystem>

#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

namespace vc::presentation
{
    namespace
    {
        // 한글 글꼴. 개발 중엔 Windows 기본 "맑은 고딕"
        // (배포 때는 라이선스가 자유로운 픽셀 글꼴을 assets/fonts에 넣어 교체할 것)
        void SetupKoreanFont()
        {
            const char* kFontPath = "C:/Windows/Fonts/malgun.ttf";
            if (std::filesystem::exists(kFontPath))
            {
                ImGui::GetIO().Fonts->AddFontFromFileTTF(kFontPath, 16.0f);
            }
            else
            {
                SDL_Log("Korean font not found: %s (Korean text will show as ?)", kFontPath);
            }
        }
    }

    ImGuiLayer::~ImGuiLayer()
    {
        Shutdown();
    }

    void ImGuiLayer::Init(SDL_Window* window, SDL_Renderer* renderer)
    {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGui::GetIO().IniFilename = nullptr;   // imgui.ini 안 만들기 (패널 위치는 코드로 고정)
        ImGui::StyleColorsDark();
        SetupKoreanFont();
        ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
        ImGui_ImplSDLRenderer3_Init(renderer);
        m_ready = true;
    }

    void ImGuiLayer::Shutdown()
    {
        if (!m_ready) return;   // 두 번 불려도 안전하게 (명시적 호출 + 소멸자)
        ImGui_ImplSDLRenderer3_Shutdown();
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
        m_ready = false;
    }

    void ImGuiLayer::ProcessEvent(const SDL_Event& e)
    {
        ImGui_ImplSDL3_ProcessEvent(&e);
    }

    bool ImGuiLayer::WantsMouse() const
    {
        return ImGui::GetIO().WantCaptureMouse;
    }

    void ImGuiLayer::BeginFrame()
    {
        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
    }

    void ImGuiLayer::EndFrame(SDL_Renderer* r)
    {
        ImGui::Render();
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), r);
    }
}