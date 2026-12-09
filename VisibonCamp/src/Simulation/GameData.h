#pragma once
// 게임 정의 데이터(직업, 지역,이벤트)의 묶음. 파일에서 어떻게 읽는지는 모른다 (Data 계층이 채워 준다!).

#include <string>
#include <vector>
#include <array>
#include <cstdint>
#include <utility>

#include "Adventurer.h"
#include "Events.h"
#include "Expedition.h"
#include "Item.h"

namespace vc::sim
{
    // 모험가 그림의 자세 (상태별 스프라이트). 순서를 바꾸지 말 것 (배열 번호로 쓴다)
    enum class SpritePose { Walk, Rest, Idle };
    constexpr int kSpritePoseCount = 3;

    // 직업 정의 (jobs.json). 직업을 늘리려면 여기에 항목 하나 + (있으면) 그림만 추가하면 된다
    struct JobDef
    {
        std::string id;          // "ranger"
        std::string name;        // "레인저"
        std::string description; // 모집 화면 등에서 보이는 한 줄
        Stats baseStats;         // 새 모험가의 시작 능력치
        std::array<std::string, kSpritePoseCount> sprites;
        std::array<std::uint8_t, 3> tint{ 255, 255, 255 };   // 전용 그림이 없을 때 대체 그림에 입힐 색 (RGB)
        std::string starterName; // 새 게임에 이 직업으로 시작하는 모험가 이름 (비어 있으면 모집으로만)
        bool recruitable = true; // 모집 후보로 나올 수 있나
    };

    // 캠프 단계 번호 (camp_stages.json의 순서). 단계별 장식 · 원경이 이 번호를 기준으로 바뀐다
    namespace CampStage
    {
        constexpr int Campfire = 0;      // 모닥불
        constexpr int Camp = 1;          // 캠프: 천막
        constexpr int Village = 2;       // 작은 마을: 목책
        constexpr int OuterCastle = 3;   // 변두리 성: 성벽 · 망루 · 원경 성(일부)
        constexpr int GreatCastle = 4;   // 거대한 성: 성문 · 깃발 · 원경 성(완성)
    }

    // 건물을 누르면 뜨는 쪽지의 내용 (facilities.json의 "page")
    enum class NotePage { None, Expedition, Equipment, Relations, Inventory, Journal, Codex };

    // id가 같은 항목의 번호. 없으면 -1 (T에 id 멤버만 있으면 된다)
    template <typename T>
    int FindIndexById(const std::vector<T>& items, const std::string& id)
    {
        for (int i = 0; i < static_cast<int>(items.size()); ++i)
        {
            if (items[i].id == id) return i;
        }
        return -1;
    }

    // 시설 효과 종류 (수치는 데이터에서)
    enum class FacilityEffect
    {
        RollBonus,                  // 이벤트 판정 +value
        DurationReductionPercent,   // 원정 시간 -value%
        GoldBonusPercent,           // 원정 금화 +value%
        ExpeditionSlots,            // 동시 원정 +value
        AdventurerSlots,            // 캠프 인원 한도 +value (캠프 단계 한도에 더해진다)
    };

