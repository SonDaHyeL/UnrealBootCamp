
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include <shellapi.h>   // SHQueryUserNotificationState (shell32.lib는 VS 기본 링크 목록에 있음)

#include <algorithm>

#include "StripWindow.h"

namespace vc::platform
{
    StripWindow::~StripWindow()
    {
        Destroy();
    }

    bool StripWindow::Create(const Config& config) //TRANSPARENT | BORDERLESS | UTILITY | ALWAYS_ON_TOP 옵션으로 윈도우 창을 만듦
    {
        m_config = config;
        m_headroom = config.headroom < 0 ? 0 : config.headroom;
        m_alwaysOnTop = config.alwaysOnTop;
        m_alpha = 255;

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

        // ※ HWND는 창이 만들어진 "뒤"에만 얻을 수 있다 (m_window가 있어야 함).
        //HWND는 Windows에서 윈도우를 식별하는 핸들 타입!
        //SDL_GetWindowProperties(m_window): SDL 윈도우의 속성 목록을 가져옴.
        //SDL_GetPointerProperty() : 속성 목록에서 포인터 형태의 값을 가져옴.
        //SDL_PROP_WINDOW_WIN32_HWND_POINTER : Windows의 HWND를 가져오기 위한 속성 이름.
        m_hwnd = SDL_GetPointerProperty(SDL_GetWindowProperties(m_window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);
        if (m_hwnd) {
            HWND hwnd = static_cast<HWND>(m_hwnd);
            //GWL_STYLE: 일반 윈도우 스타일, GWL_EXSTYLE: 확장 윈도우 스타일 | WS_EX_LAYERED : 윈도우를 Layered Window로 설정
            SetWindowLongPtrW(hwnd, GWL_EXSTYLE, GetWindowLongPtrW(hwnd, GWL_EXSTYLE) | WS_EX_LAYERED);
            SetLayeredWindowAttributes(hwnd, 0, 255, LWA_ALPHA); // (대상 윈도우, 색상 키, 투명도, 알파값(투명도 설정))
        }
        else
        {
            // 로그는 영어로 (콘솔 코드페이지 때문에 한글이 깨짐)
            SDL_Log("Failed to get HWND, click-through disabled: %s", SDL_GetError());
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
        // 창이 사라졌으니 옛 핸들을 쓰지 않도록 초기화
        m_hwnd = nullptr;
        m_clickThrough = false;
    }

    //SDL_GetDisplayUsableBounds로 작업 표시줄을 뺀 영역을 구함. 
    //창을 화면 폭 × 96px 크기로 만들어 작업 표시줄 바로 위에 붙임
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
        const int totalHeight = GetTotalHeight();

        SDL_SetWindowSize(m_window, area.w, totalHeight);
        SDL_SetWindowPosition(m_window, area.x, area.y + area.h - totalHeight);
    }


    void StripWindow::SetClickThrough(bool enabled) {
        if (!m_hwnd || enabled == m_clickThrough) return; //바뀔 때만 호출

        HWND hwnd = static_cast<HWND>(m_hwnd);
        LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
        ex = enabled ? (ex | WS_EX_TRANSPARENT) : (ex & ~WS_EX_TRANSPARENT);
        SetWindowLongPtrW(hwnd, GWL_EXSTYLE, ex);
        m_clickThrough = enabled;
    }

    void StripWindow::PassClickBehind(Uint8 sdlButton)
    {
        DWORD down = 0;
        switch (sdlButton)
        {
        case SDL_BUTTON_LEFT:   down = MOUSEEVENTF_LEFTDOWN; break;
        case SDL_BUTTON_RIGHT:  down = MOUSEEVENTF_RIGHTDOWN; break;
        case SDL_BUTTON_MIDDLE: down = MOUSEEVENTF_MIDDLEDOWN; break;
        default: return;
        }
        if (!m_hwnd) return;

        // 누른 순간 이 창이 마우스를 붙잡았으면(캡처) 놓아 준다. 안 그러면 다시 보낸 누르기도 이 창으로 온다
        ReleaseCapture();
        SetClickThrough(true);
        m_passingClick = true;

        INPUT input{};
        input.type = INPUT_MOUSE;
        input.mi.dwFlags = down;   // 위치는 지금 커서 그대로
        SendInput(1, &input, sizeof(INPUT));
    }

    bool StripWindow::UpdatePassingClick()
    {
        if (!m_passingClick) return false;
        const bool held = (GetAsyncKeyState(VK_LBUTTON) | GetAsyncKeyState(VK_RBUTTON) | GetAsyncKeyState(VK_MBUTTON)) & 0x8000;
        if (!held) m_passingClick = false;
        return m_passingClick;
    }

    void StripWindow::SetAlwaysOnTop(bool on)
    {
        if (!m_window || on == m_alwaysOnTop) return;
        if (SDL_SetWindowAlwaysOnTop(m_window, on)) m_alwaysOnTop = on;
        else SDL_Log("SDL_SetWindowAlwaysOnTop failed: %s", SDL_GetError());
    }

    void StripWindow::SetOpacity(float opacity)
    {
        if (!m_hwnd) return;
        const BYTE alpha = static_cast<BYTE>(std::clamp(opacity, 0.5f, 1.0f) * 255.0f + 0.5f);
        if (alpha == m_alpha) return;
        // Create에서 WS_EX_LAYERED와 함께 255로 잡아 둔 값을 바꾼다
        SetLayeredWindowAttributes(static_cast<HWND>(m_hwnd), 0, alpha, LWA_ALPHA);
        m_alpha = alpha;
    }

    bool IsFullscreenAppRunning()
    {
        QUERY_USER_NOTIFICATION_STATE state{};
        if (FAILED(SHQueryUserNotificationState(&state))) return false;
        return state == QUNS_BUSY                      // 전체화면 창 (영상 · 보더리스 게임 등)
            || state == QUNS_RUNNING_D3D_FULL_SCREEN   // 독점 전체화면 게임
            || state == QUNS_PRESENTATION_MODE;        // 발표 모드
    }

    void StripWindow::SetPanelHeight(int height)
    {
        m_panelHeight = height < 0 ? 0 : height;
        DockToWorkArea();   // 아래쪽(띠)은 그대로 두고 위로 늘어나도록 위치를 다시 잡는다
    }

    void StripWindow::SetHeadroom(int height)
    {
        m_headroom = height < 0 ? 0 : height;
        DockToWorkArea();   // 띠 위치는 그대로, 위로만 늘었다 줄었다
    }

    void StripWindow::SetStripHeight(int height)
    {
        m_config.height = height < 1 ? 1 : height;
        DockToWorkArea();   // 아래(작업 표시줄 위)에 붙은 채로 위로 늘었다 줄었다
    }
}
