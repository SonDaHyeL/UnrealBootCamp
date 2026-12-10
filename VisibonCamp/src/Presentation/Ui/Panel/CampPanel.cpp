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

// CampPanel.cpp — 큰 책: 책갈피 · 원정 쪽 · 엔딩 · 전설

namespace vc::presentation::panel
{
    namespace
    {
        // ─────────────────────────── 페이지: 원정 — 출발 ───────────────────────────
        // 출발 조건 안내 또는 [출발!]
        void DrawDepartSection(const Camp& camp, const CampPanelState& state, PanelAction& action)
        {
            const int activeCount = static_cast<int>(camp.GetExpeditions().size());
            const int maxCount = camp.GetMaxExpeditions();
            const std::vector<int> party = PartyIndices(camp, state);   // Camp는 목록 번호로 받는다
            const int partySize = static_cast<int>(party.size());
            const int minParty = camp.GetRegion(state.selectedRegion).minPartySize;

            if (activeCount >= maxCount)
            {
                TextDisabledWrapped("원정 슬롯이 가득 찼어요. (%d / %d)", activeCount, maxCount);
            }
            else if (party.empty())
            {
                TextDisabledWrapped("함께 떠날 모험가를 파티에 넣으세요. (최대 %d명, 첫 번째가 리더)", kMaxPartySize);
            }
            else if (std::all_of(party.begin(), party.end(),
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
                const PartyMood mood = camp.GetPartyMood(party);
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
                    action.party = party;   // 이번 프레임에 바로 적용되니 목록 번호로
                    action.regionIndex = state.selectedRegion;
                }
            }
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

        // ─────────────────────────── 책갈피 ───────────────────────────

        constexpr float kRibbonW = 54.0f;
        constexpr float kRibbonShort = 32.0f;   // 안 고른 책갈피 길이 (V자 포함)
        constexpr float kRibbonLong = 44.0f;    // 고른 책갈피
        constexpr float kRibbonNotch = 7.0f;    // V자 홈 깊이
        constexpr float kRibbonGap = 6.0f;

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

        // 시설 데이터의 page → 그릴 내용 (좁은 화면용)
        // ─────────────────────────── 페이지: 원정 — 인원 목록 · 파티 칸 ───────────────────────────
        // 왼쪽 = 인원 목록 (얼굴 · 이름 · 상태), 오른쪽 = 원정지 + 파티 칸 4개 + 출발.
        // 목록에서 끌어 칸에 놓는다 (두 번 누르면 빈 칸에). 칸끼리 끌면 자리 바꾸기 (1번 칸 = 리더),
        // 칸에서 목록으로 끌어내거나 오른쪽 클릭하면 뺀다. 칸에 마우스를 올리면 목록에 그 사람과의 관계가 뜬다

        constexpr const char* kPartyPayload = "VC_PARTY";
        struct PartyDrag
        {
            AdventurerId adventurer = kNoAdventurer;   // 끄는 동안 여러 프레임에 걸쳐 들고 있으니 id로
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

        int PartySlotOf(const CampPanelState& state, AdventurerId id)
        {
            const auto it = std::find(state.party.begin(), state.party.end(), id);
            return it == state.party.end() ? -1 : static_cast<int>(it - state.party.begin());
        }

        // who를 slot번 칸에 놓는다. 이미 파티에 있으면 자리 바꾸기, 칸에 다른 사람이 있으면 그 사람은 목록으로
        void PlaceInParty(CampPanelState& state, AdventurerId who, int slot)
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

        void DrawRoster(const Camp& camp, CampPanelState& state, TimeSec now, const std::vector<Portrait>& portraits)
        {
            const float face = 32.0f;
            const float lineH = ImGui::GetTextLineHeight();
            const float rowH = std::max(face, lineH * 2.0f) + 4.0f;
            const int hover = camp.FindAdventurer(state.hoverPartyMember);   // 목록 번호 (없으면 -1)
            if (hover >= 0) ImGui::TextColored(kGreen, "%s와(과)의 관계", camp.GetAdventurer(hover).name.c_str());
            else ImGui::TextDisabled("인원 · 끌어서 파티에");
            ImGui::Separator();

            for (int i = 0; i < camp.GetAdventurerCount(); ++i)
            {
                const Adventurer& a = camp.GetAdventurer(i);
                const JobDef* job = camp.GetData().FindJob(a.job);
                const AdventurerId id = a.id;
                const bool available = CanJoinParty(camp, i);
                const int slot = PartySlotOf(state, id);

                ImGui::PushID(i);
                const ImVec2 rowPos = ImGui::GetCursorScreenPos();
                const float rowW = ImGui::GetContentRegionAvail().x;
                if (ImGui::Selectable("##row", hover == i, ImGuiSelectableFlags_AllowDoubleClick, ImVec2(rowW, rowH)))
                {
                    state.selectedAdventurer = id;
                    if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && available && slot < 0)
                    {
                        PlaceInParty(state, id, static_cast<int>(state.party.size()));   // 빈 칸에
                    }
                }
                if (ImGui::IsItemHovered() && !DraggedPartyMember()) AdventurerTooltip(camp, i, now);
                if (available && ImGui::BeginDragDropSource())
                {
                    const PartyDrag drag{ id, slot };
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

        // 파티 칸 4개 (세로로). 이번 프레임에 마우스가 올라간 칸의 사람 id를 돌려준다 (없으면 kNoAdventurer)
        AdventurerId DrawPartySlots(const Camp& camp, CampPanelState& state, const std::vector<Portrait>& portraits)
        {
            const float face = 32.0f;
            const float rowH = face + 4.0f;
            const PartyDrag* dragging = DraggedPartyMember();
            AdventurerId hovered = kNoAdventurer;
            int removeSlot = -1;

            for (int k = 0; k < kMaxPartySize; ++k)
            {
                const AdventurerId whoId = k < static_cast<int>(state.party.size()) ? state.party[k] : kNoAdventurer;
                const int who = camp.FindAdventurer(whoId);   // 목록 번호 (빈 칸이면 -1)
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

                    if (itemHovered && !dragging) hovered = whoId;
                    if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) removeSlot = k;   // 오른쪽 클릭 = 빼기
                    if (ImGui::BeginDragDropSource())
                    {
                        const PartyDrag drag{ whoId, k };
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
    }
}

namespace vc::presentation
{
    using namespace panel;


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
}
