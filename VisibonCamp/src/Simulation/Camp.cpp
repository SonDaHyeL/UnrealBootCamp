
#include <random>
#include <algorithm>

#include "Camp.h"
#include "KoreanText.h"

namespace vc::sim
{
    namespace {
        struct Starter
        {
            const char* name;
            Job job;
        };
        constexpr Starter kStarters[] = {
            { "다인", Job::Ranger },
            { "브람",     Job::Warrior },
            { "세레나",   Job::Mage },
            { "오린",     Job::Cleric },
        };

        //각각의 원정마다 새 시드를 지정함. random_device = OS가 주는 랜덤값.(미리 결정할 필요 없는 지점)
        std::uint64_t MakeSeed() {
            std::random_device rd;
            return (static_cast<std::uint64_t>(rd()) << 32) ^ rd();
        }
        

        std::string FillNames(const std::string& tmpl, const Adventurer& a, const Region& r) {
            return FillToken(FillToken(tmpl, "이름", a.name), "지역", r.name);
        }


    }
    
    //프로토타입 용도의 모험가 / 지역 선언. 초기화!
    void Camp::Init(const GameData& data)
    {
        m_data = data;
        m_adventurers.clear();
        AddMissingStarters();   // [CHANGED] 4직업 모두 채운다!
        m_built.assign(m_data.facilities.size(), false); //처음엔 아무것도 지어있지 않음.

        m_expedition.reset();
        m_journal.clear();
        m_lastResults.clear();
        m_inventory.Clear();
        m_pendingLoot.Clear();
        m_lastSeenTime = 0;
    }


    bool Camp::StartExpedition(int adventurerIndex, int regionIndex, TimeSec now)
    {
        if (m_expedition) return false;   // 이미 원정 중 (동시 원정은 현재 최대 1개)
        if (adventurerIndex < 0 || adventurerIndex >= GetAdventurerCount()) return false;
        if (regionIndex < 0 || regionIndex >= static_cast<int>(m_data.regions.size())) return false;

        Adventurer& adventurer = m_adventurers[adventurerIndex];
        if (adventurer.state != AdventurerState::Resting) return false;

        const Region& region = m_data.regions[regionIndex];
        adventurer.state = AdventurerState::OnExpedition;
        Expedition expedition{ adventurerIndex, regionIndex, now,
                               now + GetExpeditionDuration(regionIndex), MakeSeed() };
        expedition.rollBonus = GetFacilityBonus(FacilityEffect::RollBonus); //스냅샷

        expedition.goldBonusPercent = GetFacilityBonus(FacilityEffect::GoldBonusPercent); // 스냅샷
        m_expedition = expedition;

        m_journal.push_back(FillNames("{이름이} {지역을} 향해 떠났다.",adventurer,region));
        return true;
    }

    void Camp::Update(TimeSec now)
    {
        //시간 조작 방지 : OS의 시간이 마지막으로 본 시각(세이브 시각)보다 이전이라면 진행을 멈춤.
        if (now < m_lastSeenTime) return;
        m_lastSeenTime = now;

        if (!m_expedition || !m_expedition->IsFinished(now)) return;

        Adventurer& adventurer = m_adventurers[m_expedition->adventurerIndex];
        const Region& region = m_data.regions[m_expedition->regionIndex];


        //출발 시 지정한 시드로 결과 판정. (늘 같은 결과가 나온다.)
        m_lastResults = ResolveExpedition(adventurer, region, m_data.events, m_expedition->rollBonus, m_expedition->seed);
        m_journal.push_back(FillNames("{이름이} {지역}에서 돌아왔다!", adventurer, region));

        int counts[3] = {};   // Success, Partial, Fail 순서 (enum 순서와 같음)
        for (const EventResult& r : m_lastResults)
        {
            m_journal.push_back("  - " + DescribeEvent(r, adventurer, region, m_data.events));
            ++counts[static_cast<int>(r.outcome)];
        }
        m_journal.push_back("  결과: 성공 " + std::to_string(counts[0]) +
            " / 부분 성공 " + std::to_string(counts[1]) +
            " / 실패 " + std::to_string(counts[2]));
        

        m_pendingLoot = RollLoot(m_lastResults, region, m_expedition->seed);
        if (m_expedition->goldBonusPercent > 0) {
            m_pendingLoot[Resource::Gold] += m_pendingLoot[Resource::Gold] * m_expedition->goldBonusPercent / 100;
        }
        m_journal.push_back("  전리품 주머니: " + m_pendingLoot.Describe());

        adventurer.state = AdventurerState::Returned;
        m_expedition.reset();   //위에서 m_expedition->를 다 쓰고 나서 비움.
    }

    bool Camp::Collect(int adventurerIndex)
    {
        if (adventurerIndex < 0 || adventurerIndex >= GetAdventurerCount()) return false;

        Adventurer& adventurer = m_adventurers[adventurerIndex];
        if (adventurer.state != AdventurerState::Returned) return false;

        // 주머니를 열어 인벤토리에 더한다
        m_inventory.Add(m_pendingLoot);
        m_journal.push_back(FillToken("{이름은} 전리품을 정리했다. (", "이름", adventurer.name) +
            m_pendingLoot.Describe(true) + ")");
        m_journal.push_back("  보유: " + m_inventory.Describe());
        m_pendingLoot.Clear();

        adventurer.state = AdventurerState::Resting;
        return true;
    }


    void Camp::AddMissingStarters()
    {
        for (const Starter& starter : kStarters)
        {
            // 이 직업의 모험가가 이미 있나? (람다: 그 자리에서 만드는 작은 함수)
            const bool hasJob = std::any_of(m_adventurers.begin(), m_adventurers.end(),
                [&](const Adventurer& a) { return a.job == starter.job; });
            if (hasJob) continue;

            const JobDef* def = m_data.FindJob(starter.job);
            m_adventurers.push_back(Adventurer{ starter.name, starter.job, def ? def->baseStats : Stats{} });
        }
    }

    bool Camp::IsBuilt(int facilityIndex) const
    {
        return facilityIndex >= 0 && facilityIndex < static_cast<int>(m_built.size()) && m_built[facilityIndex];
    }

    bool Camp::CanBuild(int facilityIndex) const
    {
        if (facilityIndex < 0 || facilityIndex >= static_cast<int>(m_data.facilities.size())) return false;
        return !IsBuilt(facilityIndex) && m_inventory.Covers(m_data.facilities[facilityIndex].cost);
    }

    bool Camp::Build(int facilityIndex)
    {
        if (!CanBuild(facilityIndex)) return false;

        const FacilityDef& def = m_data.facilities[facilityIndex];
        m_inventory.Subtract(def.cost);
        m_built[facilityIndex] = true;

        m_journal.push_back(FillToken("캠프에 {시설을} 지었다!", "시설", def.name));
        m_journal.push_back("  사용: " + def.cost.Describe() + " / 효과: " + def.description);
        return true;
    }

    int Camp::GetFacilityBonus(FacilityEffect effect) const
    {
        int total = 0;
        for (int i = 0; i < static_cast<int>(m_data.facilities.size()); ++i)
        {
            if (IsBuilt(i) && m_data.facilities[i].effect == effect)
            {
                total += m_data.facilities[i].value;
            }
        }
        return total;
    }

    TimeSec Camp::GetExpeditionDuration(int regionIndex) const
    {
        const TimeSec base = m_data.regions[regionIndex].durationSec;
        const int reduction = std::min(GetFacilityBonus(FacilityEffect::DurationReductionPercent), 90);   // 최대 90%
        return std::max<TimeSec>(1, base * (100 - reduction) / 100);
    }

}