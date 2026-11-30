#include "TrayIcon.h"
#include "StripWindow.h"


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
        m_strip = nullptr;
    }

    bool TrayIcon::Create(StripWindow& strip)
    {
        m_strip = &strip;

        SDL_Surface* icon = CreatePlaceholderIcon();   // 아래 4) 참고
        m_tray = SDL_CreateTray(icon, "Visibon Camp");
        SDL_DestroySurface(icon);                       // 트레이가 복사해 가므로 바로 지워도 됨
        if (!m_tray) { SDL_Log("SDL_CreateTray failed: %s", SDL_GetError()); return false; }

        SDL_TrayMenu* menu = SDL_CreateTrayMenu(m_tray);
        if (!menu) { SDL_Log("SDL_CreateTrayMenu failed: %s", SDL_GetError()); return false; }

        SDL_TrayEntry* visible = SDL_InsertTrayEntryAt(menu, -1, "캠프 보이기",
            SDL_TRAYENTRY_CHECKBOX | SDL_TRAYENTRY_CHECKED);
        SDL_SetTrayEntryCallback(visible, &TrayIcon::OnToggleVisible, this);

        // "항상 위"도 같은 방식으로
        SDL_TrayEntry* onTop = SDL_InsertTrayEntryAt(menu, -1, "항상 위",
            SDL_TRAYENTRY_CHECKBOX | SDL_TRAYENTRY_CHECKED);
        SDL_SetTrayEntryCallback(onTop, &TrayIcon::OnToggleOnTop, this);

        SDL_InsertTrayEntryAt(menu, -1, nullptr, SDL_TRAYENTRY_BUTTON);  // 구분선

        SDL_TrayEntry* quit = SDL_InsertTrayEntryAt(menu, -1, "종료", SDL_TRAYENTRY_BUTTON);
        SDL_SetTrayEntryCallback(quit, &TrayIcon::OnQuit, this);
        return true;
    }

    //보이기 끄기 콜백
    void SDLCALL TrayIcon::OnToggleVisible(void* userdata, SDL_TrayEntry* entry)
    {
        auto* self = static_cast<TrayIcon*>(userdata);
        // 클릭되면 SDL이 체크 상태를 이미 바꿔놓음 → 바뀐 값을 읽어서 반영
        if (SDL_GetTrayEntryChecked(entry)) SDL_ShowWindow(self->m_strip->GetWindow());
        else                                SDL_HideWindow(self->m_strip->GetWindow());
    }

    //항상 위 토글 콜백
    void SDLCALL TrayIcon::OnToggleOnTop(void* userdata, SDL_TrayEntry* entry)
    {
        auto* self = static_cast<TrayIcon*>(userdata);
        SDL_SetWindowAlwaysOnTop(self->m_strip->GetWindow(), SDL_GetTrayEntryChecked(entry));
    }


    void SDLCALL TrayIcon::OnQuit(void*, SDL_TrayEntry*)
    {
        // 루프를 직접 멈출 수 없으니, 기존 SDL_EVENT_QUIT 처리 경로를 그대로 재사용
        SDL_Event e{};
        e.type = SDL_EVENT_QUIT;
        SDL_PushEvent(&e);
    }
}


