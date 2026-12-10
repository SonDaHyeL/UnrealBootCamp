
#include <stdexcept>
#include <utility>
#include <algorithm>

#include <nlohmann/json.hpp>

#include "Core/SaveFile.h"   // ReadJson 재사용
#include "DataLoader.h"

namespace vc::data
{
    namespace
    {
        using json = nlohmann::json;
        using namespace vc::sim;

        // ── 문자열 → enum 변환표 ──
        const std::pair<const char*, StatType> kStatTable[] = {
            { "might",     StatType::Might },{ "cunning",  StatType::Cunning },
            { "intellect", StatType::Intellect },{ "vitality", StatType::Vitality },
        };
        const std::pair<const char*, Resource> kResourceTable[] = {
            { "gold", Resource::Gold },{ "wood", Resource::Wood },{ "ore", Resource::Ore },
            { "leather", Resource::Leather },{ "mana_shard", Resource::ManaShard },
        };

        const std::pair<const char*, FacilityEffect> kEffectTable[] = {
            { "roll_bonus",                 FacilityEffect::RollBonus },
            { "duration_reduction_percent", FacilityEffect::DurationReductionPercent },
            { "gold_bonus_percent",         FacilityEffect::GoldBonusPercent },
            { "expedition_slots",           FacilityEffect::ExpeditionSlots },
            { "adventurer_slots",           FacilityEffect::AdventurerSlots },
        };

        // 어떤 표든 받는 템플릿: T = enum 타입, N = 표의 칸 수 (컴파일러가 알아서 채움)
        template <typename T, size_t N>
        T LookUp(const std::pair<const char*, T>(&table)[N], const std::string& key, const char* what)
        {
            for (const auto& [name, value] : table)   // 구조적 바인딩 (C++17)
            {
                if (key == name) return value;
            }
            throw std::runtime_error(std::string("알 수 없는 ") + what + ": " + key);
        }

        const std::pair<const char*, EquipSlot> kSlotTable[] = {
            { "weapon", EquipSlot::Weapon },{ "armor", EquipSlot::Armor },{ "accessory", EquipSlot::Accessory },
        };

        // { "gold": 60, "wood": 10 } → ResourceBag (시설 비용, 장비 비용, 보너스 전리품에 공통 사용)
        ResourceBag ParseBag(const json& j)
        {
            ResourceBag bag;
            for (const auto& item : j.items())
            {
                bag[LookUp(kResourceTable, item.key(), "자원")] = item.value().get<int>();
            }
            return bag;
        }

        json ReadOrThrow(const std::filesystem::path& path)
        {
            auto j = vc::core::ReadJson(path);
            if (!j) throw std::runtime_error("파일이 없거나 JSON 문법 오류: " + path.filename().string());
            return *j;
        }

        // 목록 끝에 추가. id가 겹치면 불러오기 실패 (세이브는 id로 저장하므로, 겹치면 엉뚱한 것으로 읽힌다)
        template <typename T>
        void AddUnique(std::vector<T>& list, T def, const char* what)
        {
            if (FindIndexById(list, def.id) >= 0) throw std::runtime_error(std::string(what) + " id가 겹침: " + def.id);
            list.push_back(std::move(def));
        }

        // 관계 단계: "friend" 같은 id, 또는 예전처럼 숫자 (낯선 사이 = 0 기준으로 센다) → relationLevels 번호
        int ParseRelationLevel(const GameData& data, const json& v, const std::string& what)
        {
            const int index = v.is_string() ? data.FindRelationLevelIndex(v.get<std::string>())
                                            : data.neutralRelationLevel + v.get<int>();
            if (index < 0 || index >= static_cast<int>(data.relationLevels.size()))
            {
                throw std::runtime_error(what + "의 관계 단계를 찾을 수 없음: " + v.dump());
            }
            return index;
        }
    }

