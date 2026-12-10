#pragma once

// 게임 전체의 흐름: 초기화 → 메인 루프 → 정리.
// main.cpp는 이 클래스를 만들고 Init · Run만 부른다. 정리는 소멸자가 한다 (RAII)

#include <atomic>
#include <filesystem>
#include <mutex>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "Platform/Audio.h"
#include "Platform/StripWindow.h"
#include "Platform/TrayIcon.h"

#include "Presentation/Ui/Panel/CampPanel.h"
#include "Presentation/Ui/Hud.h"
#include "Presentation/Ui/ItemIcons.h"
#include "Presentation/Ui/ImGuiLayer.h"
#include "Presentation/Scene/StripScene.h"
#include "Presentation/Scene/BackgroundLayer.h"
#include "Presentation/DisplaySettings.h"
#include "Presentation/Scene/SkyLayer.h"
#include "Presentation/Sound/SoundScape.h"
#include "Presentation/Sound/MusicPlayer.h"
#include "Presentation/Ui/MusicNotes.h"

#include "Simulation/Camp.h"

#include "App/DevTools.h"   // 시연 · 테스트용 (test/dev-tools 브랜치)

namespace vc::app
{
    class Game
    {
    public:
        Game() = default;
        ~Game();   // Shutdown — main이 어디서 끝나든 저장 · 정리된다
        Game(const Game&) = delete;
        Game& operator=(const Game&) = delete;

        bool Init();       // 실패하면 false (원인은 로그 · 에러 창)
        void Run();        // 종료할 때까지 루프
        void Shutdown();   // 저장 + 정리. 여러 번 불려도 안전

    private:
        // ── 루프의 단계들 ──
        void HandleEvents();
        void HandleClick(SDL_FPoint point);
        void SyncPanelHeight();
        void UpdateClickThrough(bool overPanel, SDL_FPoint mouse);
        SDL_FPoint GetMouseInWindow() const;   // 전역 마우스 → 창 안 좌표
        void Render(const presentation::StripLayout& world, double appTime, sim::TimeSec nowSec);   // world = 장면 배치

        // ── 게임 크기 (설정 창의 배율 버튼) ──
        // 장면은 원래 크기(도트 3px)로 m_worldTarget에 그린 뒤 배율만큼 늘려 창에 옮긴다. 큰 책 · 버튼 · 말풍선은 그대로
        int ScaledPx(int px) const;                     // 원래 크기 px → 창 px
        presentation::StripLayout MakeWorldLayout();    // 장면을 그릴 화면의 배치 (+ m_world* 갱신)
        bool EnsureWorldTarget(SDL_Renderer* r);
        SDL_Texture* m_worldTarget = nullptr;
        int m_worldTargetW = 0;
        int m_worldTargetH = 0;
        int m_worldWidth = 0;          // 장면 화면 크기 (창 / 배율, 올림)
        int m_worldHeight = 0;
        float m_worldOffsetY = 0.0f;   // 늘린 장면의 윗변이 창의 어디에 오나 (0 이하)
        void ApplyHudResult(const presentation::HudResult& hud, sim::TimeSec nowSec);   // 창에서 누른 것 실행 + 소리
        void LimitFrameRate(Uint64 frameStartNs) const;
        void Save() const;
        void StartNewLegend();   // 전설로 남긴 직후: 패널 · 장면 초기화
        void SyncPresentation(); // Camp의 모험가 목록이 바뀌었을 수 있다 → 장면 · 패널을 모험가 id로 맞춘다

        // ── 설정 · 창 ──
        void HandleTrayCommand(Sint32 command);
        void ApplyWindowSettings();             // 설정 값 → 창 (항상 위 · 투명도) · 트레이 체크
        void UpdateVisibility(Uint64 nowNs);    // 트레이 숨김 · 전체화면 자동 숨김 → 창 보이기/숨기기
        void SaveSettingsIfChanged(bool force); // force=false면 슬라이더를 끄는 동안엔 미룬다

        // ── 소리 ──
        float PanForScreenX(float screenX) const;   // 화면 x → 효과음 좌우 (-1 ~ +1)

        // ── 오른쪽 위 버튼 · 탭과 그 창들 (큰 책 · 설정 · 일지 · 만남) ──
        presentation::Hud m_hud;
        DevTools m_devTools;   // F9 · 트레이 [개발자 도구]
        void TogglePanel();      // 큰 책 열기/닫기 + 소리
        void ToggleSettings();   // 설정 창 열기/닫기 + 소리
        void ToggleJournal();    // 일지 창 열기/닫기 + 소리 (열 때 맨 아래부터)
        void CloseTopWindow();   // ESC: 위에 떠 있는 것 하나만 닫는다 (쪽지 → 설정 → 일지 → 큰 책). 게임은 끄지 않는다

        // ── 모험가 누르기: 그대로 떼면 클릭, 끌면 들어 올려 옮기기 (다른 사람 위에 놓으면 대화) ──
        struct Press
        {
            bool active = false;     // 모험가 위에서 눌렀고 아직 안 뗐다
            bool dragging = false;   // 끌기 시작해서 들고 있다
            sim::AdventurerId id = sim::kNoAdventurer;   // 누른 사람 (여러 프레임에 걸치니 id로. 번호는 Camp::FindAdventurer)
            SDL_FPoint start{};      // 누른 곳 (창 좌표)
        };
        Press m_press;
        void UpdatePress(SDL_FPoint mouse, double appTime);   // 매 프레임
        void ClickAdventurer(int index, SDL_FPoint point);   // 주머니 정리 또는 쪽지
        // 내려놓은 사람(who)이 그 대상과 인터랙션 (대화 · 건물/모닥불 혼잣말 · 앉기). 할 수 없으면 false
        // apply = false면 할 수 있는지만 본다 (들고 있는 동안 테두리 표시용, 아무것도 바꾸지 않음)
        bool DropInteraction(int who, const presentation::StripScene::DropTarget& target, double appTime, bool apply);


