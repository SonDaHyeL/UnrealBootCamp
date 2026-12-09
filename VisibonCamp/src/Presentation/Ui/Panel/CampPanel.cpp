#include "Presentation/Ui/Panel/CampPanel.h"

#include <algorithm>
#include <array>
#include <iterator>   // std::size
#include <cmath>
#include <cstdarg>
#include <initializer_list>
#include <string>

#include <imgui.h>

#include "Simulation/KoreanText.h"   // 이름 뒤 조사 ({이름과} → 리나와)

namespace vc::presentation
{
    namespace
    {
        using namespace vc::sim;
        const ImVec4 kGold(0.60f, 0.38f, 0.04f, 1.0f);    // 금박 잉크
        const ImVec4 kGreen(0.20f, 0.45f, 0.20f, 1.0f);   // 초록 잉크
        const ImVec4 kRed(0.62f, 0.16f, 0.12f, 1.0f);     // 빨간 잉크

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

        // 동료 모집 쪽지의 이름: 캠프 단계엔 표지판, 작은 마을부터 게시판 (띠의 그림과 같은 기준)
        std::string NoticeBoardName(const Camp& camp)
        {
            return camp.GetCampStage() >= CampStage::Village ? "게시판" : "표지판";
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
                const PartyMood mood = camp.GetPartyMood(state.party);
                if (mood.rollBonus > 0) ImGui::TextColored(kGreen, "친밀도 보너스: 판정 +%d", mood.rollBonus);
                if (mood.worstA >= 0)   // 사이 나쁜 사람이 있다: 막지는 않고 알려만 준다 (같이 다녀오면 화해할 수도)
                {
                    std::string warn = camp.GetAdventurer(mood.worstA).name + " · " + camp.GetAdventurer(mood.worstB).name +
                        " 사이가 나빠요.";
                    if (mood.rollBonus < 0) warn += " 판정 " + std::to_string(mood.rollBonus);
                    if (mood.fatiguePercent > 0) warn += " · 피로 +" + std::to_string(mood.fatiguePercent) + "%";
                    ImGui::PushStyleColor(ImGuiCol_Text, kRed);
                    ImGui::TextWrapped("%s", warn.c_str());
                    ImGui::PopStyleColor();
                }
                if (ImGui::Button("출발!", ImVec2(-FLT_MIN, 0.0f)))
                {
                    action.startExpedition = true;
                    action.party = state.party;
                    action.regionIndex = state.selectedRegion;
                }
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

        constexpr int kLootFilter = kEquipSlotCount;   // 창고 고르기에서 "전리품" (장비 칸 번호 다음)

        // 칸에 든 아이템의 겉모습: 장비든 전리품이든 이름 · 색 등급 · 종류
        struct ItemLook
        {
            std::string id;
            std::string name;
            int tier = 1;            // 색 (전리품은 흔함 1 · 드묾 2 · 귀함 3을 등급 색으로)
            bool loot = false;
            int slot = -1;           // 장비 칸 (전리품은 -1)
        };
        ItemLook LookOf(const GameData& data, int item)
        {
            ItemLook look;
            if (data.IsEquipmentItem(item))
            {
                const EquipmentDef& def = data.equipment[item];
                look = { def.id, def.name, def.tier, false, static_cast<int>(def.slot) };
            }
            else if (data.IsLootItem(item))
            {
                const LootItemDef& def = data.GetLootItem(item);
                look = { def.id, def.name, def.rarity, true, -1 };
            }
            else look.name = "?";
            return look;
        }
        const char* RarityName(int rarity)
        {
            switch (rarity)
            {
            case 2: return "드묾";
            case 3: return "귀함";
            }
            return "흔함";
        }
        // 창고 고르기 (filterSlot: -1 전체, 장비 칸 번호, kLootFilter 전리품)에 맞는가
        bool MatchesFilter(const ItemLook& look, int filterSlot)
        {
            if (filterSlot < 0) return true;
            if (filterSlot == kLootFilter) return look.loot;
            return !look.loot && look.slot == filterSlot;
        }

        // 아이템 그림: 그림이 있으면 옅은 바탕 + 등급 색 테두리 위에 도트 그대로 (정수 배로 키워 가운데),
        // 없으면 등급 색 네모 + 가운데 첫 글자
        void DrawItemIcon(const PanelArt& art, ImDrawList* dl, const ItemLook& look, ImVec2 p0, ImVec2 p1)
        {
            if (const auto it = art.items.find(look.id); it != art.items.end() && it->second.texture)
            {
                const Portrait& icon = it->second;
                const ImU32 tier = TierColor(look.tier);
                dl->AddRectFilled(p0, p1, IM_COL32(236, 224, 196, 255), 2.0f);
                dl->AddRect(p0, p1, tier, 2.0f, 0, 1.5f);

                const float boxW = p1.x - p0.x - 4.0f;
                const float boxH = p1.y - p0.y - 4.0f;
                const SDL_FRect& s = icon.src;
                float scale = std::min(boxW / s.w, boxH / s.h);
                if (scale >= 1.0f) scale = std::floor(scale);   // 도트가 고르게 (1배 이상이면 정수 배)
                const float w = s.w * scale;
                const float h = s.h * scale;
                const ImVec2 a0(std::floor((p0.x + p1.x - w) * 0.5f), std::floor((p0.y + p1.y - h) * 0.5f));

                float tw = 1.0f;
                float th = 1.0f;
                SDL_GetTextureSize(icon.texture, &tw, &th);
                const ImGuiPlatformIO& io = ImGui::GetPlatformIO();
                if (io.DrawCallback_SetSamplerNearest) dl->AddCallback(io.DrawCallback_SetSamplerNearest, nullptr);
                dl->AddImage(static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(icon.texture)), a0, ImVec2(a0.x + w, a0.y + h),
                    ImVec2(s.x / tw, s.y / th), ImVec2((s.x + s.w) / tw, (s.y + s.h) / th));
                if (io.DrawCallback_SetSamplerLinear) dl->AddCallback(io.DrawCallback_SetSamplerLinear, nullptr);
                return;
            }
            dl->AddRectFilled(p0, p1, TierColor(look.tier), 2.0f);
            const std::string glyph = FirstGlyph(look.name);
            const ImVec2 gs = ImGui::CalcTextSize(glyph.c_str());
            dl->AddText(ImVec2(std::floor((p0.x + p1.x - gs.x) * 0.5f), std::floor((p0.y + p1.y - gs.y) * 0.5f)),
                IM_COL32(250, 240, 220, 255), glyph.c_str());
        }
        void DrawItemIcon(const PanelArt& art, ImDrawList* dl, const EquipmentDef& def, ImVec2 p0, ImVec2 p1)
        {
            DrawItemIcon(art, dl, ItemLook{ def.id, def.name, def.tier, false, static_cast<int>(def.slot) }, p0, p1);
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

        // 아이템 설명 카드 (툴팁 안에서). compareWith >= 0이면 그 모험가가 지금 낀 것과 비교 (아래 "페이지: 장비" 쪽에 있다)
        void ItemTooltipBody(const Camp& camp, int item, int count, int compareWith);

        // 칸에서 이번 프레임에 일어난 일
        struct SlotEvents
        {
            bool hovered = false;         // 아이템이 든 칸에 마우스가 올라가 있다
            bool doubleClicked = false;   // 아이템이 든 칸을 두 번 눌렀다
            bool rightClicked = false;    // 아이템이 든 칸을 오른쪽 클릭했다
            bool ctrlClicked = false;     // 아이템이 든 칸을 Ctrl을 누른 채 눌렀다 (다중 선택)
        };

        // 칸 하나. emptyLabel: 빈 칸에 흐리게 쓸 글 (장착 칸의 "무기" 등)
        // filterSlot >= 0: 그 장비 칸(EquipSlot)이 아닌 아이템은 흐리게 (창고 고르기)
        // compareWith >= 0: 설명에 그 모험가가 지금 낀 것과의 비교를 넣는다
        // selected: 다중 선택된 칸 (금색 굵은 테두리)
        SlotEvents ItemSlot(const Camp& camp, const PanelArt& art, const SlotRef& ref, PanelAction& action, const char* emptyLabel = nullptr,
            int filterSlot = -1, int compareWith = -1, bool selected = false)
        {
            SlotEvents events;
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
                const ItemLook look = LookOf(camp.GetData(), stack.item);
                DrawItemIcon(art, dl, look, ImVec2(p0.x + 4.0f, p0.y + 4.0f), ImVec2(p1.x - 4.0f, p1.y - 4.0f));
                if (stack.count > 1)   // 개수: 오른쪽 아래 (그림자를 깔아 어느 등급 색 위에서도 읽히게)
                {
                    const std::string n = std::to_string(stack.count);
                    const ImVec2 ns = ImGui::CalcTextSize(n.c_str());
                    const ImVec2 at(p1.x - ns.x - 3.0f, p1.y - ns.y - 1.0f);
                    dl->AddText(ImVec2(at.x + 1.0f, at.y + 1.0f), IM_COL32(40, 28, 16, 200), n.c_str());
                    dl->AddText(at, IM_COL32(255, 255, 255, 255), n.c_str());
                }
                if (!MatchesFilter(look, filterSlot))   // 고르지 않은 종류 → 흐리게
                    dl->AddRectFilled(p0, p1, IM_COL32(214, 194, 152, 190), 3.0f);
                if (selected)   // 다중 선택: 금색 굵은 테두리 + 살짝 밝게
                {
                    dl->AddRectFilled(p0, p1, IM_COL32(255, 230, 150, 60), 3.0f);
                    dl->AddRect(ImVec2(p0.x - 1.0f, p0.y - 1.0f), ImVec2(p1.x + 1.0f, p1.y + 1.0f), ImGui::GetColorU32(kGold), 4.0f, 0, 3.0f);
                }
                if (!locked && ImGui::IsItemClicked(ImGuiMouseButton_Left) && ImGui::GetIO().KeyCtrl) events.ctrlClicked = true;

                // 마우스를 올리면 설명 카드
                if (ImGui::IsItemHovered() && !DraggedSlot())
                {
                    events.hovered = true;
                    events.doubleClicked = ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
                    events.rightClicked = ImGui::IsMouseClicked(ImGuiMouseButton_Right);
                    ImGui::BeginTooltip();
                    ItemTooltipBody(camp, stack.item, stack.count, compareWith);
                    ImGui::EndTooltip();
                }

                // 끌기 시작 (원정 중인 사람의 칸은 잠김)
                if (!locked && ImGui::BeginDragDropSource())
                {
                    ImGui::SetDragDropPayload(kItemPayload, &ref, sizeof(SlotRef));
                    ImGui::Text("%s%s", look.name.c_str(), stack.count > 1 ? (" " + std::to_string(stack.count) + "개").c_str() : "");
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
            return events;
        }

        // 남은 폭에 칸이 몇 개 들어가나 (최소 1)
        int FitColumns()
        {
            return std::max(1, static_cast<int>((ImGui::GetContentRegionAvail().x + kSlotGap) / (kSlotSize + kSlotGap)));
        }

        // 격자에서 이번 프레임에 일어난 일 (칸 번호, -1 = 없음)
        struct GridEvents
        {
            int hovered = -1;
            int doubleClicked = -1;
            int rightClicked = -1;
            int ctrlClicked = -1;
        };

        // 칸 count개를 columns칸씩 줄지어 (columns <= 0이면 kGridColumns). refAt(i) = i번째 칸 주소
        // selectedMask: 다중 선택된 칸 (비트 i = i번 칸)
        template <typename RefAt>
        GridEvents ItemGrid(const Camp& camp, const PanelArt& art, int count, RefAt refAt, PanelAction& action, int columns = 0,
            int filterSlot = -1, int compareWith = -1, unsigned selectedMask = 0)
        {
            GridEvents events;
            if (columns <= 0) columns = kGridColumns;
            for (int i = 0; i < count; ++i)
            {
                if (i % columns != 0) ImGui::SameLine(0.0f, kSlotGap);
                const bool selected = i < 32 && (selectedMask & (1u << i)) != 0;
                const SlotEvents slot = ItemSlot(camp, art, refAt(i), action, nullptr, filterSlot, compareWith, selected);
                if (slot.hovered) events.hovered = i;
                if (slot.doubleClicked) events.doubleClicked = i;
                if (slot.rightClicked) events.rightClicked = i;
                if (slot.ctrlClicked) events.ctrlClicked = i;
            }
            return events;
        }

        // 가방 칸 오른쪽 클릭 = 그 칸 짐을 창고로 (원정 중이면 잠겨 있다)
        void StashOnRightClick(const Camp& camp, int adventurer, const GridEvents& bag, PanelAction& action)
        {
            if (bag.rightClicked < 0) return;
            if (camp.GetAdventurer(adventurer).state == AdventurerState::OnExpedition) return;
            action.stashBag = adventurer;
            action.stashBagSlot = bag.rightClicked;
        }

        // 가방 칸 + 머리줄 [창고로] (Ctrl+클릭 다중 선택). 아래 "모험가 쪽지" 쪽에 있다
        GridEvents DrawBagSection(const Camp& camp, const PanelArt& art, CampPanelState& state, int index, PanelAction& action,
            int columns = 0, int filterSlot = -1);

        // 두 번 눌러 바로 장착: 창고 → Camp::Equip (끼던 것은 창고로), 가방 → 장착 칸으로 1개 옮김 (끼던 것과 바꿈)
        void QuickEquip(const Camp& camp, const SlotRef& from, int adventurer, PanelAction& action)
        {
            if (adventurer < 0 || adventurer >= camp.GetAdventurerCount()) return;
            const Adventurer& a = camp.GetAdventurer(adventurer);
            if (a.mercenary || a.state == AdventurerState::OnExpedition) return;
            const ItemStack stack = camp.GetSlot(from);
            if (stack.IsEmpty() || !camp.GetData().IsEquipmentItem(stack.item)) return;   // 전리품은 끼울 수 없다
            const SlotRef to = SlotRef::Equip(adventurer, static_cast<int>(camp.GetData().equipment[stack.item].slot));
            if (from.area == SlotArea::Storage)
            {
                action.equipEquipment = stack.item;
                action.adventurerIndex = adventurer;
            }
            else if (from.area == SlotArea::Bag && camp.CanMoveItem(from, to, 1))
            {
                action.moveItem = true;
                action.moveFrom = from;
                action.moveTo = to;
                action.moveCount = 1;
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

        // 팔기 자리 (창고 아래, 폭 가득 height 높이): 창고 · 가방의 장비 · 전리품을 끌어 놓으면 금화로. Shift를 누르고 놓으면 1개만
        // 팔 수 있는 것을 끄는 중이면 초록 테두리 + 받을 금화를 미리 보여 준다 (낀 장비는 먼저 벗어야)
        void DrawSellZone(const Camp& camp, PanelAction& action, float height)
        {
            const GameData& data = camp.GetData();
            const SlotRef* from = DraggedSlot();
            ItemStack moving;
            if (from) moving = camp.GetSlot(*from);
            const bool sellable = from && !moving.IsEmpty() && (data.IsLootItem(moving.item) || data.IsEquipmentItem(moving.item)) &&
                from->area != SlotArea::Equip &&   // 낀 장비는 먼저 벗어야 판다
                (from->area == SlotArea::Storage || camp.GetAdventurer(from->owner).state != AdventurerState::OnExpedition);
            const int n = ImGui::GetIO().KeyShift ? 1 : moving.count;
            const std::string label = sellable
                ? "팔기  금화 +" + std::to_string(data.ItemPrice(moving.item) * n)
                : std::string("팔기");

            const ImVec2 size(std::max(56.0f, ImGui::GetContentRegionAvail().x), height);
            ImGui::InvisibleButton("sellZone", size);
            const ImVec2 p0 = ImGui::GetItemRectMin();
            const ImVec2 p1 = ImGui::GetItemRectMax();
            const bool over = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled(p0, p1, sellable ? (over ? IM_COL32(200, 222, 170, 255) : IM_COL32(222, 214, 172, 255))
                                               : IM_COL32(214, 194, 152, 255), 4.0f);
            dl->AddRect(p0, p1, sellable ? IM_COL32(40, 130, 40, 255) : IM_COL32(140, 104, 64, 255), 4.0f, 0,
                sellable ? 2.0f : 1.0f);
            const ImVec2 ts = ImGui::CalcTextSize(label.c_str());
            dl->AddText(ImVec2(std::floor((p0.x + p1.x - ts.x) * 0.5f), std::floor((p0.y + p1.y - ts.y) * 0.5f)),
                sellable ? ImGui::GetColorU32(kGold) : ImGui::GetColorU32(ImGuiCol_TextDisabled), label.c_str());
            if (!from && ImGui::IsItemHovered()) ImGui::SetTooltip("창고 · 가방의 아이템을 여기에 끌어 놓으면 팔아요");

            if (sellable && ImGui::BeginDragDropTarget())
            {
                if (ImGui::AcceptDragDropPayload(kItemPayload))
                {
                    action.sellItem = true;
                    action.sellFrom = *from;
                    action.sellCount = ImGui::GetIO().KeyShift ? 1 : 0;
                }
                ImGui::EndDragDropTarget();
            }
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
            if (def.affinityBonus != 0) add(def.affinityBonus > 0 ? "누구와도 잘 어울림" : "어울리기 어려움");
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
                    // 궁합: 끌리는 · 부딪히는 성격 (특성 이름으로)
                    auto names = [&](const std::vector<std::string>& ids)
                        {
                            std::string out;
                            for (const std::string& id : ids)
                            {
                                const int t = data.FindTraitIndex(id);
                                if (t < 0) continue;
                                if (!out.empty()) out += ", ";
                                out += data.traits[t].name;
                            }
                            return out;
                        };
                    const std::string likes = names(def.likes);
                    std::vector<std::string> clashes = def.dislikes;
                    clashes.insert(clashes.end(), def.conflicts.begin(), def.conflicts.end());
                    const std::string dislikes = names(clashes);
                    if (!likes.empty()) ImGui::TextColored(kGreen, "잘 맞는 성격: %s", likes.c_str());
                    if (!dislikes.empty()) ImGui::TextColored(kRed, "부딪히는 성격: %s", dislikes.c_str());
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

        // (인벤토리 쪽은 카드 · 꼬리표 · 얼굴 고르기 도우미를 쓰므로 아래 "페이지: 소지품 · 창고"에)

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
            ImGui::Checkbox("상단 확장", &display.headroom);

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
            // 팔레트: #7f5539 #a68a64 #ede0d4 #656d4a #414833
            { PanelTab::Expedition, "원정", IM_COL32(127,  85,  57, 255) },   // #7f5539 나무 갈색
            { PanelTab::Companions, "제작", IM_COL32(166, 138, 100, 255) },   // #a68a64 모래 갈색
            { PanelTab::Build,      "건설", IM_COL32(237, 224, 212, 255) },   // #ede0d4 바랜 아이보리 (글자는 어둡게)
            { PanelTab::Records,    "창고", IM_COL32(101, 109,  74, 255) },   // #656d4a 올리브
            { PanelTab::Legend,     "전설", IM_COL32( 65,  72,  51, 255) },   // #414833 짙은 이끼   (설정은 톱니바퀴 버튼 → 따로 창)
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
            // 테두리: UI 기본 테두리색으로 몸통 + V자 꼬리 둘레 (위쪽은 책에 꽂힌 쪽이라 열어 둔다)
            {
                const ImVec2 outline[] = { ImVec2(x0 + 0.5f, top.y), ImVec2(x0 + 0.5f, tip - 0.5f), ImVec2(xm, bodyBottom),
                                           ImVec2(x1 - 0.5f, tip - 0.5f), ImVec2(x1 - 0.5f, top.y) };
                dl->AddPolyline(outline, static_cast<int>(std::size(outline)), ImGui::GetColorU32(ImGuiCol_Border),
                    ImDrawFlags_None, 1.0f);
            }
            // 밝은 책갈피 (바랜 금색 등)는 글자 · 바느질을 어둡게
            const ImVec4 c = ImGui::ColorConvertU32ToFloat4(def.color);
            const bool light = 0.299f * c.x + 0.587f * c.y + 0.114f * c.z > 0.6f;
            // 천 결: 양옆 바느질 선
            const ImU32 stitch = light ? IM_COL32(70, 45, 20, selected ? 70 : 45) : IM_COL32(255, 240, 210, selected ? 70 : 45);
            dl->AddLine(ImVec2(x0 + 3.0f, top.y), ImVec2(x0 + 3.0f, bodyBottom), stitch);
            dl->AddLine(ImVec2(x1 - 4.0f, top.y), ImVec2(x1 - 4.0f, bodyBottom), stitch);
            // 글자 (몸통 가운데)
            const ImVec2 ts = ImGui::CalcTextSize(def.label);
            dl->AddText(ImVec2(xm - ts.x * 0.5f, top.y + (bodyBottom - top.y - ts.y) * 0.5f + 1.0f),
                light ? IM_COL32(64, 40, 18, selected ? 255 : 220) : IM_COL32(248, 236, 210, selected ? 255 : 220), def.label);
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
        constexpr float kFacilityNoteHeight = 200.0f;   // 단계 · 지금 효과 · 다음 단계 · 조건 · 비용 · 버튼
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
                // 용병: 떠나기까지 남은 시간은 이름 바로 옆에, 아랫줄은 "용병"만 (오른쪽 끝은 관계 · 파티 표시 자리)
                std::string status = ShortStatus(camp, i, now);
                if (a.mercenary && a.state != AdventurerState::OnExpedition)
                {
                    const std::string leave = a.contracted ? "계약됨" : FormatDuration(a.leaveAt - now) + " 뒤 떠남";
                    dl->AddText(ImVec2(textX + ImGui::CalcTextSize(title.c_str()).x + 8.0f, textY),
                        ImGui::GetColorU32(ImGuiCol_TextDisabled), leave.c_str());
                    status = a.contracted ? "용병 · 다음 원정 1회" : "용병";
                }
                dl->AddText(ImVec2(textX, textY + lineH), ImGui::GetColorU32(ImGuiCol_TextDisabled), status.c_str());

                std::string tag;
                ImU32 tagColor = ImGui::GetColorU32(ImGuiCol_TextDisabled);
                if (hover >= 0 && hover != i)
                {
                    const RelationLevelDef& level = camp.GetData().relationLevels[camp.GetRelationLevel(hover, i)];
                    tag = level.partyBonus != 0 ? level.name + " · " + (level.partyBonus > 0 ? "+" : "") +
                        std::to_string(level.partyBonus) : level.name;
                    if (level.partyBonus > 0) tagColor = ImGui::GetColorU32(kGreen);
                    else if (level.minAffinity < 0) tagColor = ImGui::GetColorU32(kRed);   // 사이 나쁨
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

        // ─────────────────────────── 동료 모집 (표지판 · 게시판 쪽지) ───────────────────────────

        // ── 카드: 파티 칸처럼 둥근 양피지 칸. BeginCard ~ EndCard 사이에 내용을 넣는다 ──
        // 바탕은 내용 높이를 안 뒤에 그린다 (draw list 채널 0 = 바탕, 1 = 내용)
        struct Card
        {
            ImVec2 start;
            float width = 0.0f;
            float innerWidth = 0.0f;
            float Right() const { return start.x + width - 6.0f; }   // 안쪽 오른쪽 끝 (화면 x)
        };
        using PersonCard = Card;
        constexpr float kCardPad = 6.0f;
        constexpr float kCardFace = 32.0f;

        // width > 0: 그 폭 (두 줄로 늘어놓을 때). 아니면 남은 폭 전부
        Card BeginCard(float width = 0.0f)
        {
            Card card;
            card.start = ImGui::GetCursorScreenPos();
            card.width = width > 0.0f ? width : ImGui::GetContentRegionAvail().x;
            card.innerWidth = card.width - kCardPad * 2.0f;

            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->ChannelsSplit(2);
            dl->ChannelsSetCurrent(1);
            ImGui::SetCursorScreenPos(ImVec2(card.start.x + kCardPad, card.start.y + kCardPad));
            ImGui::BeginGroup();
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + card.innerWidth);
            return card;
        }

        // 오른쪽 위 버튼: 카드 내용을 다 넣은 뒤, EndCard 바로 앞에 (커서를 되돌리지 않는다 →
        // 되돌린 자리에 아무것도 안 넣으면 ImGui가 "SetCursorPos로 영역을 늘렸다"고 멈춘다). 누르면 true
        // rightOffset: 오른쪽 끝에서 비울 폭 (버튼 두 개를 나란히 둘 때)
        // row: 몇 번째 줄 (버튼을 세로로 쌓을 때). width > 0이면 그 폭의 버튼 (세로로 쌓은 버튼끼리 폭을 맞춘다)
        bool CardButton(const Card& card, const char* label, bool enabled, const char* tip, float rightOffset = 0.0f,
            int row = 0, float width = 0.0f)
        {
            const float w = width > 0.0f ? width : SmallButtonWidth(label);
            const float rowH = ImGui::GetTextLineHeight() + ImGui::GetStyle().ItemSpacing.y;
            ImGui::SetCursorScreenPos(ImVec2(card.start.x + card.width - kCardPad - rightOffset - w,
                card.start.y + kCardPad + static_cast<float>(row) * rowH));
            ImGui::BeginDisabled(!enabled);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(ImGui::GetStyle().FramePadding.x, 0.0f));   // SmallButton과 같은 높이
            const bool pressed = ImGui::Button(label, ImVec2(w, 0.0f));
            ImGui::PopStyleVar();
            ImGui::EndDisabled();
            if (!enabled && tip && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", tip);
            return pressed;
        }

        // 바탕 · 테두리를 그리고 카드 아래로. 돌려주는 값 = 카드의 오른쪽 아래 (마우스 판정용)
        // minHeight: 카드의 최소 높이 (나란히 놓은 카드끼리 높이를 맞출 때)
        ImVec2 EndCard(const Card& card, ImU32 border, ImU32 fill = IM_COL32(222, 204, 164, 255), float minHeight = 0.0f)
        {
            ImGui::PopTextWrapPos();
            ImGui::EndGroup();
            const float bottom = std::max(ImGui::GetItemRectMax().y + kCardPad, card.start.y + minHeight);

            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->ChannelsSetCurrent(0);
            const ImVec2 p1(card.start.x + card.width, bottom);
            dl->AddRectFilled(card.start, p1, fill, 4.0f);
            dl->AddRect(card.start, p1, border, 4.0f);
            dl->ChannelsMerge();

            ImGui::SetCursorScreenPos(ImVec2(card.start.x, bottom));
            ImGui::Dummy(ImVec2(card.width, 4.0f));   // 카드 사이 틈
            return p1;
        }

        // 사람 카드: 얼굴 | 이름 (직업) / 능력치 / 특성.
        // BeginPersonCard ~ EndPersonCard 사이에 줄을 더 넣을 수 있다 (용병 계약 버튼 등)
        // rightWidth = 오른쪽 위에 둘 버튼 자리 (이름 줄이 그 앞에서 흐르게)
        // nameTag = 이름 줄 오른쪽 끝에 붙는 짧은 글 (흐르지 않는다. 용병의 "3분 뒤 떠남" 등)
        PersonCard BeginPersonCard(const GameData& data, const Adventurer& person, const Portrait* portrait,
            const std::string& subtitle, float rightWidth, const std::string& nameTag = {})
        {
            const PersonCard card = BeginCard();
            ImDrawList* dl = ImGui::GetWindowDrawList();

            // 얼굴 (마우스를 올리면 직업 설명)
            const JobDef* job = data.FindJob(person.job);
            DrawFace(dl, portrait, ImGui::GetCursorScreenPos(), kCardFace, false, person.name);
            ImGui::Dummy(ImVec2(kCardFace, kCardFace));
            if (job && !job->description.empty() && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", job->description.c_str());
            ImGui::SameLine(0.0f, 8.0f);

            ImGui::BeginGroup();
            const float textW = card.innerWidth - kCardFace - 8.0f;
            const float lineH = ImGui::GetTextLineHeight();
            const std::string title = person.name + " (" + (job ? job->name : std::string("?")) + ")";
            ImVec2 pos = ImGui::GetCursorScreenPos();
            float nameW = textW - rightWidth;
            if (!nameTag.empty())
            {
                const float tagW = ImGui::CalcTextSize(nameTag.c_str()).x;
                nameW -= tagW + 8.0f;
                dl->AddText(ImVec2(pos.x + textW - rightWidth - tagW, pos.y), ImGui::GetColorU32(ImGuiCol_TextDisabled),
                    nameTag.c_str());
            }
            MarqueeText(dl, pos, std::max(1.0f, nameW), ImGui::GetColorU32(kGold), title);
            ImGui::Dummy(ImVec2(textW, lineH));
            pos = ImGui::GetCursorScreenPos();
            MarqueeText(dl, pos, textW, ImGui::GetColorU32(ImGuiCol_TextDisabled),
                subtitle.empty() ? StatsText(person.stats) : subtitle);
            ImGui::Dummy(ImVec2(textW, lineH));
            ImGui::EndGroup();

            if (!person.traits.empty()) DrawTraitTags(data, person);
            return card;
        }

        bool PersonCardButton(const PersonCard& card, const char* label, bool enabled, const char* tip)
        {
            return CardButton(card, label, enabled, tip);
        }

        void EndPersonCard(const PersonCard& card, ImU32 border)
        {
            EndCard(card, border);
        }

        // 작은 제목 + 오른쪽 끝에 회색 글
        void SectionTitle(const char* title, const std::string& right = {})
        {
            ImGui::TextColored(kGold, "%s", title);
            if (!right.empty())
            {
                SameLineRight(ImGui::CalcTextSize(right.c_str()).x);
                ImGui::TextDisabled("%s", right.c_str());
            }
        }

        // ── 꼬리표: 작은 둥근 칸 안의 글 ([힘+2] [금화 30]). 줄 끝에 닿으면 다음 줄로 ──
        struct ChipStyle
        {
            ImU32 text;
            ImU32 fill;
            ImU32 border;
        };

        ChipStyle PlainChip()
        {
            return { ImGui::GetColorU32(ImGuiCol_Text), IM_COL32(150, 110, 60, 45), IM_COL32(120, 85, 45, 170) };
        }

        ChipStyle DimChip()
        {
            return { ImGui::GetColorU32(ImGuiCol_TextDisabled), IM_COL32(150, 110, 60, 20), IM_COL32(120, 85, 45, 90) };
        }

        // 잉크 색 꼬리표 (초록 = 좋아짐, 빨강 = 모자람 · 나빠짐, 금 = 장착 중)
        ChipStyle InkChip(const ImVec4& ink)
        {
            const ImU32 color = ImGui::GetColorU32(ink);
            return { color, ImGui::GetColorU32(ImVec4(ink.x, ink.y, ink.z, 0.12f)), ImGui::GetColorU32(ImVec4(ink.x, ink.y, ink.z, 0.65f)) };
        }

        // 꼬리표를 한 줄로 늘어놓는다. right = 넘으면 줄을 바꿀 화면 x
        class ChipFlow
        {
        public:
            explicit ChipFlow(float right) : m_right(right) {}

            // 꼬리표 하나. 마우스가 올라가 있으면 true (툴팁은 부른 쪽이)
            bool Add(const std::string& text, const ChipStyle& style)
            {
                constexpr float kGap = 4.0f;
                const ImVec2 pad(5.0f, 1.0f);
                const ImVec2 textSize = ImGui::CalcTextSize(text.c_str());
                const ImVec2 size(textSize.x + pad.x * 2.0f, textSize.y + pad.y * 2.0f);
                if (m_count > 0 && m_lastRight + kGap + size.x <= m_right) ImGui::SameLine(0.0f, kGap);

                const ImVec2 min = ImGui::GetCursorScreenPos();
                const ImVec2 max(min.x + size.x, min.y + size.y);
                ImGui::Dummy(size);   // 자리 + 마우스 판정
                ImDrawList* dl = ImGui::GetWindowDrawList();
                dl->AddRectFilled(min, max, style.fill, 3.0f);
                dl->AddRect(min, max, style.border, 3.0f);
                dl->AddText(ImVec2(min.x + pad.x, min.y + pad.y), style.text, text.c_str());

                m_lastRight = max.x;
                ++m_count;
                return ImGui::IsItemHovered();
            }

            bool Empty() const { return m_count == 0; }

        private:
            float m_right = 0.0f;
            float m_lastRight = 0.0f;
            int m_count = 0;
        };

        std::string SignedNumber(int value)
        {
            return (value > 0 ? "+" : "") + std::to_string(value);
        }

        // 능력치 보너스 꼬리표: [힘+2] [활력-1]. 0은 빼고, 다 0이면 [효과 없음]
        void BonusChips(ChipFlow& flow, const Stats& bonus)
        {
            bool any = false;
            for (int s = 0; s < kStatCount; ++s)
            {
                const StatType type = static_cast<StatType>(s);
                const int value = bonus.Get(type);
                if (value == 0) continue;
                any = true;
                flow.Add(std::string(GetStatName(type)) + SignedNumber(value), InkChip(value > 0 ? kGreen : kRed));
            }
            if (!any) flow.Add("효과 없음", DimChip());
        }

        // 비용 꼬리표: [금화 30] [광석 5]. 모자란 자원은 빨간 잉크, 마우스를 올리면 가진 양
        void CostChips(ChipFlow& flow, const ResourceBag& cost, const ResourceBag& have)
        {
            for (int r = 0; r < kResourceCount; ++r)
            {
                const Resource resource = static_cast<Resource>(r);
                const int need = cost[resource];
                if (need <= 0) continue;
                const bool lacking = have[resource] < need;
                if (flow.Add(std::string(GetResourceName(resource)) + " " + std::to_string(need),
                    lacking ? InkChip(kRed) : PlainChip()))
                {
                    ImGui::SetTooltip("%s: 가진 것 %d / 필요 %d", GetResourceName(resource), have[resource], need);
                }
            }
            if (flow.Empty()) flow.Add("무료", DimChip());
        }

        // ─────────────────────────── 페이지: 장비 ───────────────────────────
        // 원정 탭처럼 반으로 나눈다 (양쪽이 따로 스크롤)
        // 왼쪽: 고른 사람 (이름 · 능력치 꼬리표 · 장착 칸 3개, 세로) → 아래에 인원 목록 (눌러서 고르기)
        // 오른쪽: [전체][무기][방어구][장신구] → 장비 카드 (그림 | 이름 · 등급 / 보너스 · 보유 / 비용 + [제작][장착])
        // 장비 카드에 마우스를 올리면 능력치 꼬리표에 바뀔 값(+1 / -1)이 뜨고, 들어갈 장착 칸에 금테가 둘린다

        // 장비를 쓰는 사람인가 (용병은 자기 짐만 들고 다닌다)
        bool UsesEquipment(const Camp& camp, int index)
        {
            return !camp.GetAdventurer(index).mercenary;
        }

        // 모험가를 골랐다 → 카메라를 그 사람에게 (Game이), 머리 위에 접힌 쪽지 탭을 연다.
        // 지난번에 저절로 연 쪽지가 아직 접힌 채면 닫는다 (고를 때마다 탭이 쌓이지 않게. 펼치거나 고정했으면 둔다)
        void PeekAdventurer(const Camp& camp, CampPanelState& state, int index, PanelAction& action)
        {
            action.focusAdventurer = index;
            const int noteId = AdventurerNoteId(index);
            if (state.autoNote >= 0 && state.autoNote != noteId)
            {
                const auto it = state.noteOptions.find(state.autoNote);
                const bool untouched = it == state.noteOptions.end() || (it->second.folded && !it->second.pinned);
                if (untouched) std::erase(state.openNotes, state.autoNote);
                state.autoNote = -1;
            }
            if (camp.GetAdventurer(index).state == AdventurerState::OnExpedition) return;   // 화면에 없다 → 쪽지도 없다
            if (std::find(state.openNotes.begin(), state.openNotes.end(), noteId) != state.openNotes.end()) return;   // 이미 열려 있음
            state.openNotes.push_back(noteId);
            state.noteOptions[noteId].folded = true;
            state.autoNote = noteId;
        }

        // 인원: 얼굴 격자. 눌러서 고른다 (고른 사람 = 금테, 원정 중 = 흐리게).
        // 이름 · 상태는 마우스를 올리면. 아이템을 얼굴 위에 놓으면 그 사람 가방으로
        // kFace = 얼굴 크기, singleRow = 줄을 바꾸지 않고 한 줄로 (가로 스크롤 영역 안에서)
        void DrawEquipRoster(const Camp& camp, CampPanelState& state, TimeSec now, PanelAction& action,
            const std::vector<Portrait>& portraits, float kFace = 40.0f, bool singleRow = false)
        {
            constexpr float kGap = 4.0f;
            const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
            float lastRight = 0.0f;
            bool first = true;
            for (int i = 0; i < camp.GetAdventurerCount(); ++i)
            {
                if (!UsesEquipment(camp, i)) continue;
                if (!first && (singleRow || lastRight + kGap + kFace <= right)) ImGui::SameLine(0.0f, kGap);
                first = false;

                const Adventurer& a = camp.GetAdventurer(i);
                ImGui::PushID(i);
                if (ImGui::InvisibleButton("face", ImVec2(kFace, kFace)))
                {
                    state.selectedAdventurer = i;
                    PeekAdventurer(camp, state, i, action);
                }
                const ImVec2 p0 = ImGui::GetItemRectMin();
                const ImVec2 p1 = ImGui::GetItemRectMax();
                lastRight = p1.x;
                const bool hovered = ImGui::IsItemHovered();

                ImDrawList* dl = ImGui::GetWindowDrawList();
                DrawFace(dl, i < static_cast<int>(portraits.size()) ? &portraits[i] : nullptr, p0, kFace,
                    a.state == AdventurerState::OnExpedition, a.name);
                if (state.selectedAdventurer == i)
                    dl->AddRect(p0, p1, ImGui::GetColorU32(kGold), 3.0f, 0, 2.0f);
                else if (hovered)
                    dl->AddRect(p0, p1, IM_COL32(90, 64, 40, 255), 3.0f, 0, 2.0f);

                if (hovered && !DraggedSlot()) AdventurerTooltip(camp, i, now);
                if (ImGui::BeginDragDropTarget())
                {
                    DropOnAdventurer(camp, i, action);
                    ImGui::EndDragDropTarget();
                }
                ImGui::PopID();
            }
        }

        // 지난 프레임에 마우스가 올라가 있던 장비를 끼면 능력치가 얼마나 바뀌나 (끼고 있는 것과 같으면 전부 0)
        std::array<int, kStatCount> EquipPreviewDelta(const Camp& camp, int adventurer, int equipment)
        {
            std::array<int, kStatCount> delta{};
            const std::vector<EquipmentDef>& defs = camp.GetData().equipment;
            if (equipment < 0 || equipment >= static_cast<int>(defs.size())) return delta;

            const EquipmentDef& next = defs[equipment];
            const ItemStack current = camp.GetSlot(SlotRef::Equip(adventurer, static_cast<int>(next.slot)));
            if (current.item == equipment) return delta;
            for (int s = 0; s < kStatCount; ++s)
            {
                const StatType type = static_cast<StatType>(s);
                delta[s] = next.bonus.Get(type) - (current.IsEmpty() ? 0 : defs[current.item].bonus.Get(type));
            }
            return delta;
        }

        // 아이템 설명 카드: 이름 (등급 색) · 등급 · 칸 · 개수 / 보너스 꼬리표
        // compareWith: "{이름}에게 끼우면" 바뀔 능력치 꼬리표 + 지금 낀 것
        void ItemTooltipBody(const Camp& camp, int item, int count, int compareWith)
        {
            const GameData& data = camp.GetData();
            const std::vector<EquipmentDef>& defs = data.equipment;
            constexpr float kTipWidth = 220.0f;

            // 전리품: 이름 · 귀한 정도 / 설명 / 팔면 금화 / 재료로 쓰는 장비
            if (data.IsLootItem(item))
            {
                const LootItemDef& loot = data.GetLootItem(item);
                ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(TierColor(loot.rarity)));
                ImGui::TextUnformatted(loot.name.c_str());
                ImGui::PopStyleColor();
                ImGui::SameLine();
                if (count > 1) ImGui::TextDisabled("%s · 전리품 · %d개", RarityName(loot.rarity), count);
                else ImGui::TextDisabled("%s · 전리품", RarityName(loot.rarity));
                if (!loot.description.empty())
                {
                    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + kTipWidth);
                    ImGui::TextUnformatted(loot.description.c_str());
                    ImGui::PopTextWrapPos();
                }
                {
                    ChipFlow flow(ImGui::GetCursorScreenPos().x + kTipWidth);
                    flow.Add("판매가 금화 " + std::to_string(loot.price), InkChip(kGold));
                    if (count > 1) flow.Add(std::to_string(count) + "개 금화 " + std::to_string(loot.price * count), PlainChip());
                }
                std::string uses;
                const int lootIndex = item - kLootItemBase;
                for (const EquipmentDef& e : defs)
                {
                    for (const auto& [l, n] : e.itemCost)
                    {
                        if (l == lootIndex) { uses += (uses.empty() ? "" : ", ") + e.name; break; }
                    }
                }
                if (!uses.empty())
                {
                    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + kTipWidth);
                    ImGui::TextDisabled("재료: %s", uses.c_str());
                    ImGui::PopTextWrapPos();
                }
                return;
            }

            if (item < 0 || item >= static_cast<int>(defs.size())) return;
            const EquipmentDef& def = defs[item];

            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(TierColor(def.tier)));
            ImGui::TextUnformatted(def.name.c_str());
            ImGui::PopStyleColor();
            ImGui::SameLine();
            if (count > 1) ImGui::TextDisabled("%s · %s · %d개", TierName(def.tier), SlotName(def.slot), count);
            else ImGui::TextDisabled("%s · %s", TierName(def.tier), SlotName(def.slot));
            {
                ChipFlow flow(ImGui::GetCursorScreenPos().x + kTipWidth);
                BonusChips(flow, def.bonus);
            }
            {
                ChipFlow flow(ImGui::GetCursorScreenPos().x + kTipWidth);
                flow.Add("판매가 금화 " + std::to_string(def.sellPrice), InkChip(kGold));
                if (count > 1) flow.Add(std::to_string(count) + "개 금화 " + std::to_string(def.sellPrice * count), PlainChip());
            }

            if (compareWith < 0 || compareWith >= camp.GetAdventurerCount()) return;
            const Adventurer& who = camp.GetAdventurer(compareWith);
            if (who.mercenary) return;
            const ItemStack current = camp.GetSlot(SlotRef::Equip(compareWith, static_cast<int>(def.slot)));
            ImGui::Separator();
            if (current.item == item)
            {
                ImGui::TextDisabled("%s", FillToken("{이름이} 끼고 있는 것과 같아요", "이름", who.name).c_str());
                return;
            }
            ImGui::Text("%s에게 끼우면", who.name.c_str());
            {
                const std::array<int, kStatCount> delta = EquipPreviewDelta(camp, compareWith, item);
                ChipFlow flow(ImGui::GetCursorScreenPos().x + kTipWidth);
                for (int s = 0; s < kStatCount; ++s)
                {
                    if (delta[s] == 0) continue;
                    flow.Add(std::string(GetStatName(static_cast<StatType>(s))) + " " + SignedNumber(delta[s]),
                        InkChip(delta[s] > 0 ? kGreen : kRed));
                }
                if (flow.Empty()) flow.Add("변화 없음", DimChip());
            }
            if (!current.IsEmpty())
            {
                ImGui::TextDisabled("지금: ");
                ImGui::SameLine(0.0f, 0.0f);
                ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(TierColor(defs[current.item].tier)));
                ImGui::TextUnformatted(defs[current.item].name.c_str());
                ImGui::PopStyleColor();
            }        }

        // 능력치 꼬리표: [힘 5] [요령 3 +1] … (delta = 미리보기로 바뀔 값, 0이면 그냥)
        void DrawStatChips(const Camp& camp, int index, const std::array<int, kStatCount>& delta = {})
        {
            const Stats stats = camp.GetEffectiveStats(index);
            ChipFlow flow(ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x);
            for (int s = 0; s < kStatCount; ++s)
            {
                const StatType type = static_cast<StatType>(s);
                std::string text = std::string(GetStatName(type)) + " " + std::to_string(stats.Get(type));
                if (delta[s] != 0) text += " " + SignedNumber(delta[s]);
                flow.Add(text, delta[s] > 0 ? InkChip(kGreen) : delta[s] < 0 ? InkChip(kRed) : PlainChip());
            }
        }

        // 장착 칸 3개, 세로로 한 칸씩: [칸] 무기 · 이름 / 보너스. 오른쪽 클릭 = 해제 (큰 책 · 모험가 쪽지가 같이 쓴다)
        // previewSlot: 금테를 두를 칸 (-1 = 없음)
        void DrawEquipSlotList(const Camp& camp, const PanelArt& art, int index, PanelAction& action, int previewSlot = -1)
        {
            const std::vector<EquipmentDef>& defs = camp.GetData().equipment;
            const bool away = camp.GetAdventurer(index).state == AdventurerState::OnExpedition;
            const float lineH = ImGui::GetTextLineHeight();
            const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
            for (int s = 0; s < kEquipSlotCount; ++s)
            {
                const SlotRef ref = SlotRef::Equip(index, s);
                const ItemStack stack = camp.GetSlot(ref);
                ItemSlot(camp, art, ref, action, SlotName(static_cast<EquipSlot>(s)));
                const ImVec2 p0 = ImGui::GetItemRectMin();
                const ImVec2 p1 = ImGui::GetItemRectMax();
                if (!away && !stack.IsEmpty() && ImGui::IsItemClicked(ImGuiMouseButton_Right))   // 오른쪽 클릭 = 해제
                {
                    action.unequipSlot = s;
                    action.adventurerIndex = index;
                }
                ImDrawList* dl = ImGui::GetWindowDrawList();
                if (s == previewSlot)
                    dl->AddRect(ImVec2(p0.x - 2.0f, p0.y - 2.0f), ImVec2(p1.x + 2.0f, p1.y + 2.0f), ImGui::GetColorU32(kGold), 4.0f, 0, 2.0f);

                // 칸 오른쪽: 칸 이름 · 장비 이름 (등급 색) / 보너스
                const float textX = p1.x + 8.0f;
                const float textW = right - textX;
                const float textY = p0.y + (kSlotSize - lineH * 2.0f) * 0.5f;
                const char* slotName = SlotName(static_cast<EquipSlot>(s));
                dl->AddText(ImVec2(textX, textY), ImGui::GetColorU32(ImGuiCol_TextDisabled), slotName);
                const float nameX = textX + ImGui::CalcTextSize(slotName).x + 8.0f;
                if (stack.IsEmpty())
                {
                    dl->AddText(ImVec2(nameX, textY), IM_COL32(140, 118, 88, 255), "비어 있음");
                }
                else
                {
                    const EquipmentDef& worn = defs[stack.item];
                    MarqueeText(dl, ImVec2(nameX, textY), right - nameX, TierColor(worn.tier), worn.name);
                    MarqueeText(dl, ImVec2(textX, textY + lineH), textW, ImGui::GetColorU32(ImGuiCol_TextDisabled),
                        BonusText(worn.bonus));
                }
            }
        }

        // 고른 사람: [큰 얼굴] | 이름 (직업) ... 상태 / 능력치 꼬리표 (미리보기 값 포함) → 장착 칸 3개
        void DrawEquippedSection(const Camp& camp, const PanelArt& art, const CampPanelState& state, TimeSec now, PanelAction& action,
            const std::vector<Portrait>& portraits)
        {
            constexpr float kBigFace = 64.0f;
            const int selected = state.selectedAdventurer;
            const Adventurer& adventurer = camp.GetAdventurer(selected);
            const JobDef* job = camp.GetData().FindJob(adventurer.job);
            const bool away = adventurer.state == AdventurerState::OnExpedition;
            const std::vector<EquipmentDef>& defs = camp.GetData().equipment;

            // ── 머리글: 큰 얼굴 | 이름 · 상태 / 능력치 ──
            {
                const ImVec2 facePos = ImGui::GetCursorScreenPos();
                DrawFace(ImGui::GetWindowDrawList(), selected < static_cast<int>(portraits.size()) ? &portraits[selected] : nullptr,
                    facePos, kBigFace, false, adventurer.name);
                ImGui::Dummy(ImVec2(kBigFace, kBigFace));
                if (job && !job->description.empty() && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", job->description.c_str());
                ImGui::SameLine(0.0f, 8.0f);

                ImGui::BeginGroup();
                SectionTitle((adventurer.name + " (" + (job ? job->name : std::string("?")) + ")").c_str(),
                    ShortStatus(camp, selected, now));
                DrawStatChips(camp, selected, EquipPreviewDelta(camp, selected, state.hoverEquipment));
                ImGui::EndGroup();
            }
            if (away) TextDisabledWrapped("원정 중이라 장비를 바꿀 수 없어요.");
            ImGui::Spacing();

            // ── 장착 칸 3개 (고르려는 장비가 들어갈 칸에 금테) ──
            const int previewSlot = state.hoverEquipment >= 0 && state.hoverEquipment < static_cast<int>(defs.size())
                ? static_cast<int>(defs[state.hoverEquipment].slot) : -1;
            DrawEquipSlotList(camp, art, selected, action, previewSlot);
        }

        // 지금 이 장비를 끼고 있는 사람 수
        int CountWearers(const Camp& camp, int equipmentIndex)
        {
            const EquipmentDef& def = camp.GetData().equipment[equipmentIndex];
            int wearers = 0;
            for (int a = 0; a < camp.GetAdventurerCount(); ++a)
            {
                if (camp.GetSlot(SlotRef::Equip(a, static_cast<int>(def.slot))).item == equipmentIndex) ++wearers;
            }
            return wearers;
        }

        // [제작]이 안 될 때 이유 (되면 nullptr)
        const char* CraftBlockReason(const Camp& camp, int equipmentIndex)
        {
            if (camp.CanCraft(equipmentIndex)) return nullptr;
            if (!camp.GetInventory().Covers(camp.GetData().equipment[equipmentIndex].cost)) return "자원이 모자라요";
            if (!camp.HasCraftItems(equipmentIndex)) return "창고에 재료 아이템이 모자라요";
            return "창고에 빈 칸이 없어요";
        }

        // 제작 목록의 작은 카드 (폭 width): 그림 | 이름 · 등급 · 칸 / 보너스 · 보유 + [제작]
        // 카드를 누르면 오른쪽 상세에 띄운다 (selected = 지금 띄운 것 → 금테). 눌렸으면 true
        bool DrawEquipmentCard(const Camp& camp, const PanelArt& art, int equipmentIndex, float width, bool selected, PanelAction& action)
        {
            const EquipmentDef& def = camp.GetData().equipment[equipmentIndex];
            const int stock = camp.GetEquipmentStock(equipmentIndex);
            const int wearers = CountWearers(camp, equipmentIndex);
            const float spacing = ImGui::GetStyle().ItemSpacing.x;
            const float buttonsW = SmallButtonWidth("제작");

            ImGui::PushID(equipmentIndex);
            const Card card = BeginCard(width);
            ImDrawList* dl = ImGui::GetWindowDrawList();

            // 그림
            const ImVec2 icon = ImGui::GetCursorScreenPos();
            DrawItemIcon(art, dl, def, icon, ImVec2(icon.x + kCardFace, icon.y + kCardFace));
            ImGui::Dummy(ImVec2(kCardFace, kCardFace));
            ImGui::SameLine(0.0f, 8.0f);

            ImGui::BeginGroup();
            // 이름 (등급 색) · [등급] · 칸 — 버튼 자리 앞에서 흐른다
            {
                const ImVec2 pos = ImGui::GetCursorScreenPos();
                const float nameW = card.Right() - pos.x - buttonsW - spacing;
                MarqueeText(dl, pos, nameW, TierColor(def.tier), def.name);
                const float nameTextW = ImGui::CalcTextSize(def.name.c_str()).x;
                if (nameTextW + spacing < nameW)   // 자리가 남으면 뒤에 흐리게 등급 · 칸
                {
                    const std::string sub = std::string(TierName(def.tier)) + " " + SlotName(def.slot);
                    dl->PushClipRect(pos, ImVec2(pos.x + nameW, pos.y + ImGui::GetTextLineHeight()), true);
                    dl->AddText(ImVec2(pos.x + nameTextW + spacing, pos.y), ImGui::GetColorU32(ImGuiCol_TextDisabled), sub.c_str());
                    dl->PopClipRect();
                }
                ImGui::Dummy(ImVec2(std::max(1.0f, nameW), ImGui::GetTextLineHeight()));
            }
            // 꼬리표는 오른쪽 버튼 줄 앞까지
            const float chipsRight = card.Right() - buttonsW - spacing;
            // 보너스 · 보유 · 착용
            {
                ChipFlow flow(chipsRight);
                BonusChips(flow, def.bonus);
                flow.Add("보유 " + std::to_string(stock), stock > 0 ? PlainChip() : DimChip());
                if (wearers > 0) flow.Add("착용 " + std::to_string(wearers) + "명", InkChip(kGold));
            }
            ImGui::EndGroup();

            const char* blocked = CraftBlockReason(camp, equipmentIndex);
            if (CardButton(card, "제작", blocked == nullptr, blocked ? blocked : "")) action.craftEquipment = equipmentIndex;

            // 테두리: 띄운 것 = 금색 굵게, 아니면 등급 색 · 바탕: 띄운 것은 조금 밝게
            const ImVec2 cardMax = EndCard(card, selected ? ImGui::GetColorU32(kGold) : TierColor(def.tier),
                selected ? IM_COL32(236, 222, 188, 255) : IM_COL32(222, 204, 164, 255), kCardFace + kCardPad * 2.0f);
            if (selected)
            {
                ImGui::GetWindowDrawList()->AddRect(card.start, cardMax, ImGui::GetColorU32(kGold), 4.0f, 0, 2.5f);
            }
            const bool clicked = ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(card.start, cardMax) &&
                ImGui::IsMouseClicked(ImGuiMouseButton_Left);
            ImGui::PopID();
            return clicked;
        }

        // 설명 글 상자 (높이 boxH): 넘치면 잠깐 멈췄다가 초당 15px로 위로 흐르고, 끝에서 잠깐 멈춘 뒤 처음으로
        void DrawScrollingText(const char* id, const std::string& text, float boxH, double startedAt)
        {
            constexpr float kSpeed = 15.0f;   // px / 초
            constexpr float kHold = 2.0f;     // 처음 · 끝에서 멈추는 초
            ImGui::BeginChild(id, ImVec2(0.0f, boxH), ImGuiChildFlags_None,
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextUnformatted(text.c_str());
            ImGui::PopTextWrapPos();
            const float overflow = ImGui::GetScrollMaxY();
            if (overflow > 0.0f)
            {
                const float travel = overflow / kSpeed;
                const float cycle = kHold + travel + kHold;
                const float t = std::fmod(static_cast<float>(ImGui::GetTime() - startedAt), cycle);
                ImGui::SetScrollY(std::clamp((t - kHold) * kSpeed, 0.0f, overflow));
            }
            ImGui::EndChild();
        }

        // 제작 상세 (오른쪽): [큰 그림] | 이름 · 등급 · 칸 / 보너스 / 보유 · 착용 → 설명 (흐름) → 재료 → 아래에 [제작]
        void DrawCraftDetail(const Camp& camp, const PanelArt& art, const CampPanelState& state, int equipmentIndex, PanelAction& action)
        {
            constexpr float kBigIcon = 64.0f;
            const EquipmentDef& def = camp.GetData().equipment[equipmentIndex];
            const int stock = camp.GetEquipmentStock(equipmentIndex);
            const int wearers = CountWearers(camp, equipmentIndex);
            ImDrawList* dl = ImGui::GetWindowDrawList();

            // ── 머리: 큰 그림 | 이름 · 등급 · 칸 / 보너스 / 보유 · 착용 ──
            const ImVec2 icon = ImGui::GetCursorScreenPos();
            DrawItemIcon(art, dl, def, icon, ImVec2(icon.x + kBigIcon, icon.y + kBigIcon));
            dl->AddRect(icon, ImVec2(icon.x + kBigIcon, icon.y + kBigIcon), TierColor(def.tier), 3.0f, 0, 2.0f);
            ImGui::Dummy(ImVec2(kBigIcon, kBigIcon));
            ImGui::SameLine(0.0f, 10.0f);
            ImGui::BeginGroup();
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(TierColor(def.tier)));
            ImGui::TextUnformatted(def.name.c_str());
            ImGui::PopStyleColor();
            ImGui::SameLine();
            ImGui::TextDisabled("%s %s", TierName(def.tier), SlotName(def.slot));
            const float right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
            {
                ChipFlow flow(right);
                BonusChips(flow, def.bonus);
            }
            {
                ChipFlow flow(right);
                flow.Add("보유 " + std::to_string(stock), stock > 0 ? PlainChip() : DimChip());
                if (wearers > 0) flow.Add("착용 " + std::to_string(wearers) + "명", InkChip(kGold));
            }
            ImGui::EndGroup();

            // ── 설명: 남은 높이에서 재료 · 버튼 자리를 빼고 ──
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();
            const float lineH = ImGui::GetTextLineHeightWithSpacing();
            const float frameH = ImGui::GetFrameHeight();
            const float footerH = lineH * 3.0f + frameH + ImGui::GetStyle().ItemSpacing.y * 4.0f;   // 구분선 · 재료 · 이유 · 버튼
            const float descH = std::max(lineH * 2.0f, ImGui::GetContentRegionAvail().y - footerH);
            if (!def.description.empty())
                DrawScrollingText("craftDesc", def.description, descH, state.craftSelectedAt);
            else
                ImGui::Dummy(ImVec2(0.0f, descH));

            // ── 재료 ──
            ImGui::Separator();
            ImGui::Spacing();
            ImGui::TextColored(kGold, "재료");
            ImGui::SameLine();
            {
                ChipFlow flow(right);
                CostChips(flow, def.cost, camp.GetInventory());
                for (const auto& [loot, need] : def.itemCost)   // 전리품 재료 (창고에 있는 것만 센다)
                {
                    const LootItemDef& item = camp.GetData().lootItems[loot];
                    const int have = camp.GetEquipmentStock(kLootItemBase + loot);
                    if (flow.Add(item.name + " " + std::to_string(need), have < need ? InkChip(kRed) : InkChip(ImGui::ColorConvertU32ToFloat4(TierColor(item.rarity)))))
                        ImGui::SetTooltip("%s: 창고에 %d / 필요 %d", item.name.c_str(), have, need);
                }
            }
            const char* blocked = CraftBlockReason(camp, equipmentIndex);
            if (blocked) ImGui::TextColored(kRed, "%s", blocked);

            // ── [제작]: 맨 아래 ──
            const float bottom = ImGui::GetWindowPos().y + ImGui::GetWindowContentRegionMax().y;
            if (ImGui::GetCursorScreenPos().y < bottom - frameH)
                ImGui::SetCursorScreenPos(ImVec2(ImGui::GetCursorScreenPos().x, bottom - frameH));
            ImGui::BeginDisabled(blocked != nullptr);
            if (ImGui::Button("제작", ImVec2(-FLT_MIN, 0.0f))) action.craftEquipment = equipmentIndex;
            ImGui::EndDisabled();
        }

        // 제작 탭: 만들기만 한다 (장착은 [창고] 탭에서). 모험가 없이 장비 카드를 두 줄로
        void DrawEquipmentPage(const Camp& camp, const PanelArt& art, CampPanelState& state, PanelAction& action)
        {
            const float spacing = ImGui::GetStyle().ItemSpacing.x;

            // ── 고르기: [전체][무기][방어구][장신구] ........ 창고 n / m칸 ──
            const char* filters[] = { "전체", "무기", "방어구", "장신구" };
            for (int k = 0; k < static_cast<int>(std::size(filters)); ++k)
            {
                if (k > 0) ImGui::SameLine(0.0f, 4.0f);
                const bool on = state.equipFilter == k - 1;
                if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
                if (ImGui::SmallButton(filters[k])) state.equipFilter = k - 1;
                if (on) ImGui::PopStyleColor();
            }
            {
                const std::vector<ItemStack>& storage = camp.GetStorage();
                const int used = static_cast<int>(std::count_if(storage.begin(), storage.end(),
                    [](const ItemStack& s) { return !s.IsEmpty(); }));
                const std::string text = "창고 " + std::to_string(used) + " / " + std::to_string(storage.size()) + "칸";
                const float textW = ImGui::CalcTextSize(text.c_str()).x;
                const float buttonsRight = ImGui::GetItemRectMax().x;   // 마지막 필터 버튼
                const float right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
                if (buttonsRight + spacing + textW <= right) SameLineRight(textW);   // 좁으면 다음 줄에
                if (used >= static_cast<int>(storage.size())) ImGui::TextColored(kRed, "%s", text.c_str());
                else ImGui::TextDisabled("%s", text.c_str());
            }
            ImGui::Spacing();

            const std::vector<EquipmentDef>& defs = camp.GetData().equipment;
            if (defs.empty()) return;

            // 고른 장비가 필터에 걸려 안 보이면 보이는 첫 장비로
            auto visible = [&](int i) { return state.equipFilter < 0 || static_cast<int>(defs[i].slot) == state.equipFilter; };
            if (state.craftSelected < 0 || state.craftSelected >= static_cast<int>(defs.size()) || !visible(state.craftSelected))
            {
                for (int i = 0; i < static_cast<int>(defs.size()); ++i)
                {
                    if (visible(i)) { state.craftSelected = i; state.craftSelectedAt = ImGui::GetTime(); break; }
                }
            }

            const float leftW = std::floor((ImGui::GetContentRegionAvail().x - spacing) * 0.48f);

            // ── 왼쪽: 작은 카드 목록 (따로 스크롤). 누르면 오른쪽에 띄운다 ──
            ImGui::BeginChild("equipList", ImVec2(leftW, 0.0f));
            for (int i = 0; i < static_cast<int>(defs.size()); ++i)
            {
                if (!visible(i)) continue;
                if (DrawEquipmentCard(camp, art, i, 0.0f, i == state.craftSelected, action) && i != state.craftSelected)
                {
                    state.craftSelected = i;
                    state.craftSelectedAt = ImGui::GetTime();   // 설명은 처음부터 흐른다
                }
            }
            ImGui::EndChild();

            // ── 오른쪽: 고른 장비 상세 ──
            ImGui::SameLine();
            ImGui::BeginChild("craftDetail", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders,
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            if (visible(state.craftSelected)) DrawCraftDetail(camp, art, state, state.craftSelected, action);
            ImGui::EndChild();
        }

        // ─────────────────────────── 페이지: 건설 ───────────────────────────
        // 위 (서 있음): 캠프 단계 카드 (■■□ · 설명 · 다음 단계 비용 + [성장]) → 지금 효과 타일 5개
        // 아래 (따로 스크롤): 시설 카드 두 줄 (그림 | 이름 / 효과 / 상태 · 비용 + [짓기] 또는 [보기])
        // 순서: 지을 수 있는 것 → 지은 것 → 잠긴 것

        // 단계 칸: ■■□ (filled / total). 글 한 줄 높이
        void DrawPips(int filled, int total)
        {
            const float lineH = ImGui::GetTextLineHeight();
            const float box = lineH - 4.0f;
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const ImVec2 p = ImGui::GetCursorScreenPos();
            for (int i = 0; i < total; ++i)
            {
                const ImVec2 p0(p.x + static_cast<float>(i) * (box + 3.0f), p.y + 2.0f);
                const ImVec2 p1(p0.x + box, p0.y + box);
                if (i < filled) dl->AddRectFilled(p0, p1, ImGui::GetColorU32(kGold), 2.0f);
                dl->AddRect(p0, p1, IM_COL32(140, 104, 64, 255), 2.0f);
            }
            ImGui::Dummy(ImVec2(static_cast<float>(total) * (box + 3.0f), lineH));
        }

        // 건물 그림을 box 칸 안에 비율 그대로 (바닥에 붙여서). 그림이 없으면 이름 첫 글자
        void DrawArtFit(ImDrawList* dl, const Portrait* art, ImVec2 p0, float box, bool dim, const std::string& name)
        {
            const ImVec2 p1(p0.x + box, p0.y + box);
            dl->AddRectFilled(p0, p1, IM_COL32(205, 184, 142, 255), 3.0f);
            if (art && art->texture && art->src.w > 0.0f && art->src.h > 0.0f)
            {
                float tw = 1.0f;
                float th = 1.0f;
                SDL_GetTextureSize(art->texture, &tw, &th);
                const SDL_FRect& s = art->src;
                float scale = std::min((box - 4.0f) / s.w, (box - 4.0f) / s.h);
                if (scale >= 1.0f) scale = std::floor(scale);   // 도트가 고르게 (정수 배)
                const float w = s.w * scale;
                const float h = s.h * scale;
                const ImVec2 a0(std::floor(p0.x + (box - w) * 0.5f), std::floor(p1.y - 2.0f - h));
                const ImU32 col = IM_COL32(255, 255, 255, dim ? 110 : 255);
                const ImGuiPlatformIO& io = ImGui::GetPlatformIO();   // 도트 그대로 (DrawFace와 같은 이유)
                if (io.DrawCallback_SetSamplerNearest) dl->AddCallback(io.DrawCallback_SetSamplerNearest, nullptr);
                dl->AddImage(static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(art->texture)), a0, ImVec2(a0.x + w, a0.y + h),
                    ImVec2(s.x / tw, s.y / th), ImVec2((s.x + s.w) / tw, (s.y + s.h) / th), col);
                if (io.DrawCallback_SetSamplerLinear) dl->AddCallback(io.DrawCallback_SetSamplerLinear, nullptr);
            }
            else
            {
                const std::string glyph = FirstGlyph(name);
                const ImVec2 gs = ImGui::CalcTextSize(glyph.c_str());
                dl->AddText(ImVec2(std::floor((p0.x + p1.x - gs.x) * 0.5f), std::floor((p0.y + p1.y - gs.y) * 0.5f)),
                    IM_COL32(90, 64, 40, dim ? 120 : 255), glyph.c_str());
            }
            dl->AddRect(p0, p1, IM_COL32(140, 104, 64, 255), 3.0f);
        }

        // 캠프 단계 카드
        void DrawCampStageCard(const Camp& camp, PanelAction& action)
        {
            const std::vector<CampStageDef>& stages = camp.GetData().campStages;
            const int stage = camp.GetCampStage();
            const int count = static_cast<int>(stages.size());
            const bool hasNext = stage + 1 < count;

            const Card card = BeginCard();
            ImGui::TextColored(kGold, "%s", stages[stage].name.c_str());
            ImGui::SameLine();
            DrawPips(stage + 1, count);
            ImGui::SameLine();
            ImGui::TextDisabled("캠프 %d / %d단계", stage + 1, count);
            if (!stages[stage].description.empty()) TextDisabledWrapped("%s", stages[stage].description.c_str());

            if (hasNext)
            {
                const CampStageDef& next = stages[stage + 1];
                ImGui::TextUnformatted("다음 단계");
                ImGui::SameLine();
                ImGui::TextColored(kGold, "%s", next.name.c_str());
                ChipFlow flow(card.Right());
                CostChips(flow, next.upgradeCost, camp.GetInventory());

                const char* tip = camp.GetInventory().Covers(next.upgradeCost) ? "아직 올릴 수 없어요" : "자원이 모자라요";
                if (CardButton(card, "성장", camp.CanUpgradeCamp(), tip)) action.upgradeCamp = true;
            }
            else
            {
                ImGui::TextColored(kGold, "최고 단계예요.");
            }
            EndCard(card, ImGui::GetColorU32(kGold));
        }

        // 값 타일 (큰 값 / 작은 이름). active = false면 값을 흐리게. tip은 마우스를 올리면 (nullptr = 없음)
        struct ValueTile
        {
            std::string value;
            bool active;
            const char* label;
            const char* tip;
        };

        void DrawValueTiles(const std::vector<ValueTile>& tiles);

        // 지금 효과: 타일 5개
        void DrawEffectTiles(const Camp& camp)
        {
            const int roll = camp.GetFacilityBonus(FacilityEffect::RollBonus);
            const int faster = camp.GetFacilityBonus(FacilityEffect::DurationReductionPercent);
            const int gold = camp.GetFacilityBonus(FacilityEffect::GoldBonusPercent);
            DrawValueTiles({
                { "+" + std::to_string(roll), roll > 0, "판정", "원정 중 사건 판정에 더해져요" },
                { "-" + std::to_string(faster) + "%", faster > 0, "원정 시간", "원정에 걸리는 시간이 줄어요" },
                { "+" + std::to_string(gold) + "%", gold > 0, "금화", "원정에서 얻는 금화가 늘어요" },
                { std::to_string(camp.GetMaxExpeditions()), true, "동시 원정", "한 번에 보낼 수 있는 원정 수" },
                { std::to_string(camp.GetAdventurerCapacity()) + "명", true, "인원 한도", "캠프에 머물 수 있는 정식 동료 수" },
            });
        }

        void DrawValueTiles(const std::vector<ValueTile>& tiles)
        {
            const int kCount = static_cast<int>(tiles.size());
            if (kCount == 0) return;
            constexpr float kGap = 4.0f;
            const float lineH = ImGui::GetTextLineHeight();
            const ImVec2 start = ImGui::GetCursorScreenPos();
            const float tileW = std::floor((ImGui::GetContentRegionAvail().x - kGap * (kCount - 1)) / kCount);
            const float tileH = lineH * 2.0f + 8.0f;
            ImDrawList* dl = ImGui::GetWindowDrawList();
            for (int k = 0; k < kCount; ++k)
            {
                if (k > 0) ImGui::SameLine();
                ImGui::SetCursorScreenPos(ImVec2(start.x + static_cast<float>(k) * (tileW + kGap), start.y));
                ImGui::PushID(k);
                ImGui::InvisibleButton("tile", ImVec2(tileW, tileH));
                ImGui::PopID();
                const ImVec2 p0 = ImGui::GetItemRectMin();
                const ImVec2 p1 = ImGui::GetItemRectMax();
                dl->AddRectFilled(p0, p1, IM_COL32(214, 194, 152, 255), 3.0f);
                dl->AddRect(p0, p1, IM_COL32(140, 104, 64, 200), 3.0f);

                const ValueTile& tile = tiles[k];
                const ImVec2 vs = ImGui::CalcTextSize(tile.value.c_str());
                dl->AddText(ImVec2(std::floor((p0.x + p1.x - vs.x) * 0.5f), p0.y + 4.0f),
                    tile.active ? ImGui::GetColorU32(kGold) : ImGui::GetColorU32(ImGuiCol_TextDisabled), tile.value.c_str());
                const ImVec2 ls = ImGui::CalcTextSize(tile.label);
                MarqueeText(dl, ImVec2(std::floor(p0.x + std::max(2.0f, (tileW - ls.x) * 0.5f)), p0.y + 4.0f + lineH), tileW - 4.0f,
                    ImGui::GetColorU32(ImGuiCol_TextDisabled), tile.label);
                if (tile.tip && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tile.tip);
            }
        }

        constexpr float kFacilityArt = 48.0f;

        // 시설 카드 하나 (폭 width)
        void DrawFacilityCard(const Camp& camp, CampPanelState& state, int index, const Portrait* art, float width,
            PanelAction& action)
        {
            const FacilityDef& def = camp.GetData().facilities[index];
            const std::vector<CampStageDef>& stages = camp.GetData().campStages;
            const bool built = camp.IsBuilt(index);
            const bool unlocked = camp.IsFacilityUnlocked(index);
            const int level = std::max(1, camp.GetFacilityLevel(index));
            const int maxLevel = camp.GetFacilityMaxLevel(index);
            const float spacing = ImGui::GetStyle().ItemSpacing.x;
            const float lineH = ImGui::GetTextLineHeight();
            const char* buttonLabel = built ? "보기" : unlocked ? "짓기" : nullptr;
            const float buttonW = buttonLabel ? SmallButtonWidth(buttonLabel) + spacing : 0.0f;

            ImGui::PushID(index);
            const Card card = BeginCard(width);
            ImDrawList* dl = ImGui::GetWindowDrawList();

            // 그림
            DrawArtFit(dl, art, ImGui::GetCursorScreenPos(), kFacilityArt, !built, def.name);
            ImGui::Dummy(ImVec2(kFacilityArt, kFacilityArt));
            ImGui::SameLine(0.0f, 8.0f);

            ImGui::BeginGroup();
            // 이름 (지은 것 = 금, 잠긴 것 = 흐리게)
            {
                const ImVec2 pos = ImGui::GetCursorScreenPos();
                const float nameW = card.Right() - pos.x - buttonW;
                const ImU32 ink = built ? ImGui::GetColorU32(kGold)
                    : ImGui::GetColorU32(unlocked ? ImGuiCol_Text : ImGuiCol_TextDisabled);
                MarqueeText(dl, pos, nameW, ink, def.name);
                ImGui::Dummy(ImVec2(std::max(1.0f, nameW), lineH));
            }
            // 효과 (지금 단계, 안 지었으면 1단계)
            {
                const ImVec2 pos = ImGui::GetCursorScreenPos();
                const float textW = card.Right() - pos.x;
                MarqueeText(dl, pos, textW, ImGui::GetColorU32(ImGuiCol_TextDisabled), camp.GetFacilityLevelText(index, level));
                ImGui::Dummy(ImVec2(std::max(1.0f, textW), lineH));
            }
            // 상태 또는 비용
            {
                ChipFlow flow(card.Right());
                if (built)
                {
                    flow.Add(maxLevel > 1 ? "지음 · " + std::to_string(level) + " / " + std::to_string(maxLevel) + "단계" : "지음",
                        InkChip(kGreen));
                    if (camp.CanUpgradeFacility(index))
                    {
                        if (flow.Add("올릴 수 있어요", InkChip(kGold))) ImGui::SetTooltip("[보기]를 눌러 쪽지에서 업그레이드");
                    }
                }
                else if (!unlocked)
                {
                    flow.Add("잠김 · [" + stages[def.requiredStage].name + "] 단계부터", DimChip());
                }
                else
                {
                    CostChips(flow, def.cost, camp.GetInventory());
                }
            }
            ImGui::EndGroup();

            if (built)
            {
                if (CardButton(card, "보기", true, nullptr))   // 그 건물의 쪽지 (업그레이드는 쪽지에서)
                {
                    if (std::find(state.openNotes.begin(), state.openNotes.end(), index) == state.openNotes.end())
                        ToggleNote(state, index);
                    else
                        state.focusNote = index;
                }
            }
            else if (unlocked)
            {
                if (CardButton(card, "짓기", camp.CanBuild(index), "자원이 모자라요")) action.buildFacility = index;
            }

            ImU32 border = IM_COL32(140, 104, 64, 255);                  // 지을 수 있지만 자원이 모자람
            ImU32 fill = IM_COL32(222, 204, 164, 255);
            if (built) border = IM_COL32(86, 128, 76, 255);              // 지음: 초록
            else if (camp.CanBuild(index)) border = ImGui::GetColorU32(kGold);   // 지금 지을 수 있음: 금
            else if (!unlocked)                                          // 잠김: 흐리게
            {
                border = IM_COL32(140, 104, 64, 110);
                fill = IM_COL32(214, 196, 158, 200);
            }
            EndCard(card, border, fill, kFacilityArt + kCardPad * 2.0f);
            ImGui::PopID();
        }

        void DrawBuildPage(const Camp& camp, CampPanelState& state, PanelAction& action, const std::vector<Portrait>& buildingArt)
        {
            DrawCampStageCard(camp, action);
            DrawEffectTiles(camp);
            ImGui::Spacing();

            // 순서: 지을 수 있는 것 → 지은 것 → 잠긴 것 (같은 묶음 안에서는 데이터 순서)
            const int total = static_cast<int>(camp.GetData().facilities.size());
            std::vector<int> order(total);
            for (int i = 0; i < total; ++i) order[i] = i;
            const auto group = [&](int i) { return camp.IsBuilt(i) ? 1 : camp.IsFacilityUnlocked(i) ? 0 : 2; };
            std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return group(a) < group(b); });
            const int builtCount = static_cast<int>(std::count_if(order.begin(), order.end(), [&](int i) { return camp.IsBuilt(i); }));
            SectionTitle("시설", "지음 " + std::to_string(builtCount) + " / " + std::to_string(total));

            // ── 시설 카드: 두 줄, 따로 스크롤 ──
            ImGui::BeginChild("facilities", ImVec2(0.0f, 0.0f));
            const float gap = ImGui::GetStyle().ItemSpacing.x;
            const float x0 = ImGui::GetCursorScreenPos().x;
            const float colW = std::floor((ImGui::GetContentRegionAvail().x - gap) * 0.5f);
            float rowTop = ImGui::GetCursorScreenPos().y;
            float rowBottom = rowTop;
            for (int k = 0; k < total; ++k)
            {
                const int col = k % 2;
                if (col == 0 && k > 0) rowTop = rowBottom;
                ImGui::SetCursorScreenPos(ImVec2(x0 + static_cast<float>(col) * (colW + gap), rowTop));
                const int i = order[k];
                DrawFacilityCard(camp, state, i, i < static_cast<int>(buildingArt.size()) ? &buildingArt[i] : nullptr, colW, action);
                rowBottom = std::max(rowBottom, ImGui::GetCursorScreenPos().y);
            }
            ImGui::SetCursorScreenPos(ImVec2(x0, rowBottom));
            ImGui::Dummy(ImVec2(0.0f, 0.0f));
            ImGui::EndChild();
        }

