#include "App/Game.h"

#include <algorithm>
#include <string>

#include <imgui.h>

#include "Core/Paths.h"
#include "Core/SaveFile.h"
#include "Data/DataLoader.h"
#include "Data/SoundLoader.h"
#include "Platform/AppPaths.h"
#include "App/MusicLibrary.h"
#include "App/SaveLoad.h"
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
        constexpr float kWheelStepPx = 120.0f;   // 휠 한 칸에 움직이는 거리
        constexpr float kDragStartPx = 6.0f;     // 모험가를 누른 채 이만큼 움직이면 클릭이 아니라 들어 올리기
        constexpr double kMaxFrameDt = 0.1;     // 숨김 후 복귀 등으로 dt가 튀는 것 방지
        constexpr Uint64 kFullscreenCheckNs = 2 * SDL_NS_PER_SECOND;   // 전체화면 앱 검사 간격 (저전력)

        // 게임 데이터 읽기. 실패하면 에러 창 (데이터 없이는 게임을 돌릴 수 없다)
        bool LoadGameDataOrAlert(sim::GameData& out, presentation::ArtDefs& art)
        {
            std::string error;
            if (!data::LoadGameData(core::PathFromUtf8(core::AssetPath("data")), out, art, error))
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

        // 소리 목록(assets/data/sounds.json) → 효과음 등록 + 앰비언트 루프 + 배경음악. 없거나 깨졌으면 소리 없이 계속
        void LoadSounds(platform::Audio& audio, presentation::SoundScape& soundscape, presentation::MusicPlayer& music)
        {
            if (!audio.IsReady()) return;
            presentation::SoundDefs defs;
            std::vector<std::string> warnings;
            const bool ok = data::LoadSoundDefs(core::PathFromUtf8(core::AssetPath("data/sounds.json")), defs, warnings);
            for (const std::string& w : warnings) SDL_Log("[audio] sounds.json %s", w.c_str());
            if (!ok)
            {
                SDL_Log("[audio] sounds.json missing or invalid JSON -> no sound");
                return;
            }

            int loaded = 0;
            for (const presentation::SfxDef& sfx : defs.sfx)
            {
                if (audio.LoadSound(sfx.id, core::AssetPath(sfx.file), sfx.volume, sfx.minGapSec, sfx.then, sfx.thenDelaySec))
                {
                    ++loaded;
                }
            }
            soundscape.Init(audio, std::move(defs.ambient));   // 파일이 있는 것만 루프가 된다
            music.Init(audio, std::move(defs.music));           // 파일이 있는 곡만 남는다
            SDL_Log("[audio] %d sound(s) loaded", loaded);
        }

        // 패널에서 누른 버튼을 캠프에 적용 (저장은 dirty 표시로 루프에서 한 번에). 성공한 일에만 효과음
        void ApplyPanelAction(sim::Camp& camp, const presentation::PanelAction& action, sim::TimeSec now,
            platform::Audio& audio)
        {
            if (action.startExpedition && camp.StartExpedition(action.party, action.regionIndex, now)) audio.Play("depart");
            if (action.collect && camp.Collect(action.adventurerIndex))         audio.Play("loot");
            if (action.buildFacility >= 0 && camp.Build(action.buildFacility))  audio.Play("build");
            if (action.upgradeFacility >= 0 && camp.UpgradeFacility(action.upgradeFacility)) audio.Play("up");
            if (action.craftEquipment >= 0 && camp.Craft(action.craftEquipment))
            {
                // 광석이 나무보다 많이 드는 장비 = 쇠를 두드리는 소리, 아니면 나무를 다듬는 소리
                const sim::ResourceBag& cost = camp.GetData().equipment[action.craftEquipment].cost;
                audio.Play(cost[sim::Resource::Ore] > cost[sim::Resource::Wood] ? "craft_steel" : "craft_wood");
            }
            if (action.equipEquipment >= 0 && camp.Equip(action.adventurerIndex, action.equipEquipment)) audio.Play("equip");
            if (action.unequipSlot >= 0 && camp.Unequip(action.adventurerIndex, action.unequipSlot)) audio.Play("equip");
            if (action.moveItem && camp.MoveItem(action.moveFrom, action.moveTo, action.moveCount))
            {
                // 장착 칸으로 넣거나 장착 칸에서 빼면 장착 소리 (끌어다 놓기 · 가방에서 두 번 누르기)
                if (action.moveFrom.area == sim::SlotArea::Equip || action.moveTo.area == sim::SlotArea::Equip) audio.Play("equip");
            }
            if (action.sellItem && camp.SellItem(action.sellFrom, action.sellCount))   audio.Play("coin");
            if (action.sortStorage)         camp.SortStorage();
            if (action.stashBag >= 0)   // 가방 → 창고: 고른 칸들 (Ctrl+클릭) 또는 오른쪽 클릭한 한 칸
            {
                if (action.stashBagMask != 0)
                {
                    for (int s = 0; s < sim::kBagSlotCount; ++s)
                        if (action.stashBagMask & (1u << s)) camp.StashBagSlot(action.stashBag, s);
                }
                else camp.StashBagSlot(action.stashBag, action.stashBagSlot);
            }
            if (action.upgradeCamp && camp.UpgradeCamp())                       audio.Play("camp_upgrade");
            if (action.hireCandidate >= 0 && camp.Hire(action.hireCandidate))   audio.Play("recruit");   // 장면은 다음 Update에서 새 사람을 걸어 들어오게 한다
            if (action.rerollCandidates && camp.RerollCandidates(now)) audio.Play("coin");   // 금화를 내고 다시 찾기
            if (action.acceptWanderer >= 0)   // 영입 시도: 합류 = 모집 소리, 거절 = 쪽지 소리
            {
                const sim::InviteResult result = camp.AcceptWanderer(action.acceptWanderer);
                if (result == sim::InviteResult::Joined) audio.Play("recruit");
                else if (result == sim::InviteResult::Refused) audio.Play("note");
            }
            if (action.dismissWanderer >= 0) camp.DismissWanderer(action.dismissWanderer);
            // 작별: 장면 · 쪽지는 Game::SyncPresentation이 모험가 id로 맞춘다 (떠난 용병과 같은 길)
            if (action.farewellAdventurer >= 0 && camp.Farewell(action.farewellAdventurer)) audio.Play("note");
            if (action.contractMercenary >= 0 && camp.Contract(action.contractMercenary)) audio.Play("coin");   // 계약금
            if (action.enlistMercenary >= 0 && camp.Enlist(action.enlistMercenary)) audio.Play("recruit");
            if (action.continueAfterEnding) camp.ContinueAfterEnding();
            if (action.buyPerk >= 0 && camp.BuyPerk(action.buyPerk))            audio.Play("perk");
            // becomeLegend는 장면까지 다시 만들어야 해서 Game::ApplyHudResult가 직접 처리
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
        // 다른 창을 쓰다가 띠를 누르면, 그 첫 클릭은 "창 활성화"에만 쓰이고 버려진다 (SDL 기본값)
        // → 바탕화면 위젯처럼 첫 클릭부터 바로 먹히게
        SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1");
        if (!SDL_Init(SDL_INIT_VIDEO))
        {
            SDL_Log("SDL_Init failed: %s", SDL_GetError());
            return false;
        }
        m_sdlReady = true;

        platform::ResolveAssetRoot();   // exe 옆 assets (배포) → 없으면 프로젝트 원본 (개발)
        sim::GameData gameData;
        if (!LoadGameDataOrAlert(gameData, m_art)) return false;

        // 설정은 창보다 먼저 (항상 위 · 투명도를 처음부터 적용)
        m_settingsPath = platform::GetSettingsPath();
        m_display = LoadSettings(m_settingsPath);
        m_savedDisplay = m_display;

        if (!m_strip.Create({ .height = ScaledPx(kStripHeight), .headroom = ScaledPx(kHeadroom),
            .alwaysOnTop = m_display.alwaysOnTop })) return false;
        m_strip.SetOpacity(m_display.opacity);

        m_camp.Init(gameData);   // Camp가 데이터를 복사해 가지므로 gameData는 지역 변수로 충분
        m_savePath = platform::GetSavePath();
        LoadCampOrBackup(m_camp, m_savePath, m_strip.GetWindow());
        m_panelState.journalSeenTotal = m_camp.GetJournalTotal();   // 켜기 전 일지는 읽은 것으로 (뱃지는 켠 뒤 새 소식부터)

        m_tray.Create();   // 실패해도 게임은 계속 (로그만)
        if (m_audio.Init()) LoadSounds(m_audio, m_soundscape, m_music);   // 실패해도 게임은 계속 (소리만 안 난다)
        m_imgui.Init(m_strip.GetWindow(), m_strip.GetRenderer());
        m_scene.Init(m_strip.GetRenderer(), m_camp, m_art, static_cast<float>(m_strip.GetWidth()) / m_display.gameScale);
        m_itemIcons.Load(m_strip.GetRenderer(), m_camp.GetData(), m_art);
        m_panelArt.items = m_itemIcons.GetAll();
        m_background.LoadArt(m_strip.GetRenderer());   // 원경 그림 (없으면 실루엣)

        m_startNs = SDL_GetTicksNS();
        m_prevNs = m_startNs;
        m_initialized = true;

        ScheduleNextTalk(0.0);
        m_endingAnnounced = m_camp.IsEndingPending();   // 엔딩 선택을 남겨 두고 껐다 켠 경우엔 팡파르를 다시 울리지 않는다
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

        // 정리 순서: 소리 → 텍스처(장면 · ImGui) → 트레이 → 창(렌더러) → SDL
        m_audio.Shutdown();
        if (m_worldTarget)
        {
            SDL_DestroyTexture(m_worldTarget);
            m_worldTarget = nullptr;
        }
        m_panelArt = {};   // 그림 텍스처가 지워지기 전에 놓는다
        m_itemIcons.Destroy();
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
                m_hud.SetPanelOpen(true);
                m_panelState.openNotes.clear();
            }
            SyncPanelHeight();
            ApplyWindowSettings();
            ApplyMusicLibrary();   // 설정 창에서 고른 음악 목록 (기본 · 내 폴더)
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
            // 장면 · 패널을 Camp에 맞춘다 (모험가 id로: 떠난 사람은 걸어 나가고 · 쪽지가 닫히고, 새 사람은 걸어 들어온다)
            // 장면에 번호를 넘기는 것(귀환 · 쪽지 자리 · 누르기)보다 먼저. 누르고 있던 사람은 UpdatePress가 id로 본다
            SyncPresentation();
            m_scene.OnReturned(returned, appTime);   // (귀환 번호는 떠난 뒤 기준)
            // 귀환 소리: 모닥불이 타오르는 순간 (파티 여럿이 같이 와도 한 번). 용을 처음 쓰러뜨린 귀환이면 팡파르로
            const bool endingNow = m_camp.IsEndingPending();
            if (endingNow && !m_endingAnnounced) m_audio.Play("fanfare");
            else if (!returned.empty()) m_audio.Play("return");
            m_endingAnnounced = endingNow;
            // 배치 두 벌: layout = 실제 창 (큰 책 · 쪽지 · 버튼), world = 장면을 그리는 (창 / 게임 크기)짜리 화면
            const StripLayout layout = StripLayout::Make(static_cast<float>(m_strip.GetWidth()),
                static_cast<float>(m_strip.GetPanelHeight()), static_cast<float>(m_strip.GetHeadroom()),
                static_cast<float>(m_strip.GetHeight()));
            const StripLayout world = MakeWorldLayout();
            m_scene.SetViewTransform(m_display.gameScale, m_worldOffsetY);
            m_scene.Update(m_camp, world, dt, appTime);
            m_sky.Update(world, m_display, m_background.GetHour(), dt, appTime);
            {
                // 앰비언트: 듣는 곳 = 화면 가운데 (세계 좌표)
                presentation::SoundListener listener;
                listener.halfWidth = static_cast<float>(world.width) * 0.5f;
                listener.listenerX = m_scene.GetCameraX() + listener.halfWidth;
                listener.fireX = world.fireCenterX;
                listener.contentLeft = m_scene.GetContentLeft();
                listener.contentRight = m_scene.GetContentRight();
                listener.hour = m_background.GetHour();
                listener.flaring = m_scene.IsFlaring(appTime);
                // 새 · 용은 화면에 고정된 하늘이라 화면 x → 세계 x (보기 설정에서 껐거나 머리 공간이 없으면 안 보이니 소리도 없다)
                const bool skyVisible = m_display.headroom;
                float flyerX = 0.0f;
                listener.birdsFlying = skyVisible && m_sky.GetFlyerScreenX(false, flyerX);
                listener.birdsX = m_scene.GetCameraX() + flyerX;
                listener.dragonFlying = skyVisible && m_sky.GetFlyerScreenX(true, flyerX);
                listener.dragonX = m_scene.GetCameraX() + flyerX;
                m_soundscape.Update(m_audio, listener, dt);
            }
            m_music.Update(m_audio, m_background.GetHour(), dt);   // 배경음악: 시간대에 맞는 곡 · 곡 사이 쉬기
            m_audio.Update();                                       // 효과음 이어 내기 (build → complete)
            UpdateCampfireTalk(appTime);   // 쉬는 두 사람의 모닥불 대화
            UpdateMonologue(appTime);      // 쉬는 한 사람의 혼잣말
            PlaceNotes(layout);

            // 마우스: 한 번만 계산해서 말풍선과 클릭 통과가 같이 쓴다
            const SDL_FPoint mouse = GetMouseInWindow();
            UpdatePress(mouse, appTime);   // 모험가를 누르고 있으면: 클릭인지 끌기인지, 들고 옮기기, 내려놓기
            m_hud.Update(layout, m_camp, m_panelState, mouse, MakeMusicStatus());   // 버튼 자리 · 안 읽은 일지 · 마우스가 올라간 버튼
            const bool overHud = m_hud.IsOverButtons();   // 오른쪽 위 버튼 · 탭들
            if (m_volumeDragging)
            {
                // 음량 조절바 끌기: 왼쪽 버튼을 떼면 끝 (창 밖에서 떼도 알 수 있게 전역 마우스 상태로)
                const bool held = (SDL_GetGlobalMouseState(nullptr, nullptr) & SDL_BUTTON_LMASK) != 0;
                if (!held || !m_hud.IsVolumeOpen()) m_volumeDragging = false;
                else m_display.musicVolume = m_hud.VolumeAt(mouse);
            }
            {
                // 음표: 실제로 들리고 음악 줄이 보일 때만 (음소거 · 볼륨 0이면 안 뜬다)
                // 큰 창이 열려 있으면 음표가 창 아래쪽을 가리니 쉰다 (음악 줄은 그대로)
                // 진행 바의 지금 자리에서 피어오른다 (진행을 모르면 바 가운데)
                // 재화 탭을 위로 펼쳤을 때도 (음표가 탭 위로 떠오르지 않게)
                const bool showNotes = m_hud.IsMusicRowVisible() && !m_hud.AnyWindowOpen() && !m_hud.IsResourcesOpen();
                const bool audible = !m_display.muted && m_display.masterVolume > 0.0f && m_display.musicVolume > 0.0f &&
                    showNotes;
                const SDL_FRect bar = m_hud.GetButtonRect(presentation::HudButton::MusicBar);
                const float progress = m_music.GetProgress(m_audio);
                const float headX = bar.x + bar.w * (progress >= 0.0f ? progress : 0.5f);
                m_musicNotes.Update(dt, audible ? m_music.GetAudibleLevel() : 0.0f, SDL_FPoint{ headX, bar.y });
                if (!showNotes) m_musicNotes.Clear();
            }
            const bool overPanel = m_hud.IsOverWindows(mouse, m_camp, m_noteFrames) || m_devTools.Contains(mouse);
            m_overUi = overPanel;   // 다음 프레임의 클릭 · 휠이 쓴다 (ImGui의 WantCaptureMouse는 옛 마우스 위치 기준일 수 있어서)
            sim::Resource hoverResource{};
            float hoverRowX = 0.0f;
            float hoverRowY = 0.0f;
            const std::string musicHover = overPanel ? std::string{} : MusicHoverText(m_hud.GetHover());
            if (!overPanel && m_hud.ResourceRowAt(mouse, hoverResource, hoverRowX, hoverRowY))
            {
                // 재화 탭: 올린 줄의 자원 이름과 양
                m_scene.UpdateHudHover(std::string(sim::GetResourceName(hoverResource)) + " " +
                    std::to_string(m_camp.GetInventory()[hoverResource]), hoverRowX, hoverRowY, appTime);
            }
            else if (!musicHover.empty())
            {
                // 음악 줄: 할 일 + 지금 곡 이름 (음악 줄 왼쪽에: 다른 버튼을 가리지 않게)
                const SDL_FRect row = m_hud.GetButtonRect(presentation::HudButton::MusicVolume);   // 음악 줄 맨 왼쪽
                m_scene.UpdateHudHover(musicHover, row.x - 2.0f, row.y + row.h * 0.5f, appTime);
            }
            else
            {
                m_scene.UpdateHover(m_camp, mouse, !overPanel && !overHud && !m_press.dragging, appTime);
            }
            UpdateClickThrough(overPanel || overHud || m_volumeDragging, mouse);   // 버튼 · 탭 위에선 클릭을 받는다 (조절바를 끄는 중에도)

            Render(world, appTime, nowSec);
            if (m_panelState.pickMusicFolder)   // 설정 창의 [폴더 추가] (그리기가 끝난 뒤에 창을 연다)
            {
                m_panelState.pickMusicFolder = false;
                OpenMusicFolderDialog();
            }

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

            // 목책 누르기: 휠은 받지만 클릭은 바탕화면으로 넘긴다 (ImGui에도 안 보낸다: 뗀 것을 못 받아 눌린 채로 남으니까)
            if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && m_display.clickThrough && !m_overUi)
            {
                const SDL_FPoint mouse = GetMouseInWindow();
                if (!m_hud.IsOverButtons() && m_scene.HitTest(mouse).interaction == presentation::Interaction::Wheel)
                {
                    m_strip.PassClickBehind(e.button.button);
                    continue;
                }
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
                // 버튼 · 음량 조절바 위의 누르기는 ImGui에 안 보낸다 (펼친 조절바가 창 위에 겹칠 수 있어서)
                const bool onHudButton = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                    m_hud.ButtonAt(GetMouseInWindow()) != presentation::HudButton::None;
                if (!onHudButton) m_imgui.ProcessEvent(e);
            }

            switch (e.type)
            {
            case SDL_EVENT_QUIT:
                m_running = false;
                break;
            case SDL_EVENT_KEY_DOWN:
                // ESC = 창 하나 닫기 (종료는 설정 창의 [게임 종료] · 트레이 메뉴에서만). 누르고 있어도 한 번만
                if (e.key.key == SDLK_ESCAPE && !e.key.repeat) CloseTopWindow();
                if (e.key.key == SDLK_F9 && !e.key.repeat) m_devTools.Toggle();   // 개발자 도구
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
                // 음량 버튼 · 조절바 위의 휠: 한 칸에 5%씩 (위로 = 크게)
                const presentation::HudButton overButton = m_hud.ButtonAt(GetMouseInWindow());
                if (overButton == presentation::HudButton::MusicVolume ||
                    overButton == presentation::HudButton::MusicVolumeSlider)
                {
                    float steps = e.wheel.y;
                    if (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) steps = -steps;
                    const float volume = m_display.musicVolume + (steps > 0.0f ? 0.05f : steps < 0.0f ? -0.05f : 0.0f);
                    m_display.musicVolume = std::clamp(std::round(volume * 20.0f) / 20.0f, 0.0f, 1.0f);
                    break;
                }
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
        // 오른쪽 위 버튼 · 탭이 가장 먼저 (모험가 · 쪽지가 겹쳐 있어도 버튼이 이긴다)
        const presentation::HudButton button = m_hud.ButtonAt(point);
        // 펼친 음량 조절바는 다른 곳을 누르면 접힌다 (누른 것은 그대로 처리)
        if (m_hud.IsVolumeOpen() && button != presentation::HudButton::MusicVolume &&
            button != presentation::HudButton::MusicVolumeSlider)
        {
            m_hud.SetVolumeOpen(false);
        }
        switch (button)
        {
        case presentation::HudButton::MusicVolume:   // 세로 조절바 펼치기 / 접기
            m_hud.SetVolumeOpen(!m_hud.IsVolumeOpen());
            m_audio.Play("note");
            return;
        case presentation::HudButton::MusicVolumeSlider:   // 누른 자리로 바로, 그대로 끌면 따라간다 (Run에서)
            m_volumeDragging = true;
            m_display.musicVolume = m_hud.VolumeAt(point);
            return;
        case presentation::HudButton::Menu:     TogglePanel(); return;
        case presentation::HudButton::Settings: ToggleSettings(); return;
        case presentation::HudButton::Journal:  ToggleJournal(); return;
        case presentation::HudButton::Resources:   // 어디를 눌러도 위로 펼치기 / 접기
            m_hud.ToggleResources();
            m_audio.Play("note");
            return;
        case presentation::HudButton::Expedition:
            // 원정 탭: 큰 책을 원정 쪽으로 연다 (이미 원정 쪽이 열려 있으면 닫는다)
            if (m_hud.IsPanelOpen() && m_panelState.tab == presentation::PanelTab::Expedition)
            {
                TogglePanel();
            }
            else
            {
                m_panelState.tab = presentation::PanelTab::Expedition;
                if (!m_hud.IsPanelOpen()) TogglePanel();
                else m_audio.Play("note");   // 열린 책에서 책갈피만 넘긴다
            }
            return;
        case presentation::HudButton::MusicPlay:
        case presentation::HudButton::MusicNext:
        case presentation::HudButton::MusicRepeat:
            HandleMusicButton(button);
            return;
        case presentation::HudButton::MusicBar:   // 진행 바: 보기만 (클릭은 막는다)
            return;
        case presentation::HudButton::None:
            break;
        }

        if (m_overUi) return;   // 패널 · 쪽지 위의 클릭은 ImGui 몫

        const StripHit hit = m_scene.HitTest(point);
        if (hit.interaction != presentation::Interaction::Click) return;   // 장식 · 빈 곳: 클릭은 막되 아무 일 없음

        if (hit.kind == StripHit::Kind::Campfire)
        {
            TogglePanel();   // 모닥불 클릭도 그대로 (두 번째 입구)
        }
        else if (hit.kind == StripHit::Kind::Adventurer && hit.canInteract)
        {
            // 누른 순간엔 아직 모른다: 그대로 떼면 클릭(UpdatePress → ClickAdventurer), 끌면 들어 올리기
            m_press = Press{ true, false, m_camp.GetAdventurerId(hit.adventurerIndex), point };
        }
        else if (hit.kind == StripHit::Kind::RelicShelf)
        {
            presentation::ToggleNote(m_panelState, presentation::kRelicShelfNoteId);   // 진열대 = 유물 도감 쪽지
            m_audio.Play("note", PanForScreenX(point.x));
        }
        else if (hit.kind == StripHit::Kind::NoticeBoard)
        {
            presentation::ToggleNote(m_panelState, presentation::kNoticeBoardNoteId);   // 표지판 · 게시판 = 동료 모집 쪽지
            m_audio.Play("note", PanForScreenX(point.x));
        }
        else if (hit.kind == StripHit::Kind::Building)
        {
            presentation::ToggleNote(m_panelState, hit.facilityIndex);   // 건물 클릭 = 그 건물의 쪽지 열기/닫기
            m_audio.Play("note", PanForScreenX(point.x));
        }
    }

    void Game::ClickAdventurer(int index, SDL_FPoint point)
    {
        // 돌아온 모험가 = 주머니 정리, 그 밖엔 그 모험가의 쪽지(장착 · 가방) 열기/닫기
        if (m_camp.Collect(index))
        {
            m_audio.Play("loot", PanForScreenX(point.x));   // 주머니 소리는 그 사람 쪽에서
        }
        else
        {
            const sim::AdventurerId id = m_camp.GetAdventurerId(index);
            m_panelState.selectedAdventurer = id;   // 큰 책을 열면 이 사람이 골라져 있게
            presentation::ToggleNote(m_panelState, presentation::AdventurerNoteId(id));
            m_audio.Play("note", PanForScreenX(point.x));
        }
    }

    void Game::UpdatePress(SDL_FPoint mouse, double appTime)
    {
        if (!m_press.active) return;

        // 누른 사람의 지금 번호. 그새 떠났으면 (용병 · 작별) 누르기를 취소한다 (장면은 SyncAdventurers가 이미 놓았다)
        const int index = m_camp.FindAdventurer(m_press.id);
        if (index < 0)
        {
            if (m_press.dragging) m_scene.SetDropHighlight(nullptr);
            m_press = Press{};
            return;
        }

        // 떼었는지는 전역 상태로 본다 (빠른 클릭이면 누르기 · 떼기가 한 프레임 안에 다 지나간다)
        const bool held = (SDL_GetGlobalMouseState(nullptr, nullptr) & SDL_BUTTON_LMASK) != 0;

        if (!m_press.dragging)
        {
            const float dx = mouse.x - m_press.start.x;
            const float dy = mouse.y - m_press.start.y;
            if (held && dx * dx + dy * dy >= kDragStartPx * kDragStartPx && m_scene.BeginCarry(index, m_press.start))
            {
                m_press.dragging = true;
                m_audio.Play("note", PanForScreenX(mouse.x));
            }
        }
        if (m_press.dragging)
        {
            m_scene.MoveCarry(mouse);
            // 지금 놓으면 할 인터랙션의 대상에 테두리 (가까운 것부터, 실제로 할 수 있는 첫 번째)
            const int who = m_scene.GetCarried();
            bool found = false;
            for (const auto& target : m_scene.GetCarryTargets())
            {
                if (who >= 0 && DropInteraction(who, target, appTime, false))
                {
                    m_scene.SetDropHighlight(&target);
                    found = true;
                    break;
                }
            }
            if (!found) m_scene.SetDropHighlight(nullptr);
        }
        if (held) return;

        // 뗐다
        const Press press = m_press;
        m_press = Press{};
        if (!press.dragging)
        {
            ClickAdventurer(index, press.start);
            return;
        }

        // 내려놓기: 놓은 자리에서 가장 가까운 인터랙션부터 해 본다 (못 하는 것은 건너뛴다. 하나도 없으면 그냥 내려놓기)
        int who = -1;
        for (const auto& target : m_scene.EndCarry(who))
        {
            if (DropInteraction(who, target, appTime, true)) return;
        }
    }

    bool Game::DropInteraction(int who, const presentation::StripScene::DropTarget& target, double appTime, bool apply)
    {
        using Kind = presentation::StripScene::DropTarget::Kind;
        const sim::AdventurerState state = m_camp.GetAdventurer(who).state;
        const bool resting = state == sim::AdventurerState::Resting;   // 가방을 든 사람 · 다친 사람은 이야기하러 가지 않는다
        const sim::GameData& data = m_camp.GetData();

        switch (target.kind)
        {
        case Kind::Adventurer:   // 둘이 대화 (할 이야기가 있고, 둘 다 쉬는 중일 때)
        {
            const int partner = target.index;
            if (!resting || m_camp.GetAdventurer(partner).state != sim::AdventurerState::Resting) return false;
            const int dialogue = m_camp.PickDialogue(who, partner, apply ? m_rng() : 0u);
            if (dialogue < 0) return false;
            if (!apply) return true;
            m_scene.StartTalk(who, partner, m_camp.BuildDialogue(dialogue, who, partner), data.dialogueLineSec);
            m_camp.RecordDialogue(dialogue, who, partner, m_rng());   // 분위기대로 가끔 친밀도 ±1
            ScheduleNextTalk(appTime);   // 저절로 시작하는 대화는 그만큼 뒤로
            return true;
        }
        case Kind::Building:     // 그 건물을 보고 혼잣말
        case Kind::Campfire:     // 모닥불을 보고 혼잣말
        {
            if (!resting) return false;
            const bool campfire = target.kind == Kind::Campfire;
            const int monologue = m_camp.PickMonologueAt(who, campfire ? -1 : target.index, apply ? m_rng() : 0u);
            if (monologue < 0) return false;
            if (!apply) return true;
            m_scene.StartMonologue(who, m_camp.BuildMonologue(monologue, who), campfire ? -1 : target.index,
                campfire, data.monologueSec, appTime);
            m_camp.RecordMonologue(monologue);
            return true;
        }
        case Kind::Seat:         // 빈자리에 앉아 쉬기 (다친 사람도)
            if (!resting && state != sim::AdventurerState::Injured) return false;
            if (!apply) return true;   // 빈자리인지는 GetCarryTargets가 이미 걸렀다
            return m_scene.SitOnSeat(who, target.index);
        }
        return false;
    }

    void Game::SyncPanelHeight()
    {
        // 패널 칸은 늘 열어 둔다 (큰 책 · 쪽지가 없어도). 열고 닫을 때마다 창 높이를 바꾸면
        // 크기가 바뀌는 순간 띠가 깜빡여서. 빈 곳은 투명하고 클릭도 바탕화면으로 통과한다
        // 머리 공간 · 게임 크기만 창 높이를 바꾼다 (설정을 바꿀 때뿐)
        // 곡이 있으면 창 칸 아래에 음악 줄 칸을 더한다 (큰 창 → 음악 줄 → 버튼 줄 순으로 붙는다)
        const int wantPanel = presentation::kHudPanelHeight + (m_music.HasTracks() ? presentation::kMusicRowSpace : 0);
        if (m_strip.GetPanelHeight() != wantPanel) m_strip.SetPanelHeight(wantPanel);

        const int wantHeadroom = m_display.headroom ? ScaledPx(kHeadroom) : 0;
        if (m_strip.GetHeadroom() != wantHeadroom) m_strip.SetHeadroom(wantHeadroom);

        // 게임 크기: 띠도 같이 늘었다 줄었다 (아래는 작업 표시줄 위에 붙은 채로)
        const int wantStrip = ScaledPx(kStripHeight);
        if (m_strip.GetHeight() != wantStrip) m_strip.SetStripHeight(wantStrip);
    }

    int Game::ScaledPx(int px) const
    {
        return static_cast<int>(SDL_lroundf(static_cast<float>(px) * m_display.gameScale));
    }

    StripLayout Game::MakeWorldLayout()
    {
        // 장면 화면 = 창 / 게임 크기 (정수로 올림). 띠 · 머리 공간은 늘 원래 크기(96 · 48)로 맨 아래에 놓고,
        // 늘렸을 때 아래끝이 창 아래끝에 맞게 윗변을 m_worldOffsetY만큼 옮긴다 (도트가 반 칸에 걸치지 않게)
        const float scale = m_display.gameScale;
        const int windowHeight = m_strip.GetTotalHeight();
        m_worldWidth = static_cast<int>(SDL_ceilf(static_cast<float>(m_strip.GetWidth()) / scale));
        m_worldHeight = static_cast<int>(SDL_ceilf(static_cast<float>(windowHeight) / scale));
        m_worldOffsetY = static_cast<float>(windowHeight) - static_cast<float>(m_worldHeight) * scale;

        const int headroom = m_strip.GetHeadroom() > 0 ? kHeadroom : 0;
        const int panel = std::max(0, m_worldHeight - headroom - kStripHeight);
        return StripLayout::Make(static_cast<float>(m_worldWidth), static_cast<float>(panel),
            static_cast<float>(headroom), static_cast<float>(kStripHeight));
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
        // 목책에서 뒤로 넘긴 클릭: 버튼을 뗄 때까지 투과를 유지한다 (떼는 것도 뒤의 창이 받아야 해서)
        if (m_strip.UpdatePassingClick()) return;
        // 모험가를 누르고(들고) 있는 동안은 받는다: 빈 곳으로 끌고 가도 떼는 순간을 놓치지 않게
        if (m_press.active)
        {
            m_strip.SetClickThrough(false);
            return;
        }
        m_strip.SetClickThrough(m_display.clickThrough && !overPanel && !overScene);
    }

    // ───────── 설정 · 창 ─────────

    void Game::HandleTrayCommand(Sint32 command)
    {
        switch (command)
        {
        case platform::TrayIcon::kToggleVisible: m_userHidden = !m_userHidden; break;
        case platform::TrayIcon::kToggleOnTop:   m_display.alwaysOnTop = !m_display.alwaysOnTop; break;   // 설정에도 저장된다
        case platform::TrayIcon::kToggleDevTools: m_devTools.Toggle(); break;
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

        // 소리 볼륨 (역시 바뀔 때만 적용)
        m_audio.SetMasterVolume(m_display.muted ? 0.0f : m_display.masterVolume);
        m_audio.SetSfxVolume(m_display.sfxVolume);
        m_audio.SetAmbientVolume(m_display.ambientVolume);
        m_audio.SetMusicVolume(m_display.musicVolume);
        m_music.SetRepeat(m_display.musicRepeat);
    }

    // ───────── 음악 목록 (설정 창) ─────────

    void Game::ApplyMusicLibrary()
    {
        // 폴더 고르기 창에서 고른 폴더 → 목록에 넣고 (이미 있으면 그것을) 바로 고른다
        std::optional<std::string> picked;
        {
            std::lock_guard<std::mutex> lock(m_pickedMutex);
            picked.swap(m_pickedFolder);
        }
        if (picked)
        {
            std::vector<presentation::MusicFolder>& folders = m_display.musicFolders;
            const auto it = std::find_if(folders.begin(), folders.end(),
                [&](const presentation::MusicFolder& f) { return f.path == *picked; });
            if (it != folders.end())
            {
                m_display.musicFolder = static_cast<int>(it - folders.begin());
            }
            else
            {
                folders.push_back(presentation::MusicFolder{ FolderDisplayName(*picked), *picked });
                m_display.musicFolder = static_cast<int>(folders.size()) - 1;
            }
        }

        if (!m_audio.IsReady()) return;   // 소리가 꺼진 채면 목록도 바꾸지 않는다

        const int index = m_display.musicFolder;
        std::string want = (index >= 0 && index < static_cast<int>(m_display.musicFolders.size()))
            ? m_display.musicFolders[index].path : std::string{};
        if (want != m_appliedMusicPath)
        {
            if (want.empty())
            {
                m_music.UseDefault(m_audio);
                m_panelState.musicNote.clear();
            }
            else
            {
                constexpr size_t kLimit = 5000;
                const std::vector<std::string> files = FindMusicFiles(want, kLimit);   // 곡이 아주 많으면 잠깐 걸린다
                if (files.empty())
                {
                    m_panelState.musicNote = std::string("이 폴더에서 틀 수 있는 곡(") + kMusicExtensionsText +
                        ")을 찾지 못했어요. 기본 음악을 틀게요.";
                    m_display.musicFolder = -1;
                    m_music.UseDefault(m_audio);
                    want.clear();
                }
                else
                {
                    m_music.UseFolder(m_audio, files);
                    m_panelState.musicNote = "곡 " + std::to_string(files.size()) + "개" +
                        (files.size() >= kLimit ? " (앞에서부터 " + std::to_string(kLimit) + "곡까지)" : std::string{});
                }
            }
            m_appliedMusicPath = want;
        }

        // 폴더의 곡을 하나도 열지 못했다 (지워졌거나 읽을 수 없는 형식) → 기본으로
        if (m_music.IsUsingFolder() && m_music.AllTracksFailed())
        {
            m_panelState.musicNote = "이 폴더의 곡을 재생하지 못했어요. 기본 음악을 틀게요.";
            m_display.musicFolder = -1;
            m_music.UseDefault(m_audio);
            m_appliedMusicPath.clear();
        }
    }

    void Game::OpenMusicFolderDialog()
    {
        if (m_folderDialogOpen.exchange(true)) return;   // 이미 떠 있다
        // 처음 보여 줄 곳: 지금 고른 폴더 (없으면 Windows가 정한다)
        const int index = m_display.musicFolder;
        const std::string start = (index >= 0 && index < static_cast<int>(m_display.musicFolders.size()))
            ? m_display.musicFolders[index].path : std::string{};
        // 창은 항상 위에 떠 있으니, 고르기 창이 그 뒤로 숨지 않게 띠 창을 주인으로 넘긴다
        SDL_ShowOpenFolderDialog(&Game::OnMusicFolderPicked, this, m_strip.GetWindow(),
            start.empty() ? nullptr : start.c_str(), false);
    }

    void SDLCALL Game::OnMusicFolderPicked(void* userdata, const char* const* filelist, int /*filter*/)
    {
        Game* game = static_cast<Game*>(userdata);
        {
            std::lock_guard<std::mutex> lock(game->m_pickedMutex);
            if (!filelist) SDL_Log("[music] folder dialog failed: %s", SDL_GetError());
            else if (filelist[0]) game->m_pickedFolder = std::string(filelist[0]);   // 비어 있으면 취소
        }
        game->m_folderDialogOpen = false;
    }

    // ───────── 음악 플레이어 (버튼 줄) ─────────

    presentation::MusicStatus Game::MakeMusicStatus() const
    {
        presentation::MusicStatus status;
        status.available = m_music.HasTracks();
        status.paused = m_music.IsPaused();
        status.repeat = m_display.musicRepeat;
        status.progress = m_music.GetProgress(m_audio);
        status.volume = m_display.musicVolume;
        return status;
    }

    void Game::HandleMusicButton(presentation::HudButton button)
    {
        switch (button)
        {
        case presentation::HudButton::MusicPlay:
            m_music.SetPaused(m_audio, !m_music.IsPaused());
            if (m_music.IsPaused()) m_musicNotes.Clear();   // 멈추면 떠 있던 음표도 바로 걷는다
            break;
        case presentation::HudButton::MusicNext:
            m_music.Next(m_audio);
            break;
        case presentation::HudButton::MusicRepeat:
            m_display.musicRepeat = !m_display.musicRepeat;   // 설정에 저장된다 (SaveSettingsIfChanged)
            m_music.SetRepeat(m_display.musicRepeat);
            break;
        default:
            return;
        }
        m_audio.Play("note");
    }

    std::string Game::MusicHoverText(presentation::HudButton button) const
    {
        const std::string title = m_music.GetCurrentTitle();
        switch (button)
        {
        case presentation::HudButton::MusicVolume:
        case presentation::HudButton::MusicVolumeSlider:
            return "음악 볼륨 " + std::to_string(static_cast<int>(std::lround(m_display.musicVolume * 100.0f))) + "%";
        case presentation::HudButton::MusicPlay:
            if (m_music.IsPaused()) return title.empty() ? "재생" : "재생 · " + title;
            return title.empty() ? "멈춤 (곡 사이 쉬는 중)" : "멈춤 · " + title;
        case presentation::HudButton::MusicNext:
            return "다음 곡";
        case presentation::HudButton::MusicBar:
            return title.empty() ? "곡 사이 쉬는 중" : title;
        case presentation::HudButton::MusicRepeat:
            return m_display.musicRepeat ? "한 곡 반복: 켜짐" : "한 곡 반복: 꺼짐";
        default:
            return {};
        }
    }

    float Game::PanForScreenX(float screenX) const
    {
        // 화면 가운데 = 0, 양끝 = ±0.7 (끝까지 한쪽으로 몰면 어색해서 조금 덜)
        const float half = static_cast<float>(m_strip.GetWidth()) * 0.5f;
        if (half <= 0.0f) return 0.0f;
        return std::clamp((screenX - half) / half, -1.0f, 1.0f) * 0.7f;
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
            m_audio.PauseAll();   // 숨어 있는 동안엔 장작 소리도 멈춘다 (게임 · 발표 중)
        }
        else
        {
            m_audio.ResumeAll();
            SDL_ShowWindow(window);
            m_strip.DockToWorkArea();   // 숨어 있는 동안 작업 표시줄 · 해상도가 바뀌었을 수 있다
        }
    }

    void Game::SaveSettingsIfChanged(bool force)
    {
        if (m_display == m_savedDisplay) return;
        if (!force && (ImGui::IsAnyItemActive() || m_volumeDragging)) return;   // 슬라이더 · 음량 조절바를 끄는 중이면 놓은 뒤에 한 번만

        if (SaveSettings(m_settingsPath, m_display)) m_savedDisplay = m_display;
        else SDL_Log("[settings] save failed: %s", m_settingsPath.string().c_str());
    }

    bool Game::EnsureWorldTarget(SDL_Renderer* r)
    {
        if (m_worldTarget && m_worldTargetW == m_worldWidth && m_worldTargetH == m_worldHeight) return true;
        if (m_worldTarget) SDL_DestroyTexture(m_worldTarget);
        m_worldTarget = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, m_worldWidth, m_worldHeight);
        if (!m_worldTarget)
        {
            SDL_Log("World target texture failed: %s", SDL_GetError());
            return false;
        }
        m_worldTargetW = m_worldWidth;
        m_worldTargetH = m_worldHeight;
        // 투명한 바탕에 반투명(빛 등)을 섞어 그리면 색이 알파만큼 곱해져 남는다 → 창에 옮길 땐 "곱해진 알파"로 섞는다
        SDL_SetTextureBlendMode(m_worldTarget, SDL_BLENDMODE_BLEND_PREMULTIPLIED);
        SDL_SetTextureScaleMode(m_worldTarget, SDL_SCALEMODE_PIXELART);   // 도트 그림용 확대 (뭉개지지 않고, 경계만 매끈하게)
        return true;
    }

    void Game::Render(const StripLayout& world, double appTime, sim::TimeSec nowSec)
    {
        SDL_Renderer* r = m_strip.GetRenderer();

        // 게임 크기가 1이 아니면 장면을 원래 크기로 따로 그린 뒤 늘려서 옮긴다
        const bool scaled = (m_display.gameScale != 1.0f) && EnsureWorldTarget(r);
        if (scaled) SDL_SetRenderTarget(r, m_worldTarget);

        SDL_SetRenderDrawColor(r, 0, 0, 0, 0);   // 완전 투명으로 지움
        SDL_RenderClear(r);
        // 배경 → 띠 장면 (조명을 입혀서)
        m_background.Update(m_display);
        m_background.DrawBack(r, world, m_display, m_scene.GetCameraX(),
            m_scene.GetContentLeft(), m_scene.GetContentRight(), m_camp.GetCampStage());
        m_sky.Draw(r, world, m_display, m_scene.GetCameraX(), appTime);   // 하늘: 원경 · 땅 뒤, 건물 앞이 아니라 뒤로
        m_scene.Draw(r, m_camp, appTime, nowSec, m_background.GetLighting());

        if (scaled)
        {
            SDL_SetRenderTarget(r, nullptr);
            SDL_SetRenderDrawColor(r, 0, 0, 0, 0);
            SDL_RenderClear(r);
            const float scale = m_display.gameScale;
            const SDL_FRect dst{ 0.0f, m_worldOffsetY,
                static_cast<float>(m_worldWidth) * scale, static_cast<float>(m_worldHeight) * scale };
            SDL_RenderTexture(r, m_worldTarget, nullptr, &dst);
        }


        // ImGui는 패널 · 쪽지 · 말풍선이 있을 때만 (없으면 프레임 자체를 건너뛴다)
        presentation::HudResult hud;
        if (AnyUiOpen() || m_scene.HasOverlay(appTime))
        {
            m_imgui.BeginFrame();
            m_scene.DrawOverlay(ImGui::GetForegroundDrawList(), appTime);
            hud = m_hud.DrawWindows(m_camp, RefreshPanelArt(), m_panelState, m_display, m_background.GetHour(),
                m_noteFrames, nowSec);
            m_devTools.Draw(m_camp, nowSec);
            m_imgui.EndFrame(r);
        }
        else
        {
            m_hud.ForgetPopups();   // ImGui 프레임이 없으면 팝업도 없다
        }

        // 버튼 · 탭: ImGui 밖에서 SDL로 (패널이 닫혀 있어도 ImGui 프레임을 돌리지 않게) · 쪽지보다 위에
        m_hud.DrawButtons(r, m_camp, nowSec);
        m_musicNotes.Draw(r);   // 음표는 버튼 위, 말풍선 아래

        m_imgui.RenderForeground(r);   // 말풍선은 버튼 · 탭보다 위에 (ImGui 프레임이 없었으면 아무것도 안 한다)
        SDL_RenderPresent(r);

        // 누른 것은 화면을 다 그린 뒤에 실행한다 (전설로 남기기가 그림 텍스처를 다시 만들어서)
        ApplyHudResult(hud, nowSec);
        // 개발자 도구: 바뀐 것은 다음 프레임의 Camp::Update · 저장이 이어 처리
        const DevTools::ApplyResult dev = m_devTools.Apply(m_camp, [this]
        {
            // 리셋 직전 세이브를 옆에 남긴다 (save.json → save.before-reset.json, 이전 백업은 덮어씀)
            std::filesystem::path backup = m_savePath;
            backup.replace_extension();
            backup += ".before-reset.json";
            std::error_code ec;
            std::filesystem::copy_file(m_savePath, backup, std::filesystem::copy_options::overwrite_existing, ec);
            if (ec) SDL_Log("[개발자 도구] 리셋 전 백업 실패: %s", ec.message().c_str());
        });
        if (dev.reset)
        {
            // 모험가 id가 1부터 다시 시작하니 장면 · 패널도 처음부터 (전설로 남기기와 같은 길)
            StartNewLegend();
            m_panelState.journalSeenTotal = m_camp.GetJournalTotal();   // 옛 일지는 읽은 것으로
            m_endingAnnounced = false;
            m_audio.Play("legend");
        }
    }

    void Game::ApplyHudResult(const presentation::HudResult& hud, sim::TimeSec nowSec)
    {
        if (hud.panelTabChanged) m_audio.Play("note");   // 책갈피(탭) 넘기기 = 쪽지 소리
        if (hud.closeJournal) ToggleJournal();
        switch (hud.settings)
        {
        case presentation::SettingsResult::Close: ToggleSettings(); break;
        case presentation::SettingsResult::Quit:  m_running = false; break;   // ESC · 트레이 [종료]와 같은 길 (루프가 끝나면 저장)
        case presentation::SettingsResult::None:  break;
        }

        for (const presentation::PanelAction& action : hud.actions)
        {
            // PanelAction의 모험가는 목록 번호다 (그린 프레임 기준). 누가 빠지면(작별) 뒤 사람들의 번호가 당겨지므로,
            // 같은 프레임에 눌린 나머지 행동은 엉뚱한 사람을 가리킬 수 있다 → 버린다 (한 번 더 누르면 된다)
            const int countBefore = m_camp.GetAdventurerCount();
            ApplyPanelAction(m_camp, action, nowSec, m_audio);
            if (m_camp.GetAdventurerCount() < countBefore) break;
            if (action.focusAdventurer >= 0) m_scene.FollowAdventurer(action.focusAdventurer);   // 쪽지가 닫히면 멈춘다
            if (action.closePanel && m_hud.IsPanelOpen())
            {
                m_hud.SetPanelOpen(false);
                m_audio.Play("book_close");
            }
            if (action.becomeLegend && m_camp.BecomeLegend())
            {
                StartNewLegend();
                m_audio.Play("legend");
                break;   // 패널 상태가 새로 시작됐다: 남은 것(옛 번호)은 버린다
            }
        }
        // 작별 · 고용 · 합류로 목록이 바뀌었으면 바로 맞춘다 (다음 프레임의 클릭 판정이 Camp와 같은 번호를 쓰게)
        SyncPresentation();
    }

    void Game::SyncPresentation()
    {
        m_scene.SyncAdventurers(m_camp);
        presentation::ForgetDepartedAdventurers(m_panelState, m_camp);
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
        m_press = Press{};   // 모험가 id가 1부터 다시 시작하니, 누르던 사람의 id가 새 사람과 겹치지 않게
        // 얼굴 · 건물 그림은 장면 것이라 장면을 지우기 전에 놓는다 (RefreshPanelArt가 매 프레임 다시 채운다)
        // 아이템 아이콘은 m_itemIcons 것이라 그대로 둔다 (데이터가 같으니 다시 읽을 필요 없음)
        m_panelArt.faces.clear();
        m_panelArt.jobFaces.clear();
        m_panelArt.buildings.clear();
        m_scene.Destroy();
        m_scene.Init(m_strip.GetRenderer(), m_camp, m_art, static_cast<float>(m_strip.GetWidth()) / m_display.gameScale);
    }

    void Game::ToggleSettings()
    {
        m_hud.SetSettingsOpen(!m_hud.IsSettingsOpen());
        if (!m_hud.IsSettingsOpen()) m_panelState.confirmQuit = false;   // 다시 열 때 "정말 종료?" 줄이 남아 있지 않게
        m_audio.Play(m_hud.IsSettingsOpen() ? "book_open" : "book_close");
    }

    void Game::CloseTopWindow()
    {
        if (m_hud.IsVolumeOpen())   // 펼친 음량 조절바가 가장 위
        {
            m_hud.SetVolumeOpen(false);
            m_volumeDragging = false;
            return;
        }
        if (m_camp.IsEndingPending()) return;   // 엔딩은 고를 때까지 닫지 않는다 (Run이 큰 책을 다시 연다)

        if (!m_panelState.openNotes.empty())   // 가장 최근에 연 쪽지 (ToggleNote가 끝에 넣는다)
        {
            m_panelState.openNotes.pop_back();   // 옵션 · 따라가기는 PlaceNotes · LayoutNotes가 정리
            m_audio.Play("note");
        }
        else if (m_hud.IsSettingsOpen()) ToggleSettings();
        else if (m_hud.IsJournalOpen())  ToggleJournal();
        else if (m_hud.IsPanelOpen())    TogglePanel();
    }

    void Game::ToggleJournal()
    {
        m_hud.SetJournalOpen(!m_hud.IsJournalOpen());
        if (m_hud.IsJournalOpen()) m_panelState.journalWindowLastSize = 0;   // 열 때 맨 아래(최근)부터
        m_audio.Play("note");
    }

    const presentation::PanelArt& Game::RefreshPanelArt()
    {
        // 모험가 · 시설 단계는 바뀔 수 있어서 쓸 때마다 다시 채운다 (텍스처를 빌려 올 뿐이라 가볍다)
        const sim::GameData& data = m_camp.GetData();

        m_panelArt.faces.assign(m_camp.GetAdventurerCount(), presentation::Portrait{});   // 모험가 번호 = 얼굴
        for (int i = 0; i < static_cast<int>(m_panelArt.faces.size()); ++i)
        {
            presentation::Portrait& p = m_panelArt.faces[i];
            if (!m_scene.GetPortrait(i, p.texture, p.src, p.tint)) p.texture = nullptr;
        }

        m_panelArt.jobFaces.assign(data.jobs.size(), presentation::Portrait{});   // 직업 번호 = 얼굴 (모집 후보)
        for (int j = 0; j < static_cast<int>(m_panelArt.jobFaces.size()); ++j)
        {
            presentation::Portrait& p = m_panelArt.jobFaces[j];
            if (!m_scene.GetJobPortrait(j, p.texture, p.src, p.tint)) p.texture = nullptr;
        }

        m_panelArt.buildings.assign(data.facilities.size(), presentation::Portrait{});   // 시설 번호 = 건물 그림 (안 지었으면 1단계)
        for (int i = 0; i < static_cast<int>(m_panelArt.buildings.size()); ++i)
        {
            presentation::Portrait& p = m_panelArt.buildings[i];
            if (!m_scene.GetBuildingArt(i, std::max(1, m_camp.GetFacilityLevel(i)), p.texture, p.src)) p.texture = nullptr;
        }
        return m_panelArt;
    }

    void Game::TogglePanel()
    {
        m_hud.SetPanelOpen(!m_hud.IsPanelOpen());
        m_audio.Play(m_hud.IsPanelOpen() ? "book_open" : "book_close");
    }


    void Game::PlaceNotes(const StripLayout& layout)
    {
        std::vector<presentation::NoteAnchor> anchors;
        std::erase_if(m_panelState.openNotes, [&](int noteId)
            {
                float x = 0.0f;
                // 대상이 없으면 닫는다: 안 지어진 건물 · 원정을 떠나 화면 밖으로 나간(또는 없는) 모험가
                // 모험가 쪽지는 id → 지금 목록 번호 (떠났으면 -1 → 닫힌다)
                const int adventurer = presentation::IsAdventurerNote(noteId)
                    ? m_camp.FindAdventurer(presentation::NoteAdventurer(noteId)) : -1;
                const bool found = presentation::IsRelicShelfNote(noteId) ? m_scene.GetRelicShelfScreenX(x)
                    : presentation::IsNoticeBoardNote(noteId) ? m_scene.GetNoticeBoardScreenX(x)
                    : presentation::IsAdventurerNote(noteId)
                    ? adventurer >= 0 && m_scene.GetAdventurerScreenX(adventurer, x)
                    : m_scene.GetBuildingScreenX(noteId, x);
                if (!found) return true;
                anchors.emplace_back(noteId, x);
                return false;
            });
        // 자리 계산 (따라가기 · 고정 · 화면 밖이면 가장자리 탭)
        m_noteFrames = presentation::LayoutNotes(m_panelState, anchors, layout.width, layout.skyTop);

        // 카메라가 따라가던 모험가의 쪽지가 닫혔으면 (또는 원정을 떠나 닫혔으면) 따라가기를 멈춘다
        if (const int followed = m_scene.GetFollowedAdventurer(); followed >= 0 &&
            std::find(m_panelState.openNotes.begin(), m_panelState.openNotes.end(),
                presentation::AdventurerNoteId(m_camp.GetAdventurerId(followed))) == m_panelState.openNotes.end())
        {
            m_scene.StopFollowing();
        }

        // 모집 쪽지가 열려 있으면 새 소식을 본 것으로 (게시판 위 느낌표를 끈다)
        if (std::find(m_panelState.openNotes.begin(), m_panelState.openNotes.end(), presentation::kNoticeBoardNoteId)
            != m_panelState.openNotes.end())
        {
            m_camp.ClearRecruitNews();
        }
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
                m_camp.RecordDialogue(dialogue, idle[x], idle[y], m_rng());   // 일지 · 가끔 친밀도 ±1 → dirty → 저장
                return;
            }
        }
    }

}