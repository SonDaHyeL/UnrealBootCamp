
#include <random>
#include <algorithm>

#include "Camp.h"
#include "KoreanText.h"

namespace vc::sim
{
    namespace {
        constexpr size_t kMaxJournalLines = 200;   // 메모리에 남길 일지 줄 수
        constexpr size_t kJournalTrimChunk = 50;   // 넘치면 한 번에 50줄씩 지운다 
        constexpr int kMaxExpeditionSlots = 3; //최대 동시 원정 가능 수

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
        AddMissingStarters(); 
        m_built.assign(m_data.facilities.size(), false); //처음엔 아무것도 지어있지 않음.
        m_equipmentStock.assign(m_data.equipment.size(), 0); //창고 텅 빔

        m_expeditions.clear();
        m_journal.clear();
        m_dirty = true;
        m_inventory.Clear();
        m_lastSeenTime = 0;

        m_stage = 0;
    }

    void Camp::AddJournal(std::string line)
    {
        m_journal.push_back(std::move(line));
        // 매번 맨 앞을 지우면 vector가 매번 전체를 당겨야 한다 → 넘치면 한 번에 묶어서 지운다
        if (m_journal.size() > kMaxJournalLines + kJournalTrimChunk)
        {
            m_journal.erase(m_journal.begin(), m_journal.begin() + kJournalTrimChunk);
        }
        m_dirty = true;   // 일지가 바뀌었으니 저장 대상
    }

    // ---- 원정 관리 ----
    void Camp::SortExpeditions()
    {
        std::sort(m_expeditions.begin(), m_expeditions.end(),
            [](const Expedition& a, const Expedition& b) { return a.returnAt < b.returnAt; });
    }
    bool Camp::StartExpedition(int adventurerIndex, int regionIndex, TimeSec now)
    {
        if (static_cast<int>(m_expeditions.size()) >= GetMaxExpeditions()) return false;   // 슬롯이 꽉 참
        if (!IsValidAdventurer(adventurerIndex)) return false;
        if (!IsValidRegion(regionIndex)) return false;

        Adventurer& adventurer = m_adventurers[adventurerIndex];
        if (adventurer.state != AdventurerState::Resting) return false;

        const Region& region = m_data.regions[regionIndex];
        adventurer.state = AdventurerState::OnExpedition;

        // 출발 시점 스냅샷: 원정 중에 시설·장비가 바뀌어도 이 원정의 결과는 그대로
        Expedition expedition{ adventurerIndex, regionIndex, now,
                               now + GetExpeditionDuration(regionIndex), MakeSeed() };
        expedition.rollBonus = GetFacilityBonus(FacilityEffect::RollBonus);
        expedition.goldBonusPercent = GetFacilityBonus(FacilityEffect::GoldBonusPercent);
        expedition.stats = GetEffectiveStats(adventurerIndex);   // ※ push_back "전에" 채워야 목록에 들어간다

        m_expeditions.push_back(expedition);
        SortExpeditions();   // Update에서 매 프레임 하던 정렬을 여기서 한 번만

        AddJournal(FillNames("{이름이} {지역을} 향해 떠났다.",adventurer,region));
        return true;
    }

