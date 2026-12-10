// Camp의 개발자 도구 (시연 · 테스트용).
// 기다리지 않고 상태를 바로 바꾼다: 비용 · 조건을 무시하므로 게임 규칙 코드(Camp.cpp)와 파일을 나눠 둔다.
// 부르는 곳은 App/DevTools뿐이다.

#include <algorithm>

#include "Camp.h"
#include "KoreanText.h"

namespace vc::sim
{
    namespace
    {
        TimeSec DevNow(TimeSec lastSeen) { return lastSeen > 0 ? lastSeen : NowSec(); }
    }

    void Camp::DevSkipTime(TimeSec seconds)
    {
        if (seconds <= 0 || m_lastSeenTime == 0) return;
        // 저장된 시각들을 앞당기면 다음 Update가 "그만큼 흘렀다"로 처리한다
        // (원정 귀환 · 피로 회복 · 부상 · 모집 교체 · 용병 · 관계 판정이 모두 평소 길로)
        ShiftTimes(-seconds, false);
    }

    void Camp::DevFinishExpeditions()
    {
        const TimeSec now = DevNow(m_lastSeenTime);
        for (Expedition& e : m_expeditions)
        {
            const TimeSec left = e.returnAt - now;
            if (left <= 0) continue;
            e.departAt -= left;   // 걸린 시간은 그대로, 지금 막 끝난 것으로
            e.returnAt -= left;
        }
        m_dirty = true;
    }

    void Camp::DevSetCampStage(int stage)
    {
        if (m_data.campStages.empty()) return;
        stage = std::clamp(stage, 0, static_cast<int>(m_data.campStages.size()) - 1);
        if (stage == m_stage) return;

        const std::vector<bool> before = UnlockSnapshot();
        const bool up = stage > m_stage;
        m_stage = stage;
        const CampStageDef& def = m_data.campStages[m_stage];
        AddJournal(up ? "캠프가 성장했다! 이제 [" + def.name + "] — " + def.description
                      : "캠프가 [" + def.name + "] 단계로 돌아갔다.");
        AnnounceNewUnlocks(before);
    }

    void Camp::DevUnlockAllRegions()
    {
        // 지역이 열리는 조건: 캠프 단계 >= unlockStage, 그리고 앞 지역(unlockAfter)을 unlockClears번 완주
        // → 단계는 가장 높은 요구치까지만 올리고 (이미 높으면 그대로), 앞 지역 완주 횟수는 모자란 만큼만 채운다
        const std::vector<bool> before = UnlockSnapshot();
        int needStage = m_stage;
        for (const Region& region : m_data.regions)
        {
            needStage = std::max(needStage, region.unlockStage);
            if (region.unlockAfter.empty()) continue;
            const int previous = m_data.FindRegionIndex(region.unlockAfter);
            if (previous >= 0) m_regionClears[previous] = std::max(m_regionClears[previous], region.unlockClears);
        }
        if (!m_data.campStages.empty())
        {
            needStage = std::min(needStage, static_cast<int>(m_data.campStages.size()) - 1);
            if (needStage > m_stage)
            {
                m_stage = needStage;
                const CampStageDef& def = m_data.campStages[m_stage];
                AddJournal("캠프가 성장했다! 이제 [" + def.name + "] — " + def.description);
            }
        }
        AnnounceNewUnlocks(before);
        m_dirty = true;
    }

    void Camp::DevAddResources(const ResourceBag& bag)
    {
        m_inventory.Add(bag);
        m_dirty = true;
    }

    void Camp::DevRestAll()
    {
        for (Adventurer& a : m_adventurers)
        {
            a.fatigue = 0.0;
            if (a.state == AdventurerState::Injured)
            {
                a.state = AdventurerState::Resting;
                a.injuredUntil = 0;
            }
        }
        m_dirty = true;
    }

    void Camp::DevRefreshCandidates()
    {
        RefreshCandidates(DevNow(m_lastSeenTime));
        m_rerollCount = 0;
        m_recruitNews = true;
    }

    void Camp::DevSpawnMercenary()
    {
        const TimeSec now = DevNow(m_lastSeenTime);
        const int before = GetAdventurerCount();
        SpawnMercenary(now);
        if (GetAdventurerCount() > before) m_recruitNews = true;
        ScheduleNextMercenary(now);
    }

    void Camp::DevBuildAllFacilities()
    {
        for (int i = 0; i < static_cast<int>(m_data.facilities.size()); ++i)
        {
            if (IsBuilt(i) || !IsFacilityUnlocked(i)) continue;
            m_built[i] = true;
            AddJournal(FillToken("캠프에 {시설을} 지었다!", "시설", m_data.facilities[i].name));
        }
        FitStorageSize();
        m_dirty = true;
    }

    void Camp::DevMaxFacilities()
    {
        for (int i = 0; i < static_cast<int>(m_data.facilities.size()); ++i)
        {
            if (!IsBuilt(i)) continue;
            m_upgrades[i] = static_cast<int>(m_data.facilities[i].upgrades.size());
        }
        FitStorageSize();   // 창고 확장 단계면 칸이 늘어난다
        m_dirty = true;
    }

    void Camp::DevTriggerEnding()
    {
        if (m_endingPending) return;
        std::vector<int> party;
        for (int i = 0; i < GetAdventurerCount() && party.size() < 3; ++i)
        {
            if (!m_adventurers[i].mercenary) party.push_back(i);
        }
        const std::string names = party.empty() ? std::string("모험가들") : JoinNames(party);
        AddJournal("◆◆◆ " + FillToken("{이름이} 마침내 용을 쓰러뜨렸다! ◆◆◆", "이름", names));
        if (!m_bossDefeated) AddJournal("  캠프에 전설이 시작된다. 이 이야기는 오래도록 전해질 것이다.");
        m_bossDefeated = true;
        m_endingPending = true;
        m_bossSlayers = names;
    }

    void Camp::DevAddEmbers(int amount)
    {
        m_legacy.embers = std::max(0, m_legacy.embers + amount);
        m_dirty = true;
    }

    void Camp::DevResetGame()
    {
        // 새 게임 길(Init) 그대로: 전설 · 특전 · 유물 도감까지 비우고 ResetRun (시작 모험가 · 일지 첫 줄 · dirty)
        // Init은 m_data에 data를 복사하므로, 자기 자신을 넘기지 않게 먼저 사본을 만든다
        const GameData data = m_data;
        Init(data);
    }
}
