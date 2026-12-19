#pragma once
#include <CINI.h>
#include <vector>
#include <map>
#include <unordered_map>
#include <CLoading.h>

#include "../Helpers/STDHelpers.h"
#include "../FA2sp.h"
#include <CFinalSunApp.h>
#include <CMixFile.h>
#include <fstream>
#include <queue>

using std::map;
using std::vector;

class NOVTABLE CINIExt : public CINI
{
public:
    using FnRecordKey_t = void(*)(CINI*, const ppmfc::CString&, const ppmfc::CString&);
    using FnRemoveKey_t = void(*)(CINI*, const ppmfc::CString&, const ppmfc::CString&);
    using FnRecordSection_t = void(*)(CINI*, const ppmfc::CString&);
    using FnRemoveSection_t = void(*)(CINI*, const ppmfc::CString&);

    static FnRecordKey_t FnRecordKey;
    static FnRemoveKey_t FnRemoveKey;
    static FnRecordSection_t FnRecordSection;
    static FnRemoveSection_t FnRemoveSection;

    static void SetAdaptiveSorting(bool enable);
    static void SetKeepSectionSorting(bool enable);
    static bool GetAdaptiveSorting();
    static bool GetKeepSectionSorting();

    // Preserve CINI's layout and overloads. Only the active map's managed
    // sections are materialized on these raw document reads.
    INISection* GetSection(ppmfc::CString name);
    bool SectionExists(ppmfc::CString name);
    int GetKeyCount(ppmfc::CString name);
    bool KeyExists(ppmfc::CString name, ppmfc::CString key);
    ppmfc::CString GetKeyAt(ppmfc::CString name, int index);
    ppmfc::CString GetValueAt(ppmfc::CString name, int index);
    ppmfc::CString GetStringAt(ppmfc::CString name, unsigned index, ppmfc::CString fallback = "");
    ppmfc::CString* TryGetString(ppmfc::CString name, ppmfc::CString key);
    ppmfc::CString* TryGetString(INISection* section, ppmfc::CString key);
    ppmfc::CString GetString(ppmfc::CString name, ppmfc::CString key, ppmfc::CString fallback = "");
    ppmfc::CString GetString(INISection* section, ppmfc::CString key, ppmfc::CString fallback = "");
    int GetInteger(ppmfc::CString name, ppmfc::CString key, int fallback = 0);
    int GetInteger(INISection* section, ppmfc::CString key, int fallback = 0);
    bool GetBool(ppmfc::CString name, ppmfc::CString key, bool fallback = false);
    bool GetBool(INISection* section, ppmfc::CString key, bool fallback = false);
    float GetSingle(ppmfc::CString name, ppmfc::CString key, float fallback = 0.0f);
    float GetSingle(INISection* section, ppmfc::CString key, float fallback = 0.0f);
    double GetDouble(ppmfc::CString name, ppmfc::CString key, double fallback = 0.0);
    double GetDouble(INISection* section, ppmfc::CString key, double fallback = 0.0);
    CPoint GetPoint(ppmfc::CString name, ppmfc::CString key, CPoint fallback = {0, 0});
    CPoint GetPoint(INISection* section, ppmfc::CString key, CPoint fallback = {0, 0});
    COLORREF GetColor(ppmfc::CString name, ppmfc::CString key, COLORREF fallback = 0xFFFFFF);
    COLORREF GetColor(INISection* section, ppmfc::CString key, COLORREF fallback = 0xFFFFFF);

    bool WriteString(ppmfc::CString pSection, ppmfc::CString pKey, ppmfc::CString pValue);
    bool WriteString(INISection* pSection, ppmfc::CString pKey, ppmfc::CString pValue);
    bool WriteBool(ppmfc::CString pSection, ppmfc::CString pKey, bool pValue);
    bool DeleteKey(ppmfc::CString pSection, ppmfc::CString pKey);
    bool DeleteKey(INISection* pSection, ppmfc::CString pKey);
    bool DeleteSection(ppmfc::CString pSection);
    INISection* AddSection(ppmfc::CString pSectionName);
    INISection* AddOrGetSection(ppmfc::CString pSectionName);
    void Release();
    int ClearAndLoad(const char* lpPath, int bTrimSpace = 0);

    void LoadINIExt(uint8_t* pFile, size_t fileSize, const char* lpSection,
        bool bClear, bool bTrimSpace, bool bAllowInclude, std::vector<std::pair<ppmfc::CString, ppmfc::CString>>* parentIncludeInis = nullptr);
    void LoadFASetting(const FString& path);
    void InheritSectionRecursive(const ppmfc::CString& sectionName, std::set<ppmfc::CString>& visited);
    static bool IsLoadingFAini;

    // =========================================================================================
    // MOTIVATION & DESIGN RATIONALE:
    // FinalAlert 2's host process stores the global active map document at 0x7ACC80.
    // To support adaptive key/section order tracking (CINIOrderTracker) without altering the
    // untouched FA2pp submodule or hooking deep red-black tree internals, CINIExt acts as a
    // zero-overhead proxy wrapper over CINI sharing the identical memory layout (sizeof == 80).
    //
    // CRITICAL NOTICE FOR FUTURE DEVELOPERS:
    // ALWAYS operate on this instance (`CINIExt::CurrentDocument`) instead of `CINI::CurrentDocument`
    // throughout all FA2sp components.
    // Directly invoking `CINI::CurrentDocument` will bypass CINIExt's tracking overrides
    // (`WriteString`, `DeleteKey`, `AddSection`, etc.) and break Westwood-style numeric
    // order preservation when saving maps!
    // =========================================================================================
    static constexpr reference<CINIExt, 0x7ACC80> const CurrentDocument{};
};

struct CINIInfo
{
    FString Name;
    FileEncoding Encoding = Unknown;
};

class CINIManager
{
private:
    static std::unordered_map<CINI*, CINIInfo> propertyMap;
    CINIManager() = default;

public:
    static CINIManager& GetInstance() {
        static CINIManager instance;
        return instance;
    }

    void SetProperty(CINI* instance, FString Name) {
        if (instance) {
            propertyMap[instance].Name = Name;
        }
    }

    void SetProperty(CINI* instance, FileEncoding Encoding) {
        if (instance) {
            propertyMap[instance].Encoding = Encoding;
        }
    }

    CINIInfo GetProperty(CINI* instance, CINIInfo defaultValue = {}) {
        auto it = propertyMap.find(instance);
        return (it != propertyMap.end()) ? it->second : defaultValue;
    }

    void RemoveInstance(CINI* instance) {
        propertyMap.erase(instance);
    }

};

class INIIncludes
{
public:
    static int LastReadIndex;
    static vector<CINI*> LoadedINIs;
    static vector<FString> LoadedINIFiles;
    static map<FString, unsigned int> CurrentINIIdxHelper;
    static vector<char*> RulesIncludeFiles;
    static bool IsFirstINI;
    static bool IsMapINI;
    static bool MapINIWarn;
    static bool SkipBracketFix;
};