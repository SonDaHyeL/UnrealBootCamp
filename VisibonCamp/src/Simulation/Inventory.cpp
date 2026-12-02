#include "Inventory.h"

namespace vc::sim {
	const char* GetResourceName(Resource resource) {
		switch (resource)
		{
		case vc::sim::Resource::Gold:
			return "금화";
		case vc::sim::Resource::Wood:
			return "나무";
		case vc::sim::Resource::Ore:
			return "광석";
		case vc::sim::Resource::Leather:
			return "가죽";
		case vc::sim::Resource::ManaShard:
			return "마나 조각";
		default:
			return "?";
		}
	}

	bool ResourceBag::IsEmpty() const {
		for (int amount : amounts) {
			if (amount != 0) return false;
		}
		return true;
	}


	void ResourceBag::Add(const ResourceBag& other) {
		for (int i = 0; i < kResourceCount; ++i) {
			amounts[i] += other.amounts[i];
		}
	}


	std::string ResourceBag::Describe(bool withSign) const {
		std::string out;
		for (int i = 0; i < kResourceCount; ++i) {
			if (amounts[i] == 0) continue;
			if (!out.empty()) out += ", ";
			out += GetResourceName(static_cast<Resource>(i));
			out += withSign ? "+ " : " ";
			out += std::to_string(amounts[i]);
		}
		return out.empty() ? "없음" : out;
	}

	bool ResourceBag::Covers(const ResourceBag& cost) const
	{
		for (int i = 0; i < kResourceCount; ++i)
		{
			if (amounts[i] < cost.amounts[i]) return false;
		}
		return true;
	}

	void ResourceBag::Subtract(const ResourceBag& cost)
	{
		for (int i = 0; i < kResourceCount; ++i)
		{
			amounts[i] -= cost.amounts[i];
		}
	}
}