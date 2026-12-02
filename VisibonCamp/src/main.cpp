// Visibon Camp — 진입점과 메인 루프
// 흐름: 초기화(SDL > 데이터 > 창 > 캠프/세이브 > 트레이 > ImGui > 띠 장면) >> 루프 > 정리
// 종료: 트레이 메뉴 "종료" (개발 중에는 띠를 클릭해 포커스를 준 뒤 ESC도 가능)

#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <filesystem>
#include <string>

#include <imgui.h>   // 패널 창 (Begin/End) · 말풍선용 전경 그리기 목록

#include "Core/Paths.h"
#include "Core/SaveFile.h"
#include "Data/DataLoader.h"
#include "Platform/AppPaths.h"
#include "Platform/StripWindow.h"
#include "Platform/TrayIcon.h"
#include "Presentation/CampPanel.h"
#include "Presentation/ImGuiLayer.h"
#include "Presentation/StripScene.h"
#include "Simulation/Camp.h"

namespace
{
    constexpr int kStripHeight = 96;        // 기획서: 띠 높이 약 96px
    constexpr int kTargetFps = 15;          // 기획서: 애니메이션 12~15fps
    constexpr int kPanelFps = 30;           // 패널이 열려 있을 땐 UI 반응을 위해 조금 더 자주
    constexpr int kPanelHeight = 400;       // 기획서: 띠 위로 약 400px
    constexpr float kPanelWidth = 560.0f;
    constexpr double kMaxFrameDt = 0.1;     // 숨김 후 복귀 등으로 dt가 튀는 것 방지

    void SaveCamp(const vc::sim::Camp& camp, const std::filesystem::path& path)
    {
        if (!vc::core::WriteJsonAtomic(path, camp.ToJson()))
        {
            SDL_Log("[세이브] 저장 실패: %s", path.string().c_str());
        }
    }

    // 세이브 불러오기. 실패하면 깨진 파일을 .broken으로 보관하고 새 게임으로 계속
    // (이후 첫 Update에서 오프라인 동안 끝난 원정이 정산된다)
    void LoadCampOrBackup(vc::sim::Camp& camp, const std::filesystem::path& savePath)
    {
        if (!std::filesystem::exists(savePath)) return;

        const auto loaded = vc::core::ReadJson(savePath);
        if (loaded && camp.LoadFromJson(*loaded))
        {
            const long long awaySec = static_cast<long long>(vc::sim::NowSec() - camp.GetLastSeenTime());
            SDL_Log("[세이브] 불러옴 (자리 비운 시간 %lld초)", awaySec);
            return;
        }

        std::filesystem::path broken = savePath;
        broken += ".broken";
        std::error_code ec;
        std::filesystem::copy_file(savePath, broken, std::filesystem::copy_options::overwrite_existing, ec);
        SDL_Log("[세이브] 불러오기 실패 → 새로 시작 (save.json.broken에 보관)");
    }

    // 패널에서 누른 버튼을 캠프에 적용 (저장은 dirty 표시로 루프에서 한 번에)
    void ApplyPanelAction(vc::sim::Camp& camp, const vc::presentation::PanelAction& action, vc::sim::TimeSec now)
    {
        if (action.startExpedition)     camp.StartExpedition(action.adventurerIndex, action.regionIndex, now);
        if (action.collect)             camp.Collect(action.adventurerIndex);
        if (action.buildFacility >= 0)  camp.Build(action.buildFacility);
        if (action.craftEquipment >= 0) camp.Craft(action.craftEquipment);
        if (action.equipEquipment >= 0) camp.Equip(action.adventurerIndex, action.equipEquipment);
        if (action.unequipSlot >= 0)    camp.Unequip(action.adventurerIndex, action.unequipSlot);
    }
}

