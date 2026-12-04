
// Camp의 세이브/로드 기능을 정의함. 
// 멤버 함수지만 파일을 분리해 Camp.cpp를 게임 규칙에만 집중하기 위해 분리됨.

// v1 : 세이브 형식이 바뀌면 올리고, 로드에서 변환(마이그레이션)
// v2: 원정지를 번호 대신 id로 저장
// v3: 원정 여러 개 + 모험가별 전리품 주머니

#include <nlohmann/json.hpp>
#include <optional>
#include <algorithm>
#include <array>
#include <limits>

#include "Camp.h"


namespace vc::sim
{
    namespace
    {
        using json = nlohmann::json;
  
        constexpr int kSaveVersion = 4;   // v4: 파티 원정 (members, memberStats)
        constexpr size_t kMaxSavedJournal = 100;     // 일지는 최근 100줄만 저장

        // ResourceBag ↔ [금화, 나무, 광석, 가죽, 마나 조각] 배열
        json BagToJson(const ResourceBag& bag)
        {
            return json(bag.amounts);   // std::array는 json 배열로 자동 변환
        }

        ResourceBag BagFromJson(const json& j)
        {
            ResourceBag bag;
            for (int i = 0; i < kResourceCount && i < static_cast<int>(j.size()); ++i)
            {
                bag.amounts[i] = j.at(i).get<int>();
            }
            return bag;
        }
    }

    json Camp::ToJson() const
    {
        json j;
        json clears = json::object();
        j["version"] = kSaveVersion;
        j["savedAt"] = m_lastSeenTime;
        j["bossDefeated"] = m_bossDefeated;
        j["endingPending"] = m_endingPending;
        j["expeditionCount"] = m_expeditionCount;
        j["bossSlayers"] = m_bossSlayers;

        json relics = json::object();   // { "fog_vial": 2, ... } — 못 찾은 것은 안 적음
        for (int i = 0; i < static_cast<int>(m_legacy.relicCounts.size()); ++i)
        {
            if (m_legacy.relicCounts[i] > 0) relics[m_data.relics[i].id] = m_legacy.relicCounts[i];
        }

        // 전설 (회차가 바뀌어도 남는 것)
        json perks = json::object();   // { "swift_roads": 2, ... } — 0단계는 안 적음
        for (int i = 0; i < static_cast<int>(m_legacy.perkLevels.size()); ++i)
        {
            if (m_legacy.perkLevels[i] > 0) perks[m_data.perks[i].id] = m_legacy.perkLevels[i];
        }
        j["legacy"] = {
            { "embers",  m_legacy.embers },
            { "legends", m_legacy.legends },
            { "perks",   perks },
            { "tales",   m_legacy.tales },
            { "relics",  relics },
        };

        for (int i = 0; i < static_cast<int>(m_regionClears.size()); ++i)
        {
            if (m_regionClears[i] > 0) clears[m_data.regions[i].id] = m_regionClears[i];
        }
        j["regionClears"] = clears;

        // 모험가 (enum은 정수로 저장 → ※ enum 순서를 바꾸면 옛 세이브가 엉뚱하게 읽힌다. 뒤에만 추가할 것)
        json adventurers = json::array();
        for (const Adventurer& a : m_adventurers)
        {
            json aj;
            aj["name"] = a.name;
            aj["job"] = static_cast<int>(a.job);
            aj["state"] = static_cast<int>(a.state);
            aj["stats"] = { a.stats.might, a.stats.cunning, a.stats.intellect, a.stats.vitality };
            aj["pendingLoot"] = BagToJson(a.pendingLoot);   // 모험가별 주머니
            aj["fatigue"] = a.fatigue;
            aj["injuredUntil"] = a.injuredUntil;
            json equipment = json::array();   //부위 순서대로 id ("" = 비어 있음)
            for (int index : a.equipment)
            { equipment.push_back(index >= 0 ? m_data.equipment[index].id : std::string{}); }
            aj["equipment"] = equipment;
            adventurers.push_back(aj);
        }
        j["adventurers"] = adventurers;

        // 진행 중인 원정들 (배열)
        json expeditions = json::array();
        for (const Expedition& e : m_expeditions)
        {
            json ej;
            ej["members"] = e.members;
            ej["regionId"] = m_data.regions[e.regionIndex].id;
            ej["departAt"] = e.departAt;
            ej["returnAt"] = e.returnAt;
            ej["seed"] = e.seed;
            ej["rollBonus"] = e.rollBonus;
            ej["goldBonusPercent"] = e.goldBonusPercent;
            json stats = json::array();
            for (const Stats& s : e.memberStats)
            {
                stats.push_back(json::array({ s.might, s.cunning, s.intellect, s.vitality }));
            }
            ej["memberStats"] = stats;
            expeditions.push_back(ej);
        }
        j["expeditions"] = expeditions;
        j["inventory"] = BagToJson(m_inventory);

        // 일지: 최근 kMaxSavedJournal줄만
        const size_t start = m_journal.size() > kMaxSavedJournal ? m_journal.size() - kMaxSavedJournal : 0;
        j["journal"] = std::vector<std::string>(m_journal.begin() + static_cast<std::ptrdiff_t>(start),
            m_journal.end());

        // 지은 시설은 id 목록으로 저장
        json built = json::array();
        for (int i = 0; i < static_cast<int>(m_built.size()); ++i)
        {
            if (m_built[i]) built.push_back(m_data.facilities[i].id);
        }
        j["facilities"] = built;

        j["campStage"] = m_data.campStages[m_stage].id;

        json stock = json::object();   // { "iron_sword": 1, ... } — 0개는 안 적음
        for (int i = 0; i < static_cast<int>(m_equipmentStock.size()); ++i)
        {
            if (m_equipmentStock[i] > 0) stock[m_data.equipment[i].id] = m_equipmentStock[i];
        }
        j["equipmentStock"] = stock;

        // 친밀도: 0보다 큰 쌍만 [a, b, 값]으로
        json affinity = json::array();
        for (int a = 0; a < GetAdventurerCount(); ++a)
        {
            for (int b = a + 1; b < GetAdventurerCount(); ++b)
            {
                const int value = GetAffinity(a, b);
                if (value > 0) affinity.push_back(json::array({ a, b, value }));
            }
        }
        j["affinity"] = affinity;

        //대화 저장 관리
        json seen = json::object();   // { "stranger_wind": 2, ... } — 본 것만
        for (int i = 0; i < static_cast<int>(m_dialogueSeen.size()); ++i)
        {
            if (m_dialogueSeen[i] > 0) seen[m_data.dialogues[i].id] = m_dialogueSeen[i];
        }
        j["dialoguesSeen"] = seen;

        return j;
    }

