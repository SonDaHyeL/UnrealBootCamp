#pragma once
// 캠프 : 게임 세계 전체 상태를 담당하는 코드.
// 모험가 · 진행 중인 원정 · 시설 · 장비 · 관계 · 모험 일지 · 전설을 가진다.
// 그리기 · 입력과는 무관! (Game이 상태를 읽어 Presentation에 넘기고, 행동은 PanelAction으로 돌려받는다)

#include <string>
#include <vector>
#include <cstdint>
#include <functional>

#include "GameTime.h"
#include "GameData.h"

#include "Adventurer.h"
#include "Item.h"
#include "Expedition.h"
#include "Events.h"

#include <nlohmann/json_fwd.hpp>

namespace vc::sim {
	// 완성된 대사 한 줄 (누가 · 무엇을). 이름과 조사가 이미 채워져 있다
	struct TalkLine
	{
		int speaker = -1;   // 모험가 번호
		std::string text;
	};

	// 원정에서 우연히 만난 사람 (무료). 일지 옆 알림창에서 영입하거나 지나친다
	//  asked = true : 상대가 "같이 가자"고 했다 → 받아들이면 반드시 합류
	//  asked = false: 우리가 영입을 시도한다 → chancePercent 확률 (리더의 성격에 따라 +/-)
	struct Wanderer
	{
		Adventurer person;
		TimeSec leaveAt = 0;   // 이때까지 정하지 않으면 떠난다
		std::string metAt;     // 만난 곳 (지역 이름)
		bool asked = false;
		int chancePercent = 100;      // 영입 성공 확률 (asked면 100)
		std::string leaderName;       // 그때 원정 리더 (알림창 · 일지용)
		int leaderBonus = 0;          // 리더 성격으로 붙은 확률 (알림창에 따로 보여 준다)
		std::uint64_t seed = 0;       // 영입 판정 (다시 불러와도 결과가 같게)
	};

	// 두 사람 사이 (n×n 표의 한 칸)
	struct PairRelation
	{
		int value = 0;         // 친밀도 (음수 = 사이가 나쁨)
		TimeSec lastAt = 0;    // 마지막으로 친밀도가 바뀐 시각 (오래 아무 일 없으면 0 쪽으로 돌아간다)
	};

	// 파티 안의 관계가 원정에 주는 효과
	struct PartyMood
	{
		int rollBonus = 0;        // 좋은 관계 중 최고 + 나쁜 관계 중 최저
		int fatiguePercent = 0;   // 나쁜 관계 중 가장 큰 피로 +%
		int worstA = -1;          // 가장 사이가 나쁜 두 사람 (없으면 -1)
		int worstB = -1;
	};

	enum class InviteResult { Joined, Refused, Failed };   // 합류 · 거절당함 · 할 수 없음 (자리 없음 등)

	// 모험가와 작별할 수 없는 까닭 (None = 할 수 있다)
	enum class FarewellBlock { None, Away, UnsortedLoot, Contracted, LastMember, StorageFull };

	// 전설: 회차가 바뀌어도 남는 것
	struct LegacyState
	{
		int embers = 0;                   // 전설의 불씨 (쓸 수 있는 양)
		int legends = 0;                  // 전설로 남긴 횟수
		std::vector<int> perkLevels;      // 특전별 단계 (m_data.perks와 같은 순서)
		std::vector<std::string> tales;   // 지난 회차 한 줄 기록
		std::vector<int> relicCounts;     // 유물별 찾은 개수 (m_data.relics와 같은 순서) — 도감
	};

	// 세이브 불러오기 결과
	enum class SaveLoadResult {
		Loaded,     // 읽었다
		Outdated,   // 지원하지 않는 옛 형식 (옮겨 읽지 않는다 → 새 게임으로)
		Failed,     // 깨졌거나 더 새로운 버전 (상태는 그대로)
	};

	class Camp {
	public:
		// 데이터로 초기화 (새 게임: 직업마다 시작 모험가 1명씩)
		void Init(const GameData& data);

