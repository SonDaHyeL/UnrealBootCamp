#include "App/DevTools.h"

#include <string>

#include <imgui.h>

#include "Presentation/Ui/Hud.h"   // kHudPanelHeight

namespace vc::app
{
    namespace
    {
        constexpr float kMargin = 8.0f;
        constexpr float kWidth = 330.0f;

        // "1:05:30" · "4:12" (남은 시간 표시)
        std::string FormatDuration(sim::TimeSec seconds)
        {
            if (seconds < 0) seconds = 0;
            const sim::TimeSec h = seconds / 3600;
            const sim::TimeSec m = (seconds / 60) % 60;
            const sim::TimeSec s = seconds % 60;
            char buffer[32];
            if (h > 0) SDL_snprintf(buffer, sizeof(buffer), "%lld:%02lld:%02lld", static_cast<long long>(h),
                static_cast<long long>(m), static_cast<long long>(s));
            else       SDL_snprintf(buffer, sizeof(buffer), "%lld:%02lld", static_cast<long long>(m), static_cast<long long>(s));
            return buffer;
        }

        // 한 줄에 버튼을 나란히 (첫 버튼이 아니면 SameLine)
        bool RowButton(const char* label, bool first = false)
        {
            if (!first) ImGui::SameLine();
            return ImGui::Button(label);
        }
    }

    SDL_FRect DevTools::Rect() const
    {
        return SDL_FRect{ kMargin, 0.0f, kWidth, static_cast<float>(presentation::kHudPanelHeight) - 4.0f };
    }

    bool DevTools::Contains(SDL_FPoint point) const
    {
        if (!m_open) return false;
        const SDL_FRect r = Rect();
        return point.x >= r.x && point.x < r.x + r.w && point.y >= r.y && point.y < r.y + r.h;
    }

    void DevTools::Draw(const sim::Camp& camp, sim::TimeSec now)
    {
        if (!m_open) return;
        const SDL_FRect r = Rect();
        ImGui::SetNextWindowPos(ImVec2(r.x, r.y));
        ImGui::SetNextWindowSize(ImVec2(r.w, r.h));
        const ImGuiWindowFlags flags = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings;
        bool open = true;
        if (ImGui::Begin("개발자 도구 (F9)##devtools", &open, flags))
        {
            // ── 원정 · 시간 ──
            ImGui::SeparatorText("원정 · 시간");
            const auto& expeditions = camp.GetExpeditions();
            if (expeditions.empty()) ImGui::TextDisabled("진행 중인 원정 없음");
            else ImGui::Text("원정 %d개 · 다음 귀환까지 %s", static_cast<int>(expeditions.size()),
                FormatDuration(expeditions.front().returnAt - now).c_str());
            ImGui::BeginDisabled(expeditions.empty());
            if (ImGui::Button("원정 모두 지금 돌아오기")) Push(Command::FinishExpeditions);
            ImGui::EndDisabled();

            // 지역: 열린 수 / 전체. 다 열렸으면 버튼을 끈다
            int unlocked = 0;
            for (int i = 0; i < camp.GetRegionCount(); ++i)
            {
                if (camp.IsRegionUnlocked(i)) ++unlocked;
            }
            ImGui::BeginDisabled(unlocked >= camp.GetRegionCount());
            if (RowButton("지역 모두 열기", true)) Push(Command::UnlockRegions);
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::TextDisabled("(%d / %d)", unlocked, camp.GetRegionCount());

            ImGui::TextUnformatted("시간 건너뛰기");
            if (RowButton("+10분", true)) Push(Command::SkipTime, 10 * 60);
            if (RowButton("+1시간"))      Push(Command::SkipTime, 60 * 60);
            if (RowButton("+8시간"))      Push(Command::SkipTime, 8 * 60 * 60);
            if (RowButton("+1일"))        Push(Command::SkipTime, 24 * 60 * 60);

            // ── 캠프 단계 ──
            ImGui::SeparatorText("캠프 단계");
            const auto& stages = camp.GetData().campStages;
            const int stage = camp.GetCampStage();
            const int stageCount = static_cast<int>(stages.size());
            ImGui::BeginDisabled(stage <= 0);
            if (ImGui::ArrowButton("##stageDown", ImGuiDir_Left)) Push(Command::SetCampStage, stage - 1);
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::BeginDisabled(stage >= stageCount - 1);
            if (ImGui::ArrowButton("##stageUp", ImGuiDir_Right)) Push(Command::SetCampStage, stage + 1);
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (stage >= 0 && stage < stageCount)
                ImGui::Text("%d / %d  %s", stage + 1, stageCount, stages[stage].name.c_str());

            // ── 자원 ──
            ImGui::SeparatorText("자원");
            if (RowButton("금화 +1000", true)) Push(Command::AddGold, 1000);
            if (RowButton("재료 +200"))        Push(Command::AddMaterials, 200);
            if (RowButton("모두 +5000"))
            {
                Push(Command::AddGold, 5000);
                Push(Command::AddMaterials, 5000);
            }

            // ── 모험가 ──
            ImGui::SeparatorText("모험가");
            if (RowButton("모두 회복", true)) Push(Command::RestAll);
            if (RowButton("새 모집 후보"))     Push(Command::RefreshCandidates);
            // 용병은 한 번에 maxAtCamp명까지 (이미 와 있으면 못 부른다)
            const int mercenaries = camp.GetAdventurerCount() - camp.GetMemberCount();
            const bool mercenaryFull = mercenaries >= camp.GetData().mercenary.maxAtCamp;
            ImGui::BeginDisabled(mercenaryFull);
            if (RowButton("용병 부르기"))      Push(Command::SpawnMercenary);
            ImGui::EndDisabled();
            if (mercenaryFull) ImGui::TextDisabled("용병이 이미 와 있어요");

            // ── 시설 ──
            ImGui::SeparatorText("시설");
            if (RowButton("열린 시설 모두 짓기", true)) Push(Command::BuildAll);
            if (RowButton("모두 최고 단계"))            Push(Command::MaxFacilities);

            // ── 엔딩 · 전설 ──
            ImGui::SeparatorText("엔딩 · 전설");
            ImGui::BeginDisabled(camp.IsEndingPending());
            if (RowButton("엔딩 보기", true)) Push(Command::TriggerEnding);
            ImGui::EndDisabled();
            if (RowButton("불씨 +10")) Push(Command::AddEmbers, 10);
            ImGui::SameLine();
            ImGui::TextDisabled("(보유 %d)", camp.GetLegacy().embers);

            // ── 게임 리셋 ── 되돌릴 수 없으니 한 번 더 묻는다 (세이브는 Game이 .before-reset으로 백업)
            ImGui::SeparatorText("게임 리셋");
            if (!m_confirmReset)
            {
                if (ImGui::Button("게임 리셋 (전설까지 모두)")) m_confirmReset = true;
            }
            else
            {
                ImGui::TextColored(ImVec4(0.85f, 0.25f, 0.2f, 1.0f), "모험가 · 시설 · 전설 · 도감이 모두 사라져요.");
                if (RowButton("정말 리셋", true))
                {
                    Push(Command::ResetGame);
                    m_confirmReset = false;
                }
                if (RowButton("취소")) m_confirmReset = false;
            }
        }
        ImGui::End();
        if (!open) Push(Command::Close);
    }

