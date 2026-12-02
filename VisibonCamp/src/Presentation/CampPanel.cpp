#include "CampPanel.h"

#include <string>

#include <imgui.h>

namespace vc::presentation
{
    namespace
    {
        using namespace vc::sim;

        // 900 → "15분", 3725 → "1시간 2분", 42 → "42초"
        std::string FormatDuration(TimeSec sec)
        {
            if (sec < 0) sec = 0;
            const TimeSec h = sec / 3600;
            const TimeSec m = (sec % 3600) / 60;
            const TimeSec s = sec % 60;
            if (h > 0) return std::to_string(h) + "시간" + (m > 0 ? " " + std::to_string(m) + "분" : "");
            if (m > 0) return std::to_string(m) + "분" + (s > 0 ? " " + std::to_string(s) + "초" : "");
            return std::to_string(s) + "초";
        }

        const char* StateText(AdventurerState state)
        {
            switch (state)
            {
            case AdventurerState::Resting:      return "쉬는 중";
            case AdventurerState::OnExpedition: return "원정 중";
            case AdventurerState::Returned:     return "돌아옴 (전리품 정리 대기)";
            }
            return "?";
        }

        void DrawExpeditionTab(const Camp& camp, CampPanelState& state, TimeSec now, PanelAction& action)
        {
            const Adventurer& adventurer = camp.GetAdventurer(0);
            const JobDef* job = camp.GetData().FindJob(adventurer.job);

            // ── 모험가 ──
            ImGui::Text("%s (%s) — %s", adventurer.name.c_str(), job ? job->name.c_str() : "?",
                StateText(adventurer.state));
            ImGui::Text("힘 %d · 요령 %d · 지능 %d · 활력 %d",
                adventurer.stats.might, adventurer.stats.cunning,
                adventurer.stats.intellect, adventurer.stats.vitality);
            ImGui::Separator();

            // ── 원정지 선택 ──
            ImGui::TextUnformatted("원정지");
            const bool resting = adventurer.state == AdventurerState::Resting;
            ImGui::BeginDisabled(!resting);   // 원정 중엔 고를 수 없게 회색 처리
            for (int i = 0; i < camp.GetRegionCount(); ++i)
            {
                const Region& region = camp.GetRegion(i);
                const std::string label = region.name + "   (" + FormatDuration(region.durationSec) +
                    ", 난이도 " + std::to_string(region.difficulty) +
                    ", 특산: " + GetResourceName(region.specialty) + ")";
                ImGui::PushID(i);   // 같은 모양의 위젯이 여러 개면 ID를 구분해 줘야 한다
                ImGui::RadioButton(label.c_str(), &state.selectedRegion, i);
                ImGui::PopID();
            }
            ImGui::EndDisabled();
            ImGui::Spacing();

            // ── 상태별 행동 ──
            switch (adventurer.state)
            {
            case AdventurerState::Resting:
                if (ImGui::Button("출발!", ImVec2(120.0f, 0.0f)))
                {
                    action.startExpedition = true;
                    action.regionIndex = state.selectedRegion;
                }
                break;

            case AdventurerState::OnExpedition:
                if (const auto& expedition = camp.GetExpedition())
                {
                    const Region& region = camp.GetRegion(expedition->regionIndex);
                    const std::string overlay = region.name + " — 남은 시간 " +
                        FormatDuration(expedition->returnAt - now);
                    ImGui::ProgressBar(expedition->GetProgress(now), ImVec2(-1.0f, 0.0f), overlay.c_str());
                }
                break;

            case AdventurerState::Returned:
                ImGui::Text("전리품 주머니: %s", camp.GetPendingLoot().Describe().c_str());
                if (ImGui::Button("전리품 정리", ImVec2(120.0f, 0.0f)))
                {
                    action.collect = true;
                }
                break;
            }
        }

        void DrawInventoryTab(const Camp& camp)
        {
            const ResourceBag& inventory = camp.GetInventory();
            const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH;
            if (ImGui::BeginTable("inventory", 2, flags))
            {
                for (int i = 0; i < kResourceCount; ++i)
                {
                    const Resource resource = static_cast<Resource>(i);
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(GetResourceName(resource));
                    ImGui::TableNextColumn();
                    ImGui::Text("%d", inventory[resource]);
                }
                ImGui::EndTable();
            }
        }

        void DrawJournalTab(const Camp& camp, CampPanelState& state)
        {
            const std::vector<std::string>& journal = camp.GetJournal();

            // (0, 0) = 남은 공간을 꽉 채우는 스크롤 영역
            ImGui::BeginChild("journal", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
            for (const std::string& line : journal)
            {
                ImGui::TextWrapped("%s", line.c_str());   // 긴 줄은 패널 폭에서 줄바꿈
            }
            // 새 줄이 생겼으면 맨 아래로 스크롤 (탭을 처음 열 때도)
            if (journal.size() != state.lastJournalSize)
            {
                ImGui::SetScrollHereY(1.0f);
                state.lastJournalSize = journal.size();
            }
            ImGui::EndChild();
        }
    }

    PanelAction DrawCampPanel(const Camp& camp, CampPanelState& state, TimeSec now)
    {
        PanelAction action;
        if (ImGui::BeginTabBar("campTabs"))
        {
            if (ImGui::BeginTabItem("원정"))
            {
                DrawExpeditionTab(camp, state, now, action);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("인벤토리"))
            {
                DrawInventoryTab(camp);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("모험 일지"))
            {
                DrawJournalTab(camp, state);
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        return action;
    }
}