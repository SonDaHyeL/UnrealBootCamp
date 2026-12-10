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
    // 음악 줄 칸: 창 칸 아래, 버튼 줄 위에 따로 둔다 (창이 열려도 음악 줄이 창 밑에 붙어 남는다).
    // 곡이 있으면 Game이 창 칸을 이만큼 더 늘린다. 창들은 여전히 맨 위부터 kHudPanelHeight 안에서 열린다
    constexpr int kMusicRowSpace = 22;

    // 버튼 · 탭 줄의 항목 (None = 아무것도 아님)
    enum class HudButton { None, Menu, Settings, Expedition, Journal, Resources,
        MusicVolume, MusicVolumeSlider, MusicPlay, MusicNext, MusicBar, MusicRepeat };

    // 음악 줄이 보여 줄 상태 (Game이 매 프레임 MusicPlayer에서 채운다)
    struct MusicStatus
    {
        bool available = false;   // 틀 곡이 하나라도 있나 (없으면 음악 줄을 숨긴다)
        bool paused = false;
        bool repeat = false;
        float progress = -1.0f;   // 지금 곡 진행 0~1 (-1 = 곡 사이 쉬는 중 · 모름 → 빈 바)
        float volume = 0.0f;      // 음악 볼륨 0~1 (설정의 musicVolume)
    };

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
        bool IsResourcesOpen() const { return m_resourcesOpen; }
        bool AnyWindowOpen() const { return m_panelOpen || m_journalOpen || m_settingsOpen; }

        // 매 프레임 (그리기 전): 배치 · 안 읽은 일지 · 마우스가 올라간 버튼
        void Update(const StripLayout& layout, const vc::sim::Camp& camp, CampPanelState& state, SDL_FPoint mouse,
            const MusicStatus& music);

        HudButton GetHover() const { return m_hover; }
        // 버튼 자리 (지난 Update 기준). 음악 줄 · 메뉴 · 톱니바퀴만 (나머지는 빈 사각형)
        SDL_FRect GetButtonRect(HudButton button) const;
        // 음악 줄: 버튼 줄 바로 위 [멈춤] [다음 곡] ─진행 바─ [반복]. 곡이 없으면 숨는다
        // (자리는 kMusicRowSpace: 창들 아래라서 큰 창이 열려도 가려지지 않는다)
        bool IsMusicRowVisible() const { return m_music.available; }

        // 음량 조절: 음량 버튼을 누르면 위로 세로 조절바가 펼쳐진다 (다시 누르거나 다른 곳을 누르면 접힌다)
        bool IsVolumeOpen() const { return m_volumeOpen && IsMusicRowVisible(); }
        void SetVolumeOpen(bool open) { m_volumeOpen = open; }
        float VolumeAt(SDL_FPoint p) const;   // 조절바에서 이 높이의 볼륨 0~1 (조절바 밖이면 위아래 끝으로 맞춘다)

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
            SDL_FRect musicVolume{};   // 음악 줄 (버튼 줄 위, 오른쪽 끝을 톱니바퀴에 맞춘다) — 맨 왼쪽이 음량
            SDL_FRect musicVolumeSlider{};   // 펼친 조절바 (음량 버튼 바로 위, 접혀 있으면 빈 사각형)
            SDL_FRect musicPlay{};
            SDL_FRect musicNext{};
            SDL_FRect musicBar{};      // 진행 바 (누를 수 있는 칸 = 바 둘레)
            SDL_FRect musicRepeat{};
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
        MusicStatus m_music;
        bool m_volumeOpen = false;

        bool m_panelOpen = false;
        bool m_settingsOpen = false;
        bool m_journalOpen = false;
        bool m_resourcesOpen = false;   // 재화 탭을 위로 펼쳤나
        int m_journalUnread = 0;        // 안 읽은 소식 수 (일지 버튼의 빨간 숫자)
        HudButton m_hover = HudButton::None;

        std::vector<SDL_FRect> m_popupRects;   // 지난 ImGui 프레임에 열려 있던 팝업 자리 (IsOverWindows에 더한다)
    };
}
