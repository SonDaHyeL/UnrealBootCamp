#pragma once
// 원정 중 이벤트: 정의(EventDef), 판정 결과(EventResult), 판정 함수.

#include <cstdint>
#include <string>
#include <vector>

#include "Adventurer.h"
#include "Expedition.h"
#include "Inventory.h"

namespace vc::sim
{
    enum class Outcome { Success, Partial, Fail };

    // 이벤트 정의
    struct EventDef
    {
       
        std::string id;
        StatType stat = StatType::Might;   // 어떤 능력치로 판정하나
        int difficultyBonus = 0;           // 지역 난이도에 더하는 값
        
        std::vector<std::string> regions;
        ResourceBag bonusLoot;
        std::string successText;           // 토큰: {이름이}, {이름은}, {지역} ...
        std::string partialText;
        std::string failText;
    };

    // 이벤트 하나의 판정 결과
    struct EventResult
    {
        int actor = 0;
        int eventIndex = -1;               // GetEventPool()에서의 위치
        Outcome outcome = Outcome::Fail;
        int roll = 0;                      // 능력치 + 주사위 (밸런스 확인용)
        int target = 0;                    // 목표값
    };

   

    // 같은 (모험가, 지역, 시드) → 항상 같은 결과. 상태를 바꾸지 않는 순수 함수.
    std::vector<EventResult> ResolveExpedition(const Stats& stats,
        const Region& region,
        const std::vector<EventDef>& pool,
        int rollBonus,
        std::uint64_t seed);

    // 결과 하나를 일지 문장으로
    std::string DescribeEvent(const EventResult& result,
        const Adventurer& adventurer,
        const Region& region,
        const std::vector<EventDef>& pool);

    //이벤트 결과로 전리품 판정. 같은 조건(결과, 지역, 시드)이면 같은 전리품이 나오도록.
    ResourceBag RollLoot(const std::vector<EventResult>& results,
        const Region& region,
        const std::vector<EventDef>& pool,
        std::uint64_t seed);

    // 이벤트마다 그 능력치가 가장 높은 파티원이 나선다
    std::vector<EventResult> ResolveExpedition(const std::vector<Stats>& memberStats,   // [CHANGED]
        const Region& region,
        const std::vector<EventDef>& pool,
        int rollBonus,
        std::uint64_t seed);

    std::string DescribeEvent(const EventResult& result,
        const std::string& actorName,                           // [CHANGED] 나선 사람 이름
        const Region& region,
        const std::vector<EventDef>& pool);
}