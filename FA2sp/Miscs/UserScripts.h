#pragma once
#include <CINI.h>
#include <CFinalSunApp.h>
#include <vector>
#include "../MapObjects/ObjectStore.h"
#include <unordered_map>

class UserScriptExt
{
public:
    inline static std::array<MapObjects::Pool::ScriptEdit, MapObjects::Index(MapObjects::Kind::Terrain)> Edits;
    static auto& Edit(MapObjects::Kind kind) { return Edits[MapObjects::Index(kind)]; }

    // The original script VM only remembers a dense infantry ordinal.
    // Preserve the removed slot and INI key for its next AddInfantry.
    inline static int InfantrySlot = -1;
    inline static std::string InfantryKey;

    static int ParamCount;
    static bool EditVaribale;
    static bool EditParams;
    static bool NeedRedraw;
    static std::unordered_map<ppmfc::CString, ppmfc::CString> VariablePool;
    static std::vector<ppmfc::CString> Temps;
    static ppmfc::CString ParamsTemp[10];

    static bool IsValSet(ppmfc::CString val)
    {
        val.MakeLower();
        if (val == "false" || val == "no") return false;
        if (val == "true" || val == "yes") return true;
        if (atoi(val)) return true;
        return false;
    }

    static ppmfc::CString GetParam(ppmfc::CString* params, int index) {
        if (index < 0 || index >= ParamCount) return "";
        return *(params + index);
    }
};
