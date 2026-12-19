#include <Helpers/Macro.h>
#include "../../Miscs/Hooks.INI.h"
#include <CCreateMap3B.h>
#include <CLoading.h>

#include "../../FA2sp.h"
#include "../../Helpers/Translations.h"
#include "../../Helpers/TheaterHelpers.h"
#include "../CMapData/Body.h"

DEFINE_HOOK(42CC84, CCreateMap3B_LoadMap, 5)
{
    CMapDataExt::IsImportingMap = true;
    return 0;
}

DEFINE_HOOK(42CCC8, CCreateMap3B_NoImportTrees, 5)
{
    auto& terrain = MapObjects::Objects(MapObjects::Kind::Terrain);
    for (int i = 0; i < terrain.Capacity(); ++i) terrain.Remove(i);
    return 0x42CCDC;
}

DEFINE_HOOK(42CCE2, CCreateMap3B_NoImportUnits, 5)
{
    for (auto& pool : MapObjects::Current())
        if (MapObjects::IsTechno(pool.Type()))
            for (int i = 0; i < pool.Capacity(); ++i) pool.Remove(i);

    return 0x42CD5A;
}

