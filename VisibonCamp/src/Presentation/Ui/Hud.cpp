#include "Presentation/Ui/Hud.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include <imgui.h>
#include <imgui_internal.h>   // 열린 팝업 창 목록 (RememberPopupRects)

#include "Presentation/Ui/ResourceTab.h"

namespace vc::presentation
{
    namespace
    {
        constexpr float kPanelWidth = 560.0f;

        // ── 메뉴 버튼: 오른쪽 위의 둥근 버튼으로 큰 책(패널)을 연다 · 닫는다 ──
        // 도트 원 (지름 13도트 × kPixelScale). 머리 공간(없으면 띠) 오른쪽 끝에 늘 같은 자리. 아이콘: 닫힘 ≡ / 열림 v
        constexpr int kMenuButtonDots = 13;
        constexpr float kMenuButtonSize = static_cast<float>(kMenuButtonDots * kPixelScale);
        constexpr float kMenuButtonMargin = 8.0f;   // 창 오른쪽 끝 · 띠 윗변에서 띄우는 거리
        constexpr float kPanelRightMargin = 8.0f;   // 패널과 창 오른쪽 끝 사이
        constexpr float kMenuButtonGap = 4.0f;      // 버튼 · 재화 탭 · 일지 버튼 사이
        constexpr float kJournalWidth = 360.0f;     // 일지 창 폭 (큰 책보다 좁게)
        constexpr float kSettingsWidth = 380.0f;    // 설정 창 폭
        constexpr float kJournalGap = 6.0f;         // 큰 책과 나란히 열릴 때 사이
        constexpr float kWindowHeight = static_cast<float>(kHudPanelHeight) - 4.0f;

        // 도트 하나 (버튼 중심 기준 dx, dy 도트)
        void FillDot(SDL_Renderer* r, const SDL_FRect& button, int dx, int dy)
        {
            const float s = static_cast<float>(kPixelScale);
            const float cx = button.x + button.w * 0.5f;
            const float cy = button.y + button.h * 0.5f;
            const SDL_FRect dot{ cx + (static_cast<float>(dx) - 0.5f) * s, cy + (static_cast<float>(dy) - 0.5f) * s, s, s };
            SDL_RenderFillRect(r, &dot);
        }

        // 도트 원: 중심에서 radius 도트 안쪽을 채운다
        void FillDotDisc(SDL_Renderer* r, const SDL_FRect& button, float radius)
        {
            const int half = kMenuButtonDots / 2;
            for (int dy = -half; dy <= half; ++dy)
            {
                for (int dx = -half; dx <= half; ++dx)
                {
                    if (static_cast<float>(dx * dx + dy * dy) <= radius * radius) FillDot(r, button, dx, dy);
                }
            }
        }

        enum class ButtonIcon { Lines, Gear };   // 닫혀 있을 때의 아이콘 (열리면 둘 다 v)

        // 둥근 가죽 버튼 바탕 (메뉴 · 톱니바퀴 · 음악 버튼 공용)
        void DrawButtonDisc(SDL_Renderer* r, const SDL_FRect& button, bool hover)
        {
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(r, 38, 24, 16, 235);                    // 테두리 (짙은 가죽)
            FillDotDisc(r, button, 6.5f);
            if (hover) SDL_SetRenderDrawColor(r, 124, 82, 50, 245);        // 마우스를 올리면 조금 밝게
            else       SDL_SetRenderDrawColor(r, 96, 62, 38, 235);         // 가죽
            FillDotDisc(r, button, 5.5f);
        }

        // ── 음악 줄: 메뉴 버튼의 절반 크기 (도트 2px, 지름 11도트 = 22px) ──
        constexpr float kSmallDot = 2.0f;
        constexpr int kSmallButtonDots = 11;
        constexpr float kSmallButtonSize = kSmallDot * kSmallButtonDots;
        constexpr float kMusicRowGap = 3.0f;     // 음악 줄 안의 사이
        constexpr float kMusicRowWidth = 225.0f; // 음악 줄 전체 폭 (오른쪽 끝 = 톱니바퀴 오른쪽 끝)
        constexpr float kVolumeSliderHeight = 90.0f;   // 펼친 음량 조절바 높이
        constexpr float kVolumeSliderPad = 8.0f;       // 조절바 위아래 끝에서 홈까지
        constexpr float kMusicRowAbove = 4.0f;   // 버튼 줄과 음악 줄 사이

