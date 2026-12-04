#include "Events.h"

#include "KoreanText.h"
#include "Random.h"

namespace vc::sim
{
    namespace
    {
        const std::string& PickText(const EventDef& def, Outcome outcome)
        {
            switch (outcome)
            {
            case Outcome::Success: return def.successText;
            case Outcome::Partial: return def.partialText;
            default:               return def.failText;
            }
        }
    }

    std::vector<EventResult> ResolveExpedition(const std::vector<Stats>& memberStats,
        const Region& region,
        const std::vector<EventDef>& pool,
        int rollBonus,
        std::uint64_t seed)
    {
        std::vector<EventResult> results;
        if (memberStats.empty()) return results;

        // 결정성 주의: rng 호출 순서가 바뀌면 같은 시드라도 결과가 바뀐다
        Rng rng(seed);

        // 사건 하나 판정 (주사위 한 번)
        auto judge = [&](int index)
            {
                const EventDef& def = pool[index];
                EventResult r;
                r.eventIndex = index;
                r.target = region.difficulty + def.difficultyBonus;

                // 그 능력치가 가장 높은 파티원이 나선다 (이름 · 일반 판정용)
                int actor = 0;
                for (int m = 1; m < static_cast<int>(memberStats.size()); ++m)
                {
                    if (memberStats[m].Get(def.stat) > memberStats[actor].Get(def.stat)) actor = m;
                }
                r.actor = actor;

                int statValue = memberStats[actor].Get(def.stat);
                if (def.partyCheck)   // 최종 결전: 파티 전원의 능력치 합
                {
                    statValue = 0;
                    for (const Stats& s : memberStats) statValue += s.Get(def.stat);
                }
                r.roll = statValue + rng.RangeInt(1, 6) + rollBonus;

                if (r.roll >= r.target)          r.outcome = Outcome::Success;
                else if (r.roll >= r.target - 2) r.outcome = Outcome::Partial;
                else                             r.outcome = Outcome::Fail;
                results.push_back(r);
            };

        // 보스 원정: 정해진 순서대로
        if (!region.fixedEventIndices.empty())
        {
            for (int index : region.fixedEventIndices) judge(index);
            return results;
        }

        // 일반 원정: 이 지역에서 나올 수 있는 사건 중 무작위
        std::vector<int> candidates;
        for (int i = 0; i < static_cast<int>(pool.size()); ++i)
        {
            const std::vector<std::string>& allowed = pool[i].regions;
            if (allowed.empty() || std::find(allowed.begin(), allowed.end(), region.id) != allowed.end())
            {
                candidates.push_back(i);
            }
        }
        if (candidates.empty()) return results;

        const int count = rng.RangeInt(region.minEvents, region.maxEvents);
        const int candidateCount = static_cast<int>(candidates.size());
        int prevPick = -1;
        for (int i = 0; i < count; ++i)
        {
            int pick = rng.RangeInt(0, candidateCount - 1);
            if (pick == prevPick) pick = (pick + 1) % candidateCount;   // 같은 사건 연속 방지
            prevPick = pick;
            judge(candidates[pick]);
        }
        return results;
    }

    std::string DescribeEvent(const EventResult& result,
        const std::string& actorName,
        const Region& region,
        const std::vector<EventDef>& pool)
    {
        if (result.eventIndex < 0 || result.eventIndex >= static_cast<int>(pool.size()))
        {
            return "(알 수 없는 사건)";
        }
        const EventDef& def = pool[result.eventIndex];
        std::string text = FillToken(PickText(def, result.outcome), "이름", actorName);   // 나선 사람의 이름으로
        text = FillToken(text, "지역", region.name);
#ifdef _DEBUG
        text += " (" + std::to_string(result.roll) + "/" + std::to_string(result.target) + ")";
#endif
        return text;
    }

    ResourceBag RollLoot(const std::vector<EventResult>& results,
        const Region& region,
        const std::vector<EventDef>& pool,
        std::uint64_t seed)
    {
        // 판정과 "다른 난수 줄기" — 판정 쪽 주사위 수가 바뀌어도 전리품 굴림이 밀리지 않는다
        Rng rng(seed ^ 0x4C4F4F54'4C4F4F54ull);   // 아무 상수나 OK ("LOOTLOOT" 아스키)

        ResourceBag loot;
        loot[Resource::Gold] += region.baseGold;

        for (const EventResult& r : results)
        {
            switch (r.outcome)
            {
            case Outcome::Success:
                loot[Resource::Gold] += rng.RangeInt(3, 6);
                loot[region.specialty] += rng.RangeInt(1, 2);
                if (r.eventIndex >= 0 && r.eventIndex < static_cast<int>(pool.size()))
                {
                    loot.Add(pool[r.eventIndex].bonusLoot);   // 사건 전용 보너스 (늑대 → 가죽)
                }
                break;
            case Outcome::Partial:
                loot[Resource::Gold] += rng.RangeInt(1, 3);
                break;
            case Outcome::Fail:
                break;
            }
        }
        return loot;
    }

    std::vector<int> RollRelics(const std::vector<EventResult>& results,
        const std::vector<RelicDef>& relics,
        std::uint64_t seed)
    {
        // 판정 · 전리품과 또 다른 난수 줄기 → 유물을 추가해도 기존 결과가 바뀌지 않는다
        Rng rng(seed ^ 0x52454C49'43535321ull);   // "RELICSS!"

        std::vector<int> found;
        for (const EventResult& r : results)
        {
            if (r.outcome != Outcome::Success) continue;
            for (int i = 0; i < static_cast<int>(relics.size()); ++i)
            {
                if (relics[i].eventIndex != r.eventIndex) continue;
                const int roll = rng.RangeInt(1, 100);   // ※ 이미 찾았어도 굴린다 (줄기가 밀리지 않게)
                if (roll <= relics[i].chancePercent &&
                    std::find(found.begin(), found.end(), i) == found.end())
                {
                    found.push_back(i);
                }
            }
        }
        return found;
    }

    RetreatInfo CheckRetreat(const std::vector<EventResult>& results, const std::vector<Stats>& memberStats,
        int perVitality, int failCost, int partialCost)
    {
        RetreatInfo info;
        info.eventsDone = static_cast<int>(results.size());

        int stamina = 0;
        for (const Stats& s : memberStats) stamina += s.vitality * perVitality;

        for (int i = 0; i < static_cast<int>(results.size()); ++i)
        {
            if (results[i].outcome == Outcome::Fail)         stamina -= failCost;
            else if (results[i].outcome == Outcome::Partial) stamina -= partialCost;

            if (stamina <= 0)   // 힘이 다했다 → 여기서 돌아간다
            {
                info.retreated = true;
                info.eventsDone = i + 1;
                info.brokenActor = results[i].actor;
                break;
            }
        }
        return info;
    }
}