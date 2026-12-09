#include "Presentation/Ui/Hud.h"

#include <algorithm>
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

        void DrawMenuButton(SDL_Renderer* r, const SDL_FRect& button, bool open, bool hover,
            ButtonIcon icon = ButtonIcon::Lines)
        {
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(r, 38, 24, 16, 235);                    // 테두리 (짙은 가죽)
            FillDotDisc(r, button, 6.5f);
            if (hover) SDL_SetRenderDrawColor(r, 124, 82, 50, 245);        // 마우스를 올리면 조금 밝게
            else       SDL_SetRenderDrawColor(r, 96, 62, 38, 235);         // 가죽
            FillDotDisc(r, button, 5.5f);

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
        return b;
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
        const float y = std::max(0.0f, button.y - kJournalGap - h);
        return SDL_FRect{ x, y, w, h };
    }

    // ───────── 매 프레임 ─────────

    void Hud::Update(const StripLayout& layout, const vc::sim::Camp& camp, CampPanelState& state, SDL_FPoint mouse)
    {
        m_layout = layout;
        // 일지: 열려 있는 동안 쓰인 줄은 바로 읽은 것으로
        if (m_journalOpen) state.journalSeenTotal = camp.GetJournalTotal();
        m_journalUnread = CountUnreadJournal(camp, state.journalSeenTotal);
        m_hasExpeditions = !camp.GetExpeditions().empty();
        m_buttons = MakeButtonRects(camp);
        m_hover = ButtonAt(mouse);
    }

    HudButton Hud::ButtonAt(SDL_FPoint p) const
    {
        // 메뉴 버튼이 가장 먼저 (모험가 · 쪽지가 겹쳐 있어도 버튼이 이긴다)
        if (Contains(m_buttons.menu, p)) return HudButton::Menu;
        if (Contains(m_buttons.settings, p)) return HudButton::Settings;
        if (m_hasExpeditions && Contains(m_buttons.expedition, p)) return HudButton::Expedition;
        if (Contains(m_buttons.journal, p)) return HudButton::Journal;
        if (Contains(m_buttons.resources, p)) return HudButton::Resources;
        return HudButton::None;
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
        DrawMenuButton(r, b.menu, m_panelOpen, m_hover == HudButton::Menu);
        DrawMenuButton(r, b.settings, m_settingsOpen, m_hover == HudButton::Settings, ButtonIcon::Gear);
        DrawResourceTab(r, b.resources, camp.GetInventory(), m_resourcesOpen, m_hover == HudButton::Resources);
        DrawJournalButton(r, b.journal, m_journalUnread, m_journalOpen, m_hover == HudButton::Journal);
        DrawExpeditionTab(r, b.expedition, camp.GetExpeditions(), now, m_hover == HudButton::Expedition);
    }
}
