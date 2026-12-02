// Visibon Camp — 기술 프로토타입 1단계
// 메인 게임 루프, 화면 그리기 담당
// 목표: 작업 표시줄 위 투명 띠에 모닥불이 타오르고, 모험가 한 명이 옆을 걸어 다닌다.
// 종료: 트레이 메뉴 "종료" (개발 중에는 띠를 클릭해 포커스를 준 뒤 ESC도 가능)

#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include <cmath>
#include <string>
#include <filesystem>
#include <algorithm>
#include <vector>
#include <array>

#include "Core/Paths.h"
#include "Core/SaveFile.h"

#include "Data/DataLoader.h"

#include "Platform/AppPaths.h"
#include "Platform/StripWindow.h"
#include "Platform/TrayIcon.h"

#include "Presentation/PlaceholderArt.h"
#include "Presentation/RenderConstants.h"
#include "Presentation/SpriteSheet.h"   
#include "Presentation/Walker.h"
#include "Presentation/CampPanel.h"

#include "Simulation/Camp.h"

// 자주 쓰는 상수는 이름만 끌어온다 (.cpp에서만! 헤더에 using을 쓰면 include하는 모든 파일에 퍼진다)
using vc::presentation::kPixelScale;
using vc::presentation::kSpriteSize;
using vc::presentation::kSpriteDrawSize;

namespace
{
    constexpr int kStripHeight = 96;   // 기획서: 띠 높이 약 96px
    constexpr int kTargetFps = 15;     // 기획서: 애니메이션 12~15fps

    constexpr double kFlareSec = 2.5;    // 귀환 시 모닥불이 타오르는 시간
    constexpr double kBubbleSec = 6.0;   // 말풍선 표시 시간 (마지막 1초는 흐려짐)

    constexpr float kWalkRange = 200.0f;       // 모닥불 중심에서 좌우로 걸어갈 거리(px)
    constexpr double kMaxFrameDt = 0.1;        // 숨김 후 복귀 등으로 dt가 튀는 것 방지

    // ======= 세이브&로드 ======= 
    // %APPDATA%\Visibon\VisibonCamp\save.json (폴더는 SDL이 만들어 줌!)
   
    void SaveCamp(const vc::sim::Camp& camp, const std::filesystem::path& path)
    {
        if (!vc::core::WriteJsonAtomic(path, camp.ToJson()))
        {
            SDL_Log("[세이브] 저장 실패: %s", path.string().c_str());
        }
    }

    // 화면에서 모험가가 어떤 연출 중인지 (Simulation 상태와 별개의 enum)
    enum class AdventurerVisual { Patrol, Leaving, Away, Arriving };

    // 모험가 한 명의 "화면 쪽" 상태 묶음 (Simulation 상태와 별개)
    struct AdventurerView
    {
        vc::presentation::Walker walker;
        AdventurerVisual visual = AdventurerVisual::Patrol;
        SDL_FRect lastRect{};   // 지난 프레임의 영역 (클릭 판정용)

        bool pendingBubble = false; //말풍선 상태
        double bubbleUntil = 0.0f; //말풍선 유지 시간
    };

    //직업별 임시 색 (직업 스프라이트가 생기기 전까지)
    SDL_Color JobTint(vc::sim::Job job)
    {
        switch (job)
        {
        case vc::sim::Job::Warrior: return { 255, 160, 150, 255 };   // 붉은빛
        case vc::sim::Job::Ranger:  return { 255, 255, 255, 255 };   // 원래 색
        case vc::sim::Job::Mage:    return { 160, 180, 255, 255 };   // 푸른빛
        case vc::sim::Job::Cleric:  return { 255, 235, 150, 255 };   // 금빛
        }
        return { 255, 255, 255, 255 };
    }

    //Simulation 상태 > 화면 연출
    void UpdateAdventurerView(AdventurerView& view, vc::sim::AdventurerState simState,
        double dt, float offscreenX, float homeX)
    {
        using vc::sim::AdventurerState;
        switch (view.visual)
        {
        case AdventurerVisual::Patrol:
            if (simState == AdventurerState::OnExpedition)
            {
                view.visual = AdventurerVisual::Leaving;
                view.walker.WalkTo(offscreenX);
            }
            break;
        case AdventurerVisual::Leaving:
            if (view.walker.HasArrived()) view.visual = AdventurerVisual::Away;
            break;
        case AdventurerVisual::Away:
            if (simState != AdventurerState::OnExpedition)
            {
                view.visual = AdventurerVisual::Arriving;
                view.walker.centerX = offscreenX;
                view.walker.WalkTo(homeX);
            }
            break;
        case AdventurerVisual::Arriving:
            if (view.walker.HasArrived()) view.visual = AdventurerVisual::Patrol;
            break;
        }

        if (view.visual != AdventurerVisual::Away)
        {
            view.walker.Update(dt);
        }
    }