    std::vector<int> Camp::Update(TimeSec now)
    {
        std::vector<int> returned; //이번에 돌아온 모험가들. 
        if (now < m_lastSeenTime) return returned;   // 시간 조작 방지
        m_lastSeenTime = now;

        while (!m_expeditions.empty() && m_expeditions.front().IsFinished(now))
        {
            const Expedition finished = m_expeditions.front();   // 복사! 아래 erase 뒤엔 front()가 사라진다
            m_expeditions.erase(m_expeditions.begin());
            FinishExpedition(finished);
            returned.push_back(finished.adventurerIndex); //연출용. 
        }
        return returned;
    }
    void Camp::FinishExpedition(const Expedition& expedition)
    {
        Adventurer& adventurer = m_adventurers[expedition.adventurerIndex];
        const Region& region = m_data.regions[expedition.regionIndex];

        // 출발 때 정한 시드 + 스냅샷으로 판정
        const std::vector<EventResult> results = ResolveExpedition(expedition.stats, 
            region, 
            m_data.events, 
            expedition.rollBonus, 
            expedition.seed);
        AddJournal(FillNames("{이름이} {지역}에서 돌아왔다!", adventurer, region));

        int counts[3] = {};
        for (const EventResult& r : results)
        {
            AddJournal("  - " + DescribeEvent(r, adventurer, region, m_data.events));
            ++counts[static_cast<int>(r.outcome)];
        }
        AddJournal("  결과: 성공 " + std::to_string(counts[0]) +
            " / 부분 성공 " + std::to_string(counts[1]) +
            " / 실패 " + std::to_string(counts[2]));

        // 전리품은 이 모험가의 주머니에
        ResourceBag loot = RollLoot(results, region, m_data.events, expedition.seed);
        if (expedition.goldBonusPercent > 0)
        {
            loot[Resource::Gold] += loot[Resource::Gold] * expedition.goldBonusPercent / 100;
        }
        adventurer.pendingLoot = loot;
        AddJournal("  전리품 주머니: " + loot.Describe());

        adventurer.state = AdventurerState::Returned;
    }


