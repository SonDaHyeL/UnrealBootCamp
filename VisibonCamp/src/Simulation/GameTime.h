#pragma once


// 게임 시계: 실제 시각(유닉스 초)을 쓴다 → 게임을 꺼도 시간은 흐른다 (오프라인 진행의 기반)
// Simulation 계층은 SDL에 의존하지 않도록 표준 라이브러리만 쓴다.


#include <chrono>
#include <cstdint>

namespace vc::sim {
	using TimeSec = std::int64_t; 

	inline TimeSec NowSec() {
		using namespace std::chrono;
		return duration_cast<seconds>(system_clock::now().time_since_epoch()).count();
	}
}