        void FillSmallDot(SDL_Renderer* r, const SDL_FRect& button, int dx, int dy)
        {
            const float cx = button.x + button.w * 0.5f;
            const float cy = button.y + button.h * 0.5f;
            const SDL_FRect dot{ cx + (static_cast<float>(dx) - 0.5f) * kSmallDot,
                cy + (static_cast<float>(dy) - 0.5f) * kSmallDot, kSmallDot, kSmallDot };
            SDL_RenderFillRect(r, &dot);
        }

        void FillSmallDisc(SDL_Renderer* r, const SDL_FRect& button, float radius)
        {
            const int half = kSmallButtonDots / 2;
            for (int dy = -half; dy <= half; ++dy)
                for (int dx = -half; dx <= half; ++dx)
                    if (static_cast<float>(dx * dx + dy * dy) <= radius * radius) FillSmallDot(r, button, dx, dy);
        }

        // 7x7 도트 아이콘 ('X' = 칠함), 버튼 가운데
        using Icon7 = const char* const[7];
        Icon7 kPlayIcon = {
            ".X.....",
            ".XX....",
            ".XXX...",
            ".XXXX..",
            ".XXX...",
            ".XX....",
            ".X.....",
        };
        Icon7 kPauseIcon = {
            ".......",
            ".XX.XX.",
            ".XX.XX.",
            ".XX.XX.",
            ".XX.XX.",
            ".XX.XX.",
            ".......",
        };
        Icon7 kNextIcon = {
            "X....X.",
            "XX...X.",
            "XXX..X.",
            "XXXX.X.",
            "XXX..X.",
            "XX...X.",
            "X....X.",
        };
        Icon7 kSpeakerIcon = {   // 스피커 + 소리 물결
            "...X...",
            "..XX.X.",
            "XXXX..X",
            "XXXX..X",
            "XXXX..X",
            "..XX.X.",
            "...X...",
        };
        Icon7 kSpeakerOffIcon = {   // 볼륨 0: 물결 대신 x
            "...X...",
            "..XX...",
            "XXXXX.X",
            "XXXX.X.",
            "XXXXX.X",
            "..XX...",
            "...X...",
        };
        Icon7 kRepeatIcon = {   // 위는 오른쪽, 아래는 왼쪽으로 도는 고리
            "...X...",
            "XXXXX..",
            "X..X..X",
            "X.....X",
            "X..X..X",
            "..XXXXX",
            "...X...",
        };

        // 음악 버튼: dim = 꺼진 상태 (반복이 꺼져 있을 때 흐리게)
        void DrawMusicButton(SDL_Renderer* r, const SDL_FRect& button, Icon7& icon, bool hover, bool dim = false)
        {
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(r, 38, 24, 16, 235);                    // 테두리 (짙은 가죽)
            FillSmallDisc(r, button, 5.5f);
            if (hover) SDL_SetRenderDrawColor(r, 124, 82, 50, 245);
            else       SDL_SetRenderDrawColor(r, 96, 62, 38, 235);
            FillSmallDisc(r, button, 4.5f);

            if (dim) SDL_SetRenderDrawColor(r, 160, 128, 92, 255);
            else     SDL_SetRenderDrawColor(r, 240, 220, 170, 255);
            for (int row = 0; row < 7; ++row)
                for (int col = 0; col < 7; ++col)
                    if (icon[row][col] == 'X') FillSmallDot(r, button, col - 3, row - 3);
        }

        // 음량 조절바의 홈 (위 = 1, 아래 = 0)
        SDL_FRect VolumeTrack(const SDL_FRect& slider)
        {
            const float w = kSmallDot * 4.0f;   // 테두리 포함 8px
            return SDL_FRect{ std::round(slider.x + (slider.w - w) * 0.5f), slider.y + kVolumeSliderPad,
                w, slider.h - 2.0f * kVolumeSliderPad };
        }

