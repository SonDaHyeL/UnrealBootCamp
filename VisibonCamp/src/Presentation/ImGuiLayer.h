#pragma once
// Dear ImGui 준비 · 프레임 · 정리를 한 곳에 (Game이 ImGui 백엔드 함수를 직접 부르지 않게)

#include <SDL3/SDL.h>

namespace vc::presentation
{
    class ImGuiLayer
    {
    public:
        ImGuiLayer() = default;
        ~ImGuiLayer();
        ImGuiLayer(const ImGuiLayer&) = delete;
        ImGuiLayer& operator=(const ImGuiLayer&) = delete;

        void Init(SDL_Window* window, SDL_Renderer* renderer);
        void Shutdown();   // ※ 렌더러보다 먼저 (글꼴 텍스처를 지운다)

        void ProcessEvent(const SDL_Event& e);

        void BeginFrame();                   // NewFrame
        // Render + 창들 그리기. 맨 앞 층(GetForegroundDrawList: 말풍선)은 빼 두었다가 RenderForeground에서 그린다
        // → 그 사이에 SDL로 그린 것(오른쪽 위 버튼 · 탭) 위로 말풍선이 올라온다
        void EndFrame(SDL_Renderer* r);
        void RenderForeground(SDL_Renderer* r);   // EndFrame 다음에 (같은 프레임)

    private:
        bool m_ready = false;
        bool m_foregroundPending = false;   // EndFrame이 맨 앞 층을 남겨 두었나
    };
}