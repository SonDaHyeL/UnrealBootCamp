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

// PanelWindows.cpp — 따로 뜨는 창: 설정 · 일지 · 만남

namespace vc::presentation::panel
{
    namespace
    {
        // ─────────────────────────── 모험 일지 ───────────────────────────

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

        // ─────────────────────────── 설정 창 내용 ───────────────────────────
        // 바꾸면 바로 적용되고 settings.json에 저장된다 (Game이 바뀐 것을 보고 저장)

        // UTF-8 문자열을 고정 크기 칸에 (넘치면 글자 중간에서 자르지 않게 앞 글자까지만)
        template <std::size_t N>
        void CopyUtf8(std::array<char, N>& out, const std::string& text)
        {
            std::size_t n = std::min(text.size(), N - 1);
            while (n > 0 && n < text.size() && (static_cast<unsigned char>(text[n]) & 0xC0) == 0x80) --n;   // 이어지는 바이트면 한 글자 앞으로
            std::copy_n(text.begin(), n, out.begin());
            out[n] = '\0';
        }

        // 음악 목록: 기본 (캠프 음악) 또는 내 폴더. 고르면 Game이 그 목록으로 바꾼다
        void DrawMusicListPage(DisplaySettings& display, CampPanelState& state)
        {
            ImGui::SeparatorText("음악 목록");
            const int count = static_cast<int>(display.musicFolders.size());
            if (display.musicFolder >= count) display.musicFolder = -1;
            const char* const kDefaultName = "기본 (캠프 음악)";
            const char* preview = display.musicFolder < 0 ? kDefaultName : display.musicFolders[display.musicFolder].name.c_str();

            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ImGui::BeginCombo("##musicList", preview))
            {
                if (ImGui::Selectable(kDefaultName, display.musicFolder < 0)) display.musicFolder = -1;
                for (int i = 0; i < count; ++i)
                {
                    ImGui::PushID(i);
                    if (ImGui::Selectable(display.musicFolders[i].name.c_str(), display.musicFolder == i)) display.musicFolder = i;
                    ImGui::SetItemTooltip("%s", display.musicFolders[i].path.c_str());
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }
            if (!state.musicNote.empty())
            {
                ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                ImGui::TextWrapped("%s", state.musicNote.c_str());
                ImGui::PopStyleColor();
            }

            // 고른 폴더: 별명 바꾸기 · 경로 · 목록에서 빼기
            const int selected = display.musicFolder;
            if (selected >= 0)
            {
                MusicFolder& folder = display.musicFolders[selected];
                if (state.musicNameFor != selected)   // 다른 폴더를 골랐으면 입력칸을 그 별명으로
                {
                    CopyUtf8(state.musicNameBuf, folder.name);
                    state.musicNameFor = selected;
                    state.confirmDeleteMusicFolder = false;
                }
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize("별명").x - ImGui::GetStyle().ItemInnerSpacing.x);
                if (ImGui::InputText("별명", state.musicNameBuf.data(), state.musicNameBuf.size()) && state.musicNameBuf[0] != '\0')
                {
                    folder.name = state.musicNameBuf.data();   // 비우면 그대로 둔다 (이름 없는 목록이 되지 않게)
                }
                ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                ImGui::TextWrapped("%s", folder.path.c_str());
                ImGui::PopStyleColor();
            }
            else
            {
                state.musicNameFor = -1;
            }

            if (ImGui::Button("폴더 추가")) state.pickMusicFolder = true;
            ImGui::SetItemTooltip("내 컴퓨터의 음악 폴더를 고릅니다 (mp3 · ogg · wav, 하위 폴더 포함)");
            if (selected >= 0)
            {
                ImGui::SameLine();
                if (!state.confirmDeleteMusicFolder)
                {
                    if (ImGui::Button("목록에서 빼기")) state.confirmDeleteMusicFolder = true;
                }
                else
                {
                    if (ImGui::Button("빼기"))   // 폴더 · 파일은 그대로, 목록에서만 뺀다
                    {
                        display.musicFolders.erase(display.musicFolders.begin() + selected);
                        display.musicFolder = -1;
                        state.confirmDeleteMusicFolder = false;
                        state.musicNameFor = -2;
                    }
                    ImGui::SameLine();
                    if (ImGui::Button("취소")) state.confirmDeleteMusicFolder = false;
                }
            }
        }

        void DrawDisplayPage(DisplaySettings& display, CampPanelState& state, float currentHour)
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

            DrawMusicListPage(display, state);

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
    }
}

namespace vc::presentation
{
    using namespace panel;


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
        DrawDisplayPage(display, state, currentHour);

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
}