    bool Camp::Collect(int adventurerIndex)
    {
        if (!IsValidAdventurer(adventurerIndex)) return false;

        Adventurer& adventurer = m_adventurers[adventurerIndex];
        if (adventurer.state != AdventurerState::Returned) return false;

        // 모험가 주머니를 열어 캠프 인벤토리에 더한다
        m_inventory.Add(adventurer.pendingLoot);
        AddJournal(FillToken("{이름은} 전리품을 정리했다. (", "이름", adventurer.name) +
            adventurer.pendingLoot.Describe(true) + ")");
        AddJournal("  보유: " + m_inventory.Describe());
        adventurer.pendingLoot.Clear();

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

    // ========= 건물 관리 =========
    bool Camp::IsBuilt(int facilityIndex) const
    {
        return IsValidFacility(facilityIndex) && m_built[facilityIndex];
    }
    bool Camp::CanBuild(int facilityIndex) const
    {

        return IsFacilityUnlocked(facilityIndex) && !IsBuilt(facilityIndex) &&
            m_inventory.Covers(m_data.facilities[facilityIndex].cost);
    }
    bool Camp::Build(int facilityIndex)
    {
        if (!CanBuild(facilityIndex)) return false;

        const FacilityDef& def = m_data.facilities[facilityIndex];
        m_inventory.Subtract(def.cost);
        m_built[facilityIndex] = true;

        AddJournal(FillToken("캠프에 {시설을} 지었다!", "시설", def.name));
        AddJournal("  사용: " + def.cost.Describe() + " / 효과: " + def.description);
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

    // 캠프 자체 업그레이드 관리
    bool Camp::IsFacilityUnlocked(int facilityIndex) const
    {
        return IsValidFacility(facilityIndex) && m_data.facilities[facilityIndex].requiredStage <= m_stage;
    }
    bool Camp::CanUpgradeCamp() const
    {
        const int next = m_stage + 1;
        if (next >= static_cast<int>(m_data.campStages.size())) return false;   // 이미 최고 단계
        return m_inventory.Covers(m_data.campStages[next].upgradeCost);
    }
    bool Camp::UpgradeCamp()
    {
        if (!CanUpgradeCamp()) return false;

        const CampStageDef& next = m_data.campStages[m_stage + 1];
        m_inventory.Subtract(next.upgradeCost);
        ++m_stage;

        AddJournal("캠프가 성장했다! 이제 [" + next.name + "] — " + next.description);
        AddJournal("  사용: " + next.upgradeCost.Describe());
        return true;
    }

    // ========= 원정 관리 =========
    TimeSec Camp::GetExpeditionDuration(int regionIndex) const
    {
        const TimeSec base = m_data.regions[regionIndex].durationSec;
        const int reduction = std::min(GetFacilityBonus(FacilityEffect::DurationReductionPercent), 90);   // 최대 90%
        return std::max<TimeSec>(1, base * (100 - reduction) / 100);
    }
    const Expedition* Camp::GetExpeditionFor(int adventurerIndex) const
    {
        for (const Expedition& e : m_expeditions)
        {
            if (e.adventurerIndex == adventurerIndex) return &e;
        }
        return nullptr;
    }

    int Camp::GetMaxExpeditions() const
    {
        return std::clamp(1 + GetFacilityBonus(FacilityEffect::ExpeditionSlots), 1, kMaxExpeditionSlots);
    }

    // ========= 장비 관리 =========
    Stats Camp::GetEffectiveStats(int adventurerIndex) const
    {
        const Adventurer& adventurer = m_adventurers[adventurerIndex];
        Stats total = adventurer.stats;
        for (int index : adventurer.equipment)
        {
            if (IsValidEquipment(index))
            {
                total += m_data.equipment[index].bonus;   // operator+= 덕분에 한 줄
            }
        }
        return total;
    }
    int Camp::GetEquipmentStock(int equipmentIndex) const
    {
        return IsValidEquipment(equipmentIndex) ? m_equipmentStock[equipmentIndex] : 0;
    }
   
    bool Camp::CanCraft(int equipmentIndex) const
    {
        return IsValidEquipment(equipmentIndex) && m_inventory.Covers(m_data.equipment[equipmentIndex].cost);
    }
    bool Camp::Craft(int equipmentIndex)
    {
        if (!CanCraft(equipmentIndex)) return false;

        const EquipmentDef& def = m_data.equipment[equipmentIndex];
        m_inventory.Subtract(def.cost);
        ++m_equipmentStock[equipmentIndex];

        AddJournal(FillToken("캠프에서 {장비를} 만들었다.", "장비", def.name));
        AddJournal("  사용: " + def.cost.Describe());
        return true;
    }

    bool Camp::Equip(int adventurerIndex, int equipmentIndex)
    {
        if (!IsValidAdventurer(adventurerIndex)) return false;
        if (GetEquipmentStock(equipmentIndex) <= 0) return false;

        Adventurer& adventurer = m_adventurers[adventurerIndex];
        if (adventurer.state == AdventurerState::OnExpedition) return false;   // 원정 중엔 못 바꾼다

        const EquipmentDef& def = m_data.equipment[equipmentIndex];
        int& slot = adventurer.equipment[static_cast<int>(def.slot)];   // 참조: slot을 바꾸면 모험가의 칸이 바뀐다
        if (slot >= 0) ++m_equipmentStock[slot];                        // 끼고 있던 것은 창고로
        slot = equipmentIndex;
        --m_equipmentStock[equipmentIndex];

        AddJournal(FillToken(FillToken("{이름이} {장비를} 장착했다.", "이름", adventurer.name),
            "장비", def.name));
        return true;
    }
    bool Camp::Unequip(int adventurerIndex, int slotIndex)
    {
        if (!IsValidAdventurer(adventurerIndex)) return false;
        if (slotIndex < 0 || slotIndex >= kEquipSlotCount) return false;

        Adventurer& adventurer = m_adventurers[adventurerIndex];
        if (adventurer.state == AdventurerState::OnExpedition) return false;

        int& slot = adventurer.equipment[slotIndex];
        if (slot < 0) return false;   // 이미 비어 있음

        AddJournal(FillToken(FillToken("{이름이} {장비를} 벗었다.", "이름", adventurer.name),
            "장비", m_data.equipment[slot].name));
        ++m_equipmentStock[slot];
        slot = -1;
        return true;
    }
}