        // 펼친 음량 조절바: 가죽 판 + 세로 홈 (아래부터 볼륨만큼 양피지 색) + 가로 손잡이
        void DrawVolumeSlider(SDL_Renderer* r, const SDL_FRect& slider, float volume, bool hover)
        {
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(r, 38, 24, 16, 235);
            SDL_RenderFillRect(r, &slider);
            const SDL_FRect plate{ slider.x + kSmallDot, slider.y + kSmallDot, slider.w - 2.0f * kSmallDot, slider.h - 2.0f * kSmallDot };
            if (hover) SDL_SetRenderDrawColor(r, 124, 82, 50, 245);
            else       SDL_SetRenderDrawColor(r, 96, 62, 38, 235);
            SDL_RenderFillRect(r, &plate);

            const SDL_FRect track = VolumeTrack(slider);
            SDL_SetRenderDrawColor(r, 38, 24, 16, 255);
            SDL_RenderFillRect(r, &track);
            const SDL_FRect inner{ track.x + kSmallDot, track.y + kSmallDot, track.w - 2.0f * kSmallDot, track.h - 2.0f * kSmallDot };
            const float filled = std::floor(inner.h * std::clamp(volume, 0.0f, 1.0f) / kSmallDot) * kSmallDot;
            SDL_SetRenderDrawColor(r, 240, 220, 170, 255);
            const SDL_FRect fill{ inner.x, inner.y + inner.h - filled, inner.w, filled };
            SDL_RenderFillRect(r, &fill);

            // 손잡이: 홈보다 양옆으로 한 칸씩 넓은 가로 막대 (테두리 + 양피지)
            const float knobY = std::round(inner.y + inner.h - filled - kSmallDot);
            const SDL_FRect knobOutline{ track.x - 2.0f * kSmallDot, knobY - kSmallDot, track.w + 4.0f * kSmallDot, 4.0f * kSmallDot };
            SDL_SetRenderDrawColor(r, 38, 24, 16, 255);
            SDL_RenderFillRect(r, &knobOutline);
            const SDL_FRect knob{ knobOutline.x + kSmallDot, knobOutline.y + kSmallDot, knobOutline.w - 2.0f * kSmallDot, 2.0f * kSmallDot };
            SDL_SetRenderDrawColor(r, 240, 220, 170, 255);
            SDL_RenderFillRect(r, &knob);
        }

        // 진행 바: 가죽 홈 + 양피지 색으로 채운 만큼 + 지금 자리 표시 (progress < 0 = 빈 홈)
        void DrawMusicBar(SDL_Renderer* r, const SDL_FRect& area, float progress, bool hover)
        {
            const float h = kSmallDot * 4.0f;   // 테두리 포함 8px
            const SDL_FRect outer{ area.x, std::round(area.y + (area.h - h) * 0.5f), area.w, h };
            const SDL_FRect inner{ outer.x + kSmallDot, outer.y + kSmallDot, outer.w - 2.0f * kSmallDot, outer.h - 2.0f * kSmallDot };
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(r, 38, 24, 16, 235);
            SDL_RenderFillRect(r, &outer);
            if (hover) SDL_SetRenderDrawColor(r, 124, 82, 50, 245);
            else       SDL_SetRenderDrawColor(r, 96, 62, 38, 235);
            SDL_RenderFillRect(r, &inner);
            if (progress < 0.0f) return;

            // 도트 칸에 맞춰 채운다 (반 칸에 걸쳐 번지지 않게)
            const float filled = std::floor(inner.w * std::clamp(progress, 0.0f, 1.0f) / kSmallDot) * kSmallDot;
            SDL_SetRenderDrawColor(r, 240, 220, 170, 255);
            const SDL_FRect fill{ inner.x, inner.y, filled, inner.h };
            SDL_RenderFillRect(r, &fill);
            // 지금 자리: 위아래로 한 칸씩 튀어나온 머리
            const SDL_FRect head{ inner.x + std::max(0.0f, filled - kSmallDot), outer.y - kSmallDot, kSmallDot, outer.h + 2.0f * kSmallDot };
            SDL_SetRenderDrawColor(r, 38, 24, 16, 235);
            const SDL_FRect headOutline{ head.x - kSmallDot, head.y, head.w + 2.0f * kSmallDot, head.h };   // 좌우 테두리
            SDL_RenderFillRect(r, &headOutline);
            SDL_SetRenderDrawColor(r, 240, 220, 170, 255);
            SDL_RenderFillRect(r, &head);
        }

