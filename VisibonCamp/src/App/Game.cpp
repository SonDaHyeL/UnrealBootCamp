#include "App/Game.h"

#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <string>

#include <imgui.h>
#include <imgui_internal.h>   // 열린 팝업 창 목록 (RememberPopupRects)

#include "Core/Paths.h"
#include "Core/SaveFile.h"
#include "Data/DataLoader.h"
#include "Platform/AppPaths.h"
#include "Presentation/ResourceTab.h"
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
        constexpr float kDragStartPx = 6.0f;     // 모험가를 누른 채 이만큼 움직이면 클릭이 아니라 들어 올리기
        constexpr double kMaxFrameDt = 0.1;     // 숨김 후 복귀 등으로 dt가 튀는 것 방지
        constexpr Uint64 kFullscreenCheckNs = 2 * SDL_NS_PER_SECOND;   // 전체화면 앱 검사 간격 (저전력)

        // ── 메뉴 버튼: 오른쪽 위의 둥근 버튼으로 큰 책(패널)을 연다 · 닫는다 ──
        // 도트 원 (지름 13도트 × kPixelScale). 머리 공간(없으면 띠) 오른쪽 끝에 늘 같은 자리. 아이콘: 닫힘 ≡ / 열림 v
        constexpr int kMenuButtonDots = 13;
        constexpr float kMenuButtonSize = static_cast<float>(kMenuButtonDots * presentation::kPixelScale);
        constexpr float kMenuButtonMargin = 8.0f;   // 창 오른쪽 끝 · 띠 윗변에서 띄우는 거리
        constexpr float kPanelRightMargin = 8.0f;   // 패널과 창 오른쪽 끝 사이
        constexpr float kMenuButtonGap = 4.0f;      // 버튼 · 재화 탭 · 일지 버튼 사이
        constexpr float kJournalWidth = 360.0f;     // 일지 창 폭 (큰 책보다 좁게)
        constexpr float kSettingsWidth = 380.0f;    // 설정 창 폭
        constexpr float kJournalGap = 6.0f;         // 큰 책과 나란히 열릴 때 사이

        // 도트 하나 (버튼 중심 기준 dx, dy 도트)
        void FillDot(SDL_Renderer* r, const SDL_FRect& button, int dx, int dy)
        {
            const float s = static_cast<float>(presentation::kPixelScale);
            const float cx = button.x + button.w * 0.5f;
            const float cy = button.y + button.h * 0.5f;
            const SDL_FRect dot{ cx + (static_cast<float>(dx) - 0.5f) * s, cy + (static_cast<float>(dy) - 0.5f) * s, s, s };
            SDL_RenderFillRect(r, &dot);
        }

        // 도트 원: 중심에서 radius 도트 안쪽을 채운다
        void FillDotDisc(SDL_Renderer* r, const SDL_FRect& button, float radius)
        {
            const int half = kMenuButtonDots / 2;
            for (int dy = -half; dy <= half; ++dy)
            {
                for (int dx = -half; dx <= half; ++dx)
                {
                    if (static_cast<float>(dx * dx + dy * dy) <= radius * radius) FillDot(r, button, dx, dy);
                }
            }
        }

        enum class ButtonIcon { Lines, Gear };   // 닫혀 있을 때의 아이콘 (열리면 둘 다 v)

        void DrawMenuButton(SDL_Renderer* r, const SDL_FRect& button, bool open, bool hover,
            ButtonIcon icon = ButtonIcon::Lines)
        {
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(r, 38, 24, 16, 235);                    // 테두리 (짙은 가죽)
            FillDotDisc(r, button, 6.5f);
            if (hover) SDL_SetRenderDrawColor(r, 124, 82, 50, 245);        // 마우스를 올리면 조금 밝게
            else       SDL_SetRenderDrawColor(r, 96, 62, 38, 235);         // 가죽
            FillDotDisc(r, button, 5.5f);

            SDL_SetRenderDrawColor(r, 240, 220, 170, 255);                 // 아이콘 (양피지 색)
            if (!open && icon == ButtonIcon::Gear)
            {
                // 톱니바퀴: 9x9 (가운데 구멍 + 바퀴 + 이 8개)
                static const char* const gear[9] = {
                    "...XXX...",
                    ".X.XXX.X.",
                    "..XXXXX..",
                    "XXX...XXX",
                    "XXX...XXX",
                    "XXX...XXX",
                    "..XXXXX..",
                    ".X.XXX.X.",
                    "...XXX...",
                };
                for (int row = 0; row < 9; ++row)
                    for (int col = 0; col < 9; ++col)
                        if (gear[row][col] == 'X') FillDot(r, button, col - 4, row - 4);
            }
            else if (!open)
            {
                // ≡ : 열기
                for (int dy : { -2, 0, 2 })
                    for (int dx = -3; dx <= 3; ++dx) FillDot(r, button, dx, dy);
            }
            else
            {
                // v : 아래로 접기 (두 도트 굵기)
                for (int i = -3; i <= 3; ++i)
                {
                    const int y = 2 - std::abs(i);   // i=0에서 가장 아래 (뾰족한 끝)
                    FillDot(r, button, i, y);
                    FillDot(r, button, i, y - 1);
                }
            }
        }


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

        std::string PathToUtf8(const std::filesystem::path& path)
        {
            const std::u8string s = path.u8string();
            return std::string(s.begin(), s.end());
        }

        std::filesystem::path WithSuffix(const std::filesystem::path& path, const std::string& suffix)
        {
            std::filesystem::path out = path;
            out += suffix;
            return out;
        }

        bool TryLoadCamp(sim::Camp& camp, const std::filesystem::path& path)
        {
            const auto loaded = core::ReadJson(path);
            return loaded && camp.LoadFromJson(*loaded);   // 실패하면 camp는 그대로 (새 게임 상태)
        }

        // 세이브 불러오기
        //  성공 → save.json.bak에 복사해 둔다 (마지막으로 잘 읽힌 세이브)
        //  실패 → 깨진 파일을 save.json.broken-<시각>으로 보관 (덮어쓰지 않음) → .bak으로 다시 시도
        //         → 그래도 안 되면 새 게임. 어느 쪽이든 알림 창으로 알린다 (조용히 새로 시작하지 않게)
        void LoadCampOrBackup(sim::Camp& camp, const std::filesystem::path& savePath, SDL_Window* window)
        {
            const std::filesystem::path backupPath = WithSuffix(savePath, ".bak");
            std::error_code ec;
            const bool hasSave = std::filesystem::exists(savePath, ec);
            const bool hasBackup = std::filesystem::exists(backupPath, ec);
            if (!hasSave && !hasBackup) return;   // 처음 하는 게임

            if (hasSave && TryLoadCamp(camp, savePath))
            {
                std::filesystem::copy_file(savePath, backupPath, std::filesystem::copy_options::overwrite_existing, ec);
                if (ec) SDL_Log("[세이브] 백업 실패: %s", ec.message().c_str());
                const long long awaySec = static_cast<long long>(sim::NowSec() - camp.GetLastSeenTime());
                SDL_Log("[세이브] 불러옴 (자리 비운 시간 %lld초)", awaySec);
                return;
            }

            // 읽지 못한 세이브는 지우지 않고 시각을 붙여 따로 둔다 (다음 실패가 덮어쓰지 않게)
            std::string keptNote;
            if (hasSave)
            {
                char stamp[32] = "unknown";
                const std::time_t t = std::time(nullptr);
                std::tm local{};
                if (localtime_s(&local, &t) == 0) std::strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", &local);
                const std::filesystem::path broken = WithSuffix(savePath, std::string(".broken-") + stamp);
                std::filesystem::copy_file(savePath, broken, std::filesystem::copy_options::overwrite_existing, ec);
                keptNote = ec ? std::string("\n\n(원래 파일을 따로 보관하지 못했습니다)")
                              : "\n\n원래 파일은 지우지 않고 보관해 두었습니다:\n" + PathToUtf8(broken);
            }

            if (hasBackup && TryLoadCamp(camp, backupPath))
            {
                SDL_Log("[세이브] save.json을 읽지 못해 save.json.bak으로 불러옴");
                const std::string message = "세이브 파일을 읽지 못해, 마지막으로 정상이던 백업에서 불러왔습니다.\n"
                    "그 뒤에 한 진행은 빠져 있을 수 있습니다." + keptNote;
                SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "Visibon Camp", message.c_str(), window);
                return;
            }

            SDL_Log("[세이브] 불러오기 실패 → 새로 시작");
            const std::string message = "세이브 파일을 읽지 못해 새 캠프로 시작합니다.\n"
                "더 새로운 버전에서 저장했거나 파일이 손상되었을 수 있습니다." + keptNote;
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "Visibon Camp", message.c_str(), window);
        }

        presentation::SoundAnchor ParseAnchor(const std::string& s)
        {
            if (s == "campfire")   return presentation::SoundAnchor::Campfire;
            if (s == "left_edge")  return presentation::SoundAnchor::LeftEdge;
            if (s == "right_edge") return presentation::SoundAnchor::RightEdge;
            if (s == "birds")      return presentation::SoundAnchor::Birds;
            if (s == "dragon")     return presentation::SoundAnchor::Dragon;
            return presentation::SoundAnchor::Global;
        }

        presentation::SoundTime ParseSoundTime(const std::string& s)
        {
            if (s == "day")   return presentation::SoundTime::Day;
            if (s == "night") return presentation::SoundTime::Night;
            return presentation::SoundTime::Always;
        }

        // 소리 목록(assets/data/sounds.json)을 읽어 효과음 등록 + 앰비언트 루프 만들기. 없거나 깨졌으면 소리 없이 계속
        // "gapSec": [최소, 최대] 또는 숫자 하나 → lo, hi (없으면 그대로)
        void ReadRange(const nlohmann::json& j, const char* key, float& lo, float& hi)
        {
            const auto it = j.find(key);
            if (it == j.end()) return;
            if (it->is_array() && it->size() == 2)
            {
                lo = std::max(0.0f, (*it)[0].get<float>());
                hi = std::max(0.0f, (*it)[1].get<float>());
            }
            else
            {
                lo = hi = std::max(0.0f, it->get<float>());
            }
        }

        // 배경음악 목록 ("music")
        presentation::MusicDef ReadMusic(const nlohmann::json& root)
        {
            presentation::MusicDef def;
            const auto it = root.find("music");
            if (it == root.end() || !it->is_object()) return def;
            const nlohmann::json& m = *it;

            ReadRange(m, "gapSec", def.gapMinSec, def.gapMaxSec);
            def.firstDelaySec = std::max(0.0f, m.value("firstDelaySec", def.firstDelaySec));
            def.fadeSec = std::max(0.1f, m.value("fadeSec", def.fadeSec));
            for (const nlohmann::json& t : m.value("tracks", nlohmann::json::array()))
            {
                presentation::MusicTrackDef track;
                track.file = t.at("file").get<std::string>();
                track.time = ParseSoundTime(t.value("time", std::string("always")));
                track.volume = std::clamp(t.value("volume", track.volume), 0.0f, 1.0f);
                def.tracks.push_back(std::move(track));
            }
            return def;
        }

        void LoadSounds(platform::Audio& audio, presentation::SoundScape& soundscape, presentation::MusicPlayer& music)
        {
            if (!audio.IsReady()) return;
            const auto json = core::ReadJson(core::PathFromUtf8(core::AssetPath("data/sounds.json")));
            if (!json)
            {
                // 파일이 없거나 JSON 문법이 깨졌다 (쉼표 하나만 빠져도 소리가 전부 안 난다)
                SDL_Log("[audio] sounds.json missing or invalid JSON -> no sound");
                return;
            }

            int loaded = 0;
            std::vector<presentation::AmbientDef> ambient;
            // 항목마다 따로 읽는다: 한 항목이 틀려도 (그 소리만 빠지고) 뒤 항목들은 그대로 읽히게
            for (const nlohmann::json& s : json->value("sfx", nlohmann::json::array()))
            {
                try
                {
                    if (audio.LoadSound(s.at("id").get<std::string>(), core::AssetPath(s.at("file").get<std::string>()),
                            s.value("volume", 1.0f), s.value("minGapSec", 0.1),
                            s.value("then", std::string{}), s.value("thenDelaySec", 0.0)))   // 끝나면 이어서 낼 소리
                    {
                        ++loaded;
                    }
                }
                catch (const nlohmann::json::exception& e)
                {
                    SDL_Log("[audio] sounds.json sfx entry skipped: %s", e.what());
                }
            }
            for (const nlohmann::json& a : json->value("ambient", nlohmann::json::array()))
            {
                try
                {
                    presentation::AmbientDef def;
                    def.id = a.value("id", std::string{});
                    // "file": 하나 / "files": 여럿 (한 번씩 골라서 튼다). "file"에 목록을 써도 받아 준다
                    const nlohmann::json& files = a.contains("files") ? a.at("files") : a.at("file");
                    if (files.is_array()) def.files = files.get<std::vector<std::string>>();
                    else                  def.files.push_back(files.get<std::string>());
                    ReadRange(a, "gapSec", def.gapMinSec, def.gapMaxSec);   // 한 번 튼 뒤 다음까지 쉬는 시간
                    def.volume = std::clamp(a.value("volume", def.volume), 0.0f, 1.0f);
                    def.anchor = ParseAnchor(a.value("anchor", std::string("global")));
                    def.offset = a.value("offset", def.offset);
                    def.radius = std::max(1.0f, a.value("radius", def.radius));
                    def.time = ParseSoundTime(a.value("time", std::string("always")));
                    def.flareBoost = std::max(0.0f, a.value("flareBoost", def.flareBoost));
                    ambient.push_back(std::move(def));
                }
                catch (const nlohmann::json::exception& e)
                {
                    SDL_Log("[audio] sounds.json ambient entry '%s' skipped: %s",
                        a.value("id", std::string("?")).c_str(), e.what());
                }
            }
            soundscape.Init(audio, std::move(ambient));   // 파일이 있는 것만 루프가 된다

            presentation::MusicDef musicDef;
            try
            {
                musicDef = ReadMusic(*json);
            }
            catch (const nlohmann::json::exception& e)
            {
                SDL_Log("[audio] sounds.json music error: %s", e.what());
            }
            music.Init(audio, std::move(musicDef));        // 파일이 있는 곡만 남는다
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
            // 작별: 장면 · 쪽지 번호는 다음 프레임에 ConsumeDepartures로 맞춘다 (떠난 용병과 같은 길)
            if (action.farewellAdventurer >= 0 && camp.Farewell(action.farewellAdventurer)) audio.Play("note");
            if (action.contractMercenary >= 0 && camp.Contract(action.contractMercenary)) audio.Play("coin");   // 계약금
            if (action.enlistMercenary >= 0 && camp.Enlist(action.enlistMercenary)) audio.Play("recruit");
            if (action.continueAfterEnding) camp.ContinueAfterEnding();
            if (action.buyPerk >= 0 && camp.BuyPerk(action.buyPerk))            audio.Play("perk");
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
        if (!LoadGameDataOrAlert(gameData)) return false;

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
        m_scene.Init(m_strip.GetRenderer(), m_camp, static_cast<float>(m_strip.GetWidth()) / m_display.gameScale);
        PassEquipmentIcons();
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
        presentation::SetEquipmentIcons({});   // 그림 텍스처가 지워지기 전에 놓는다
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
                // 누르고 있던 사람: 떠났으면 누르기를 취소, 뒤 번호면 당긴다 (안 그러면 뗄 때 다른 사람이 눌린다)
                if (m_press.active)
                {
                    if (m_press.index == index)
                    {
                        if (m_press.dragging) m_scene.SetDropHighlight(nullptr);   // 장면은 이미 놓았다. 테두리만 지운다
                        m_press = Press{};
                    }
                    else if (m_press.index > index) --m_press.index;
                }
            }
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
            m_layout = layout;   // 다음 프레임의 클릭 처리가 쓴다 (지금 화면에 그려진 배치)
            // 일지: 열려 있는 동안 쓰인 줄은 바로 읽은 것으로
            if (m_journalOpen) m_panelState.journalSeenTotal = m_camp.GetJournalTotal();
            m_journalUnread = presentation::CountUnreadJournal(m_camp, m_panelState.journalSeenTotal);
            const SDL_FPoint mouse = GetMouseInWindow();
            UpdatePress(mouse, appTime);   // 모험가를 누르고 있으면: 클릭인지 끌기인지, 들고 옮기기, 내려놓기
            const SDL_FRect journalButton = JournalButtonRect(layout);
            m_journalHover = SDL_PointInRectFloat(&mouse, &journalButton);
            m_expeditionHover = IsOverExpeditionTab(mouse);
            const SDL_FRect menuButton = MenuButtonRect(layout);
            m_menuHover = SDL_PointInRectFloat(&mouse, &menuButton);
            const SDL_FRect settingsButton = SettingsButtonRect(layout);
            m_settingsHover = SDL_PointInRectFloat(&mouse, &settingsButton);
            const SDL_FRect resourceTab = ResourceTabRect(layout);
            m_resourceHover = SDL_PointInRectFloat(&mouse, &resourceTab);
            const bool overHud = m_menuHover || m_settingsHover || m_resourceHover || m_journalHover || m_expeditionHover;   // 오른쪽 위 버튼 · 탭들
            const bool overPanel = IsOverUi(layout, mouse);
            m_overUi = overPanel;   // 다음 프레임의 클릭 · 휠이 쓴다 (ImGui의 WantCaptureMouse는 옛 마우스 위치 기준일 수 있어서)
            sim::Resource hoverResource{};
            float hoverRowY = 0.0f;
            if (!overPanel && presentation::ResourceTabRowAt(resourceTab, m_resourcesOpen, mouse, hoverResource, hoverRowY))
            {
                // 재화 탭: 올린 줄의 자원 이름과 양
                m_scene.UpdateHudHover(std::string(sim::GetResourceName(hoverResource)) + " " +
                    std::to_string(m_camp.GetInventory()[hoverResource]), resourceTab.x, hoverRowY, appTime);
            }
            else
            {
                m_scene.UpdateHover(m_camp, mouse, !overPanel && !overHud && !m_press.dragging, appTime);
            }
            UpdateClickThrough(overPanel || overHud, mouse);   // 버튼 · 탭 위에선 클릭을 받는다

            Render(layout, world, appTime, nowSec);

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
                const bool overHud = m_menuHover || m_settingsHover || m_resourceHover || m_journalHover || m_expeditionHover;
                if (!overHud && m_scene.HitTest(mouse).interaction == presentation::Interaction::Wheel)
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
        // 메뉴 버튼이 가장 먼저 (모험가 · 쪽지가 겹쳐 있어도 버튼이 이긴다)
        const SDL_FRect menuButton = MenuButtonRect(m_layout);
        if (SDL_PointInRectFloat(&point, &menuButton))
        {
            TogglePanel();
            return;
        }
        const SDL_FRect settingsButton = SettingsButtonRect(m_layout);
        if (SDL_PointInRectFloat(&point, &settingsButton))
        {
            ToggleSettings();
            return;
        }
        // 원정 탭: 큰 책을 원정 쪽으로 연다 (이미 원정 쪽이 열려 있으면 닫는다)
        if (IsOverExpeditionTab(point))
        {
            if (m_panelOpen && m_panelState.tab == presentation::PanelTab::Expedition)
            {
                TogglePanel();
            }
            else
            {
                m_panelState.tab = presentation::PanelTab::Expedition;
                if (!m_panelOpen) TogglePanel();
                else m_audio.Play("note");   // 열린 책에서 책갈피만 넘긴다
            }
            return;
        }
        const SDL_FRect journalButton = JournalButtonRect(m_layout);
        if (SDL_PointInRectFloat(&point, &journalButton))
        {
            ToggleJournal();
            return;
        }
        // 재화 탭: 어디를 눌러도 위로 펼치기 / 접기
        const SDL_FRect resourceTab = ResourceTabRect(m_layout);
        if (SDL_PointInRectFloat(&point, &resourceTab))
        {
            m_resourcesOpen = !m_resourcesOpen;
            m_audio.Play("note");
            return;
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
            m_press = Press{ true, false, hit.adventurerIndex, point };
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
            m_panelState.selectedAdventurer = index;   // 큰 책을 열면 이 사람이 골라져 있게
            presentation::ToggleNote(m_panelState, presentation::AdventurerNoteId(index));
            m_audio.Play("note", PanForScreenX(point.x));
        }
    }

    void Game::UpdatePress(SDL_FPoint mouse, double appTime)
    {
        if (!m_press.active) return;

        // 떼었는지는 전역 상태로 본다 (빠른 클릭이면 누르기 · 떼기가 한 프레임 안에 다 지나간다)
        const bool held = (SDL_GetGlobalMouseState(nullptr, nullptr) & SDL_BUTTON_LMASK) != 0;

        if (!m_press.dragging)
        {
            const float dx = mouse.x - m_press.start.x;
            const float dy = mouse.y - m_press.start.y;
            if (held && dx * dx + dy * dy >= kDragStartPx * kDragStartPx && m_scene.BeginCarry(m_press.index, m_press.start))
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
            ClickAdventurer(press.index, press.start);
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
        const int wantPanel = kPanelHeight;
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
        if (!force && ImGui::IsAnyItemActive()) return;   // 슬라이더를 끄는 중이면 놓은 뒤에 한 번만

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

    void Game::Render(const StripLayout& layout, const StripLayout& world, double appTime, sim::TimeSec nowSec)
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
        if (AnyUiOpen() || m_scene.HasOverlay(appTime))
        {
            m_imgui.BeginFrame();
            m_scene.DrawOverlay(ImGui::GetForegroundDrawList(), appTime);
            if (m_panelOpen) DrawPanel(layout, nowSec);
            if (m_journalOpen) DrawJournal(layout);
            if (m_settingsOpen) DrawSettings(layout);
            if (HasEncounter()) DrawEncounter(layout, nowSec);
            for (const presentation::PanelAction& action :
                presentation::DrawFacilityNotes(m_camp, m_panelState, m_noteFrames, nowSec, MakePortraits(), MakeJobPortraits()))
            {
                ApplyPanelAction(m_camp, action, nowSec, m_audio);
            }
            RememberPopupRects();
            m_imgui.EndFrame(r);
        }
        else
        {
            m_popupRects.clear();   // ImGui 프레임이 없으면 팝업도 없다
        }

        // 메뉴 버튼: ImGui 밖에서 SDL로 (패널이 닫혀 있어도 ImGui 프레임을 돌리지 않게) · 쪽지보다 위에
        DrawMenuButton(r, MenuButtonRect(layout), m_panelOpen, m_menuHover);
        DrawMenuButton(r, SettingsButtonRect(layout), m_settingsOpen, m_settingsHover, ButtonIcon::Gear);
        presentation::DrawResourceTab(r, ResourceTabRect(layout), m_camp.GetInventory(), m_resourcesOpen, m_resourceHover);
        presentation::DrawJournalButton(r, JournalButtonRect(layout), m_journalUnread, m_journalOpen, m_journalHover);
        presentation::DrawExpeditionTab(r, ExpeditionTabRect(layout), m_camp.GetExpeditions(), nowSec, m_expeditionHover);

        m_imgui.RenderForeground(r);   // 말풍선은 버튼 · 탭보다 위에 (ImGui 프레임이 없었으면 아무것도 안 한다)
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
            const presentation::PanelTab tabBefore = m_panelState.tab;
            const presentation::PanelAction action =
                presentation::DrawCampPanel(m_camp, m_panelState, nowSec, MakePortraits(), MakeBuildingArt());
            if (m_panelState.tab != tabBefore) m_audio.Play("note");   // 책갈피(탭) 넘기기 = 쪽지 소리
            ApplyPanelAction(m_camp, action, nowSec, m_audio);
            if (action.focusAdventurer >= 0) m_scene.FollowAdventurer(action.focusAdventurer);   // 쪽지가 닫히면 멈춘다
            if (action.closePanel)
            {
                m_panelOpen = false;
                m_audio.Play("book_close");
            }
            if (action.becomeLegend && m_camp.BecomeLegend())
            {
                StartNewLegend();
                m_audio.Play("legend");
            }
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
        presentation::SetEquipmentIcons({});   // 그림 텍스처가 지워지기 전에 놓는다
        m_scene.Destroy();
        m_scene.Init(m_strip.GetRenderer(), m_camp, static_cast<float>(m_strip.GetWidth()) / m_display.gameScale);
        PassEquipmentIcons();
    }

    void Game::PassEquipmentIcons()
    {
        // 장비 그림을 패널에 (장비 id → 그림). 그림이 없는 장비는 넣지 않는다 → 글자 아이콘
        std::unordered_map<std::string, presentation::Portrait> icons;
        // 장면의 그림 번호: [0, 장비 수) = 장비, 그 뒤 = 전리품
        const sim::GameData& data = m_camp.GetData();
        const int equipCount = static_cast<int>(data.equipment.size());
        const int total = equipCount + static_cast<int>(data.lootItems.size());
        for (int i = 0; i < total; ++i)
        {
            presentation::Portrait p;
            if (!m_scene.GetEquipmentIcon(i, p.texture, p.src)) continue;
            icons.emplace(i < equipCount ? data.equipment[i].id : data.lootItems[i - equipCount].id, p);
        }
        presentation::SetEquipmentIcons(std::move(icons));
    }

    SDL_FRect Game::PanelRect(const StripLayout& layout) const
    {
        // 오른쪽부터 설정 · 큰 책 · 일지 순으로 열린 것끼리 나란히 (설정이 닫혀 있으면 큰 책이 오른쪽 끝)
        float right = layout.width - kPanelRightMargin;
        if (m_settingsOpen) right = SettingsRect(layout).x - kJournalGap;
        return SDL_FRect{ right - kPanelWidth, 0.0f,
                          kPanelWidth, static_cast<float>(m_strip.GetPanelHeight()) };
    }

    SDL_FRect Game::SettingsRect(const StripLayout& layout) const
    {
        return SDL_FRect{ layout.width - kPanelRightMargin - kSettingsWidth, 0.0f,
                          kSettingsWidth, static_cast<float>(kPanelHeight) - 4.0f };
    }

    SDL_FRect Game::SettingsButtonRect(const StripLayout& layout) const
    {
        // 머리 공간이 있으면 그 오른쪽 끝 가운데 (건물 · 모험가와 안 겹치게), 없으면 띠 오른쪽 위
        const float headroom = layout.stripTop - layout.skyTop;
        const float y = (headroom >= kMenuButtonSize)
            ? layout.skyTop + (headroom - kMenuButtonSize) * 0.5f
            : layout.stripTop + kMenuButtonMargin;
        return SDL_FRect{ layout.width - kMenuButtonSize - kMenuButtonMargin, y,
                          kMenuButtonSize, kMenuButtonSize };
    }

    void Game::ToggleSettings()
    {
        m_settingsOpen = !m_settingsOpen;
        m_audio.Play(m_settingsOpen ? "book_open" : "book_close");
    }

    void Game::DrawSettings(const StripLayout& layout)
    {
        const SDL_FRect rect = SettingsRect(layout);
        ImGui::SetNextWindowPos(ImVec2(rect.x, rect.y));
        ImGui::SetNextWindowSize(ImVec2(rect.w, rect.h));
        const ImGuiWindowFlags flags =
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
        if (ImGui::Begin("설정##settings", nullptr, flags))
        {
            switch (presentation::DrawSettingsWindow(m_display, m_background.GetHour()))
            {
            case presentation::SettingsResult::Close: ToggleSettings(); break;
            case presentation::SettingsResult::Quit:  m_running = false; break;   // ESC · 트레이 [종료]와 같은 길 (루프가 끝나면 저장)
            case presentation::SettingsResult::None:  break;
            }
        }
        ImGui::End();
    }

    SDL_FRect Game::MenuButtonRect(const StripLayout& layout) const
    {
        // 큰 책이 열려도 같은 자리 (패널은 그 위쪽 공간에 열린다). 아이콘만 ≡ → v
        return MenuButtonHomeRect(layout);
    }

    SDL_FRect Game::MenuButtonHomeRect(const StripLayout& layout) const
    {
        // 톱니바퀴(설정) 버튼 왼쪽
        SDL_FRect rect = SettingsButtonRect(layout);
        rect.x -= kMenuButtonSize + kMenuButtonGap;
        return rect;
    }

    SDL_FRect Game::ResourceTabRect(const StripLayout& layout) const
    {
        // 메뉴 버튼 왼쪽에 붙는다
        const SDL_FRect home = MenuButtonHomeRect(layout);
        return presentation::ResourceTabRect(home.x - kMenuButtonGap, home.y + home.h * 0.5f,
            m_camp.GetInventory(), m_resourcesOpen);
    }

    SDL_FRect Game::JournalButtonRect(const StripLayout& layout) const
    {
        // 재화 탭 왼쪽 (탭 너비는 열고 닫아도 같아서 닫힌 탭 기준으로 맞춘다)
        const SDL_FRect home = MenuButtonHomeRect(layout);
        const SDL_FRect tab = ResourceTabRect(layout);
        return presentation::JournalButtonRect(tab.x - kMenuButtonGap, home.y + home.h * 0.5f, m_journalUnread);
    }

    SDL_FRect Game::ExpeditionTabRect(const StripLayout& layout) const
    {
        const SDL_FRect home = MenuButtonHomeRect(layout);
        const SDL_FRect journal = JournalButtonRect(layout);
        return presentation::ExpeditionTabRect(journal.x - kMenuButtonGap, home.y + home.h * 0.5f);
    }

    bool Game::IsOverExpeditionTab(SDL_FPoint point) const
    {
        if (m_camp.GetExpeditions().empty()) return false;
        const SDL_FRect rect = ExpeditionTabRect(m_layout);
        return SDL_PointInRectFloat(&point, &rect);
    }

    SDL_FRect Game::JournalRect(const StripLayout& layout) const
    {
        // 열린 창들(설정 · 큰 책)의 왼쪽
        const float height = static_cast<float>(kPanelHeight) - 4.0f;
        float right = layout.width - kPanelRightMargin;
        if (m_panelOpen) right = PanelRect(layout).x - kJournalGap;
        else if (m_settingsOpen) right = SettingsRect(layout).x - kJournalGap;
        return SDL_FRect{ right - kJournalWidth, 0.0f, kJournalWidth, height };
    }

    void Game::ToggleJournal()
    {
        m_journalOpen = !m_journalOpen;
        if (m_journalOpen) m_panelState.journalWindowLastSize = 0;   // 열 때 맨 아래(최근)부터
        m_audio.Play("note");
    }

    void Game::DrawJournal(const StripLayout& layout)
    {
        const SDL_FRect rect = JournalRect(layout);
        ImGui::SetNextWindowPos(ImVec2(rect.x, rect.y));
        ImGui::SetNextWindowSize(ImVec2(rect.w, rect.h));
        const ImGuiWindowFlags flags =
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
        if (ImGui::Begin("모험 일지##journal", nullptr, flags))
        {
            if (presentation::DrawJournalWindow(m_camp, m_panelState)) ToggleJournal();
        }
        ImGui::End();
    }

    std::vector<presentation::Portrait> Game::MakePortraits() const
    {
        std::vector<presentation::Portrait> portraits(m_camp.GetAdventurerCount());   // 모험가 번호 = 얼굴 그림
        for (int i = 0; i < static_cast<int>(portraits.size()); ++i)
        {
            presentation::Portrait& p = portraits[i];
            if (!m_scene.GetPortrait(i, p.texture, p.src, p.tint)) p.texture = nullptr;
        }
        return portraits;
    }

    std::vector<presentation::Portrait> Game::MakeJobPortraits() const
    {
        const sim::GameData& data = m_camp.GetData();
        std::vector<presentation::Portrait> portraits(data.jobs.size());   // 직업 번호 = 얼굴 그림 (모집 후보용)
        for (int j = 0; j < static_cast<int>(portraits.size()); ++j)
        {
            presentation::Portrait& p = portraits[j];
            if (!m_scene.GetJobPortrait(data, j, p.texture, p.src, p.tint)) p.texture = nullptr;
        }
        return portraits;
    }

    std::vector<presentation::Portrait> Game::MakeBuildingArt() const
    {
        std::vector<presentation::Portrait> art(m_camp.GetData().facilities.size());   // 시설 번호 = 건물 그림 (건설 탭)
        for (int i = 0; i < static_cast<int>(art.size()); ++i)
        {
            presentation::Portrait& p = art[i];
            if (!m_scene.GetBuildingArt(i, std::max(1, m_camp.GetFacilityLevel(i)), p.texture, p.src)) p.texture = nullptr;
        }
        return art;
    }

    SDL_FRect Game::EncounterRect(const StripLayout& layout) const
    {
        // 일지 버튼 위 (오른쪽을 맞춘다). 일지 · 큰 책 · 설정 창이 열려 있으면 그 왼쪽으로 비켜 선다
        const SDL_FRect button = JournalButtonRect(layout);
        float right = button.x + button.w;
        if (m_journalOpen) right = std::min(right, JournalRect(layout).x - kJournalGap);
        else if (m_panelOpen) right = std::min(right, PanelRect(layout).x - kJournalGap);
        else if (m_settingsOpen) right = std::min(right, SettingsRect(layout).x - kJournalGap);
        const float w = presentation::kEncounterWidth;
        const float h = presentation::kEncounterHeight;
        const float x = std::max(kPanelRightMargin, right - w);
        const float y = std::max(0.0f, button.y - kJournalGap - h);
        return SDL_FRect{ x, y, w, h };
    }

    void Game::DrawEncounter(const StripLayout& layout, sim::TimeSec nowSec)
    {
        const SDL_FRect rect = EncounterRect(layout);
        ImGui::SetNextWindowPos(ImVec2(rect.x, rect.y));
        ImGui::SetNextWindowSize(ImVec2(rect.w, rect.h));
        const ImGuiWindowFlags flags =
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
            ImGuiWindowFlags_NoSavedSettings;
        if (ImGui::Begin("만남##encounter", nullptr, flags))
        {
            ApplyPanelAction(m_camp, presentation::DrawEncounterWindow(m_camp, nowSec), nowSec, m_audio);
        }
        ImGui::End();
    }

    void Game::TogglePanel()
    {
        m_panelOpen = !m_panelOpen;
        m_audio.Play(m_panelOpen ? "book_open" : "book_close");
    }


    void Game::PlaceNotes(const StripLayout& layout)
    {
        std::vector<presentation::NoteAnchor> anchors;
        std::erase_if(m_panelState.openNotes, [&](int noteId)
            {
                float x = 0.0f;
                // 대상이 없으면 닫는다: 안 지어진 건물 · 원정을 떠나 화면 밖으로 나간(또는 없는) 모험가
                const bool found = presentation::IsRelicShelfNote(noteId) ? m_scene.GetRelicShelfScreenX(x)
                    : presentation::IsNoticeBoardNote(noteId) ? m_scene.GetNoticeBoardScreenX(x)
                    : presentation::IsAdventurerNote(noteId)
                    ? m_scene.GetAdventurerScreenX(presentation::NoteAdventurer(noteId), x)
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
                presentation::AdventurerNoteId(followed)) == m_panelState.openNotes.end())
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

    void Game::RememberPopupRects()
    {
        // 열린 팝업 (확인 창 · 콤보 목록 등)은 쪽지 · 책 밖으로 삐져나올 수 있다 → 그 자리도 클릭을 받아야 한다
        m_popupRects.clear();
        for (const ImGuiWindow* window : ImGui::GetCurrentContext()->Windows)
        {
            if (!window->Active || window->Hidden) continue;
            if ((window->Flags & ImGuiWindowFlags_Popup) == 0 || (window->Flags & ImGuiWindowFlags_Tooltip) != 0) continue;
            m_popupRects.push_back(SDL_FRect{ window->Pos.x, window->Pos.y, window->Size.x, window->Size.y });
        }
    }

    bool Game::IsOverUi(const StripLayout& layout, SDL_FPoint mouse) const
    {
        for (const SDL_FRect& rect : m_popupRects)
        {
            if (SDL_PointInRectFloat(&mouse, &rect)) return true;
        }
        if (m_panelOpen)
        {
            const SDL_FRect panelRect = PanelRect(layout);
            if (SDL_PointInRectFloat(&mouse, &panelRect)) return true;
        }
        if (m_journalOpen)
        {
            const SDL_FRect journalRect = JournalRect(layout);
            if (SDL_PointInRectFloat(&mouse, &journalRect)) return true;
        }
        if (m_settingsOpen)
        {
            const SDL_FRect settingsRect = SettingsRect(layout);
            if (SDL_PointInRectFloat(&mouse, &settingsRect)) return true;
        }
        if (HasEncounter())
        {
            const SDL_FRect encounterRect = EncounterRect(layout);
            if (SDL_PointInRectFloat(&mouse, &encounterRect)) return true;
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
                m_camp.RecordDialogue(dialogue, idle[x], idle[y], m_rng());   // 일지 · 가끔 친밀도 ±1 → dirty → 저장
                return;
            }
        }
    }

}