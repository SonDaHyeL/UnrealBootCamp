#pragma once
// 게임 정의 데이터(직업, 지역,사건)의 묶음. 파일에서 어떻게 읽는지는 모른다 (Data 계층이 채워 준다!).

#include <string>
#include <vector>

#include "Adventurer.h"
#include "Events.h"
#include "Expedition.h"

namespace vc::sim
{
    struct JobDef
    {
        Job job = Job::Warrior;
        std::string id;          // "ranger"
        std::string name;        // "레인저"
        Stats baseStats;         // 새 모험가의 시작 능력치
        std::string sprite;      // assets 기준 경로
    };

    // 시설 효과 종류 (수치는 데이터에서)
    enum class FacilityEffect
    {
        RollBonus,                  // 사건 판정 +value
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
    };

    struct GameData
    {
        std::vector<JobDef> jobs;
        std::vector<Region> regions;
        std::vector<EventDef> events;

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
    };

    
}