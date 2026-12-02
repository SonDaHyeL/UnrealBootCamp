#pragma once
// 자원 종류와 "자원 묶음"(ResourceBag).
// 같은 타입을 인벤토리(보유량)와 전리품 주머니(이번 원정 보상) 양쪽에 쓴다.

#include <array>
#include <string>

namespace vc::sim {
	//금화와 재료 4종(나무, 광석, 가죽, 마나 조각)
	//추후 장비 및 우물 등의 아이템 추가 예정

	enum class Resource { Gold, Wood, Ore, Leather, ManaShard, Count };
	constexpr int kResourceCount = static_cast<int>(Resource::Count); 

	const char* GetResourceName(Resource resource);

	struct ResourceBag {
		std::array<int, kResourceCount> amounts{};

		//enum class는 정수로 자동 변환X, operator 내부에서 미리 변환 후 외부에서 사용
		int& operator[](Resource r) { return amounts[static_cast<int>(r)]; }
		int operator[](Resource r) const { return amounts[static_cast<int>(r)]; }

		bool IsEmpty() const;
		void Add(const ResourceBag& other);
		bool Covers(const ResourceBag& cost) const;   // cost를 낼 만큼 있는가
		void Subtract(const ResourceBag& cost);       // cost만큼 뺀다
		void Clear() { amounts.fill(0); }

		std::string Describe(bool withSign = false) const;

		
	};
}