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

// BookPages.cpp — 큰 책: 제작 · 건설 · 창고 쪽

namespace vc::presentation::panel
{
    namespace
    {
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
            const int noteId = AdventurerNoteId(camp.GetAdventurerId(index));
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
                    state.selectedAdventurer = a.id;
                    PeekAdventurer(camp, state, i, action);
                }
                const ImVec2 p0 = ImGui::GetItemRectMin();
                const ImVec2 p1 = ImGui::GetItemRectMax();
                lastRight = p1.x;
                const bool hovered = ImGui::IsItemHovered();

                ImDrawList* dl = ImGui::GetWindowDrawList();
                DrawFace(dl, i < static_cast<int>(portraits.size()) ? &portraits[i] : nullptr, p0, kFace,
                    a.state == AdventurerState::OnExpedition, a.name);
                if (state.selectedAdventurer == a.id)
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
            const int selected = SelectedIndex(camp, state);   // 부르는 쪽이 ClampSelectedAdventurer를 먼저 했다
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
            const int stock = camp.GetStorageCount(equipmentIndex);   // 장비의 칸 아이템 번호 = 장비 번호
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
            const int stock = camp.GetStorageCount(equipmentIndex);   // 장비의 칸 아이템 번호 = 장비 번호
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
                for (const auto& [item, need] : def.itemCost)   // 전리품 재료 (창고에 있는 것만 센다)
                {
                    const LootItemDef& loot = camp.GetData().GetLootItem(item);
                    const int have = camp.GetStorageCount(item);
                    if (flow.Add(loot.name + " " + std::to_string(need), have < need ? InkChip(kRed) : InkChip(ImGui::ColorConvertU32ToFloat4(TierColor(loot.rarity)))))
                        ImGui::SetTooltip("%s: 창고에 %d / 필요 %d", loot.name.c_str(), have, need);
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

    namespace
    {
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
        if (!UsesEquipment(camp, SelectedIndex(camp, state)))
        {
            for (int i = 0; i < camp.GetAdventurerCount(); ++i)
            {
                if (UsesEquipment(camp, i)) { state.selectedAdventurer = camp.GetAdventurerId(i); break; }
            }
        }
        const int selectedIndex = SelectedIndex(camp, state);
        const bool hasUser = UsesEquipment(camp, selectedIndex);
        const int compareWith = hasUser ? selectedIndex : -1;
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
            const int selected = selectedIndex;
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
}
