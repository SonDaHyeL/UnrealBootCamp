#include "Presentation/Ui/ImGuiLayer.h"

#include <filesystem>

#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include "Core/Paths.h"

namespace vc::presentation
{
    namespace
    {
        // 한글 글꼴: Neo둥근모 Pro (픽셀 글꼴, assets/fonts). 16도트 글꼴이라 16px에서 가장 또렷하다
        // 바꿔 보려면 kFontFile만 고친다 (예: "fonts/dunggeunmo.ttf"). 파일이 없으면 Windows 기본 "맑은 고딕"으로
        constexpr const char* kFontFile = "fonts/neodunggeunmopro-regular.ttf";
        constexpr float kFontSize = 14.0f;   // 16이 도트와 1:1 (가장 또렷), 14는 조금 작게

        void SetupKoreanFont()
        {
            ImGuiIO& io = ImGui::GetIO();
            const std::string pixelFont = vc::core::AssetPath(kFontFile);
            if (std::filesystem::exists(vc::core::PathFromUtf8(pixelFont)))
            {
                ImFontConfig config;
                config.PixelSnapH = true;   // 글자를 픽셀 칸에 맞춘다 (번지지 않게)
                config.OversampleH = 1;     // 픽셀 글꼴은 부드럽게 뭉개지 않는다
                config.OversampleV = 1;
                if (io.Fonts->AddFontFromFileTTF(pixelFont.c_str(), kFontSize, &config)) return;
                SDL_Log("Pixel font failed to load: %s", pixelFont.c_str());
            }

            const char* kFallback = "C:/Windows/Fonts/malgun.ttf";
            if (std::filesystem::exists(kFallback))
            {
                io.Fonts->AddFontFromFileTTF(kFallback, kFontSize);
            }
            else
            {
                SDL_Log("Korean font not found: %s (Korean text will show as ?)", kFallback);
            }
        }
        ImVec4 Rgb(int r, int g, int b, float a = 1.0f)
        {
            return ImVec4(r / 255.0f, g / 255.0f, b / 255.0f, a);
        }