int main(int argc, char* argv[])
{
    (void)argc;
    (void)argv;
    SDL_SetMainReady();

    SDL_SetAppMetadata("Visibon Camp", "0.1.0", "com.visibon.camp");
    if (!SDL_Init(SDL_INIT_VIDEO))
    {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return 1;
    }

    // ── 게임 데이터 (없으면 게임을 돌릴 수 없으니 에러 창 후 종료) ──
    vc::sim::GameData gameData;
    {
        std::string dataError;
        if (!vc::data::LoadGameData(vc::core::PathFromUtf8(vc::core::AssetPath("data")), gameData, dataError))
        {
            const std::string message = "게임 데이터를 읽지 못했습니다.\n\n" + dataError;
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Visibon Camp", message.c_str(), nullptr);
            SDL_Quit();
            return 1;
        }
    }
#ifdef _DEBUG
    // 개발용 45배속: 15분 > 20초, 1시간 > 80초, 4시간 > 320초
    for (vc::sim::Region& region : gameData.regions)
    {
        region.durationSec = std::max<vc::sim::TimeSec>(10, region.durationSec / 45);
    }
#endif

    // ── 창 / 캠프 / 세이브 / 트레이 / ImGui / 띠 장면 ──
    vc::platform::StripWindow strip;
    if (!strip.Create({ .height = kStripHeight, .alwaysOnTop = true }))
    {
        SDL_Quit();
        return 1;
    }

    vc::sim::Camp camp;
    camp.Init(gameData);
    const std::filesystem::path savePath = vc::platform::GetSavePath();
    LoadCampOrBackup(camp, savePath);

    vc::platform::TrayIcon tray;
    tray.Create(strip);   // 실패해도 게임은 계속 (로그만)

    vc::presentation::ImGuiLayer imgui;
    imgui.Init(strip.GetWindow(), strip.GetRenderer());

    vc::presentation::StripScene scene;
    scene.Init(strip.GetRenderer(), camp, static_cast<float>(strip.GetWidth()));

    bool panelOpen = false;
    vc::presentation::CampPanelState panelState;

    const Uint64 startNs = SDL_GetTicksNS();
    Uint64 prevNs = startNs;
    bool running = true;

    while (running)
    {
        const Uint64 frameStartNs = SDL_GetTicksNS();

        // ── 1. 입력 ──
        SDL_Event e;
        while (SDL_PollEvent(&e))
        {
            if (panelOpen) imgui.ProcessEvent(e);   // 패널이 열려 있을 때만 ImGui에 입력 전달

            switch (e.type)
            {
            case SDL_EVENT_QUIT:
                running = false;
                break;
            case SDL_EVENT_KEY_DOWN:
                if (e.key.key == SDLK_ESCAPE) running = false;
                break;
                // 모니터 구성 · 해상도 · 작업 표시줄이 바뀌면 다시 하단에 붙인다
            case SDL_EVENT_DISPLAY_ADDED:
            case SDL_EVENT_DISPLAY_REMOVED:
            case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED:
            case SDL_EVENT_DISPLAY_USABLE_BOUNDS_CHANGED:
            case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
                strip.DockToWorkArea();
                break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            {
                if (e.button.button != SDL_BUTTON_LEFT) break;
                if (panelOpen && imgui.WantsMouse()) break;   // 패널 위의 클릭은 ImGui 몫

                const vc::presentation::StripHit hit = scene.HitTest(SDL_FPoint{ e.button.x, e.button.y });
                if (hit.kind == vc::presentation::StripHit::Kind::Campfire)
                {
                    panelOpen = !panelOpen;   // 모닥불 클릭 = 패널 열기/닫기
                }
                else if (hit.kind == vc::presentation::StripHit::Kind::Adventurer && hit.canInteract)
                {
                    // 돌아온 모험가 = 주머니 정리, 쉬는 모험가 = 그 모험가를 고른 채 패널 열기
                    if (!camp.Collect(hit.adventurerIndex))
                    {
                        panelOpen = true;
                        panelState.selectedAdventurer = hit.adventurerIndex;
                    }
                }
                break;
            }
            default:
                break;
            }
        }

        // 패널 열림 상태에 맞춰 창 높이를 맞춘다 (패널의 X 버튼으로 닫힌 경우도 여기서 반영)
        const int wantPanelHeight = panelOpen ? kPanelHeight : 0;
        if (strip.GetPanelHeight() != wantPanelHeight)
        {
            strip.SetPanelHeight(wantPanelHeight);
        }

        // 숨김 상태면 아무것도 하지 않고 1초 쉰다 (시간은 절대 시각이라 다시 켜면 따라잡는다)
        if (SDL_GetWindowFlags(strip.GetWindow()) & SDL_WINDOW_HIDDEN)
        {
            SDL_Delay(1000);
            continue;
        }

        // ── 2. 시간 ──
        const Uint64 nowNs = SDL_GetTicksNS();
        const double dt = SDL_min(static_cast<double>(nowNs - prevNs) / SDL_NS_PER_SECOND, kMaxFrameDt);
        prevNs = nowNs;
        const double appTime = static_cast<double>(nowNs - startNs) / SDL_NS_PER_SECOND;   // 연출 타이머 기준
        const vc::sim::TimeSec nowSec = vc::sim::NowSec();                                   // 게임 시계 (실제 시각)

        // ── 3. 시뮬레이션 > 연출 ──
        scene.OnReturned(camp.Update(nowSec), appTime);
        const vc::presentation::StripLayout layout =
            vc::presentation::StripLayout::Make(strip.GetWidth(), strip.GetPanelHeight(), strip.GetHeight());
        scene.Update(camp, layout, dt, appTime);

        // ── 4. 클릭 통과: 모닥불 / 모험가 / 패널 위가 아니면 바탕화면으로 ──
        float gx = 0.0f;
        float gy = 0.0f;
        SDL_GetGlobalMouseState(&gx, &gy);
        int wx = 0;
        int wy = 0;
        SDL_GetWindowPosition(strip.GetWindow(), &wx, &wy);
        const SDL_FPoint local{ gx - wx, gy - wy };

        const SDL_FRect panelRect{ layout.fireCenterX - kPanelWidth * 0.5f, 0.0f,
                                   kPanelWidth, static_cast<float>(strip.GetPanelHeight()) };
        const bool overPanel = panelOpen && SDL_PointInRectFloat(&local, &panelRect);
        const bool overScene = scene.HitTest(local).kind != vc::presentation::StripHit::Kind::None;
        strip.SetClickThrough(!overPanel && !overScene);

        // ── 5. 그리기 ──
        SDL_Renderer* r = strip.GetRenderer();
        SDL_SetRenderDrawColor(r, 0, 0, 0, 0);   // 완전 투명으로 지움
        SDL_RenderClear(r);
        scene.Draw(r, camp, appTime, nowSec);

        // ImGui는 패널이나 말풍선이 있을 때만 (없으면 프레임 자체를 건너뛴다)
        if (panelOpen || scene.HasOverlay(appTime))
        {
            imgui.BeginFrame();
            scene.DrawOverlay(ImGui::GetForegroundDrawList(), appTime);

            if (panelOpen)
            {
                ImGui::SetNextWindowPos(ImVec2(panelRect.x, 0.0f));
                ImGui::SetNextWindowSize(ImVec2(kPanelWidth, static_cast<float>(kPanelHeight) - 4.0f));
                const ImGuiWindowFlags flags =
                    ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse;

                // &panelOpen: 제목줄의 X를 누르면 false → 다음 프레임에 창이 줄어든다
                if (ImGui::Begin("모닥불 캠프", &panelOpen, flags))
                {
                    ApplyPanelAction(camp, vc::presentation::DrawCampPanel(camp, panelState, nowSec), nowSec);
                }
                ImGui::End();   //Begin이 false를 돌려줘도 End는 항상 호출
            }

            imgui.EndFrame(r);
        }

        // ── 6. 저장: 이번 프레임에 상태가 바뀌었으면 (출발 - 귀환 - 정리 - 건설 - 제작 - 장착) ──
        if (camp.ConsumeDirty())
        {
            SaveCamp(camp, savePath);
        }

        SDL_RenderPresent(r);

        // vsync 대신 프레임 제한 (저전력). 패널이 열려 있으면 30fps
        const Uint64 targetNs = SDL_NS_PER_SECOND / (panelOpen ? kPanelFps : kTargetFps);
        const Uint64 elapsedNs = SDL_GetTicksNS() - frameStartNs;
        if (elapsedNs < targetNs)
        {
            SDL_DelayNS(targetNs - elapsedNs);
        }
    }

    // ── 정리: 저장 > 텍스처(장면 · ImGui) > 트레이 > 창(렌더러) ──
    SaveCamp(camp, savePath);
    scene.Destroy();
    imgui.Shutdown();
    tray.Destroy();
    strip.Destroy();
    SDL_Quit();
    return 0;
}