        // ※ 정리 순서는 Shutdown에서 직접 정한다 (멤버 소멸 순서에 기대지 않음)
        platform::StripWindow m_strip;
        platform::TrayIcon m_tray;
        platform::Audio m_audio;   // 못 열면 조용히 (게임은 계속)
        presentation::SoundScape m_soundscape;   // 앰비언트: 화면 가운데 기준 거리 · 좌우 · 밤낮
        presentation::MusicPlayer m_music;       // 배경음악: 시간대별 곡, 곡 사이 쉬기, 겹쳐 바꾸기
        presentation::MusicNotes m_musicNotes;   // 음악이 들리는 동안 플레이 버튼 위로 떠오르는 음표
        bool m_volumeDragging = false;           // 음량 조절바를 누른 채 끄는 중 (왼쪽 버튼을 떼면 끝)

        // ── 음악 목록 (설정 창): 기본 또는 내 폴더 ──
        void ApplyMusicLibrary();        // 매 프레임: 고른 목록이 바뀌었으면 그 목록으로 (폴더를 찾아 곡 목록을 만든다)
        void OpenMusicFolderDialog();    // [폴더 추가]: Windows 폴더 고르기 창
        static void SDLCALL OnMusicFolderPicked(void* userdata, const char* const* filelist, int filter);   // 다른 스레드에서 온다
        std::string m_appliedMusicPath;                // 지금 MusicPlayer에 걸린 목록 (빈 문자열 = 기본)
        std::mutex m_pickedMutex;
        std::optional<std::string> m_pickedFolder;     // 폴더 고르기 창에서 고른 폴더 (다음 프레임에 목록에 넣는다)
        std::atomic<bool> m_folderDialogOpen{ false }; // 고르기 창이 떠 있다 (두 번 열지 않게)
        presentation::MusicStatus MakeMusicStatus() const;   // 버튼 줄의 음악 버튼이 보여 줄 상태
        void HandleMusicButton(presentation::HudButton button);   // [재생/멈춤] [다음 곡] [반복]
        std::string MusicHoverText(presentation::HudButton button) const;   // 음악 버튼 말풍선 (아니면 빈 문자열)
        presentation::ImGuiLayer m_imgui;
        presentation::StripScene m_scene;
        presentation::ArtDefs m_art;             // 그림 파일 · 색 · 건물 배치 (게임 데이터와 함께 읽는다)
        presentation::BackgroundLayer m_background;   // 배경
        presentation::DisplaySettings m_display;        // 설정 탭이 바꾸는 값 (settings.json)
        presentation::DisplaySettings m_savedDisplay;   // 마지막으로 파일에 쓴 값 (바뀌었나 비교용)
        std::filesystem::path m_settingsPath;
        bool m_userHidden = false;          // 트레이에서 "캠프 보이기"를 끔
        bool m_autoHidden = false;          // 전체화면 앱 때문에 숨김
        Uint64 m_nextFullscreenCheckNs = 0;
        presentation::SkyLayer m_sky;                 // 머리 공간: 해 · 달 · 새
        sim::Camp m_camp;
        presentation::CampPanelState m_panelState;
        presentation::ItemIcons m_itemIcons;  // 장비 · 전리품 아이콘 (Init에서 한 번. 텍스처 주인)
        presentation::PanelArt m_panelArt;   // 패널이 빌려 쓰는 그림: 얼굴 · 건물 = 장면, 아이템 = m_itemIcons (주인보다 먼저 비운다)
        std::filesystem::path m_savePath;

        bool m_sdlReady = false;      // SDL_Init 성공 (→ SDL_Quit 필요)
        bool m_initialized = false;   // 전부 준비됨 (→ 저장해도 됨)
        bool m_running = false;
        Uint64 m_startNs = 0;         // 연출 타이머 기준
        Uint64 m_prevNs = 0;          // dt 계산용


        // ── 모닥불 대화 ──
        void UpdateCampfireTalk(double appTime);
        void ScheduleNextTalk(double appTime);

        std::mt19937 m_rng{ std::random_device{}() };   // 연출용 난수 (저장되지 않으니 시드가 필요 없다)
        double m_nextTalkTime = 0.0;
        bool m_endingAnnounced = false;   // 엔딩(용 처치) 팡파르를 이미 울렸나

        // ── 혼잣말 ──
        void UpdateMonologue(double appTime);
        double m_nextMonologueTime = 10.0;   // 켜자마자 말하지 않게 조금 뒤부터

        // ── 큰 책 · 건물 쪽지 ──
        void PlaceNotes(const presentation::StripLayout& layout);   // 열린 쪽지의 이번 프레임 자리
        bool AnyUiOpen() const
        {
            return m_hud.AnyWindowOpen() || !m_panelState.openNotes.empty() || HasEncounter() || m_devTools.IsOpen();
        }
        bool HasEncounter() const { return !m_camp.GetWanderers().empty(); }   // 원정에서 만난 사람 → 알림창
        const presentation::PanelArt& RefreshPanelArt();   // 얼굴 · 건물 그림을 이번 프레임 것으로 채워 돌려준다

        std::vector<presentation::PlacedNote> m_noteFrames;   // 매 프레임 다시 계산
        bool m_overUi = false;          // 마우스가 큰 책 · 쪽지 위에 있나 (지난 프레임, 전역 마우스 기준)
    };
}