    DevTools::ApplyResult DevTools::Apply(sim::Camp& camp, const std::function<void()>& beforeReset)
    {
        ApplyResult result;
        if (m_pending.empty()) return result;
        bool& changed = result.changed;
        for (const Pending& p : m_pending)
        {
            if (p.command == Command::ResetGame)
            {
                if (beforeReset) beforeReset();
                camp.DevResetGame();
                result.changed = true;
                result.reset = true;
                break;   // 같은 프레임에 눌린 나머지는 옛 게임 기준이라 버린다
            }
            switch (p.command)
            {
            case Command::SkipTime:          camp.DevSkipTime(p.value); break;
            case Command::FinishExpeditions: camp.DevFinishExpeditions(); break;
            case Command::UnlockRegions:     camp.DevUnlockAllRegions(); break;
            case Command::SetCampStage:      camp.DevSetCampStage(static_cast<int>(p.value)); break;
            case Command::AddGold:
            {
                sim::ResourceBag bag;
                bag[sim::Resource::Gold] = static_cast<int>(p.value);
                camp.DevAddResources(bag);
                break;
            }
            case Command::AddMaterials:
            {
                sim::ResourceBag bag;
                for (int i = 0; i < sim::kResourceCount; ++i)
                {
                    if (static_cast<sim::Resource>(i) != sim::Resource::Gold) bag.amounts[i] = static_cast<int>(p.value);
                }
                camp.DevAddResources(bag);
                break;
            }
            case Command::RestAll:           camp.DevRestAll(); break;
            case Command::RefreshCandidates: camp.DevRefreshCandidates(); break;
            case Command::SpawnMercenary:    camp.DevSpawnMercenary(); break;
            case Command::BuildAll:          camp.DevBuildAllFacilities(); break;
            case Command::MaxFacilities:     camp.DevMaxFacilities(); break;
            case Command::TriggerEnding:     camp.DevTriggerEnding(); break;
            case Command::AddEmbers:         camp.DevAddEmbers(static_cast<int>(p.value)); break;
            case Command::ResetGame:         break;   // 위에서 처리
            case Command::Close:             m_open = false; m_confirmReset = false; continue;   // 캠프는 그대로
            }
            changed = true;
        }
        m_pending.clear();
        return result;
    }
}