    constexpr int kPanelHeight = 400;       // 기획서: 띠 위로 약 400px
    constexpr float kPanelWidth = 560.0f;
    constexpr int kPanelFps = 30;           // 패널이 열려 있을 땐 UI 반응을 위해 조금 더 자주

    // ImGui 한글 글꼴. 개발 중엔 Windows 기본 "맑은 고딕"
    // (배포 때는 라이선스가 자유로운 픽셀 글꼴을 assets/fonts에 넣어 교체할 것)
    void SetupImGuiFont()
    {
        const char* kFontPath = "C:/Windows/Fonts/malgun.ttf";
        if (std::filesystem::exists(kFontPath))
        {
            ImGui::GetIO().Fonts->AddFontFromFileTTF(kFontPath, 16.0f);
        }
        else
        {
            SDL_Log("Korean font not found: %s (Korean text will show as ?)", kFontPath);
        }
    }
 
}

//SDL_Init → StripWindow 생성 → 루프 순서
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

    //SDL 초기화 직후 게임 데이터 읽기.
    vc::sim::GameData gameData; {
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
    // 개발용 45배속: 15분 → 20초, 1시간 → 80초, 4시간 → 320초
    for (vc::sim::Region& region : gameData.regions)
    {
        region.durationSec = std::max<vc::sim::TimeSec>(10, region.durationSec / 45);
    }
#endif

    vc::platform::StripWindow strip;
    if (!strip.Create({.height = kStripHeight, .alwaysOnTop = true}))
    {
        SDL_Quit();
        return 1;
    }

    vc::sim::Camp camp;
    camp.Init(gameData);

    // 세이브 불러오기 -> 이후 첫 Update에서 오프라인 동안 끝난 원정이 정산된다
    const std::filesystem::path savePath = vc::platform::GetSavePath();
    if (std::filesystem::exists(savePath))
    {
        const auto loaded = vc::core::ReadJson(savePath);
        if (loaded && camp.LoadFromJson(*loaded))
        {
            const long long awaySec = static_cast<long long>(vc::sim::NowSec() - camp.GetLastSeenTime());
            SDL_Log("[세이브] 불러옴 (자리 비운 시간 %lld초)", awaySec);
        }
        else
        {
            // 깨진 세이브는 덮어쓰기 전에 따로 보관 (자동 저장이 곧 덮어쓰므로)
            std::filesystem::path broken = savePath;
            broken += ".broken";
            std::error_code ec;
            std::filesystem::copy_file(savePath, broken, std::filesystem::copy_options::overwrite_existing, ec);
            SDL_Log("[세이브] 불러오기 실패 → 새로 시작 (save.json.broken에 보관)");
        }
    }

    //**************************
    //메인 루프 시작점
    //**************************

    vc::platform::TrayIcon tray;
    tray.Create(strip);     // 실패해도 게임은 계속 돌게 (로그만)

    // ── Dear ImGui ──
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;   // imgui.ini 안 만들기 (패널 위치는 코드로 고정)
    ImGui::StyleColorsDark();
    SetupImGuiFont();
    ImGui_ImplSDL3_InitForSDLRenderer(strip.GetWindow(), strip.GetRenderer());   // 입력·창
    ImGui_ImplSDLRenderer3_Init(strip.GetRenderer());                            // 그리기

    bool panelOpen = false;
    vc::presentation::CampPanelState panelState;
    SDL_FRect lastCampfireRect{};   // 지난 프레임의 모닥불 영역 (클릭 판정용)



    //모험가 스프라이트 — 실패해도 모닥불은 계속 보이게 (로그만)
    vc::presentation::SpriteSheet adventurerSheet;
    adventurerSheet.Load(strip.GetRenderer(), vc::core::AssetPath("sprites/travel.png").c_str(), kSpriteSize, kSpriteSize);

    // 직업별 스프라이트 (jobs.json의 "sprite"). 파일이 없으면 비워 두고 adventurerSheet + 색으로 대신 그린다
    std::array<vc::presentation::SpriteSheet, vc::sim::kJobCount> jobSheets;
    for (const vc::sim::JobDef& def : gameData.jobs)
    {
        if (def.sprite.empty()) continue;

        const std::string path = vc::core::AssetPath(def.sprite);
        if (!std::filesystem::exists(vc::core::PathFromUtf8(path)))
        {
            SDL_Log("Job sprite not found (using fallback): %s", def.sprite.c_str());
            continue;
        }
        jobSheets[static_cast<int>(def.job)].Load(strip.GetRenderer(), path.c_str(), kSpriteSize, kSpriteSize);
    }

    // 직업에 맞는 스프라이트 고르기: 직업 그림이 있으면 그것, 없으면 기본 그림
    auto sheetFor = [&](vc::sim::Job job) -> const vc::presentation::SpriteSheet&
        {
            const vc::presentation::SpriteSheet& sheet = jobSheets[static_cast<int>(job)];
            return sheet.IsLoaded() ? sheet : adventurerSheet;
        };



   // 모험가마다 화면 상태 하나씩
    std::vector<AdventurerView> views(camp.GetAdventurerCount());
    for (int i = 0; i < static_cast<int>(views.size()); ++i)
    {
        AdventurerView& view = views[i];
        view.walker.centerX = strip.GetWidth() * 0.5f - 150.0f + 100.0f * i;   // 모닥불 주변에 흩어 놓기
        view.walker.speed = 24.0f + 4.0f * i;                                 // 속도를 조금씩 달리해 겹쳐 걷지 않게
        view.walker.dir = (i % 2 == 0) ? 1 : -1;
        if (camp.GetAdventurer(i).state == vc::sim::AdventurerState::OnExpedition)
        {
            view.visual = AdventurerVisual::Away;   // 원정 중에 껐다 켰으면 화면 밖에서 시작
        }
    }

    const Uint64 startNs = SDL_GetTicksNS();
    Uint64 prevNs = startNs;                  // dt 계산용 (지난 프레임 시각)
    bool running = true;
    
    double flareUntil = 0.0;   // 모닥불 타오름이 끝나는 시각 

    while (running)
    {
        const Uint64 frameStartNs = SDL_GetTicksNS();


        //**************************
        //    !!!이벤트 영역!!!
        //**************************

        SDL_Event e;
        while (SDL_PollEvent(&e))
        {
            ImGui_ImplSDL3_ProcessEvent(&e);   //마우스·키보드를 ImGui에도 전달
            switch (e.type)
            {
            case SDL_EVENT_QUIT:
                running = false;
                break;
            case SDL_EVENT_KEY_DOWN:
                if (e.key.key == SDLK_ESCAPE)
                {
                    running = false;
                }
                break;
            // 모니터 구성,해상도,작업 표시줄이 바뀌면 다시 하단에 붙인다
            case SDL_EVENT_DISPLAY_ADDED:
            case SDL_EVENT_DISPLAY_REMOVED:
            case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED:
            case SDL_EVENT_DISPLAY_USABLE_BOUNDS_CHANGED:
            case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
                strip.DockToWorkArea();
                break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            {
                // 패널(ImGui) 위의 클릭은 ImGui 몫
                if (e.button.button != SDL_BUTTON_LEFT || ImGui::GetIO().WantCaptureMouse) break;

                const SDL_FPoint p{ e.button.x, e.button.y };
                if (SDL_PointInRectFloat(&p, &lastCampfireRect))
                {
                    panelOpen = !panelOpen;   // 모닥불 클릭 = 패널 열기/닫기
                }
                else
                {
                    for (int i = 0; i < static_cast<int>(views.size()); ++i)
                    {
                        const AdventurerView& view = views[i];
                        if (view.visual != AdventurerVisual::Patrol) continue;
                        if (!SDL_PointInRectFloat(&p, &view.lastRect)) continue;

                        // 돌아온 모험가 = 주머니 정리, 쉬는 모험가 = 그 모험가를 고른 채 패널 열기
                        if (!camp.Collect(i))
                        {
                            panelOpen = true;
                            panelState.selectedAdventurer = i;
                        }
                        break;   // 겹쳐 있으면 맨 앞 한 명만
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

        //숨김 상태 체크
        if (SDL_GetWindowFlags(strip.GetWindow()) & SDL_WINDOW_HIDDEN) { SDL_Delay(1000); continue; }

        // dt: 지난 프레임부터 흐른 시간(초). 숨김 복귀 직후 순간이동하지 않게 상한을 둔다
        const Uint64 nowNs = SDL_GetTicksNS();
        const double dt = SDL_min(static_cast<double>(nowNs - prevNs) / SDL_NS_PER_SECOND, kMaxFrameDt);
        prevNs = nowNs;
        
        //불꽃 귀환 알림 타이머 연출 (앱 시각 + 귀환 상태 받기)
        const double appTime = static_cast<double>(nowNs - startNs) / SDL_NS_PER_SECOND;   // 연출 타이머 기준


        // Simulation: 실제 시각 기준으로 진행
        const vc::sim::TimeSec nowSec = vc::sim::NowSec();
        const std::vector<int> returned = camp.Update(nowSec);   //이번에 돌아온 모험가들
        for (int index : returned)
        {
            flareUntil = appTime + kFlareSec;   // 모닥불이 크게 타오른다
            if (index >= 0 && index < static_cast<int>(views.size()))
            {
                views[index].pendingBubble = true;   // 걸어 들어와 자리에 서면 말풍선
            }
        }

        // 모닥불 위치: 판정과 그리기가 같은 값을 써야 히트 박스가 그림과 겹친다
        const float stripTop = static_cast<float>(strip.GetPanelHeight());
        const float fireCenterX = strip.GetWidth() * 0.5f;
        const float fireBottomY = stripTop + static_cast<float>(strip.GetHeight());
        const SDL_FRect campfireRect{
            fireCenterX - 16.0f * kPixelScale,
            fireBottomY - 32.0f * kPixelScale,
            32.0f * kPixelScale,
            32.0f * kPixelScale};
        lastCampfireRect = campfireRect;


        // 모험가 이동. 범위는 매 프레임 모닥불 기준으로 (띠 폭이 바뀌어도 따라가게)
        // Simulation 상태를 보고 화면 연출을 정한다
        // 모험가가 차지하는 화면 영역(히트 판정&그리기) 기능도 해당 코드로 대체됨
  
                const float offscreenX = static_cast<float>(strip.GetWidth()) + kSpriteDrawSize;   // 오른쪽 화면 밖


        for (int i = 0; i < static_cast<int>(views.size()); ++i)
        {
            AdventurerView& view = views[i];
            view.walker.minX = fireCenterX - kWalkRange;
            view.walker.maxX = fireCenterX + kWalkRange;

            const float homeX = fireCenterX + 60.0f + 30.0f * i;   // 돌아와 설 자리 (겹치지 않게)
            UpdateAdventurerView(view, camp.GetAdventurer(i).state, dt, offscreenX, homeX);
            // 돌아온 모험가가 자리에 도착(Patrol)하는 순간 말풍선 시작
                if (view.pendingBubble && view.visual == AdventurerVisual::Patrol)
                {
                    view.pendingBubble = false;
                    view.bubbleUntil = appTime + kBubbleSec;
                }
            view.lastRect = SDL_FRect{ view.walker.centerX - kSpriteDrawSize * 0.5f,
                                       fireBottomY - kSpriteDrawSize,
                                       kSpriteDrawSize, kSpriteDrawSize };
        }





        //전역 마우스 좌표를 읽음
        float gx, gy;
        SDL_GetGlobalMouseState(&gx, &gy);

        //창 기준 좌표로 바꿈
        int wx, wy;
        SDL_GetWindowPosition(strip.GetWindow(), &wx, &wy);
        const SDL_FPoint local{ gx - wx, gy - wy };

       // ======== 히트 판정. 화면 외부에 있을 경우는 판정에서 제외된다. ======== 
        const SDL_FRect panelRect{ fireCenterX - kPanelWidth * 0.5f, 0.0f,
                                   kPanelWidth, static_cast<float>(strip.GetPanelHeight()) };
        bool overSomething =
            SDL_PointInRectFloat(&local, &campfireRect) ||
            (panelOpen && SDL_PointInRectFloat(&local, &panelRect));

        for (int i = 0; i < static_cast<int>(views.size()); ++i)
        {
            const AdventurerView& view = views[i];
            if (view.visual == AdventurerVisual::Away) continue;
            if (!sheetFor(camp.GetAdventurer(i).job).IsLoaded()) continue;   // 그릴 그림이 없으면 판정도 없음
            if (SDL_PointInRectFloat(&local, &view.lastRect))
            {
                overSomething = true;
            }
        }

        // 모닥불·모험가 위가 아니면 클릭을 뒤(바탕화면)로 통과시킨다
        strip.SetClickThrough(!overSomething);

        //SDL_Renderer : SDL3에서 화면에 그림을 그리는 작업을 담당하는 렌더링 객체(구조체)
        // 알파 0으로 화면을 지워 투명하게 만든 뒤 모닥불 → 모험가 순서로 그림 (모험가가 불 앞에 보이게)
        SDL_Renderer* r = strip.GetRenderer();
        SDL_SetRenderDrawColor(r, 0, 0, 0, 0);  // 완전 투명으로 지움
        SDL_RenderClear(r);

        const float flare = (flareUntil > appTime)
            ? static_cast<float>((flareUntil - appTime) / kFlareSec)   // 1 → 0으로 줄어듦
            : 0.0f;
        vc::presentation::DrawPlaceholderCampfire(r, fireCenterX, fireBottomY, appTime, flare);

        

        // 지은 시설: 모닥불 왼쪽으로 늘어선다 (기획서: 캠프는 옆으로 넓어진다)
        int builtSlot = 0;
        for (int i = 0; i < static_cast<int>(camp.GetData().facilities.size()); ++i)
        {
            if (!camp.IsBuilt(i)) continue;
            vc::presentation::DrawPlaceholderBuilding(r, fireCenterX - 300.0f - 110.0f * builtSlot, fireBottomY, i);
            ++builtSlot;
        }

        // ── ImGui 프레임: 패널 UI 만들기 ──
        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();

        // 귀환 말풍선 (ImGui 전경 그리기: 패널 창 없이도 한글을 그릴 수 있다)
        ImDrawList* foreground = ImGui::GetForegroundDrawList();
        for (const AdventurerView& view : views)
        {
            if (view.bubbleUntil <= appTime || view.visual == AdventurerVisual::Away) continue;

            const double remaining = view.bubbleUntil - appTime;
            const float alpha = static_cast<float>(remaining < 1.0 ? remaining : 1.0);   // 마지막 1초 흐려짐
            // 머리 오른쪽 위. 띠 오른쪽 끝을 넘지 않게
            const float bubbleX = SDL_min(view.lastRect.x + view.lastRect.w * 0.6f,
                static_cast<float>(strip.GetWidth()) - 110.0f);
            vc::presentation::DrawSpeechBubble(foreground, bubbleX, stripTop + 2.0f, "다녀왔어요!", alpha);
        }

        if (panelOpen)
        {
            ImGui::SetNextWindowPos(ImVec2(panelRect.x, 0.0f));
            ImGui::SetNextWindowSize(ImVec2(kPanelWidth, static_cast<float>(kPanelHeight) - 4.0f));
            const ImGuiWindowFlags flags =
                ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse;

            // &panelOpen: 제목줄의 X 버튼을 누르면 false가 된다 → 다음 프레임 (e)에서 창이 줄어든다
            if (ImGui::Begin("모닥불 캠프", &panelOpen, flags))
            {
                const vc::presentation::PanelAction action =
                    vc::presentation::DrawCampPanel(camp, panelState, nowSec);

                if (action.startExpedition) camp.StartExpedition(action.adventurerIndex, action.regionIndex, nowSec);
                if (action.collect)         camp.Collect(action.adventurerIndex);
                if (action.buildFacility >= 0)  camp.Build(action.buildFacility);
                if (action.craftEquipment >= 0) camp.Craft(action.craftEquipment);
                if (action.equipEquipment >= 0) camp.Equip(action.adventurerIndex, action.equipEquipment);
                if (action.unequipSlot >= 0)    camp.Unequip(action.adventurerIndex, action.unequipSlot);
            }
            ImGui::End();   // ※ Begin이 false를 돌려줘도 End는 항상 호출
        }

        //저장은 여기 한 곳 + 종료 시에만 저장함.
        if (camp.ConsumeDirty()) { SaveCamp(camp, savePath); }
        
        ImGui::Render();   // 그릴 데이터 확정 (실제로 화면에 그리는 건 아래에서)



        //**********************
        //  실제 그리는 부분! 
        //**********************
        for (int i = 0; i < static_cast<int>(views.size()); ++i)
        {
            const AdventurerView& view = views[i];
            if (view.visual == AdventurerVisual::Away) continue;
            const vc::sim::Adventurer& simAdventurer = camp.GetAdventurer(i);

            const vc::presentation::SpriteSheet& sheet = sheetFor(simAdventurer.job);
            if (sheet.IsLoaded())
            {
                // 직업 그림이면 원래 색, 대체 그림이면 직업 색을 입힌다
                const bool hasOwnSprite = &sheet != &adventurerSheet;
                const SDL_Color tint = hasOwnSprite ? SDL_Color{ 255, 255, 255, 255 } : JobTint(simAdventurer.job);
                sheet.SetTint(tint.r, tint.g, tint.b);
                sheet.Draw(r,
                    view.walker.GetCurrentFrame(sheet.GetFrameCount()),
                    view.lastRect.x, view.lastRect.y,
                    static_cast<float>(kPixelScale),
                    view.walker.IsFacingLeft());
            }

            // 돌아와서 정리 대기 중이면 발밑에 전리품 가방
            if (view.visual == AdventurerVisual::Patrol &&
                simAdventurer.state == vc::sim::AdventurerState::Returned)
            {
                const SDL_FRect bag{ view.lastRect.x + view.lastRect.w - 6.0f * kPixelScale,
                                     fireBottomY - 7.0f * kPixelScale,
                                     6.0f * kPixelScale, 6.0f * kPixelScale };
                SDL_SetRenderDrawColor(r, 196, 150, 60, 255);
                SDL_RenderFillRect(r, &bag);
            }
        }

        // 원정 진행 바: 원정 수만큼 모닥불 위에 나란히 (귀환이 빠른 순)
        const std::vector<vc::sim::Expedition>& expeditions = camp.GetExpeditions();
        if (!expeditions.empty())
        {
            const float barW = 32.0f * kPixelScale;
            const float gap = 6.0f;
            const float count = static_cast<float>(expeditions.size());
            const float totalW = count * barW + (count - 1.0f) * gap;

            for (size_t k = 0; k < expeditions.size(); ++k)
            {
                const float x = fireCenterX - totalW * 0.5f + static_cast<float>(k) * (barW + gap);
                const SDL_FRect back{ x, stripTop + 4.0f, barW, 6.0f };
                const SDL_FRect fill{ x, back.y, barW * expeditions[k].GetProgress(nowSec), back.h };
                SDL_SetRenderDrawColor(r, 40, 30, 20, 180);
                SDL_RenderFillRect(r, &back);
                SDL_SetRenderDrawColor(r, 240, 190, 80, 255);
                SDL_RenderFillRect(r, &fill);
            }
        }


        // 보유 금화 (임시: SDL 내장 8x8 디버그 글꼴, ASCII만 가능)
        char goldText[32];
        SDL_snprintf(goldText, sizeof(goldText), "Gold %d", camp.GetInventory()[vc::sim::Resource::Gold]);
        const float textW = static_cast<float>(SDL_strlen(goldText) * SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE);
        const float textX = fireCenterX - textW * 0.5f;   // 모닥불 가운데 정렬
        const float textY = stripTop + 14.0f;             // 금화 소지량 위치!

        SDL_SetRenderDrawColor(r, 0, 0, 0, 200);          // 그림자 (바탕화면 위에서도 읽히게)
        SDL_RenderDebugText(r, textX + 1.0f, textY + 1.0f, goldText);
        SDL_SetRenderDrawColor(r, 255, 220, 120, 255);    // 금색 글씨
        SDL_RenderDebugText(r, textX, textY, goldText);


        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), r);
        SDL_RenderPresent(r);

        // vsync 대신 프레임 제한 (저전력). 패널이 열려 있으면 30fps
        const Uint64 targetNs = SDL_NS_PER_SECOND / (panelOpen ? kPanelFps : kTargetFps);
        const Uint64 elapsedNs = SDL_GetTicksNS() - frameStartNs;
        if (elapsedNs < targetNs)
        {
            SDL_DelayNS(targetNs - elapsedNs);
        }
    }


    SaveCamp(camp, savePath);   // 종료 시 저장 (트레이 "종료"·ESC)

    // ImGui가 만든 글꼴 텍스처도 렌더러보다 먼저 지워야 한다
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();

    for (vc::presentation::SpriteSheet& sheet : jobSheets)
    {
        sheet.Destroy();
    }

    // 정리 순서: 텍스처 -> 트레이 -> 창(렌더러). 텍스처는 렌더러보다 먼저 지워야 한다
    adventurerSheet.Destroy();
    tray.Destroy();
    strip.Destroy();
    SDL_Quit();
    return 0;
}