        // 오래된 양피지 + 가죽 표지. 글씨는 갈색 잉크 하나로 (버튼도 밝은 종이색이라 같은 잉크로 읽힌다)
        void ApplyParchmentStyle()
        {
            ImGuiStyle& style = ImGui::GetStyle();
            style.WindowPadding = ImVec2(14.0f, 10.0f);
            style.FramePadding = ImVec2(8.0f, 4.0f);
            style.ItemSpacing = ImVec2(8.0f, 6.0f);
            style.WindowRounding = 3.0f;
            style.ChildRounding = 2.0f;
            style.FrameRounding = 2.0f;
            style.PopupRounding = 2.0f;
            style.GrabRounding = 2.0f;
            style.ScrollbarRounding = 2.0f;
            style.ScrollbarSize = 12.0f;
            style.WindowBorderSize = 2.0f;
            style.FrameBorderSize = 1.0f;
            style.PopupBorderSize = 1.0f;

            const ImVec4 ink = Rgb(59, 42, 26);     // 잉크
            const ImVec4 inkFaded = Rgb(128, 104, 76);   // 바랜 잉크 (TextDisabled)
            const ImVec4 paper = Rgb(233, 217, 180);  // 양피지
            const ImVec4 leather = Rgb(107, 74, 43);    // 가죽
            const ImVec4 leatherHi = Rgb(140, 100, 62);
            const ImVec4 none = Rgb(0, 0, 0, 0.0f);

            ImVec4* c = style.Colors;
            c[ImGuiCol_Text] = ink;
            c[ImGuiCol_TextDisabled] = inkFaded;
            c[ImGuiCol_WindowBg] = paper;
            c[ImGuiCol_ChildBg] = none;                 // 스크롤 영역도 종이가 비치게
            c[ImGuiCol_PopupBg] = Rgb(240, 228, 198);
            c[ImGuiCol_Border] = leather;
            c[ImGuiCol_BorderShadow] = none;
            c[ImGuiCol_FrameBg] = Rgb(244, 233, 206);   // 체크박스 · 슬라이더 칸: 새 종이
            c[ImGuiCol_FrameBgHovered] = Rgb(250, 241, 218);
            c[ImGuiCol_FrameBgActive] = Rgb(236, 221, 188);
            c[ImGuiCol_TitleBg] = leather;
            c[ImGuiCol_TitleBgActive] = leather;
            c[ImGuiCol_TitleBgCollapsed] = leather;
            c[ImGuiCol_ScrollbarBg] = Rgb(214, 193, 150, 0.5f);
            c[ImGuiCol_ScrollbarGrab] = leatherHi;
            c[ImGuiCol_ScrollbarGrabHovered] = leather;
            c[ImGuiCol_ScrollbarGrabActive] = Rgb(84, 56, 30);
            c[ImGuiCol_CheckMark] = Rgb(140, 40, 30);     // 붉은 잉크 체크
            c[ImGuiCol_SliderGrab] = leatherHi;
            c[ImGuiCol_SliderGrabActive] = leather;
            c[ImGuiCol_Button] = Rgb(208, 182, 132);   // 두꺼운 종이 버튼
            c[ImGuiCol_ButtonHovered] = Rgb(222, 198, 150);
            c[ImGuiCol_ButtonActive] = Rgb(190, 160, 110);
            c[ImGuiCol_Header] = Rgb(206, 182, 136, 0.8f);  // Selectable · 선택 줄
            c[ImGuiCol_HeaderHovered] = Rgb(218, 196, 152, 0.8f);
            c[ImGuiCol_HeaderActive] = Rgb(196, 170, 122);
            c[ImGuiCol_Separator] = Rgb(176, 148, 104);
            c[ImGuiCol_SeparatorHovered] = leatherHi;
            c[ImGuiCol_SeparatorActive] = leather;
            c[ImGuiCol_ResizeGrip] = none;
            c[ImGuiCol_ResizeGripHovered] = none;
            c[ImGuiCol_ResizeGripActive] = none;
            c[ImGuiCol_PlotHistogram] = Rgb(168, 112, 48);    // ProgressBar
            c[ImGuiCol_PlotHistogramHovered] = Rgb(190, 130, 60);
            c[ImGuiCol_TextSelectedBg] = Rgb(200, 160, 90, 0.5f);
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
        ImGui::StyleColorsLight();   // 위에서 안 정한 색은 밝은 테마 기준으로
        ApplyParchmentStyle();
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

    void ImGuiLayer::BeginFrame()
    {
        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
    }

    void ImGuiLayer::EndFrame(SDL_Renderer* r)
    {
        ImGui::Render();
        ImDrawData* data = ImGui::GetDrawData();

        // 맨 앞 층을 잠깐 빼고 그린다 (Render가 마지막에 붙여 둔다)
        ImDrawList* foreground = ImGui::GetForegroundDrawList();
        ImVector<ImDrawList*> all = data->CmdLists;
        data->CmdLists.find_erase(foreground);
        data->CmdListsCount = data->CmdLists.Size;
        ImGui_ImplSDLRenderer3_RenderDrawData(data, r);
        data->CmdLists = all;
        data->CmdListsCount = all.Size;
        m_foregroundPending = all.contains(foreground);
    }

    void ImGuiLayer::RenderForeground(SDL_Renderer* r)
    {
        if (!m_foregroundPending) return;
        m_foregroundPending = false;

        ImDrawData* data = ImGui::GetDrawData();
        ImVector<ImDrawList*> all = data->CmdLists;
        data->CmdLists.clear();
        data->CmdLists.push_back(ImGui::GetForegroundDrawList());
        data->CmdListsCount = 1;
        ImGui_ImplSDLRenderer3_RenderDrawData(data, r);   // 텍스처 갱신은 EndFrame에서 이미 끝났다
        data->CmdLists = all;
        data->CmdListsCount = all.Size;
    }
}