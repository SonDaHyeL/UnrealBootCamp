#include "App/Game.h"

#include <algorithm>
#include <string>

#include <imgui.h>

#include "Core/Paths.h"
#include "Core/SaveFile.h"
#include "Data/DataLoader.h"
#include "Platform/AppPaths.h"
#include "App/SettingsFile.h"

namespace vc::app
{
    namespace
    {
        using presentation::StripHit;
        using presentation::StripLayout;

        constexpr int kStripHeight = 96;        // 기획서: 띠 높이 약 96px
        constexpr int kHeadroom = 48;           // 띠 위 투명 공간 (16도트). 그린 곳만 화면을 가린다
        constexpr int kTargetFps = 15;          // 기획서: 애니메이션 12~15fps
        constexpr int kPanelFps = 30;           // 패널이 열려 있을 땐 UI 반응을 위해 조금 더 자주
        constexpr int kPanelHeight = 400;       // 기획서: 띠 위로 약 400px
        constexpr float kPanelWidth = 560.0f;
        constexpr float kWheelStepPx = 120.0f;   // 휠 한 칸에 움직이는 거리
        constexpr double kMaxFrameDt = 0.1;     // 숨김 후 복귀 등으로 dt가 튀는 것 방지
        constexpr Uint64 kFullscreenCheckNs = 2 * SDL_NS_PER_SECOND;   // 전체화면 앱 검사 간격 (저전력)


        // 게임 데이터 읽기. 실패하면 에러 창 (데이터 없이는 게임을 돌릴 수 없다)
        bool LoadGameDataOrAlert(sim::GameData& out)
        {
            std::string error;
            if (!data::LoadGameData(core::PathFromUtf8(core::AssetPath("data")), out, error))
            {
                const std::string message = "게임 데이터를 읽지 못했습니다.\n\n" + error;
                SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Visibon Camp", message.c_str(), nullptr);
                return false;
            }
#ifdef _DEBUG
            // 개발용 45배속: 15분 → 20초, 1시간 → 80초, 4시간 → 320초
            for (sim::Region& region : out.regions)
            {
                region.durationSec = std::max<sim::TimeSec>(10, region.durationSec / 45);
            }
            out.rules.fatigueRecoverSecPerPoint /= 45.0;   // 1분에 1 → 1.3초에 1
            out.rules.injuryDurationSec = std::max<sim::TimeSec>(10, out.rules.injuryDurationSec / 45);   // 30분 → 40초
#endif
            return true;
        }

