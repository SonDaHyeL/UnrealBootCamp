#pragma once
// 펼친 패널의 내용(탭: 원정 · 인벤토리 · 모험 일지). ImGui로 그린다.
// 패널은 게임 상태를 "읽기만" 하고, 하고 싶은 행동은 PanelAction으로 돌려준다 (실행·세이브는 main)

#include <cstddef>

#include "Simulation/Camp.h"

namespace vc::presentation
{
    // 이번 프레임에 패널에서 누른 버튼
    struct PanelAction
    {
        bool startExpedition = false;
        int adventurerIndex = 0; //선택할 모험가
        int regionIndex = 0;
        bool collect = false;
        int buildFacility = -1; //지을 시설 번호 (-1이면 없음)

        int craftEquipment = -1;   //만들 장비
        int equipEquipment = -1;   //adventurerIndex에게 장착할 장비
        int unequipSlot = -1;

        bool upgradeCamp = false;   // 캠프 성장 버튼
    };

    // 프레임을 넘어 기억해야 하는 패널 상태
    struct CampPanelState
    {
        int selectedAdventurer = 0; //목록에서 고른 모험가.
        int selectedRegion = 0;          // 라디오 버튼으로 고른 원정지
        std::size_t lastJournalSize = 0; // 일지가 늘었으면 맨 아래로 자동 스크롤
    };

    // ImGui::Begin() ~ ImGui::End() 사이에서 호출
    PanelAction DrawCampPanel(const vc::sim::Camp& camp, CampPanelState& state, vc::sim::TimeSec now);
}