		// ── 원정 ──
		// 쉬고 있는 모험가들을 파티로 보낸다 (첫 번째 = 리더)
		bool StartExpedition(const std::vector<int>& party, int regionIndex, TimeSec now);
		// 시간을 현재 시간(now)까지 진행함. 끝난 원정이 있다면 귀환 처리하고, 돌아온 모험가 번호를 돌려준다
		std::vector<int> Update(TimeSec now);
		// 귀환한 모험가 전리품 정리 → 모험가는 Resting 상태로
		bool Collect(int adventurerIndex);

		const std::vector<Expedition>& GetExpeditions() const { return m_expeditions; }
		const Expedition* GetExpeditionFor(int adventurerIndex) const;
		int GetMaxExpeditions() const;                         // 동시 원정 최대 수
		TimeSec GetExpeditionDuration(int regionIndex) const;  // 시설 효과가 반영된 실제 원정 시간
		int GetFatiguePenalty(int adventurerIndex) const;      // 피로 때문에 깎이는 능력치

		// ── 지역 해금 ──
		bool IsRegionUnlocked(int regionIndex) const;
		int GetRegionClears(int regionIndex) const;   // 그 지역을 완주한 횟수

		// ── 시설 · 캠프 단계 ──
		bool Build(int facilityIndex);                       // 자원을 내고 짓는다. 이미 있거나 자원 부족이면 false
		bool IsBuilt(int facilityIndex) const;
		bool CanBuild(int facilityIndex) const;              // 아직 안 지었고 자원이 충분한가
		bool IsFacilityUnlocked(int facilityIndex) const;    // 지금 단계에서 지을 수 있는 시설인가
		int GetFacilityBonus(FacilityEffect effect) const;   // 지은 시설 + 전설 특전의 효과 합계

		// 업그레이드: 단계 1 = 막 지음, 최고 = 1 + upgrades 수. 안 지었으면 0
		int GetFacilityLevel(int facilityIndex) const;
		int GetFacilityMaxLevel(int facilityIndex) const;
		int GetFacilityValue(int facilityIndex) const;                       // 지금 단계의 효과 값
		const std::string& GetFacilityLevelText(int facilityIndex, int level) const;   // 그 단계의 효과 설명
		const FacilityLevelDef* GetNextFacilityLevel(int facilityIndex) const;          // 다음 단계 (없으면 nullptr)
		bool CanUpgradeFacility(int facilityIndex) const;    // 지었고, 다음 단계가 있고, 캠프 단계 · 자원이 되나
		bool UpgradeFacility(int facilityIndex);

		int GetCampStage() const { return m_stage; }         // CampStage::Campfire = 0
		bool CanUpgradeCamp() const;                         // 다음 단계가 있고 자원이 충분한가
		bool UpgradeCamp();

		// ── 장비 ──
		bool CanCraft(int equipmentIndex) const;                 // 자원 · 전리품 재료가 충분하고 창고에 자리가 있는가
		bool HasCraftItems(int equipmentIndex) const;            // 전리품 재료가 창고에 다 있는가
		bool SellItem(const SlotRef& from, int count = 0);       // 창고 · 가방의 장비 · 전리품을 팔아 금화로 (count 0 = 칸 전부)
		bool Craft(int equipmentIndex);                          // 만들어서 창고에
		bool Equip(int adventurerIndex, int equipmentIndex);     // 창고 → 장착 (끼던 것은 창고로). 내부에서 MoveItem
		bool Unequip(int adventurerIndex, int slotIndex);        // 장착 → 창고. 내부에서 MoveItem
		int GetStorageCount(int item) const;                     // 창고에 이 칸 아이템(장비 · 전리품)이 몇 개 (모든 칸 합계)
		Stats GetEffectiveStats(int adventurerIndex) const;      // 기본 + 장비 + 특성 (0 아래로는 안 내려감)

		// ── 특성 ──
		bool HasTrait(int adventurerIndex, int traitIndex) const;
		// 무작위 특성 1~maxTraits개 (서로 충돌하는 특성은 같이 안 나온다). 새 모험가 · 모집용
		std::vector<int> RollTraits(std::uint64_t seed) const;