        // 세이브 불러오기. 실패하면 깨진 파일을 .broken으로 보관하고 새 게임으로 계속
        void LoadCampOrBackup(sim::Camp& camp, const std::filesystem::path& savePath)
        {
            if (!std::filesystem::exists(savePath)) return;

            const auto loaded = core::ReadJson(savePath);
            if (loaded && camp.LoadFromJson(*loaded))
            {
                const long long awaySec = static_cast<long long>(sim::NowSec() - camp.GetLastSeenTime());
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
        void ApplyPanelAction(sim::Camp& camp, const presentation::PanelAction& action, sim::TimeSec now)
        {
            if (action.startExpedition)     camp.StartExpedition(action.party, action.regionIndex, now);
            if (action.collect)             camp.Collect(action.adventurerIndex);
            if (action.buildFacility >= 0)  camp.Build(action.buildFacility);
            if (action.craftEquipment >= 0) camp.Craft(action.craftEquipment);
            if (action.equipEquipment >= 0) camp.Equip(action.adventurerIndex, action.equipEquipment);
            if (action.unequipSlot >= 0)    camp.Unequip(action.adventurerIndex, action.unequipSlot);
            if (action.moveItem)            camp.MoveItem(action.moveFrom, action.moveTo, action.moveCount);
            if (action.upgradeCamp)         camp.UpgradeCamp();
            if (action.hireCandidate >= 0)  camp.Hire(action.hireCandidate);   // 장면은 다음 Update에서 새 사람을 걸어 들어오게 한다
            if (action.rerollCandidates)    camp.RerollCandidates(now);
            if (action.acceptWanderer >= 0) camp.AcceptWanderer(action.acceptWanderer);
            if (action.contractMercenary >= 0) camp.Contract(action.contractMercenary);
            if (action.enlistMercenary >= 0)   camp.Enlist(action.enlistMercenary);
            if (action.continueAfterEnding) camp.ContinueAfterEnding();
            if (action.buyPerk >= 0)        camp.BuyPerk(action.buyPerk);
            // becomeLegend는 장면까지 다시 만들어야 해서 Game::DrawPanel이 직접 처리
        }
    }

    // ───────── 준비 · 정리 ─────────

    Game::~Game()
    {
        Shutdown();
    }

    bool Game::Init()
    {
        SDL_SetAppMetadata("Visibon Camp", "0.1.0", "com.visibon.camp");
        if (!SDL_Init(SDL_INIT_VIDEO))
        {
            SDL_Log("SDL_Init failed: %s", SDL_GetError());
            return false;
        }
        m_sdlReady = true;

        sim::GameData gameData;
        if (!LoadGameDataOrAlert(gameData)) return false;

        // 설정은 창보다 먼저 (항상 위 · 투명도를 처음부터 적용)
        m_settingsPath = platform::GetSettingsPath();
        m_display = LoadSettings(m_settingsPath);
        m_savedDisplay = m_display;

        if (!m_strip.Create({ .height = kStripHeight, .headroom = kHeadroom, .alwaysOnTop = m_display.alwaysOnTop })) return false;
        m_strip.SetOpacity(m_display.opacity);

        m_camp.Init(gameData);   // Camp가 데이터를 복사해 가지므로 gameData는 지역 변수로 충분
        m_savePath = platform::GetSavePath();
        LoadCampOrBackup(m_camp, m_savePath);

        m_tray.Create();   // 실패해도 게임은 계속 (로그만)
        m_imgui.Init(m_strip.GetWindow(), m_strip.GetRenderer());
        m_scene.Init(m_strip.GetRenderer(), m_camp, static_cast<float>(m_strip.GetWidth()));
        m_background.LoadArt(m_strip.GetRenderer());   // 원경 그림 (없으면 실루엣)

        m_startNs = SDL_GetTicksNS();
        m_prevNs = m_startNs;
        m_initialized = true;

        ScheduleNextTalk(0.0);
        return true;
    }

    void Game::Shutdown()
    {
        if (!m_sdlReady) return;   // 아무것도 안 했거나 이미 정리함

        if (m_initialized)   // 다 준비된 경우에만 (빈 캠프로 세이브를 덮어쓰지 않게)
        {
            Save();
            SaveSettingsIfChanged(true);
        }

        // 정리 순서: 텍스처(장면 · ImGui) → 트레이 → 창(렌더러) → SDL
        m_scene.Destroy();
        m_background.Destroy();
        m_imgui.Shutdown();
        m_tray.Destroy();
        m_strip.Destroy();
        SDL_Quit();

        m_initialized = false;
        m_sdlReady = false;
    }

    // ───────── 메인 루프 ─────────

    void Game::Run()
    {
        if (!m_initialized) return;

        m_running = true;
        while (m_running)
        {
            const Uint64 frameStartNs = SDL_GetTicksNS();

            HandleEvents();
            if (m_camp.IsEndingPending())   // 엔딩은 고를 때까지 큰 책이 닫히지 않는다 (쪽지는 닫는다)
            {
                m_panelOpen = true;
                m_panelState.openNotes.clear();
            }
            SyncPanelHeight();
            ApplyWindowSettings();
            UpdateVisibility(frameStartNs);   // 숨김 검사보다 먼저: 숨어 있는 동안에도 전체화면이 끝났는지 본다
            SaveSettingsIfChanged(false);

            // 숨김 상태면 최대 1초 쉰다. 그 사이 이벤트(트레이 메뉴 등)가 오면 바로 깬다
            // (시간은 절대 시각이라 다시 켜면 따라잡는다)
            if (SDL_GetWindowFlags(m_strip.GetWindow()) & SDL_WINDOW_HIDDEN)
            {
                SDL_WaitEventTimeout(nullptr, 1000);
                continue;
            }

            // 시간
            const Uint64 nowNs = SDL_GetTicksNS();
            const double dt = SDL_min(static_cast<double>(nowNs - m_prevNs) / SDL_NS_PER_SECOND, kMaxFrameDt);
            m_prevNs = nowNs;
            const double appTime = static_cast<double>(nowNs - m_startNs) / SDL_NS_PER_SECOND;
            const sim::TimeSec nowSec = sim::NowSec();

            // 시뮬레이션 → 연출
            const std::vector<int> returned = m_camp.Update(nowSec);
            for (int index : m_camp.ConsumeDepartures())   // 떠난 용병: 장면 · 패널의 모험가 번호를 먼저 맞춘다
            {
                m_scene.OnAdventurerRemoved(index);
                presentation::OnAdventurerRemoved(m_panelState, index);
            }
            m_scene.OnReturned(returned, appTime);   // (귀환 번호는 떠난 뒤 기준)
            const StripLayout layout = StripLayout::Make(m_strip.GetWidth(), m_strip.GetPanelHeight(),
                m_strip.GetHeadroom(), m_strip.GetHeight());
            m_scene.Update(m_camp, layout, dt, appTime);
            m_sky.Update(layout, m_display, m_background.GetHour(), dt, appTime);
            UpdateCampfireTalk(appTime);   // 쉬는 두 사람의 모닥불 대화
            UpdateMonologue(appTime);      // 쉬는 한 사람의 혼잣말
            PlaceNotes(layout);

            // 마우스: 한 번만 계산해서 말풍선과 클릭 통과가 같이 쓴다
            const SDL_FPoint mouse = GetMouseInWindow();
            const bool overPanel = IsOverUi(layout, mouse);
            m_overUi = overPanel;   // 다음 프레임의 클릭 · 휠이 쓴다 (ImGui의 WantCaptureMouse는 옛 마우스 위치 기준일 수 있어서)
            m_scene.UpdateHover(m_camp, mouse, !overPanel, appTime);
            UpdateClickThrough(overPanel, mouse);

            Render(layout, appTime, nowSec);

            // 저장: 이번 프레임에 상태가 바뀌었으면
            if (m_camp.ConsumeDirty()) Save();

            LimitFrameRate(frameStartNs);
        }
    }

    void Game::HandleEvents()
    {
        SDL_Event e;
        while (SDL_PollEvent(&e))
        {
            if (e.type != 0 && e.type == m_tray.GetEventType())   // 트레이 메뉴의 요청
            {
                HandleTrayCommand(e.user.code);
                continue;
            }

            if (AnyUiOpen())   // 패널 · 쪽지가 열려 있을 때만 ImGui에 입력 전달
            {
                // 클릭 통과가 막 풀린 창은 마우스 이동을 못 받아 ImGui가 옛 위치를 들고 있다
                // → 누르기 · 떼기 · 휠 전에 지금 위치를 먼저 알려 준다
                if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_MOUSE_BUTTON_UP ||
                    e.type == SDL_EVENT_MOUSE_WHEEL)
                {
                    const SDL_FPoint mouse = GetMouseInWindow();
                    ImGui::GetIO().AddMousePosEvent(mouse.x, mouse.y);
                }
                m_imgui.ProcessEvent(e);
            }

            switch (e.type)
            {
            case SDL_EVENT_QUIT:
                m_running = false;
                break;
            case SDL_EVENT_KEY_DOWN:
                if (e.key.key == SDLK_ESCAPE) m_running = false;
                break;
                // 모니터 구성 · 해상도 · 작업 표시줄이 바뀌면 다시 하단에 붙인다
            case SDL_EVENT_DISPLAY_ADDED:
            case SDL_EVENT_DISPLAY_REMOVED:
            case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED:
            case SDL_EVENT_DISPLAY_USABLE_BOUNDS_CHANGED:
            case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
                m_strip.DockToWorkArea();
                break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
                // 이벤트 좌표 대신 지금 마우스 위치: 클릭 통과 중엔 창이 마우스 이동을 못 받아서,
                // 통과가 풀린 직후의 첫 클릭은 이벤트 좌표가 옛 위치(처음엔 0,0)로 온다
                if (e.button.button == SDL_BUTTON_LEFT) HandleClick(GetMouseInWindow());
                break;
            case SDL_EVENT_MOUSE_WHEEL:
            {
                if (m_overUi) break;   // 패널 · 쪽지 위의 휠은 ImGui 스크롤
                // 세로 휠(y)과 가로 휠(x) 둘 다 받는다. 위로 굴리면 왼쪽(시설 쪽)으로
                float amount = e.wheel.x - e.wheel.y;
                if (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) amount = -amount;   // "자연스러운 스크롤" 설정
                m_scene.ScrollBy(amount * kWheelStepPx);
                break;
            }
            default:
                break;
            }
        }
    }