    //건물 정의
    // 시설 업그레이드 한 단계 (facilities.json "upgrades"의 한 칸). 짓기 = 1단계, 업그레이드마다 다음 칸
    struct FacilityLevelDef
    {
        ResourceBag cost;
        int value = 0;               // 이 단계의 효과 값 (더하는 값이 아니라 이 단계의 "전체" 값)
        int requiredStage = 0;       // 이 단계로 올리려면 필요한 캠프 단계
        std::string description;     // 이 단계의 효과 설명 (비어 있으면 시설 설명 그대로)
        int storagePages = 0;        // 이 단계에서 창고에 더해 주는 쪽 수 (전체 값, 한 쪽 = kStorageSlotCount칸)
    };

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
        NotePage page = NotePage::None;   // 띠에서 누르면 뜨는 쪽지 내용. 있으면 자동으로 interactive
        bool rightSide = false;     // 띠에서 모닥불 오른쪽(목책과 성벽 사이)에 세우나 (facilities.json "side": "right")
        bool flipArt = false;       // 그림을 좌우반전해서 그리나 (facilities.json "flip")
        std::vector<FacilityLevelDef> upgrades;   // 2단계부터 (비어 있으면 업그레이드 없음). 최고 단계 = 1 + upgrades.size()
        int storagePages = 0;       // 1단계에서 창고에 더해 주는 쪽 수 (facilities.json "storagePages")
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
        std::string description;      // 제작 탭 상세에 흘러가는 설명 (없으면 빈 글)
        std::string icon;             // 그림 파일 이름 (sprites/equips/{icon}.png). 없으면 id
        // 자원 말고 더 드는 전리품 아이템 (전리품 번호, 개수). 창고에 있는 것만 쓴다
        std::vector<std::pair<int, int>> itemCost;
        int sellPrice = 0;            // 하나 팔 때 받는 금화 (equipment.json "sellPrice", 없으면 제작비 금화의 절반)
    };

    // 전리품 아이템: 원정에서 운 좋게 주워 오는 것. 창고 · 가방 칸에 장비와 함께 쌓이고, 팔거나 장비 재료로 쓴다
    struct LootItemDef
    {
        std::string id;
        std::string name;
        std::string description;
        std::string icon;    // 그림 파일 이름 (sprites/items/{icon}.png). 없으면 id
        int rarity = 1;      // 1 흔함 · 2 드묾 · 3 귀함
        int price = 1;       // 하나 팔 때 받는 금화
    };

    // 지역에서 주울 수 있는 것 하나 (weight = 뽑힐 비중)
    struct LootDrop
    {
        int item = -1;       // 전리품 번호
        int weight = 1;
    };

    // 주워 오기 규칙 (loot_items.json "rules")
    struct LootRules
    {
        int findChancePercent = 45;   // 성공한 사건마다 무언가 주울 확률 (부분 성공은 절반)
        int maxPerExpedition = 4;     // 원정 한 번에 최대 몇 번까지
    };

    // 캠프 단계 정의
    struct CampStageDef
    {
        std::string id;
        std::string name;
        std::string description;
        ResourceBag upgradeCost;      // 이 단계로 "오르는" 비용
        int maxAdventurers = 4;       // 이 단계에서 캠프에 머물 수 있는 모험가 수 (모집 한도)
    };

    // 모험가 모집 (recruit.json)
    struct RecruitRules
    {
        int candidateCount = 3;          // 한 번에 찾아오는 후보 수
        TimeSec refreshSec = 900;        // 이 시간마다 후보가 새 얼굴로 바뀐다
        int rerollGold = 10;             // 지금 바로 새 후보 찾기 비용
        int hireGold = 30;               // 고용 비용 (기본)
        int hireGoldPerExtra = 20;       // 시작 인원(4명)보다 한 명 많을 때마다 추가 비용
        int statVariance = 1;            // 직업 기본 능력치에서 ± 이만큼 흔들린다
        std::vector<std::string> names;  // 후보 이름 (이미 있는 이름은 피한다)

        // 원정에서 우연히 만난 사람: 완주한 원정 뒤 이 확률로 만난다 (무료). 일지 옆 알림창에서 정한다
        int encounterChancePercent = 15;
        TimeSec encounterWaitSec = 1800;   // 이만큼 기다리다 떠난다
        int encounterAskPercent = 40;      // 만남 중 상대가 "같이 가자"고 하는 비율 (받아들이면 100% 합류)
        int encounterInvitePercent = 50;   // 그 밖엔 우리가 영입을 시도: 기본 성공 확률 (+ 리더 특성의 recruitBonus)
    };

    // 용병 (recruit.json의 "mercenary")
    struct MercenaryRules
    {
        TimeSec intervalMinSec = 600;    // 다음 용병이 찾아오기까지 (무작위 범위)
        TimeSec intervalMaxSec = 1500;
        TimeSec staySec = 1200;          // 계약하지 않으면 이만큼 머물다 떠난다
        TimeSec lingerSec = 600;         // 원정을 다녀온 뒤 이만큼 더 머문다 (다시 계약 · 정식 영입 기회)
        int maxAtCamp = 1;               // 동시에 캠프에 있는 용병 수
        int feeGold = 20;                // 원정 1회 계약금
        int feePerStage = 10;            // 캠프 단계마다 계약금 +
        int statBonus = 1;               // 떠돌이 실력자: 모든 능력치 +
        int bondLevel = 1;               // 정식 영입에 필요한 관계 단계 (정식 동료 누군가와)
    };

    // 관계 단계 (원수 … 낯선 사이 … 전우). 대화 · 용병 조건은 id로 가리킨다 (음수 단계가 앞에 있어 번호가 밀리므로)
    struct RelationLevelDef
    {
        std::string id;          // "stranger"
        std::string name;
        int minAffinity = 0;     // 이 친밀도부터 이 단계 (음수 가능)
        int partyBonus = 0;      // 파티에 이 관계가 있으면 판정 +/- (좋은 것 중 최고 + 나쁜 것 중 최저)
        int fatiguePercent = 0;  // 파티에 이 관계가 있으면 원정 피로 +% (가장 큰 값 하나만)
        int chanceShift = 0;     // 이 사이에서 좋은 쪽으로 흘러갈 확률 +/-% (관성)
    };

    // 관계가 저절로 변하는 규칙 (relations.json). 모든 변화 = "좋을 확률" 판정 한 번 → +1 / -1 (가끔 ±2)
    struct RelationRules
    {
        int minAffinity = -12;      // 친밀도 범위
        int maxAffinity = 15;

        // 좋을 확률 = base + 궁합 + 상황 + 단계 관성 → [minChance, maxChance]로 제한 (상극도 친해질 수 있게)
        int baseChance = 50;
        int minChance = 10;
        int maxChance = 90;
        int bigPercent = 15;        // 변화가 ±2로 커질 확률
        // 궁합 (두 사람의 특성끼리)
        int sameTrait = 5;          // 같은 특성을 공유
        int like = 10;              // 상대가 내가 좋아하는 특성을 가짐 (양쪽 각각)
        int dislike = 10;           // 상대가 내가 싫어하는 특성을 가짐
        int conflict = 12;          // 서로 반대 성격 (특성의 conflicts)
        int socialPerPoint = 8;     // 특성 affinityBonus 1점당 (다정한 · 수다쟁이)

        // 원정에서 돌아올 때 (쌍마다 expeditionRolls번)
        int expeditionRolls = 2;
        int clearShift = 20;        // 완주
        int retreatShift = -10;     // 후퇴
        int failShift = -3;         // 실패 사건 하나마다
        int crisisBigPercent = 35;  // 위기(후퇴 · 실패 2번 이상)를 같이 겪으면 ±2 확률이 이만큼으로

        // 모닥불 대화: 분위기는 확률로 정하고, 이 확률로만 실제 친밀도가 바뀐다
        int talkChangePercent = 30;

        // 일상: intervalSec마다 캠프에 같이 있는 쌍이 chancePercent 확률로 판정
        TimeSec dailyIntervalSec = 3600;
        int dailyChancePercent = 20;
        TimeSec driftAfterSec = 86400;   // 이만큼 아무 일 없으면 0 쪽으로 1씩 (멀어짐 · 앙금이 풀림)
    };

    // 모험가 특성 (traits.json). 효과는 전부 데이터: 능력치 · 피로 · 친밀도
    struct TraitDef
    {
        std::string id;                    // "brave"
        std::string name;                  // "용감한"
        std::string description;           // 쪽지에서 마우스를 올리면 보이는 한 줄
        Stats bonus{ 0, 0, 0, 0 };         // 능력치 +/- (음수 가능)
        int fatiguePercent = 0;            // 원정 피로 +/-% (튼튼한 -30 → 피로를 30% 덜 받는다)
        int affinityBonus = 0;             // 사교성: 누구와든 좋은 쪽으로 흘러갈 확률 + (점수 × socialPerPoint %)
        int recruitBonus = 0;              // 원정 리더일 때 만난 사람 영입 확률 +/-% (다정한 · 수다쟁이 같은 사교적인 성격)
        std::vector<std::string> conflicts;   // 같이 가질 수 없는 특성 id (용감한 ↔ 겁 많은). 두 사람 사이라면 부딪힌다
        std::vector<std::string> likes;       // 이런 특성을 가진 사람에게 끌린다 (궁합 +)
        std::vector<std::string> dislikes;    // 이런 특성을 가진 사람과 부딪힌다 (궁합 -)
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
        int maxLevel = -1;               // 이 단계까지만 (-1 = 끝없음). 낯선 사이의 어색한 대화가 친해진 뒤엔 안 나오게
        bool bad = false;                // "tone": "bad" = 다투는 대화 (친밀도 -), 아니면 좋은 대화 (+)
        std::vector<std::string> jobs;   // 비어 있으면 아무 두 사람, 아니면 이 두 직업의 조합만
        // 특성 조건 (0~2개): A가 traits[0]을, B가 traits[1]을 가져야 한다. 순서가 반대면 A · B를 바꿔 맞춘다
        std::vector<std::string> traits;
        std::vector<DialogueLine> lines;
    };

    // 혼잣말 (monologues.json). 한 사람이 혼자 하는 한마디
    struct MonologueDef
    {
        std::string id;
        std::string text;                  // {name} = 말하는 사람 이름
        std::string place;                 // 비어 있으면 아무 데서나. "campfire" 또는 시설 id면 거기로 걸어가서 말한다
        int placeFacility = -1;            // place가 시설이면 그 번호 (불러올 때 채움)
        std::vector<std::string> jobs;     // 비어 있으면 누구나, 아니면 이 직업 중 하나
        std::vector<std::string> traits;   // 비어 있으면 누구나, 아니면 이 특성 중 하나라도 가진 사람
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
        std::vector<RelicDef> relics;
        std::vector<CampStageDef> campStages;
        std::vector<FacilityDef> facilities;
        std::vector<EquipmentDef> equipment;
        std::vector<LootItemDef> lootItems;
        std::vector<std::vector<LootDrop>> regionDrops;   // [지역 번호] 그 지역에서 주울 수 있는 것
        LootRules lootRules;

        std::vector<RelationLevelDef> relationLevels;
        int neutralRelationLevel = 0;        // minAffinity가 0인 단계 (낯선 사이) 번호
        RelationRules relationRules;

        std::vector<TraitDef> traits;
        int maxTraits = 3;                   // 모험가 한 명이 가질 수 있는 특성 수
        RecruitRules recruit;
        MercenaryRules mercenary;

        std::vector<DialogueDef> dialogues;
        int dialogueIntervalMinSec = 60;     // 대화를 시도하는 간격 (무작위 범위)
        int dialogueIntervalMaxSec = 150;
        double dialogueLineSec = 3.5;        // 대사 한 줄이 떠 있는 시간

        std::vector<MonologueDef> monologues;
        int monologueIntervalMinSec = 20;    // 혼잣말을 시도하는 간격 (무작위 범위)
        int monologueIntervalMaxSec = 45;
        double monologueSec = 4.5;           // 혼잣말 말풍선이 떠 있는 시간

        LegacyRules legacy;
        std::vector<LegacyPerkDef> perks;

        // 직업 번호 → 정의. 범위 밖이면 nullptr
        const JobDef* FindJob(int jobIndex) const
        {
            return (jobIndex >= 0 && jobIndex < static_cast<int>(jobs.size())) ? &jobs[jobIndex] : nullptr;
        }
        int FindJobIndex(const std::string& id) const { return FindIndexById(jobs, id); }
        int GetStarterCount() const   // 시작 모험가가 있는 직업 수 (= 새 게임 인원)
        {
            int count = 0;
            for (const JobDef& def : jobs) count += def.starterName.empty() ? 0 : 1;
            return count;
        }

        // id → 번호. 없으면 -1
        int FindRegionIndex(const std::string& id) const { return FindIndexById(regions, id); }
        int FindEventIndex(const std::string& id) const { return FindIndexById(events, id); }
        int FindRelicIndex(const std::string& id) const { return FindIndexById(relics, id); }
        int FindCampStageIndex(const std::string& id) const { return FindIndexById(campStages, id); }
        int FindFacilityIndex(const std::string& id) const { return FindIndexById(facilities, id); }
        int FindEquipmentIndex(const std::string& id) const { return FindIndexById(equipment, id); }
        int FindLootIndex(const std::string& id) const { return FindIndexById(lootItems, id); }
        int FindRelationLevelIndex(const std::string& id) const { return FindIndexById(relationLevels, id); }

        // ── 칸의 아이템 번호 (ItemStack::item): 장비 = 장비 번호, 전리품 = kLootItemBase + 전리품 번호 ──
        bool IsEquipmentItem(int item) const { return item >= 0 && item < static_cast<int>(equipment.size()); }
        bool IsLootItem(int item) const
        {
            return item >= kLootItemBase && item < kLootItemBase + static_cast<int>(lootItems.size());
        }
        const LootItemDef& GetLootItem(int item) const { return lootItems[item - kLootItemBase]; }
        // 아이템 번호 ↔ 저장용 id (장비 id · 전리품 id는 겹치지 않게 짓는다). 없으면 "" / -1
        std::string ItemId(int item) const
        {
            if (IsEquipmentItem(item)) return equipment[item].id;
            if (IsLootItem(item)) return GetLootItem(item).id;
            return {};
        }
        // 하나 팔 때 받는 금화 (팔 수 없는 번호면 0)
        int ItemPrice(int item) const
        {
            if (IsEquipmentItem(item)) return equipment[item].sellPrice;
            if (IsLootItem(item)) return GetLootItem(item).price;
            return 0;
        }
        int FindItem(const std::string& id) const
        {
            if (const int e = FindEquipmentIndex(id); e >= 0) return e;
            if (const int l = FindLootIndex(id); l >= 0) return kLootItemBase + l;
            return -1;
        }
        int FindDialogueIndex(const std::string& id) const { return FindIndexById(dialogues, id); }
        int FindPerkIndex(const std::string& id) const { return FindIndexById(perks, id); }
        int FindTraitIndex(const std::string& id) const { return FindIndexById(traits, id); }
    };
}