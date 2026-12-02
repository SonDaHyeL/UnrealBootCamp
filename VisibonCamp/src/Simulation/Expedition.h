#pragma once

//원정과 지역 관리
#include <cstdint>
#include <string>
#include <array>

#include "GameTime.h"
#include "Inventory.h"
#include "Adventurer.h"

namespace vc::sim {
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


		// 이 지역 전용 이벤트들이 판정하는 능력치 (DataLoader가 사건을 읽은 뒤 채운다. 패널 표시용)
		std::array<bool, kStatCount> focusStats{};
	};

	struct Expedition
	{
		int adventurerIndex = -1;
		int regionIndex = -1;
		TimeSec departAt = 0; //출발 시간(절대 시각)
		TimeSec returnAt = 0; //귀환 시간(절대 시각)

		std::uint64_t seed = 0; //출발 시 시드 지정
		
		int rollBonus = 0;
		int goldBonusPercent = 0;

		Stats stats; // 스냅샷 : 원정 출발 시점 능력치.(기본+장비값)

		bool IsFinished(TimeSec now) const { return now >= returnAt; }

		float GetProgress(TimeSec now) const {
			const TimeSec total = returnAt - departAt;
			if (total <= 0) return 1.0f;
			const float p = static_cast<float>(now - departAt) / static_cast<float>(total);
			return p < 0.0f ? 0.0f : (p > 1.0f ? 1.0f : p);
		}
	};
}