    void Game::HandleClick(SDL_FPoint point)
    {
        if (m_overUi) return;   // 패널 · 쪽지 위의 클릭은 ImGui 몫

        const StripHit hit = m_scene.HitTest(point);
        if (hit.interaction != presentation::Interaction::Click) return;   // 장식 · 빈 곳: 클릭은 막되 아무 일 없음

        if (hit.kind == StripHit::Kind::Campfire)
        {
            m_panelOpen = !m_panelOpen;   // 모닥불 클릭 = 패널 열기/닫기
        }
        else if (hit.kind == StripHit::Kind::Adventurer && hit.canInteract)
        {
            // 돌아온 모험가 = 주머니 정리, 그 밖엔 그 모험가의 쪽지(장착 · 가방) 열기/닫기
            if (!m_camp.Collect(hit.adventurerIndex))
            {
                m_panelState.selectedAdventurer = hit.adventurerIndex;   // 큰 책을 열면 이 사람이 골라져 있게
                presentation::ToggleNote(m_panelState, presentation::AdventurerNoteId(hit.adventurerIndex));
            }
        }
        else if (hit.kind == StripHit::Kind::Building)
        {
            presentation::ToggleNote(m_panelState, hit.facilityIndex);   // 건물 클릭 = 그 건물의 쪽지 열기/닫기
        }
    }

