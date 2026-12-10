#pragma once
#include <SDL3/SDL.h>

namespace vc::platform
{
    // 트레이 아이콘. 메뉴를 누르면 창을 직접 바꾸지 않고 SDL 이벤트로 "요청"만 보낸다
    // → Game이 설정 값을 바꾸고, 그 값으로 창 · 트레이 체크를 맞춘다 (설정 탭과 어긋나지 않게)
    class TrayIcon
    {
    public:
        // 이벤트의 user.code
        enum Command : Sint32
        {
            kToggleVisible = 1,   // "캠프 보이기"
            kToggleOnTop = 2,     // "항상 위"
            kToggleDevTools = 3,  // "개발자 도구" (시연 · 테스트용)
        };

        TrayIcon() = default;
        ~TrayIcon();
        TrayIcon(const TrayIcon&) = delete;
        TrayIcon& operator=(const TrayIcon&) = delete;

        bool Create();
        void Destroy();

        // 트레이 요청 이벤트의 type (만들기 전 · 실패하면 0)
        Uint32 GetEventType() const { return m_eventType; }

        // 체크 표시를 게임 상태에 맞춘다. 바뀔 때만 OS를 부른다 (매 프레임 불러도 됨)
        void SetVisibleChecked(bool checked);
        void SetOnTopChecked(bool checked);

    private:
        // SDL 콜백은 C 함수 포인터라 멤버 함수를 바로 못 넘김 → static 함수 + userdata(this)
        static void SDLCALL OnToggleVisible(void* userdata, SDL_TrayEntry* entry);
        static void SDLCALL OnToggleOnTop(void* userdata, SDL_TrayEntry* entry);
        static void SDLCALL OnDevTools(void* userdata, SDL_TrayEntry* entry);
        static void SDLCALL OnQuit(void* userdata, SDL_TrayEntry* entry);
        void PushCommand(Command command) const;

        SDL_Tray* m_tray = nullptr;
        SDL_TrayEntry* m_visibleEntry = nullptr;
        SDL_TrayEntry* m_onTopEntry = nullptr;
        bool m_visibleChecked = true;
        bool m_onTopChecked = true;
        Uint32 m_eventType = 0;
    };
}

