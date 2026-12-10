#include "Presentation/Ui/Panel/PanelCommon.h"

#include <algorithm>
#include <array>
#include <iterator>   // std::size
#include <cmath>
#include <cstdarg>
#include <initializer_list>
#include <string>
#include <imgui.h>
#include "Simulation/KoreanText.h"   // 이름 뒤 조사 ({이름과} → 리나와)

// PanelWidgets.cpp — 글 만들기 · 양피지 · 아이템 칸 · 카드 · 꼬리표 · 얼굴 등 공용 도우미

namespace vc::presentation::panel
{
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

    // 고른 모험가가 캠프에 있게 (떠났거나 아직 안 골랐으면 첫 사람으로)
    void ClampSelectedAdventurer(const Camp& camp, CampPanelState& state)
    {
        if (camp.FindAdventurer(state.selectedAdventurer) < 0) state.selectedAdventurer = camp.GetAdventurerId(0);
    }

    int SelectedIndex(const Camp& camp, const CampPanelState& state)
    {
        return camp.FindAdventurer(state.selectedAdventurer);
    }

    std::vector<int> PartyIndices(const Camp& camp, const CampPanelState& state)
    {
        std::vector<int> indices;
        for (const AdventurerId id : state.party)
        {
            if (const int index = camp.FindAdventurer(id); index >= 0) indices.push_back(index);
        }
        return indices;
    }

    // 원정 고르기 상태 정리: 잠긴 지역 · 없는 모험가 · 더 이상 쉬는 중이 아닌 파티원
    void SanitizeExpeditionState(const Camp& camp, CampPanelState& state)
    {
        if (!camp.IsRegionUnlocked(state.selectedRegion)) state.selectedRegion = 0;   // 잠긴 지역은 고를 수 없게
        ClampSelectedAdventurer(camp, state);
        std::erase_if(state.party, [&](AdventurerId id)   // 떠났거나, 방금 출발했거나, 돌아와 정리 대기 등
            {
                const int i = camp.FindAdventurer(id);
                if (i < 0) return true;
                const Adventurer& a = camp.GetAdventurer(i);
                return a.state != AdventurerState::Resting || (a.mercenary && !a.contracted);
            });
    }

    // ─────────────────────────── 아이템 칸 · 팔기 · 특성 · 용병 버튼 ───────────────────────────
    // ── 아이템 칸: 그림 + 끌어서 옮기기 ──

    namespace
    {
        constexpr const char* kItemPayload = "VC_ITEM_SLOT";
    }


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

    namespace
    {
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

    namespace
    {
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

        // 아이템 설명 카드 (툴팁 안에서). compareWith >= 0이면 그 모험가가 지금 낀 것과 비교 (정의는 이 파일 아래쪽)
        void ItemTooltipBody(const Camp& camp, int item, int count, int compareWith);
    }


    // 칸 하나. emptyLabel: 빈 칸에 흐리게 쓸 글 (장착 칸의 "무기" 등)
    // filterSlot >= 0: 그 장비 칸(EquipSlot)이 아닌 아이템은 흐리게 (창고 고르기)
    // compareWith >= 0: 설명에 그 모험가가 지금 낀 것과의 비교를 넣는다
    // selected: 다중 선택된 칸 (금색 굵은 테두리)
    SlotEvents ItemSlot(const Camp& camp, const PanelArt& art, const SlotRef& ref, PanelAction& action, const char* emptyLabel,
        int filterSlot, int compareWith, bool selected)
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

    // 가방 칸 오른쪽 클릭 = 그 칸 짐을 창고로 (원정 중이면 잠겨 있다)
    void StashOnRightClick(const Camp& camp, int adventurer, const GridEvents& bag, PanelAction& action)
    {
        if (bag.rightClicked < 0) return;
        if (camp.GetAdventurer(adventurer).state == AdventurerState::OnExpedition) return;
        action.stashBag = adventurer;
        action.stashBagSlot = bag.rightClicked;
    }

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

    namespace
    {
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

    // ─────────────────────────── 양피지 · 쪽 고르기 · 얼굴 · 툴팁 ───────────────────────────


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

    // ─────────────────────────── 카드 · 꼬리표 · 능력치 ───────────────────────────
    // ── 카드: 파티 칸처럼 둥근 양피지 칸. BeginCard ~ EndCard 사이에 내용을 넣는다 ──


    // width > 0: 그 폭 (두 줄로 늘어놓을 때). 아니면 남은 폭 전부
    Card BeginCard(float width)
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
    bool CardButton(const Card& card, const char* label, bool enabled, const char* tip, float rightOffset,
        int row, float width)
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
    ImVec2 EndCard(const Card& card, ImU32 border, ImU32 fill, float minHeight)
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
        const std::string& subtitle, float rightWidth, const std::string& nameTag)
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
    void SectionTitle(const char* title, const std::string& right)
    {
        ImGui::TextColored(kGold, "%s", title);
        if (!right.empty())
        {
            SameLineRight(ImGui::CalcTextSize(right.c_str()).x);
            ImGui::TextDisabled("%s", right.c_str());
        }
    }

    // ── 꼬리표: 작은 둥근 칸 안의 글 ([힘+2] [금화 30]). 줄 끝에 닿으면 다음 줄로 ──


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

    namespace
    {
        std::string SignedNumber(int value)
        {
            return (value > 0 ? "+" : "") + std::to_string(value);
        }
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

    namespace
    {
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
    }


    // 능력치 꼬리표: [힘 5] [요령 3 +1] … (delta = 미리보기로 바뀔 값, 0이면 그냥)
    void DrawStatChips(const Camp& camp, int index, const std::array<int, kStatCount>& delta)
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
}
