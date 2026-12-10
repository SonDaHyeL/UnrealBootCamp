#pragma once
// 패널 UI (ImGui): 모닥불을 누르면 펼쳐지는 큰 책(책갈피 탭) + 건물을 누르면 뜨는 쪽지.
// 패널은 게임 상태를 "읽기만" 하고, 하고 싶은 행동은 PanelAction으로 돌려준다 (실행 · 세이브는 Game)

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "Simulation/Camp.h"
#include "Presentation/DisplaySettings.h"

namespace vc::presentation
{
    // 책갈피 (순서 = 그리는 순서)
    enum class PanelTab { Expedition, Companions, Build, Records, Legend, Count };   // 설정은 따로 창 (DrawSettingsWindow)

    // 이번 프레임에 패널에서 누른 버튼
    struct PanelAction
    {
        bool startExpedition = false;
        std::vector<int> party;    // 출발할 파티 (첫 번째 = 리더)
        int adventurerIndex = 0;   // 정리 · 장착 · 해제 대상
        int regionIndex = 0;
        bool collect = false;
        int buildFacility = -1;    // 지을 시설 번호 (-1이면 없음)
        int upgradeFacility = -1;  // 업그레이드할 시설 번호 (건물 쪽지)

        int craftEquipment = -1;   // 만들 장비
        int equipEquipment = -1;   // adventurerIndex에게 장착할 장비
        int unequipSlot = -1;

        // 아이템 칸 끌어 놓기 (Camp::MoveItem으로 그대로)
        bool moveItem = false;
        vc::sim::SlotRef moveFrom;
        vc::sim::SlotRef moveTo;
        int moveCount = 0;          // 0 = 전부

        // 전리품 팔기 (팔기 자리에 끌어 놓기)
        bool sellItem = false;
        vc::sim::SlotRef sellFrom;
        int sellCount = 0;          // 0 = 칸 전부

        bool upgradeCamp = false;   // 캠프 성장 버튼
        bool sortStorage = false;   // 창고 [정리]
        int stashBag = -1;          // 이 모험가의 가방 칸 stashBagSlot을 창고로 (가방 칸 오른쪽 클릭)
        int stashBagSlot = -1;
        unsigned stashBagMask = 0;  // 0이 아니면 stashBagSlot 대신 이 칸들 (비트 i = 가방 i번 칸) — Ctrl+클릭 다중 선택

        int hireCandidate = -1;         // 고용할 모집 후보 번호
        bool rerollCandidates = false;  // 금화를 내고 새 후보 찾기
        int acceptWanderer = -1;        // 영입을 시도할 · 받아들일 만난 사람 번호
        int dismissWanderer = -1;       // 지나칠 만난 사람 번호
        int contractMercenary = -1;     // 원정 1회 계약할 용병 (모험가 번호)
        int enlistMercenary = -1;       // 정식 동료로 영입할 용병 (모험가 번호)
        int farewellAdventurer = -1;    // 작별할 모험가 (쪽지에서 확인을 받은 뒤)
        int focusAdventurer = -1;       // 카메라를 이 모험가에게 (큰 책 장비 쪽에서 골랐다)

        bool continueAfterEnding = false;   // 엔딩: 계속 키우기
        bool becomeLegend = false;          // 엔딩 · 전설 탭: 전설로 남기기 (확인 후)
        int buyPerk = -1;                   // 얻을 전설 특전

        bool closePanel = false;            // 큰 책: [접기]
    };

    // 쪽지 하나의 보기 옵션 (닫으면 지워진다)
    struct NoteOptions
    {
        bool pinned = false;          // 고정: 대상을 따라가지 않고 그 자리에 (빈 곳을 끌어 옮길 수 있다)
        SDL_FPoint pinnedPos{};       // 고정된 자리 (창 왼쪽 위, 화면 좌표)
        bool placePinned = false;     // 다음 프레임에 pinnedPos로 창을 옮겨야 하나 (고정한 순간)
        bool folded = false;          // 직접 [접기]를 눌렀다 → 작은 탭
        bool peek = false;            // 대상이 화면 밖인데 탭을 눌러 잠깐 펼쳤다 (대상이 돌아오면 풀린다)
        int page = 0;                 // 쪽지 안의 쪽 (모험가 쪽지: 0 소지품 · 1 관계)
    };

