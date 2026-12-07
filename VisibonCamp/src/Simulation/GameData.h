#pragma once
// 게임 정의 데이터(직업, 지역,이벤트)의 묶음. 파일에서 어떻게 읽는지는 모른다 (Data 계층이 채워 준다!).

#include <string>
#include <vector>
#include <array>
#include <utility>

#include "Adventurer.h"
#include "Events.h"
#include "Expedition.h"

namespace vc::sim
{
    // 모험가 그림의 자세 (상태별 스프라이트). 순서를 바꾸지 말 것 (배열 번호로 쓴다)
    enum class SpritePose { Walk, Rest, Idle };
    constexpr int kSpritePoseCount = 3;

    struct JobDef
    {
        Job job = Job::Warrior;
        std::string id;          // "ranger"
        std::string name;        // "레인저"
        Stats baseStats;         // 새 모험가의 시작 능력치
        std::array<std::string, kSpritePoseCount> sprites;
    };

    // 시설 효과 종류 (수치는 데이터에서)
    enum class FacilityEffect
    {
        RollBonus,                  // 이벤트 판정 +value
        DurationReductionPercent,   // 원정 시간 -value%
        GoldBonusPercent,           // 원정 금화 +value%
        ExpeditionSlots,            // 동시 원정 +value
    };

    //건물 정의
    struct FacilityDef
    {
        std::string id;
        std::string name;
        std::string description;
        ResourceBag cost;
        FacilityEffect effect = FacilityEffect::RollBonus;
        
        int value = 0;
        int requiredStage = 0;
        bool interactive = false;   // 띠에서 클릭할 수 있는 건물인가 (false = 장식: 휠만)
        int artWidth = 32;          // 그림 한 프레임의 폭 (도트). 배치 간격도 이 폭을 따른다 (32 / 48 / 64)
        std::string page;           // 띠에서 누르면 뜨는 쪽지 내용 ("" = 없음). 있으면 자동으로 interactive
    };

    // 장비 정의
    struct EquipmentDef
    {
        std::string id;
        std::string name;
        EquipSlot slot = EquipSlot::Weapon;
        int tier = 1;                 // 1 일반 · 2 고급 · 3 희귀 · 4 전설
        ResourceBag cost;
        Stats bonus{ 0, 0, 0, 0 };    // Stats의 기본값은 1. 그러므로 0으로 명시해야 한다
    };

    // 캠프 단계 정의
    struct CampStageDef
    {
        std::string id;
        std::string name;
        std::string description;
        ResourceBag upgradeCost;      // 이 단계로 "오르는" 비용
    };

    // 관계 단계 (낯선 사이 → 동료 → 친구 → 전우)
    struct RelationLevelDef
    {
        std::string name;
        int minAffinity = 0;   // 이 친밀도부터 이 단계
        int partyBonus = 0;    // 파티에 이 관계가 있으면 판정 +
    };

    // 모닥불 대화
    struct DialogueLine
    {
        std::string who;    // "A", "B", 또는 jobs에 있는 직업 id
        std::string text;   // {A} {B} {직업id} 토큰 (조사 토큰도 가능: {A이} 등)
    };

    struct DialogueDef
    {
        std::string id;
        int minLevel = 0;                // 필요한 관계 단계 (relationLevels 번호)
        std::vector<std::string> jobs;   // 비어 있으면 아무 두 사람, 아니면 이 두 직업의 조합만
        std::vector<DialogueLine> lines;
    };

    // 피로 · 부상 · 후퇴 규칙 (rules.json)
    struct GameRules
    {
        double fatigueRecoverSecPerPoint = 60.0;
        int fatiguePerFail = 5;
        std::vector<std::pair<int, int>> fatiguePenalties;   // (이 피로 이상, 능력치 -)
        TimeSec injuryDurationSec = 1800;
        int staminaPerVitality = 3;
        int staminaFailCost = 3;
        int staminaPartialCost = 1;
    };

    // 전설 특전 (legacy.json). 회차가 바뀌어도 남는 보너스
    struct LegacyPerkDef
    {
        std::string id;
        std::string name;
        std::string description;
        bool startGold = false;                            // true면 새 회차 시작 금화 (effect는 안 씀)
        FacilityEffect effect = FacilityEffect::RollBonus; // 시설 효과에 더해진다
        int valuePerLevel = 0;
        int costPerLevel = 1;                              // 다음 단계 비용 = costPerLevel × (단계 + 1)
        int maxLevel = 1;
    };

    // 전설로 남길 때 받는 불씨 계산
    struct LegacyRules
    {
        int baseEmbers = 3;
        int embersPerCampStage = 1;
        int clearsPerEmber = 5;    // 지역 완주 합 ÷ 이 값
    };

    struct GameData
    {
        GameRules rules;
        std::vector<JobDef> jobs;
        std::vector<Region> regions;
        std::vector<EventDef> events;
        std::vector<EquipmentDef> equipment;
        std::vector<CampStageDef> campStages;
        std::vector<RelationLevelDef> relationLevels;  
        int affinityPerExpedition = 1;

        std::vector<DialogueDef> dialogues;
        int dialogueIntervalMinSec = 60;     // 대화를 시도하는 간격 (무작위 범위)
        int dialogueIntervalMaxSec = 150;
        double dialogueLineSec = 3.5;        // 대사 한 줄이 떠 있는 시간

        LegacyRules legacy;
        std::vector<LegacyPerkDef> perks;

        std::vector<RelicDef> relics;
        int FindRelicIndex(const std::string& id) const   // 없으면 -1
        {
            for (int i = 0; i < static_cast<int>(relics.size()); ++i)
            {
                if (relics[i].id == id) return i;
            }
            return -1;
        }

        int FindPerkIndex(const std::string& id) const   // 없으면 -1
        {
            for (int i = 0; i < static_cast<int>(perks.size()); ++i)
            {
                if (perks[i].id == id) return i;
            }
            return -1;
        }

        // 없으면 nullptr
        const JobDef* FindJob(Job job) const
        {
            for (const JobDef& def : jobs)
            {
                if (def.job == job) return &def;
            }
            return nullptr;
        }

        // 없으면 -1
        int FindRegionIndex(const std::string& id) const
        {
            for (int i = 0; i < static_cast<int>(regions.size()); ++i)
            {
                if (regions[i].id == id) return i;
            }
            return -1;
        }

        std::vector<FacilityDef> facilities; 

        int FindFacilityIndex(const std::string& id) const //없으면 -1
        {
            for (int i = 0; i < static_cast<int>(facilities.size()); ++i)
            {
                if (facilities[i].id == id) return i;
            }
            return -1;
        }

        int FindEquipmentIndex(const std::string& id) const   // 없으면 -1
        {
            for (int i = 0; i < static_cast<int>(equipment.size()); ++i)
            {
                if (equipment[i].id == id) return i;
            }
            return -1;
        }

        int FindCampStageIndex(const std::string& id) const   // 없으면 -1
        {
            for (int i = 0; i < static_cast<int>(campStages.size()); ++i)
            {
                if (campStages[i].id == id) return i;
            }
            return -1;
        }
    };
}