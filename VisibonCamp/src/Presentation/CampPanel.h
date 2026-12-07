#pragma once
// 펼친 패널의 내용(탭: 원정 · 인벤토리 · 모험 일지). ImGui로 그린다.
// 패널은 게임 상태를 "읽기만" 하고, 하고 싶은 행동은 PanelAction으로 돌려준다 (실행·세이브는 main)

#include <cstddef>
#include <vector>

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
        int buildFacility = -1; //지을 시설 번호 (-1이면 없음)

        int craftEquipment = -1;   //만들 장비
        int equipEquipment = -1;   //adventurerIndex에게 장착할 장비
        int unequipSlot = -1;

        bool upgradeCamp = false;   // 캠프 성장 버튼

        bool continueAfterEnding = false;   // 엔딩: 계속 키우기
        bool becomeLegend = false;          // 엔딩 · 전설 탭: 전설로 남기기 (확인 후)
        int buyPerk = -1;                   // 얻을 전설 특전

        bool closePanel = false;            // 큰 책: [접기] / 쪽지: [닫기]
    };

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
    };

    // ImGui::Begin() ~ ImGui::End() 사이에서 호출
    PanelAction DrawCampPanel(const vc::sim::Camp& camp, CampPanelState& state, vc::sim::TimeSec now,
        DisplaySettings& display, float currentHour);

    // 건물 쪽지 하나 (ImGui::Begin ~ End 사이에서). arrow: -1 건물이 왼쪽 화면 밖, +1 오른쪽 밖, 0 화면 안
    PanelAction DrawFacilityNote(const vc::sim::Camp& camp, CampPanelState& state, int facilityIndex,
        vc::sim::TimeSec now, int arrow);
}