    bool Camp::LoadFromJson(const json& j)
    {
        try
        {
            const int version = j.value("version", 0);
            if (version < 1 || version > kSaveVersion) return false;

            // ── 1) 전부 지역 변수로 읽는다 ──
            std::vector<Adventurer> adventurers;
            for (const json& aj : j.at("adventurers"))
            {
                Adventurer a;
                a.name = aj.at("name").get<std::string>();
                const int jobValue = aj.at("job").get<int>();
                a.job = (jobValue >= 0 && jobValue < kJobCount) ? static_cast<Job>(jobValue) : Job::Warrior;

                const int stateValue = aj.at("state").get<int>();
                a.state = (stateValue >= 0 && stateValue <= static_cast<int>(AdventurerState::Injured))
                    ? static_cast<AdventurerState>(stateValue) : AdventurerState::Resting;

                a.fatigue = std::clamp(aj.value("fatigue", 0.0), 0.0, 100.0);
                a.injuredUntil = aj.value("injuredUntil", TimeSec{ 0 });
                const json& s = aj.at("stats");
                a.stats = Stats{ s.at(0).get<int>(), s.at(1).get<int>(), s.at(2).get<int>(), s.at(3).get<int>() };
                if (aj.contains("pendingLoot")) a.pendingLoot = BagFromJson(aj.at("pendingLoot"));   // v3~
                if (aj.contains("equipment"))
                {
                    const json& eq = aj.at("equipment");
                    for (int s = 0; s < kEquipSlotCount && s < static_cast<int>(eq.size()); ++s)
                    {
                        const int index = m_data.FindEquipmentIndex(eq.at(s).get<std::string>());   // ""이면 -1
                        // 데이터에서 사라졌거나 부위가 바뀐 장비는 무시
                        if (index >= 0 && static_cast<int>(m_data.equipment[index].slot) == s)
                        {
                            a.equipment[s] = index;
                        }
                    }
                }
                adventurers.push_back(a);
            }
            if (adventurers.empty()) return false;

            std::vector<int> regionClears(m_data.regions.size(), 0);
            if (j.contains("regionClears"))
            {
                for (const auto& item : j.at("regionClears").items())
                {
                    const int index = m_data.FindRegionIndex(item.key());
                    if (index >= 0) regionClears[index] = item.value().get<int>();
                }
            }

            // 원정 하나를 읽는 람다 (v1·v2의 단일 원정, v3의 배열 원소 모두에 사용)
            auto parseExpedition = [&](const json& ej) -> std::optional<Expedition>
                {
                    Expedition e;
                    if (version >= 4)
                    {
                        e.members = ej.at("members").get<std::vector<int>>();
                    }
                    else
                    {
                        e.members = { ej.at("adventurer").get<int>() };   // v1~3: 혼자 가는 원정 → 1명 파티
                    }

                    if (version >= 2)
                    {
                        e.regionIndex = m_data.FindRegionIndex(ej.at("regionId").get<std::string>());
                    }
                    else
                    {
                        e.regionIndex = ej.at("region").get<int>();
                    }
                    e.departAt = ej.at("departAt").get<TimeSec>();
                    e.returnAt = ej.at("returnAt").get<TimeSec>();
                    e.seed = ej.at("seed").get<std::uint64_t>();
                    e.rollBonus = ej.value("rollBonus", 0);
                    e.goldBonusPercent = ej.value("goldBonusPercent", 0);

                    // 검사: 지역, 파티원 번호, 같은 사람 중복
                    if (e.regionIndex < 0 || e.regionIndex >= static_cast<int>(m_data.regions.size())) return std::nullopt;
                    if (e.members.empty()) return std::nullopt;
                    for (size_t a = 0; a < e.members.size(); ++a)
                    {
                        if (e.members[a] < 0 || e.members[a] >= static_cast<int>(adventurers.size())) return std::nullopt;
                        for (size_t b = 0; b < a; ++b)
                        {
                            if (e.members[a] == e.members[b]) return std::nullopt;
                        }
                    }

                    // 능력치 스냅샷
                    if (version >= 4 && ej.contains("memberStats"))
                    {
                        for (const json& s : ej.at("memberStats"))
                        {
                            e.memberStats.push_back(Stats{ s.at(0).get<int>(), s.at(1).get<int>(),
                                                           s.at(2).get<int>(), s.at(3).get<int>() });
                        }
                    }
                    else if (ej.contains("stats"))   // v3: 한 명분
                    {
                        const json& s = ej.at("stats");
                        e.memberStats.push_back(Stats{ s.at(0).get<int>(), s.at(1).get<int>(),
                                                       s.at(2).get<int>(), s.at(3).get<int>() });
                    }
                    // 없거나 인원과 안 맞으면 모험가의 기본 능력치로
                    if (e.memberStats.size() != e.members.size())
                    {
                        e.memberStats.clear();
                        for (int m : e.members) e.memberStats.push_back(adventurers[m].stats);
                    }
                    return e;
                };


            std::vector<Expedition> expeditions;
            auto addExpedition = [&](const json& ej)
                {
                    const std::optional<Expedition> e = parseExpedition(ej);
                    if (!e) return;
                    // 같은 모험가가 두 원정에 있으면 뒤의 것은 버린다 (손상 대비)
                    for (const Expedition& existing : expeditions)
                    {
                        for (int m : e->members)
                        {
                            if (std::find(existing.members.begin(), existing.members.end(), m) != existing.members.end()) return;
                        }
                    }
                    expeditions.push_back(*e);
                };

            if (version >= 3)
            {
                for (const json& ej : j.value("expeditions", json::array())) addExpedition(ej);
            }
            else if (j.contains("expedition") && !j.at("expedition").is_null())   // v1·v2: 원정 하나
            {
                addExpedition(j.at("expedition"));
            }

            //캠프에 하나 있던 주머니 → 돌아와 있던 모험가에게
            if (version < 3 && j.contains("pendingLoot"))
            {
                const ResourceBag oldLoot = BagFromJson(j.at("pendingLoot"));
                for (Adventurer& a : adventurers)
                {
                    if (a.state == AdventurerState::Returned) { a.pendingLoot = oldLoot; break; }
                }
            }

            const ResourceBag inventory = BagFromJson(j.at("inventory"));
            std::vector<std::string> journal = j.value("journal", std::vector<std::string>{});
            const TimeSec savedAt = j.value("savedAt", TimeSec{ 0 });

            std::vector<bool> built(m_data.facilities.size(), false);
            for (const std::string& id : j.value("facilities", std::vector<std::string>{}))
            {
                const int index = m_data.FindFacilityIndex(id);
                if (index >= 0) built[index] = true;
            }

            int stage = 0;
            if (j.contains("campStage"))
            {
                const int index = m_data.FindCampStageIndex(j.at("campStage").get<std::string>());
                if (index >= 0) stage = index;
            }
            // 보정: 이미 지은 시설이 요구하는 단계보다 낮을 수 없다 (옛 세이브 · 데이터 변경 대비)
            for (int i = 0; i < static_cast<int>(built.size()); ++i)
            {
                if (built[i]) stage = std::max(stage, m_data.facilities[i].requiredStage);
            }

            std::vector<int> stock(m_data.equipment.size(), 0);   // 장비별 창고 보유 수
            if (j.contains("equipmentStock"))
            {
                for (const auto& item : j.at("equipmentStock").items())
                {
                    const int index = m_data.FindEquipmentIndex(item.key());
                    if (index >= 0) stock[index] = item.value().get<int>();
                }
            }

            // 관계성&대화
            std::vector<std::array<int, 3>> affinity;   // [a, b, 값]
            if (j.contains("affinity"))
            {
                for (const json& t : j.at("affinity"))
                {
                    affinity.push_back({ t.at(0).get<int>(), t.at(1).get<int>(), t.at(2).get<int>() });
                }
            }
            // 본 빈도수가 적은 것 부터
            std::vector<int> dialogueSeen(m_data.dialogues.size(), 0);
            if (j.contains("dialoguesSeen"))
            {
                for (const auto& item : j.at("dialoguesSeen").items())
                {
                    for (int i = 0; i < static_cast<int>(m_data.dialogues.size()); ++i)
                    {
                        if (m_data.dialogues[i].id == item.key()) dialogueSeen[i] = item.value().get<int>();
                    }
                }
            }

            const bool bossDefeated = j.value("bossDefeated", false);
            const bool endingPending = bossDefeated && j.value("endingPending", false);
            const int expeditionCount = std::max(0, j.value("expeditionCount", 0));
            std::string bossSlayers = j.value("bossSlayers", std::string{});

            LegacyState legacy;
            legacy.perkLevels.assign(m_data.perks.size(), 0);
            legacy.relicCounts.assign(m_data.relics.size(), 0);
            if (j.contains("legacy"))
            {
                const json& lj = j.at("legacy");
                legacy.embers = std::max(0, lj.value("embers", 0));
                legacy.legends = std::max(0, lj.value("legends", 0));
                legacy.tales = lj.value("tales", std::vector<std::string>{});

                // ※ 지역 변수로 받아 둘 것: value()의 임시 객체에 바로 .items()를 쓰면 반복 중에 사라진다
                const json perks = lj.value("perks", json::object());
                for (const auto& item : perks.items())
                {
                    const int index = m_data.FindPerkIndex(item.key());
                    if (index >= 0)
                    {
                        legacy.perkLevels[index] = std::clamp(item.value().get<int>(), 0, m_data.perks[index].maxLevel);
                    }
                }

                const json relics = lj.value("relics", json::object());   // 지역 변수로 (임시 객체 주의)
                for (const auto& item : relics.items())
                {
                    const int index = m_data.FindRelicIndex(item.key());
                    if (index >= 0) legacy.relicCounts[index] = std::max(0, item.value().get<int>());
                }
            }


            // ── 2) 여기까지 예외 없이 왔을 때만 반영 (전부 아니면 전무) ──
            m_adventurers = std::move(adventurers);
            m_expeditions = std::move(expeditions);
            m_dialogueSeen = std::move(dialogueSeen);
            m_regionClears = std::move(regionClears);
            SortExpeditions();
            m_inventory = inventory;
            m_journal = std::move(journal);
            m_lastSeenTime = savedAt;
            m_built = std::move(built);
            m_equipmentStock = std::move(stock);
            m_stage = stage;

            m_bossDefeated = bossDefeated;
            m_endingPending = endingPending;
            m_expeditionCount = expeditionCount;
            m_bossSlayers = std::move(bossSlayers);
            m_legacy = std::move(legacy);

            // 정합성: 원정 목록에 없는데 "원정 중"인 모험가는 쉬게 한다
            for (int i = 0; i < GetAdventurerCount(); ++i)
            {
                if (m_adventurers[i].state == AdventurerState::OnExpedition && !GetExpeditionFor(i))
                {
                    m_adventurers[i].state = AdventurerState::Resting;
                }
            }
            AddMissingStarters();

            ResizeAffinity();
            for (const auto& [a, b, value] : affinity)   // 구조적 바인딩: std::array도 풀어 쓸 수 있다
            {
                if (value > 0) SetAffinity(a, b, value);   // 번호 검사는 SetAffinity 안에서
            }

            return true;
        }
        catch (const json::exception&)
        {
            return false;
        }
    }
}