#pragma once

#include <cstddef>
#include <unordered_map>
#include <vector>

// The map owns the records. Rehashing preserves pointers to its values.
// Use a direct index for normal map cells, retaining sparse keys outside it.
template<class Record>
class IndexedCellStore
{
public:
    IndexedCellStore() = default;
    IndexedCellStore(const IndexedCellStore&) = delete;
    IndexedCellStore& operator=(const IndexedCellStore&) = delete;

    void Reset(std::size_t cellCount)
    {
        entries.clear();
        slots = std::vector<Record*>(cellCount, nullptr);
    }

    Record* Find(int index)
    {
        const auto slot = static_cast<std::size_t>(index);
        if (slot < slots.size())
            return slots[slot];
        auto it = entries.find(index);
        return it == entries.end() ? nullptr : &it->second;
    }

    Record& Get(int index)
    {
        const auto slot = static_cast<std::size_t>(index);
        if (slot >= slots.size())
            return entries[index];
        auto& ptr = slots[slot];
        if (!ptr)
            ptr = &entries[index];
        return *ptr;
    }

    void PruneIfEmpty(int index)
    {
        auto* record = Find(index);
        if (record && record->IsEmpty())
        {
            Forget(index);
            entries.erase(index);
        }
    }

    template<class Clear>
    void ClearFields(Clear clear)
    {
        for (auto it = entries.begin(); it != entries.end();)
        {
            clear(it->second);
            if (it->second.IsEmpty())
            {
                Forget(it->first);
                it = entries.erase(it);
            }
            else
                ++it;
        }
    }

    const auto& Entries() const { return entries; }

private:
    void Forget(int index)
    {
        const auto slot = static_cast<std::size_t>(index);
        if (slot < slots.size())
            slots[slot] = nullptr;
    }

    std::unordered_map<int, Record> entries;
    std::vector<Record*> slots;
};
