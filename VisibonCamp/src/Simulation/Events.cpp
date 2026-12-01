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

    const std::vector<EventDef>& GetEventPool()
    {
        // 함수 안 static: 처음 호출될 때 한 번만 만들어진다
        static const std::vector<EventDef> pool = {
            { "trap", StatType::Cunning, 0,
              "{이름이} 함정을 눈치채고 조심스럽게 지나갔다.",
              "{이름이} 함정을 밟았지만 가까스로 피했다.",
              "{이름이} 함정에 걸려 한참을 허우적댔다." },
            { "wolves", StatType::Might, 1,
              "{이름이} 늑대 무리를 쫓아냈다.",
              "{이름이} 늑대에게 물렸지만 끝까지 버텼다.",
              "{이름은} 늑대를 피해 짐을 버리고 달아났다." },
            { "rune", StatType::Intellect, 1,
              "{이름이} 바위에 새겨진 룬을 해독했다.",
              "{이름이} 룬의 절반쯤을 읽어냈다.",
              "{이름은} 룬을 보고 고개만 갸웃거렸다." },
            { "fog", StatType::Vitality, 0,
              "{이름이} {지역}의 짙은 안개 속을 지치지 않고 걸었다.",
              "{이름이} 안개 속에서 잠시 길을 잃었다.",
              "{이름이} 안개 속을 헤매다 녹초가 되었다." },
            { "chest", StatType::Cunning, 2,
              "{이름이} 낡은 상자의 자물쇠를 땄다!",
              "{이름이} 상자를 억지로 열었지만 일부가 부서졌다.",
              "{이름은} 상자를 끝내 열지 못했다." },
        };
        return pool;
    }

    std::vector<EventResult> ResolveExpedition(const Adventurer& adventurer,
        const Region& region,
        std::uint64_t seed)
    {
        const std::vector<EventDef>& pool = GetEventPool();
        std::vector<EventResult> results;
        if (pool.empty()) return results;

        // ※ 결정성 주의: rng 호출 "순서"가 바뀌면 같은 시드라도 결과가 바뀐다
        Rng rng(seed);
        const int count = rng.RangeInt(region.minEvents, region.maxEvents);
        const int poolSize = static_cast<int>(pool.size());

        int prev = -1;
        for (int i = 0; i < count; ++i)
        {
            int index = rng.RangeInt(0, poolSize - 1);
            if (index == prev) index = (index + 1) % poolSize;   // 같은 사건 연속 방지
            prev = index;

            const EventDef& def = pool[index];
            EventResult r;
            r.eventIndex = index;
            r.target = region.difficulty + def.difficultyBonus;
            r.roll = adventurer.stats.Get(def.stat) + rng.RangeInt(1, 6);

            if (r.roll >= r.target)          r.outcome = Outcome::Success;
            else if (r.roll >= r.target - 2) r.outcome = Outcome::Partial;
            else                             r.outcome = Outcome::Fail;

            results.push_back(r);
        }
        return results;
    }

    std::string DescribeEvent(const EventResult& result,
        const Adventurer& adventurer,
        const Region& region)
    {
        const EventDef& def = GetEventPool()[result.eventIndex];
        std::string text = FillToken(PickText(def, result.outcome), "이름", adventurer.name);
        text = FillToken(text, "지역", region.name);

#ifdef _DEBUG
        // 개발 중엔 굴림/목표를 같이 보여 밸런스 확인
        text += " (" + std::to_string(result.roll) + "/" + std::to_string(result.target) + ")";
#endif
        return text;
    }

    ResourceBag RollLoot(const std::vector<EventResult>& results,
        const Region& region,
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
}