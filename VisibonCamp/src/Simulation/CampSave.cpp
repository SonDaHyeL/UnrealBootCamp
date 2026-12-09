
// Camp의 세이브/로드 기능을 정의함.
// 멤버 함수지만 파일을 분리해 Camp.cpp를 게임 규칙에만 집중하기 위해 분리됨.
//
// 세이브 형식이 바뀌면 kSaveVersion을 올리고, 로드에서 옛 형식을 변환(마이그레이션)한다.
// v4 이전(1인 원정 시절)의 세이브는 더 이상 읽지 않는다 → 불러오기 실패 = .broken 보관 후 새 게임

#include <nlohmann/json.hpp>
#include <optional>
#include <algorithm>
#include <array>
#include <functional>   // std::hash (옛 세이브 특성 정하기)
#include <iterator>     // std::size

#include "Camp.h"


namespace vc::sim
{
    namespace
    {
        using json = nlohmann::json;

        constexpr int kSaveVersion = 9;   // v4: 파티 원정 (members, memberStats) / v5: 창고 칸 · 개인 가방 (storage, bag) / v6: 특성 (traits) / v7: 직업을 id로 (job) / v8: 용병 · 따라온 사람 / v9: 음수 친밀도 · 관계 시각 (affinity [a, b, 값, lastAt])

        // 직업: v7부터 id 문자열. v6 이하는 옛 enum 번호 (Warrior, Ranger, Mage, Cleric 순서)였다
        int JobFromJson(const json& j, const GameData& data)
        {
            static constexpr const char* kLegacyJobIds[] = { "warrior", "ranger", "mage", "cleric" };
            std::string id;
            if (j.is_string()) id = j.get<std::string>();
            else if (j.is_number_integer())
            {
                const int legacy = j.get<int>();
                if (legacy >= 0 && legacy < static_cast<int>(std::size(kLegacyJobIds))) id = kLegacyJobIds[legacy];
            }
            const int index = data.FindJobIndex(id);
            return index >= 0 ? index : 0;   // 데이터에서 사라진 직업 → 첫 직업으로 (번호가 어긋나지 않게 사람은 남긴다)
        }
        constexpr int kMinSaveVersion = 4;           // 이보다 옛 세이브는 읽지 않는다
        constexpr size_t kMaxSavedJournal = 100;     // 일지는 최근 100줄만 저장

        // ResourceBag ↔ [금화, 나무, 광석, 가죽, 마석] 배열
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

        // Stats ↔ [힘, 요령, 지능, 활력] 배열
        json StatsToJson(const Stats& s)
        {
            return json::array({ s.might, s.cunning, s.intellect, s.vitality });
        }

        Stats StatsFromJson(const json& j)
        {
            return Stats{ j.at(0).get<int>(), j.at(1).get<int>(), j.at(2).get<int>(), j.at(3).get<int>() };
        }

        // { "id": 개수, ... } → 데이터 순서의 vector. 데이터에 없는 id는 버린다
        template <typename T>
        std::vector<int> CountsFromJson(const json& j, const std::vector<T>& defs)
        {
            std::vector<int> counts(defs.size(), 0);
            for (const auto& item : j.items())
            {
                const int index = FindIndexById(defs, item.key());
                if (index >= 0) counts[index] = std::max(0, item.value().get<int>());
            }
            return counts;
        }

        // 칸 목록 ↔ [ ["iron_sword", 2], null, ... ] (null = 빈 칸). 칸 순서를 그대로 지킨다
        // 장비 · 전리품 모두 id로 (전리품 번호가 바뀌어도 저장은 그대로 읽힌다)
        json SlotsToJson(const ItemStack* stacks, size_t count, const GameData& data)
        {
            json j = json::array();
            for (size_t i = 0; i < count; ++i)
            {
                const ItemStack& s = stacks[i];
                const std::string id = s.IsEmpty() ? std::string{} : data.ItemId(s.item);
                if (id.empty()) j.push_back(nullptr);
                else            j.push_back(json::array({ id, s.count }));
            }
            return j;
        }

        // 데이터에서 사라진 아이템 · 이상한 개수는 빈 칸으로. 저장된 칸이 더 많으면 뒤는 버린다
        void SlotsFromJson(const json& j, ItemStack* stacks, size_t count, const GameData& data)
        {
            for (size_t i = 0; i < count && i < j.size(); ++i)
            {
                const json& sj = j.at(i);
                if (!sj.is_array() || sj.size() < 2) continue;
                const int item = data.FindItem(sj.at(0).get<std::string>());
                const int n = std::clamp(sj.at(1).get<int>(), 0, kMaxStack);
                if (item >= 0 && n > 0) stacks[i] = ItemStack{ item, n };
            }
        }