    void Game::SyncPanelHeight()
    {
        // 패널(X 버튼으로 닫힌 경우 포함)과 머리 공간 설정을 창 높이에 반영. 바뀔 때만
        const int wantPanel = AnyUiOpen() ? kPanelHeight : 0;
        if (m_strip.GetPanelHeight() != wantPanel) m_strip.SetPanelHeight(wantPanel);

        const int wantHeadroom = m_display.headroom ? kHeadroom : 0;
        if (m_strip.GetHeadroom() != wantHeadroom) m_strip.SetHeadroom(wantHeadroom);
    }

    SDL_FPoint Game::GetMouseInWindow() const
    {
        float gx = 0.0f;
        float gy = 0.0f;
        SDL_GetGlobalMouseState(&gx, &gy);   // 창이 클릭 통과 중이어도 위치는 알 수 있다
        int wx = 0;
        int wy = 0;
        SDL_GetWindowPosition(m_strip.GetWindow(), &wx, &wy);
        return SDL_FPoint{ gx - static_cast<float>(wx), gy - static_cast<float>(wy) };
    }

    void Game::UpdateClickThrough(bool overPanel, SDL_FPoint mouse)
    {
        const bool overScene = m_scene.HitTest(mouse).kind != StripHit::Kind::None;
        // 아무것도 없으면 바탕화면으로. 설정에서 끄면 띠 전체가 클릭을 받는다
        m_strip.SetClickThrough(m_display.clickThrough && !overPanel && !overScene);
    }

    // ───────── 설정 · 창 ─────────

    void Game::HandleTrayCommand(Sint32 command)
    {
        switch (command)
        {
        case platform::TrayIcon::kToggleVisible: m_userHidden = !m_userHidden; break;
        case platform::TrayIcon::kToggleOnTop:   m_display.alwaysOnTop = !m_display.alwaysOnTop; break;   // 설정에도 저장된다
        default: break;
        }
    }

    void Game::ApplyWindowSettings()
    {
        // 둘 다 바뀔 때만 실제로 OS를 부른다
        m_strip.SetAlwaysOnTop(m_display.alwaysOnTop);
        m_strip.SetOpacity(m_display.opacity);   // 패널에도 적용 (슬라이더를 끌며 바로 보이게)
        m_tray.SetOnTopChecked(m_display.alwaysOnTop);
        m_tray.SetVisibleChecked(!m_userHidden);
    }

    void Game::UpdateVisibility(Uint64 nowNs)
    {
        if (!m_display.autoHideFullscreen)
        {
            m_autoHidden = false;   // 설정을 끄면 바로 다시 보이게
        }
        else if (nowNs >= m_nextFullscreenCheckNs)
        {
            m_nextFullscreenCheckNs = nowNs + kFullscreenCheckNs;
            m_autoHidden = platform::IsFullscreenAppRunning();
        }

        SDL_Window* window = m_strip.GetWindow();
        const bool wantHidden = m_userHidden || m_autoHidden;
        const bool isHidden = (SDL_GetWindowFlags(window) & SDL_WINDOW_HIDDEN) != 0;
        if (wantHidden == isHidden) return;

        if (wantHidden)
        {
            SDL_HideWindow(window);
        }
        else
        {
            SDL_ShowWindow(window);
            m_strip.DockToWorkArea();   // 숨어 있는 동안 작업 표시줄 · 해상도가 바뀌었을 수 있다
        }
    }