    // 프레임을 넘어 기억하는 패널 상태 (큰 책과 쪽지가 함께 쓴다)
    // ※ 모험가는 목록 번호가 아니라 고유 id로 기억한다 (누가 떠나도 다른 사람을 가리키지 않게).
    //   쓸 때 Camp::FindAdventurer로 지금 번호를 구한다 (떠났으면 -1)
    struct CampPanelState
    {
        vc::sim::AdventurerId selectedAdventurer = vc::sim::kNoAdventurer;   // 없으면 그릴 때 첫 사람으로
        std::vector<vc::sim::AdventurerId> party;    // 파티 칸에 넣은 모험가들 (칸 순서 = 첫 번째가 리더)
        vc::sim::AdventurerId hoverPartyMember = vc::sim::kNoAdventurer;   // 지난 프레임에 마우스가 올라가 있던 파티 칸의 모험가 (목록에 관계 표시)
        int selectedRegion = 0;
        int equipFilter = -1;      // 장비 목록: -1 = 전체, 아니면 EquipSlot 번호
        int craftSelected = 0;     // 제작 탭에서 고른 장비 (오른쪽 상세)
        int storagePage = 0;       // 창고 탭에서 보고 있는 쪽 (0부터)
        vc::sim::AdventurerId bagSelectOwner = vc::sim::kNoAdventurer;   // 가방 다중 선택 (Ctrl+클릭): 누구의 가방인가
        unsigned bagSelectMask = 0;     // 고른 가방 칸 (비트 i = i번 칸)
        double craftSelectedAt = 0.0;   // 고른 시각 (ImGui 시간) → 설명 흐르기를 처음부터
        int storageFilter = -1;    // 창고 고르기: -1 = 전체, 아니면 EquipSlot 번호 (나머지는 흐리게)
        int hoverEquipment = -1;   // 지난 프레임에 마우스가 올라가 있던 장비 카드 (능력치 미리보기)
        std::size_t journalWindowLastSize = 0;    // 일지 창이 마지막으로 본 줄 수 (0으로 두면 열 때 맨 아래로)
        std::uint64_t journalSeenTotal = 0;       // 읽은 것으로 친 일지 줄 수 (Camp::GetJournalTotal 기준) → 뱃지

        double endingStartTime = -1.0;      // 회상이 시작된 ImGui 시각 (-1 = 아직)
        bool confirmLegend = false;         // "정말 전설로 남길까요?" 단계
        bool confirmQuit = false;           // 설정 창: [게임 종료]를 한 번 눌러 확인 줄이 떠 있다

        // 설정 창: 음악 목록
        bool pickMusicFolder = false;            // [폴더 추가]를 눌렀다 → Game이 폴더 고르기 창을 연다
        bool confirmDeleteMusicFolder = false;   // [목록에서 빼기]를 한 번 눌러 확인 줄이 떠 있다
        int musicNameFor = -2;                   // 별명 입력칸에 지금 들어 있는 폴더 번호 (바뀌면 다시 채운다)
        std::array<char, 96> musicNameBuf{};     // 별명 입력칸 (UTF-8)
        std::string musicNote;                   // 음악 목록 아래 안내 (곡 수 · 못 찾음). Game이 채운다

        PanelTab tab = PanelTab::Expedition;

        std::vector<int> openNotes;   // 열린 쪽지 (쪽지 번호 = 시설 번호 또는 AdventurerNoteId, 연 순서)
        int focusNote = -1;           // 다음 프레임에 맨 앞으로 올릴 쪽지
        int autoNote = -1;            // 큰 책에서 모험가를 골라 저절로 (접힌 채) 연 쪽지. 다른 사람을 고르면 접힌 채면 닫는다
        std::map<int, NoteOptions> noteOptions;   // 쪽지 번호 → 고정 · 접기
    };

    // 모험가 얼굴 그림 (원정 쪽 인원 목록 · 파티 칸). texture가 없으면 직업 첫 글자로 대신한다
    struct Portrait
    {
        SDL_Texture* texture = nullptr;
        SDL_FRect src{};                        // 텍스처에서 잘라낼 곳 (픽셀)
        SDL_Color tint{ 255, 255, 255, 255 };   // 곱할 색
    };

    // 패널이 쓰는 그림 묶음 (빌려 쓴다 → 텍스처가 그대로인 동안 유효). 얼굴 · 건물 = 장면, items = ItemIcons
    struct PanelArt
    {
        std::vector<Portrait> faces;      // [모험가 번호] = 얼굴
        std::vector<Portrait> jobFaces;   // [직업 번호] = 얼굴 (모집 후보)
        std::vector<Portrait> buildings;  // [시설 번호] = 지금 단계 건물 그림 (건설 탭)
        std::unordered_map<std::string, Portrait> items;   // 장비 · 전리품 id → 그림. 없으면 등급 색 네모 + 첫 글자
    };

    // 큰 책. ImGui::Begin() ~ ImGui::End() 사이에서 호출
    PanelAction DrawCampPanel(const vc::sim::Camp& camp, const PanelArt& art, CampPanelState& state, vc::sim::TimeSec now);

    // ── 설정 창 (톱니바퀴 버튼). ImGui::Begin() ~ ImGui::End() 사이에서. 바꾸면 바로 적용 · 저장 ──
    // [접기] → Close, [게임 종료] 확인 → Quit (실제 종료 · 저장은 Game이)
    enum class SettingsResult { None, Close, Quit };
    SettingsResult DrawSettingsWindow(DisplaySettings& display, CampPanelState& state, float currentHour);