    bool LoadGameData(const std::filesystem::path& dataDir, GameData& out, presentation::ArtDefs& outArt, std::string& error)
    {
        using presentation::SpritePose;
        GameData data;   // 다 읽을 때까지는 지역 변수에
        presentation::ArtDefs art;
        try
        {
            // ── 직업 ──
            const json jobs = ReadOrThrow(dataDir / "jobs.json");
            for (const json& jj : jobs.at("jobs"))
            {
                JobDef def;
                def.id = jj.at("id").get<std::string>();
                if (data.FindJobIndex(def.id) >= 0) throw std::runtime_error("직업 id가 겹침: " + def.id);
                def.name = jj.at("name").get<std::string>();
                def.description = jj.value("description", std::string{});
                def.starterName = jj.value("starter", std::string{});
                def.recruitable = jj.value("recruitable", true);
                presentation::JobArt jobArt;
                if (jj.contains("tint"))   // [r, g, b]
                {
                    const json& t = jj.at("tint");
                    for (int c = 0; c < 3; ++c) jobArt.tint[c] = static_cast<std::uint8_t>(std::clamp(t.at(c).get<int>(), 0, 255));
                }
                {
                    const json& s = jj.at("sprites");   // 자세별 그림 (없는 자세는 걷기 그림으로)
                    jobArt.sprites[static_cast<int>(SpritePose::Walk)] = s.value("walk", std::string{});
                    jobArt.sprites[static_cast<int>(SpritePose::Rest)] = s.value("rest", std::string{});
                    jobArt.sprites[static_cast<int>(SpritePose::Idle)] = s.value("idle", std::string{});
                }
                const json& s = jj.at("stats");
                def.baseStats = Stats{ s.at("might").get<int>(), s.at("cunning").get<int>(),
                                       s.at("intellect").get<int>(), s.at("vitality").get<int>() };
                data.jobs.push_back(def);
                art.jobs.push_back(jobArt);
            }
            if (data.jobs.empty()) throw std::runtime_error("직업이 하나도 없음");
            if (data.GetStarterCount() == 0) throw std::runtime_error("시작 모험가(starter)가 있는 직업이 하나도 없음");

            // ── 지역 ──
            const json regions = ReadOrThrow(dataDir / "regions.json");
            for (const json& rj : regions.at("regions"))
            {
                Region r;
                r.id = rj.at("id").get<std::string>();
                r.name = rj.at("name").get<std::string>();
                r.durationSec = rj.at("durationSec").get<TimeSec>();
                r.difficulty = rj.at("difficulty").get<int>();
                r.minEvents = rj.at("minEvents").get<int>();
                r.maxEvents = rj.at("maxEvents").get<int>();
                r.specialty = LookUp(kResourceTable, rj.at("specialty").get<std::string>(), "자원");
                r.baseGold = rj.value("baseGold", 0);
                r.fatigue = rj.value("fatigue", 10);

                if (rj.contains("unlock"))
                {
                    const json& u = rj.at("unlock");
                    r.unlockAfter = u.value("afterRegion", std::string{});
                    r.unlockClears = u.value("clears", 1);
                    r.unlockStage = u.value("campStage", 0);
                }

                if (r.minEvents < 1 || r.maxEvents < r.minEvents)
                {
                    throw std::runtime_error("이벤트 수 범위가 이상함: " + r.id);
                }

                r.isBoss = rj.value("boss", false);
                r.minPartySize = rj.value("minPartySize", 1);
                r.fixedEvents = rj.value("fixedEvents", std::vector<std::string>{});
                AddUnique(data.regions, r, "지역");
            }

            // ── 이벤트 ──
            const json events = ReadOrThrow(dataDir / "events.json");
            for (const json& ej : events.at("events"))
            {
                EventDef def;
                def.id = ej.at("id").get<std::string>();
                def.stat = LookUp(kStatTable, ej.at("stat").get<std::string>(), "능력치");
                def.difficultyBonus = ej.value("difficultyBonus", 0);
                def.regions = ej.value("regions", std::vector<std::string>{});
                const json& text = ej.at("text");
                def.successText = text.at("success").get<std::string>();
                def.partialText = text.at("partial").get<std::string>();
                def.failText = text.at("fail").get<std::string>();

                if (ej.contains("bonusLoot")) def.bonusLoot = ParseBag(ej.at("bonusLoot"));

                // 오타 방지: 이벤트가 가리키는 지역 id가 실제로 있는지 확인
                for (const std::string& regionId : def.regions)
                {
                    if (data.FindRegionIndex(regionId) < 0)
                    {
                        throw std::runtime_error("이벤트 " + def.id + "의 지역 id가 없음: " + regionId);
                    }
                }
                def.partyCheck = ej.value("partyCheck", false);
                AddUnique(data.events, def, "이벤트");
            }

            // 지역이 지정된 이벤트만 센다 (모든 지역 공통 이벤트는 특징이 아니므로)
            for (const EventDef& e : data.events)
            {
                for (const std::string& regionId : e.regions)
                {
                    const int index = data.FindRegionIndex(regionId);
                    if (index >= 0) data.regions[index].focusStats[static_cast<int>(e.stat)] = true;
                }
            }

            // ── 유물 (사건 다음: 어떤 사건에서 나오는지 연결) ──
            const json relics = ReadOrThrow(dataDir / "relics.json");
            for (const json& lj : relics.at("relics"))
            {
                RelicDef def;
                def.id = lj.at("id").get<std::string>();
                def.name = lj.at("name").get<std::string>();
                def.description = lj.value("description", std::string{});
                def.eventId = lj.at("event").get<std::string>();
                def.chancePercent = lj.at("chance").get<int>();

                def.eventIndex = data.FindEventIndex(def.eventId);
                if (def.eventIndex < 0) throw std::runtime_error("유물 " + def.id + "의 event가 없음: " + def.eventId);
                if (def.chancePercent < 1 || def.chancePercent > 100)
                {
                    throw std::runtime_error("유물 " + def.id + "의 chance는 1~100");
                }
                AddUnique(data.relics, def, "유물");   // 다 채운 뒤에
            }

            // ── 캠프 단계 (시설보다 먼저: 시설의 requiredStage를 검사하려고) ──
            const json stages = ReadOrThrow(dataDir / "camp_stages.json");
            for (const json& sj : stages.at("stages"))
            {
                CampStageDef def;
                def.id = sj.at("id").get<std::string>();
                def.name = sj.at("name").get<std::string>();
                def.description = sj.value("description", std::string{});
                def.upgradeCost = ParseBag(sj.value("upgradeCost", json::object()));
                def.maxAdventurers = sj.value("maxAdventurers", 4);
                if (def.maxAdventurers < 1) throw std::runtime_error("캠프 단계 " + def.id + "의 maxAdventurers는 1 이상");
                AddUnique(data.campStages, def, "캠프 단계");
            }
            if (data.campStages.empty()) throw std::runtime_error("캠프 단계가 하나도 없음");

            // ── 시설 ──
            const json facilities = ReadOrThrow(dataDir / "facilities.json");
            for (const json& fj : facilities.at("facilities"))
            {
                FacilityDef def;
                def.id = fj.at("id").get<std::string>();
                def.name = fj.at("name").get<std::string>();
                def.description = fj.value("description", std::string{});

                def.cost = ParseBag(fj.at("cost"));
                const json& effect = fj.at("effect");
                
                def.effect = LookUp(kEffectTable, effect.at("type").get<std::string>(), "시설 효과");
                def.value = effect.at("value").get<int>();

                def.requiredStage = fj.value("requiredStage", 0);
                presentation::FacilityArt facilityArt;
                facilityArt.interactive = fj.value("interactive", false);   // 띠에서 클릭 가능한 건물인가
                facilityArt.artWidth = fj.value("artWidth", 32);              // 그림 폭 (도트)
                if (facilityArt.artWidth < 8 || facilityArt.artWidth > 64)
                {
                    throw std::runtime_error("시설 " + def.id + "의 artWidth는 8~64");
                }
                // 세울 쪽 (없으면 왼쪽)
                const std::string side = fj.value("side", std::string("left"));
                if (side != "left" && side != "right")
                {
                    throw std::runtime_error("시설 " + def.id + "의 side는 left 또는 right");
                }
                facilityArt.rightSide = (side == "right");
                facilityArt.flip = fj.value("flip", false);
                def.storagePages = std::clamp(fj.value("storagePages", 0), 0, 9);   // 창고 확장 (쪽 수)
                if (def.requiredStage < 0 || def.requiredStage >= static_cast<int>(data.campStages.size()))
                {
                    throw std::runtime_error("시설 " + def.id + "의 requiredStage가 범위 밖");
                }

                // 업그레이드 단계 (2단계부터 차례로). 캠프 단계 조건은 앞 단계보다 낮을 수 없다
                int prevStage = def.requiredStage;
                for (const json& uj : fj.value("upgrades", json::array()))
                {
                    FacilityLevelDef level;
                    level.cost = ParseBag(uj.at("cost"));
                    level.value = uj.at("value").get<int>();
                    level.requiredStage = std::max(prevStage, uj.value("requiredStage", prevStage));
                    level.description = uj.value("description", std::string{});
                    // 창고 확장: 이 단계의 전체 쪽 수 (없으면 앞 단계 그대로)
                    const int prevPages = def.upgrades.empty() ? def.storagePages : def.upgrades.back().storagePages;
                    level.storagePages = std::clamp(uj.value("storagePages", prevPages), 0, 9);
                    if (level.requiredStage >= static_cast<int>(data.campStages.size()))
                    {
                        throw std::runtime_error("시설 " + def.id + "의 업그레이드 requiredStage가 범위 밖");
                    }
                    prevStage = level.requiredStage;
                    def.upgrades.push_back(level);
                }

                AddUnique(data.facilities, def, "시설");   // 다 채운 "뒤에" 마지막으로 (지난번 스프라이트 버그 방지!)
                art.facilities.push_back(facilityArt);
            }


            // ── 전리품 아이템 (장비 재료로 쓰이니 장비보다 먼저) ──
            const json loot = ReadOrThrow(dataDir / "loot_items.json");
            for (const json& lj : loot.at("items"))
            {
                LootItemDef def;
                def.id = lj.at("id").get<std::string>();
                def.name = lj.at("name").get<std::string>();
                def.description = lj.value("description", std::string{});
                art.lootIcons.push_back(lj.value("icon", def.id));   // 그림 파일 이름 (없으면 id)
                def.rarity = std::clamp(lj.value("rarity", 1), 1, 3);
                def.price = std::max(0, lj.value("price", 1));
                AddUnique(data.lootItems, def, "전리품");
            }
            if (const json rules = loot.value("rules", json::object()); !rules.empty())
            {
                data.lootRules.findChancePercent = std::clamp(rules.value("findChancePercent", 45), 0, 100);
                data.lootRules.maxPerExpedition = std::max(0, rules.value("maxPerExpedition", 4));
            }
            data.regionDrops.assign(data.regions.size(), {});
            // ※ value()가 돌려준 임시 json에 바로 items()를 걸면 반복 도중 임시값이 사라진다 → 변수에 담아 둔다
            const json drops = loot.value("drops", json::object());
            for (const auto& [regionId, list] : drops.items())
            {
                const int region = data.FindRegionIndex(regionId);
                if (region < 0) throw std::runtime_error("전리품 drops의 지역을 찾을 수 없음: " + regionId);
                for (const auto& [itemId, weight] : list.items())
                {
                    const int item = data.FindLootItem(itemId);   // 칸 아이템 번호로 (줍자마자 칸에 넣으니까)
                    if (item < 0) throw std::runtime_error("전리품 drops의 아이템을 찾을 수 없음: " + itemId);
                    data.regionDrops[region].push_back(LootDrop{ item, std::max(1, weight.get<int>()) });
                }
            }

            // ── 장비 ──
            const json equipment = ReadOrThrow(dataDir / "equipment.json");
            for (const json& qj : equipment.at("equipment"))
            {
                EquipmentDef def;
                def.id = qj.at("id").get<std::string>();
                def.name = qj.at("name").get<std::string>();
                def.slot = LookUp(kSlotTable, qj.at("slot").get<std::string>(), "장비 부위");
                def.tier = qj.value("tier", 1);
                def.description = qj.value("description", std::string{});
                art.equipmentIcons.push_back(qj.value("icon", def.id));   // 그림 파일 이름 (없으면 id)
                def.cost = ParseBag(qj.at("cost"));
                def.sellPrice = std::max(0, qj.value("sellPrice", def.cost[Resource::Gold] / 2));   // 기본: 제작비 금화의 절반
                const json& b = qj.at("bonus");
                def.bonus = Stats{ b.value("might", 0), b.value("cunning", 0),
                                   b.value("intellect", 0), b.value("vitality", 0) };
                const json itemCost = qj.value("items", json::object());   // 임시값이 아니게 (위 drops와 같은 이유)
                for (const auto& [itemId, count] : itemCost.items())   // 전리품 재료
                {
                    const int item = data.FindLootItem(itemId);   // 칸 아이템 번호로 (창고 칸과 바로 비교한다)
                    if (item < 0) throw std::runtime_error("장비 " + def.id + "의 재료 아이템을 찾을 수 없음: " + itemId);
                    def.itemCost.emplace_back(item, std::max(1, count.get<int>()));
                }
                AddUnique(data.equipment, def, "장비");   // 다 채운 뒤에 마지막으로
            }
            // 칸의 아이템은 장비 · 전리품이 한 번호 체계를 나눠 쓰고, 세이브에는 id로 남는다 → 서로 겹치면 안 된다
            for (const EquipmentDef& e : data.equipment)
            {
                if (data.FindLootIndex(e.id) >= 0) throw std::runtime_error("장비와 전리품의 id가 겹침: " + e.id);
            }
            if (static_cast<int>(data.equipment.size()) >= kLootItemBase)   // 장비 번호가 전리품 번호 칸까지 오면 구분이 안 된다
            {
                throw std::runtime_error("장비가 너무 많음 (" + std::to_string(kLootItemBase) + "개 미만)");
            }

            // ── 관계 ──
            const json relations = ReadOrThrow(dataDir / "relations.json");
            data.neutralRelationLevel = -1;
            for (const json& lj : relations.at("levels"))
            {
                RelationLevelDef def;
                def.id = lj.at("id").get<std::string>();
                def.name = lj.at("name").get<std::string>();
                def.minAffinity = lj.at("minAffinity").get<int>();
                def.partyBonus = lj.value("partyBonus", 0);
                def.fatiguePercent = lj.value("fatiguePercent", 0);
                def.chanceShift = lj.value("chanceShift", 0);
                if (data.FindRelationLevelIndex(def.id) >= 0) throw std::runtime_error("관계 단계 id가 겹침: " + def.id);
                if (def.minAffinity == 0) data.neutralRelationLevel = static_cast<int>(data.relationLevels.size());
                data.relationLevels.push_back(def);
            }
            if (data.neutralRelationLevel < 0)
            {
                throw std::runtime_error("관계 단계 중 minAffinity가 0인 단계(낯선 사이)가 없음");
            }
            for (size_t i = 1; i < data.relationLevels.size(); ++i)
            {
                if (data.relationLevels[i].minAffinity <= data.relationLevels[i - 1].minAffinity)
                {
                    throw std::runtime_error("관계 단계의 minAffinity는 오름차순이어야 함");
                }
            }
            {
                RelationRules& rr = data.relationRules;
                rr.minAffinity = relations.value("minAffinity", rr.minAffinity);
                rr.maxAffinity = relations.value("maxAffinity", rr.maxAffinity);
                const json chance = relations.value("chance", json::object());
                rr.baseChance = chance.value("base", rr.baseChance);
                rr.minChance = chance.value("min", rr.minChance);
                rr.maxChance = chance.value("max", rr.maxChance);
                rr.bigPercent = chance.value("bigPercent", rr.bigPercent);
                rr.sameTrait = chance.value("sameTrait", rr.sameTrait);
                rr.like = chance.value("like", rr.like);
                rr.dislike = chance.value("dislike", rr.dislike);
                rr.conflict = chance.value("conflict", rr.conflict);
                rr.socialPerPoint = chance.value("socialPerPoint", rr.socialPerPoint);
                const json expedition = relations.value("expedition", json::object());
                rr.expeditionRolls = std::max(0, expedition.value("rolls", rr.expeditionRolls));
                rr.clearShift = expedition.value("clearShift", rr.clearShift);
                rr.retreatShift = expedition.value("retreatShift", rr.retreatShift);
                rr.failShift = expedition.value("failShift", rr.failShift);
                rr.crisisBigPercent = expedition.value("crisisBigPercent", rr.crisisBigPercent);
                rr.talkChangePercent = std::clamp(relations.value("talk", json::object()).value("changePercent", rr.talkChangePercent), 0, 100);
                const json daily = relations.value("daily", json::object());
                rr.dailyIntervalSec = daily.value("intervalSec", rr.dailyIntervalSec);
                rr.dailyChancePercent = std::clamp(daily.value("chancePercent", rr.dailyChancePercent), 0, 100);
                rr.driftAfterSec = daily.value("driftAfterSec", rr.driftAfterSec);
                if (rr.minAffinity > data.relationLevels.front().minAffinity || rr.maxAffinity < data.relationLevels.back().minAffinity)
                {
                    throw std::runtime_error("친밀도 범위(minAffinity~maxAffinity)가 관계 단계를 다 담지 못함");
                }
                if (rr.minChance < 0 || rr.maxChance > 100 || rr.minChance > rr.maxChance) throw std::runtime_error("chance의 min/max가 이상함");
                if (rr.dailyIntervalSec < 1 || rr.driftAfterSec < 1) throw std::runtime_error("daily의 intervalSec · driftAfterSec는 1 이상");
            }

            // ── 규칙 (피로 · 부상 · 후퇴) ──
            const json rules = ReadOrThrow(dataDir / "rules.json");
            const json& fatigue = rules.at("fatigue");
            data.rules.fatigueRecoverSecPerPoint = fatigue.value("recoverSecPerPoint", 60.0);
            data.rules.fatiguePerFail = fatigue.value("perFail", 5);
            for (const json& pj : fatigue.value("penalties", json::array()))
            {
                data.rules.fatiguePenalties.push_back({ pj.at("from").get<int>(), pj.at("statPenalty").get<int>() });
            }
            data.rules.injuryDurationSec = rules.at("injury").value("durationSec", TimeSec{ 1800 });
            const json& stamina = rules.at("stamina");
            data.rules.staminaPerVitality = stamina.value("perVitality", 3);
            data.rules.staminaFailCost = stamina.value("failCost", 3);
            data.rules.staminaPartialCost = stamina.value("partialCost", 1);
            if (data.rules.fatigueRecoverSecPerPoint <= 0.0) throw std::runtime_error("recoverSecPerPoint는 0보다 커야 함");

            // ── 모험가 특성 (대화보다 먼저: 대화의 traits 검사) ──
            const json traits = ReadOrThrow(dataDir / "traits.json");
            data.maxTraits = traits.value("maxPerAdventurer", 3);
            if (data.maxTraits < 1) throw std::runtime_error("maxPerAdventurer는 1 이상");
            for (const json& tj : traits.at("traits"))
            {
                TraitDef def;
                def.id = tj.at("id").get<std::string>();
                def.name = tj.at("name").get<std::string>();
                def.description = tj.value("description", std::string{});
                const json b = tj.value("bonus", json::object());
                def.bonus = Stats{ b.value("might", 0), b.value("cunning", 0),
                                   b.value("intellect", 0), b.value("vitality", 0) };
                def.fatiguePercent = tj.value("fatiguePercent", 0);
                def.affinityBonus = tj.value("affinityBonus", 0);
                def.recruitBonus = tj.value("recruitBonus", 0);
                def.conflicts = tj.value("conflicts", std::vector<std::string>{});
                def.likes = tj.value("likes", std::vector<std::string>{});
                def.dislikes = tj.value("dislikes", std::vector<std::string>{});
                if (def.fatiguePercent <= -100) throw std::runtime_error("특성 " + def.id + "의 fatiguePercent는 -100보다 커야 함");
                if (data.FindTraitIndex(def.id) >= 0) throw std::runtime_error("특성 id가 겹침: " + def.id);
                data.traits.push_back(def);   // 다 채운 뒤에
            }
            for (const TraitDef& t : data.traits)   // 다 읽은 뒤에 검사 (뒤에 나오는 특성도 가리킬 수 있게)
            {
                for (const auto* list : { &t.conflicts, &t.likes, &t.dislikes })
                {
                    for (const std::string& other : *list)
                    {
                        if (data.FindTraitIndex(other) < 0) throw std::runtime_error("특성 " + t.id + "의 conflicts/likes/dislikes에 없는 특성: " + other);
                    }
                }
            }

            // ── 모험가 모집 ──
            const json recruit = ReadOrThrow(dataDir / "recruit.json");
            RecruitRules& rr = data.recruit;
            rr.candidateCount = recruit.value("candidateCount", 3);
            rr.refreshSec = recruit.value("refreshSec", TimeSec{ 900 });
            rr.rerollGold = recruit.value("rerollGold", 10);
            rr.hireGold = recruit.value("hireGold", 30);
            rr.hireGoldPerExtra = recruit.value("hireGoldPerExtra", 20);
            rr.statVariance = recruit.value("statVariance", 1);
            rr.names = recruit.value("names", std::vector<std::string>{});
            if (rr.candidateCount < 1 || rr.candidateCount > 6) throw std::runtime_error("candidateCount는 1~6");
            if (rr.refreshSec < 1) throw std::runtime_error("refreshSec는 1 이상");
            if (rr.statVariance < 0) throw std::runtime_error("statVariance는 0 이상");
            if (rr.names.empty()) throw std::runtime_error("모집 후보 이름(names)이 하나도 없음");
            if (recruit.contains("encounter"))
            {
                const json& ej = recruit.at("encounter");
                rr.encounterChancePercent = std::clamp(ej.value("chancePercent", 15), 0, 100);
                rr.encounterWaitSec = ej.value("waitSec", TimeSec{ 1800 });
                rr.encounterAskPercent = std::clamp(ej.value("askPercent", 40), 0, 100);
                rr.encounterInvitePercent = std::clamp(ej.value("inviteChancePercent", 50), 0, 100);
            }
            data.mercenary.bondLevel = std::min(data.neutralRelationLevel + 1, static_cast<int>(data.relationLevels.size()) - 1);   // 기본: 낯선 사이 바로 위
            if (recruit.contains("mercenary"))
            {
                const json& mj = recruit.at("mercenary");
                MercenaryRules& mr = data.mercenary;
                if (mj.contains("intervalSec"))
                {
                    mr.intervalMinSec = mj.at("intervalSec").at(0).get<TimeSec>();
                    mr.intervalMaxSec = mj.at("intervalSec").at(1).get<TimeSec>();
                }
                mr.staySec = mj.value("staySec", mr.staySec);
                mr.lingerSec = mj.value("lingerSec", mr.lingerSec);
                mr.maxAtCamp = mj.value("maxAtCamp", mr.maxAtCamp);
                mr.feeGold = mj.value("feeGold", mr.feeGold);
                mr.feePerStage = mj.value("feePerStage", mr.feePerStage);
                mr.statBonus = mj.value("statBonus", mr.statBonus);
                if (mj.contains("bondLevel")) mr.bondLevel = ParseRelationLevel(data, mj.at("bondLevel"), "용병 bondLevel");
                if (mr.intervalMinSec < 1 || mr.intervalMaxSec < mr.intervalMinSec) throw std::runtime_error("용병 intervalSec가 이상함");
                if (mr.maxAtCamp < 0) throw std::runtime_error("용병 maxAtCamp는 0 이상");
            }

            // ── 모닥불 대화 (관계 · 특성 다음: minLevel · traits 검사) ──
            const json dialogues = ReadOrThrow(dataDir / "dialogues.json");
            if (dialogues.contains("intervalSec"))
            {
                const json& interval = dialogues.at("intervalSec");
                data.dialogueIntervalMinSec = interval.at(0).get<int>();
                data.dialogueIntervalMaxSec = interval.at(1).get<int>();
            }
            data.dialogueLineSec = dialogues.value("lineSec", 3.5);
            if (data.dialogueIntervalMinSec <= 0 || data.dialogueIntervalMaxSec < data.dialogueIntervalMinSec)
            {
                throw std::runtime_error("대화 간격(intervalSec)이 이상함");
            }

            for (const json& dj : dialogues.at("dialogues"))
            {
                DialogueDef def;
                def.id = dj.at("id").get<std::string>();
                // 단계 id ("stranger") 또는 숫자 (낯선 사이 기준). 안 적으면 낯선 사이부터 → 사이 나쁜 쌍에겐 안 나온다
                def.minLevel = dj.contains("minLevel") ? ParseRelationLevel(data, dj.at("minLevel"), "대화 " + def.id)
                                                       : data.neutralRelationLevel;
                def.maxLevel = dj.contains("maxLevel") ? ParseRelationLevel(data, dj.at("maxLevel"), "대화 " + def.id) : -1;
                def.bad = dj.value("tone", std::string{ "good" }) == "bad";
                def.jobs = dj.value("jobs", std::vector<std::string>{});

                if (def.maxLevel != -1 && def.maxLevel < def.minLevel)
                {
                    throw std::runtime_error("대화 " + def.id + "의 maxLevel이 minLevel보다 낮음");
                }
                if (!def.jobs.empty() && def.jobs.size() != 2)
                {
                    throw std::runtime_error("대화 " + def.id + "의 jobs는 두 직업이어야 함");
                }
                for (const std::string& jobId : def.jobs)
                {
                    if (data.FindJobIndex(jobId) < 0) throw std::runtime_error("대화 " + def.id + "의 jobs에 없는 직업: " + jobId);
                }
                def.traits = dj.value("traits", std::vector<std::string>{});
                if (def.traits.size() > 2) throw std::runtime_error("대화 " + def.id + "의 traits는 0~2개");
                for (const std::string& traitId : def.traits)
                {
                    if (data.FindTraitIndex(traitId) < 0) throw std::runtime_error("대화 " + def.id + "의 traits에 없는 특성: " + traitId);
                }

                for (const json& lj : dj.at("lines"))
                {
                    DialogueLine line;
                    line.who = lj.at("who").get<std::string>();
                    line.text = lj.at("text").get<std::string>();
                    const bool validWho = line.who == "A" || line.who == "B" ||
                        std::find(def.jobs.begin(), def.jobs.end(), line.who) != def.jobs.end();
                    if (!validWho)
                    {
                        throw std::runtime_error("대화 " + def.id + "의 who가 이상함: " + line.who);
                    }
                    def.lines.push_back(line);
                }
                if (def.lines.empty()) throw std::runtime_error("대화 " + def.id + "에 대사가 없음");

                AddUnique(data.dialogues, def, "대화");   // 다 채운 뒤에
            }

            // ── 혼잣말 (시설 · 직업 · 특성 다음: place · jobs · traits 검사) ──
            const json monologues = ReadOrThrow(dataDir / "monologues.json");
            if (monologues.contains("intervalSec"))
            {
                const json& interval = monologues.at("intervalSec");
                data.monologueIntervalMinSec = interval.at(0).get<int>();
                data.monologueIntervalMaxSec = interval.at(1).get<int>();
            }
            data.monologueSec = monologues.value("showSec", data.monologueSec);
            if (data.monologueIntervalMinSec <= 0 || data.monologueIntervalMaxSec < data.monologueIntervalMinSec)
            {
                throw std::runtime_error("혼잣말 간격(intervalSec)이 이상함");
            }
            for (const json& mj : monologues.at("monologues"))
            {
                MonologueDef def;
                def.id = mj.at("id").get<std::string>();
                def.text = mj.at("text").get<std::string>();
                def.place = mj.value("place", std::string{});
                if (!def.place.empty() && def.place != "campfire")
                {
                    def.placeFacility = data.FindFacilityIndex(def.place);
                    if (def.placeFacility < 0) throw std::runtime_error("혼잣말 " + def.id + "의 place에 없는 시설: " + def.place);
                }
                def.jobs = mj.value("jobs", std::vector<std::string>{});
                for (const std::string& jobId : def.jobs)
                {
                    if (data.FindJobIndex(jobId) < 0) throw std::runtime_error("혼잣말 " + def.id + "의 jobs에 없는 직업: " + jobId);
                }
                def.traits = mj.value("traits", std::vector<std::string>{});
                for (const std::string& traitId : def.traits)
                {
                    if (data.FindTraitIndex(traitId) < 0) throw std::runtime_error("혼잣말 " + def.id + "의 traits에 없는 특성: " + traitId);
                }
                AddUnique(data.monologues, def, "혼잣말");
            }

            // ── 전설 (불씨 · 특전) ──
            const json legacy = ReadOrThrow(dataDir / "legacy.json");
            const json& embers = legacy.at("embers");
            data.legacy.baseEmbers = embers.value("base", 3);
            data.legacy.embersPerCampStage = embers.value("perCampStage", 1);
            data.legacy.clearsPerEmber = embers.value("clearsPerEmber", 5);
            if (data.legacy.clearsPerEmber < 1) throw std::runtime_error("clearsPerEmber는 1 이상");

            for (const json& pj : legacy.at("perks"))
            {
                LegacyPerkDef def;
                def.id = pj.at("id").get<std::string>();
                def.name = pj.at("name").get<std::string>();
                def.description = pj.value("description", std::string{});

                const std::string type = pj.at("effect").get<std::string>();
                if (type == "start_gold") def.startGold = true;
                else def.effect = LookUp(kEffectTable, type, "전설 특전 효과");

                def.valuePerLevel = pj.at("valuePerLevel").get<int>();
                def.costPerLevel = pj.at("costPerLevel").get<int>();
                def.maxLevel = pj.at("maxLevel").get<int>();
                if (def.costPerLevel < 1 || def.maxLevel < 1)
                {
                    throw std::runtime_error("특전 " + def.id + "의 costPerLevel · maxLevel은 1 이상");
                }
                AddUnique(data.perks, def, "전설 특전");   // 다 채운 뒤에
            }

            // 지역 검사 + 보스 사건 연결 (지역 · 사건 · 캠프 단계를 다 읽은 뒤라야 할 수 있다)
            for (Region& r : data.regions)   // const 없이: fixedEventIndices를 채운다
            {
                // 해금 조건 (오타 방지)
                if (!r.unlockAfter.empty() && data.FindRegionIndex(r.unlockAfter) < 0)
                {
                    throw std::runtime_error("지역 " + r.id + "의 afterRegion이 없음: " + r.unlockAfter);
                }
                if (r.unlockStage < 0 || r.unlockStage >= static_cast<int>(data.campStages.size()))
                {
                    throw std::runtime_error("지역 " + r.id + "의 campStage가 범위 밖");
                }

                // 보스 원정의 정해진 사건: id → 사건 목록 번호
                for (const std::string& eventId : r.fixedEvents)
                {
                    const int found = data.FindEventIndex(eventId);
                    if (found < 0) throw std::runtime_error("지역 " + r.id + "의 fixedEvents에 없는 사건: " + eventId);
                    r.fixedEventIndices.push_back(found);
                }
                if (r.minPartySize < 1 || r.minPartySize > kMaxPartySize)
                {
                    throw std::runtime_error("지역 " + r.id + "의 minPartySize는 1~" + std::to_string(kMaxPartySize));
                }
            }

            if (data.regions.empty()) throw std::runtime_error("지역이 하나도 없음");
            if (data.events.empty()) throw std::runtime_error("이벤트가 하나도 없음");
        }
        catch (const std::exception& e)   // json::exception도 std::exception을 상속하므로 함께 잡힌다
        {
            error = e.what();
            return false;
        }

        out = std::move(data);
        outArt = std::move(art);
        return true;
    }
}