    void Game::SaveSettingsIfChanged(bool force)
    {
        if (m_display == m_savedDisplay) return;
        if (!force && ImGui::IsAnyItemActive()) return;   // 슬라이더를 끄는 중이면 놓은 뒤에 한 번만

        if (SaveSettings(m_settingsPath, m_display)) m_savedDisplay = m_display;
        else SDL_Log("[settings] save failed: %s", m_settingsPath.string().c_str());
    }

    void Game::Render(const StripLayout& layout, double appTime, sim::TimeSec nowSec)
    {
        SDL_Renderer* r = m_strip.GetRenderer();
        SDL_SetRenderDrawColor(r, 0, 0, 0, 0);   // 완전 투명으로 지움
        SDL_RenderClear(r);
        // 배경 → 띠 장면 (조명을 입혀서)
        m_background.Update(m_display);
        m_background.DrawBack(r, layout, m_display, m_scene.GetCameraX(),
            m_scene.GetContentLeft(), m_scene.GetContentRight(), m_camp.GetCampStage());
        m_sky.Draw(r, layout, m_display, m_scene.GetCameraX(), appTime);   // 하늘: 원경 · 땅 뒤, 건물 앞이 아니라 뒤로
        m_scene.Draw(r, m_camp, appTime, nowSec, m_background.GetLighting());


        // ImGui는 패널 · 쪽지 · 말풍선이 있을 때만 (없으면 프레임 자체를 건너뛴다)
        if (AnyUiOpen() || m_scene.HasOverlay(appTime))
        {
            m_imgui.BeginFrame();
            m_scene.DrawOverlay(ImGui::GetForegroundDrawList(), appTime);
            if (m_panelOpen) DrawPanel(layout, nowSec);
            for (const presentation::PanelAction& action :
                presentation::DrawFacilityNotes(m_camp, m_panelState, m_noteFrames, nowSec))
            {
                ApplyPanelAction(m_camp, action, nowSec);
            }
            m_imgui.EndFrame(r);
        }

        SDL_RenderPresent(r);
    }

    void Game::DrawPanel(const StripLayout& layout, sim::TimeSec nowSec)
    {
        const SDL_FRect panelRect = PanelRect(layout);
        ImGui::SetNextWindowPos(ImVec2(panelRect.x, 0.0f));
        ImGui::SetNextWindowSize(ImVec2(kPanelWidth, static_cast<float>(kPanelHeight) - 4.0f));

        const ImGuiWindowFlags flags =
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;

        // 제목줄 대신 가죽 띠 + 책갈피. 닫기는 책갈피 줄의 [접기]
        if (ImGui::Begin("모닥불 캠프", nullptr, flags))
        {
            const presentation::PanelAction action =
                presentation::DrawCampPanel(m_camp, m_panelState, nowSec, m_display, m_background.GetHour());
            ApplyPanelAction(m_camp, action, nowSec);
            if (action.closePanel) m_panelOpen = false;
            if (action.becomeLegend && m_camp.BecomeLegend()) StartNewLegend();
        }
        ImGui::End();
    }

    void Game::LimitFrameRate(Uint64 frameStartNs) const
    {
        // vsync 대신 프레임 제한 (저전력). 패널이 열려 있으면 30fps
        const Uint64 targetNs = SDL_NS_PER_SECOND / (AnyUiOpen() ? kPanelFps : kTargetFps);
        const Uint64 elapsedNs = SDL_GetTicksNS() - frameStartNs;
        if (elapsedNs < targetNs)
        {
            SDL_DelayNS(targetNs - elapsedNs);
        }
    }

    void Game::Save() const
    {
        if (!core::WriteJsonAtomic(m_savePath, m_camp.ToJson()))
        {
            SDL_Log("[세이브] 저장 실패: %s", m_savePath.string().c_str());
        }
    }

    void Game::StartNewLegend()
    {
        // 모험가가 처음 상태로 돌아갔으니 장면도 처음부터 (그림을 다시 읽는 건 이때 한 번뿐)
        m_panelState = presentation::CampPanelState{};   // 열린 쪽지도 함께 닫힌다
        m_noteFrames.clear();
        m_scene.Destroy();
        m_scene.Init(m_strip.GetRenderer(), m_camp, static_cast<float>(m_strip.GetWidth()));
    }

