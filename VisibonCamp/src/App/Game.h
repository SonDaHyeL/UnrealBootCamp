#pragma once

// 게임 전체의 흐름: 초기화 → 메인 루프 → 정리.
// main.cpp는 이 클래스를 만들고 Init · Run만 부른다. 정리는 소멸자가 한다 (RAII)

#include <filesystem>
#include <random>
#include <vector>

#include <SDL3/SDL.h>

#include "Platform/Audio.h"
#include "Platform/StripWindow.h"
#include "Platform/TrayIcon.h"

#include "Presentation/CampPanel.h"
#include "Presentation/ImGuiLayer.h"
#include "Presentation/StripScene.h"
#include "Presentation/BackgroundLayer.h"
#include "Presentation/DisplaySettings.h"
#include "Presentation/SkyLayer.h"
#include "Presentation/SoundScape.h"
#include "Presentation/MusicPlayer.h"

#include "Simulation/Camp.h"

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
        void Render(const presentation::StripLayout& layout, const presentation::StripLayout& world,
            double appTime, sim::TimeSec nowSec);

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
        void DrawPanel(const presentation::StripLayout& layout, sim::TimeSec nowSec);
        void LimitFrameRate(Uint64 frameStartNs) const;
        void Save() const;
        void StartNewLegend();   // 전설로 남긴 직후: 패널 · 장면 초기화

        // ── 설정 · 창 ──
        void HandleTrayCommand(Sint32 command);
        void ApplyWindowSettings();             // 설정 값 → 창 (항상 위 · 투명도) · 트레이 체크
        void UpdateVisibility(Uint64 nowNs);    // 트레이 숨김 · 전체화면 자동 숨김 → 창 보이기/숨기기
        void SaveSettingsIfChanged(bool force); // force=false면 슬라이더를 끄는 동안엔 미룬다

        // ── 소리 ──
        float PanForScreenX(float screenX) const;   // 화면 x → 효과음 좌우 (-1 ~ +1)

        SDL_FRect PanelRect(const presentation::StripLayout& layout) const;
        SDL_FRect MenuButtonRect(const presentation::StripLayout& layout) const;   // 큰 책 열기/닫기 버튼 (열렸나에 따라 자리가 바뀐다)
        SDL_FRect MenuButtonHomeRect(const presentation::StripLayout& layout) const;   // 닫혔을 때의 버튼 자리 (재화 탭의 기준)
        SDL_FRect ResourceTabRect(const presentation::StripLayout& layout) const;      // 재화 탭 (펼쳤나에 따라 높이가 바뀐다)
        void TogglePanel();                     // 큰 책 열기/닫기 + 소리

        // ── 설정 (맨 오른쪽 톱니바퀴 버튼 → 따로 뜨는 창) ──
        SDL_FRect SettingsButtonRect(const presentation::StripLayout& layout) const;
        SDL_FRect SettingsRect(const presentation::StripLayout& layout) const;
        void ToggleSettings();
        void DrawSettings(const presentation::StripLayout& layout);
        bool m_settingsOpen = false;
        bool m_settingsHover = false;

        bool m_resourcesOpen = false;           // 재화 탭을 위로 펼쳤나
        bool m_resourceHover = false;           // 마우스가 재화 탭 위에 있나

        // ── 모험 일지 (재화 탭 왼쪽 버튼 → 따로 뜨는 창) ──
        SDL_FRect JournalButtonRect(const presentation::StripLayout& layout) const;
        SDL_FRect JournalRect(const presentation::StripLayout& layout) const;   // 일지 창 (큰 책이 열려 있으면 그 왼쪽)
        void ToggleJournal();
        void DrawJournal(const presentation::StripLayout& layout);
        bool m_journalOpen = false;
        bool m_journalHover = false;
        int m_journalUnread = 0;                // 안 읽은 소식 수 (버튼의 빨간 숫자)

        // ── 원정 탭 (일지 버튼 왼쪽, 원정 중일 때만): 진행 막대 + 다음 귀환까지 남은 시간. 누르면 큰 책의 원정 쪽 ──
        SDL_FRect ExpeditionTabRect(const presentation::StripLayout& layout) const;
        bool IsOverExpeditionTab(SDL_FPoint point) const;   // 원정이 없으면 늘 false
        bool m_expeditionHover = false;

        // ── 모험가 누르기: 그대로 떼면 클릭, 끌면 들어 올려 옮기기 (다른 사람 위에 놓으면 대화) ──
        struct Press
        {
            bool active = false;     // 모험가 위에서 눌렀고 아직 안 뗐다
            bool dragging = false;   // 끌기 시작해서 들고 있다
            int index = -1;
            SDL_FPoint start{};      // 누른 곳 (창 좌표)
        };
        Press m_press;
        void UpdatePress(SDL_FPoint mouse, double appTime);   // 매 프레임
        void ClickAdventurer(int index, SDL_FPoint point);   // 주머니 정리 또는 쪽지
        // 내려놓은 사람(who)이 그 대상과 인터랙션 (대화 · 건물/모닥불 혼잣말 · 앉기). 할 수 없으면 false
        // apply = false면 할 수 있는지만 본다 (들고 있는 동안 테두리 표시용, 아무것도 바꾸지 않음)
        bool DropInteraction(int who, const presentation::StripScene::DropTarget& target, double appTime, bool apply);

        presentation::StripLayout m_layout;     // 마지막 프레임의 배치 (클릭 처리가 쓴다)
        bool m_menuHover = false;               // 마우스가 메뉴 버튼 위에 있나

        // ※ 정리 순서는 Shutdown에서 직접 정한다 (멤버 소멸 순서에 기대지 않음)
        platform::StripWindow m_strip;
        platform::TrayIcon m_tray;
        platform::Audio m_audio;   // 못 열면 조용히 (게임은 계속)
        presentation::SoundScape m_soundscape;   // 앰비언트: 화면 가운데 기준 거리 · 좌우 · 밤낮
        presentation::MusicPlayer m_music;       // 배경음악: 시간대별 곡, 곡 사이 쉬기, 겹쳐 바꾸기
        presentation::ImGuiLayer m_imgui;
        presentation::StripScene m_scene;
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
        std::filesystem::path m_savePath;

        bool m_sdlReady = false;      // SDL_Init 성공 (→ SDL_Quit 필요)
        bool m_initialized = false;   // 전부 준비됨 (→ 저장해도 됨)
        bool m_running = false;
        bool m_panelOpen = false;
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
            return m_panelOpen || m_journalOpen || m_settingsOpen || !m_panelState.openNotes.empty() || HasEncounter();
        }
        bool HasEncounter() const { return !m_camp.GetWanderers().empty(); }   // 원정에서 만난 사람 → 알림창
        SDL_FRect EncounterRect(const presentation::StripLayout& layout) const;
        std::vector<presentation::Portrait> MakePortraits() const;      // 모험가 번호 → 얼굴
        std::vector<presentation::Portrait> MakeJobPortraits() const;   // 직업 번호 → 얼굴
        void PassEquipmentIcons();                                        // 장면이 불러온 장비 그림을 패널에 넘긴다 (Init 뒤에)
        std::vector<presentation::Portrait> MakeBuildingArt() const;    // 시설 번호 → 지금 단계 건물 그림 (안 지었으면 1단계)
        void DrawEncounter(const presentation::StripLayout& layout, sim::TimeSec nowSec);
        bool IsOverUi(const presentation::StripLayout& layout, SDL_FPoint mouse) const;

        std::vector<presentation::PlacedNote> m_noteFrames;   // 매 프레임 다시 계산
        bool m_overUi = false;          // 마우스가 큰 책 · 쪽지 위에 있나 (지난 프레임, 전역 마우스 기준)
        std::vector<SDL_FRect> m_popupRects;   // 지난 ImGui 프레임에 열려 있던 팝업 자리 (IsOverUi에 더한다)
        void RememberPopupRects();
    };
}