        // ─────────────────────────── 페이지: 소지품 · 창고 (큰 책 [기록]) ───────────────────────────
        // 장비 탭처럼 둘로 나눈다 (양쪽이 따로 스크롤)
        // 왼쪽: 얼굴 한 줄 (가로 스크롤, 눌러서 고르기 · 위에 놓으면 그 사람 가방으로)
        //       → 이름 (직업) · 상태 / 능력치 → 장착 칸 3개 (세로) → 가방 n / 6칸
        // 오른쪽: 자원 타일 → 캠프 창고 n / m칸 [정리] → [전체][무기][방어구][장신구] (나머지를 흐리게) → 창고 칸

        void DrawInventoryPage(const Camp& camp, const PanelArt& art, CampPanelState& state, TimeSec now, PanelAction& action,
            const std::vector<Portrait>& portraits)
        {
            // 고른 사람이 장비를 못 쓰면(용병) 쓸 수 있는 첫 사람으로
            ClampSelectedAdventurer(camp, state);
            if (!UsesEquipment(camp, state.selectedAdventurer))
            {
                for (int i = 0; i < camp.GetAdventurerCount(); ++i)
                {
                    if (UsesEquipment(camp, i)) { state.selectedAdventurer = i; break; }
                }
            }
            const bool hasUser = UsesEquipment(camp, state.selectedAdventurer);
            const int compareWith = hasUser ? state.selectedAdventurer : -1;
            const float spacing = ImGui::GetStyle().ItemSpacing.x;
            const float leftW = std::floor((ImGui::GetContentRegionAvail().x - spacing) * 0.42f);
            int hoveredItem = -1;   // 이번 프레임에 마우스가 올라간 아이템 (가방 · 창고) → 다음 프레임 미리보기

            // ── 왼쪽: 모험가 소지품 ──
            ImGui::BeginChild("invLeft", ImVec2(leftW, 0.0f), ImGuiChildFlags_Borders);
            {
                constexpr float kStripFace = 32.0f;
                const float stripH = kStripFace + ImGui::GetStyle().ScrollbarSize + 4.0f;
                ImGui::BeginChild("invRoster", ImVec2(0.0f, stripH), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
                DrawEquipRoster(camp, state, now, action, portraits, kStripFace, true);
                ImGui::EndChild();
            }
            ImGui::Separator();
            ImGui::BeginChild("invGear", ImVec2(0.0f, 0.0f));
            if (!hasUser)
            {
                TextDisabledWrapped("장비를 쓸 수 있는 동료가 없어요.");
            }
            else
            {
                // 큰 얼굴 · 이름 · 능력치 (창고 · 가방 아이템에 마우스를 올리면 바뀔 값) → 장착 칸 3개 (들어갈 칸에 금테)
                DrawEquippedSection(camp, art, state, now, action, portraits);
                ImGui::Spacing();

                // 가방 n / 6칸 ...... [창고로 (n)] → 칸 (쪽지와 같은 다중 선택 · 오른쪽 클릭 · 두 번 클릭)
                const int selected = state.selectedAdventurer;
                const GridEvents bag = DrawBagSection(camp, art, state, selected, action, FitColumns(), state.storageFilter);
                if (bag.hovered >= 0) hoveredItem = camp.GetSlot(SlotRef::Bag(selected, bag.hovered)).item;
            }
            ImGui::EndChild();
            ImGui::EndChild();

            // ── 오른쪽: 자원 · 캠프 창고 ──
            ImGui::SameLine();
            ImGui::BeginChild("invRight", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
            {
                const ResourceBag& inventory = camp.GetInventory();
                std::vector<ValueTile> tiles;
                for (int r = 0; r < kResourceCount; ++r)
                {
                    const Resource resource = static_cast<Resource>(r);
                    tiles.push_back({ std::to_string(inventory[resource]), inventory[resource] > 0, GetResourceName(resource), nullptr });
                }
                DrawValueTiles(tiles);
            }
            ImGui::Spacing();

            // 캠프 창고 n / m칸 ........ [정리]
            const std::vector<ItemStack>& storage = camp.GetStorage();
            const int used = static_cast<int>(std::count_if(storage.begin(), storage.end(),
                [](const ItemStack& s) { return !s.IsEmpty(); }));
            ImGui::TextColored(kGold, "캠프 창고");
            ImGui::SameLine();
            if (used >= static_cast<int>(storage.size())) ImGui::TextColored(kRed, "%d / %d칸", used, static_cast<int>(storage.size()));
            else ImGui::TextDisabled("%d / %d칸", used, static_cast<int>(storage.size()));
            SameLineRight(SmallButtonWidth("정리"));
            ImGui::BeginDisabled(used == 0);
            if (ImGui::SmallButton("정리")) action.sortStorage = true;
            ImGui::EndDisabled();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip("같은 것끼리 합치고, 무기, 방어구, 장신구, 전리품 순서로, 좋은 것부터 앞으로");

            // 고르기: 고른 종류만 또렷하게 (창고 · 가방 모두). 마지막 = 전리품 (kLootFilter)
            static_assert(kLootFilter == 3, "고르기 버튼 순서와 맞출 것");
            const char* filters[] = { "전체", "무기", "방어구", "장신구", "전리품" };
            for (int k = 0; k < static_cast<int>(std::size(filters)); ++k)
            {
                if (k > 0) ImGui::SameLine(0.0f, 4.0f);
                const bool on = state.storageFilter == k - 1;
                if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
                if (ImGui::SmallButton(filters[k])) state.storageFilter = k - 1;
                if (on) ImGui::PopStyleColor();
            }

            // 쪽 넘김 [1][2][3] (고르기 줄 오른쪽 끝, 두 쪽 이상일 때). 아이템을 끈 채 올려 두면 그 쪽으로 넘어간다
            const int pages = camp.GetStoragePageCount();
            state.storagePage = std::clamp(state.storagePage, 0, pages - 1);
            if (pages > 1)
            {
                const float buttonW = ImGui::GetFrameHeight();
                SameLineRight(pages * buttonW + (pages - 1) * 4.0f);
                for (int p = 0; p < pages; ++p)
                {
                    if (p > 0) ImGui::SameLine(0.0f, 4.0f);
                    const bool on = state.storagePage == p;
                    // 그 쪽에 든 칸 수 (꽉 찼으면 빨간 글씨)
                    int filled = 0;
                    for (int i = p * kStorageSlotCount; i < (p + 1) * kStorageSlotCount && i < static_cast<int>(storage.size()); ++i)
                        if (!storage[i].IsEmpty()) ++filled;
                    if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
                    if (filled >= kStorageSlotCount) ImGui::PushStyleColor(ImGuiCol_Text, kRed);
                    ImGui::PushID(p);
                    if (ImGui::Button(std::to_string(p + 1).c_str(), ImVec2(buttonW, 0.0f))) state.storagePage = p;
                    ImGui::PopID();
                    if (filled >= kStorageSlotCount) ImGui::PopStyleColor();
                    if (on) ImGui::PopStyleColor();
                    // 끌고 가다 쪽 단추 위에 올리면 그 쪽을 연다 (다른 쪽으로 옮기기)
                    if (ImGui::GetDragDropPayload() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem))
                        state.storagePage = p;
                    else if (ImGui::IsItemHovered()) ImGui::SetTooltip("%d / %d칸", filled, kStorageSlotCount);
                }
            }

            // 창고 칸: 지금 쪽의 24칸 (남은 높이에서 아래 팔기 자리를 뺀 만큼, 따로 스크롤) → 아래에 폭 가득 팔기 자리
            const float sellH = 40.0f;
            const float gridH = std::max(kSlotSize, ImGui::GetContentRegionAvail().y - sellH - ImGui::GetStyle().ItemSpacing.y);
            ImGui::BeginChild("storageGrid", ImVec2(0.0f, gridH));
            const int first = state.storagePage * kStorageSlotCount;
            const int pageCount = std::clamp(static_cast<int>(storage.size()) - first, 0, kStorageSlotCount);
            const GridEvents grid = ItemGrid(camp, art, pageCount, [first](int i) { return SlotRef::Storage(first + i); },
                action, FitColumns(), state.storageFilter, compareWith);
            if (grid.hovered >= 0) hoveredItem = storage[first + grid.hovered].item;
            if (grid.doubleClicked >= 0) QuickEquip(camp, SlotRef::Storage(first + grid.doubleClicked), compareWith, action);
            ImGui::EndChild();
            DrawSellZone(camp, action, sellH);
            ImGui::EndChild();
            // 다음 프레임: 능력치 꼬리표에 바뀔 값 · 들어갈 장착 칸에 금테 (장비만)
            state.hoverEquipment = camp.GetData().IsEquipmentItem(hoveredItem) ? hoveredItem : -1;
        }

        void DrawRecruitPage(const Camp& camp, TimeSec now, PanelAction& action,
            const std::vector<Portrait>& portraits, const std::vector<Portrait>& jobPortraits)
        {
            const GameData& data = camp.GetData();
            const int count = camp.GetMemberCount();
            const int capacity = camp.GetAdventurerCapacity();
            const bool full = count >= capacity;
            const ImU32 border = IM_COL32(140, 104, 64, 255);

            // ── 인원: 칸 막대 (차 있는 칸 = 동료) ──
            {
                ImGui::Text("동료 %d / %d명", count, capacity);
                const float barW = ImGui::GetContentRegionAvail().x;
                const ImVec2 p0 = ImGui::GetCursorScreenPos();
                const float cellGap = 2.0f;
                const float cellW = (barW - cellGap * static_cast<float>(capacity - 1)) / static_cast<float>(std::max(1, capacity));
                ImDrawList* dl = ImGui::GetWindowDrawList();
                for (int k = 0; k < capacity; ++k)
                {
                    const ImVec2 c0(p0.x + static_cast<float>(k) * (cellW + cellGap), p0.y);
                    const ImVec2 c1(c0.x + cellW, c0.y + 6.0f);
                    dl->AddRectFilled(c0, c1, k < count ? IM_COL32(150, 110, 60, 255) : IM_COL32(205, 184, 142, 200), 1.0f);
                }
                ImGui::Dummy(ImVec2(barW, 6.0f));
                if (full) ImGui::TextColored(kRed, "자리가 없어요 · 숙소를 짓거나 올리면 늘어나요");
                ImGui::Spacing();
            }

            // ── 캠프에 와 있는 용병 (위에: 떠나기까지 시간이 정해져 있으니 먼저 보이게) ──
            bool anyMercenary = false;
            for (int i = 0; i < camp.GetAdventurerCount(); ++i)
            {
                const Adventurer& a = camp.GetAdventurer(i);
                if (!a.mercenary) continue;
                if (!anyMercenary) SectionTitle("용병", "계약하면 원정에 함께 가요");
                anyMercenary = true;
                ImGui::PushID(10000 + i);
                const Portrait* face = i < static_cast<int>(portraits.size()) ? &portraits[i] : nullptr;
                // 떠나기까지 남은 시간은 이름 옆에 (줄이 흐르지 않게), 둘째 줄은 능력치만
                const std::string tag = a.contracted ? "계약됨" : FormatDuration(a.leaveAt - now) + " 뒤 떠남";
                const PersonCard card = BeginPersonCard(data, a, face, StatsText(a.stats), 0.0f, tag);
                DrawMercenaryControls(camp, i, action);
                EndPersonCard(card, IM_COL32(150, 110, 40, 255));
                ImGui::PopID();
            }
            if (anyMercenary) ImGui::Spacing();

            // ── 찾아온 사람 (금화로 고용) ──
            SectionTitle("찾아온 사람", "새 얼굴까지 " + FormatDuration(camp.GetCandidatesRefreshAt() - now));
            const std::vector<Adventurer>& candidates = camp.GetCandidates();
            if (candidates.empty()) TextDisabledWrapped("지금은 찾아온 사람이 없어요.");

            const std::string hireLabel = "고용 · 금화 " + std::to_string(camp.GetHireCost());
            const char* hireTip = full ? "자리가 없어요" : "금화가 모자라요";
            for (int i = 0; i < static_cast<int>(candidates.size()); ++i)
            {
                const Adventurer& candidate = candidates[i];
                const Portrait* face = candidate.job >= 0 && candidate.job < static_cast<int>(jobPortraits.size())
                    ? &jobPortraits[candidate.job] : nullptr;
                ImGui::PushID(i);
                const PersonCard card = BeginPersonCard(data, candidate, face, {}, SmallButtonWidth(hireLabel.c_str()) + 6.0f);
                if (PersonCardButton(card, hireLabel.c_str(), camp.CanHire(i), hireTip)) action.hireCandidate = i;
                EndPersonCard(card, border);
                ImGui::PopID();
            }

            const std::string rerollLabel = "다른 사람 찾기 (금화 " + std::to_string(camp.GetRerollCost()) + ")";
            ImGui::BeginDisabled(!camp.CanRerollCandidates());
            if (ImGui::Button(rerollLabel.c_str(), ImVec2(-FLT_MIN, 0.0f))) action.rerollCandidates = true;
            ImGui::EndDisabled();
        }

        void DrawExpeditionBookPage(const Camp& camp, CampPanelState& state, TimeSec now, PanelAction& action,
            const std::vector<Portrait>& portraits)
        {
            SanitizeExpeditionState(camp, state);
            if (camp.IsBossDefeated())
            {
                ImGui::TextColored(kGold, "◆ 용을 쓰러뜨렸다! 캠프에 전설이 시작되었다.");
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

        // 건물 쪽지: 단계 · 지금 효과 · 다음 단계(효과 · 조건 · 비용) + [업그레이드]
        void DrawFacilityUpgrade(const Camp& camp, int facilityIndex, PanelAction& action)
        {
            const std::vector<CampStageDef>& stages = camp.GetData().campStages;
            const int level = camp.GetFacilityLevel(facilityIndex);
            const int maxLevel = camp.GetFacilityMaxLevel(facilityIndex);

            // 단계: ■■□ 2 / 3
            ImGui::TextDisabled("단계");
            ImGui::SameLine();
            {
                const float box = ImGui::GetTextLineHeight() - 4.0f;
                ImDrawList* dl = ImGui::GetWindowDrawList();
                ImVec2 p = ImGui::GetCursorScreenPos();
                p.y += 2.0f;
                for (int i = 0; i < maxLevel; ++i)
                {
                    const ImVec2 p0(p.x + i * (box + 3.0f), p.y);
                    const ImVec2 p1(p0.x + box, p0.y + box);
                    if (i < level) dl->AddRectFilled(p0, p1, ImGui::GetColorU32(kGold), 2.0f);
                    dl->AddRect(p0, p1, IM_COL32(140, 104, 64, 255), 2.0f);
                }
                ImGui::Dummy(ImVec2(maxLevel * (box + 3.0f), box));
                ImGui::SameLine();
                ImGui::TextDisabled("%d / %d", level, maxLevel);
            }
            ImGui::Text("지금 효과: %s", camp.GetFacilityLevelText(facilityIndex, level).c_str());
            ImGui::Separator();

            const FacilityLevelDef* next = camp.GetNextFacilityLevel(facilityIndex);
            if (!next)
            {
                ImGui::TextColored(kGold, "최고 단계예요.");
                return;
            }

            ImGui::Text("다음 단계 (%d)", level + 1);
            ImGui::TextColored(kGreen, "%s", camp.GetFacilityLevelText(facilityIndex, level + 1).c_str());
            if (camp.GetCampStage() < next->requiredStage)
            {
                TextDisabledWrapped("캠프가 [%s] 단계가 되면 올릴 수 있어요.", stages[next->requiredStage].name.c_str());
            }
            ImGui::Text("비용: %s", next->cost.Describe().c_str());
            ImGui::Spacing();
            ImGui::BeginDisabled(!camp.CanUpgradeFacility(facilityIndex));
            if (ImGui::Button("업그레이드", ImVec2(-FLT_MIN, 0.0f))) action.upgradeFacility = facilityIndex;
            ImGui::EndDisabled();
        }

        constexpr float kAdventurerNoteHeight = 340.0f;   // 얼굴 · 능력치 + 특성 + 쪽 고르기 + 장착 3(세로) + 가방 6칸
        constexpr float kNoteTabWidth = 150.0f;           // 접힌 쪽지 = 작은 탭
        constexpr float kNoteTabHeight = 26.0f;
        constexpr float kNoteTabGap = 4.0f;               // 같은 가장자리에 쌓인 탭 사이

        // 쪽지 제목 (탭 · 머리줄)
        std::string NoteTitle(const Camp& camp, int noteId)
        {
            if (IsRelicShelfNote(noteId)) return "유물 진열대";
            if (IsNoticeBoardNote(noteId)) return NoticeBoardName(camp);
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

            ImGui::BeginChild("page", ImVec2(0.0f, 0.0f));
            DrawFacilityUpgrade(camp, facilityIndex, action);
            ImGui::EndChild();
            return action;
        }

        // 표지판 · 게시판 쪽지: 동료 모집 (따라온 사람 · 용병 · 모집 후보)
        PanelAction DrawNoticeBoardNote(const Camp& camp, CampPanelState& state, TimeSec now, const NoteFrame& frame,
            const std::vector<Portrait>& portraits, const std::vector<Portrait>& jobPortraits)
        {
            PanelAction action;
            DrawParchmentBackground();
            const std::string title = NoticeBoardName(camp);
            DrawNoteHeader(state, kNoticeBoardNoteId, frame, title, "동료 모집", action);
            ImGui::Separator();

            ImGui::BeginChild("page", ImVec2(0.0f, 0.0f));
            DrawRecruitPage(camp, now, action, portraits, jobPortraits);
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
        // [작별] 작은 버튼 → 확인 창 (되돌릴 수 없으니 한 번 더 묻는다). 못 하면 꺼 두고 까닭을 마우스에
        void DrawFarewellButton(const Camp& camp, int adventurerIndex, PanelAction& action)
        {
            const Adventurer& a = camp.GetAdventurer(adventurerIndex);
            const FarewellBlock block = camp.GetFarewellBlock(adventurerIndex);
            const char* label = "작별";
            SameLineRight(SmallButtonWidth(label));
            ImGui::BeginDisabled(block != FarewellBlock::None);
            if (ImGui::SmallButton(label)) ImGui::OpenPopup("farewell");
            ImGui::EndDisabled();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            {
                const char* why = nullptr;
                switch (block)
                {
                case FarewellBlock::None:         why = "캠프를 떠나보낸다"; break;
                case FarewellBlock::Away:         why = "원정에서 돌아온 뒤에 할 수 있어요"; break;
                case FarewellBlock::UnsortedLoot: why = "전리품 주머니부터 정리해 주세요"; break;
                case FarewellBlock::Contracted:   why = "계약한 원정을 마친 뒤에 할 수 있어요"; break;
                case FarewellBlock::LastMember:   why = "마지막 동료는 떠나보낼 수 없어요"; break;
                case FarewellBlock::StorageFull:  why = "창고에 짐을 둘 자리가 없어요"; break;
                }
                if (why) ImGui::SetTooltip("%s", why);
            }

            if (ImGui::BeginPopup("farewell"))
            {
                ImGui::TextColored(kGold, "%s", FillToken("{이름과} 작별할까요?", "이름", a.name).c_str());
                if (a.mercenary)
                {
                    ImGui::TextDisabled("용병은 자기 짐만 챙겨 떠나요.");
                }
                else
                {
                    ImGui::TextDisabled("장비와 가방의 짐은 창고에 두고 가요.");
                    ImGui::TextDisabled("쌓아 온 관계도 사라지고, 되돌릴 수 없어요.");
                }
                ImGui::Spacing();
                ImGui::PushStyleColor(ImGuiCol_Text, kRed);
                if (ImGui::Button("떠나보내기"))
                {
                    action.farewellAdventurer = adventurerIndex;
                    ImGui::CloseCurrentPopup();
                }
                ImGui::PopStyleColor();
                ImGui::SameLine();
                if (ImGui::Button("그만두기")) ImGui::CloseCurrentPopup();
                ImGui::EndPopup();
            }
        }

        // ── 관계 쪽: 사람마다 카드 (얼굴 | 이름 ...... 관계 단계 · 보너스 / 친밀도 막대) ──

        // 친밀도 막대 (양피지 색). fraction 0~1, 가운데에 overlay 글
        void DrawAffinityBar(float width, float fraction, const std::string& overlay, ImU32 fillColor)
        {
            const float h = ImGui::GetTextLineHeight();
            const ImVec2 p0 = ImGui::GetCursorScreenPos();
            const ImVec2 p1(p0.x + width, p0.y + h);
            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled(p0, p1, IM_COL32(205, 184, 142, 255), 3.0f);
            const float fillW = std::floor(width * std::clamp(fraction, 0.0f, 1.0f));
            if (fillW > 0.0f) dl->AddRectFilled(p0, ImVec2(p0.x + fillW, p1.y), fillColor, 3.0f);
            dl->AddRect(p0, p1, IM_COL32(140, 104, 64, 255), 3.0f);
            const ImVec2 ts = ImGui::CalcTextSize(overlay.c_str());
            dl->AddText(ImVec2(std::floor(p0.x + (width - ts.x) * 0.5f), p0.y), IM_COL32(60, 40, 24, 255), overlay.c_str());
            ImGui::Dummy(ImVec2(width, h));
        }

        void DrawRelationCards(const Camp& camp, int index, const std::vector<Portrait>& portraits)
        {
            const std::vector<RelationLevelDef>& levels = camp.GetData().relationLevels;
            std::vector<int> others;
            for (int b = 0; b < camp.GetAdventurerCount(); ++b)
            {
                if (b != index) others.push_back(b);
            }
            if (others.empty())
            {
                TextDisabledWrapped("아직 캠프에 다른 동료가 없어요.");
                return;
            }
            std::stable_sort(others.begin(), others.end(), [&](int x, int y)
                { return camp.GetAffinity(index, x) > camp.GetAffinity(index, y); });

            // 맨 위: 가장 가까운 사람 (보너스가 있을 때만)
            {
                const RelationLevelDef& best = levels[camp.GetRelationLevel(index, others.front())];
                if (best.partyBonus > 0)
                {
                    ImGui::TextColored(kGreen, "가장 가까운 사람: %s · 함께 가면 판정 +%d",
                        camp.GetAdventurer(others.front()).name.c_str(), best.partyBonus);
                }
            }

            for (int b : others)
            {
                const Adventurer& other = camp.GetAdventurer(b);
                const int value = camp.GetAffinity(index, b);
                const int level = camp.GetRelationLevel(index, b);
                const RelationLevelDef& def = levels[level];
                const bool isMax = level + 1 >= static_cast<int>(levels.size());
                const bool isBad = def.minAffinity < 0;   // 낯선 사이보다 아래 (서먹함 · 앙숙 · 원수)
                const ImVec4 tagColor = def.partyBonus > 0 ? kGreen : (isBad ? kRed : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));

                ImGui::PushID(b);
                const Card card = BeginCard();
                ImDrawList* dl = ImGui::GetWindowDrawList();
                DrawFace(dl, b < static_cast<int>(portraits.size()) ? &portraits[b] : nullptr, ImGui::GetCursorScreenPos(),
                    kCardFace, other.state == AdventurerState::OnExpedition, other.name);
                ImGui::Dummy(ImVec2(kCardFace, kCardFace));
                ImGui::SameLine(0.0f, 8.0f);

                ImGui::BeginGroup();
                // 이름 ............ 관계 단계 (· +n)
                {
                    const float lineH = ImGui::GetTextLineHeight();
                    const ImVec2 pos = ImGui::GetCursorScreenPos();
                    const std::string tag = def.partyBonus != 0
                        ? def.name + " · " + (def.partyBonus > 0 ? "+" : "") + std::to_string(def.partyBonus) : def.name;
                    const float tagW = ImGui::CalcTextSize(tag.c_str()).x;
                    dl->AddText(ImVec2(card.Right() - tagW, pos.y), ImGui::GetColorU32(tagColor), tag.c_str());
                    MarqueeText(dl, pos, card.Right() - tagW - 8.0f - pos.x, ImGui::GetColorU32(ImGuiCol_Text), other.name);
                    ImGui::Dummy(ImVec2(std::max(1.0f, card.Right() - pos.x), lineH));
                }
                // 친밀도 막대 (다음 단계까지)
                {
                    const float barW = std::max(1.0f, card.Right() - ImGui::GetCursorScreenPos().x);
                    const ImU32 fill = def.partyBonus > 0 ? IM_COL32(120, 160, 96, 255)
                                     : (isBad ? IM_COL32(178, 92, 70, 255) : IM_COL32(196, 150, 72, 255));
                    if (isMax)
                    {
                        DrawAffinityBar(barW, 1.0f, "최고 · " + std::to_string(value), fill);
                    }
                    else
                    {
                        const int from = def.minAffinity;
                        const int to = levels[level + 1].minAffinity;
                        DrawAffinityBar(barW, static_cast<float>(value - from) / static_cast<float>(std::max(1, to - from)),
                            std::to_string(value) + " / " + std::to_string(to), fill);
                    }
                }
                ImGui::EndGroup();

                const ImVec2 cardMax = EndCard(card, def.partyBonus > 0 ? IM_COL32(86, 128, 76, 255)
                                                   : (isBad ? IM_COL32(150, 70, 56, 255) : IM_COL32(140, 104, 64, 255)));
                if (ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(card.start, cardMax))
                {
                    ImGui::BeginTooltip();
                    ImGui::Text("%s와(과)의 관계: %s (친밀도 %d)", other.name.c_str(), def.name.c_str(), value);
                    if (def.partyBonus > 0) ImGui::TextColored(kGreen, "같은 파티면 판정 +%d", def.partyBonus);
                    if (def.partyBonus < 0) ImGui::TextColored(kRed, "같은 파티면 판정 %d", def.partyBonus);
                    if (def.fatiguePercent > 0) ImGui::TextColored(kRed, "같은 파티면 원정 피로 +%d%%", def.fatiguePercent);
                    if (!isMax)
                    {
                        const RelationLevelDef& next = levels[level + 1];
                        ImGui::TextDisabled("[%s]까지 친밀도 %d", next.name.c_str(), next.minAffinity - value);
                    }
                    // 궁합: 정확한 숫자 대신 느낌만 (결과가 정해진 게 아니라 기울기라서)
                    const int compat = camp.GetCompatibility(index, b);
                    const char* feel = compat >= 15 ? "성격이 잘 맞는 편" : compat >= 5 ? "성격이 조금 맞는 편"
                                     : compat > -5 ? "무난한 사이" : compat > -15 ? "성격이 조금 부딪히는 편" : "성격이 크게 부딪히는 편";
                    ImGui::TextColored(compat >= 5 ? kGreen : (compat <= -5 ? kRed : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled)),
                        "%s", feel);
                    ImGui::EndTooltip();
                }
                ImGui::PopID();
            }
        }

        // 장착 칸 3개를 가로 한 줄로 (쪽지용): 칸 위에 칸 이름, 칸 아래에 장비 이름 (등급 색)
        void DrawEquipSlotRow(const Camp& camp, const PanelArt& art, int index, PanelAction& action)
        {
            const std::vector<EquipmentDef>& defs = camp.GetData().equipment;
            const bool away = camp.GetAdventurer(index).state == AdventurerState::OnExpedition;
            const float gap = 10.0f;
            const float cellW = std::floor((ImGui::GetContentRegionAvail().x - gap * (kEquipSlotCount - 1)) / kEquipSlotCount);
            const float lineH = ImGui::GetTextLineHeight();
            const ImVec2 origin = ImGui::GetCursorScreenPos();
            ImDrawList* dl = ImGui::GetWindowDrawList();

            for (int s = 0; s < kEquipSlotCount; ++s)
            {
                const float cellX = origin.x + static_cast<float>(s) * (cellW + gap);
                const char* slotName = SlotName(static_cast<EquipSlot>(s));
                const float nameW = ImGui::CalcTextSize(slotName).x;
                dl->AddText(ImVec2(cellX + (cellW - nameW) * 0.5f, origin.y), ImGui::GetColorU32(ImGuiCol_TextDisabled), slotName);

                ImGui::SetCursorScreenPos(ImVec2(cellX + (cellW - kSlotSize) * 0.5f, origin.y + lineH + 2.0f));
                const SlotRef ref = SlotRef::Equip(index, s);
                const ItemStack stack = camp.GetSlot(ref);
                ItemSlot(camp, art, ref, action);   // 칸 이름은 위에 썼으니 빈 칸 안은 비워 둔다
                if (!away && !stack.IsEmpty() && ImGui::IsItemClicked(ImGuiMouseButton_Right))   // 오른쪽 클릭 = 해제
                {
                    action.unequipSlot = s;
                    action.adventurerIndex = index;
                }

                const float below = ImGui::GetItemRectMax().y + 2.0f;
                if (!stack.IsEmpty())
                {
                    const EquipmentDef& worn = defs[stack.item];
                    const float textW = ImGui::CalcTextSize(worn.name.c_str()).x;
                    if (textW <= cellW)
                        dl->AddText(ImVec2(cellX + (cellW - textW) * 0.5f, below), TierColor(worn.tier), worn.name.c_str());
                    else
                        MarqueeText(dl, ImVec2(cellX, below), cellW, TierColor(worn.tier), worn.name);
                }
            }
            ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + lineH + 2.0f + kSlotSize + 2.0f + lineH));
            ImGui::Dummy(ImVec2(0.0f, 0.0f));
        }