		// ── 아이템 칸 (창고 · 가방 · 장착) ──
		// from 칸의 아이템을 to 칸으로. count <= 0이면 전부 (장착 칸으로는 항상 1개).
		// 빈 칸 = 옮김, 같은 종류 = 합침(넘치는 만큼은 남음), 다른 종류 = 서로 바꿈(통째로 옮길 때만)
		bool MoveItem(const SlotRef& from, const SlotRef& to, int count = 0);
		bool CanMoveItem(const SlotRef& from, const SlotRef& to, int count = 0) const;   // 드래그 대상 표시용
		ItemStack GetSlot(const SlotRef& ref) const;             // 칸 내용 (잘못된 주소면 빈 칸)
		const std::vector<ItemStack>& GetStorage() const { return m_storage; }
		int GetStoragePageCount() const;   // 창고 쪽 수 (한 쪽 = kStorageSlotCount칸, 창고 시설 단계로 늘어난다)
		// 창고 정리: 같은 장비끼리 합치고 (칸마다 kMaxStack까지) 앞 칸부터 무기 → 방어구 → 장신구, 등급 높은 순으로
		void SortStorage();
		int StashBagSlot(int adventurerIndex, int bagSlot);   // 가방 칸 하나를 창고로 (들어가는 만큼). 옮긴 개수

		// ── 모집 ──
		// 캠프를 찾아온 후보들 (Update가 refreshSec마다 새 얼굴로 바꾼다)
		const std::vector<Adventurer>& GetCandidates() const { return m_candidates; }
		TimeSec GetCandidatesRefreshAt() const { return m_candidatesRefreshAt; }   // 다음에 후보가 바뀌는 시각
		int GetAdventurerCapacity() const;          // 지금 캠프 단계의 인원 한도 (정식 동료만 센다)
		int GetMemberCount() const;                 // 정식 동료 수 (용병 제외)
		bool HasRoom() const { return GetMemberCount() < GetAdventurerCapacity(); }
		int GetHireCost() const;                    // 다음 한 명 고용 비용 (금화)
		bool CanHire(int candidateIndex) const;     // 자리가 있고 금화가 충분한가
		bool Hire(int candidateIndex);              // 후보 → 모험가 (목록 끝에 추가)
		bool HasRecruitNews() const { return m_recruitNews; }   // 모집 목록이 저절로 바뀌었는데 아직 안 봤다 (게시판 느낌표)
		void ClearRecruitNews() { if (m_recruitNews) { m_recruitNews = false; m_dirty = true; } }
		int GetRerollCost() const;                  // 다시 찾기 금화 (누를 때마다 1.5배, 새 얼굴이 오면 처음 값)
		bool CanRerollCandidates() const;
		bool RerollCandidates(TimeSec now);         // 금화를 내고 지금 바로 새 후보

		// 원정에서 만난 사람 (무료, 자리만 있으면). 영입하기 = 확률 판정 (같이 가자고 했으면 100%)
		const std::vector<Wanderer>& GetWanderers() const { return m_wanderers; }
		bool CanAcceptWanderer(int wandererIndex) const;
		InviteResult AcceptWanderer(int wandererIndex);
		bool DismissWanderer(int wandererIndex);        // 지나치기

		// ── 작별 ── 캠프에 있는 모험가를 떠나보낸다. 장비 · 가방의 짐은 창고로, 관계는 사라진다
		FarewellBlock GetFarewellBlock(int adventurerIndex) const;
		bool Farewell(int adventurerIndex);

		// ── 용병 ── (모험가 목록 안에 mercenary = true로 들어 있다)
		int GetMercenaryFee() const;                    // 원정 1회 계약금
		bool CanContract(int adventurerIndex) const;    // 쉬고 있는 · 계약 전 용병 + 금화
		bool Contract(int adventurerIndex);
		bool IsBonded(int adventurerIndex) const;       // 정식 동료 누군가와 bondLevel 이상 사이인가
		bool CanEnlist(int adventurerIndex) const;      // 정식 영입: 용병 + 유대 + 자리 + 금화(고용 비용)
		bool Enlist(int adventurerIndex);
		// (떠난 용병 · 작별로 목록에서 빠진 사람은 따로 알리지 않는다: 화면 · 패널이 모험가 id로 스스로 맞춘다)

