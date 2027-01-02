#pragma once

#include "../../MapObjects/ObjectStore.h"
#include <algorithm>
#include <set>

class StructureOverlaps
{
public:
	// Visit cells in report order. Stacking order can differ between cells.
	bool HasNewPair(const std::vector<const MapObjects::Object*>& objects)
	{
		bool found = false;
		for (size_t i = 1; i < objects.size(); ++i)
		{
			for (size_t j = 0; j < i; ++j)
			{
				const auto [a, b] = std::minmax(objects[i]->Id.Slot, objects[j]->Id.Slot);
				if (a != b && reported.emplace(a, b).second)
					found = true;
			}
		}
		return found;
	}

private:
	std::set<std::pair<int, int>> reported;
};