        // 소지품 쪽: 장착 칸 3개 (가로) → 가방 n / 6칸 ... [창고로] → 가방 칸
        void DrawAdventurerBelongings(const Camp& camp, const PanelArt& art, CampPanelState& state, int index, PanelAction& action)
        {
            const Adventurer& adventurer = camp.GetAdventurer(index);
            if (adventurer.mercenary)
            {
                TextDisabledWrapped("용병은 자기 짐만 들고 다녀요. (정식 동료가 되면 가방 · 장비를 쓸 수 있어요)");
                return;
            }
            const bool away = adventurer.state == AdventurerState::OnExpedition;
            if (away) TextDisabledWrapped("원정 중이라 가방과 장비가 잠겨 있어요.");
            DrawEquipSlotRow(camp, art, index, action);
            ImGui::Spacing();
            DrawBagSection(camp, art, state, index, action);
        }

        // 가방: 가방 n / 6칸 ........ [창고로 (n)] → 칸 (모험가 쪽지 · 큰 책 창고 탭이 같이 쓴다)
        // Ctrl+클릭 = 여러 칸 고르기 → [창고로]는 고른 칸만, 오른쪽 클릭 = 그 칸 바로 창고로, 두 번 클릭 = 장착
        // columns · filterSlot은 ItemGrid 그대로. 이번 프레임의 칸 사건을 돌려준다 (미리보기용)
        GridEvents DrawBagSection(const Camp& camp, const PanelArt& art, CampPanelState& state, int index, PanelAction& action,
            int columns, int filterSlot)
        {
            const bool away = camp.GetAdventurer(index).state == AdventurerState::OnExpedition;

            // 다중 선택 (Ctrl+클릭): 이 사람 것만, 빈 칸이 된 곳은 빼고, 원정 중이면 풀린다
            // (쪽지가 여러 장 열려 있어도 다른 사람의 선택은 건드리지 않는다: 이 사람 것일 때만 읽고 쓴다)
            const bool mine = state.bagSelectOwner == index;
            unsigned mask = (mine && !away) ? state.bagSelectMask : 0u;
            int bagUsed = 0;
            for (int i = 0; i < kBagSlotCount; ++i)
            {
                if (!camp.GetSlot(SlotRef::Bag(index, i)).IsEmpty()) ++bagUsed;
                else mask &= ~(1u << i);
            }
            int picked = 0;
            for (int i = 0; i < kBagSlotCount; ++i) picked += (mask >> i) & 1u;

            ImGui::TextColored(kGold, "가방");
            ImGui::SameLine();
            ImGui::TextDisabled("%d / %d칸", bagUsed, kBagSlotCount);
            {
                const std::string label = picked > 0 ? "창고로 (" + std::to_string(picked) + ")" : std::string("창고로");
                SameLineRight(SmallButtonWidth(label.c_str()));
                ImGui::BeginDisabled(picked == 0);
                if (ImGui::SmallButton(label.c_str()))
                {
                    action.stashBag = index;
                    action.stashBagMask = mask;
                    mask = 0;
                }
                ImGui::EndDisabled();
                if (picked == 0 && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                    ImGui::SetTooltip("Ctrl을 누른 채 가방 칸을 눌러 고르세요");
            }

            const GridEvents bag = ItemGrid(camp, art, kBagSlotCount, [&](int i) { return SlotRef::Bag(index, i); }, action,
                columns, filterSlot, index, mask);
            if (bag.ctrlClicked >= 0) mask ^= 1u << bag.ctrlClicked;   // 고르기 / 빼기 (다른 사람 것을 고르던 중이면 그건 풀린다)
            else if (bag.hovered >= 0 && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::GetIO().KeyCtrl)
                mask = 0;   // Ctrl 없이 누르면 고른 것을 푼다

            // 되돌려 적기: 고른 게 있으면 이 사람 것으로, 없으면 (이 사람 것이었을 때만) 비운다
            if (mask != 0) { state.bagSelectOwner = index; state.bagSelectMask = mask; }
            else if (state.bagSelectOwner == index) { state.bagSelectOwner = -1; state.bagSelectMask = 0; }
            if (bag.doubleClicked >= 0) QuickEquip(camp, SlotRef::Bag(index, bag.doubleClicked), index, action);
            StashOnRightClick(camp, index, bag, action);
            return bag;
        }

        // 모험가 쪽지: 머리줄 (이름 · 직업) → [얼굴] | 상태 ... [작별] / 능력치 꼬리표 / 피로
        // → 특성 꼬리표 → (용병이면 계약) → [소지품][관계]
        PanelAction DrawAdventurerNote(const Camp& camp, const PanelArt& art, CampPanelState& state, int adventurerIndex, TimeSec now,
            const NoteFrame& frame, const std::vector<Portrait>& portraits)
        {
            constexpr float kNoteFace = 48.0f;
            PanelAction action;
            DrawParchmentBackground();
            const Adventurer& adventurer = camp.GetAdventurer(adventurerIndex);
            const JobDef* job = camp.GetData().FindJob(adventurer.job);
            const std::string subtitle = (job ? job->name : std::string("?")) + (adventurer.mercenary ? " · 용병" : "");
            DrawNoteHeader(state, AdventurerNoteId(adventurerIndex), frame, adventurer.name, subtitle.c_str(), action);

            // ── 얼굴 | 상태 · [작별] / 능력치 / 피로 ──
            DrawFace(ImGui::GetWindowDrawList(), adventurerIndex < static_cast<int>(portraits.size()) ? &portraits[adventurerIndex] : nullptr,
                ImGui::GetCursorScreenPos(), kNoteFace, false, adventurer.name);
            ImGui::Dummy(ImVec2(kNoteFace, kNoteFace));
            if (job && !job->description.empty() && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", job->description.c_str());
            ImGui::SameLine(0.0f, 8.0f);
            ImGui::BeginGroup();
            ImGui::TextDisabled("%s", ShortStatus(camp, adventurerIndex, now).c_str());
            DrawFarewellButton(camp, adventurerIndex, action);   // 같은 줄 오른쪽 끝
            DrawStatChips(camp, adventurerIndex);
            const int penalty = camp.GetFatiguePenalty(adventurerIndex);
            if (adventurer.fatigue >= 1.0)
            {
                ChipFlow flow(ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x);
                const std::string text = "피로 " + std::to_string(static_cast<int>(adventurer.fatigue)) +
                    (penalty > 0 ? " · 출발 시 능력치 -" + std::to_string(penalty) : "");
                if (flow.Add(text, penalty > 0 ? InkChip(kRed) : DimChip())) ImGui::SetTooltip("캠프에서 쉬면 풀려요");
            }
            ImGui::EndGroup();

            if (!adventurer.traits.empty()) DrawTraitTags(camp.GetData(), adventurer);   // 성격 (마우스를 올리면 효과)
            DrawMercenaryControls(camp, adventurerIndex, action);   // 용병이면 계약 · 정식 영입

            // 쪽 고르기: 소지품 · 관계 (쪽지마다 따로 기억)
            int& page = state.noteOptions[AdventurerNoteId(adventurerIndex)].page;
            PageSelector(page, { "소지품", "관계" });

            ImGui::BeginChild("page", ImVec2(0.0f, 0.0f));
            if (page == 0) DrawAdventurerBelongings(camp, art, state, adventurerIndex, action);
            else           DrawRelationCards(camp, adventurerIndex, portraits);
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

    PanelAction DrawCampPanel(const Camp& camp, const PanelArt& art, CampPanelState& state, TimeSec now)
    {
        const std::vector<Portrait>& portraits = art.faces;
        const std::vector<Portrait>& buildingArt = art.buildings;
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

        // 본문은 남은 공간의 스크롤 영역에 (창째로 스크롤하면 책갈피 아래로 글이 겹친다)
        ImGui::BeginChild("page", ImVec2(0.0f, 0.0f));
        switch (state.tab)
        {
        case PanelTab::Expedition: DrawExpeditionBookPage(camp, state, now, action, portraits); break;
        case PanelTab::Companions:   // 동료 모집은 표지판 · 게시판 쪽지로 옮겼다
            DrawEquipmentPage(camp, art, state, action);   // 제작만 (장착은 [창고] 탭)
            break;
        case PanelTab::Build:      DrawBuildPage(camp, state, action, buildingArt); break;
        case PanelTab::Records:
            // 모험 일지 = 일지 버튼, 유물 도감 = 진열대 쪽지 → 여기엔 인벤토리만
            DrawInventoryPage(camp, art, state, now, action, portraits);
            break;
        case PanelTab::Legend:     DrawLegendPage(camp, state, action); break;
        case PanelTab::Count:      break;
        }
        ImGui::EndChild();
        return action;
    }

    SettingsResult DrawSettingsWindow(DisplaySettings& display, CampPanelState& state, float currentHour)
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
        SettingsResult result = SettingsResult::None;
        if (ImGui::SmallButton("접기"))
        {
            state.confirmQuit = false;
            result = SettingsResult::Close;
        }

        ImGui::BeginChild("settings", ImVec2(0.0f, 0.0f));
        DrawDisplayPage(display, currentHour);

        // 게임 종료 (잘못 누르지 않게 한 번 더 묻는다. 진행은 종료할 때 저장된다)
        ImGui::SeparatorText("게임");
        if (!state.confirmQuit)
        {
            if (ImGui::Button("게임 종료")) state.confirmQuit = true;
        }
        else
        {
            ImGui::TextColored(kGold, "정말 종료할까요?");
            ImGui::SameLine();
            if (ImGui::Button("종료"))
            {
                state.confirmQuit = false;
                result = SettingsResult::Quit;
            }
            ImGui::SameLine();
            if (ImGui::Button("취소")) state.confirmQuit = false;
        }
        ImGui::EndChild();
        return result;
    }

    PanelAction DrawEncounterWindow(const Camp& camp, TimeSec now)
    {
        PanelAction action;
        const std::vector<Wanderer>& wanderers = camp.GetWanderers();
        if (wanderers.empty()) return action;
        DrawParchmentBackground();

        const GameData& data = camp.GetData();
        const Wanderer& w = wanderers.front();   // 한 번에 한 사람씩
        const JobDef* job = data.FindJob(w.person.job);

        ImGui::TextColored(kGold, "%s", w.asked ? "원정 중 누군가 함께 가고 싶어 해요!" : "원정 중 누군가를 만났습니다!");
        ImGui::Separator();

        ImGui::TextColored(kGold, "%s", w.person.name.c_str());
        ImGui::SameLine();
        ImGui::TextDisabled("%s · %s에서", job ? job->name.c_str() : "?", w.metAt.c_str());
        ImGui::TextUnformatted(StatsText(w.person.stats).c_str());
        DrawTraitTags(data, w.person);

        if (w.asked)
        {
            ImGui::TextColored(kGreen, "받아들이면 바로 합류해요");
        }
        else
        {
            ImGui::Text("영입 확률 %d%%", w.chancePercent);
            if (w.leaderBonus != 0)
            {
                ImGui::SameLine();
                ImGui::TextColored(w.leaderBonus > 0 ? kGreen : kRed, "(리더 %s의 성격 %+d%%)",
                    w.leaderName.c_str(), w.leaderBonus);
            }
        }

        std::string wait = FormatDuration(w.leaveAt - now) + " 뒤 떠남";
        if (wanderers.size() > 1) wait += " · 기다리는 사람 +" + std::to_string(wanderers.size() - 1);
        ImGui::TextDisabled("%s", wait.c_str());

        // 버튼은 맨 아래에
        const float buttonY = ImGui::GetWindowHeight() - ImGui::GetFrameHeight() - ImGui::GetStyle().WindowPadding.y;
        if (ImGui::GetCursorPosY() < buttonY) ImGui::SetCursorPosY(buttonY);
        const bool canAccept = camp.CanAcceptWanderer(0);
        ImGui::BeginDisabled(!canAccept);
        if (ImGui::Button(w.asked ? "받아들이기" : "영입하기")) action.acceptWanderer = 0;
        ImGui::EndDisabled();
        if (!canAccept && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        {
            ImGui::SetTooltip("자리가 없어요 (%d / %d명) · 숙소를 짓거나 올리면 늘어나요",
                camp.GetMemberCount(), camp.GetAdventurerCapacity());
        }
        ImGui::SameLine();
        if (ImGui::Button("지나치기")) action.dismissWanderer = 0;
        if (!canAccept)
        {
            ImGui::SameLine();
            ImGui::TextColored(kRed, "자리 없음");
        }
        return action;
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

            const float fullH = IsAdventurerNote(noteId) ? kAdventurerNoteHeight
                              : IsRelicShelfNote(noteId) || IsNoticeBoardNote(noteId) ? kNoteHeight
                              : kFacilityNoteHeight;   // 건물 쪽지 = 업그레이드 몇 줄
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
        if (state.autoNote == removedNote) state.autoNote = -1;
        else if (IsAdventurerNote(state.autoNote) && NoteAdventurer(state.autoNote) > index) state.autoNote -= 1;
    }

    std::vector<PanelAction> DrawFacilityNotes(const Camp& camp, const PanelArt& art, CampPanelState& state,
        const std::vector<PlacedNote>& notes, TimeSec now)
    {
        const std::vector<Portrait>& portraits = art.faces;
        const std::vector<Portrait>& jobPortraits = art.jobFaces;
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
            const bool boardNote = IsNoticeBoardNote(noteId);
            const std::string name = shelfNote ? std::string("##note_relic_shelf")
                : boardNote ? std::string("##note_notice_board")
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
                        : boardNote ? DrawNoticeBoardNote(camp, state, now, frame, portraits, jobPortraits)
                        : adventurerNote ? DrawAdventurerNote(camp, art, state, NoteAdventurer(noteId), now, frame, portraits)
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
