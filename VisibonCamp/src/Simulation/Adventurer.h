#pragma once
// 모험가 한 명의 데이터. (특성·관계·장비는 이후 단계에서 추가)

#include <string>
#include "Inventory.h"

namespace vc::sim {
	//직업 4종
	enum class Job { Warrior, Ranger, Mage, Cleric };
	constexpr int kJobCount = 4;
	enum class StatType { Might, Cunning, Intellect, Vitality };

	//모험가 상태. 이후 추가 예정(출빌 준비, 부상/피로 등)
	enum class AdventurerState {
		Resting, //모닥불에서 휴식 중. 클릭 시 원정 출발
		OnExpedition, //원정 중인 상태. 화면 밖에 있음
		Returned //원정에서 돌아옴. 전리품 수령 대기 중. 클릭 시 원정 전리품 정리 후 다시 Resting 상태
	};

	struct Stats
	{
		int might = 1; //힘 (전투)
		int cunning = 1; //요령 (탐색 및 함정 회피)
		int intellect = 1; // 지능 (마법 및 전리품 감정)
		int vitality = 1; //활력 (체력)
		

		int Get(StatType type) const {
			switch (type)
			{
			case StatType::Might: return might;
			case StatType::Cunning: return cunning;
			case StatType::Intellect: return intellect;
			case StatType::Vitality: return vitality;
			}
			return 0;
		}
	};

	struct Adventurer {
		std::string name;
		Job job = Job::Warrior;
		Stats stats;
		AdventurerState state = AdventurerState::Resting;
		ResourceBag pendingLoot; //정리 되지 않은 전리품
	};

}