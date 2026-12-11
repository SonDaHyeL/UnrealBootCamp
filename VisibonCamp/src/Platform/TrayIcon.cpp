#include "TrayIcon.h"


namespace {
    SDL_Surface* CreatePlaceholderIcon()
    {
        SDL_Surface* s = SDL_CreateSurface(16, 16, SDL_PIXELFORMAT_RGBA32);
        // 투명으로 채운 뒤 SDL_FillSurfaceRect로 통나무 / 빨강 / 주황 / 노랑 사각형
        // 색은 SDL_MapSurfaceRGBA(s, r, g, b, a)

        if (!s) return nullptr;
        SDL_FillSurfaceRect(s, nullptr, SDL_MapSurfaceRGBA(s, 0, 0, 0, 0));        // 배경 투명

        SDL_Rect logs{ 2, 13, 12, 2 };  SDL_FillSurfaceRect(s, &logs, SDL_MapSurfaceRGBA(s, 110, 66, 38, 255));   // 통나무
        SDL_Rect outer{ 4,  3,  8, 10 }; SDL_FillSurfaceRect(s, &outer, SDL_MapSurfaceRGBA(s, 214, 72, 32, 255));   // 빨강
        SDL_Rect middle{ 5,  6,  6,  7 }; SDL_FillSurfaceRect(s, &middle, SDL_MapSurfaceRGBA(s, 244, 146, 44, 255));  // 주황
        SDL_Rect inner{ 6,  9,  4,  4 }; SDL_FillSurfaceRect(s, &inner, SDL_MapSurfaceRGBA(s, 255, 226, 120, 255)); // 노랑

        return s;
    }
}

namespace vc::platform {   

    TrayIcon::~TrayIcon() { Destroy(); }

    void TrayIcon::Destroy()
    {
        if (m_tray) { SDL_DestroyTray(m_tray); m_tray = nullptr; }
        m_visibleEntry = nullptr;   // 메뉴 항목은 트레이와 함께 사라진다
        m_onTopEntry = nullptr;
    }

    bool TrayIcon::Create()
    {
        m_eventType = SDL_RegisterEvents(1);   // 실패하면 0 → 메뉴의 보이기 · 항상 위는 아무 일도 안 함
        if (m_eventType == 0) SDL_Log("SDL_RegisterEvents failed: %s", SDL_GetError());

        SDL_Surface* icon = CreatePlaceholderIcon();   // 아래 4) 참고
        m_tray = SDL_CreateTray(icon, "Visibon Camp");
        SDL_DestroySurface(icon);                       // 트레이가 복사해 가므로 바로 지워도 됨
        if (!m_tray) { SDL_Log("SDL_CreateTray failed: %s", SDL_GetError()); return false; }

        SDL_TrayMenu* menu = SDL_CreateTrayMenu(m_tray);
        if (!menu) { SDL_Log("SDL_CreateTrayMenu failed: %s", SDL_GetError()); return false; }

        m_visibleEntry = SDL_InsertTrayEntryAt(menu, -1, "캠프 보이기",
            SDL_TRAYENTRY_CHECKBOX | SDL_TRAYENTRY_CHECKED);
        SDL_SetTrayEntryCallback(m_visibleEntry, &TrayIcon::OnToggleVisible, this);
        m_visibleChecked = true;

        // "항상 위"도 같은 방식으로 (실제 값은 Game이 SetOnTopChecked로 맞춘다)
        m_onTopEntry = SDL_InsertTrayEntryAt(menu, -1, "항상 위",
            SDL_TRAYENTRY_CHECKBOX | SDL_TRAYENTRY_CHECKED);
        SDL_SetTrayEntryCallback(m_onTopEntry, &TrayIcon::OnToggleOnTop, this);
        m_onTopChecked = true;

        SDL_InsertTrayEntryAt(menu, -1, nullptr, SDL_TRAYENTRY_BUTTON);  // 구분선

        SDL_TrayEntry* devTools = SDL_InsertTrayEntryAt(menu, -1, "개발자 도구", SDL_TRAYENTRY_BUTTON);
        SDL_SetTrayEntryCallback(devTools, &TrayIcon::OnDevTools, this);

        SDL_TrayEntry* quit = SDL_InsertTrayEntryAt(menu, -1, "종료", SDL_TRAYENTRY_BUTTON);
        SDL_SetTrayEntryCallback(quit, &TrayIcon::OnQuit, this);
        return true;
    }

    void TrayIcon::SetVisibleChecked(bool checked)
    {
        // 클릭하면 SDL이 체크를 먼저 바꿔 놓으므로, 기억한 값과 다를 때 다시 맞춘다
        if (!m_visibleEntry || checked == m_visibleChecked) return;
        SDL_SetTrayEntryChecked(m_visibleEntry, checked);
        m_visibleChecked = checked;
    }

    void TrayIcon::SetOnTopChecked(bool checked)
    {
        if (!m_onTopEntry || checked == m_onTopChecked) return;
        SDL_SetTrayEntryChecked(m_onTopEntry, checked);
        m_onTopChecked = checked;
    }

    void TrayIcon::PushCommand(Command command) const
    {
        if (m_eventType == 0) return;
        SDL_Event e{};
        e.type = m_eventType;
        e.user.code = command;
        SDL_PushEvent(&e);
    }

    //보이기 끄기 콜백: Game이 m_userHidden을 뒤집는다
    void SDLCALL TrayIcon::OnToggleVisible(void* userdata, SDL_TrayEntry* entry)
    {
        auto* self = static_cast<TrayIcon*>(userdata);
        self->m_visibleChecked = SDL_GetTrayEntryChecked(entry);   // SDL이 이미 바꿔 놓은 체크
        self->PushCommand(kToggleVisible);
    }

    //항상 위 토글 콜백: Game이 설정의 alwaysOnTop을 뒤집는다
    void SDLCALL TrayIcon::OnToggleOnTop(void* userdata, SDL_TrayEntry* entry)
    {
        auto* self = static_cast<TrayIcon*>(userdata);
        self->m_onTopChecked = SDL_GetTrayEntryChecked(entry);
        self->PushCommand(kToggleOnTop);
    }


    // 개발자 도구 열기/닫기 (시연 · 테스트용)
    void SDLCALL TrayIcon::OnDevTools(void* userdata, SDL_TrayEntry*)
    {
        static_cast<TrayIcon*>(userdata)->PushCommand(kToggleDevTools);
    }

    void SDLCALL TrayIcon::OnQuit(void*, SDL_TrayEntry*)
    {
        // 루프를 직접 멈출 수 없으니, 기존 SDL_EVENT_QUIT 처리 경로를 그대로 재사용
        SDL_Event e{};
        e.type = SDL_EVENT_QUIT;
        SDL_PushEvent(&e);
    }
}


