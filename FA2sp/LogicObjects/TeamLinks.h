#pragma once
#include "Store.h"

namespace Logic
{
    // The owner and target are handles, so a dialog cannot operate on a
    // replacement object with the same textual ID after a reload.
    template<class T>
    struct TeamLink
    {
        static_assert(std::is_same_v<T, TaskForce> || std::is_same_v<T, Script>);
        static constexpr auto Member = std::is_same_v<T, Script> ? &Team::Script : &Team::TaskForce;
        static constexpr auto Location = std::is_same_v<T, Script> ? Field::TeamScript : Field::TeamTaskForce;

        static int Count(const Store& store, const FString& id)
        {
            int count = 0;
            for (const auto& link : store.References(T::Type, id))
                if (link.Where == Location) ++count;
            return count;
        }

        static bool Create(Store& store, Handle owner, const FString& id, const FString& name, bool clone)
        {
            auto team = store.Resolve(owner);
            if (!team || owner.Type != Kind::Team || id.empty() || store.ByID(id)) return false;
            Batch batch(store);
            if (clone)
            {
                auto source = store.Related(owner, Location);
                if (!source || !store.Clone(T::Type, source->ID, id, name)) return false;
            }
            else
            {
                T item;
                item.ID = id;
                item.Name = name;
                if (!store.Put(item)) return false;
            }
            // A reference can already hold a missing ID. Creating that target
            // resolves it without a change to the team itself.
            if (static_cast<const Team&>(*team).*Member == id) return true;
            return store.Modify<Team>(team->ID, [&](Team& t) { t.*Member = id; });
        }

        static bool Detach(Store& store, Handle owner, Handle target, bool erase)
        {
            auto team = store.Resolve(owner);
            auto item = store.Resolve(target);
            if (!team || owner.Type != Kind::Team || !item || target.Type != T::Type ||
                store.Related(owner, Location) != item) return false;

            Batch batch(store);
            auto unlink = [](Team& t) { (t.*Member).clear(); };
            if (!erase) return store.Modify<Team>(team->ID, unlink);

            // Modifying a source updates the reverse index immediately.
            const auto links = store.References(T::Type, item->ID);
            for (const auto& link : links)
            {
                auto source = store.Resolve(link.From);
                if (!source) continue;
                if (link.Where == Location)
                    store.Modify<Team>(source->ID, unlink);
                else if (link.Where == Field::Event || link.Where == Field::Action)
                    store.Modify<Trigger>(source->ID, [&](Trigger& t) {
                        auto clear = [&](auto& lines) {
                            if (link.Line < 0 || link.Line >= lines.size()) return;
                            auto& params = lines[link.Line].Params;
                            if (link.Param >= 0 && link.Param < std::size(params) && params[link.Param] == item->ID)
                                params[link.Param] = "<none>";
                        };
                        if (link.Where == Field::Event) clear(t.Events);
                        else clear(t.Actions);
                    });
            }
            return store.Remove(target);
        }
    };
}
