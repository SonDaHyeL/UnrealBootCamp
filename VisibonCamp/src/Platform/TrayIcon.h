#pragma once
#include <SDL3/SDL.h>

namespace vc::platform
{
    class StripWindow;

    class TrayIcon
    {
    public:
        TrayIcon() = default;
        ~TrayIcon();
        TrayIcon(const TrayIcon&) = delete;
        TrayIcon& operator=(const TrayIcon&) = delete;

        bool Create(StripWindow& strip);
        void Destroy();

    private:
        // SDL 콜백은 C 함수 포인터라 멤버 함수를 바로 못 넘김 → static 함수 + userdata(this)
        static void SDLCALL OnToggleVisible(void* userdata, SDL_TrayEntry* entry);
        static void SDLCALL OnToggleOnTop(void* userdata, SDL_TrayEntry* entry);
        static void SDLCALL OnQuit(void* userdata, SDL_TrayEntry* entry);

        SDL_Tray* m_tray = nullptr;
        StripWindow* m_strip = nullptr;
    };
}