    // ── 모험 일지 창 (큰 책과 따로). ImGui::Begin() ~ ImGui::End() 사이에서. [접기]를 누르면 true ──
    bool DrawJournalWindow(const vc::sim::Camp& camp, CampPanelState& state);
    // ── 만남 알림창 (원정에서 누군가를 만났을 때만, 일지 버튼 위). ImGui::Begin() ~ End() 사이에서 ──
    // 맨 앞 한 사람을 보여 준다: [영입하기] → acceptWanderer, [지나치기] → dismissWanderer
    PanelAction DrawEncounterWindow(const vc::sim::Camp& camp, vc::sim::TimeSec now);
    constexpr float kEncounterWidth = 300.0f;
    constexpr float kEncounterHeight = 196.0f;

    // seenTotal 뒤로 새로 쓴 소식 수 (들여 쓴 세부 줄은 세지 않는다)
    int CountUnreadJournal(const vc::sim::Camp& camp, std::uint64_t seenTotal);

    // ── 쪽지 (건물 · 모험가 · 유물 진열대) ──
    // 쪽지 번호: 0 이상 = 시설 번호, kAdventurerNoteBase 이상 = 모험가 쪽지 (+ 모험가 id), kRelicShelfNoteId = 유물 진열대,
    // kNoticeBoardNoteId = 표지판 · 게시판 (동료 모집)
    constexpr int kAdventurerNoteBase = 100000;
    static_assert(kAdventurerNoteBase + static_cast<int>(vc::sim::kMaxAdventurerId) < 200000, "모험가 쪽지 번호가 진열대 번호와 겹친다");
    // 모험가 쪽지는 목록 번호가 아니라 id로 → 누가 떠나도 쪽지 번호 · 창 이름 · 옵션이 그 사람을 따라간다
    inline int AdventurerNoteId(vc::sim::AdventurerId id) { return kAdventurerNoteBase + static_cast<int>(id); }
    // 유물 진열대 쪽지 (유물 도감). 모험가 번호 칸보다 뒤
    constexpr int kRelicShelfNoteId = 200000;
    inline bool IsAdventurerNote(int noteId) { return noteId >= kAdventurerNoteBase && noteId < kRelicShelfNoteId; }
    inline bool IsRelicShelfNote(int noteId) { return noteId == kRelicShelfNoteId; }
    // 표지판 · 게시판 쪽지 (동료 모집)
    constexpr int kNoticeBoardNoteId = 300000;
    inline bool IsNoticeBoardNote(int noteId) { return noteId == kNoticeBoardNoteId; }
    // 모험가 쪽지의 모험가 id (목록 번호는 Camp::FindAdventurer로)
    inline vc::sim::AdventurerId NoteAdventurer(int noteId) { return static_cast<vc::sim::AdventurerId>(noteId - kAdventurerNoteBase); }

    struct NoteFrame
    {
        SDL_FRect rect{};       // 쪽지 창 (화면 좌표)
        float anchorX = 0.0f;   // 건물 가운데 x (화면 밖일 수도 있다)
        int arrow = 0;          // -1 대상이 왼쪽 화면 밖, +1 오른쪽 밖, 0 화면 안
        bool folded = false;    // 작은 탭으로 접혀 있나
        bool pinned = false;    // 고정되어 있나
    };
    using PlacedNote = std::pair<int, NoteFrame>;   // (쪽지 번호, 자리)
    using NoteAnchor = std::pair<int, float>;       // (쪽지 번호, 대상의 화면 x)

    // 열린 쪽지들의 이번 프레임 자리. 대상 위 가운데를 따라가고, 고정이면 그 자리,
    // 대상이 화면 밖이면 그쪽 가장자리에 작은 탭으로 접혀 쌓인다 (탭을 눌러 펼친 것은 가장자리에 붙어 펼쳐짐)
    std::vector<PlacedNote> LayoutNotes(CampPanelState& state, const std::vector<NoteAnchor>& anchors,
        float screenWidth, float skyTop);
    void ToggleNote(CampPanelState& state, int noteId);   // 열려 있으면 닫고, 아니면 맨 앞에 연다
    // 캠프를 떠난 사람(용병 · 작별)을 패널 상태에서 지운다: 그 사람의 쪽지 · 파티 칸 · 선택 · 가방 선택.
    // 남은 사람은 id라 그대로다. 매 프레임 불러도 가볍다
    void ForgetDepartedAdventurers(CampPanelState& state, const vc::sim::Camp& camp);

    // 열린 쪽지들을 각자의 창으로 그린다 (ImGui 프레임 안에서). 눌린 버튼들을 돌려준다
    std::vector<PanelAction> DrawFacilityNotes(const vc::sim::Camp& camp, const PanelArt& art, CampPanelState& state,
        const std::vector<PlacedNote>& notes, vc::sim::TimeSec now);
}
