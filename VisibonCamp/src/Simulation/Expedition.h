#pragma once

//원정과 지역 관리

#include <string>
#include "GameTime.h"

namespace vc::sim {
	struct Region {
		std::string name;
		TimeSec durationSec = 0; //원정 시 소모 시간
	};

	struct Expedition
	{
		int adventurerIndex = -1;
		int regionIndex = -1;
		TimeSec departAt = 0; //출발 시간(절대 시각)
		TimeSec returnAt = 0; //귀환 시간(절대 시각)

		bool IsFinished(TimeSec now) const { return now >= returnAt; }

		float GetProgress(TimeSec now) const {
			const TimeSec total = returnAt - departAt;
			if (total <= 0) return 1.0f;
			const float p = static_cast<float>(now - departAt) / static_cast<float>(total);
			return p < 0.0f ? 0.0f : (p > 1.0f ? 1.0f : p);
		}
	};
}