		// ── 관계 ── (CampRelations.cpp)
		int GetAffinity(int a, int b) const;                     // 두 사람의 친밀도 (음수 가능)
		int GetRelationLevel(int a, int b) const;                 // relationLevels의 번호
		PartyMood GetPartyMood(const std::vector<int>& party) const;
		int GetCompatibility(int a, int b) const;                 // 성격 궁합 (특성끼리, 확률 % 단위. 음수 = 부딪힘)
		int GetGoodChance(int a, int b, int situation = 0) const; // 두 사람 사이가 좋은 쪽으로 흘러갈 확률 %

		// ── 모닥불 대화 ── (CampRelations.cpp)
		// 이 두 사람이 지금 할 수 있는 대화 중 하나. random으로 분위기(좋음/다툼)를 정하고, 덜 본 것 우선. 없으면 -1
		int PickDialogue(int a, int b, std::uint32_t random) const;
		std::vector<TalkLine> BuildDialogue(int dialogueIndex, int a, int b) const;   // 이름 · 조사 채우기
		// 본 횟수 + 일지 + (talkChangePercent 확률로) 대화 분위기대로 친밀도 ±1
		void RecordDialogue(int dialogueIndex, int a, int b, std::uint32_t random);

		// ── 혼잣말 ──
		// 이 사람이 지금 할 수 있는 혼잣말 중 하나 (덜 한 것 우선). canWalk = false면 장소가 정해진 것은 빼고. 없으면 -1
		int PickMonologue(int adventurerIndex, bool canWalk, std::uint32_t random) const;
		// 그 장소에서 하는 혼잣말만 (모험가를 끌어다 놓았을 때). facility >= 0 = 그 시설, -1 = 모닥불. 없으면 -1
		int PickMonologueAt(int adventurerIndex, int facility, std::uint32_t random) const;
		std::string BuildMonologue(int monologueIndex, int adventurerIndex) const;   // {name} 채우기
		void RecordMonologue(int monologueIndex);                                    // 한 횟수 (저장 안 함, 일지에도 안 남김)

		// ── 엔딩 · 전설 ──
		bool IsBossDefeated() const { return m_bossDefeated; }
		bool IsEndingPending() const { return m_endingPending; }   // 엔딩 화면을 띄워야 하나
		void ContinueAfterEnding();                                // "계속 키우기"
		std::vector<std::string> BuildReminiscence() const;        // 회상 문장들
		int GetLegendEmbers() const;                               // 지금 전설로 남기면 받을 불씨
		bool BecomeLegend();                                       // "전설로 남기기": 회차 초기화 (전설은 남김)

		const LegacyState& GetLegacy() const { return m_legacy; }
		int GetPerkLevel(int perkIndex) const;
		int GetPerkCost(int perkIndex) const;                      // 다음 단계 비용 (최고 단계면 0)
		bool CanBuyPerk(int perkIndex) const;
		bool BuyPerk(int perkIndex);

		// ── 유물 도감 (전설과 함께 회차가 바뀌어도 남는다) ──
		int GetRelicCount(int relicIndex) const;   // 찾은 개수 (0 = 아직)
		int GetRelicsFound() const;                // 도감에 등록된 종류 수