        void DrawMenuButton(SDL_Renderer* r, const SDL_FRect& button, bool open, bool hover,
            ButtonIcon icon = ButtonIcon::Lines)
        {
            DrawButtonDisc(r, button, hover);

            SDL_SetRenderDrawColor(r, 240, 220, 170, 255);                 // 아이콘 (양피지 색)
            if (!open && icon == ButtonIcon::Gear)
            {
                // 톱니바퀴: 9x9 (가운데 구멍 + 바퀴 + 이 8개)
                static const char* const gear[9] = {
                    "...XXX...",
                    ".X.XXX.X.",
                    "..XXXXX..",
                    "XXX...XXX",
                    "XXX...XXX",
                    "XXX...XXX",
                    "..XXXXX..",
                    ".X.XXX.X.",
                    "...XXX...",
                };
                for (int row = 0; row < 9; ++row)
                    for (int col = 0; col < 9; ++col)
                        if (gear[row][col] == 'X') FillDot(r, button, col - 4, row - 4);
            }
            else if (!open)
            {
                // ≡ : 열기
                for (int dy : { -2, 0, 2 })
                    for (int dx = -3; dx <= 3; ++dx) FillDot(r, button, dx, dy);
            }
            else
            {
                // v : 아래로 접기 (두 도트 굵기)
                for (int i = -3; i <= 3; ++i)
                {
                    const int y = 2 - std::abs(i);   // i=0에서 가장 아래 (뾰족한 끝)
                    FillDot(r, button, i, y);
                    FillDot(r, button, i, y - 1);
                }
            }
        }

        bool Contains(const SDL_FRect& rect, SDL_FPoint p) { return SDL_PointInRectFloat(&p, &rect); }

        // 움직이지 않는 고정 창 (제목줄 없음). 위치 · 크기는 rect
        bool BeginFixedWindow(const char* name, const SDL_FRect& rect, ImGuiWindowFlags extra = 0)
        {
            ImGui::SetNextWindowPos(ImVec2(rect.x, rect.y));
            ImGui::SetNextWindowSize(ImVec2(rect.w, rect.h));
            const ImGuiWindowFlags flags =
                ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | extra;
            return ImGui::Begin(name, nullptr, flags);
        }
    }

    // ───────── 배치 ─────────

    Hud::ButtonRects Hud::MakeButtonRects(const vc::sim::Camp& camp) const
    {
        ButtonRects b;
        // 톱니바퀴: 머리 공간이 있으면 그 오른쪽 끝 가운데 (건물 · 모험가와 안 겹치게), 없으면 띠 오른쪽 위
        const float headroom = m_layout.stripTop - m_layout.skyTop;
        const float y = (headroom >= kMenuButtonSize)
            ? m_layout.skyTop + (headroom - kMenuButtonSize) * 0.5f
            : m_layout.stripTop + kMenuButtonMargin;
        b.settings = SDL_FRect{ m_layout.width - kMenuButtonSize - kMenuButtonMargin, y, kMenuButtonSize, kMenuButtonSize };

        // 메뉴 버튼: 톱니바퀴 왼쪽. 큰 책이 열려도 같은 자리 (아이콘만 ≡ → v)
        b.menu = b.settings;
        b.menu.x -= kMenuButtonSize + kMenuButtonGap;
        const float centerY = b.menu.y + b.menu.h * 0.5f;

        // 그 왼쪽으로 재화 탭 → 일지 버튼 → 원정 탭
        b.resources = ResourceTabRect(b.menu.x - kMenuButtonGap, centerY, camp.GetInventory(), m_resourcesOpen);
        b.journal = JournalButtonRect(b.resources.x - kMenuButtonGap, centerY, m_journalUnread);
        b.expedition = ExpeditionTabRect(b.journal.x - kMenuButtonGap, centerY);

        // 음악 줄: 버튼 줄 바로 위, 오른쪽 끝을 톱니바퀴에 맞춘다  [멈춤] [다음 곡] ──진행 바── [반복]
        if (IsMusicRowVisible())
        {
            const float right = b.settings.x + b.settings.w;
            const float top = b.settings.y - kMusicRowAbove - kSmallButtonSize;
            const float left = right - kMusicRowWidth;
            b.musicVolume = SDL_FRect{ left, top, kSmallButtonSize, kSmallButtonSize };
            if (m_volumeOpen)   // 음량 버튼 바로 위로 펼친다
                b.musicVolumeSlider = SDL_FRect{ left, top - kMusicRowGap - kVolumeSliderHeight, kSmallButtonSize, kVolumeSliderHeight };
            b.musicPlay = SDL_FRect{ b.musicVolume.x + kSmallButtonSize + kMusicRowGap, top, kSmallButtonSize, kSmallButtonSize };
            b.musicNext = SDL_FRect{ b.musicPlay.x + kSmallButtonSize + kMusicRowGap, top, kSmallButtonSize, kSmallButtonSize };
            b.musicRepeat = SDL_FRect{ right - kSmallButtonSize, top, kSmallButtonSize, kSmallButtonSize };
            const float barLeft = b.musicNext.x + kSmallButtonSize + kMusicRowGap * 2.0f;
            const float barRight = b.musicRepeat.x - kMusicRowGap * 2.0f;
            b.musicBar = SDL_FRect{ barLeft, top, std::max(0.0f, barRight - barLeft), kSmallButtonSize };
        }
        return b;
    }

