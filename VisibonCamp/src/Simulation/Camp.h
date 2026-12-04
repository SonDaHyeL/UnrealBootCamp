#pragma once
// 캠프 : 게임 세계 전체 상태를 담당하는 코드.
// 모험가 목록, 지역 목록, 진행 중인 원정, 모험 일지를 가진다.
// 그리기&입력과는 무관! (main이 상태를 읽어서 그리도록 분리함!)

#include <string>
#include <vector>
#include <cstdint>

#include "GameTime.h"
#include "GameData.h"

#include "Adventurer.h"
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

	// 전설: 회차가 바뀌어도 남는 것
	struct LegacyState
	{
		int embers = 0;                   // 전설의 불씨 (쓸 수 있는 양)
		int legends = 0;                  // 전설로 남긴 횟수
		std::vector<int> perkLevels;      // 특전별 단계 (m_data.perks와 같은 순서)
		std::vector<std::string> tales;   // 지난 회차 한 줄 기록
		std::vector<int> relicCounts;     // 유물별 찾은 개수 (m_data.relics와 같은 순서) — 도감
	};

	class Camp {
	public:
		// 데이터로 초기화. 프로토타입인 지금은 레인저 1명으로 시작
		void Init(const GameData& data);

		static constexpr int kMaxPartySize = 4;   // 기획서: 파티 1~4명

		// 쉬고 있는 모험가들을 파티로 보낸다 (첫 번째 = 리더)
		bool StartExpedition(const std::vector<int>& party, int regionIndex, TimeSec now);

		//시간을 현재 시간(now)까지 진행함. 끝난 원정이 있다면 귀환 처리한다.
		std::vector<int> Update(TimeSec now);

		//귀환한 모험가 전리품 정리. > 모험가는 Resting 상태로 돌린다.
		bool Collect(int adventurerIndex);

		const std::vector<Expedition>& GetExpeditions() const { return m_expeditions; }
		const Expedition* GetExpeditionFor(int adventurerIndex) const;
		int GetMaxExpeditions() const;   // 동시 원정 최대 수

		int GetFatiguePenalty(int adventurerIndex) const;   // 피로 때문에 깎이는 능력치


		// 시설 관리
		bool Build(int facilityIndex);                 // 자원을 내고 짓는다. 이미 있거나 자원 부족이면 false
		bool IsBuilt(int facilityIndex) const;
		bool CanBuild(int facilityIndex) const;        // 아직 안 지었고 자원이 충분한가
		int GetFacilityBonus(FacilityEffect effect) const;   // 지은 시설들의 효과 합계
		TimeSec GetExpeditionDuration(int regionIndex) const; // 시설 효과가 반영된 실제 원정 시간
	
		// 캠프 단계
		int GetCampStage() const { return m_stage; }       // 0 = 모닥불
		bool CanUpgradeCamp() const;                       // 다음 단계가 있고 자원이 충분한가
		bool UpgradeCamp();
		bool IsFacilityUnlocked(int facilityIndex) const;  // 지금 단계에서 지을 수 있는 시설인가

		bool IsRegionUnlocked(int regionIndex) const;
		int GetRegionClears(int regionIndex) const;   // 그 지역을 완주한 횟수

		//장비 관리
		bool CanCraft(int equipmentIndex) const;                 // 자원이 충분한가
		bool Craft(int equipmentIndex);                          // 만들어서 창고에
		bool Equip(int adventurerIndex, int equipmentIndex);     // 창고 > 장착 (끼던 것은 창고로)
		bool Unequip(int adventurerIndex, int slotIndex);        // 장착 > 창고
		int GetEquipmentStock(int equipmentIndex) const;         // 창고에 몇 개
		Stats GetEffectiveStats(int adventurerIndex) const;      // 기본 + 장비

		// 관계
		int GetAffinity(int a, int b) const;                      // 두 사람의 친밀도
		int GetRelationLevel(int a, int b) const;                 // relationLevels의 번호
		int GetPartyBonus(const std::vector<int>& party) const;   // 파티에서 가장 높은 관계 보너스

		// 모닥불 대화
		// 이 두 사람이 지금 할 수 있는 대화 중 하나 (덜 본 것 우선, random으로 고름). 없으면 -1
		int PickDialogue(int a, int b, std::uint32_t random) const;
		std::vector<TalkLine> BuildDialogue(int dialogueIndex, int a, int b) const;   // 이름 · 조사 채우기
		void RecordDialogue(int dialogueIndex, int a, int b);                         // 본 횟수 + 일지

		// ======== GETTER ========
		int GetAdventurerCount() const { return static_cast<int>(m_adventurers.size()); }
		const Adventurer& GetAdventurer(int index) const { return m_adventurers[index]; }
	
		const std::vector<std::string>& GetJournal() const { return m_journal; }
		const ResourceBag& GetInventory() const { return m_inventory; }
		
		int GetRegionCount() const { return static_cast<int>(m_data.regions.size()); }
		const Region& GetRegion(int index) const { return m_data.regions[index]; }

		const GameData& GetData() const { return m_data; } //직업 이름 출력용

		// 상태가 바뀌었는가 (저장이 필요한가). 확인하면서 표시를 지운다
		bool ConsumeDirty() { const bool dirty = m_dirty; m_dirty = false; return dirty; }

		//파일 세이브
		nlohmann::json ToJson() const;
		//지역 목록은 세이브에 없으므로 반드시 초기화 뒤에 호출.
		//실패 시 상태를 변경하지 않고 false 값만 반환한다.
		bool LoadFromJson(const nlohmann::json& j);

		TimeSec GetLastSeenTime() const { return m_lastSeenTime; }

		bool IsBossDefeated() const { return m_bossDefeated; }

		// ── 엔딩 · 전설 ──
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

	private:
		GameData m_data;  // 정의 데이터 사본. 데이터의 양이 작아 복사가 쌈. + 수명 주기 관리 용이함
		
		// 번호 검사 도우미 (같은 검사가 여러 곳에 복사돼 있던 것을 한 곳으로)
		bool IsValidAdventurer(int i) const { return i >= 0 && i < static_cast<int>(m_adventurers.size()); }
		bool IsValidRegion(int i) const { return i >= 0 && i < static_cast<int>(m_data.regions.size()); }
		bool IsValidFacility(int i) const { return i >= 0 && i < static_cast<int>(m_data.facilities.size()); }
		bool IsValidEquipment(int i) const { return i >= 0 && i < static_cast<int>(m_data.equipment.size()); }

		void RecoverOverTime(TimeSec now, TimeSec elapsed);   // 피로 회복 · 부상 회복
		void AddJournal(std::string line);   // 일지 한 줄 추가 (+ 오래된 줄 정리 + dirty 표시)
		void SortExpeditions();              // 귀환 시각 순서로 정렬 (추가·불러오기 때만)

		bool m_dirty = false;                // 저장이 필요한 변화가 있었나
		bool m_bossDefeated = false;   // 최종 보스를 쓰러뜨렸나 (4-4 엔딩의 조건)

		void ResetRun();          // 회차 데이터만 처음으로 (Init · BecomeLegend가 같이 쓴다)
		int GetStartGold() const; // 특전: 새 회차 시작 금화
		bool IsValidPerk(int i) const { return i >= 0 && i < static_cast<int>(m_data.perks.size()); }

		LegacyState m_legacy;            // ※ ResetRun이 건드리지 않는다
		bool m_endingPending = false;    // 용을 처음 쓰러뜨렸고 아직 선택 전
		int m_expeditionCount = 0;       // 이번 회차에 떠난 원정 수 (회상용)
		std::string m_bossSlayers;       // 용을 쓰러뜨린 파티 이름 (회상용)

		std::vector<Adventurer> m_adventurers;
		std::vector<std::string> m_journal;       // 모험 일지 벡터 선언

		std::vector<bool> m_built;   // 시설별로 지었는가 (m_data.facilities와 같은 순서임.)

		ResourceBag m_inventory;     // 캠프 내의 보유 자원
		std::vector<int> m_equipmentStock;   // 장비별 창고 보유 수 

		TimeSec m_lastSeenTime = 0; //Update가 마지막으로 작동한 시각(세이브 시간)
		
		//아직 없는 직업의 시작 모험가를 목록 끝에 추가 (새 게임,옛 세이브 보충)
		void AddMissingStarters();
		
		
		std::vector<bool> UnlockSnapshot() const;                    // 지금 열린 지역들
		void AnnounceNewUnlocks(const std::vector<bool>& before);    // 새로 열린 지역을 일지에

		std::vector<int> m_regionClears;   // 지역별 완주 횟수 (m_data.regions와 같은 순서)

		void FinishExpedition(const Expedition& expedition);	// 원정 한 건의 귀환 처리
		std::vector<Expedition> m_expeditions;                 // 진행 중인 원정들
		std::string JoinNames(const std::vector<int>& members) const;   // "다인, 브람"
		int m_stage = 0; //캠프 단계
		
		// 관계성 관리 및 대화
		void ResizeAffinity();                         // 모험가 수에 맞춰 표를 0으로 만든다 (Init · Load)
		void SetAffinity(int a, int b, int value);     // 양쪽 칸을 같이 쓴다 (대칭)
		void AddAffinity(int a, int b, int amount);    // + 단계가 오르면 일지

		std::vector<int> m_affinity;   // n×n 대칭 표: [a * n + b]

		bool IsDialogueEligible(int dialogueIndex, int a, int b) const;
		std::string JobIdOf(int adventurerIndex) const;                       // "warrior" 등
		int ResolveSpeaker(const std::string& who, int a, int b) const;       // "A" / "B" / 직업 id → 모험가 번호
		std::string FillDialogueTokens(const DialogueDef& def, const std::string& text, int a, int b) const;

		std::vector<int> m_dialogueSeen;   // 대화별 본 횟수 (m_data.dialogues와 같은 순서)

	};
}