#include "CampPanel.h"

#include <cstdarg>
#include <string>

#include <imgui.h>
#include <algorithm>
#include <initializer_list>

namespace vc::presentation
{
    namespace
    {
        using namespace vc::sim;
        const ImVec4 kGold(0.60f, 0.38f, 0.04f, 1.0f);    // 금박 잉크
        const ImVec4 kGreen(0.20f, 0.45f, 0.20f, 1.0f);   // 초록 잉크

        // 42 > 42초, 900 > 15분, 3725 > 1시간 2분
        std::string FormatDuration(TimeSec sec) //원정 효과 감소 버프 반영을 위해 변경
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
            case AdventurerState::Injured:      return "부상";
            }
            return "?";
        }
        const char* SlotName(EquipSlot slot)
        {
            switch (slot)
            {
            case EquipSlot::Weapon:    return "무기";
            case EquipSlot::Armor:     return "방어구";
            case EquipSlot::Accessory: return "장신구";
            }
            return "?";
        }

        const char* TierName(int tier)
        {
            switch (tier)
            {
            case 1: return "일반";
            case 2: return "고급";
            case 3: return "희귀";
            case 4: return "전설";
            }
            return "?";
        }

        // Stats{0, 2, 0, 1} → "요령+2 활력+1"
        std::string BonusText(const Stats& bonus)
        {
            std::string out;
            auto add = [&](const char* name, int value)
                {
                    if (value == 0) return;
                    if (!out.empty()) out += " · ";
                    out += name;
                    out += (value > 0 ? "+" : "");
                    out += std::to_string(value);
                };
            add("힘", bonus.might);
            add("요령", bonus.cunning);
            add("지능", bonus.intellect);
            add("활력", bonus.vitality);
            return out.empty() ? "효과 없음" : out;
        }
    
        std::string RegionFocusText(const Region& region)
        {
            static const char* kStatNames[kStatCount] = { "힘", "요령", "지능", "활력" };
            std::string out;
            for (int i = 0; i < kStatCount; ++i)
            {
                if (!region.focusStats[i]) continue;
                if (!out.empty()) out += "·";
                out += kStatNames[i];
            }
            return out.empty() ? "특별히 없음" : out;
        }

        // 잠긴 지역의 여는 조건 ("늑대 언덕 완주 1 / 2 · 캠프 [작은 마을] 단계")
        std::string RegionLockText(const Camp& camp, int regionIndex)
        {
            const Region& region = camp.GetRegion(regionIndex);
            std::string need;
            if (!region.unlockAfter.empty())
            {
                const int prev = camp.GetData().FindRegionIndex(region.unlockAfter);
                need = camp.GetRegion(prev).name + " 완주 " + std::to_string(camp.GetRegionClears(prev)) +
                    " / " + std::to_string(region.unlockClears);
            }
            if (region.unlockStage > camp.GetCampStage())
            {
                if (!need.empty()) need += " · ";
                need += "캠프 [" + camp.GetData().campStages[region.unlockStage].name + "] 단계";
            }
            return need;
        }

        // 원정 고르기 상태 정리: 잠긴 지역 · 없는 모험가 · 더 이상 쉬는 중이 아닌 파티원 (큰 책 · 쪽지 공용)
        void SanitizeExpeditionState(const Camp& camp, CampPanelState& state)
        {
            if (!camp.IsRegionUnlocked(state.selectedRegion)) state.selectedRegion = 0;   // 잠긴 지역은 고를 수 없게
            if (state.selectedAdventurer < 0 || state.selectedAdventurer >= camp.GetAdventurerCount())
            {
                state.selectedAdventurer = 0;
            }
            // 방금 출발했거나 돌아와 정리 대기 등
            std::erase_if(state.party, [&](int i)
                {
                    return i < 0 || i >= camp.GetAdventurerCount() ||
                        camp.GetAdventurer(i).state != AdventurerState::Resting;
                });
        }

        // 흐린 글씨 + 폭에 맞춰 줄바꿈 (쪽지처럼 좁은 곳용)
        void TextDisabledWrapped(const char* fmt, ...)
        {
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            va_list args;
            va_start(args, fmt);
            ImGui::TextWrappedV(fmt, args);
            va_end(args);
            ImGui::PopStyleColor();
        }

        // 같은 줄의 오른쪽 끝으로 (뒤에 올 것의 폭 = width)
        void SameLineRight(float width)
        {
            ImGui::SameLine();
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, ImGui::GetContentRegionAvail().x - width));
        }

        float SmallButtonWidth(const char* label)
        {
            return ImGui::CalcTextSize(label).x + ImGui::GetStyle().FramePadding.x * 2.0f;
        }

        // 모험가 상태 짧게 ("쉼", "원정 12분", "부상 3분", "가방 정리 대기")
        std::string ShortStatus(const Camp& camp, int index, TimeSec now)
        {
            const Adventurer& a = camp.GetAdventurer(index);
            switch (a.state)
            {
            case AdventurerState::Resting:
                return a.fatigue >= 1.0 ? "쉼 · 피로 " + std::to_string(static_cast<int>(a.fatigue)) : "쉼";
            case AdventurerState::OnExpedition:
                if (const Expedition* e = camp.GetExpeditionFor(index)) return "원정 " + FormatDuration(e->returnAt - now);
                return "원정";
            case AdventurerState::Returned:
                return "가방 정리 대기";
            case AdventurerState::Injured:
                return "부상 " + FormatDuration(a.injuredUntil - now);
            }
            return "?";
        }

        // ---원정 탭 표시---
        void DrawExpeditionTab(const Camp& camp, CampPanelState& state, TimeSec now, PanelAction& action)
        {
            SanitizeExpeditionState(camp, state);
            if (camp.IsBossDefeated())
            {
                ImGui::TextColored(kGold, "★ 용을 쓰러뜨렸다! 캠프에 전설이 시작되었다.");
                ImGui::Separator();
            }

            const int activeCount = static_cast<int>(camp.GetExpeditions().size());
            const int maxCount = camp.GetMaxExpeditions();
            const bool slotsFull = activeCount >= maxCount;
            const bool partyFull = static_cast<int>(state.party.size()) >= Camp::kMaxPartySize;

            // ── 모험가 목록: [체크 = 파티] + 이름(클릭 = 자세히 보기) ──
            ImGui::Text("모험가   (원정 중 %d / %d)   파티 %d / %d",
                activeCount, maxCount, static_cast<int>(state.party.size()), Camp::kMaxPartySize);
            for (int i = 0; i < camp.GetAdventurerCount(); ++i)
            {
                const Adventurer& a = camp.GetAdventurer(i);
                const JobDef* job = camp.GetData().FindJob(a.job);
                std::string label = a.name + " (" + (job ? job->name : std::string("?")) + ") — " + StateText(a.state);
                if (const Expedition* e = camp.GetExpeditionFor(i))
                {
                    label += " · 남은 " + FormatDuration(e->returnAt - now);
                }
                if (a.state == AdventurerState::Injured)
                {
                    label += " · 남은 " + FormatDuration(a.injuredUntil - now);
                }
                if (a.fatigue >= 1.0)
                {
                    label += " · 피로 " + std::to_string(static_cast<int>(a.fatigue));
                }

                ImGui::PushID(i);
                bool inParty = std::find(state.party.begin(), state.party.end(), i) != state.party.end();
                ImGui::BeginDisabled(a.state != AdventurerState::Resting || (!inParty && partyFull));
                if (ImGui::Checkbox("##party", &inParty))   // "##" = 화면에 안 보이는 ID
                {
                    if (inParty) state.party.push_back(i);
                    else std::erase(state.party, i);
                }
                ImGui::EndDisabled();
                ImGui::SameLine();
                if (ImGui::Selectable(label.c_str(), state.selectedAdventurer == i))
                {
                    state.selectedAdventurer = i;
                }
                ImGui::PopID();
            }
            ImGui::Separator();

            // ── 원정지 ──
            ImGui::TextUnformatted("원정지");
            ImGui::BeginDisabled(slotsFull);
            for (int i = 0; i < camp.GetRegionCount(); ++i)
            {
                const Region& region = camp.GetRegion(i);
                if (!camp.IsRegionUnlocked(i))   // 잠긴 지역: 한 줄로 조건만
                {
                    ImGui::TextDisabled("  [잠김] %s — %s", region.name.c_str(), RegionLockText(camp, i).c_str());
                    continue;
                }
                const std::string bossTag = region.isBoss
                    ? "[최종 원정 · " + std::to_string(region.minPartySize) + "명 이상] " : "";
                const std::string label = bossTag + region.name + "   (" + FormatDuration(camp.GetExpeditionDuration(i)) +
                    ", 난이도 " + std::to_string(region.difficulty) +
                    ", 특산: " + GetResourceName(region.specialty) +
                    ", 완주 " + std::to_string(camp.GetRegionClears(i)) + "회)";

                ImGui::PushID(1000 + i);   // 모험가 ID(0~)와 겹치지 않게
                ImGui::RadioButton(label.c_str(), &state.selectedRegion, i);
                ImGui::TextDisabled("      주로 요구: %s", RegionFocusText(region).c_str());
                ImGui::PopID();
            }
            ImGui::EndDisabled();
            ImGui::Spacing();

            // ── 출발 ──
            const int minParty = camp.GetRegion(state.selectedRegion).minPartySize;
            if (slotsFull)
            {
                ImGui::TextDisabled("원정 슬롯이 가득 찼어요. (%d / %d)", activeCount, maxCount);
            }
            else if (state.party.empty())
            {
                ImGui::TextDisabled("함께 떠날 모험가를 체크하세요. (최대 %d명, 처음 체크한 사람이 리더)", Camp::kMaxPartySize);
            }
            else if (static_cast<int>(state.party.size()) < minParty)   // 보스 원정 등 최소 인원 미달
            {
                ImGui::TextDisabled("이 원정은 최소 %d명이 함께 가야 해요. (지금 %d명)",
                    minParty, static_cast<int>(state.party.size()));
            }
            else
            {
                std::string names;
                for (int i : state.party)
                {
                    if (!names.empty()) names += ", ";
                    names += camp.GetAdventurer(i).name;
                }
                ImGui::Text("파티: %s", names.c_str());
                ImGui::SameLine();
                if (ImGui::Button("출발!", ImVec2(120.0f, 0.0f)))
                {
                    action.startExpedition = true;
                    action.party = state.party;
                    action.regionIndex = state.selectedRegion;
                }
                else {
                    const int bonus = camp.GetPartyBonus(state.party);
                    if (bonus > 0)
                    {
                        ImGui::TextColored(kGreen, "친밀도 보너스: 판정 +%d", bonus);
                    }
                }
            }
            ImGui::Separator();

            // ── 고른 모험가 자세히 ──
            const int selected = state.selectedAdventurer;
            const Adventurer& adventurer = camp.GetAdventurer(selected);
            const Stats stats = camp.GetEffectiveStats(selected);
            ImGui::Text("%s — 힘 %d · 요령 %d · 지능 %d · 활력 %d", adventurer.name.c_str(),
                stats.might, stats.cunning, stats.intellect, stats.vitality);
            const int penalty = camp.GetFatiguePenalty(selected);
            const std::string fatigueText = "피로 " + std::to_string(static_cast<int>(adventurer.fatigue)) + " / 100" +
                (penalty > 0 ? "  (출발 시 능력치 -" + std::to_string(penalty) + ")" : "");
            ImGui::ProgressBar(static_cast<float>(adventurer.fatigue / 100.0), ImVec2(-1.0f, 0.0f), fatigueText.c_str());

            if (adventurer.state == AdventurerState::OnExpedition)
            {
                if (const Expedition* expedition = camp.GetExpeditionFor(selected))
                {
                    const Region& region = camp.GetRegion(expedition->regionIndex);
                    const std::string overlay = region.name + " — 남은 시간 " +
                        FormatDuration(expedition->returnAt - now);
                    ImGui::ProgressBar(expedition->GetProgress(now), ImVec2(-1.0f, 0.0f), overlay.c_str());
                }
            }
            else if (adventurer.state == AdventurerState::Returned)
            {
                ImGui::Text("전리품 주머니: %s", adventurer.pendingLoot.Describe().c_str());
                if (ImGui::Button("전리품 정리", ImVec2(120.0f, 0.0f)))
                {
                    action.collect = true;
                    action.adventurerIndex = selected;
                }
            }
        }
        // -- 장비 관리 --
        void DrawEquipmentTab(const Camp& camp, CampPanelState& state, PanelAction& action)
        {
            if (state.selectedAdventurer < 0 || state.selectedAdventurer >= camp.GetAdventurerCount())
            {
                state.selectedAdventurer = 0;
            }

            // ── 모험가 고르기 (콤보 박스: 원정 탭과 선택을 공유) ──
            if (ImGui::BeginCombo("모험가", camp.GetAdventurer(state.selectedAdventurer).name.c_str()))
            {
                for (int i = 0; i < camp.GetAdventurerCount(); ++i)
                {
                    ImGui::PushID(i);
                    if (ImGui::Selectable(camp.GetAdventurer(i).name.c_str(), state.selectedAdventurer == i))
                    {
                        state.selectedAdventurer = i;
                    }
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }

            const int selected = state.selectedAdventurer;
            const Adventurer& adventurer = camp.GetAdventurer(selected);
            const bool away = adventurer.state == AdventurerState::OnExpedition;
            const Stats stats = camp.GetEffectiveStats(selected);
            ImGui::Text("능력치: 힘 %d · 요령 %d · 지능 %d · 활력 %d",
                stats.might, stats.cunning, stats.intellect, stats.vitality);
            if (away) ImGui::TextDisabled("원정 중이라 장비를 바꿀 수 없어요.");
            ImGui::Separator();

            // ── 장착 칸 ──
            const std::vector<EquipmentDef>& defs = camp.GetData().equipment;
            for (int s = 0; s < kEquipSlotCount; ++s)
            {
                ImGui::PushID(s);
                const int index = adventurer.equipment[s];
                const char* slotName = SlotName(static_cast<EquipSlot>(s));
                if (index >= 0)
                {
                    const EquipmentDef& def = defs[index];
                    ImGui::Text("%s: %s (%s)", slotName, def.name.c_str(), BonusText(def.bonus).c_str());
                    ImGui::SameLine();
                    ImGui::BeginDisabled(away);
                    if (ImGui::SmallButton("해제"))
                    {
                        action.unequipSlot = s;
                        action.adventurerIndex = selected;
                    }
                    ImGui::EndDisabled();
                }
                else
                {
                    ImGui::TextDisabled("%s: 없음", slotName);
                }
                ImGui::PopID();
            }
            ImGui::Separator();

            // ── 제작 , 창고 표 ──
            const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_ScrollY;
            if (ImGui::BeginTable("equipment", 5, flags, ImVec2(0.0f, 0.0f)))   // (0,0) = 남은 공간을 채움
            {
                ImGui::TableSetupColumn("장비");
                ImGui::TableSetupColumn("효과");
                ImGui::TableSetupColumn("비용");
                ImGui::TableSetupColumn("보유");
                ImGui::TableSetupColumn("");
                ImGui::TableHeadersRow();

                for (int i = 0; i < static_cast<int>(defs.size()); ++i)
                {
                    const EquipmentDef& def = defs[i];
                    ImGui::PushID(i);
                    ImGui::TableNextRow();

                    ImGui::TableNextColumn();
                    ImGui::Text("[%s] %s (%s)", TierName(def.tier), def.name.c_str(), SlotName(def.slot));
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(BonusText(def.bonus).c_str());
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(def.cost.Describe().c_str());
                    ImGui::TableNextColumn();
                    ImGui::Text("%d", camp.GetEquipmentStock(i));

                    ImGui::TableNextColumn();
                    ImGui::BeginDisabled(!camp.CanCraft(i));
                    if (ImGui::SmallButton("제작")) action.craftEquipment = i;
                    ImGui::EndDisabled();
                    ImGui::SameLine();
                    ImGui::BeginDisabled(away || camp.GetEquipmentStock(i) <= 0);
                    if (ImGui::SmallButton("장착"))
                    {
                        action.equipEquipment = i;
                        action.adventurerIndex = selected;
                    }
                    ImGui::EndDisabled();

                    ImGui::PopID();
                }
                ImGui::EndTable();
            }
        }
        // -- 관계 관리 --
        void DrawRelationsTab(const Camp& camp)
        {
            const std::vector<RelationLevelDef>& levels = camp.GetData().relationLevels;
            const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH;
            if (ImGui::BeginTable("relations", 3, flags))
            {
                ImGui::TableSetupColumn("두 사람");
                ImGui::TableSetupColumn("관계");
                ImGui::TableSetupColumn("친밀도");
                ImGui::TableHeadersRow();

                const int n = camp.GetAdventurerCount();
                for (int a = 0; a < n; ++a)
                {
                    for (int b = a + 1; b < n; ++b)
                    {
                        const int value = camp.GetAffinity(a, b);
                        const int level = camp.GetRelationLevel(a, b);
                        ImGui::PushID(a * n + b);
                        ImGui::TableNextRow();

                        ImGui::TableNextColumn();
                        ImGui::Text("%s · %s", camp.GetAdventurer(a).name.c_str(), camp.GetAdventurer(b).name.c_str());

                        ImGui::TableNextColumn();
                        if (levels[level].partyBonus > 0)
                            ImGui::Text("%s (판정 +%d)", levels[level].name.c_str(), levels[level].partyBonus);
                        else
                            ImGui::TextUnformatted(levels[level].name.c_str());

                        ImGui::TableNextColumn();
                        if (level + 1 < static_cast<int>(levels.size()))   // 다음 단계까지 진행 바
                        {
                            const int from = levels[level].minAffinity;
                            const int to = levels[level + 1].minAffinity;
                            const std::string overlay = std::to_string(value) + " / " + std::to_string(to);
                            ImGui::ProgressBar(static_cast<float>(value - from) / static_cast<float>(to - from),
                                ImVec2(-1.0f, 0.0f), overlay.c_str());
                        }
                        else
                        {
                            ImGui::Text("%d (최고)", value);
                        }
                        ImGui::PopID();
                    }
                }
                ImGui::EndTable();
            }
            ImGui::Spacing();
            ImGui::TextDisabled("함께 원정을 다녀오면 친밀도 +%d. 파티에서 가장 높은 관계의 보너스가 판정에 더해져요.",
                camp.GetData().affinityPerExpedition);
        }
        // --- 건설 탭 표시---
        void DrawBuildTab(const Camp& camp, PanelAction& action)
        {
            // ── 캠프 단계 ──
            const std::vector<CampStageDef>& stages = camp.GetData().campStages;
            const int stage = camp.GetCampStage();
            ImGui::Text("캠프 단계: %s (%d / %d)", stages[stage].name.c_str(), stage + 1, static_cast<int>(stages.size()));
            ImGui::TextDisabled("%s", stages[stage].description.c_str());

            if (stage + 1 < static_cast<int>(stages.size()))
            {
                const CampStageDef& next = stages[stage + 1];
                ImGui::Text("다음 단계: %s — 비용 %s", next.name.c_str(), next.upgradeCost.Describe().c_str());
                ImGui::SameLine();
                ImGui::BeginDisabled(!camp.CanUpgradeCamp());
                if (ImGui::Button("성장")) action.upgradeCamp = true;
                ImGui::EndDisabled();
            }
            else
            {
                ImGui::TextDisabled("최고 단계예요.");
            }
            ImGui::Separator();
            ImGui::Text("현재 효과: 판정 +%d · 원정 시간 -%d%% · 금화 +%d%% · 동시 원정 %d",
                camp.GetFacilityBonus(FacilityEffect::RollBonus),
                camp.GetFacilityBonus(FacilityEffect::DurationReductionPercent),
                camp.GetFacilityBonus(FacilityEffect::GoldBonusPercent),
                camp.GetMaxExpeditions());
            ImGui::Separator();

            const std::vector<FacilityDef>& facilities = camp.GetData().facilities;
            for (int i = 0; i < static_cast<int>(facilities.size()); ++i)
            {
                const FacilityDef& def = facilities[i];
                ImGui::PushID(i);

                ImGui::TextUnformatted(def.name.c_str());
                ImGui::SameLine();
                ImGui::TextDisabled("— %s", def.description.c_str());

                if (camp.IsBuilt(i))
                {
                    ImGui::TextColored(kGreen, "  지음");
                }
                else if (!camp.IsFacilityUnlocked(i))
                {
                    ImGui::TextDisabled("  잠김: [%s] 단계부터", stages[def.requiredStage].name.c_str());
                }
                else
                {
                    ImGui::Text("  비용: %s", def.cost.Describe().c_str());
                    ImGui::SameLine();
                    ImGui::BeginDisabled(!camp.CanBuild(i));
                    if (ImGui::Button("짓기"))
                    {
                        action.buildFacility = i;
                    }
                    ImGui::EndDisabled();
                }
                
                ImGui::Spacing();
                ImGui::PopID();
            }
        }
        // ---인벤토리 표시---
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
        // ---일지 탭 표시---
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
        // ---보기 탭 표시---
        void DrawDisplayTab(DisplaySettings& display, float currentHour)
        {
            ImGui::TextUnformatted("배경 (화면을 얼마나 가릴지 직접 비교해 보세요)");
            ImGui::Checkbox("조명: 시간대에 따라 빛의 색 (화면은 가리지 않음)", &display.lighting);
            ImGui::Checkbox("땅: 캠프 아래 한 줄", &display.ground);
            ImGui::Checkbox("하늘: 아래에서 위로 옅어짐 (가장 많이 가림)", &display.sky);
            ImGui::Checkbox("원경: 멀리 보이는 성 (변두리 성 단계부터)", &display.farView);
            ImGui::Checkbox("별: 밤하늘에 은은하게 반짝임", &display.stars);
            ImGui::Checkbox("머리 공간: 띠 위 48px (높은 지붕 · 나중에 해 · 새, 그린 곳만 가림)", &display.headroom);
            ImGui::Separator();

            const int hour = static_cast<int>(currentHour);
            const int minute = static_cast<int>((currentHour - hour) * 60.0f);
            ImGui::Text("지금 보이는 시각: %02d:%02d", hour, minute);
            ImGui::Checkbox("실제 시각 사용", &display.useRealTime);
            ImGui::BeginDisabled(display.useRealTime);
            ImGui::SliderFloat("미리보기 시각", &display.previewHour, 0.0f, 24.0f, "%.1f시");
            ImGui::EndDisabled();
        }

        constexpr double kReminiscenceLineSec = 1.6;   // 회상 한 줄이 나오는 간격

        // 엔딩 화면과 전설 탭이 같이 쓰는 확인 단계
        void DrawLegendConfirm(const Camp& camp, CampPanelState& state, PanelAction& action)
        {
            ImGui::TextColored(kGold, "정말 전설로 남길까요?");
            ImGui::TextWrapped("캠프 · 모험가 · 자원 · 장비가 모두 처음으로 돌아가요. "
                "전설의 불씨(+%d)와 특전, 전설 기록만 남아요.", camp.GetLegendEmbers());
            ImGui::Spacing();
            if (ImGui::Button("네, 전설로 남길게요", ImVec2(180.0f, 0.0f)))
            {
                action.becomeLegend = true;
                state.confirmLegend = false;
            }
            ImGui::SameLine();
            if (ImGui::Button("아니요", ImVec2(100.0f, 0.0f))) state.confirmLegend = false;
        }

        // 엔딩: 회상 문장이 한 줄씩 → 선택
        void DrawEndingView(const Camp& camp, CampPanelState& state, PanelAction& action)
        {
            const double now = ImGui::GetTime();
            if (state.endingStartTime < 0.0) state.endingStartTime = now;   // 처음 열린 순간부터

            const std::vector<std::string> lines = camp.BuildReminiscence();
            const int total = static_cast<int>(lines.size());
            const int shown = std::min(total, 1 + static_cast<int>((now - state.endingStartTime) / kReminiscenceLineSec));

            ImGui::Spacing();
            for (int i = 0; i < shown; ++i)
            {
                if (i == 0) ImGui::TextColored(kGold, "%s", lines[i].c_str());
                else ImGui::TextWrapped("%s", lines[i].c_str());
                ImGui::Spacing();
            }
            if (shown < total)
            {
                if (ImGui::SmallButton("넘기기")) state.endingStartTime = now - kReminiscenceLineSec * total;
                return;
            }

            ImGui::Separator();
            if (state.confirmLegend)
            {
                DrawLegendConfirm(camp, state, action);
                return;
            }
            ImGui::TextUnformatted("이 이야기를 어떻게 할까요?");
            ImGui::Spacing();
            if (ImGui::Button("계속 키우기", ImVec2(160.0f, 0.0f))) action.continueAfterEnding = true;
            ImGui::SameLine();
            ImGui::TextDisabled("지금 캠프 그대로 계속해요.");
            if (ImGui::Button("전설로 남기기", ImVec2(160.0f, 0.0f))) state.confirmLegend = true;
            ImGui::SameLine();
            ImGui::TextDisabled("처음부터 다시 · 전설의 불씨 +%d", camp.GetLegendEmbers());
            ImGui::Spacing();
            ImGui::TextDisabled("계속 키우다가도 [전설] 탭에서 언제든 전설로 남길 수 있어요.");
        }

        // 전설 탭: 불씨 · 특전 · 전설로 남기기 · 지난 전설
        void DrawLegendTab(const Camp& camp, CampPanelState& state, PanelAction& action)
        {
            const LegacyState& legacy = camp.GetLegacy();
            ImGui::TextColored(kGold, "전설의 불씨: %d", legacy.embers);
            ImGui::SameLine();
            ImGui::TextDisabled("   남긴 전설: %d", legacy.legends);
            ImGui::Separator();

            // ── 특전 ──
            const std::vector<LegacyPerkDef>& perks = camp.GetData().perks;
            const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH;
            if (ImGui::BeginTable("perks", 4, flags))
            {
                ImGui::TableSetupColumn("특전");
                ImGui::TableSetupColumn("효과 (단계마다)");
                ImGui::TableSetupColumn("단계");
                ImGui::TableSetupColumn("");
                ImGui::TableHeadersRow();

                for (int i = 0; i < static_cast<int>(perks.size()); ++i)
                {
                    const LegacyPerkDef& perk = perks[i];
                    const int level = camp.GetPerkLevel(i);
                    ImGui::PushID(i);
                    ImGui::TableNextRow();

                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(perk.name.c_str());
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(perk.description.c_str());
                    ImGui::TableNextColumn();
                    ImGui::Text("%d / %d", level, perk.maxLevel);
                    ImGui::TableNextColumn();
                    if (level >= perk.maxLevel)
                    {
                        ImGui::TextDisabled("최고");
                    }
                    else
                    {
                        const std::string label = "불씨 " + std::to_string(camp.GetPerkCost(i));
                        ImGui::BeginDisabled(!camp.CanBuyPerk(i));
                        if (ImGui::SmallButton(label.c_str())) action.buyPerk = i;
                        ImGui::EndDisabled();
                    }
                    ImGui::PopID();
                }
                ImGui::EndTable();
            }
            ImGui::Separator();

            // ── 전설로 남기기 ──
            if (!camp.IsBossDefeated())
            {
                ImGui::TextDisabled("용을 쓰러뜨리면 이 캠프를 전설로 남길 수 있어요.");
            }
            else if (state.confirmLegend)
            {
                DrawLegendConfirm(camp, state, action);
            }
            else
            {
                const std::string label = "전설로 남기기 (불씨 +" + std::to_string(camp.GetLegendEmbers()) + ")";
                if (ImGui::Button(label.c_str())) state.confirmLegend = true;
            }

            // ── 지난 전설 ──
            if (!legacy.tales.empty())
            {
                ImGui::Separator();
                ImGui::TextUnformatted("전해 내려오는 이야기");
                for (const std::string& tale : legacy.tales) ImGui::TextWrapped("· %s", tale.c_str());
            }
        }

        // 못 찾은 유물의 힌트: 어느 지역의 사건인가
        std::string RelicHint(const Camp& camp, const RelicDef& relic)
        {
            const std::vector<std::string>& regions = camp.GetData().events[relic.eventIndex].regions;
            if (regions.empty()) return "어느 원정에서든, 아주 드물게";

            const int region = camp.GetData().FindRegionIndex(regions.front());
            if (region < 0 || !camp.IsRegionUnlocked(region)) return "아직 가 보지 못한 곳 어딘가에";
            return "[" + camp.GetRegion(region).name + "] 어딘가에 잠들어 있다";
        }

        // 유물 도감: 찾은 것은 이름 · 설명 · 개수, 못 찾은 것은 ??? + 힌트
        void DrawCodexTab(const Camp& camp)
        {
            const std::vector<RelicDef>& relics = camp.GetData().relics;
            ImGui::TextColored(kGold, "유물 도감  %d / %d", camp.GetRelicsFound(), static_cast<int>(relics.size()));
            if (ImGui::GetContentRegionAvail().x > 420.0f) ImGui::SameLine();   // 좁은 쪽지에선 다음 줄로
            ImGui::TextDisabled("  (전설로 남겨도 도감은 남아요)");
            ImGui::Separator();

            ImGui::BeginChild("codex", ImVec2(0.0f, 0.0f));   // 남은 공간을 채우는 스크롤 영역
            for (int i = 0; i < static_cast<int>(relics.size()); ++i)
            {
                const RelicDef& relic = relics[i];
                const int count = camp.GetRelicCount(i);
                ImGui::PushID(i);
                if (count > 0)
                {
                    ImGui::TextColored(kGold, "%s", relic.name.c_str());
                    if (count > 1)
                    {
                        ImGui::SameLine();
                        ImGui::TextDisabled("x%d", count);
                    }
                    ImGui::TextWrapped("  %s", relic.description.c_str());
                }
                else
                {
                    ImGui::TextDisabled("???");
                    ImGui::TextDisabled("  %s", RelicHint(camp, relic).c_str());
                }
                ImGui::Spacing();
                ImGui::PopID();
            }
            ImGui::EndChild();
        }


        // ─── 양피지 · 책갈피 ───
        constexpr float kCoverBand = 8.0f;    // 위쪽 가죽 표지 띠 두께
        constexpr float kRibbonW = 54.0f;
        constexpr float kRibbonShort = 32.0f;   // 안 고른 책갈피 길이 (V자 포함)
        constexpr float kRibbonLong = 44.0f;   // 고른 책갈피
        constexpr float kRibbonNotch = 7.0f;    // V자 홈 깊이
        constexpr float kRibbonGap = 6.0f;
        constexpr ImU32 kPaperColor = IM_COL32(233, 217, 180, 255);

        struct BookmarkDef
        {
            PanelTab tab;
            const char* label;
            ImU32 color;
        };

        constexpr BookmarkDef kBookmarks[] =
        {
            { PanelTab::Expedition, "원정", IM_COL32(163,  59,  43, 255) },
            { PanelTab::Companions, "동료", IM_COL32(62, 107,  74, 255) },
            { PanelTab::Build,      "건설", IM_COL32(122,  90,  46, 255) },
            { PanelTab::Records,    "기록", IM_COL32(61,  82, 118, 255) },
            { PanelTab::Legend,     "전설", IM_COL32(176, 138,  46, 255) },
            { PanelTab::Display,    "보기", IM_COL32(94,  82,  72, 255) },
        };

        // color를 toward 쪽으로 t만큼 섞는다 (안 고른 책갈피 = 살짝 바랜 색)
        ImU32 FadeToward(ImU32 color, ImU32 toward, float t)
        {
            const ImVec4 a = ImGui::ColorConvertU32ToFloat4(color);
            const ImVec4 b = ImGui::ColorConvertU32ToFloat4(toward);
            return ImGui::ColorConvertFloat4ToU32(ImVec4(
                a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, 1.0f));
        }

        // 종이 얼룩 · 바랜 가장자리 · 가죽 띠. 창의 다른 무엇보다 먼저 그려서 맨 뒤에 깔린다
        void DrawParchmentBackground()
        {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const ImVec2 p0 = ImGui::GetWindowPos();
            const ImVec2 size = ImGui::GetWindowSize();
            const ImVec2 p1(p0.x + size.x, p0.y + size.y);
            dl->PushClipRect(p0, p1, false);   // 기본 클립은 안쪽 여백까지라, 가장자리까지 그리려면 넓힌다

            // 얼룩: 자리가 고정이라 매 프레임 같은 곳에
            struct Stain { float x, y, radius; int alpha; };
            constexpr Stain kStains[] =
            {
                { 0.84f, 0.72f, 42.0f, 16 },{ 0.10f, 0.86f, 28.0f, 12 },
                { 0.58f, 0.34f, 20.0f,  8 },{ 0.30f, 0.60f, 34.0f,  7 },
            };
            for (const Stain& s : kStains)
            {
                dl->AddCircleFilled(ImVec2(p0.x + size.x * s.x, p0.y + size.y * s.y), s.radius,
                    IM_COL32(150, 110, 60, s.alpha), 24);
            }

            // 바랜 가장자리: 바깥일수록 진한 테 몇 겹
            for (int i = 0; i < 5; ++i)
            {
                const float inset = 2.0f + i * 3.0f;
                dl->AddRect(ImVec2(p0.x + inset, p0.y + inset), ImVec2(p1.x - inset, p1.y - inset),
                    IM_COL32(120, 84, 40, 44 - i * 8), 0.0f, 0, 3.0f);
            }

            // 위쪽 가죽 표지 띠 (책갈피가 여기서 늘어진다)
            dl->AddRectFilled(p0, ImVec2(p1.x, p0.y + kCoverBand), IM_COL32(107, 74, 43, 255));
            dl->AddLine(ImVec2(p0.x, p0.y + kCoverBand), ImVec2(p1.x, p0.y + kCoverBand),
                IM_COL32(70, 46, 24, 255), 2.0f);

            dl->PopClipRect();
        }

        // 책갈피 하나. 눌리면 true
        bool Bookmark(const BookmarkDef& def, bool selected, ImVec2 top)
        {
            ImGui::SetCursorScreenPos(top);
            ImGui::PushID(def.label);
            const bool clicked = ImGui::InvisibleButton("bookmark", ImVec2(kRibbonW, kRibbonLong));
            const bool hovered = ImGui::IsItemHovered();
            ImGui::PopID();
            if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

            const float length = selected ? kRibbonLong : (hovered ? kRibbonShort + 4.0f : kRibbonShort);
            const ImU32 fill = selected ? def.color : FadeToward(def.color, kPaperColor, 0.3f);
            const float x0 = top.x;
            const float x1 = top.x + kRibbonW;
            const float xm = top.x + kRibbonW * 0.5f;
            const float bodyBottom = top.y + length - kRibbonNotch;
            const float tip = top.y + length;

            ImDrawList* dl = ImGui::GetWindowDrawList();
            // 종이에 드리운 옅은 그림자
            dl->AddRectFilled(ImVec2(x0 + 2.0f, top.y), ImVec2(x1 + 2.0f, bodyBottom + 2.0f), IM_COL32(60, 40, 20, 40));
            // 몸통 + V자 꼬리 (오목한 모양이라 사각형 하나 + 삼각형 둘로 나눠 그린다)
            dl->AddRectFilled(ImVec2(x0, top.y), ImVec2(x1, bodyBottom), fill);
            dl->AddTriangleFilled(ImVec2(x0, bodyBottom), ImVec2(xm, bodyBottom), ImVec2(x0, tip), fill);
            dl->AddTriangleFilled(ImVec2(xm, bodyBottom), ImVec2(x1, bodyBottom), ImVec2(x1, tip), fill);
            // 천 결: 양옆 바느질 선
            const ImU32 stitch = IM_COL32(255, 240, 210, selected ? 70 : 45);
            dl->AddLine(ImVec2(x0 + 3.0f, top.y), ImVec2(x0 + 3.0f, bodyBottom), stitch);
            dl->AddLine(ImVec2(x1 - 4.0f, top.y), ImVec2(x1 - 4.0f, bodyBottom), stitch);
            // 글자 (몸통 가운데)
            const ImVec2 ts = ImGui::CalcTextSize(def.label);
            dl->AddText(ImVec2(xm - ts.x * 0.5f, top.y + (bodyBottom - top.y - ts.y) * 0.5f + 1.0f),
                IM_COL32(248, 236, 210, selected ? 255 : 220), def.label);
            return clicked;
        }

        bool HasLegendTab(const Camp& camp)
        {
            return camp.IsBossDefeated() || camp.GetLegacy().legends > 0;
        }

        // 책갈피 줄 + 오른쪽 [접기]. 다 그린 뒤 커서를 본문 시작으로 옮긴다. 접기를 누르면 true
        bool DrawBookmarkBar(const Camp& camp, CampPanelState& state)
        {
            const bool hasLegend = HasLegendTab(camp);
            if (state.tab == PanelTab::Legend && !hasLegend) state.tab = PanelTab::Expedition;

            const ImGuiStyle& style = ImGui::GetStyle();
            const ImVec2 winPos = ImGui::GetWindowPos();
            const float winW = ImGui::GetWindowWidth();
            const float top = winPos.y + kCoverBand;

            float x = winPos.x + style.WindowPadding.x;
            for (const BookmarkDef& def : kBookmarks)
            {
                if (def.tab == PanelTab::Legend && !hasLegend) continue;
                if (Bookmark(def, state.tab == def.tab, ImVec2(x, top))) state.tab = def.tab;
                x += kRibbonW + kRibbonGap;
            }

            const float closeW = ImGui::CalcTextSize("접기").x + style.FramePadding.x * 2.0f;
            ImGui::SetCursorScreenPos(ImVec2(winPos.x + winW - style.WindowPadding.x - closeW, top + 6.0f));
            const bool close = ImGui::SmallButton("접기");

            ImGui::SetCursorScreenPos(ImVec2(winPos.x + style.WindowPadding.x, top + kRibbonLong + 6.0f));
            return close;
        }

        // 묶인 책갈피 안의 쪽 고르기:  장비 · 관계   (고른 쪽 = 진한 잉크 + 밑줄)
        void PageSelector(int& page, std::initializer_list<const char*> names)
        {
            int i = 0;
            for (const char* name : names)
            {
                if (i > 0)
                {
                    ImGui::SameLine();
                    ImGui::TextDisabled("·");
                    ImGui::SameLine();
                }
                const bool selected = (page == i);
                ImGui::PushID(i);
                ImGui::PushStyleColor(ImGuiCol_Text,
                    ImGui::GetStyleColorVec4(selected ? ImGuiCol_Text : ImGuiCol_TextDisabled));
                if (ImGui::Selectable(name, false, 0, ImGui::CalcTextSize(name))) page = i;
                ImGui::PopStyleColor();
                if (selected)
                {
                    const ImVec2 a = ImGui::GetItemRectMin();
                    const ImVec2 b = ImGui::GetItemRectMax();
                    ImGui::GetWindowDrawList()->AddLine(ImVec2(a.x, b.y + 1.0f), ImVec2(b.x, b.y + 1.0f),
                        ImGui::GetColorU32(ImGuiCol_Text), 2.0f);
                }
                ImGui::PopID();
                ++i;
            }
            ImGui::Separator();
        }

        // ─── 쪽지용 좁은 화면 (폭 300 안팎) ───

        // 원정 쪽지: 모험가 체크 → 원정지 콤보 → 출발. 자세한 능력치 · 피로 바는 큰 책에
        void DrawExpeditionNote(const Camp& camp, CampPanelState& state, TimeSec now, PanelAction& action)
        {
            SanitizeExpeditionState(camp, state);
            const int activeCount = static_cast<int>(camp.GetExpeditions().size());
            const int maxCount = camp.GetMaxExpeditions();
            const bool slotsFull = activeCount >= maxCount;
            const bool partyFull = static_cast<int>(state.party.size()) >= Camp::kMaxPartySize;

            // ── 모험가: [체크] 이름 (직업)  상태 ──
            ImGui::TextDisabled("원정 %d / %d · 파티 %d / %d",
                activeCount, maxCount, static_cast<int>(state.party.size()), Camp::kMaxPartySize);
            for (int i = 0; i < camp.GetAdventurerCount(); ++i)
            {
                const Adventurer& a = camp.GetAdventurer(i);
                const JobDef* job = camp.GetData().FindJob(a.job);
                ImGui::PushID(i);
                bool inParty = std::find(state.party.begin(), state.party.end(), i) != state.party.end();
                ImGui::BeginDisabled(a.state != AdventurerState::Resting || (!inParty && partyFull));
                if (ImGui::Checkbox("##party", &inParty))
                {
                    if (inParty) state.party.push_back(i);
                    else std::erase(state.party, i);
                }
                ImGui::EndDisabled();
                ImGui::SameLine();
                ImGui::Text("%s (%s)", a.name.c_str(), job ? job->name.c_str() : "?");
                ImGui::SameLine();
                ImGui::TextDisabled("%s", ShortStatus(camp, i, now).c_str());
                ImGui::PopID();
            }
            ImGui::Separator();

            // ── 원정지: 콤보 하나 + 고른 곳의 정보 두 줄 ──
            const Region& current = camp.GetRegion(state.selectedRegion);
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ImGui::BeginCombo("##region", current.name.c_str()))
            {
                for (int i = 0; i < camp.GetRegionCount(); ++i)
                {
                    const Region& region = camp.GetRegion(i);
                    ImGui::PushID(1000 + i);
                    if (!camp.IsRegionUnlocked(i))
                    {
                        ImGui::BeginDisabled();
                        ImGui::Selectable(("[잠김] " + region.name).c_str(), false);
                        ImGui::EndDisabled();
                        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                        {
                            ImGui::SetTooltip("%s", RegionLockText(camp, i).c_str());
                        }
                    }
                    else if (ImGui::Selectable(region.name.c_str(), state.selectedRegion == i))
                    {
                        state.selectedRegion = i;
                    }
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }
            if (current.isBoss) ImGui::TextColored(kGold, "최종 원정 · %d명 이상", current.minPartySize);
            TextDisabledWrapped("%s · 난이도 %d · 특산 %s · 완주 %d회",
                FormatDuration(camp.GetExpeditionDuration(state.selectedRegion)).c_str(), current.difficulty,
                GetResourceName(current.specialty), camp.GetRegionClears(state.selectedRegion));
            TextDisabledWrapped("주로 요구: %s", RegionFocusText(current).c_str());
            ImGui::Spacing();

            // ── 출발 ──
            const int partySize = static_cast<int>(state.party.size());
            if (slotsFull)
            {
                TextDisabledWrapped("원정 슬롯이 가득 찼어요. (%d / %d)", activeCount, maxCount);
            }
            else if (state.party.empty())
            {
                TextDisabledWrapped("함께 떠날 모험가를 체크하세요. (처음 체크한 사람이 리더)");
            }
            else if (partySize < current.minPartySize)
            {
                TextDisabledWrapped("최소 %d명이 함께 가야 해요. (지금 %d명)", current.minPartySize, partySize);
            }
            else
            {
                const int bonus = camp.GetPartyBonus(state.party);
                if (bonus > 0) ImGui::TextColored(kGreen, "친밀도 보너스: 판정 +%d", bonus);
                if (ImGui::Button("출발!", ImVec2(-FLT_MIN, 0.0f)))
                {
                    action.startExpedition = true;
                    action.party = state.party;
                    action.regionIndex = state.selectedRegion;
                }
            }
        }

        // 장비 쪽지: 모험가 콤보 → 장착 칸 → 장비 목록 (한 장비 = 이름줄 + 정보줄)
        void DrawEquipmentNote(const Camp& camp, CampPanelState& state, PanelAction& action)
        {
            if (state.selectedAdventurer < 0 || state.selectedAdventurer >= camp.GetAdventurerCount())
            {
                state.selectedAdventurer = 0;
            }
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ImGui::BeginCombo("##adventurer", camp.GetAdventurer(state.selectedAdventurer).name.c_str()))
            {
                for (int i = 0; i < camp.GetAdventurerCount(); ++i)
                {
                    ImGui::PushID(i);
                    if (ImGui::Selectable(camp.GetAdventurer(i).name.c_str(), state.selectedAdventurer == i))
                    {
                        state.selectedAdventurer = i;
                    }
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }

            const int selected = state.selectedAdventurer;
            const Adventurer& adventurer = camp.GetAdventurer(selected);
            const bool away = adventurer.state == AdventurerState::OnExpedition;
            const Stats stats = camp.GetEffectiveStats(selected);
            ImGui::TextDisabled("힘 %d · 요령 %d · 지능 %d · 활력 %d",
                stats.might, stats.cunning, stats.intellect, stats.vitality);
            if (away) TextDisabledWrapped("원정 중이라 장비를 바꿀 수 없어요.");

            // ── 장착 칸 ──
            const std::vector<EquipmentDef>& defs = camp.GetData().equipment;
            for (int s = 0; s < kEquipSlotCount; ++s)
            {
                ImGui::PushID(s);
                const int index = adventurer.equipment[s];
                const char* slotName = SlotName(static_cast<EquipSlot>(s));
                if (index >= 0)
                {
                    ImGui::Text("%s: %s", slotName, defs[index].name.c_str());
                    SameLineRight(SmallButtonWidth("해제"));
                    ImGui::BeginDisabled(away);
                    if (ImGui::SmallButton("해제"))
                    {
                        action.unequipSlot = s;
                        action.adventurerIndex = selected;
                    }
                    ImGui::EndDisabled();
                }
                else
                {
                    ImGui::TextDisabled("%s: 없음", slotName);
                }
                ImGui::PopID();
            }
            ImGui::Separator();

            // ── 장비 목록 ──
            const float buttonsW = SmallButtonWidth("제작") + ImGui::GetStyle().ItemSpacing.x + SmallButtonWidth("장착");
            for (int i = 0; i < static_cast<int>(defs.size()); ++i)
            {
                const EquipmentDef& def = defs[i];
                const int stock = camp.GetEquipmentStock(i);
                ImGui::PushID(i);

                ImGui::Text("[%s] %s", TierName(def.tier), def.name.c_str());
                SameLineRight(buttonsW);
                ImGui::BeginDisabled(!camp.CanCraft(i));
                if (ImGui::SmallButton("제작")) action.craftEquipment = i;
                ImGui::EndDisabled();
                ImGui::SameLine();
                ImGui::BeginDisabled(away || stock <= 0);
                if (ImGui::SmallButton("장착"))
                {
                    action.equipEquipment = i;
                    action.adventurerIndex = selected;
                }
                ImGui::EndDisabled();

                TextDisabledWrapped("%s · %s · %s · 보유 %d", SlotName(def.slot), BonusText(def.bonus).c_str(),
                    def.cost.Describe().c_str(), stock);
                ImGui::Spacing();
                ImGui::PopID();
            }
        }

        // 관계 쪽지: 한 쌍 = "두 사람  관계" 줄 + 친밀도 바
        void DrawRelationsNote(const Camp& camp)
        {
            const std::vector<RelationLevelDef>& levels = camp.GetData().relationLevels;
            const int n = camp.GetAdventurerCount();
            for (int a = 0; a < n; ++a)
            {
                for (int b = a + 1; b < n; ++b)
                {
                    const int value = camp.GetAffinity(a, b);
                    const int level = camp.GetRelationLevel(a, b);
                    ImGui::PushID(a * n + b);

                    ImGui::Text("%s · %s", camp.GetAdventurer(a).name.c_str(), camp.GetAdventurer(b).name.c_str());
                    ImGui::SameLine();
                    if (levels[level].partyBonus > 0)
                        ImGui::TextDisabled("%s (판정 +%d)", levels[level].name.c_str(), levels[level].partyBonus);
                    else
                        ImGui::TextDisabled("%s", levels[level].name.c_str());

                    if (level + 1 < static_cast<int>(levels.size()))
                    {
                        const int from = levels[level].minAffinity;
                        const int to = levels[level + 1].minAffinity;
                        const std::string overlay = std::to_string(value) + " / " + std::to_string(to);
                        ImGui::ProgressBar(static_cast<float>(value - from) / static_cast<float>(to - from),
                            ImVec2(-FLT_MIN, 0.0f), overlay.c_str());
                    }
                    else
                    {
                        ImGui::TextDisabled("친밀도 %d (최고)", value);
                    }
                    ImGui::Spacing();
                    ImGui::PopID();
                }
            }
            TextDisabledWrapped("함께 원정을 다녀오면 친밀도 +%d. 파티에서 가장 높은 관계의 보너스가 판정에 더해져요.",
                camp.GetData().affinityPerExpedition);
        }

        // 시설 데이터의 page 이름 → 그릴 내용 (이름 목록은 DataLoader의 kPages와 같아야 한다)
        void DrawNotePage(const std::string& page, const Camp& camp, CampPanelState& state, TimeSec now,
            PanelAction& action)
        {
            if (page == "expedition")     DrawExpeditionNote(camp, state, now, action);
            else if (page == "equipment") DrawEquipmentNote(camp, state, action);
            else if (page == "relations") DrawRelationsNote(camp);
            else if (page == "inventory") DrawInventoryTab(camp);
            else if (page == "journal")   DrawJournalTab(camp, state);
            else if (page == "codex")     DrawCodexTab(camp);
        }
      
    }

    PanelAction DrawCampPanel(const Camp& camp, CampPanelState& state, TimeSec now,
        DisplaySettings& display, float currentHour)
    {
        PanelAction action;
        DrawParchmentBackground();

        if (camp.IsEndingPending())   // 엔딩: 책갈피 대신 회상 장면
        {
            ImGui::SetCursorPosY(kCoverBand + 14.0f);   // 가죽 띠 아래부터
            DrawEndingView(camp, state, action);
            return action;
        }
        state.endingStartTime = -1.0;   // 다음 엔딩은 처음부터

        action.closePanel = DrawBookmarkBar(camp, state);

        // 묶인 책갈피는 쪽 고르기를 위에 (스크롤 밖이라 항상 보인다)
        if (state.tab == PanelTab::Companions) PageSelector(state.companionsPage, { "장비", "관계" });
        if (state.tab == PanelTab::Records)    PageSelector(state.recordsPage, { "인벤토리", "유물 도감", "모험 일지" });

        // 본문은 남은 공간의 스크롤 영역에 (창째로 스크롤하면 책갈피 아래로 글이 겹친다)
        ImGui::BeginChild("page", ImVec2(0.0f, 0.0f));
        switch (state.tab)
        {
        case PanelTab::Expedition: DrawExpeditionTab(camp, state, now, action); break;
        case PanelTab::Companions:
            if (state.companionsPage == 0) DrawEquipmentTab(camp, state, action);
            else DrawRelationsTab(camp);
            break;
        case PanelTab::Build:      DrawBuildTab(camp, action); break;
        case PanelTab::Records:
            if (state.recordsPage == 0)      DrawInventoryTab(camp);
            else if (state.recordsPage == 1) DrawCodexTab(camp);
            else                             DrawJournalTab(camp, state);
            break;
        case PanelTab::Legend:     DrawLegendTab(camp, state, action); break;
        case PanelTab::Display:    DrawDisplayTab(display, currentHour); break;
        case PanelTab::Count:      break;
        }
        ImGui::EndChild();
        return action;
    }
    
    PanelAction DrawFacilityNote(const Camp& camp, CampPanelState& state, int facilityIndex, TimeSec now, int arrow)
    {
        PanelAction action;
        DrawParchmentBackground();
        const FacilityDef& def = camp.GetData().facilities[facilityIndex];

        // 머리줄: (◀) 건물 이름 (▶) ............ [닫기]
        ImGui::SetCursorPosY(kCoverBand + 6.0f);
        if (arrow < 0)
        {
            ImGui::TextDisabled("◀");
            ImGui::SameLine();
        }
        ImGui::TextColored(kGold, "%s", def.name.c_str());
        if (arrow > 0)
        {
            ImGui::SameLine();
            ImGui::TextDisabled("▶");
        }
        const ImGuiStyle& style = ImGui::GetStyle();
        const float closeW = ImGui::CalcTextSize("닫기").x + style.FramePadding.x * 2.0f;
        ImGui::SameLine(ImGui::GetWindowWidth() - style.WindowPadding.x - closeW);
        if (ImGui::SmallButton("닫기")) action.closePanel = true;

        ImGui::TextDisabled("%s", def.description.c_str());
        ImGui::Separator();

        ImGui::BeginChild("page", ImVec2(0.0f, 0.0f));
        DrawNotePage(def.page, camp, state, now, action);
        ImGui::EndChild();
        return action;
    }
}