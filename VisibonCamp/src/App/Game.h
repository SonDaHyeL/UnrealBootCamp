#pragma once

// 게임 전체의 흐름: 초기화 → 메인 루프 → 정리.
// main.cpp는 이 클래스를 만들고 Init · Run만 부른다. 정리는 소멸자가 한다 (RAII)

#include <filesystem>
#include <random>
#include <vector>

#include <SDL3/SDL.h>

#include "Platform/StripWindow.h"
#include "Platform/TrayIcon.h"

#include "Presentation/CampPanel.h"
#include "Presentation/ImGuiLayer.h"
#include "Presentation/StripScene.h"
#include "Presentation/BackgroundLayer.h"
#include "Presentation/DisplaySettings.h"
#include "Presentation/SkyLayer.h"

#include "Simulation/Camp.h"

namespace vc::app
{
    class Game
    {
    public:
        Game() = default;
        ~Game();   // Shutdown — main이 어디서 끝나든 저장 · 정리된다
        Game(const Game&) = delete;
        Game& operator=(const Game&) = delete;

        bool Init();       // 실패하면 false (원인은 로그 · 에러 창)
        void Run();        // 종료할 때까지 루프
        void Shutdown();   // 저장 + 정리. 여러 번 불려도 안전

    private:
        // ── 루프의 단계들 ──
        void HandleEvents();
        void HandleClick(SDL_FPoint point);
        void SyncPanelHeight();
        void UpdateClickThrough(bool overPanel, SDL_FPoint mouse);
        SDL_FPoint GetMouseInWindow() const;   // 전역 마우스 → 창 안 좌표
        void Render(const presentation::StripLayout& layout, double appTime, sim::TimeSec nowSec);
        void DrawPanel(const presentation::StripLayout& layout, sim::TimeSec nowSec);
        void LimitFrameRate(Uint64 frameStartNs) const;
        void Save() const;
        void StartNewLegend();   // 전설로 남긴 직후: 패널 · 장면 초기화

        SDL_FRect PanelRect(const presentation::StripLayout& layout) const;

        // ※ 정리 순서는 Shutdown에서 직접 정한다 (멤버 소멸 순서에 기대지 않음)
        platform::StripWindow m_strip;
        platform::TrayIcon m_tray;
        presentation::ImGuiLayer m_imgui;
        presentation::StripScene m_scene;
        presentation::BackgroundLayer m_background;   // 배경
        presentation::DisplaySettings m_display;
        presentation::SkyLayer m_sky;                 // 머리 공간: 해 · 달 · 새
        sim::Camp m_camp;
        presentation::CampPanelState m_panelState;
        std::filesystem::path m_savePath;

        bool m_sdlReady = false;      // SDL_Init 성공 (→ SDL_Quit 필요)
        bool m_initialized = false;   // 전부 준비됨 (→ 저장해도 됨)
        bool m_running = false;
        bool m_panelOpen = false;
        Uint64 m_startNs = 0;         // 연출 타이머 기준
        Uint64 m_prevNs = 0;          // dt 계산용


        //대화 상호작용
        void UpdateCampfireTalk(double appTime);
        void ScheduleNextTalk(double appTime);

        std::mt19937 m_rng{ std::random_device{}() };   // 연출용 난수 (저장되지 않으니 시드가 필요 없다)
        double m_nextTalkTime = 0.0;


        // ── 건물 쪽지 ──
        struct NotePlacement
        {
            SDL_FRect rect{};       // 쪽지 창 (화면 좌표)
            float anchorX = 0.0f;   // 건물 가운데 x (화면 밖일 수도 있다)
            int arrow = 0;          // -1 건물이 왼쪽 밖, +1 오른쪽 밖, 0 화면 안
        };
        bool PlaceNote(const presentation::StripLayout& layout, int facilityIndex, NotePlacement& out) const;
        void DrawNotes(const presentation::StripLayout& layout, sim::TimeSec nowSec);
        void ToggleNote(int facilityIndex);
        bool AnyUiOpen() const { return m_panelOpen || !m_openNotes.empty(); }
        bool IsOverUi(const presentation::StripLayout& layout, SDL_FPoint mouse) const;

        std::vector<int> m_openNotes;   // 열린 쪽지 (시설 번호, 연 순서)
        int m_focusNote = -1;           // 다음 프레임에 맨 앞으로 올릴 쪽지
        bool m_overUi = false;          // 마우스가 큰 책 · 쪽지 위에 있나 (지난 프레임, 전역 마우스 기준)
    };
}