    SDL_FRect Game::PanelRect(const StripLayout& layout) const
    {
        return SDL_FRect{ layout.fireCenterX - kPanelWidth * 0.5f, 0.0f,
                          kPanelWidth, static_cast<float>(m_strip.GetPanelHeight()) };
    }


    void Game::PlaceNotes(const StripLayout& layout)
    {
        std::vector<presentation::NoteAnchor> anchors;
        std::erase_if(m_panelState.openNotes, [&](int noteId)
            {
                float x = 0.0f;
                // 대상이 없으면 닫는다: 안 지어진 건물 · 원정을 떠나 화면 밖으로 나간(또는 없는) 모험가
                const bool found = presentation::IsAdventurerNote(noteId)
                    ? m_scene.GetAdventurerScreenX(presentation::NoteAdventurer(noteId), x)
                    : m_scene.GetBuildingScreenX(noteId, x);
                if (!found) return true;
                anchors.emplace_back(noteId, x);
                return false;
            });
        // 자리 계산 (따라가기 · 고정 · 화면 밖이면 가장자리 탭)
        m_noteFrames = presentation::LayoutNotes(m_panelState, anchors, layout.width, layout.skyTop);
    }

    bool Game::IsOverUi(const StripLayout& layout, SDL_FPoint mouse) const
    {
        if (m_panelOpen)
        {
            const SDL_FRect panelRect = PanelRect(layout);
            if (SDL_PointInRectFloat(&mouse, &panelRect)) return true;
        }
        for (const auto& [fi, frame] : m_noteFrames)
        {
            if (SDL_PointInRectFloat(&mouse, &frame.rect)) return true;
        }
        return false;
    }

    void Game::ScheduleNextTalk(double appTime)
    {
        const sim::GameData& data = m_camp.GetData();
        std::uniform_real_distribution<double> wait(data.dialogueIntervalMinSec, data.dialogueIntervalMaxSec);
        m_nextTalkTime = appTime + wait(m_rng);
    }

    void Game::UpdateMonologue(double appTime)
    {
        const sim::GameData& data = m_camp.GetData();
        if (appTime < m_nextMonologueTime) return;
        std::uniform_real_distribution<double> wait(data.monologueIntervalMinSec, data.monologueIntervalMaxSec);
        m_nextMonologueTime = appTime + wait(m_rng);   // 성공하든 못 하든 다음 시도는 한참 뒤에
        if (data.monologues.empty()) return;

        std::vector<int> idle = m_scene.GetIdleAdventurers(m_camp, appTime);   // 대화 중 · 말풍선이 떠 있는 사람은 빠진다
        if (idle.empty()) return;
        std::shuffle(idle.begin(), idle.end(), m_rng);

        for (const int who : idle)
        {
            const int index = m_camp.PickMonologue(who, m_scene.CanWalkForMonologue(who), m_rng());
            if (index < 0) continue;

            const sim::MonologueDef& def = data.monologues[index];
            m_scene.StartMonologue(who, m_camp.BuildMonologue(index, who), def.placeFacility,
                def.place == "campfire", data.monologueSec, appTime);
            m_camp.RecordMonologue(index);
            return;
        }
    }

    void Game::UpdateCampfireTalk(double appTime)
    {
        if (m_scene.IsTalking() || appTime < m_nextTalkTime) return;
        ScheduleNextTalk(appTime);   // 성공하든 못 하든 다음 시도는 한참 뒤에

        std::vector<int> idle = m_scene.GetIdleAdventurers(m_camp, appTime);
        if (idle.size() < 2) return;
        std::shuffle(idle.begin(), idle.end(), m_rng);   // 매번 다른 두 사람이 먼저 시도되도록

        // 대화할 거리가 있는 첫 번째 쌍
        for (size_t x = 0; x < idle.size(); ++x)
        {
            for (size_t y = x + 1; y < idle.size(); ++y)
            {
                const int dialogue = m_camp.PickDialogue(idle[x], idle[y], m_rng());
                if (dialogue < 0) continue;

                m_scene.StartTalk(idle[x], idle[y], m_camp.BuildDialogue(dialogue, idle[x], idle[y]),
                    m_camp.GetData().dialogueLineSec);
                m_camp.RecordDialogue(dialogue, idle[x], idle[y]);   // 일지 → dirty → 저장
                return;
            }
        }
    }

}