#pragma once
// 모험가 한 명의 데이터. (특성·관계·장비는 이후 단계에서 추가)

#include <string>
#include <array>
#include <vector>
#include "Inventory.h"
#include "Item.h"
#include "GameTime.h"

namespace vc::sim {
	// 직업은 데이터(jobs.json)로 정한다 → Adventurer::job = GameData::jobs의 번호
	enum class StatType { Might, Cunning, Intellect, Vitality };
	constexpr int kStatCount = 4;   // StatType 개수 (능력치별 배열 크기용)

	//장비 아이템 슬롯 추가
	enum class EquipSlot { Weapon, Armor, Accessory };
	constexpr int kEquipSlotCount = 3;

	//모험가 상태. 이후 추가 예정(출빌 준비, 부상/피로 등)
	enum class AdventurerState {
		Resting, //모닥불에서 휴식 중. 클릭 시 원정 출발
		OnExpedition, //원정 중인 상태. 화면 밖에 있음
		Returned, //원정에서 돌아옴. 전리품 수령 대기 중. 클릭 시 원정 전리품 정리 후 다시 Resting 상태
		Injured, //부상 상태. 회복 될 때까지 원정 불가.
	};

	// 능력치 이름 (패널 · 일지 표시용). StatType 순서와 같다
	inline const char* GetStatName(StatType type)
	{
		static constexpr const char* kNames[kStatCount] = { "힘", "요령", "지능", "활력" };
		const int i = static_cast<int>(type);
		return (i >= 0 && i < kStatCount) ? kNames[i] : "?";
	}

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

		//능력치 추가
		Stats& operator+=(const Stats& other)
		{
			might += other.might;
			cunning += other.cunning;
			intellect += other.intellect;
			vitality += other.vitality;
			return *this; 
		}
	};

	struct Adventurer {
		std::string name;
		int job = 0;   // GameData::jobs의 번호 (세이브에는 id로)
		Stats stats;
		AdventurerState state = AdventurerState::Resting;
		ResourceBag pendingLoot; //정리 되지 않은 전리품

		double fatigue = 0.0;         // 피로 0~100 (쉬는 동안 실제 시간으로 회복)
		TimeSec injuredUntil = 0;     // 부상이 낫는 시각 
		//장비 슬롯 장착 상태
		std::array<int, kEquipSlotCount> equipment = {-1, -1, -1};
		// 개인 가방 (원정 중에는 잠긴다). 칸 이동은 Camp::MoveItem
		std::array<ItemStack, kBagSlotCount> bag{};
		// 특성 (GameData::traits의 번호, 최대 GameData::maxTraits개). 태어날 때 정해지고 바뀌지 않는다
		std::vector<int> traits;

		// 용병: 캠프에 잠깐 머무는 사람 (정식 동료가 아니다 → 인원 한도 · 가방 · 장비 없음)
		bool mercenary = false;
		bool contracted = false;   // 계약금을 냈다 → 다음 원정 1회 함께 간다 (계약 중엔 떠나지 않는다)
		TimeSec leaveAt = 0;       // 계약하지 않은 용병은 이 시각에 떠난다
	};

}