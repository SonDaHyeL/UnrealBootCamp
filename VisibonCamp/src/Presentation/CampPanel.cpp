#include "CampPanel.h"

#include <algorithm>
#include <iterator>   // std::size
#include <cmath>
#include <cstdarg>
#include <initializer_list>
#include <string>

#include <imgui.h>

namespace vc::presentation
{
    namespace
    {
        using namespace vc::sim;
        const ImVec4 kGold(0.60f, 0.38f, 0.04f, 1.0f);    // 금박 잉크
        const ImVec4 kGreen(0.20f, 0.45f, 0.20f, 1.0f);   // 초록 잉크

        // ─────────────────────────── 글 만들기 ───────────────────────────

        // 42 > 42초, 900 > 15분, 3725 > 1시간 2분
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

        // Stats{3, 2, 1, 4} → "힘 3 · 요령 2 · 지능 1 · 활력 4"
        std::string StatsText(const Stats& stats)
        {
            std::string out;
            for (int i = 0; i < kStatCount; ++i)
            {
                const StatType type = static_cast<StatType>(i);
                if (!out.empty()) out += " · ";
                out += std::string(GetStatName(type)) + " " + std::to_string(stats.Get(type));
            }
            return out;
        }

        // Stats{0, 2, 0, 1} → "요령+2 · 활력+1" (0은 빼고)
        std::string BonusText(const Stats& bonus)
        {
            std::string out;
            for (int i = 0; i < kStatCount; ++i)
            {
                const StatType type = static_cast<StatType>(i);
                const int value = bonus.Get(type);
                if (value == 0) continue;
                if (!out.empty()) out += " · ";
                out += std::string(GetStatName(type)) + (value > 0 ? "+" : "") + std::to_string(value);
            }
            return out.empty() ? "효과 없음" : out;
        }