    SDL_FRect Hud::GetButtonRect(HudButton button) const
    {
        switch (button)
        {
        case HudButton::Menu:        return m_buttons.menu;
        case HudButton::Settings:    return m_buttons.settings;
        case HudButton::MusicVolume: return m_buttons.musicVolume;
        case HudButton::MusicVolumeSlider: return m_buttons.musicVolumeSlider;
        case HudButton::MusicPlay:   return m_buttons.musicPlay;
        case HudButton::MusicNext:   return m_buttons.musicNext;
        case HudButton::MusicBar:    return m_buttons.musicBar;
        case HudButton::MusicRepeat: return m_buttons.musicRepeat;
        default:                     return SDL_FRect{};
        }
    }

    SDL_FRect Hud::SettingsRect() const
    {
        return SDL_FRect{ m_layout.width - kPanelRightMargin - kSettingsWidth, 0.0f, kSettingsWidth, kWindowHeight };
    }

    SDL_FRect Hud::PanelRect() const
    {
        // 오른쪽부터 설정 · 큰 책 · 일지 순으로 열린 것끼리 나란히 (설정이 닫혀 있으면 큰 책이 오른쪽 끝)
        float right = m_layout.width - kPanelRightMargin;
        if (m_settingsOpen) right = SettingsRect().x - kJournalGap;
        return SDL_FRect{ right - kPanelWidth, 0.0f, kPanelWidth, static_cast<float>(kHudPanelHeight) };
    }

    SDL_FRect Hud::JournalRect() const
    {
        // 열린 창들(설정 · 큰 책)의 왼쪽
        float right = m_layout.width - kPanelRightMargin;
        if (m_panelOpen) right = PanelRect().x - kJournalGap;
        else if (m_settingsOpen) right = SettingsRect().x - kJournalGap;
        return SDL_FRect{ right - kJournalWidth, 0.0f, kJournalWidth, kWindowHeight };
    }

    SDL_FRect Hud::EncounterRect() const
    {
        // 일지 버튼 위 (오른쪽을 맞춘다). 일지 · 큰 책 · 설정 창이 열려 있으면 그 왼쪽으로 비켜 선다
        const SDL_FRect& button = m_buttons.journal;
        float right = button.x + button.w;
        if (m_journalOpen) right = std::min(right, JournalRect().x - kJournalGap);
        else if (m_panelOpen) right = std::min(right, PanelRect().x - kJournalGap);
        else if (m_settingsOpen) right = std::min(right, SettingsRect().x - kJournalGap);
        const float w = kEncounterWidth;
        const float h = kEncounterHeight;
        const float x = std::max(kPanelRightMargin, right - w);
        // 음악 줄이 떠 있으면 그 위로 (일지 버튼 위를 음악 줄이 지나갈 수 있다)
        const float above = IsMusicRowVisible() ? std::min(button.y, m_buttons.musicPlay.y) : button.y;
        const float y = std::max(0.0f, above - kJournalGap - h);
        return SDL_FRect{ x, y, w, h };
    }

    // ───────── 매 프레임 ─────────

