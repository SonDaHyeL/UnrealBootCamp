#pragma once
// 화면 오른쪽 위의 HUD: 버튼 · 탭 줄(원정 탭 · 일지 · 재화 · 메뉴 · 톱니바퀴)과 그 버튼이 여는 창들
// (큰 책 · 모험 일지 · 설정 · 만남 알림창)의 자리 · 열림 상태 · 그리기.
// 게임 상태는 읽기만 한다. 창에서 누른 것은 HudResult로 돌려주고, 실행 · 소리는 Game이 한다

#include <vector>

#include <SDL3/SDL.h>

#include "Presentation/Ui/Panel/CampPanel.h"
#include "Presentation/DisplaySettings.h"
#include "Presentation/RenderConstants.h"
#include "Simulation/Camp.h"

namespace vc::presentation
{
    constexpr int kHudPanelHeight = 400;   // 기획서: 띠 위로 약 400px (창들이 열리는 칸)

    // 버튼 · 탭 줄의 항목 (None = 아무것도 아님)
    enum class HudButton { None, Menu, Settings, Expedition, Journal, Resources };

    // 이번 프레임에 창에서 누른 것
    struct HudResult
    {
        std::vector<PanelAction> actions;   // 큰 책 · 만남 알림창 · 쪽지 (그린 순서)
        bool panelTabChanged = false;        // 큰 책의 책갈피를 넘겼다
        SettingsResult settings = SettingsResult::None;
        bool closeJournal = false;           // 일지 창의 [접기]
    };

    class Hud
    {
    public:
        // ── 열림 상태 ──
        bool IsPanelOpen() const { return m_panelOpen; }
        bool IsSettingsOpen() const { return m_settingsOpen; }
        bool IsJournalOpen() const { return m_journalOpen; }
        void SetPanelOpen(bool open) { m_panelOpen = open; }
        void SetSettingsOpen(bool open) { m_settingsOpen = open; }
        void SetJournalOpen(bool open) { m_journalOpen = open; }
        void ToggleResources() { m_resourcesOpen = !m_resourcesOpen; }
        bool AnyWindowOpen() const { return m_panelOpen || m_journalOpen || m_settingsOpen; }

        // 매 프레임 (그리기 전): 배치 · 안 읽은 일지 · 마우스가 올라간 버튼
        void Update(const StripLayout& layout, const vc::sim::Camp& camp, CampPanelState& state, SDL_FPoint mouse);

        // 버튼 · 탭 줄에서 p 아래의 항목 (지난 Update의 배치 기준). 원정이 없으면 원정 탭은 없다
        HudButton ButtonAt(SDL_FPoint p) const;
        bool IsOverButtons() const { return m_hover != HudButton::None; }   // 지난 Update의 마우스

        // 열린 창 · 쪽지 · 팝업 위인가 (클릭 · 휠을 ImGui에 넘길지)
        bool IsOverWindows(SDL_FPoint mouse, const vc::sim::Camp& camp, const std::vector<PlacedNote>& notes) const;

        // 재화 탭에서 마우스가 올라간 줄 (말풍선 자리: x = 탭 왼쪽, y = 줄 가운데)
        bool ResourceRowAt(SDL_FPoint mouse, vc::sim::Resource& outResource, float& outX, float& outY) const;

        // ImGui 프레임 안에서: 열린 창들 + 쪽지. 끝나면 팝업 자리를 기억한다
        HudResult DrawWindows(const vc::sim::Camp& camp, const PanelArt& art, CampPanelState& state,
            DisplaySettings& display, float currentHour, const std::vector<PlacedNote>& notes, vc::sim::TimeSec now);
        void ForgetPopups() { m_popupRects.clear(); }   // ImGui 프레임을 건너뛴 프레임

        // ImGui 밖에서 SDL로: 버튼 · 탭 줄 (패널이 닫혀 있어도 ImGui 프레임을 돌리지 않게)
        void DrawButtons(SDL_Renderer* r, const vc::sim::Camp& camp, vc::sim::TimeSec now) const;

    private:
        struct ButtonRects
        {
            SDL_FRect settings{};
            SDL_FRect menu{};
            SDL_FRect resources{};
            SDL_FRect journal{};
            SDL_FRect expedition{};
        };
        ButtonRects MakeButtonRects(const vc::sim::Camp& camp) const;

        SDL_FRect PanelRect() const;
        SDL_FRect SettingsRect() const;
        SDL_FRect JournalRect() const;
        SDL_FRect EncounterRect() const;
        void RememberPopupRects();

        StripLayout m_layout;
        ButtonRects m_buttons;
        bool m_hasExpeditions = false;

        bool m_panelOpen = false;
        bool m_settingsOpen = false;
        bool m_journalOpen = false;
        bool m_resourcesOpen = false;   // 재화 탭을 위로 펼쳤나
        int m_journalUnread = 0;        // 안 읽은 소식 수 (일지 버튼의 빨간 숫자)
        HudButton m_hover = HudButton::None;

        std::vector<SDL_FRect> m_popupRects;   // 지난 ImGui 프레임에 열려 있던 팝업 자리 (IsOverWindows에 더한다)
    };
}
