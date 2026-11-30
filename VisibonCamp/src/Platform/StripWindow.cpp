#include "StripWindow.h"

namespace vc::platform
{
    StripWindow::~StripWindow()
    {
        Destroy();
    }

    bool StripWindow::Create(const Config& config)
    {
        m_config = config;

        SDL_WindowFlags flags = SDL_WINDOW_TRANSPARENT   // 픽셀 알파 0인 곳은 바탕화면이 보임
                              | SDL_WINDOW_BORDERLESS
                              | SDL_WINDOW_UTILITY       // 작업 표시줄/Alt+Tab에 안 나옴
                              | SDL_WINDOW_HIDDEN;       // 위치를 잡은 뒤에 보여준다
        if (m_config.alwaysOnTop)
        {
            flags |= SDL_WINDOW_ALWAYS_ON_TOP;
        }

        // 크기는 DockToWorkArea에서 다시 잡으므로 임시값으로 만든다.
        m_window = SDL_CreateWindow("Visibon Camp", 640, m_config.height, flags);
        if (!m_window)
        {
            SDL_Log("SDL_CreateWindow failed: %s", SDL_GetError());
            return false;
        }

        m_renderer = SDL_CreateRenderer(m_window, nullptr);
        if (!m_renderer)
        {
            SDL_Log("SDL_CreateRenderer failed: %s", SDL_GetError());
            Destroy();
            return false;
        }
        SDL_SetRenderDrawBlendMode(m_renderer, SDL_BLENDMODE_BLEND);

        DockToWorkArea();
        SDL_ShowWindow(m_window);
        return true;
    }

    void StripWindow::Destroy()
    {
        if (m_renderer)
        {
            SDL_DestroyRenderer(m_renderer);
            m_renderer = nullptr;
        }
        if (m_window)
        {
            SDL_DestroyWindow(m_window);
            m_window = nullptr;
        }
    }

    void StripWindow::DockToWorkArea()
    {
        if (!m_window)
        {
            return;
        }

        SDL_DisplayID display = SDL_GetDisplayForWindow(m_window);
        if (display == 0)
        {
            display = SDL_GetPrimaryDisplay();
        }

        // Usable bounds = 작업 표시줄을 뺀 영역 (Win32 SPI_GETWORKAREA와 같음)
        SDL_Rect area{};
        if (!SDL_GetDisplayUsableBounds(display, &area))
        {
            SDL_Log("SDL_GetDisplayUsableBounds failed: %s", SDL_GetError());
            return;
        }

        m_width = area.w;
        SDL_SetWindowSize(m_window, area.w, m_config.height);
        SDL_SetWindowPosition(m_window, area.x, area.y + area.h - m_config.height);
    }
}