    void Hud::Update(const StripLayout& layout, const vc::sim::Camp& camp, CampPanelState& state, SDL_FPoint mouse,
        const MusicStatus& music)
    {
        m_layout = layout;
        m_music = music;
        // 일지: 열려 있는 동안 쓰인 줄은 바로 읽은 것으로
        if (m_journalOpen) state.journalSeenTotal = camp.GetJournalTotal();
        m_journalUnread = CountUnreadJournal(camp, state.journalSeenTotal);
        m_hasExpeditions = !camp.GetExpeditions().empty();
        m_buttons = MakeButtonRects(camp);
        m_hover = ButtonAt(mouse);
    }

    HudButton Hud::ButtonAt(SDL_FPoint p) const
    {
        // 위에 그려진 것부터 (DrawButtons의 반대 순서). 펼친 음량 조절바가 맨 위
        if (IsVolumeOpen() && Contains(m_buttons.musicVolumeSlider, p)) return HudButton::MusicVolumeSlider;
        // 메뉴 버튼 · 탭 (모험가 · 쪽지가 겹쳐 있어도 버튼이 이긴다. 위로 펼친 재화 탭은 음악 줄보다 위)
        if (Contains(m_buttons.menu, p)) return HudButton::Menu;
        if (Contains(m_buttons.settings, p)) return HudButton::Settings;
        if (m_hasExpeditions && Contains(m_buttons.expedition, p)) return HudButton::Expedition;
        if (Contains(m_buttons.journal, p)) return HudButton::Journal;
        if (Contains(m_buttons.resources, p)) return HudButton::Resources;
        if (IsMusicRowVisible())
        {
            if (Contains(m_buttons.musicVolume, p)) return HudButton::MusicVolume;
            if (Contains(m_buttons.musicPlay, p))   return HudButton::MusicPlay;
            if (Contains(m_buttons.musicNext, p))   return HudButton::MusicNext;
            if (Contains(m_buttons.musicBar, p))    return HudButton::MusicBar;
            if (Contains(m_buttons.musicRepeat, p)) return HudButton::MusicRepeat;
        }
        return HudButton::None;
    }

    float Hud::VolumeAt(SDL_FPoint p) const
    {
        const SDL_FRect track = VolumeTrack(m_buttons.musicVolumeSlider);
        const float inner = track.h - 2.0f * kSmallDot;
        if (inner <= 0.0f) return m_music.volume;
        const float fromBottom = (track.y + track.h - kSmallDot) - p.y;
        const float v = std::clamp(fromBottom / inner, 0.0f, 1.0f);
        return std::round(v * 20.0f) / 20.0f;   // 5% 칸으로 (도트 칸과 손잡이가 덜 떨린다)
    }

    bool Hud::IsOverWindows(SDL_FPoint mouse, const vc::sim::Camp& camp, const std::vector<PlacedNote>& notes) const
    {
        for (const SDL_FRect& rect : m_popupRects)
        {
            if (Contains(rect, mouse)) return true;
        }
        if (m_panelOpen && Contains(PanelRect(), mouse)) return true;
        if (m_journalOpen && Contains(JournalRect(), mouse)) return true;
        if (m_settingsOpen && Contains(SettingsRect(), mouse)) return true;
        if (!camp.GetWanderers().empty() && Contains(EncounterRect(), mouse)) return true;
        for (const auto& [noteId, frame] : notes)
        {
            if (Contains(frame.rect, mouse)) return true;
        }
        return false;
    }

    bool Hud::ResourceRowAt(SDL_FPoint mouse, vc::sim::Resource& outResource, float& outX, float& outY) const
    {
        if (!ResourceTabRowAt(m_buttons.resources, m_resourcesOpen, mouse, outResource, outY)) return false;
        outX = m_buttons.resources.x;
        return true;
    }

    // ───────── 그리기 ─────────

