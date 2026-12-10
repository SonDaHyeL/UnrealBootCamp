#pragma once
// 아이템 칸: 캠프 창고 · 모험가 가방 · 장착 칸이 모두 "칸"이고, 칸 사이 이동은 Camp::MoveItem 하나로 한다.
// 아이템 번호: 장비 = GameData::equipment 번호, 전리품 = kLootItemBase + GameData::lootItems 번호
// 칸 · 전리품 재료(EquipmentDef::itemCost) · 주울 거리(LootDrop)는 모두 이 번호를 쓴다.
// 전리품 번호(lootItems 순서)와 오가는 건 GameData(IsLootItem · GetLootItem · FindLootItem)에서만

namespace vc::sim
{
	constexpr int kStorageSlotCount = 24;   // 캠프 창고 칸 수
	constexpr int kBagSlotCount = 6;        // 모험가 한 명의 가방 칸 수
	constexpr int kMaxStack = 20;           // 창고 · 가방 한 칸에 겹쳐 담을 수 있는 최대 개수 (장착 칸은 1)
	constexpr int kLootItemBase = 1000;     // 칸의 아이템 번호가 이 이상이면 전리품 (번호 - 1000 = 전리품 번호)

	// 칸 하나의 내용: 아이템 종류 + 개수
	struct ItemStack
	{
		int item = -1;    // -1 = 비어 있음
		int count = 0;

		bool IsEmpty() const { return item < 0 || count <= 0; }
	};

	// 칸이 있는 구역
	enum class SlotArea { Storage, Bag, Equip };

	// 칸 주소: 어느 구역 · 누구의 것 · 몇 번째 칸
	struct SlotRef
	{
		SlotArea area = SlotArea::Storage;
		int owner = -1;   // Bag · Equip: 모험가 번호 (Storage는 무시)
		int index = 0;    // 구역 안의 칸 번호 (Equip은 EquipSlot 순서)

		bool operator==(const SlotRef& other) const
		{
			return area == other.area && index == other.index && (area == SlotArea::Storage || owner == other.owner);
		}

		static SlotRef Storage(int index) { return { SlotArea::Storage, -1, index }; }
		static SlotRef Bag(int adventurer, int index) { return { SlotArea::Bag, adventurer, index }; }
		static SlotRef Equip(int adventurer, int slot) { return { SlotArea::Equip, adventurer, slot }; }
	};
}
