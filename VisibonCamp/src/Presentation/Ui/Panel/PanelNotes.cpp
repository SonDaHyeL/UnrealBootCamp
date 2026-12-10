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

// PanelNotes.cpp — 쪽지: 건물 · 모험가 · 게시판(모집) · 진열대(도감)

namespace vc::presentation::panel
{
    namespace
    {
        // ─────────────────────────── 유물 도감 (진열대 쪽지) ───────────────────────────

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

        // ─────────────────────────── 쪽지 크기 · 동료 모집 (게시판 쪽지) · 건물 업그레이드 ───────────────────────────

        constexpr float kNoteWidth = 320.0f;    // 큰 책보다 작게
        constexpr float kNoteHeight = 330.0f;
        constexpr float kFacilityNoteHeight = 200.0f;   // 단계 · 지금 효과 · 다음 단계 · 조건 · 비용 · 버튼
        constexpr float kNoteGap = 10.0f;       // 쪽지 아래 ~ 머리 공간 윗변 (꼬리가 이만큼 내려온다)
        constexpr float kNoteMargin = 4.0f;     // 화면 가장자리 여백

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

        // ─────────────────────────── 쪽지 틀 · 쪽지별 내용 ───────────────────────────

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

    namespace
    {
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
}

namespace vc::presentation
{
    using namespace panel;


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

        // 가방 다중 선택: 떠난 사람 것이면 지우고, 뒤 사람이면 번호를 당긴다 (안 그러면 다른 사람의 가방이 골라진다)
        if (state.bagSelectOwner == index) { state.bagSelectOwner = -1; state.bagSelectMask = 0; }
        else state.bagSelectOwner = shift(state.bagSelectOwner);
        state.hoverPartyMember = -1;   // 매 프레임 다시 채워진다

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
