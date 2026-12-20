#pragma once

#include "../MapObjects/ObjectStore.h"

namespace ClipboardUnits
{
    // Links inside the selection travel with the clipboard. A target left
    // behind can only be resolved in the original editor and document.
    using ExternalTargets = std::unordered_map<int, MapObjects::Handle>;

    template<class Selected>
    uint64_t SourceId(const MapObjects::Pool& units, int slot, ExternalTargets& outside, Selected selected)
    {
        if (!units.HasFollowers()) return 0;
        const auto* unit = units.At(slot);
        if (const auto* leader = units.Resolve(unit->Follows); leader && !selected(*leader))
            outside.emplace(units.Ordinal(leader->Id.Slot), leader->Id);

        // FollowsIndex in the copied row is an ordinal at copy time. Reserve
        // zero metadata for legacy rows, including those with a numeric link.
        return uint64_t(units.Ordinal(slot)) + 1;
    }

    // Appending vehicles invalidates the ordinal table. Defer its use until
    // every copy has been placed, including all repeats in a filled area.
    struct Links
    {
        std::vector<std::pair<MapObjects::Handle, MapObjects::Handle>> Pairs;

        void Apply(MapObjects::Pool& units) const
        {
            for (const auto& [id, target] : Pairs)
            {
                const auto* follower = units.Resolve(id);
                if (!follower || !units.Resolve(target)) continue;
                auto data = units.Editable(*follower);
                data.FollowsIndex = units.Ordinal(target.Slot);
                units.Edit(id, data);
            }
        }
    };

    // Each repeat of an area paste gets its own set of newly placed vehicles.
    class Batch
    {
    public:
        MapObjects::Handle Add(MapObjects::Pool& units, MapObjects::Data& data,
            std::string_view row, uint64_t sourceId)
        {
            if (!sourceId) return units.Add(data, {}, -1, FString(row));

            // Do not interpret a source ordinal in the destination pool, even
            // temporarily. The leader may be later in the clipboard or clipped.
            const int follow = data.FollowsIndex;
            if (follow >= 0) data.FollowsIndex = -1;
            const auto id = units.Add(data, {}, -1, FString(row));
            if (id)
            {
                if (sourceId - 1 <= INT_MAX) placed_.emplace(static_cast<int>(sourceId - 1), id);
                if (follow >= 0) followers_.emplace_back(id, follow);
            }
            return id;
        }

        void Collect(Links& links, const ExternalTargets* outside = nullptr) const
        {
            for (const auto& [id, follow] : followers_)
            {
                if (auto it = placed_.find(follow); it != placed_.end())
                    links.Pairs.emplace_back(id, it->second);
                else if (outside)
                {
                    if (auto it = outside->find(follow); it != outside->end())
                        links.Pairs.emplace_back(id, it->second);
                }
            }
        }

    private:
        std::unordered_map<int, MapObjects::Handle> placed_;
        std::vector<std::pair<MapObjects::Handle, int>> followers_;
    };
}