		// ── 개발자 도구 (시연 · 테스트용, CampDev.cpp) ──
		// 기다리지 않고 상태를 바꾼다. 비용 · 조건을 무시하므로 게임 UI에서는 부르지 않는다
		void DevSkipTime(TimeSec seconds);          // 그만큼 시간이 흐른 것으로 (저장된 시각들을 앞당긴다. 다음 Update가 처리)
		void DevFinishExpeditions();                // 진행 중인 원정을 모두 지금 돌아오게 (다음 Update에서 귀환)
		void DevSetCampStage(int stage);            // 캠프 단계를 바로 바꾼다 (범위 밖이면 끝으로 맞춤)
		void DevUnlockAllRegions();                 // 모든 지역을 연다 (필요한 캠프 단계로 올리고, 앞 지역 완주 횟수를 채운다)
		void DevAddResources(const ResourceBag& bag);
		void DevRestAll();                          // 모두 피로 0 · 부상 회복
		void DevRefreshCandidates();                // 모집 후보를 지금 새로 (비용 없이)
		void DevSpawnMercenary();                   // 용병을 지금 부른다 (이미 와 있으면 안 온다)
		void DevBuildAllFacilities();               // 지금 단계에서 열린 시설을 모두 무료로 짓는다
		void DevMaxFacilities();                    // 지은 시설을 모두 최고 단계로
		void DevTriggerEnding();                    // 용을 쓰러뜨린 것으로 → 엔딩 화면
		void DevAddEmbers(int amount);              // 전설의 불씨
		void DevResetGame();                        // 완전히 새 게임 (전설 · 도감까지 비운다 = 처음 켠 것과 같다)

		// ── 읽기 ──
		int GetAdventurerCount() const { return static_cast<int>(m_adventurers.size()); }
		const Adventurer& GetAdventurer(int index) const { return m_adventurers[index]; }
		// 고유 id ↔ 목록 번호. 목록 번호는 누가 빠지면 당겨지니, 프레임을 넘어 기억할 땐 id로
		int FindAdventurer(AdventurerId id) const;            // 지금 목록 번호 (떠났거나 kNoAdventurer면 -1)
		AdventurerId GetAdventurerId(int index) const;        // 범위 밖이면 kNoAdventurer
		int GetRegionCount() const { return static_cast<int>(m_data.regions.size()); }
		const Region& GetRegion(int index) const { return m_data.regions[index]; }
		const std::vector<std::string>& GetJournal() const { return m_journal; }
		// 켜진 뒤 지금까지 일지에 쓴 줄 수 (앞줄이 지워져도 줄지 않는다 → "안 읽은 줄" 세기용, 저장 안 함)
		std::uint64_t GetJournalTotal() const { return m_journalTotal; }
		const ResourceBag& GetInventory() const { return m_inventory; }
		const GameData& GetData() const { return m_data; }

		// ── 저장 ──
		// 상태가 바뀌었는가 (저장이 필요한가). 확인하면서 표시를 지운다
		bool ConsumeDirty() { const bool dirty = m_dirty; m_dirty = false; return dirty; }
		nlohmann::json ToJson() const;
		// 정의 데이터는 세이브에 없으므로 반드시 Init 뒤에 호출. Loaded가 아니면 상태를 바꾸지 않는다
		SaveLoadResult LoadFromJson(const nlohmann::json& j);
		TimeSec GetLastSeenTime() const { return m_lastSeenTime; }

	private:
		// ── 도우미 ──
		// 혼잣말 고르기 공통: allowed가 true인 것 중 이 사람(직업 · 특성)이 할 수 있고 덜 한 것
		int PickMonologueWhere(int adventurerIndex, std::uint32_t random,
			const std::function<bool(const MonologueDef&)>& allowed) const;
		bool IsValidAdventurer(int i) const { return i >= 0 && i < static_cast<int>(m_adventurers.size()); }
		bool IsValidRegion(int i) const { return i >= 0 && i < static_cast<int>(m_data.regions.size()); }
		bool IsValidFacility(int i) const { return i >= 0 && i < static_cast<int>(m_data.facilities.size()); }
		bool IsValidEquipment(int i) const { return i >= 0 && i < static_cast<int>(m_data.equipment.size()); }
		bool IsValidPerk(int i) const { return i >= 0 && i < static_cast<int>(m_data.perks.size()); }

