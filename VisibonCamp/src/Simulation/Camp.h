#pragma once
// 캠프 : 게임 세계 전체 상태를 담당하는 코드.
// 모험가 목록, 지역 목록, 진행 중인 원정, 모험 일지를 가진다.
// 그리기&입력과는 무관! (main이 상태를 읽어서 그리도록 분리함!)

#include <string>
#include <vector>

#include "GameTime.h"
#include "GameData.h"

#include "Adventurer.h"
#include "Expedition.h"
#include "Events.h"


#include <nlohmann/json_fwd.hpp>

namespace vc::sim {
	class Camp {
	public:
		// 데이터로 초기화. 프로토타입인 지금은 레인저 1명으로 시작
		void Init(const GameData& data);

		//Resting 상태인 모험가를 원정 보냄. 실패 시 (이미 원정 중이거나, 체력이 없거나...) false 반환
		bool StartExpedition(int adventurerIndex, int regionIndex, TimeSec now);

		//시간을 현재 시간(now)까지 진행함. 끝난 원정이 있다면 귀환 처리한다.
		std::vector<int> Update(TimeSec now);

		//귀환한 모험가 전리품 정리. > 모험가는 Resting 상태로 돌린다.
		bool Collect(int adventurerIndex);

		const std::vector<Expedition>& GetExpeditions() const { return m_expeditions; }
		const Expedition* GetExpeditionFor(int adventurerIndex) const;
		int GetMaxExpeditions() const;   // 동시 원정 최대 수


		// 시설 관리
		bool Build(int facilityIndex);                 // 자원을 내고 짓는다. 이미 있거나 자원 부족이면 false
		bool IsBuilt(int facilityIndex) const;
		bool CanBuild(int facilityIndex) const;        // 아직 안 지었고 자원이 충분한가
		int GetFacilityBonus(FacilityEffect effect) const;   // 지은 시설들의 효과 합계
		TimeSec GetExpeditionDuration(int regionIndex) const; // 시설 효과가 반영된 실제 원정 시간
	

		//장비 관리
		bool CanCraft(int equipmentIndex) const;                 // 자원이 충분한가
		bool Craft(int equipmentIndex);                          // 만들어서 창고에
		bool Equip(int adventurerIndex, int equipmentIndex);     // 창고 > 장착 (끼던 것은 창고로)
		bool Unequip(int adventurerIndex, int slotIndex);        // 장착 > 창고
		int GetEquipmentStock(int equipmentIndex) const;         // 창고에 몇 개
		Stats GetEffectiveStats(int adventurerIndex) const;      // 기본 + 장비


		// ======== GETTER ========
		int GetAdventurerCount() const { return static_cast<int>(m_adventurers.size()); }
		const Adventurer& GetAdventurer(int index) const { return m_adventurers[index]; }
	
		const std::vector<std::string>& GetJournal() const { return m_journal; }
		const std::vector<EventResult>& GetLastResults() const { return m_lastResults; }
		const ResourceBag& GetInventory() const { return m_inventory; }
		
		int GetRegionCount() const { return static_cast<int>(m_data.regions.size()); }
		const Region& GetRegion(int index) const { return m_data.regions[index]; }

		const GameData& GetData() const { return m_data; } //직업 이름 출력용

		//파일 세이브
		nlohmann::json ToJson() const;
		//지역 목록은 세이브에 없으므로 반드시 초기화 뒤에 호출.
		//실패 시 상태를 변경하지 않고 false 값만 반환한다.
		bool LoadFromJson(const nlohmann::json& j);

		TimeSec GetLastSeenTime() const { return m_lastSeenTime; }

	private:
		GameData m_data;                          // 정의 데이터 사본. 데이터의 양이 작아 복사가 쌈. + 수명 주기 관리 용이함

		std::vector<Adventurer> m_adventurers;
		std::vector<std::string> m_journal;       // 모험 일지 벡터 선언
		std::vector<EventResult> m_lastResults; //원정 중 마지막 이벤트 결과(전리품 정산 용도)

		std::vector<bool> m_built;   // 시설별로 지었는가 (m_data.facilities와 같은 순서임.)

		ResourceBag m_inventory;     // 캠프 내의 보유 자원
		std::vector<int> m_equipmentStock;   // 장비별 창고 보유 수 

		TimeSec m_lastSeenTime = 0; //Update가 마지막으로 작동한 시각(세이브 시간)
		
		//아직 없는 직업의 시작 모험가를 목록 끝에 추가 (새 게임,옛 세이브 보충)
		void AddMissingStarters();

		void FinishExpedition(const Expedition& expedition);	// 원정 한 건의 귀환 처리
		std::vector<Expedition> m_expeditions;                 // 진행 중인 원정들
	};
}