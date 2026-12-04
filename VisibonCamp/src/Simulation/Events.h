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

        bool partyCheck = false;   // true면 파티 전원의 능력치 합으로 판정 (최종 결전)

    };

    // 유물: 희귀 사건에서 성공했을 때 드물게 (relics.json)
    struct RelicDef
    {
        std::string id;
        std::string name;
        std::string description;
        std::string eventId;     // 이 사건에서 성공하면
        int eventIndex = -1;     // 로더가 채운다 (pool에서의 위치)
        int chancePercent = 10;  // 이 확률로 나온다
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

    struct RetreatInfo
    {
        bool retreated = false;
        int eventsDone = 0;     // 실제로 일어난 사건 수 (후퇴하면 그 사건까지)
        int brokenActor = -1;   // 쓰러진 파티원 (members 안의 위치)
    };

    // 파티 체력 = 활력 합 × perVitality. 실패·부분 성공마다 깎이고, 0이 되면 그 사건에서 후퇴
    RetreatInfo CheckRetreat(const std::vector<EventResult>& results, const std::vector<Stats>& memberStats,
        int perVitality, int failCost, int partialCost);

    //이벤트 결과로 전리품 판정. 같은 조건(결과, 지역, 시드)이면 같은 전리품이 나오도록.
    ResourceBag RollLoot(const std::vector<EventResult>& results,
        const Region& region,
        const std::vector<EventDef>& pool,
        std::uint64_t seed);

    // 이번 원정에서 찾은 유물 번호들 (같은 원정에서 같은 유물은 한 번만). 시드가 같으면 결과도 같다
    std::vector<int> RollRelics(const std::vector<EventResult>& results,
        const std::vector<RelicDef>& relics,
        std::uint64_t seed);

    // 이벤트마다 그 능력치가 가장 높은 파티원이 나선다.
    // 같은 (파티 능력치, 지역, 시드) → 항상 같은 결과. 상태를 바꾸지 않는 순수 함수.
    std::vector<EventResult> ResolveExpedition(const std::vector<Stats>& memberStats,   // 파티원별 능력치
        const Region& region,
        const std::vector<EventDef>& pool,
        int rollBonus,
        std::uint64_t seed);

    // 결과 하나를 일지 문장으로
    std::string DescribeEvent(const EventResult& result,
        const std::string& actorName,                           // 나선 사람 이름
        const Region& region,
        const std::vector<EventDef>& pool);
}