        std::string RegionFocusText(const Region& region)
        {
            std::string out;
            for (int i = 0; i < kStatCount; ++i)
            {
                if (!region.focusStats[i]) continue;
                if (!out.empty()) out += "·";
                out += GetStatName(static_cast<StatType>(i));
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

        // 모험가 상태 짧게 ("쉼", "원정 12분", "부상 3분", "가방 정리 대기")
        std::string ShortStatus(const Camp& camp, int index, TimeSec now)
        {
            const Adventurer& a = camp.GetAdventurer(index);
            if (a.mercenary && a.state != AdventurerState::OnExpedition)   // 용병: 계약 여부 · 떠나기까지
            {
                if (a.contracted) return "용병 · 계약됨 (다음 원정 1회)";
                return "용병 · " + FormatDuration(a.leaveAt - now) + " 뒤 떠남";
            }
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

        // ─────────────────────────── 작은 UI 도우미 ───────────────────────────

        // 흐린 글씨 + 폭에 맞춰 줄바꿈 (쪽지처럼 좁은 곳에서도 넘치지 않게)
        void TextDisabledWrapped(const char* fmt, ...)
        {
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            va_list args;
            va_start(args, fmt);
            ImGui::TextWrappedV(fmt, args);
            va_end(args);
            ImGui::PopStyleColor();
        }

        float SmallButtonWidth(const char* label)
        {
            return ImGui::CalcTextSize(label).x + ImGui::GetStyle().FramePadding.x * 2.0f;
        }

        // 같은 줄의 오른쪽 끝으로 (뒤에 올 것의 폭 = width)
        void SameLineRight(float width)
        {
            ImGui::SameLine();
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, ImGui::GetContentRegionAvail().x - width));
        }

        // 고른 모험가 번호가 범위 안에 있게
        void ClampSelectedAdventurer(const Camp& camp, CampPanelState& state)
        {
            if (state.selectedAdventurer < 0 || state.selectedAdventurer >= camp.GetAdventurerCount())
            {
                state.selectedAdventurer = 0;
            }
        }

        // 원정 고르기 상태 정리: 잠긴 지역 · 없는 모험가 · 더 이상 쉬는 중이 아닌 파티원
        void SanitizeExpeditionState(const Camp& camp, CampPanelState& state)
        {
            if (!camp.IsRegionUnlocked(state.selectedRegion)) state.selectedRegion = 0;   // 잠긴 지역은 고를 수 없게
            ClampSelectedAdventurer(camp, state);
            std::erase_if(state.party, [&](int i)   // 방금 출발했거나 돌아와 정리 대기 등
                {
                    if (i < 0 || i >= camp.GetAdventurerCount()) return true;
                    const Adventurer& a = camp.GetAdventurer(i);
                    return a.state != AdventurerState::Resting || (a.mercenary && !a.contracted);
                });
        }

        // ─────────────────────────── 페이지: 원정 ───────────────────────────
        // 큰 책(wide)과 원정 쪽지가 같이 쓴다. 다른 점: 원정지 고르기(목록 / 콤보), 고른 모험가 자세히 보기

        // [체크 = 파티] 이름 (직업) — 상태. 이름을 누르면 그 모험가를 고른다
        void DrawPartyList(const Camp& camp, CampPanelState& state, TimeSec now)
        {
            const bool partyFull = static_cast<int>(state.party.size()) >= kMaxPartySize;
            ImGui::TextDisabled("원정 %d / %d · 파티 %d / %d", static_cast<int>(camp.GetExpeditions().size()),
                camp.GetMaxExpeditions(), static_cast<int>(state.party.size()), kMaxPartySize);

            for (int i = 0; i < camp.GetAdventurerCount(); ++i)
            {
                const Adventurer& a = camp.GetAdventurer(i);
                const JobDef* job = camp.GetData().FindJob(a.job);
                const std::string label = a.name + " (" + (job ? job->name : std::string("?")) + ") — " +
                    ShortStatus(camp, i, now);

                ImGui::PushID(i);
                bool inParty = std::find(state.party.begin(), state.party.end(), i) != state.party.end();
                const bool unhired = a.mercenary && !a.contracted;   // 계약 전 용병은 데려갈 수 없다
                ImGui::BeginDisabled(a.state != AdventurerState::Resting || unhired || (!inParty && partyFull));
                if (ImGui::Checkbox("##party", &inParty))   // "##" = 화면에 안 보이는 ID
                {
                    if (inParty) state.party.push_back(i);
                    else std::erase(state.party, i);
                }
                ImGui::EndDisabled();
                ImGui::SameLine();
                if (ImGui::Selectable(label.c_str(), state.selectedAdventurer == i)) state.selectedAdventurer = i;
                ImGui::PopID();
            }
        }

        // 넓은 곳: 모든 원정지를 라디오 버튼 목록으로 (잠긴 곳은 조건 한 줄)
        void DrawRegionList(const Camp& camp, CampPanelState& state)
        {
            ImGui::TextUnformatted("원정지");
            for (int i = 0; i < camp.GetRegionCount(); ++i)
            {
                const Region& region = camp.GetRegion(i);
                if (!camp.IsRegionUnlocked(i))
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
        }

        // 좁은 곳: 콤보 하나 + 고른 곳의 정보 두 줄
        void DrawRegionCombo(const Camp& camp, CampPanelState& state)
        {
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
        }

        // 출발 조건 안내 또는 [출발!]
        void DrawDepartSection(const Camp& camp, const CampPanelState& state, PanelAction& action)
        {
            const int activeCount = static_cast<int>(camp.GetExpeditions().size());
            const int maxCount = camp.GetMaxExpeditions();
            const int partySize = static_cast<int>(state.party.size());
            const int minParty = camp.GetRegion(state.selectedRegion).minPartySize;

            if (activeCount >= maxCount)
            {
                TextDisabledWrapped("원정 슬롯이 가득 찼어요. (%d / %d)", activeCount, maxCount);
            }
            else if (state.party.empty())
            {
                TextDisabledWrapped("함께 떠날 모험가를 파티에 넣으세요. (최대 %d명, 첫 번째가 리더)", kMaxPartySize);
            }
            else if (std::all_of(state.party.begin(), state.party.end(),
                [&](int i) { return camp.GetAdventurer(i).mercenary; }))
            {
                TextDisabledWrapped("용병만으로는 떠날 수 없어요. 캠프 동료가 한 명은 함께 가야 해요.");
            }
            else if (partySize < minParty)   // 보스 원정 등 최소 인원 미달
            {
                TextDisabledWrapped("이 원정은 최소 %d명이 함께 가야 해요. (지금 %d명)", minParty, partySize);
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

        // 고른 모험가 자세히: 능력치 · 피로 바 · 원정 진행 · 전리품 정리
        void DrawSelectedAdventurer(const Camp& camp, const CampPanelState& state, TimeSec now, PanelAction& action)
        {
            const int selected = state.selectedAdventurer;
            const Adventurer& adventurer = camp.GetAdventurer(selected);
            ImGui::Text("%s — %s", adventurer.name.c_str(), StatsText(camp.GetEffectiveStats(selected)).c_str());

            const int penalty = camp.GetFatiguePenalty(selected);
            const std::string fatigueText = "피로 " + std::to_string(static_cast<int>(adventurer.fatigue)) + " / 100" +
                (penalty > 0 ? "  (출발 시 능력치 -" + std::to_string(penalty) + ")" : "");
            ImGui::ProgressBar(static_cast<float>(adventurer.fatigue / 100.0), ImVec2(-1.0f, 0.0f), fatigueText.c_str());

            if (adventurer.state == AdventurerState::OnExpedition)
            {
                if (const Expedition* expedition = camp.GetExpeditionFor(selected))
                {
                    const std::string overlay = camp.GetRegion(expedition->regionIndex).name + " — 남은 시간 " +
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

        void DrawExpeditionPage(const Camp& camp, CampPanelState& state, TimeSec now, PanelAction& action, bool wide)
        {
            SanitizeExpeditionState(camp, state);
            if (wide && camp.IsBossDefeated())
            {
                ImGui::TextColored(kGold, "★ 용을 쓰러뜨렸다! 캠프에 전설이 시작되었다.");
                ImGui::Separator();
            }

            DrawPartyList(camp, state, now);
            ImGui::Separator();

            const bool slotsFull = static_cast<int>(camp.GetExpeditions().size()) >= camp.GetMaxExpeditions();
            ImGui::BeginDisabled(slotsFull);
            if (wide) DrawRegionList(camp, state);
            else      DrawRegionCombo(camp, state);
            ImGui::EndDisabled();
            ImGui::Spacing();

            DrawDepartSection(camp, state, action);

            if (wide)
            {
                ImGui::Separator();
                DrawSelectedAdventurer(camp, state, now, action);
            }
        }

        // ─────────────────────────── 페이지: 장비 · 관계 ───────────────────────────
        // 좁은 쪽지에 맞춘 한 줄 + 정보 줄 형태. 큰 책에서도 그대로 쓴다

        // 모험가 콤보 → 장착 칸 → 장비 목록 (한 장비 = 이름줄 + 정보줄)
        void DrawEquipmentPage(const Camp& camp, CampPanelState& state, PanelAction& action)
        {
            ClampSelectedAdventurer(camp, state);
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
            ImGui::TextDisabled("%s", StatsText(camp.GetEffectiveStats(selected)).c_str());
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
                    ImGui::Text("%s: %s (%s)", slotName, defs[index].name.c_str(), BonusText(defs[index].bonus).c_str());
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

        // 관계 한 줄: "이름  관계 단계" + 다음 단계까지 친밀도 바
        void DrawRelationRow(const Camp& camp, int a, int b, const std::string& label)
        {
            const std::vector<RelationLevelDef>& levels = camp.GetData().relationLevels;
            const int value = camp.GetAffinity(a, b);
            const int level = camp.GetRelationLevel(a, b);
            ImGui::PushID(a * 1000 + b);

            ImGui::TextUnformatted(label.c_str());
            ImGui::SameLine();
            if (levels[level].partyBonus > 0)
                ImGui::TextDisabled("%s (판정 +%d)", levels[level].name.c_str(), levels[level].partyBonus);
            else
                ImGui::TextDisabled("%s", levels[level].name.c_str());

            if (level + 1 < static_cast<int>(levels.size()))   // 다음 단계까지 진행 바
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

        void DrawRelationsHint(const Camp& camp)
        {
            TextDisabledWrapped("함께 원정을 다녀오면 친밀도 +%d. 파티에서 가장 높은 관계의 보너스가 판정에 더해져요.",
                camp.GetData().affinityPerExpedition);
        }

        // 모든 쌍 (영웅의 전당 쪽지: 캠프 전체를 한눈에)
        void DrawRelationsPage(const Camp& camp)
        {
            const int n = camp.GetAdventurerCount();
            for (int a = 0; a < n; ++a)
            {
                for (int b = a + 1; b < n; ++b)
                {
                    DrawRelationRow(camp, a, b, camp.GetAdventurer(a).name + " · " + camp.GetAdventurer(b).name);
                }
            }
            DrawRelationsHint(camp);
        }

        // 한 사람의 관계 (모험가 쪽지): 다른 사람들을 친밀도 높은 순으로
        void DrawAdventurerRelations(const Camp& camp, int adventurerIndex)
        {
            std::vector<int> others;
            for (int b = 0; b < camp.GetAdventurerCount(); ++b)
            {
                if (b != adventurerIndex) others.push_back(b);
            }
            std::stable_sort(others.begin(), others.end(), [&](int x, int y)
                { return camp.GetAffinity(adventurerIndex, x) > camp.GetAffinity(adventurerIndex, y); });

            for (int b : others) DrawRelationRow(camp, adventurerIndex, b, camp.GetAdventurer(b).name);
            DrawRelationsHint(camp);
        }

        // ─────────────────────────── 페이지: 건설 ───────────────────────────

        void DrawBuildPage(const Camp& camp, PanelAction& action)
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
                    if (ImGui::Button("짓기")) action.buildFacility = i;
                    ImGui::EndDisabled();
                }

                ImGui::Spacing();
                ImGui::PopID();
            }
        }

        // ─────────────────────────── 페이지: 기록 (인벤토리 · 도감 · 일지) ───────────────────────────

        // ── 아이템 칸: 그림 + 끌어서 옮기기 ──
        // 칸마다 InvisibleButton을 놓고 그 위에 직접 그린다. 끌기 = ImGui 드래그 앤 드롭 (짐 = 출발 칸 주소)
        // 놓으면 action에 "어디서 → 어디로"만 적는다. 실제 이동은 Game이 Camp::MoveItem으로
        constexpr float kSlotSize = 40.0f;
        constexpr float kSlotGap = 4.0f;
        constexpr int kGridColumns = 6;                      // 6 × 44 = 쪽지 폭에 맞는다
        constexpr const char* kItemPayload = "VC_ITEM_SLOT";

        ImU32 TierColor(int tier)
        {
            switch (tier)
            {
            case 2: return IM_COL32(86, 128, 76, 255);     // 고급: 초록
            case 3: return IM_COL32(70, 96, 150, 255);     // 희귀: 파랑
            case 4: return IM_COL32(176, 128, 40, 255);    // 전설: 금
            }
            return IM_COL32(128, 108, 84, 255);            // 일반: 갈색
        }

        // UTF-8 글의 첫 글자 ("철검" → "철")
        std::string FirstGlyph(const std::string& text)
        {
            if (text.empty()) return "?";
            const unsigned char lead = static_cast<unsigned char>(text[0]);
            const size_t len = (lead < 0x80) ? 1 : (lead >> 5) == 0x6 ? 2 : (lead >> 4) == 0xE ? 3 : 4;
            return text.substr(0, std::min(len, text.size()));
        }

        // 지금 끌고 있는 아이템의 출발 칸 (없으면 nullptr)
        const SlotRef* DraggedSlot()
        {
            const ImGuiPayload* payload = ImGui::GetDragDropPayload();
            return (payload && payload->IsDataType(kItemPayload)) ? static_cast<const SlotRef*>(payload->Data) : nullptr;
        }

        // 놓을 때의 공통 처리. Shift를 누르고 놓으면 1개만
        void DropInto(const Camp& camp, const SlotRef& to, PanelAction& action)
        {
            const SlotRef* from = DraggedSlot();
            if (!from || !camp.CanMoveItem(*from, to)) return;   // 못 놓는 칸은 받지 않는다 (아이템이 제자리로)
            if (ImGui::AcceptDragDropPayload(kItemPayload))
            {
                action.moveItem = true;
                action.moveFrom = *from;
                action.moveTo = to;
                action.moveCount = ImGui::GetIO().KeyShift ? 1 : 0;
            }
        }

        // 칸 하나. emptyLabel: 빈 칸에 흐리게 쓸 글 (장착 칸의 "무기" 등)
        void ItemSlot(const Camp& camp, const SlotRef& ref, PanelAction& action, const char* emptyLabel = nullptr)
        {
            const ItemStack stack = camp.GetSlot(ref);
            const bool locked = ref.area != SlotArea::Storage &&
                camp.GetAdventurer(ref.owner).state == AdventurerState::OnExpedition;

            ImGui::PushID(static_cast<int>(ref.area) * 100000 + (ref.owner + 1) * 100 + ref.index);
            ImGui::InvisibleButton("slot", ImVec2(kSlotSize, kSlotSize));
            const ImVec2 p0 = ImGui::GetItemRectMin();
            const ImVec2 p1 = ImGui::GetItemRectMax();
            ImDrawList* dl = ImGui::GetWindowDrawList();

            // 바탕 + 테두리 (끄는 중이면 놓을 수 있는 칸만 초록 테두리)
            dl->AddRectFilled(p0, p1, locked ? IM_COL32(190, 172, 140, 255) : IM_COL32(214, 194, 152, 255), 3.0f);
            ImU32 border = IM_COL32(140, 104, 64, 255);
            float thickness = 1.0f;
            if (const SlotRef* from = DraggedSlot(); from && !(*from == ref) && camp.CanMoveItem(*from, ref))
            {
                border = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem)
                    ? IM_COL32(40, 130, 40, 255) : IM_COL32(70, 140, 70, 200);
                thickness = 2.0f;
            }
            dl->AddRect(p0, p1, border, 3.0f, 0, thickness);

            if (!stack.IsEmpty())
            {
                const EquipmentDef& def = camp.GetData().equipment[stack.item];
                dl->AddRectFilled(ImVec2(p0.x + 4.0f, p0.y + 4.0f), ImVec2(p1.x - 4.0f, p1.y - 4.0f), TierColor(def.tier), 2.0f);
                // 가운데 첫 글자 (나중에 아이콘 그림으로 바꿀 자리)
                const std::string glyph = FirstGlyph(def.name);
                const ImVec2 gs = ImGui::CalcTextSize(glyph.c_str());
                dl->AddText(ImVec2((p0.x + p1.x - gs.x) * 0.5f, (p0.y + p1.y - gs.y) * 0.5f),
                    IM_COL32(250, 240, 220, 255), glyph.c_str());
                if (stack.count > 1)   // 개수: 오른쪽 아래
                {
                    const std::string n = std::to_string(stack.count);
                    const ImVec2 ns = ImGui::CalcTextSize(n.c_str());
                    dl->AddText(ImVec2(p1.x - ns.x - 3.0f, p1.y - ns.y - 1.0f), IM_COL32(255, 255, 255, 255), n.c_str());
                }

                // 마우스를 올리면 설명
                if (ImGui::IsItemHovered() && !DraggedSlot())
                {
                    ImGui::BeginTooltip();
                    ImGui::Text("[%s] %s", TierName(def.tier), def.name.c_str());
                    ImGui::TextDisabled("%s · %s%s", SlotName(def.slot), BonusText(def.bonus).c_str(),
                        stack.count > 1 ? (" · " + std::to_string(stack.count) + "개").c_str() : "");
                    ImGui::EndTooltip();
                }

                // 끌기 시작 (원정 중인 사람의 칸은 잠김)
                if (!locked && ImGui::BeginDragDropSource())
                {
                    ImGui::SetDragDropPayload(kItemPayload, &ref, sizeof(SlotRef));
                    ImGui::Text("%s%s", def.name.c_str(), stack.count > 1 ? (" ×" + std::to_string(stack.count)).c_str() : "");
                    ImGui::TextDisabled("Shift를 누르고 놓으면 1개만");
                    ImGui::EndDragDropSource();
                }
            }
            else if (emptyLabel)
            {
                const ImVec2 ls = ImGui::CalcTextSize(emptyLabel);
                const float scale = std::min(1.0f, (kSlotSize - 4.0f) / std::max(1.0f, ls.x));   // 넘치면 줄여서
                dl->AddText(nullptr, ImGui::GetFontSize() * scale,
                    ImVec2((p0.x + p1.x - ls.x * scale) * 0.5f, (p0.y + p1.y - ls.y * scale) * 0.5f),
                    IM_COL32(140, 118, 88, 255), emptyLabel);
            }

            if (ImGui::BeginDragDropTarget())
            {
                DropInto(camp, ref, action);
                ImGui::EndDragDropTarget();
            }
            ImGui::PopID();
        }

        // 칸 count개를 columns칸씩 줄지어. refAt(i) = i번째 칸 주소
        template <typename RefAt>
        void ItemGrid(const Camp& camp, int count, RefAt refAt, PanelAction& action)
        {
            for (int i = 0; i < count; ++i)
            {
                if (i % kGridColumns != 0) ImGui::SameLine(0.0f, kSlotGap);
                ItemSlot(camp, refAt(i), action);
            }
        }

        // 이름 위에 놓으면 그 사람 가방의 알맞은 칸으로 (같은 종류 덜 찬 칸 → 빈 칸)
        void DropOnAdventurer(const Camp& camp, int adventurer, PanelAction& action)
        {
            const SlotRef* from = DraggedSlot();
            if (!from) return;
            const ItemStack moving = camp.GetSlot(*from);
            int target = -1;
            for (int i = 0; i < kBagSlotCount; ++i)
            {
                const SlotRef ref = SlotRef::Bag(adventurer, i);
                if (!camp.CanMoveItem(*from, ref)) continue;
                const ItemStack there = camp.GetSlot(ref);
                if (there.item == moving.item) { target = i; break; }   // 합칠 수 있는 칸이 먼저
                if (there.IsEmpty() && target < 0) target = i;
            }
            if (target >= 0) DropInto(camp, SlotRef::Bag(adventurer, target), action);
        }

        // 한 모험가의 장착 칸 3 + 가방 6 (모험가 쪽지 · 큰 책이 같이 쓴다)
        // 특성 효과 한 줄: "힘 +1 · 피로 -30% · 친밀도 +1" (효과가 없으면 빈 문자열)
        std::string TraitEffectText(const TraitDef& def)
        {
            std::string text;
            auto add = [&](const std::string& part) { if (!text.empty()) text += " · "; text += part; };
            auto signedNumber = [](int v) { return (v > 0 ? "+" : "") + std::to_string(v); };
            for (int s = 0; s < kStatCount; ++s)
            {
                const int v = def.bonus.Get(static_cast<StatType>(s));
                if (v != 0) add(std::string(GetStatName(static_cast<StatType>(s))) + " " + signedNumber(v));
            }
            if (def.fatiguePercent != 0) add("원정 피로 " + signedNumber(def.fatiguePercent) + "%");
            if (def.affinityBonus != 0) add("친밀도 " + signedNumber(def.affinityBonus));
            return text;
        }

        // 특성 꼬리표: [용감한] [책벌레]. 마우스를 올리면 설명 + 효과
        void DrawTraitTags(const GameData& data, const Adventurer& adventurer)
        {
            const ImVec2 pad(5.0f, 1.0f);
            for (size_t i = 0; i < adventurer.traits.size(); ++i)
            {
                const TraitDef& def = data.traits[adventurer.traits[i]];
                if (i > 0) ImGui::SameLine(0.0f, 4.0f);

                const ImVec2 textSize = ImGui::CalcTextSize(def.name.c_str());
                const ImVec2 min = ImGui::GetCursorScreenPos();
                const ImVec2 max(min.x + textSize.x + pad.x * 2.0f, min.y + textSize.y + pad.y * 2.0f);
                ImGui::PushID(static_cast<int>(i));
                ImGui::Dummy(ImVec2(max.x - min.x, max.y - min.y));   // 자리 + 마우스 판정
                ImGui::PopID();

                ImDrawList* drawList = ImGui::GetWindowDrawList();
                drawList->AddRectFilled(min, max, IM_COL32(150, 110, 60, 45), 3.0f);
                drawList->AddRect(min, max, IM_COL32(120, 85, 45, 170), 3.0f);
                drawList->AddText(ImVec2(min.x + pad.x, min.y + pad.y), ImGui::GetColorU32(ImGuiCol_Text), def.name.c_str());

                if (ImGui::IsItemHovered())
                {
                    ImGui::BeginTooltip();
                    ImGui::TextUnformatted(def.name.c_str());
                    if (!def.description.empty()) ImGui::TextDisabled("%s", def.description.c_str());
                    const std::string effect = TraitEffectText(def);
                    if (!effect.empty()) ImGui::TextUnformatted(effect.c_str());
                    ImGui::EndTooltip();
                }
            }
        }

        // 모집: 인원 · 다음 후보까지 남은 시간 · [새 후보 찾기], 그 아래 후보 카드 (이름 · 직업 · 능력치 · 특성 · [고용])
        // 용병 계약 버튼: [계약 (금화 N)] 또는 [정식 영입 (금화 M)] + 안내 한 줄. 쪽지와 모집 쪽이 같이 쓴다
        void DrawMercenaryControls(const Camp& camp, int adventurerIndex, PanelAction& action)
        {
            const Adventurer& a = camp.GetAdventurer(adventurerIndex);
            if (!a.mercenary) return;
            ImGui::PushID(adventurerIndex);
            if (a.state == AdventurerState::OnExpedition)
            {
                ImGui::TextDisabled("계약대로 원정에 함께 가 있어요.");
            }
            else
            {
                if (!a.contracted)
                {
                    const std::string label = "원정 1회 계약 (금화 " + std::to_string(camp.GetMercenaryFee()) + ")";
                    ImGui::BeginDisabled(!camp.CanContract(adventurerIndex));
                    if (ImGui::SmallButton(label.c_str())) action.contractMercenary = adventurerIndex;
                    ImGui::EndDisabled();
                }
                else
                {
                    ImGui::TextColored(kGreen, "계약됨 · 원정 파티에 넣을 수 있어요");
                }
                if (camp.IsBonded(adventurerIndex))   // 함께 다녀와 정이 들었다
                {
                    const std::string label = "정식 영입 (금화 " + std::to_string(camp.GetHireCost()) + ")";
                    if (!a.contracted) ImGui::SameLine();
                    ImGui::BeginDisabled(!camp.CanEnlist(adventurerIndex));
                    if (ImGui::SmallButton(label.c_str())) action.enlistMercenary = adventurerIndex;
                    ImGui::EndDisabled();
                    if (!camp.HasRoom()) ImGui::TextDisabled("(캠프에 자리가 없어요)");
                }
                else
                {
                    ImGui::TextDisabled("함께 원정을 다녀와 가까워지면 정식 영입할 수 있어요.");
                }
            }
            ImGui::PopID();
        }

        void DrawRecruitPage(const Camp& camp, TimeSec now, PanelAction& action)
        {
            const GameData& data = camp.GetData();
            const int count = camp.GetMemberCount();
            const int capacity = camp.GetAdventurerCapacity();
            const bool full = count >= capacity;

            // ── 원정에서 따라온 사람 (무료) ──
            const std::vector<Wanderer>& wanderers = camp.GetWanderers();
            if (!wanderers.empty())
            {
                ImGui::TextColored(kGreen, "따라온 사람");
                for (int i = 0; i < static_cast<int>(wanderers.size()); ++i)
                {
                    const Wanderer& w = wanderers[i];
                    const JobDef* job = data.FindJob(w.person.job);
                    ImGui::PushID(5000 + i);
                    ImGui::TextColored(kGold, "%s", w.person.name.c_str());
                    ImGui::SameLine();
                    ImGui::TextDisabled("%s · %s에서 만남", job ? job->name.c_str() : "?", w.metAt.c_str());
                    SameLineRight(SmallButtonWidth("맞이하기"));
                    ImGui::BeginDisabled(!camp.CanAcceptWanderer(i));
                    if (ImGui::SmallButton("맞이하기")) action.acceptWanderer = i;
                    ImGui::EndDisabled();
                    ImGui::TextDisabled("%s · %s 뒤 떠남", StatsText(w.person.stats).c_str(), FormatDuration(w.leaveAt - now).c_str());
                    DrawTraitTags(data, w.person);
                    ImGui::PopID();
                    ImGui::Spacing();
                }
                ImGui::Separator();
            }

            // ── 캠프에 와 있는 용병 ──
            bool anyMercenary = false;
            for (int i = 0; i < camp.GetAdventurerCount(); ++i)
            {
                const Adventurer& a = camp.GetAdventurer(i);
                if (!a.mercenary) continue;
                if (!anyMercenary) ImGui::TextColored(kGold, "용병");
                anyMercenary = true;
                const JobDef* job = data.FindJob(a.job);
                ImGui::Text("%s", a.name.c_str());
                ImGui::SameLine();
                ImGui::TextDisabled("%s · %s", job ? job->name.c_str() : "?", ShortStatus(camp, i, now).c_str());
                ImGui::TextDisabled("%s", StatsText(a.stats).c_str());
                DrawTraitTags(data, a);
                DrawMercenaryControls(camp, i, action);
                ImGui::Spacing();
            }
            if (anyMercenary) ImGui::Separator();

            // ── 찾아온 후보 (금화로 고용) ──
            ImGui::Text("동료 %d / %d명", count, capacity);
            ImGui::SameLine();
            ImGui::TextDisabled("· 새 얼굴까지 %s", FormatDuration(camp.GetCandidatesRefreshAt() - now).c_str());
            const std::string rerollLabel = "다시 찾기 (금화 " + std::to_string(data.recruit.rerollGold) + ")";
            SameLineRight(SmallButtonWidth(rerollLabel.c_str()));
            ImGui::BeginDisabled(!camp.CanRerollCandidates());
            if (ImGui::SmallButton(rerollLabel.c_str())) action.rerollCandidates = true;
            ImGui::EndDisabled();

            if (full)
            {
                TextDisabledWrapped("캠프에 더 머물 자리가 없어요. 캠프를 키우면 자리가 늘어나요.");
            }
            ImGui::Separator();

            const std::vector<Adventurer>& candidates = camp.GetCandidates();
            if (candidates.empty()) TextDisabledWrapped("지금은 찾아온 사람이 없어요.");

            const std::string hireLabel = "고용 (금화 " + std::to_string(camp.GetHireCost()) + ")";
            for (int i = 0; i < static_cast<int>(candidates.size()); ++i)
            {
                const Adventurer& candidate = candidates[i];
                const JobDef* job = data.FindJob(candidate.job);
                ImGui::PushID(i);

                ImGui::TextColored(kGold, "%s", candidate.name.c_str());
                ImGui::SameLine();
                ImGui::TextDisabled("%s", job ? job->name.c_str() : "?");
                if (job && !job->description.empty() && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", job->description.c_str());
                SameLineRight(SmallButtonWidth(hireLabel.c_str()));
                ImGui::BeginDisabled(!camp.CanHire(i));
                if (ImGui::SmallButton(hireLabel.c_str())) action.hireCandidate = i;
                ImGui::EndDisabled();

                ImGui::TextDisabled("%s", StatsText(candidate.stats).c_str());   // 특성을 더하기 전 능력치
                DrawTraitTags(data, candidate);

                ImGui::PopID();
                ImGui::Spacing();
            }
        }

        void DrawAdventurerItems(const Camp& camp, int adventurerIndex, PanelAction& action)
        {
            const Adventurer& adventurer = camp.GetAdventurer(adventurerIndex);
            if (adventurer.mercenary)
            {
                ImGui::TextDisabled("%s", StatsText(camp.GetEffectiveStats(adventurerIndex)).c_str());
                TextDisabledWrapped("용병은 자기 짐만 들고 다녀요. (정식 동료가 되면 가방 · 장비를 쓸 수 있어요)");
                return;
            }
            if (adventurer.state == AdventurerState::OnExpedition)
            {
                TextDisabledWrapped("원정 중이라 가방과 장비가 잠겨 있어요.");
            }
            ImGui::TextDisabled("%s", StatsText(camp.GetEffectiveStats(adventurerIndex)).c_str());

            ImGui::TextUnformatted("장착");
            for (int s = 0; s < kEquipSlotCount; ++s)
            {
                if (s > 0) ImGui::SameLine(0.0f, kSlotGap);
                ItemSlot(camp, SlotRef::Equip(adventurerIndex, s), action, SlotName(static_cast<EquipSlot>(s)));
            }
            ImGui::TextUnformatted("가방");
            ItemGrid(camp, kBagSlotCount, [&](int i) { return SlotRef::Bag(adventurerIndex, i); }, action);
        }

        // withAdventurers: 큰 책 = 창고 + 모험가 고르기 + 가방, 창고 쪽지 = 창고만 (가방은 모험가 쪽지에서)
        void DrawInventoryPage(const Camp& camp, CampPanelState& state, PanelAction& action, bool withAdventurers)
        {
            // 자원: 한 줄 (좁은 쪽지에서는 줄바꿈)
            const ResourceBag& inventory = camp.GetInventory();
            std::string resources;
            for (int i = 0; i < kResourceCount; ++i)
            {
                const Resource resource = static_cast<Resource>(i);
                if (!resources.empty()) resources += " · ";
                resources += std::string(GetResourceName(resource)) + " " + std::to_string(inventory[resource]);
            }
            TextDisabledWrapped("%s", resources.c_str());
            ImGui::Separator();

            // ── 캠프 창고 ──
            const std::vector<ItemStack>& storage = camp.GetStorage();
            const int used = static_cast<int>(std::count_if(storage.begin(), storage.end(),
                [](const ItemStack& s) { return !s.IsEmpty(); }));
            ImGui::TextColored(kGold, "캠프 창고");
            ImGui::SameLine();
            ImGui::TextDisabled("%d / %d칸", used, static_cast<int>(storage.size()));
            ItemGrid(camp, static_cast<int>(storage.size()), [](int i) { return SlotRef::Storage(i); }, action);

            if (!withAdventurers)
            {
                ImGui::Spacing();
                TextDisabledWrapped("모험가를 누르면 그 사람의 가방 쪽지가 열려요. 쪽지끼리 끌어서 옮기고, Shift를 누르고 놓으면 1개만.");
                return;
            }
            ImGui::Separator();

            // ── 모험가: 이름을 눌러 고르고, 이름 위에 놓으면 그 사람 가방으로 ──
            ClampSelectedAdventurer(camp, state);
            for (int a = 0; a < camp.GetAdventurerCount(); ++a)
            {
                if (a > 0) ImGui::SameLine();
                ImGui::PushID(a);
                const bool selected = state.selectedAdventurer == a;
                if (selected) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
                if (ImGui::SmallButton(camp.GetAdventurer(a).name.c_str())) state.selectedAdventurer = a;
                if (selected) ImGui::PopStyleColor();
                if (ImGui::BeginDragDropTarget())
                {
                    DropOnAdventurer(camp, a, action);
                    ImGui::EndDragDropTarget();
                }
                ImGui::PopID();
            }

            DrawAdventurerItems(camp, state.selectedAdventurer, action);

            ImGui::Spacing();
            TextDisabledWrapped("끌어서 옮겨요. 이름 위에 놓으면 그 사람 가방으로, Shift를 누르고 놓으면 1개만.");
        }

        // lastSize: 이 화면이 마지막으로 본 줄 수 (쪽지 · 일지 창이 따로 가진다 → 서로 스크롤을 빼앗지 않게)
        void DrawJournalPage(const Camp& camp, std::size_t& lastSize)
        {
            const std::vector<std::string>& journal = camp.GetJournal();

            // (0, 0) = 남은 공간을 꽉 채우는 스크롤 영역
            ImGui::BeginChild("journal", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
            bool first = true;
            for (const std::string& line : journal)
            {
                // 들여 쓴 줄(사건 · 전리품 · 대사)은 옅게 → 한 줄짜리 소식이 눈에 들어오게
                const bool detail = !line.empty() && line.front() == ' ';

                // 소식(들여 쓰지 않은 줄)마다 위에 옅은 가로선 → 원정 보고 · 대화 한 묶음씩 끊어 보인다
                if (!detail && !first)
                {
                    ImGui::Dummy(ImVec2(0.0f, 2.0f));
                    const ImVec2 p = ImGui::GetCursorScreenPos();
                    const float w = ImGui::GetContentRegionAvail().x;
                    ImGui::GetWindowDrawList()->AddLine(ImVec2(p.x, p.y), ImVec2(p.x + w, p.y),
                        IM_COL32(140, 104, 60, 110), 1.0f);
                    ImGui::Dummy(ImVec2(0.0f, 3.0f));
                }
                first = false;
                if (detail) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                ImGui::TextWrapped("%s", line.c_str());   // 긴 줄은 창 폭에서 줄바꿈
                if (detail) ImGui::PopStyleColor();
            }
            // 새 줄이 생겼으면 맨 아래로 스크롤 (처음 열 때도)
            if (journal.size() != lastSize)
            {
                ImGui::SetScrollHereY(1.0f);
                lastSize = journal.size();
            }
            ImGui::EndChild();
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
        void DrawCodexPage(const Camp& camp)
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

        // ─────────────────────────── 페이지: 설정 ───────────────────────────
        // 바꾸면 바로 적용되고 settings.json에 저장된다 (Game이 바뀐 것을 보고 저장)

        void DrawDisplayPage(DisplaySettings& display, float currentHour)
        {
            ImGui::SeparatorText("창");
            // 게임 크기: [-] 1.5x [+] (kGameScales 안에서 한 칸씩. 끝에 닿으면 그쪽 버튼은 흐리게)
            {
                constexpr int kCount = static_cast<int>(std::size(kGameScales));
                int index = 0;
                for (int i = 0; i < kCount; ++i)
                    if (kGameScales[i] == display.gameScale) index = i;

                ImGui::TextUnformatted("게임 크기");
                ImGui::SameLine();
                ImGui::BeginDisabled(index == 0);
                if (ImGui::Button(" - ")) display.gameScale = kGameScales[index - 1];
                ImGui::EndDisabled();
                ImGui::SameLine();
                ImGui::Text("%gx", kGameScales[index]);
                ImGui::SameLine();
                ImGui::BeginDisabled(index == kCount - 1);
                if (ImGui::Button(" + ")) display.gameScale = kGameScales[index + 1];
                ImGui::EndDisabled();
            }
            ImGui::Checkbox("항상 위", &display.alwaysOnTop);
            ImGui::Checkbox("빈 곳 클릭은 바탕화면으로", &display.clickThrough);
            int opacityPercent = static_cast<int>(display.opacity * 100.0f + 0.5f);
            if (ImGui::SliderInt("불투명도", &opacityPercent, static_cast<int>(kMinOpacity * 100.0f), 100, "%d%%"))
            {
                display.opacity = static_cast<float>(opacityPercent) / 100.0f;
            }
            ImGui::Checkbox("전체화면 앱 중엔 숨기기", &display.autoHideFullscreen);

            ImGui::SeparatorText("소리");
            ImGui::Checkbox("음소거", &display.muted);
            ImGui::BeginDisabled(display.muted);
            const auto volumeSlider = [](const char* label, float& value)   // 0~1 값을 0~100%로 보여 준다
            {
                int percent = static_cast<int>(value * 100.0f + 0.5f);
                if (ImGui::SliderInt(label, &percent, 0, 100, "%d%%")) value = static_cast<float>(percent) / 100.0f;
            };
            volumeSlider("전체 볼륨", display.masterVolume);
            volumeSlider("음악", display.musicVolume);
            volumeSlider("효과음", display.sfxVolume);
            volumeSlider("주변 소리", display.ambientVolume);
            ImGui::EndDisabled();

            ImGui::SeparatorText("배경");
            ImGui::Checkbox("조명", &display.lighting);
            ImGui::Checkbox("하늘", &display.sky);
            ImGui::Checkbox("원경", &display.farView);
            ImGui::Checkbox("머리 공간 (해 · 달 · 새)", &display.headroom);

            ImGui::SeparatorText("시간");
            const int hour = static_cast<int>(currentHour);
            const int minute = static_cast<int>((currentHour - hour) * 60.0f);
            ImGui::Text("지금 보이는 시각: %02d:%02d", hour, minute);
            ImGui::Checkbox("실제 시각 사용", &display.useRealTime);
            ImGui::BeginDisabled(display.useRealTime);
            ImGui::SliderFloat("미리보기 시각", &display.previewHour, 0.0f, 24.0f, "%.1f시");
            ImGui::EndDisabled();
        }

        // ─────────────────────────── 엔딩 · 전설 ───────────────────────────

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
        void DrawLegendPage(const Camp& camp, CampPanelState& state, PanelAction& action)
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

        // ─────────────────────────── 양피지 · 책갈피 ───────────────────────────

        constexpr float kCoverBand = 8.0f;      // 위쪽 가죽 표지 띠 두께
        constexpr float kRibbonW = 54.0f;
        constexpr float kRibbonShort = 32.0f;   // 안 고른 책갈피 길이 (V자 포함)
        constexpr float kRibbonLong = 44.0f;    // 고른 책갈피
        constexpr float kRibbonNotch = 7.0f;    // V자 홈 깊이
        constexpr float kRibbonGap = 6.0f;
        constexpr ImU32 kPaperColor = IM_COL32(233, 217, 180, 255);
        constexpr ImU32 kLeatherColor = IM_COL32(107, 74, 43, 255);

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
            { PanelTab::Legend,     "전설", IM_COL32(176, 138,  46, 255) },   // 설정은 톱니바퀴 버튼 → 따로 창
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
            dl->AddRectFilled(p0, ImVec2(p1.x, p0.y + kCoverBand), kLeatherColor);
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

            ImGui::SetCursorScreenPos(ImVec2(winPos.x + winW - style.WindowPadding.x - SmallButtonWidth("접기"), top + 6.0f));
            const bool close = ImGui::SmallButton("접기");

            ImGui::SetCursorScreenPos(ImVec2(winPos.x + style.WindowPadding.x, top + kRibbonLong + 6.0f));
            return close;
        }

        // 쪽 고르기:  소지품 · 관계   (고른 쪽 = 진한 잉크 + 밑줄). 책의 묶인 책갈피와 쪽지가 함께 쓴다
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

        // ─────────────────────────── 건물 쪽지 ───────────────────────────

        constexpr float kNoteWidth = 320.0f;    // 큰 책보다 작게
        constexpr float kNoteHeight = 330.0f;
        constexpr float kNoteGap = 10.0f;       // 쪽지 아래 ~ 머리 공간 윗변 (꼬리가 이만큼 내려온다)
        constexpr float kNoteMargin = 4.0f;     // 화면 가장자리 여백

        // 시설 데이터의 page → 그릴 내용 (좁은 화면용)
        // ─────────────────────────── 페이지: 원정 (큰 책) ───────────────────────────
        // 왼쪽 = 인원 목록 (얼굴 · 이름 · 상태), 오른쪽 = 원정지 + 파티 칸 4개 + 출발.
        // 목록에서 끌어 칸에 놓는다 (두 번 누르면 빈 칸에). 칸끼리 끌면 자리 바꾸기 (1번 칸 = 리더),
        // 칸에서 목록으로 끌어내거나 오른쪽 클릭하면 뺀다. 칸에 마우스를 올리면 목록에 그 사람과의 관계가 뜬다

        constexpr const char* kPartyPayload = "VC_PARTY";
        struct PartyDrag
        {
            int adventurer = -1;
            int fromSlot = -1;   // -1 = 목록에서
        };

        const PartyDrag* DraggedPartyMember()
        {
            const ImGuiPayload* payload = ImGui::GetDragDropPayload();
            return (payload && payload->IsDataType(kPartyPayload)) ? static_cast<const PartyDrag*>(payload->Data) : nullptr;
        }

        // 파티에 넣을 수 있나: 쉬는 중이고, 계약 전 용병이 아니면
        bool CanJoinParty(const Camp& camp, int index)
        {
            const Adventurer& a = camp.GetAdventurer(index);
            return a.state == AdventurerState::Resting && !(a.mercenary && !a.contracted);
        }

        int PartySlotOf(const CampPanelState& state, int index)
        {
            const auto it = std::find(state.party.begin(), state.party.end(), index);
            return it == state.party.end() ? -1 : static_cast<int>(it - state.party.begin());
        }

        // who를 slot번 칸에 놓는다. 이미 파티에 있으면 자리 바꾸기, 칸에 다른 사람이 있으면 그 사람은 목록으로
        void PlaceInParty(CampPanelState& state, int who, int slot)
        {
            const int from = PartySlotOf(state, who);
            const int size = static_cast<int>(state.party.size());
            if (from >= 0)
            {
                if (slot < size) std::swap(state.party[from], state.party[slot]);
                else { state.party.erase(state.party.begin() + from); state.party.push_back(who); }   // 빈 칸으로 = 맨 뒤
                return;
            }
            if (slot < size) state.party[slot] = who;
            else if (size < kMaxPartySize) state.party.push_back(who);
        }

        // 얼굴 그림 (없으면 이름 첫 글자 칸). dim = 흐리게 (지금 데려갈 수 없는 사람)
        void DrawFace(ImDrawList* dl, const Portrait* portrait, ImVec2 p0, float size, bool dim, const std::string& name)
        {
            const ImVec2 p1(p0.x + size, p0.y + size);
            dl->AddRectFilled(p0, p1, IM_COL32(205, 184, 142, 255), 3.0f);
            if (portrait && portrait->texture)
            {
                float tw = 1.0f;
                float th = 1.0f;
                SDL_GetTextureSize(portrait->texture, &tw, &th);
                const SDL_FRect& s = portrait->src;
                const ImU32 col = IM_COL32(portrait->tint.r, portrait->tint.g, portrait->tint.b, dim ? 120 : 255);
                // ImGui 백엔드는 그리는 텍스처의 확대 방식을 바꿔 놓는다 (기본 = 부드럽게).
                // 이 텍스처는 장면의 모험가 그림과 같은 것이라, 도트 그대로(가장 가까운 픽셀)로 그리고 다시 되돌린다
                const ImGuiPlatformIO& io = ImGui::GetPlatformIO();
                if (io.DrawCallback_SetSamplerNearest) dl->AddCallback(io.DrawCallback_SetSamplerNearest, nullptr);
                dl->AddImage(static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(portrait->texture)), p0, p1,
                    ImVec2(s.x / tw, s.y / th), ImVec2((s.x + s.w) / tw, (s.y + s.h) / th), col);
                if (io.DrawCallback_SetSamplerLinear) dl->AddCallback(io.DrawCallback_SetSamplerLinear, nullptr);
            }
            else
            {
                const std::string glyph = FirstGlyph(name);
                const ImVec2 gs = ImGui::CalcTextSize(glyph.c_str());
                dl->AddText(ImVec2((p0.x + p1.x - gs.x) * 0.5f, (p0.y + p1.y - gs.y) * 0.5f),
                    IM_COL32(90, 64, 40, dim ? 120 : 255), glyph.c_str());
            }
            dl->AddRect(p0, p1, IM_COL32(140, 104, 64, 255), 3.0f);
        }

        // 한 줄 글. 폭(width)에 다 들어가면 그대로, 넘치면 전광판처럼 왼쪽으로 흐른다
        // (처음에 잠깐 멈춰 있다가 흐르고, 끝나면 간격을 두고 같은 글이 뒤따라 들어온다)
        void MarqueeText(ImDrawList* dl, ImVec2 pos, float width, ImU32 color, const std::string& text)
        {
            const float textW = ImGui::CalcTextSize(text.c_str()).x;
            if (textW <= width || width <= 0.0f)
            {
                dl->AddText(pos, color, text.c_str());
                return;
            }

            constexpr float kSpeed = 25.0f;   // px / 초
            constexpr float kPause = 1.5f;    // 처음 자리에서 멈춰 있는 시간 (초)
            const float gap = ImGui::GetFontSize() * 2.0f;          // 글 끝과 다음 글 머리 사이
            const float loop = textW + gap;                         // 한 바퀴에 움직이는 거리
            const float cycle = kPause + loop / kSpeed;
            const float t = static_cast<float>(std::fmod(ImGui::GetTime(), static_cast<double>(cycle)));
            const float offset = std::floor(std::max(0.0f, t - kPause) * kSpeed);   // 도트 글씨가 번지지 않게 정수 px

            dl->PushClipRect(pos, ImVec2(pos.x + width, pos.y + ImGui::GetTextLineHeight()), true);
            dl->AddText(ImVec2(pos.x - offset, pos.y), color, text.c_str());
            dl->AddText(ImVec2(pos.x - offset + loop, pos.y), color, text.c_str());
            dl->PopClipRect();
        }

        // 끄는 동안 마우스를 따라다니는 그림: 얼굴 + 이름
        void DrawDragPreview(const Camp& camp, const std::vector<Portrait>& portraits, int who)
        {
            const float face = 32.0f;
            const ImVec2 p0 = ImGui::GetCursorScreenPos();
            DrawFace(ImGui::GetWindowDrawList(), who < static_cast<int>(portraits.size()) ? &portraits[who] : nullptr,
                p0, face, false, camp.GetAdventurer(who).name);
            ImGui::Dummy(ImVec2(face, face));
            ImGui::SameLine();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(camp.GetAdventurer(who).name.c_str());
        }

        // 마우스를 올린 사람의 자세한 정보 (능력치 · 피로 · 전리품)
        void AdventurerTooltip(const Camp& camp, int i, TimeSec now)
        {
            const Adventurer& a = camp.GetAdventurer(i);
            ImGui::BeginTooltip();
            ImGui::Text("%s — %s", a.name.c_str(), ShortStatus(camp, i, now).c_str());
            ImGui::TextDisabled("%s", StatsText(camp.GetEffectiveStats(i)).c_str());
            const int penalty = camp.GetFatiguePenalty(i);
            if (penalty > 0) ImGui::TextDisabled("피로 %d · 출발 시 능력치 -%d", static_cast<int>(a.fatigue), penalty);
            else ImGui::TextDisabled("피로 %d", static_cast<int>(a.fatigue));
            if (a.state == AdventurerState::Returned)
                ImGui::TextDisabled("전리품 주머니: %s (캠프에서 눌러 정리)", a.pendingLoot.Describe().c_str());
            ImGui::EndTooltip();
        }

        void DrawRoster(const Camp& camp, CampPanelState& state, TimeSec now, const std::vector<Portrait>& portraits)
        {
            const float face = 32.0f;
            const float lineH = ImGui::GetTextLineHeight();
            const float rowH = std::max(face, lineH * 2.0f) + 4.0f;
            const int hover = state.hoverPartyMember;
            if (hover >= 0) ImGui::TextColored(kGreen, "%s와(과)의 관계", camp.GetAdventurer(hover).name.c_str());
            else ImGui::TextDisabled("인원 · 끌어서 파티에");
            ImGui::Separator();

            for (int i = 0; i < camp.GetAdventurerCount(); ++i)
            {
                const Adventurer& a = camp.GetAdventurer(i);
                const JobDef* job = camp.GetData().FindJob(a.job);
                const bool available = CanJoinParty(camp, i);
                const int slot = PartySlotOf(state, i);

                ImGui::PushID(i);
                const ImVec2 rowPos = ImGui::GetCursorScreenPos();
                const float rowW = ImGui::GetContentRegionAvail().x;
                if (ImGui::Selectable("##row", hover == i, ImGuiSelectableFlags_AllowDoubleClick, ImVec2(rowW, rowH)))
                {
                    state.selectedAdventurer = i;
                    if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && available && slot < 0)
                    {
                        PlaceInParty(state, i, static_cast<int>(state.party.size()));   // 빈 칸에
                    }
                }
                if (ImGui::IsItemHovered() && !DraggedPartyMember()) AdventurerTooltip(camp, i, now);
                if (available && ImGui::BeginDragDropSource())
                {
                    const PartyDrag drag{ i, slot };
                    ImGui::SetDragDropPayload(kPartyPayload, &drag, sizeof(drag));
                    DrawDragPreview(camp, portraits, i);
                    ImGui::EndDragDropSource();
                }

                // 줄 내용: 얼굴 | 이름 (직업) / 상태 | 오른쪽: 관계 또는 파티 번호
                ImDrawList* dl = ImGui::GetWindowDrawList();
                const bool dim = !available || slot >= 0;
                DrawFace(dl, i < static_cast<int>(portraits.size()) ? &portraits[i] : nullptr,
                    ImVec2(rowPos.x + 2.0f, rowPos.y + (rowH - face) * 0.5f), face, dim, a.name);
                const float textX = rowPos.x + face + 10.0f;
                const float textY = rowPos.y + (rowH - lineH * 2.0f) * 0.5f;
                const ImU32 ink = ImGui::GetColorU32(dim ? ImGuiCol_TextDisabled : ImGuiCol_Text);
                const std::string title = a.name + " (" + (job ? job->name : std::string("?")) + ")";
                dl->AddText(ImVec2(textX, textY), ink, title.c_str());
                dl->AddText(ImVec2(textX, textY + lineH), ImGui::GetColorU32(ImGuiCol_TextDisabled),
                    ShortStatus(camp, i, now).c_str());

                std::string tag;
                ImU32 tagColor = ImGui::GetColorU32(ImGuiCol_TextDisabled);
                if (hover >= 0 && hover != i)
                {
                    const RelationLevelDef& level = camp.GetData().relationLevels[camp.GetRelationLevel(hover, i)];
                    tag = level.partyBonus > 0 ? level.name + " · +" + std::to_string(level.partyBonus) : level.name;
                    if (level.partyBonus > 0) tagColor = ImGui::GetColorU32(kGreen);
                }
                else if (slot >= 0)
                {
                    tag = slot == 0 ? "파티 · 리더" : "파티 " + std::to_string(slot + 1) + "번";
                    tagColor = ImGui::GetColorU32(kGold);
                }
                if (!tag.empty())
                {
                    const ImVec2 ts = ImGui::CalcTextSize(tag.c_str());
                    dl->AddText(ImVec2(rowPos.x + rowW - ts.x - 6.0f, rowPos.y + (rowH - ts.y) * 0.5f), tagColor, tag.c_str());
                }
                ImGui::PopID();
            }
        }

        // 파티 칸 4개 (세로로). 이번 프레임에 마우스가 올라간 칸의 사람을 돌려준다 (없으면 -1)
        int DrawPartySlots(const Camp& camp, CampPanelState& state, const std::vector<Portrait>& portraits)
        {
            const float face = 32.0f;
            const float rowH = face + 4.0f;
            const PartyDrag* dragging = DraggedPartyMember();
            int hovered = -1;
            int removeSlot = -1;

            for (int k = 0; k < kMaxPartySize; ++k)
            {
                const int who = k < static_cast<int>(state.party.size()) ? state.party[k] : -1;
                ImGui::PushID(k);
                ImGui::InvisibleButton("slot", ImVec2(ImGui::GetContentRegionAvail().x, rowH));
                const ImVec2 p0 = ImGui::GetItemRectMin();
                const ImVec2 p1 = ImGui::GetItemRectMax();
                const bool itemHovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
                ImDrawList* dl = ImGui::GetWindowDrawList();

                // 바탕 + 테두리 (끄는 중이면 놓을 칸을 초록으로)
                dl->AddRectFilled(p0, p1, who >= 0 ? IM_COL32(222, 204, 164, 255) : IM_COL32(208, 190, 150, 160), 4.0f);
                ImU32 border = IM_COL32(140, 104, 64, who >= 0 ? 255 : 150);
                float thickness = 1.0f;
                if (dragging)
                {
                    border = itemHovered ? IM_COL32(40, 130, 40, 255) : IM_COL32(70, 140, 70, 170);
                    thickness = 2.0f;
                }
                dl->AddRect(p0, p1, border, 4.0f, 0, thickness);

                dl->PushClipRect(p0, ImVec2(p1.x - 4.0f, p1.y), true);   // 긴 능력치 줄이 칸 밖으로 넘치지 않게
                const float lineH = ImGui::GetTextLineHeight();
                const std::string number = k == 0 ? "리더" : std::to_string(k + 1);
                const ImVec2 ns = ImGui::CalcTextSize(number.c_str());
                const float numberW = std::max(ns.x, ImGui::CalcTextSize("리더").x);
                dl->AddText(ImVec2(p0.x + 8.0f + (numberW - ns.x) * 0.5f, p0.y + (rowH - lineH) * 0.5f),
                    k == 0 ? ImGui::GetColorU32(kGold) : ImGui::GetColorU32(ImGuiCol_TextDisabled), number.c_str());
                const float faceX = p0.x + 16.0f + numberW;

                if (who >= 0)
                {
                    const Adventurer& a = camp.GetAdventurer(who);
                    const JobDef* job = camp.GetData().FindJob(a.job);
                    DrawFace(dl, who < static_cast<int>(portraits.size()) ? &portraits[who] : nullptr,
                        ImVec2(faceX, p0.y + (rowH - face) * 0.5f), face, false, a.name);
                    const std::string title = a.name + " (" + (job ? job->name : std::string("?")) + ")";
                    const float textX = faceX + face + 8.0f;
                    const float textY = p0.y + (rowH - lineH * 2.0f) * 0.5f;
                    const float textW = p1.x - 8.0f - textX;   // 칸 오른쪽 끝까지
                    MarqueeText(dl, ImVec2(textX, textY), textW, ImGui::GetColorU32(ImGuiCol_Text), title);
                    MarqueeText(dl, ImVec2(textX, textY + lineH), textW, ImGui::GetColorU32(ImGuiCol_TextDisabled),
                        StatsText(camp.GetEffectiveStats(who)));

                    if (itemHovered && !dragging) hovered = who;
                    if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) removeSlot = k;   // 오른쪽 클릭 = 빼기
                    if (ImGui::BeginDragDropSource())
                    {
                        const PartyDrag drag{ who, k };
                        ImGui::SetDragDropPayload(kPartyPayload, &drag, sizeof(drag));
                        DrawDragPreview(camp, portraits, who);
                        ImGui::EndDragDropSource();
                    }
                }
                else
                {
                    const char* hint = "비어 있음";
                    dl->AddText(ImVec2(faceX, p0.y + (rowH - lineH) * 0.5f), IM_COL32(140, 118, 88, 255), hint);
                }
                dl->PopClipRect();

                if (ImGui::BeginDragDropTarget())
                {
                    if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kPartyPayload))
                    {
                        const PartyDrag drag = *static_cast<const PartyDrag*>(payload->Data);
                        if (drag.fromSlot != k) PlaceInParty(state, drag.adventurer, k);
                    }
                    ImGui::EndDragDropTarget();
                }
                ImGui::PopID();
            }

            if (removeSlot >= 0 && removeSlot < static_cast<int>(state.party.size()))
            {
                state.party.erase(state.party.begin() + removeSlot);
            }
            return hovered;
        }

        void DrawExpeditionBookPage(const Camp& camp, CampPanelState& state, TimeSec now, PanelAction& action,
            const std::vector<Portrait>& portraits)
        {
            SanitizeExpeditionState(camp, state);
            if (camp.IsBossDefeated())
            {
                ImGui::TextColored(kGold, "★ 용을 쓰러뜨렸다! 캠프에 전설이 시작되었다.");
                ImGui::Separator();
            }

            const float spacing = ImGui::GetStyle().ItemSpacing.x;
            const float rosterW = std::floor((ImGui::GetContentRegionAvail().x - spacing) * 0.5f);

            // ── 왼쪽: 인원 목록. 파티 칸에서 여기로 끌어내면 뺀다 ──
            ImGui::BeginChild("roster", ImVec2(rosterW, 0.0f), ImGuiChildFlags_Borders);
            DrawRoster(camp, state, now, portraits);
            ImGui::EndChild();
            if (const PartyDrag* drag = DraggedPartyMember(); drag && drag->fromSlot >= 0 && ImGui::BeginDragDropTarget())
            {
                if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kPartyPayload))
                {
                    const PartyDrag dropped = *static_cast<const PartyDrag*>(payload->Data);
                    std::erase(state.party, dropped.adventurer);
                }
                ImGui::EndDragDropTarget();
            }

            // ── 오른쪽: 원정지 · 파티 칸 · 출발 ──
            ImGui::SameLine();
            ImGui::BeginChild("party", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
            const bool slotsFull = static_cast<int>(camp.GetExpeditions().size()) >= camp.GetMaxExpeditions();
            // 원정지: [콤보] 원정 n/m + 정보 한 줄 (자리가 좁아 완주 횟수는 마우스를 올리면)
            const std::string count = "원정 " + std::to_string(camp.GetExpeditions().size()) + " / " +
                std::to_string(camp.GetMaxExpeditions());
            const Region& region = camp.GetRegion(state.selectedRegion);
            ImGui::BeginDisabled(slotsFull);
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(count.c_str()).x - spacing);
            if (ImGui::BeginCombo("##region", region.name.c_str()))
            {
                for (int i = 0; i < camp.GetRegionCount(); ++i)
                {
                    ImGui::PushID(1000 + i);
                    if (!camp.IsRegionUnlocked(i))
                    {
                        ImGui::BeginDisabled();
                        ImGui::Selectable(("[잠김] " + camp.GetRegion(i).name).c_str(), false);
                        ImGui::EndDisabled();
                        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                            ImGui::SetTooltip("%s", RegionLockText(camp, i).c_str());
                    }
                    else if (ImGui::Selectable(camp.GetRegion(i).name.c_str(), state.selectedRegion == i))
                    {
                        state.selectedRegion = i;
                    }
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled("%s", count.c_str());
            if (region.isBoss) ImGui::TextColored(kGold, "최종 원정 · %d명 이상", region.minPartySize);
            TextDisabledWrapped("%s · 난이도 %d · 특산 %s · 요구 %s",
                FormatDuration(camp.GetExpeditionDuration(state.selectedRegion)).c_str(), region.difficulty,
                GetResourceName(region.specialty), RegionFocusText(region).c_str());
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("완주 %d회", camp.GetRegionClears(state.selectedRegion));
            ImGui::Separator();

            state.hoverPartyMember = DrawPartySlots(camp, state, portraits);
            ImGui::Spacing();
            DrawDepartSection(camp, state, action);
            ImGui::EndChild();
        }

        void DrawNotePage(NotePage page, const Camp& camp, CampPanelState& state, TimeSec now, PanelAction& action)
        {
            switch (page)
            {
            case NotePage::Expedition: DrawExpeditionPage(camp, state, now, action, false); break;
            case NotePage::Equipment:  DrawEquipmentPage(camp, state, action); break;
            case NotePage::Relations:  DrawRelationsPage(camp); break;
            case NotePage::Inventory:  DrawInventoryPage(camp, state, action, false); break;
            case NotePage::Journal:    DrawJournalPage(camp, state.lastJournalSize); break;
            case NotePage::Codex:      DrawCodexPage(camp); break;
            case NotePage::None:       break;
            }
        }

        constexpr float kAdventurerNoteHeight = 286.0f;   // 특성 꼬리표 + 쪽 고르기 + 장착 3 + 가방 6칸 (건물 쪽지보다 낮게)
        constexpr float kNoteTabWidth = 150.0f;           // 접힌 쪽지 = 작은 탭
        constexpr float kNoteTabHeight = 26.0f;
        constexpr float kNoteTabGap = 4.0f;               // 같은 가장자리에 쌓인 탭 사이

        // 쪽지 제목 (탭 · 머리줄)
        std::string NoteTitle(const Camp& camp, int noteId)
        {
            if (IsRelicShelfNote(noteId)) return "유물 진열대";
            return IsAdventurerNote(noteId) ? camp.GetAdventurer(NoteAdventurer(noteId)).name
                                            : camp.GetData().facilities[noteId].name;
        }

        // 머리줄: (◀) 제목 부제 (▶) ........ [고정][접기][닫기]
        void DrawNoteHeader(CampPanelState& state, int noteId, const NoteFrame& frame, const std::string& title,
            const char* subtitle, PanelAction& action)
        {
            NoteOptions& options = state.noteOptions[noteId];
            ImGui::SetCursorPosY(kCoverBand + 6.0f);
            if (frame.arrow < 0)
            {
                ImGui::TextDisabled("◀");
                ImGui::SameLine();
            }
            ImGui::TextColored(kGold, "%s", title.c_str());
            if (subtitle)
            {
                ImGui::SameLine();
                ImGui::TextDisabled("%s", subtitle);
            }
            if (frame.arrow > 0)
            {
                ImGui::SameLine();
                ImGui::TextDisabled("▶");
            }

            const char* pinLabel = options.pinned ? "풀기" : "고정";
            const float spacing = ImGui::GetStyle().ItemSpacing.x;
            const float buttonsW = SmallButtonWidth(pinLabel) + SmallButtonWidth("접기") + SmallButtonWidth("닫기") + spacing * 2.0f;
            ImGui::SameLine(ImGui::GetWindowWidth() - ImGui::GetStyle().WindowPadding.x - buttonsW);
            if (ImGui::SmallButton(pinLabel))
            {
                options.pinned = !options.pinned;
                if (options.pinned)   // 지금 자리에 못 박는다
                {
                    options.pinnedPos = SDL_FPoint{ frame.rect.x, frame.rect.y };
                    options.placePinned = true;
                    options.peek = false;
                }
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip(options.pinned ? "다시 대상을 따라가요" : "이 자리에 고정해요 (빈 곳을 끌어 옮길 수 있어요)");
            ImGui::SameLine();
            if (ImGui::SmallButton("접기"))
            {
                // 화면 밖이라 잠깐 펼친 것 → 다시 가장자리 탭, 그 밖엔 이 자리에서 탭으로
                if (frame.arrow != 0 && !options.pinned && options.peek) options.peek = false;
                else options.folded = true;
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("닫기")) action.closePanel = true;
        }

        // 접힌 쪽지: [◀ 이름] 버튼 하나. 누르면 펼친다
        void DrawNoteTab(CampPanelState& state, int noteId, const NoteFrame& frame, const std::string& title)
        {
            NoteOptions& options = state.noteOptions[noteId];
            const std::string label = frame.arrow < 0 ? "◀ " + title : frame.arrow > 0 ? title + " ▶" : title;
            if (ImGui::Button(label.c_str(), ImVec2(-FLT_MIN, -FLT_MIN)))
            {
                if (options.folded) options.folded = false;   // 직접 접은 것 → 펼침
                else options.peek = true;                     // 화면 밖이라 접힌 것 → 가장자리에서 잠깐 펼침
            }
        }

        // 쪽지 하나의 내용 (ImGui::Begin ~ End 사이). 닫기를 누르면 action.closePanel
        PanelAction DrawFacilityNote(const Camp& camp, CampPanelState& state, int facilityIndex, TimeSec now,
            const NoteFrame& frame)
        {
            PanelAction action;
            DrawParchmentBackground();
            const FacilityDef& def = camp.GetData().facilities[facilityIndex];
            DrawNoteHeader(state, facilityIndex, frame, def.name, nullptr, action);

            ImGui::TextDisabled("%s", def.description.c_str());
            ImGui::Separator();

            ImGui::BeginChild("page", ImVec2(0.0f, 0.0f));
            DrawNotePage(def.page, camp, state, now, action);
            ImGui::EndChild();
            return action;
        }

        // 유물 진열대 쪽지: 유물 도감 (찾은 것 · 못 찾은 것의 힌트)
        PanelAction DrawRelicShelfNote(const Camp& camp, CampPanelState& state, const NoteFrame& frame)
        {
            PanelAction action;
            DrawParchmentBackground();
            DrawNoteHeader(state, kRelicShelfNoteId, frame, "유물 진열대", nullptr, action);
            ImGui::Separator();

            ImGui::BeginChild("page", ImVec2(0.0f, 0.0f));
            DrawCodexPage(camp);
            ImGui::EndChild();
            return action;
        }

        // 모험가 쪽지: 이름 · 직업 · 상태 + 장착 칸 + 가방
        PanelAction DrawAdventurerNote(const Camp& camp, CampPanelState& state, int adventurerIndex, TimeSec now,
            const NoteFrame& frame)
        {
            PanelAction action;
            DrawParchmentBackground();
            const Adventurer& adventurer = camp.GetAdventurer(adventurerIndex);
            const JobDef* job = camp.GetData().FindJob(adventurer.job);
            const std::string subtitle = (job ? job->name : std::string("?")) + (adventurer.mercenary ? " · 용병" : "");
            DrawNoteHeader(state, AdventurerNoteId(adventurerIndex), frame, adventurer.name, subtitle.c_str(), action);

            ImGui::TextDisabled("%s", ShortStatus(camp, adventurerIndex, now).c_str());
            DrawTraitTags(camp.GetData(), adventurer);   // 성격 (마우스를 올리면 효과)
            DrawMercenaryControls(camp, adventurerIndex, action);   // 용병이면 계약 · 정식 영입

            // 쪽 고르기: 소지품 · 관계 (쪽지마다 따로 기억)
            int& page = state.noteOptions[AdventurerNoteId(adventurerIndex)].page;
            PageSelector(page, { "소지품", "관계" });

            ImGui::BeginChild("page", ImVec2(0.0f, 0.0f));
            if (page == 0) DrawAdventurerItems(camp, adventurerIndex, action);
            else           DrawAdventurerRelations(camp, adventurerIndex);
            ImGui::EndChild();
            return action;
        }

        // 꼬리: 쪽지 아래에서 건물 쪽으로 (창들 뒤에 그려진다)
        void DrawNoteTail(const NoteFrame& frame)
        {
            ImDrawList* bg = ImGui::GetBackgroundDrawList();
            const float bottom = frame.rect.y + frame.rect.h;
            const float tx = std::clamp(frame.anchorX, frame.rect.x + 16.0f, frame.rect.x + frame.rect.w - 16.0f);
            const ImVec2 left(tx - 9.0f, bottom - 2.0f);
            const ImVec2 right(tx + 9.0f, bottom - 2.0f);
            const ImVec2 tip(tx, bottom + kNoteGap);
            bg->AddTriangleFilled(left, right, tip, kPaperColor);
            bg->AddLine(left, tip, kLeatherColor, 2.0f);
            bg->AddLine(right, tip, kLeatherColor, 2.0f);
        }
    }

    // ─────────────────────────── 공개 함수 ───────────────────────────

    PanelAction DrawCampPanel(const Camp& camp, CampPanelState& state, TimeSec now, const std::vector<Portrait>& portraits)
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
        if (state.tab == PanelTab::Companions) PageSelector(state.companionsPage, { "장비", "모집" });

        // 본문은 남은 공간의 스크롤 영역에 (창째로 스크롤하면 책갈피 아래로 글이 겹친다)
        ImGui::BeginChild("page", ImVec2(0.0f, 0.0f));
        switch (state.tab)
        {
        case PanelTab::Expedition: DrawExpeditionBookPage(camp, state, now, action, portraits); break;
        case PanelTab::Companions:
            if (state.companionsPage == 0)
            {
                DrawEquipmentPage(camp, state, action);
                ImGui::Spacing();
                ImGui::TextDisabled("관계는 모험가를 눌러 쪽지의 [관계] 쪽에서 볼 수 있어요");
            }
            else
            {
                DrawRecruitPage(camp, now, action);
            }
            break;
        case PanelTab::Build:      DrawBuildPage(camp, action); break;
        case PanelTab::Records:
            // 모험 일지 = 일지 버튼, 유물 도감 = 진열대 쪽지 → 여기엔 인벤토리만
            DrawInventoryPage(camp, state, action, true);
            break;
        case PanelTab::Legend:     DrawLegendPage(camp, state, action); break;
        case PanelTab::Count:      break;
        }
        ImGui::EndChild();
        return action;
    }

    bool DrawSettingsWindow(DisplaySettings& display, float currentHour)
    {
        DrawParchmentBackground();

        // 가죽 띠 아래: 제목 + 오른쪽 [접기] (일지 창과 같은 모양)
        const ImGuiStyle& style = ImGui::GetStyle();
        const ImVec2 winPos = ImGui::GetWindowPos();
        const float winW = ImGui::GetWindowWidth();
        const float top = winPos.y + kCoverBand + 6.0f;
        ImGui::SetCursorScreenPos(ImVec2(winPos.x + style.WindowPadding.x, top));
        ImGui::TextColored(kGold, "설정");
        ImGui::SetCursorScreenPos(ImVec2(winPos.x + winW - style.WindowPadding.x - SmallButtonWidth("접기"), top));
        const bool close = ImGui::SmallButton("접기");

        ImGui::BeginChild("settings", ImVec2(0.0f, 0.0f));
        DrawDisplayPage(display, currentHour);
        ImGui::EndChild();
        return close;
    }

    bool DrawJournalWindow(const Camp& camp, CampPanelState& state)
    {
        DrawParchmentBackground();

        // 가죽 띠 아래: 제목 + 오른쪽 [접기]
        const ImGuiStyle& style = ImGui::GetStyle();
        const ImVec2 winPos = ImGui::GetWindowPos();
        const float winW = ImGui::GetWindowWidth();
        const float top = winPos.y + kCoverBand + 6.0f;
        ImGui::SetCursorScreenPos(ImVec2(winPos.x + style.WindowPadding.x, top));
        ImGui::TextColored(kGold, "모험 일지");
        ImGui::SetCursorScreenPos(ImVec2(winPos.x + winW - style.WindowPadding.x - SmallButtonWidth("접기"), top));
        const bool close = ImGui::SmallButton("접기");
        ImGui::Separator();

        DrawJournalPage(camp, state.journalWindowLastSize);
        return close;
    }

    int CountUnreadJournal(const Camp& camp, std::uint64_t seenTotal)
    {
        const std::uint64_t total = camp.GetJournalTotal();
        if (total <= seenTotal) return 0;
        const std::vector<std::string>& journal = camp.GetJournal();
        const std::size_t fresh = static_cast<std::size_t>(std::min<std::uint64_t>(total - seenTotal, journal.size()));
        int count = 0;
        for (std::size_t i = journal.size() - fresh; i < journal.size(); ++i)
        {
            const std::string& line = journal[i];
            if (!line.empty() && line.front() != ' ') ++count;   // 들여 쓴 세부 줄은 빼고 소식 단위로
        }
        return count;
    }

    std::vector<PlacedNote> LayoutNotes(CampPanelState& state, const std::vector<NoteAnchor>& anchors,
        float screenWidth, float skyTop)
    {
        // 닫힌 쪽지의 옵션은 버린다 (다시 열면 처음 상태)
        std::erase_if(state.noteOptions, [&](const auto& entry)
            {
                return std::find(state.openNotes.begin(), state.openNotes.end(), entry.first) == state.openNotes.end();
            });

        std::vector<PlacedNote> placed;
        int stacked[2] = { 0, 0 };   // 왼쪽 · 오른쪽 가장자리에 쌓인 탭 수
        for (const auto& [noteId, anchorX] : anchors)
        {
            NoteOptions& options = state.noteOptions[noteId];
            NoteFrame frame;
            frame.anchorX = anchorX;
            frame.arrow = (anchorX < 0.0f) ? -1 : (anchorX > screenWidth ? 1 : 0);
            frame.pinned = options.pinned;
            if (frame.arrow == 0) options.peek = false;   // 대상이 돌아왔다 → 다음에 나가면 다시 접힌다
            frame.folded = options.folded || (frame.arrow != 0 && !options.peek && !options.pinned);

            const float fullH = IsAdventurerNote(noteId) ? kAdventurerNoteHeight : kNoteHeight;
            const float w = frame.folded ? kNoteTabWidth : kNoteWidth;
            const float h = frame.folded ? kNoteTabHeight : fullH;

            if (options.pinned)                              // 고정: 그 자리 그대로
            {
                frame.rect = SDL_FRect{ options.pinnedPos.x, options.pinnedPos.y, w, h };
            }
            else if (frame.folded && frame.arrow != 0)       // 화면 밖: 그쪽 가장자리에 탭으로 쌓는다 (아래부터)
            {
                int& k = stacked[frame.arrow < 0 ? 0 : 1];
                const float x = frame.arrow < 0 ? kNoteMargin : screenWidth - w - kNoteMargin;
                const float y = skyTop - kNoteGap - h - static_cast<float>(k) * (h + kNoteTabGap);
                ++k;
                frame.rect = SDL_FRect{ x, y, w, h };
            }
            else                                             // 대상 위 가운데 (화면 밖이면 가장자리), 아래쪽을 맞춘다
            {
                const float x = std::clamp(anchorX - w * 0.5f, kNoteMargin, screenWidth - w - kNoteMargin);
                frame.rect = SDL_FRect{ x, skyTop - kNoteGap - h, w, h };
            }
            placed.emplace_back(noteId, frame);
        }
        return placed;
    }

    void ToggleNote(CampPanelState& state, int noteId)
    {
        if (std::erase(state.openNotes, noteId) > 0) return;   // 열려 있었다 → 닫음 (옵션은 LayoutNotes가 정리)
        state.openNotes.push_back(noteId);
        state.focusNote = noteId;   // 새로 연 쪽지는 맨 앞에
    }

    void OnAdventurerRemoved(CampPanelState& state, int index)
    {
        auto shift = [index](int i) { return i > index ? i - 1 : i; };   // 뒤 번호는 하나씩 당겨진다

        if (state.selectedAdventurer == index) state.selectedAdventurer = 0;
        else state.selectedAdventurer = shift(state.selectedAdventurer);

        std::erase(state.party, index);
        for (int& member : state.party) member = shift(member);

        // 쪽지: 떠난 사람의 쪽지는 닫고, 뒤 사람들의 쪽지 번호(+ 옵션)를 당긴다
        const int removedNote = AdventurerNoteId(index);
        std::erase(state.openNotes, removedNote);
        state.noteOptions.erase(removedNote);
        for (int& noteId : state.openNotes)
        {
            if (IsAdventurerNote(noteId) && NoteAdventurer(noteId) > index) noteId -= 1;
        }
        std::map<int, NoteOptions> options;
        for (auto& [noteId, option] : state.noteOptions)
        {
            const bool moved = IsAdventurerNote(noteId) && NoteAdventurer(noteId) > index;
            NoteOptions copy = option;
            if (moved && copy.pinned) copy.placePinned = true;   // 창 이름이 바뀌니 고정 자리로 다시 옮겨 준다
            options[moved ? noteId - 1 : noteId] = copy;
        }
        state.noteOptions = std::move(options);
        if (state.focusNote == removedNote) state.focusNote = -1;
        else if (IsAdventurerNote(state.focusNote) && NoteAdventurer(state.focusNote) > index) state.focusNote -= 1;
    }

    std::vector<PanelAction> DrawFacilityNotes(const Camp& camp, CampPanelState& state,
        const std::vector<PlacedNote>& notes, TimeSec now)
    {
        const ImGuiWindowFlags flags =
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
            ImGuiWindowFlags_NoSavedSettings;

        std::vector<PanelAction> actions;
        std::vector<int> closed;   // 그리는 도중엔 목록을 안 건드리고, 다 그린 뒤 닫는다
        for (const auto& [noteId, frame] : notes)
        {
            NoteOptions& options = state.noteOptions[noteId];

            // 따라가는 쪽지는 매 프레임 위치를 다시 정한다 → 휠로 스크롤하거나 모험가가 걸으면 따라간다
            // 고정된 쪽지는 고정한 순간에만 옮기고, 그 뒤로는 ImGui가 들고 있는 자리 (끌어 옮길 수 있게)
            if (!frame.pinned || options.placePinned)
            {
                ImGui::SetNextWindowPos(ImVec2(frame.rect.x, frame.rect.y));
                options.placePinned = false;
            }
            ImGui::SetNextWindowSize(ImVec2(frame.rect.w, frame.rect.h));
            if (noteId == state.focusNote) ImGui::SetNextWindowFocus();

            ImGuiWindowFlags noteFlags = flags;
            if (frame.pinned && !frame.folded) noteFlags &= ~ImGuiWindowFlags_NoMove;   // 고정 = 손으로 옮길 수 있다
            if (frame.folded) ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(2.0f, 2.0f));

            // 창 이름 (## 뒤는 화면에 안 나오고 구분용): 시설 id 또는 모험가 번호
            const bool adventurerNote = IsAdventurerNote(noteId);
            const bool shelfNote = IsRelicShelfNote(noteId);
            const std::string name = shelfNote ? std::string("##note_relic_shelf")
                : adventurerNote ? "##note_adv_" + std::to_string(NoteAdventurer(noteId))
                : "##note_" + camp.GetData().facilities[noteId].id;
            if (ImGui::Begin(name.c_str(), nullptr, noteFlags))
            {
                if (frame.folded)
                {
                    DrawNoteTab(state, noteId, frame, NoteTitle(camp, noteId));
                }
                else
                {
                    PanelAction action = shelfNote ? DrawRelicShelfNote(camp, state, frame)
                        : adventurerNote ? DrawAdventurerNote(camp, state, NoteAdventurer(noteId), now, frame)
                        : DrawFacilityNote(camp, state, noteId, now, frame);
                    if (action.closePanel) closed.push_back(noteId);
                    actions.push_back(std::move(action));
                }
                if (options.pinned && !options.placePinned)   // 끌어 옮겼으면 그 자리를 기억 (다음 프레임 자리 · 클릭 판정용)
                {
                    const ImVec2 pos = ImGui::GetWindowPos();
                    options.pinnedPos = SDL_FPoint{ pos.x, pos.y };
                }
            }
            ImGui::End();
            if (frame.folded) ImGui::PopStyleVar();

            // 꼬리: 대상이 화면 안이고 따라가는 쪽지만 (고정된 쪽지는 대상과 떨어져 있을 수 있다)
            if (frame.arrow == 0 && !frame.pinned) DrawNoteTail(frame);
        }
        state.focusNote = -1;
        for (int fi : closed) std::erase(state.openNotes, fi);
        return actions;
    }
}
