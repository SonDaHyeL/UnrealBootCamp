#include "Camp.h"

namespace vc::sim
{
    //프로토타입 용도의 모험가 / 지역 선언. 초기화!
    void Camp::InitForPrototype(TimeSec regionDurationSec)
    {
        m_adventurers = { 
            Adventurer{ "리나", Job::Ranger, Stats{ 2, 4, 1, 3 } },
        };
        m_regions = {
            Region{ "안개 숲", regionDurationSec },
        };
        m_expedition.reset();
        m_journal.clear();
    }

    bool Camp::StartExpedition(int adventurerIndex, int regionIndex, TimeSec now)
    {
        if (m_expedition) return false;   // 이미 원정 중 (동시 원정 1개)
        if (adventurerIndex < 0 || adventurerIndex >= GetAdventurerCount()) return false;
        if (regionIndex < 0 || regionIndex >= static_cast<int>(m_regions.size())) return false;

        Adventurer& adventurer = m_adventurers[adventurerIndex];
        if (adventurer.state != AdventurerState::Resting) return false;

        const Region& region = m_regions[regionIndex];
        adventurer.state = AdventurerState::OnExpedition;
        m_expedition = Expedition{ adventurerIndex, regionIndex, now, now + region.durationSec };

        m_journal.push_back(adventurer.name + "이(가) " + region.name + "(으)로 떠났다.");
        return true;
    }

    void Camp::Update(TimeSec now)
    {
        if (!m_expedition || !m_expedition->IsFinished(now)) return;

        Adventurer& adventurer = m_adventurers[m_expedition->adventurerIndex];
        const Region& region = m_regions[m_expedition->regionIndex];

        adventurer.state = AdventurerState::Returned;
        m_journal.push_back(adventurer.name + "이(가) " + region.name + "에서 돌아왔다!");
        m_expedition.reset();
    }

    bool Camp::Collect(int adventurerIndex)
    {
        if (adventurerIndex < 0 || adventurerIndex >= GetAdventurerCount()) return false;

        Adventurer& adventurer = m_adventurers[adventurerIndex];
        if (adventurer.state != AdventurerState::Returned) return false;

        adventurer.state = AdventurerState::Resting;
        m_journal.push_back(adventurer.name + "의 전리품을 정리했다.");   //로그만 출력됨. 이후에 실제 아이템 획득 기능으로. 
        return true;
    }
}