    HudResult Hud::DrawWindows(const vc::sim::Camp& camp, const PanelArt& art, CampPanelState& state,
        DisplaySettings& display, float currentHour, const std::vector<PlacedNote>& notes, vc::sim::TimeSec now)
    {
        HudResult result;

        if (m_panelOpen)
        {
            // 제목줄 대신 가죽 띠 + 책갈피. 닫기는 책갈피 줄의 [접기]
            const SDL_FRect rect = PanelRect();
            if (BeginFixedWindow("모닥불 캠프", SDL_FRect{ rect.x, 0.0f, kPanelWidth, kWindowHeight }))
            {
                const PanelTab tabBefore = state.tab;
                result.actions.push_back(DrawCampPanel(camp, art, state, now));
                result.panelTabChanged = (state.tab != tabBefore);
            }
            ImGui::End();
        }

        if (m_journalOpen)
        {
            if (BeginFixedWindow("모험 일지##journal", JournalRect()))
            {
                result.closeJournal = DrawJournalWindow(camp, state);
            }
            ImGui::End();
        }

        if (m_settingsOpen)
        {
            if (BeginFixedWindow("설정##settings", SettingsRect()))
            {
                result.settings = DrawSettingsWindow(display, state, currentHour);
            }
            ImGui::End();
        }

        if (!camp.GetWanderers().empty())   // 원정에서 만난 사람 → 알림창
        {
            if (BeginFixedWindow("만남##encounter", EncounterRect(), ImGuiWindowFlags_NoSavedSettings))
            {
                result.actions.push_back(DrawEncounterWindow(camp, now));
            }
            ImGui::End();
        }

        for (PanelAction& action : DrawFacilityNotes(camp, art, state, notes, now))
        {
            result.actions.push_back(std::move(action));
        }

        RememberPopupRects();
        return result;
    }

    void Hud::RememberPopupRects()
    {
        // 열린 팝업 (확인 창 · 콤보 목록 등)은 쪽지 · 책 밖으로 삐져나올 수 있다 → 그 자리도 클릭을 받아야 한다
        m_popupRects.clear();
        for (const ImGuiWindow* window : ImGui::GetCurrentContext()->Windows)
        {
            if (!window->Active || window->Hidden) continue;
            if ((window->Flags & ImGuiWindowFlags_Popup) == 0 || (window->Flags & ImGuiWindowFlags_Tooltip) != 0) continue;
            m_popupRects.push_back(SDL_FRect{ window->Pos.x, window->Pos.y, window->Size.x, window->Size.y });
        }
    }

    void Hud::DrawButtons(SDL_Renderer* r, const vc::sim::Camp& camp, vc::sim::TimeSec now) const
    {
        // 그리는 순간의 재화 · 원정으로 다시 잰다 (이번 프레임에 바뀌었을 수 있다)
        const ButtonRects b = MakeButtonRects(camp);
        // 겹치는 순서 (아래 → 위) = ButtonAt이 판정하는 순서의 반대:
        // 음악 줄 → 버튼 · 탭 (위로 펼친 재화 탭이 음악 줄을 덮는다) → 펼친 음량 조절바 (맨 위)
        if (IsMusicRowVisible())
        {
            DrawMusicButton(r, b.musicVolume, m_music.volume <= 0.0f ? kSpeakerOffIcon : kSpeakerIcon,
                m_hover == HudButton::MusicVolume || IsVolumeOpen());
            DrawMusicButton(r, b.musicPlay, m_music.paused ? kPlayIcon : kPauseIcon, m_hover == HudButton::MusicPlay);
            DrawMusicButton(r, b.musicNext, kNextIcon, m_hover == HudButton::MusicNext);
            DrawMusicBar(r, b.musicBar, m_music.progress, m_hover == HudButton::MusicBar);
            DrawMusicButton(r, b.musicRepeat, kRepeatIcon, m_hover == HudButton::MusicRepeat, !m_music.repeat);
        }
        DrawMenuButton(r, b.menu, m_panelOpen, m_hover == HudButton::Menu);
        DrawMenuButton(r, b.settings, m_settingsOpen, m_hover == HudButton::Settings, ButtonIcon::Gear);
        DrawResourceTab(r, b.resources, camp.GetInventory(), m_resourcesOpen, m_hover == HudButton::Resources);
        DrawJournalButton(r, b.journal, m_journalUnread, m_journalOpen, m_hover == HudButton::Journal);
        DrawExpeditionTab(r, b.expedition, camp.GetExpeditions(), now, m_hover == HudButton::Expedition);
        if (IsVolumeOpen())
            DrawVolumeSlider(r, b.musicVolumeSlider, m_music.volume, m_hover == HudButton::MusicVolumeSlider);
    }
}