		// 아이템 칸 도우미
		bool IsValidSlot(const SlotRef& ref) const;                    // 주소가 맞는가
		bool IsSlotLocked(const SlotRef& ref) const;                   // 원정 중인 모험가의 칸
		bool FitsSlot(const SlotRef& ref, const ItemStack& stack) const;   // 이 내용이 이 칸에 들어갈 수 있나
		void SetSlot(const SlotRef& ref, const ItemStack& stack);
		// 이동 결과 계산 (바꾸지 않음). 가능하면 true + 두 칸의 새 내용
		bool PlanMove(const SlotRef& from, const SlotRef& to, int count, ItemStack& outFrom, ItemStack& outTo) const;
		int FindStorageSlotFor(int item) const;                        // 같은 종류의 덜 찬 칸 → 없으면 빈 칸 → 없으면 -1
		void RemoveFromStorage(int item, int count);                   // 창고에서 count개를 꺼내 없앤다 (덜 찬 칸부터)
		void FindLootItems(const Expedition& expedition, const std::vector<EventResult>& results, int carrier);

		void ResetRun();                                       // 회차 데이터만 처음으로 (Init · BecomeLegend가 같이 쓴다)
		void AddStarter();                                     // 새 게임: 시작 직업 중 하나로 한 명
		void AddMember(Adventurer adventurer);                 // 정식 동료로 목록 끝에 (고용 · 따라온 사람 맞이)
		AdventurerId IssueAdventurerId();                      // 캠프에 들어오는 사람에게 줄 새 id
		std::string DescribePerson(const Adventurer& a) const; // "전사 · 용감한, 책벌레" (일지용)
		std::vector<std::string> UsedNames() const;            // 모험가 · 후보 · 따라온 사람 이름 (새 얼굴 이름이 안 겹치게)
		void SpawnMercenary(TimeSec now);                      // 용병 한 명이 캠프에 찾아온다
		void ScheduleNextMercenary(TimeSec now);
		void CheckDepartures(TimeSec now);                     // 시간이 다 된 용병 · 따라온 사람이 떠난다
		void RemoveAdventurer(int index);                      // 목록에서 빼고 관계 · 원정 번호를 당긴다
		int GetStartGold() const;                              // 특전: 새 회차 시작 금화
		void AddJournal(std::string line);                     // 일지 한 줄 추가 (+ 오래된 줄 정리 + dirty 표시)
		std::string JoinNames(const std::vector<int>& members) const;   // "다인, 브람"

		void SortExpeditions();                                // 귀환 시각 순서로 정렬 (추가 · 불러오기 때만)
		void FinishExpedition(const Expedition& expedition);   // 원정 한 건의 귀환 처리
		void RecoverOverTime(TimeSec now, TimeSec elapsed);    // 피로 회복 · 부상 회복
		// 저장된 모든 시각을 delta초만큼 옮긴다 (시계가 뒤로 갔을 때, delta < 0). 많이 갔으면 일지에 한 줄
		void ShiftTimes(TimeSec delta, bool announce = true);   // announce = false: 일지에 안 남김 (개발자 도구)

		std::vector<bool> UnlockSnapshot() const;                    // 지금 열린 지역들
		void AnnounceNewUnlocks(const std::vector<bool>& before);    // 새로 열린 지역을 일지에

		void RefreshCandidates(TimeSec now);           // 후보를 새로 뽑고 다음 교체 시각을 정한다
		Adventurer MakeCandidate(std::uint64_t seed, const std::vector<std::string>& usedNames) const;

		// 관계 표 (CampRelations.cpp)
		void ResizeAffinity();                         // 모험가 수에 맞춰 표를 0으로 만든다 (Init · Load)
		void GrowAffinity();                           // 모험가가 늘었을 때: 기존 값은 그대로, 새 칸만 0
		void RemoveAffinityOf(int index);              // 떠난 사람의 행 · 열을 뺀다
		void SetRelation(int a, int b, PairRelation relation);   // 양쪽 칸을 같이 쓴다 (대칭)
		void AddAffinity(int a, int b, int amount, TimeSec now); // 범위 안으로 + 단계가 바뀌면 일지
		// "좋을 확률" 판정 한 번 → +1 / -1 (bigPercent 확률로 ±2)
		int RollAffinityChange(int a, int b, int situation, int bigPercent, std::uint64_t random) const;
		void ApplyExpeditionRelations(const Expedition& expedition, bool retreated, int fails);   // 귀환: 쌍마다 판정
		void UpdateRelations(TimeSec now);             // 일상 판정 · 멀어짐 (dailyIntervalSec마다, 오프라인 포함)
		void DailyRelationTick(TimeSec at);