        // v4 이하: 장비별 개수 { "id": 개수 } → 앞쪽 칸부터 kMaxStack씩 나눠 담는다 (자리가 모자라면 버린다)
        std::vector<ItemStack> StorageFromCounts(const std::vector<int>& counts)
        {
            std::vector<ItemStack> storage(kStorageSlotCount);
            size_t next = 0;
            for (int item = 0; item < static_cast<int>(counts.size()); ++item)
            {
                int left = counts[item];
                while (left > 0 && next < storage.size())
                {
                    const int n = std::min(left, kMaxStack);
                    storage[next++] = ItemStack{ item, n };
                    left -= n;
                }
            }
            return storage;
        }

        // 데이터 순서의 vector → { "id": 개수, ... } (0은 안 적는다)
        template <typename T>
        json CountsToJson(const std::vector<int>& counts, const std::vector<T>& defs)
        {
            json j = json::object();
            for (int i = 0; i < static_cast<int>(counts.size()); ++i)
            {
                if (counts[i] > 0) j[defs[i].id] = counts[i];
            }
            return j;
        }
    }

    json Camp::ToJson() const
    {
        json j;
        j["version"] = kSaveVersion;
        j["savedAt"] = m_lastSeenTime;
        j["bossDefeated"] = m_bossDefeated;
        j["endingPending"] = m_endingPending;
        j["expeditionCount"] = m_expeditionCount;
        j["bossSlayers"] = m_bossSlayers;

        // 전설 (회차가 바뀌어도 남는 것)
        j["legacy"] = {
            { "embers",  m_legacy.embers },
            { "legends", m_legacy.legends },
            { "perks",   CountsToJson(m_legacy.perkLevels, m_data.perks) },     // 0단계는 안 적음
            { "tales",   m_legacy.tales },
            { "relics",  CountsToJson(m_legacy.relicCounts, m_data.relics) },   // 못 찾은 것은 안 적음
        };

        j["regionClears"] = CountsToJson(m_regionClears, m_data.regions);

        // 모험가 (enum은 정수로 저장 → ※ enum 순서를 바꾸면 옛 세이브가 엉뚱하게 읽힌다. 뒤에만 추가할 것)
        json adventurers = json::array();
        for (const Adventurer& a : m_adventurers)
        {
            json aj;
            aj["name"] = a.name;
            aj["job"] = m_data.jobs[a.job].id;
            aj["state"] = static_cast<int>(a.state);
            aj["stats"] = StatsToJson(a.stats);
            aj["pendingLoot"] = BagToJson(a.pendingLoot);   // 모험가별 주머니
            aj["fatigue"] = a.fatigue;
            aj["injuredUntil"] = a.injuredUntil;
            json equipment = json::array();   // 부위 순서대로 id ("" = 비어 있음)
            for (int index : a.equipment)
            {
                equipment.push_back(index >= 0 ? m_data.equipment[index].id : std::string{});
            }
            aj["equipment"] = equipment;
            aj["bag"] = SlotsToJson(a.bag.data(), a.bag.size(), m_data);
            json traits = json::array();   // id로 저장 (데이터 순서가 바뀌어도 안전)
            for (int t : a.traits) traits.push_back(m_data.traits[t].id);
            aj["traits"] = traits;
            if (a.mercenary)   // 용병만 (정식 동료는 키를 안 쓴다)
            {
                aj["mercenary"] = true;
                aj["contracted"] = a.contracted;
                aj["leaveAt"] = a.leaveAt;
            }
            adventurers.push_back(aj);
        }
        j["adventurers"] = adventurers;

        // 진행 중인 원정들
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
            for (const Stats& s : e.memberStats) stats.push_back(StatsToJson(s));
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
        j["facilityUpgrades"] = CountsToJson(m_upgrades, m_data.facilities);   // 업그레이드한 것만 {id: 횟수}

        j["campStage"] = m_data.campStages[m_stage].id;
        j["storage"] = SlotsToJson(m_storage.data(), m_storage.size(), m_data);   // 칸 순서 그대로

        // 친밀도: 0이 아닌 쌍만 [a, b, 값, 마지막으로 바뀐 시각]으로 (음수 = 사이가 나쁨)
        json affinity = json::array();
        const int n = GetAdventurerCount();
        for (int a = 0; a < n; ++a)
        {
            for (int b = a + 1; b < n; ++b)
            {
                const PairRelation& rel = m_affinity[a * n + b];
                if (rel.value != 0) affinity.push_back(json::array({ a, b, rel.value, rel.lastAt }));
            }
        }
        j["affinity"] = affinity;
        j["nextRelationTickAt"] = m_nextRelationTickAt;

        j["dialoguesSeen"] = CountsToJson(m_dialogueSeen, m_data.dialogues);   // 본 것만

        // 모집 후보 (이름 · 직업 · 능력치 · 특성만)
        json candidates = json::array();
        for (const Adventurer& c : m_candidates)
        {
            json traits = json::array();
            for (int t : c.traits) traits.push_back(m_data.traits[t].id);
            candidates.push_back({ { "name", c.name }, { "job", m_data.jobs[c.job].id },
                { "stats", StatsToJson(c.stats) }, { "traits", traits } });
        }
        j["candidates"] = candidates;
        j["candidatesRefreshAt"] = m_candidatesRefreshAt;
        j["rerollCount"] = m_rerollCount;
        j["recruitNews"] = m_recruitNews;

        json wanderers = json::array();
        for (const Wanderer& w : m_wanderers)
        {
            json traits = json::array();
            for (int t : w.person.traits) traits.push_back(m_data.traits[t].id);
            wanderers.push_back({ { "name", w.person.name }, { "job", m_data.jobs[w.person.job].id },
                { "stats", StatsToJson(w.person.stats) }, { "traits", traits },
                { "leaveAt", w.leaveAt }, { "metAt", w.metAt },
                { "asked", w.asked }, { "chancePercent", w.chancePercent }, { "leaderName", w.leaderName },
                { "leaderBonus", w.leaderBonus }, { "seed", w.seed } });
        }
        j["wanderers"] = wanderers;
        j["nextMercenaryAt"] = m_nextMercenaryAt;

        return j;
    }

