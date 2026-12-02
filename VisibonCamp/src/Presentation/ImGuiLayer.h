#pragma once
// Dear ImGui 준비&프레임&정리를 한 곳에 (main이 ImGui 백엔드 함수를 직접 부르지 않게)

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
        bool WantsMouse() const;   // 마우스가 ImGui 창 위에 있나

        void BeginFrame();                   // NewFrame
        void EndFrame(SDL_Renderer* r);      // Render + 실제 그리기

    private:
        bool m_ready = false;
    };
}