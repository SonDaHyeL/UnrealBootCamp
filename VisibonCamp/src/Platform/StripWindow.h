#pragma once

#include <SDL3/SDL.h>

namespace vc::platform
{
    // 화면 하단(작업 표시줄 바로 위)에 붙는 투명 띠 창.
    // 기획서: 띠 모드 = 화면 폭 x 약 96px, 항상 위, 작업 표시줄에 안 보임.
    class StripWindow
    {
    public:
        struct Config
        {
            int height = 96;          // 띠 높이 (논리 픽셀)
            bool alwaysOnTop = true;
        };

        StripWindow() = default;
        ~StripWindow();

        StripWindow(const StripWindow&) = delete;
        StripWindow& operator=(const StripWindow&) = delete;

        bool Create(const Config& config);
        void Destroy();

        // 창이 있는 모니터의 작업 영역(작업 표시줄 제외) 하단에 다시 붙인다.
        // 모니터/해상도/작업 표시줄 위치가 바뀌었을 때 호출.
        void DockToWorkArea();

        SDL_Window* GetWindow() const { return m_window; }
        SDL_Renderer* GetRenderer() const { return m_renderer; }
        int GetWidth() const { return m_width; }
        int GetHeight() const { return m_config.height; }

    private:
        Config m_config{};
        SDL_Window* m_window = nullptr;
        SDL_Renderer* m_renderer = nullptr;
        int m_width = 0;
    };
}