    bool Camp::LoadFromJson(const json& j)
    {
        try
        {
            const int version = j.value("version", 0);
            if (version < kMinSaveVersion || version > kSaveVersion) return false;

            // ── 1) 전부 지역 변수로 읽는다 ──
            std::vector<Adventurer> adventurers;
            for (const json& aj : j.at("adventurers"))
            {
                Adventurer a;
                a.name = aj.at("name").get<std::string>();
                a.job = JobFromJson(aj.at("job"), m_data);

                const int stateValue = aj.at("state").get<int>();
                a.state = (stateValue >= 0 && stateValue <= static_cast<int>(AdventurerState::Injured))
                    ? static_cast<AdventurerState>(stateValue) : AdventurerState::Resting;

                a.fatigue = std::clamp(aj.value("fatigue", 0.0), 0.0, 100.0);
                a.injuredUntil = aj.value("injuredUntil", TimeSec{ 0 });
                a.stats = StatsFromJson(aj.at("stats"));
                if (aj.contains("pendingLoot")) a.pendingLoot = BagFromJson(aj.at("pendingLoot"));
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
                if (aj.contains("bag")) SlotsFromJson(aj.at("bag"), a.bag.data(), a.bag.size(), m_data);   // v4엔 없음 → 빈 가방
                if (aj.contains("traits"))
                {
                    for (const std::string& id : aj.at("traits").get<std::vector<std::string>>())
                    {
                        const int t = m_data.FindTraitIndex(id);   // 데이터에서 사라진 특성은 버린다
                        const bool duplicate = std::find(a.traits.begin(), a.traits.end(), t) != a.traits.end();
                        if (t >= 0 && !duplicate && static_cast<int>(a.traits.size()) < m_data.maxTraits) a.traits.push_back(t);
                    }
                }
                else   // v5 이하: 특성이 없던 시절의 모험가 → 지금 성격을 정해 준다
                {
                    a.traits = RollTraits(std::hash<std::string>{}(a.name) ^ static_cast<std::uint64_t>(j.value("savedAt", TimeSec{ 0 })));
                }
                a.mercenary = aj.value("mercenary", false);
                a.contracted = a.mercenary && aj.value("contracted", false);
                a.leaveAt = a.mercenary ? aj.value("leaveAt", TimeSec{ 0 }) : 0;
                adventurers.push_back(a);
            }
            if (adventurers.empty()) return false;

            std::vector<int> regionClears = CountsFromJson(j.value("regionClears", json::object()), m_data.regions);

            // 원정 하나 읽기. 지역 · 파티원 번호 · 같은 사람 중복이 이상하면 버린다
            auto parseExpedition = [&](const json& ej) -> std::optional<Expedition>
                {
                    Expedition e;
                    e.members = ej.at("members").get<std::vector<int>>();
                    e.regionIndex = m_data.FindRegionIndex(ej.at("regionId").get<std::string>());
                    e.departAt = ej.at("departAt").get<TimeSec>();
                    e.returnAt = ej.at("returnAt").get<TimeSec>();
                    e.seed = ej.at("seed").get<std::uint64_t>();
                    e.rollBonus = ej.value("rollBonus", 0);
                    e.goldBonusPercent = ej.value("goldBonusPercent", 0);

                    if (e.regionIndex < 0 || e.members.empty()) return std::nullopt;
                    for (size_t a = 0; a < e.members.size(); ++a)
                    {
                        if (e.members[a] < 0 || e.members[a] >= static_cast<int>(adventurers.size())) return std::nullopt;
                        for (size_t b = 0; b < a; ++b)
                        {
                            if (e.members[a] == e.members[b]) return std::nullopt;
                        }
                    }

                    // 능력치 스냅샷. 없거나 인원과 안 맞으면 모험가의 기본 능력치로
                    for (const json& s : ej.value("memberStats", json::array())) e.memberStats.push_back(StatsFromJson(s));
                    if (e.memberStats.size() != e.members.size())
                    {
                        e.memberStats.clear();
                        for (int m : e.members) e.memberStats.push_back(adventurers[m].stats);
                    }
                    return e;
                };

            std::vector<Expedition> expeditions;
            for (const json& ej : j.value("expeditions", json::array()))
            {
                const std::optional<Expedition> e = parseExpedition(ej);
                if (!e) continue;
                // 같은 모험가가 두 원정에 있으면 뒤의 것은 버린다 (손상 대비)
                const bool overlaps = std::any_of(expeditions.begin(), expeditions.end(), [&](const Expedition& existing)
                    {
                        return std::any_of(e->members.begin(), e->members.end(), [&](int m)
                            { return std::find(existing.members.begin(), existing.members.end(), m) != existing.members.end(); });
                    });
                if (!overlaps) expeditions.push_back(*e);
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
            // 업그레이드 횟수 (예전 세이브엔 없음 → 모두 0). 안 지은 시설 · 데이터보다 많은 횟수는 바로잡는다
            std::vector<int> upgrades = CountsFromJson(j.value("facilityUpgrades", json::object()), m_data.facilities);
            for (int i = 0; i < static_cast<int>(upgrades.size()); ++i)
            {
                const int maxUpgrades = static_cast<int>(m_data.facilities[i].upgrades.size());
                upgrades[i] = built[i] ? std::clamp(upgrades[i], 0, maxUpgrades) : 0;
            }

            int stage = std::max(0, m_data.FindCampStageIndex(j.value("campStage", std::string{})));
            // 보정: 이미 지은 시설이 요구하는 단계보다 낮을 수 없다 (데이터 변경 대비)
            for (int i = 0; i < static_cast<int>(built.size()); ++i)
            {
                if (built[i]) stage = std::max(stage, m_data.facilities[i].requiredStage);
            }

            // 창고: v5는 칸 그대로, v4는 장비별 개수를 칸에 나눠 담는다
            // 칸 수 = 저장된 칸 수 (창고 확장으로 늘었을 수 있다), 최소 기본 한 쪽. 아래에서 시설 단계에 맞춰 다시 늘린다
            std::vector<ItemStack> storage(kStorageSlotCount);
            if (j.contains("storage"))
            {
                const json& sj = j.at("storage");
                if (sj.is_array() && sj.size() > storage.size())
                    storage.resize(std::min<size_t>(sj.size(), kStorageSlotCount * 10));
                SlotsFromJson(sj, storage.data(), storage.size(), m_data);
            }
            else
            {
                storage = StorageFromCounts(CountsFromJson(j.value("equipmentStock", json::object()), m_data.equipment));
            }

            struct SavedPair { int a; int b; PairRelation relation; };
            std::vector<SavedPair> affinity;   // [a, b, 값, lastAt] (v8 이하엔 lastAt이 없다 → 저장 시각)
            const TimeSec affinitySavedAt = j.value("savedAt", TimeSec{ 0 });
            const RelationRules& relationRules = m_data.relationRules;
            for (const json& t : j.value("affinity", json::array()))
            {
                const int value = std::clamp(t.at(2).get<int>(), relationRules.minAffinity, relationRules.maxAffinity);
                const TimeSec lastAt = t.size() > 3 ? t.at(3).get<TimeSec>() : affinitySavedAt;
                affinity.push_back({ t.at(0).get<int>(), t.at(1).get<int>(), PairRelation{ value, lastAt } });
            }
            const TimeSec nextRelationTickAt = j.value("nextRelationTickAt", TimeSec{ 0 });
            std::vector<int> dialogueSeen = CountsFromJson(j.value("dialoguesSeen", json::object()), m_data.dialogues);

            // 모집 후보 (v6 이전엔 없음 → refreshAt 0 → 다음 Update에서 새로 뽑는다)
            // 아직 캠프 사람이 아닌 사람 (후보 · 따라온 사람): 이름 · 직업 · 능력치 · 특성만
            auto parsePerson = [&](const json& pj)
                {
                    Adventurer p;
                    p.name = pj.at("name").get<std::string>();
                    p.job = JobFromJson(pj.at("job"), m_data);
                    p.stats = StatsFromJson(pj.at("stats"));
                    for (const std::string& id : pj.value("traits", std::vector<std::string>{}))
                    {
                        const int t = m_data.FindTraitIndex(id);
                        if (t >= 0 && std::find(p.traits.begin(), p.traits.end(), t) == p.traits.end() &&
                            static_cast<int>(p.traits.size()) < m_data.maxTraits) p.traits.push_back(t);
                    }
                    return p;
                };
            std::vector<Adventurer> candidates;
            for (const json& cj : j.value("candidates", json::array())) candidates.push_back(parsePerson(cj));
            const TimeSec candidatesRefreshAt = candidates.empty() ? 0 : j.value("candidatesRefreshAt", TimeSec{ 0 });
            const int rerollCount = std::clamp(j.value("rerollCount", 0), 0, 50);
            const bool recruitNews = j.value("recruitNews", false);

            std::vector<Wanderer> wanderers;   // v8 이전엔 없음
            for (const json& wj : j.value("wanderers", json::array()))
            {
                Wanderer w{ parsePerson(wj), wj.value("leaveAt", TimeSec{ 0 }), wj.value("metAt", std::string{}) };
                w.asked = wj.value("asked", true);   // 예전 저장 = 따라온 사람 → 받아들이기만 하면 된다
                w.chancePercent = w.asked ? 100 : std::clamp(wj.value("chancePercent", 50), 0, 100);
                w.leaderName = wj.value("leaderName", std::string{});
                w.leaderBonus = wj.value("leaderBonus", 0);
                w.seed = wj.value("seed", std::uint64_t{ 0 });
                wanderers.push_back(std::move(w));
            }
            const TimeSec nextMercenaryAt = j.value("nextMercenaryAt", TimeSec{ 0 });

            const bool bossDefeated = j.value("bossDefeated", false);
            const bool endingPending = bossDefeated && j.value("endingPending", false);
            const int expeditionCount = std::max(0, j.value("expeditionCount", 0));
            std::string bossSlayers = j.value("bossSlayers", std::string{});

            LegacyState legacy;
            const json lj = j.value("legacy", json::object());
            legacy.embers = std::max(0, lj.value("embers", 0));
            legacy.legends = std::max(0, lj.value("legends", 0));
            legacy.tales = lj.value("tales", std::vector<std::string>{});
            legacy.perkLevels = CountsFromJson(lj.value("perks", json::object()), m_data.perks);
            for (int i = 0; i < static_cast<int>(legacy.perkLevels.size()); ++i)
            {
                legacy.perkLevels[i] = std::min(legacy.perkLevels[i], m_data.perks[i].maxLevel);
            }
            legacy.relicCounts = CountsFromJson(lj.value("relics", json::object()), m_data.relics);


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
            m_upgrades = std::move(upgrades);
            m_storage = std::move(storage);
            FitStorageSize();   // 창고 시설 단계만큼 칸을 늘린다 (줄이지는 않는다)
            m_stage = stage;
            m_candidates = std::move(candidates);
            m_candidatesRefreshAt = candidatesRefreshAt;
            m_rerollCount = rerollCount;
            m_recruitNews = recruitNews;
            m_wanderers = std::move(wanderers);
            m_nextMercenaryAt = nextMercenaryAt;
            m_departures.clear();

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
            if (GetMemberCount() == 0) AddStarter();   // 손상 대비: 정식 동료가 하나도 없으면 한 명 (옛 세이브는 그대로 둔다)

            ResizeAffinity();
            for (const SavedPair& p : affinity)
            {
                if (p.relation.value != 0) SetRelation(p.a, p.b, p.relation);   // 번호 검사는 SetRelation 안에서
            }
            m_nextRelationTickAt = nextRelationTickAt;

            return true;
        }
        catch (const json::exception&)
        {
            return false;
        }
    }
}
