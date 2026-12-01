#pragma once
// 캠프 : 게임 세계 전체 상태를 담당하는 코드.
// 모험가 목록, 지역 목록, 진행 중인 원정, 모험 일지를 가진다.
// 그리기&입력과는 무관! (main이 상태를 읽어서 그리도록 분리함!)

#include <optional>
#include <string>
#include <vector>

#include "Adventurer.h"
#include "Expedition.h"
#include "GameTime.h"
#include "Events.h"

namespace vc::sim {
	class Camp {
	public:
		//프로토타입용 모험가 1인, 지역 1개.
		void InitForPrototype(TimeSec regionDurationSec);

		//Resting 상태인 모험가를 원정 보냄. 실패 시 (이미 원정 중이거나, 체력이 없거나...) false 반환
		bool StartExpedition(int adventurerIndex, int regionIndex, TimeSec now);

		//시간을 현재 시간(now)까지 진행함. 끝난 원정이 있다면 귀환 처리한다.
		void Update(TimeSec now);

		//귀환한 모험가 전피품 정리. > 모험가는 Resting 상태로 돌린다.
		bool Collect(int adventurerIndex);


		int GetAdventurerCount() const { return static_cast<int>(m_adventurers.size()); }
		const Adventurer& GetAdventurer(int index) const { return m_adventurers[index]; }
		const std::optional<Expedition>& GetExpedition() const { return m_expedition; }
		const std::vector<std::string>& GetJournal() const { return m_journal; }
		const std::vector<EventResult>& GetLastResults() const { return m_lastResults; }

		const ResourceBag& GetInventory() const { return m_inventory; }
		const ResourceBag& GetPendingLoot() const { return m_pendingLoot; }

	private:
		std::vector<Adventurer> m_adventurers;
		std::vector<Region> m_regions;
		std::optional<Expedition> m_expedition;   // 동시에 가능한 원정의 최대 수
		std::vector<std::string> m_journal;       // 모험 일지 벡터 선언
		std::vector<EventResult> m_lastResults; //원정 중 마지막 이벤트 결과(전리품 정산 용도)

		ResourceBag m_inventory;     // 캠프 내의 보유 자원
		ResourceBag m_pendingLoot;   // 귀환했으나 아직 정리되지 않은 전리품
	};
}