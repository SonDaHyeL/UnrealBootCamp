#pragma once

//원정과 지역 관리
#include <cstdint>
#include <string>
#include <array>
#include <vector>

#include "GameTime.h"
#include "Inventory.h"
#include "Adventurer.h"

namespace vc::sim {
	constexpr int kMaxPartySize = 4;   // 기획서: 파티 1~4명

	struct Region {
		std::string id; //지역 아이디. 세이브 및 이벤트 발생 연결에 쓴다.
		std::string name; //지역 이름. 일지에 직접적으로 출력된다.
		TimeSec durationSec = 0; //원정 시 소모 시간

		int difficulty = 5; //이벤트 판정 기본 목표 값
		
		//이벤트 횟수 범위(원정 1회장 3~6회) 
		int minEvents = 3; 
		int maxEvents = 6; 

		//지역 특산물 재료 지정
		Resource specialty = Resource::Wood;
		int baseGold = 5; //성공 실패 여부와 무관하게 기본적으로 받을 수 있는 보상 골드의 양
		//지역 피로량
		int fatigue = 10;

		// 이 지역 전용 이벤트들이 판정하는 능력치 (DataLoader가 사건을 읽은 뒤 채운다. 패널 표시용)
		std::array<bool, kStatCount> focusStats{};

		// 해금 조건 (unlockAfter가 비어 있으면 처음부터 열림)
		std::string unlockAfter;   // 이 지역을
		int unlockClears = 0;      // 몇 번 완주(후퇴 없이)해야 하고
		int unlockStage = 0;       // 캠프 단계가 이 이상이어야 열린다

		// 보스 원정
		bool isBoss = false;                   // 최종 결전에서 성공하면 승리
		int minPartySize = 1;                  // 출발에 필요한 최소 인원
		std::vector<std::string> fixedEvents;  // 정해진 순서의 사건 id (비어 있으면 무작위)
		std::vector<int> fixedEventIndices;    // 위 id를 사건 목록 번호로 (DataLoader가 채운다)
	};

	struct Expedition
	{
		std::vector<int> members;        // 파티 (첫 번째 = 리더: 전리품 주머니를 든다)
		int regionIndex = -1;
		TimeSec departAt = 0;
		TimeSec returnAt = 0;
		std::uint64_t seed = 0;

		// 출발 시점 스냅샷
		int rollBonus = 0;
		int goldBonusPercent = 0;
		std::vector<Stats> memberStats;  // 파티원별 능력치 (members와 같은 순서)

		bool IsFinished(TimeSec now) const { return now >= returnAt; }

		float GetProgress(TimeSec now) const {
			const TimeSec total = returnAt - departAt;
			if (total <= 0) return 1.0f;
			const float p = static_cast<float>(now - departAt) / static_cast<float>(total);
			return p < 0.0f ? 0.0f : (p > 1.0f ? 1.0f : p);
		}
	};
}