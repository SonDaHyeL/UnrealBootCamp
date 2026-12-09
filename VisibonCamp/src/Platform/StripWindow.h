#pragma once
// OS창을 다루는 플렛폼 계층.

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
            int headroom = 48;        // 띠 위 투명 공간 (높은 지붕 · 해 · 새). 그린 곳만 화면을 가린다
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

        // true면 클릭이 창을 통과해 뒤쪽(바탕화면 등)으로 간다.
        // 지금은 main에서 히트 영역(사각형) 밖일 때 켠다. 스프라이트가 생기면 알파 마스크로 정밀 판정 예정.
        void SetClickThrough(bool enabled);

        // 방금 이 창이 받은 마우스 누르기를 뒤의 창(바탕화면 등)으로 넘긴다 (목책: 휠은 받고 클릭은 투과).
        // 창을 투과로 바꾸고 같은 버튼 누르기를 다시 보낸다 → 손을 떼는 것은 원래대로 뒤의 창이 받는다.
        // 버튼을 누르고 있는 동안은 투과를 유지한다 (UpdatePassingClick이 떼었는지 본다)
        void PassClickBehind(Uint8 sdlButton);
        bool UpdatePassingClick();   // 넘긴 클릭의 버튼을 아직 누르고 있으면 true (그동안 SetClickThrough(false)를 미룬다)

        // 설정 탭 · 트레이에서. 둘 다 값이 바뀔 때만 OS를 부른다 (매 프레임 불러도 됨)
        void SetAlwaysOnTop(bool on);
        void SetOpacity(float opacity);    // 창 전체 불투명도 0.5 ~ 1.0 (투명 픽셀은 그대로 투명)

        // 창 전체 = 패널 + 머리 공간 + 띠. 아래(띠)는 그대로 두고 위로 늘어난다 (작업 표시줄 위에 다시 붙인다)
        void SetPanelHeight(int height);   // 0이면 패널 닫힘
        int GetPanelHeight() const { return m_panelHeight; }
        void SetHeadroom(int height);      // 0이면 머리 공간 없음
        void SetStripHeight(int height);   // 띠 높이 (게임 크기를 바꿀 때)
        int GetHeadroom() const { return m_headroom; }
        int GetTotalHeight() const { return m_panelHeight + m_headroom + m_config.height; }


    private:
        Config m_config{};
        SDL_Window* m_window = nullptr;
        SDL_Renderer* m_renderer = nullptr;
        int m_width = 0;
        int m_panelHeight = 0;
        int m_headroom = 0;

        void* m_hwnd = nullptr; //실제 타입은 HWND
        bool m_clickThrough = false;
        bool m_passingClick = false;   // PassClickBehind로 넘긴 클릭의 버튼을 아직 누르고 있나
        bool m_alwaysOnTop = true;
        unsigned char m_alpha = 255;   // SetLayeredWindowAttributes에 넘긴 마지막 값
    };

    // 전체화면 앱(독점 전체화면 게임 · 전체화면 영상 · 발표 모드)이 앞에 있나 (Win32 SHQueryUserNotificationState)
    bool IsFullscreenAppRunning();
}