		int GetTraitFatiguePercent(int adventurerIndex) const;   // 특성들의 피로 +/-% 합

		bool IsDialogueEligible(int dialogueIndex, int a, int b) const;
		// 대화의 특성 조건에 맞게 A · B 순서를 맞춘다 (필요하면 바꿈). 어느 순서로도 안 맞으면 false
		bool OrderForDialogue(const DialogueDef& def, int& a, int& b) const;
		std::string JobIdOf(int adventurerIndex) const;                       // "warrior" 등
		int ResolveSpeaker(const std::string& who, int a, int b) const;       // "A" / "B" / 직업 id → 모험가 번호
		std::string FillDialogueTokens(const DialogueDef& def, const std::string& text, int a, int b) const;

		// ── 정의 데이터 ──
		GameData m_data;   // 사본. 데이터의 양이 작아 복사가 싸고, 수명 관리가 쉽다

		// ── 회차 상태 (ResetRun이 처음으로 돌린다) ──
		std::vector<Adventurer> m_adventurers;
		AdventurerId m_nextAdventurerId = 1;     // 다음에 줄 id (회차마다 1부터)
		std::vector<Expedition> m_expeditions;   // 진행 중인 원정들 (귀환 시각 순)
		std::vector<std::string> m_journal;
		std::uint64_t m_journalTotal = 0;        // 지금까지 쓴 줄 수 (회차가 바뀌어도 계속 센다)
		ResourceBag m_inventory;               // 캠프 창고의 자원
		std::vector<ItemStack> m_storage;        // 캠프 창고 칸 (kStorageSlotCount × 쪽 수)
		void FitStorageSize();                   // 시설 단계에 맞춰 창고 칸을 늘린다
		std::vector<bool> m_built;               // 시설별로 지었는가 (m_data.facilities와 같은 순서)
		std::vector<int> m_upgrades;             // 시설별로 업그레이드한 횟수 (0 = 막 지은 1단계)
		std::vector<int> m_regionClears;         // 지역별 완주 횟수 (m_data.regions와 같은 순서)
		std::vector<PairRelation> m_affinity;    // n×n 대칭 표: [a * n + b]
		TimeSec m_nextRelationTickAt = 0;        // 다음 일상 판정 시각 (0 = 첫 Update에서 정한다)
		std::vector<int> m_dialogueSeen;         // 대화별 본 횟수 (m_data.dialogues와 같은 순서)
		std::vector<int> m_monologueSeen;        // 혼잣말별 한 횟수 (m_data.monologues와 같은 순서, 저장 안 함)
		int m_stage = 0;                         // 캠프 단계
		std::vector<Adventurer> m_candidates;    // 모집 후보
		TimeSec m_candidatesRefreshAt = 0;       // 다음 후보 교체 시각 (0 = 아직 안 뽑음 → 다음 Update에서)
		int m_rerollCount = 0;                   // 이번 교체 주기에 [다른 사람 찾기]를 누른 횟수
		bool m_recruitNews = false;              // 새 얼굴 · 용병이 오가서 모집 목록이 바뀌었다 (모집 쪽지를 열면 꺼진다)
		std::vector<Wanderer> m_wanderers;       // 원정에서 따라온 사람들
		TimeSec m_nextMercenaryAt = 0;           // 다음 용병이 찾아오는 시각 (0 = 아직 안 정함)

		bool m_bossDefeated = false;    // 최종 보스를 쓰러뜨렸나
		bool m_endingPending = false;   // 용을 처음 쓰러뜨렸고 아직 선택 전
		int m_expeditionCount = 0;      // 이번 회차에 떠난 원정 수 (회상용)
		std::string m_bossSlayers;      // 용을 쓰러뜨린 파티 이름 (회상용)

		TimeSec m_lastSeenTime = 0;     // Update가 마지막으로 작동한 시각 (세이브 시간)
		bool m_dirty = false;           // 저장이 필요한 변화가 있었나

		// ── 회차를 넘어 남는 것 (ResetRun이 건드리지 않는다) ──
		LegacyState m_legacy;
	};
}
