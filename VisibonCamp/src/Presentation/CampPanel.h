#pragma once
// 패널 UI (ImGui): 모닥불을 누르면 펼쳐지는 큰 책(책갈피 탭) + 건물을 누르면 뜨는 쪽지.
// 패널은 게임 상태를 "읽기만" 하고, 하고 싶은 행동은 PanelAction으로 돌려준다 (실행 · 세이브는 Game)

#include <cstddef>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "Simulation/Camp.h"
#include "Presentation/DisplaySettings.h"

namespace vc::presentation
{
    // 책갈피 (순서 = 그리는 순서)
    enum class PanelTab { Expedition, Companions, Build, Records, Legend, Display, Count };

    // 이번 프레임에 패널에서 누른 버튼
    struct PanelAction
    {
        bool startExpedition = false;
        std::vector<int> party;    // 출발할 파티 (첫 번째 = 리더)
        int adventurerIndex = 0;   // 정리 · 장착 · 해제 대상
        int regionIndex = 0;
        bool collect = false;
        int buildFacility = -1;    // 지을 시설 번호 (-1이면 없음)

        int craftEquipment = -1;   // 만들 장비
        int equipEquipment = -1;   // adventurerIndex에게 장착할 장비
        int unequipSlot = -1;

        bool upgradeCamp = false;   // 캠프 성장 버튼

        bool continueAfterEnding = false;   // 엔딩: 계속 키우기
        bool becomeLegend = false;          // 엔딩 · 전설 탭: 전설로 남기기 (확인 후)
        int buyPerk = -1;                   // 얻을 전설 특전

        bool closePanel = false;            // 큰 책: [접기]
    };

    // 프레임을 넘어 기억하는 패널 상태 (큰 책과 쪽지가 함께 쓴다)
    struct CampPanelState
    {
        int selectedAdventurer = 0;
        std::vector<int> party;    // 체크한 모험가들 (체크한 순서 = 첫 번째가 리더)
        int selectedRegion = 0;
        std::size_t lastJournalSize = 0;

        double endingStartTime = -1.0;      // 회상이 시작된 ImGui 시각 (-1 = 아직)
        bool confirmLegend = false;         // "정말 전설로 남길까요?" 단계

        PanelTab tab = PanelTab::Expedition;
        int companionsPage = 0;   // 동료: 0 장비 · 1 관계
        int recordsPage = 0;      // 기록: 0 인벤토리 · 1 유물 도감 · 2 모험 일지

        std::vector<int> openNotes;   // 열린 쪽지 (시설 번호, 연 순서)
        int focusNote = -1;           // 다음 프레임에 맨 앞으로 올릴 쪽지
    };

    // 큰 책. ImGui::Begin() ~ ImGui::End() 사이에서 호출
    PanelAction DrawCampPanel(const vc::sim::Camp& camp, CampPanelState& state, vc::sim::TimeSec now,
        DisplaySettings& display, float currentHour);

    // ── 건물 쪽지 ──
    struct NoteFrame
    {
        SDL_FRect rect{};       // 쪽지 창 (화면 좌표)
        float anchorX = 0.0f;   // 건물 가운데 x (화면 밖일 수도 있다)
        int arrow = 0;          // -1 건물이 왼쪽 화면 밖, +1 오른쪽 밖, 0 화면 안
    };
    using PlacedNote = std::pair<int, NoteFrame>;   // (시설 번호, 자리)

    // 건물 위 가운데. 화면 밖으로 나가면 가장자리에 붙는다
    NoteFrame PlaceNote(float buildingScreenX, float screenWidth, float skyTop);
    void ToggleNote(CampPanelState& state, int facilityIndex);   // 열려 있으면 닫고, 아니면 맨 앞에 연다

    // 열린 쪽지들을 각자의 창으로 그린다 (ImGui 프레임 안에서). 눌린 버튼들을 돌려준다
    std::vector<PanelAction> DrawFacilityNotes(const vc::sim::Camp& camp, CampPanelState& state,
        const std::vector<PlacedNote>& notes, vc::sim::TimeSec now);
}
