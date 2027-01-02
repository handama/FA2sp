#include "Hooks.INI.h"
#include "../Helpers/TriggerRegistry.h"
#include "../MapObjects/ObjectIni.h"
#include "../LogicObjects/Store.h"
#include "../Ext/CMapData/Body.h"
#include "../Ext/CLoading/Body.h"
#include "../Helpers/Helper.h"
#include "../Helpers/TheaterHelpers.h"
#include "../Helpers/CINIOrderTracker.h"
#include "../Helpers/IniOutput.h"
#include "../Helpers/IndexedIniEntries.h"

using std::map;
using std::vector;

int INIIncludes::LastReadIndex = -1;
bool INIIncludes::IsFirstINI = true;
bool INIIncludes::IsMapINI = false;
bool INIIncludes::MapINIWarn = false;
vector<CINI*> INIIncludes::LoadedINIs;
vector<FString> INIIncludes::LoadedINIFiles;
vector<char*> INIIncludes::RulesIncludeFiles;
map<FString, unsigned int> INIIncludes::CurrentINIIdxHelper;
std::unordered_map<CINI*, CINIInfo> CINIManager::propertyMap;
bool INIIncludes::SkipBracketFix = false;
bool CINIExt::IsLoadingFAini = false;

static void NoOpRecordKey(CINI*, const ppmfc::CString&, const ppmfc::CString&) noexcept {}
static void NoOpRemoveKey(CINI*, const ppmfc::CString&, const ppmfc::CString&) noexcept {}
static void NoOpRecordSection(CINI*, const ppmfc::CString&) noexcept {}
static void NoOpRemoveSection(CINI*, const ppmfc::CString&) noexcept {}

CINIExt::FnRecordKey_t CINIExt::FnRecordKey = &CINIOrderTracker::RecordKey;
CINIExt::FnRemoveKey_t CINIExt::FnRemoveKey = &CINIOrderTracker::RemoveKey;
CINIExt::FnRecordSection_t CINIExt::FnRecordSection = &CINIOrderTracker::RecordSection;
CINIExt::FnRemoveSection_t CINIExt::FnRemoveSection = &CINIOrderTracker::RemoveSection;

static bool bAdaptiveSortingEnabled = true;
static bool bKeepSectionSortingEnabled = true;

void CINIExt::SetAdaptiveSorting(bool enable)
{
    bAdaptiveSortingEnabled = enable;
    if (enable)
    {
        FnRecordKey = &CINIOrderTracker::RecordKey;
        FnRemoveKey = &CINIOrderTracker::RemoveKey;
    }
    else
    {
        FnRecordKey = &NoOpRecordKey;
        FnRemoveKey = &NoOpRemoveKey;
    }
}

void CINIExt::SetKeepSectionSorting(bool enable)
{
    bKeepSectionSortingEnabled = enable;
    if (enable)
    {
        FnRecordSection = &CINIOrderTracker::RecordSection;
        FnRemoveSection = &CINIOrderTracker::RemoveSection;
    }
    else
    {
        FnRecordSection = &NoOpRecordSection;
        FnRemoveSection = &NoOpRemoveSection;
    }
}

bool CINIExt::GetAdaptiveSorting()
{
    return bAdaptiveSortingEnabled;
}

bool CINIExt::GetKeepSectionSorting()
{
    return bKeepSectionSortingEnabled;
}

namespace
{
    ppmfc::CString SectionName(CINI& ini, INISection* section)
    {
        // A host may reuse a section's address. Validate the name against
        // this dictionary before avoiding another full reverse lookup.
        static thread_local std::string lastName;
        if (!lastName.empty() && ini.GetSection(lastName.c_str()) == section)
            return lastName.c_str();
        for (const auto& pair : ini.Dict)
            if (&pair.second == section)
            {
                lastName = pair.first.GetString();
                return pair.first;
            }
        return {};
    }

    void RecordSourceIndex(INISection* section, const ppmfc::CString& key)
    {
        // The host retains indices of deleted keys. Counting live entities
        // would reuse an index and hide a different row in get_ordered_values.
        auto& indices = section->GetIndices();
        std::pair<ppmfc::CString, int> ins(key, static_cast<int>(indices.size()));
        std::pair<INIIndiceDict::iterator, bool> ret;
        reinterpret_cast<FAINIIndicesMap*>(&indices)->insert(&ret, &ins);
    }

    bool SetValue(CINI& ini, INISection* section, const ppmfc::CString& name,
        const ppmfc::CString& key, const ppmfc::CString& value)
    {
        // InsertPair returns the existing node on duplicate keys. Assign its
        // CString normally so the old string's reference is released.
        auto [it, inserted] = ini.InsertPair(section->GetEntities(), key, value);
        if (!inserted)
            it->second = value;
        else if (&ini == &CINIExt::CurrentDocument && (MapObjects::SectionKind(name.GetString()) != MapObjects::Kind::Count ||
            Logic::Active().Manages(name)))
            RecordSourceIndex(section, key);
        return !inserted;
    }
}

INISection* CINIExt::GetSection(ppmfc::CString name)
{
    MapObjects::BeforeAccess(this, name);
    return CINI::GetSection(name);
}

bool CINIExt::SectionExists(ppmfc::CString name)
{
    MapObjects::BeforeAccess(this, name);
    return CINI::SectionExists(name);
}

int CINIExt::GetKeyCount(ppmfc::CString name)
{
    MapObjects::BeforeAccess(this, name);
    return CINI::GetKeyCount(name);
}

bool CINIExt::KeyExists(ppmfc::CString name, ppmfc::CString key)
{
    MapObjects::BeforeAccess(this, name);
    return CINI::KeyExists(name, key);
}

ppmfc::CString CINIExt::GetKeyAt(ppmfc::CString name, int index)
{
    MapObjects::BeforeAccess(this, name);
    return CINI::GetKeyAt(name, index);
}

ppmfc::CString CINIExt::GetValueAt(ppmfc::CString name, int index)
{
    MapObjects::BeforeAccess(this, name);
    return CINI::GetValueAt(name, index);
}

namespace
{
    bool GameValues(CINI* ini)
    {
        return ini == &CINI::Rules || ini == &CINI::Art || ini == &CINI::Ai ||
            ini == &CINI::Sound || ini == &CINI::Eva || ini == &CINI::Theme ||
            ini == &CINI::CurrentDocument;
    }

    ppmfc::CString ReadValue(CINI* ini, ppmfc::CString value)
    {
        if (!ExtConfigs::AresIniCompatibility || !GameValues(ini)) return value;
        auto bytes = GameRules::Ini::trimAres(value.GetString());
        return ppmfc::CString(std::string(bytes).c_str());
    }
}

ppmfc::CString CINIExt::GetStringAt(ppmfc::CString name, unsigned index, ppmfc::CString fallback)
{
    MapObjects::BeforeAccess(this, name);
    return ReadValue(this, CINI::GetStringAt(name, index, fallback));
}

ppmfc::CString* CINIExt::TryGetString(ppmfc::CString name, ppmfc::CString key)
{
    MapObjects::BeforeAccess(this, name);
    return CINI::TryGetString(name, key);
}

ppmfc::CString* CINIExt::TryGetString(INISection* section, ppmfc::CString key)
{
    if (!MapObjects::BeforeAccess(this, section)) return nullptr;
    return CINI::TryGetString(section, key);
}

ppmfc::CString CINIExt::GetString(ppmfc::CString name, ppmfc::CString key, ppmfc::CString fallback)
{
    MapObjects::BeforeAccess(this, name);
    return ReadValue(this, CINI::GetString(name, key, fallback));
}

ppmfc::CString CINIExt::GetString(INISection* section, ppmfc::CString key, ppmfc::CString fallback)
{
    if (!MapObjects::BeforeAccess(this, section)) return fallback;
    return ReadValue(this, CINI::GetString(section, key, fallback));
}

int CINIExt::GetInteger(ppmfc::CString name, ppmfc::CString key, int fallback)
{
    MapObjects::BeforeAccess(this, name);
    if (GameValues(this)) return GameRules::Ini::parseInt(GetString(name, key, "").GetString(), fallback, ExtConfigs::PhobosNumberParsing);
    return CINI::GetInteger(name, key, fallback);
}

int CINIExt::GetInteger(INISection* section, ppmfc::CString key, int fallback)
{
    if (!MapObjects::BeforeAccess(this, section)) return fallback;
    if (GameValues(this)) return GameRules::Ini::parseInt(GetString(section, key, "").GetString(), fallback, ExtConfigs::PhobosNumberParsing);
    return CINI::GetInteger(section, key, fallback);
}

bool CINIExt::GetBool(ppmfc::CString name, ppmfc::CString key, bool fallback)
{
    MapObjects::BeforeAccess(this, name);
    if (GameValues(this)) return GameRules::Ini::parseBool(GetString(name, key, "").GetString(), fallback);
    return CINI::GetBool(name, key, fallback);
}

bool CINIExt::GetBool(INISection* section, ppmfc::CString key, bool fallback)
{
    if (!MapObjects::BeforeAccess(this, section)) return fallback;
    if (GameValues(this)) return GameRules::Ini::parseBool(GetString(section, key, "").GetString(), fallback);
    return CINI::GetBool(section, key, fallback);
}

float CINIExt::GetSingle(ppmfc::CString name, ppmfc::CString key, float fallback)
{
    MapObjects::BeforeAccess(this, name);
    if (GameValues(this)) return static_cast<float>(GameRules::Ini::parseDouble(GetString(name, key, "").GetString(), fallback, ExtConfigs::PhobosNumberParsing));
    return CINI::GetSingle(name, key, fallback);
}

float CINIExt::GetSingle(INISection* section, ppmfc::CString key, float fallback)
{
    if (!MapObjects::BeforeAccess(this, section)) return fallback;
    if (GameValues(this)) return static_cast<float>(GameRules::Ini::parseDouble(GetString(section, key, "").GetString(), fallback, ExtConfigs::PhobosNumberParsing));
    return CINI::GetSingle(section, key, fallback);
}

double CINIExt::GetDouble(ppmfc::CString name, ppmfc::CString key, double fallback)
{
    MapObjects::BeforeAccess(this, name);
    if (GameValues(this)) return GameRules::Ini::parseDouble(GetString(name, key, "").GetString(), fallback, ExtConfigs::PhobosNumberParsing);
    return CINI::GetDouble(name, key, fallback);
}

double CINIExt::GetDouble(INISection* section, ppmfc::CString key, double fallback)
{
    if (!MapObjects::BeforeAccess(this, section)) return fallback;
    if (GameValues(this)) return GameRules::Ini::parseDouble(GetString(section, key, "").GetString(), fallback, ExtConfigs::PhobosNumberParsing);
    return CINI::GetDouble(section, key, fallback);
}

CPoint CINIExt::GetPoint(ppmfc::CString name, ppmfc::CString key, CPoint fallback)
{
    MapObjects::BeforeAccess(this, name);
    return CINI::GetPoint(name, key, fallback);
}

CPoint CINIExt::GetPoint(INISection* section, ppmfc::CString key, CPoint fallback)
{
    if (!MapObjects::BeforeAccess(this, section)) return fallback;
    return CINI::GetPoint(section, key, fallback);
}

COLORREF CINIExt::GetColor(ppmfc::CString name, ppmfc::CString key, COLORREF fallback)
{
    MapObjects::BeforeAccess(this, name);
    return CINI::GetColor(name, key, fallback);
}

COLORREF CINIExt::GetColor(INISection* section, ppmfc::CString key, COLORREF fallback)
{
    if (!MapObjects::BeforeAccess(this, section)) return fallback;
    return CINI::GetColor(section, key, fallback);
}

static void InvalidateOverlayList(CINI* ini, const ppmfc::CString& section)
{
    if (ini != &CINI::CurrentDocument && ini != &CINI::Rules) return;
    if (section == "OverlayTypes" || section == "#include" || section == "$Include")
    {
        if (ini == &CINI::Rules) Variables::Rules.ClearMap("OverlayTypes");
        Variables::RulesMap.ClearMap("OverlayTypes");
    }
}

bool CINIExt::WriteString(ppmfc::CString pSection, ppmfc::CString pKey, ppmfc::CString pValue)
{
    MapObjects::BeforeAccess(this, pSection);
    if (pSection.IsEmpty() || pKey.IsEmpty())
        return false;

    if (FnRecordKey != &CINIOrderTracker::RecordKey)
        FnRecordSection(this, pSection);
    FnRecordKey(this, pSection, pKey);
    auto* section = CINI::GetSection(pSection);
    if (!section)
    {
        INISection empty;
        section = &InsertSection(pSection, &empty).first->second;
    }
    InvalidateOverlayList(this,pSection);
    const bool replaced = SetValue(*this, section, pSection, pKey, pValue);
    MapObjects::AfterAccess(this, pSection, pKey, pValue);
    return replaced;
}

bool CINIExt::WriteString(INISection* pSection, ppmfc::CString pKey, ppmfc::CString pValue)
{
    if (!pSection || pKey.IsEmpty())
        return false;
    const bool activeMap = this == &CurrentDocument;
    const auto name = activeMap || FnRecordKey != &NoOpRecordKey ? SectionName(*this, pSection) : ppmfc::CString{};
    // Synchronization can delete a retired [ID] body. Resolve the
    // destination again by name before writing to the active map.
    if (activeMap) return !name.IsEmpty() && WriteString(name, pKey, pValue);
    if (!name.IsEmpty()) FnRecordKey(this, name, pKey);
    return SetValue(*this, pSection, name, pKey, pValue);
}

bool CINIExt::DeleteKey(ppmfc::CString pSection, ppmfc::CString pKey)
{
    MapObjects::BeforeAccess(this, pSection);
    bool bDeleted = CINI::DeleteKey(pSection, pKey);
    if (bDeleted)
    {
        InvalidateOverlayList(this,pSection);
        FnRemoveKey(this, pSection, pKey);
        MapObjects::AfterAccess(this, pSection, pKey);
    }
    return bDeleted;
}

bool CINIExt::DeleteKey(INISection* pSection, ppmfc::CString pKey)
{
    if (!pSection || pKey.IsEmpty()) return false;
    const bool activeMap = this == &CurrentDocument;
    const auto name = activeMap || FnRemoveKey != &NoOpRemoveKey ? SectionName(*this, pSection) : ppmfc::CString{};
    if (activeMap) return !name.IsEmpty() && DeleteKey(name, pKey);
    if (!CINI::DeleteKey(pSection, pKey)) return false;
    if (!name.IsEmpty()) FnRemoveKey(this, name, pKey);
    return true;
}

bool CINIExt::DeleteSection(ppmfc::CString pSection)
{
    MapObjects::BeforeAccess(this, pSection);
    bool bDeleted = CINI::DeleteSection(pSection);
    if (bDeleted)
    {
        InvalidateOverlayList(this,pSection);
        FnRemoveSection(this, pSection);
        MapObjects::AfterAccess(this, pSection);
    }
    return bDeleted;
}

INISection* CINIExt::AddSection(ppmfc::CString pSectionName)
{
    if (GetSection(pSectionName))
        return nullptr;
    // InsertSection copies the section into the host dictionary.
    INISection empty;
    auto [it, inserted] = InsertSection(pSectionName, &empty);
    if (!inserted)
        return nullptr;
    FnRecordSection(this, pSectionName);
    return &it->second;
}

INISection* CINIExt::AddOrGetSection(ppmfc::CString pSectionName)
{
    auto* pSection = GetSection(pSectionName);
    if (!pSection)
        return AddSection(pSectionName);
    FnRecordSection(this, pSectionName);
    return pSection;
}

bool CINIExt::WriteBool(ppmfc::CString pSection, ppmfc::CString pKey, bool pValue)
{
    return WriteString(pSection, pKey, pValue ? "yes" : "no");
}

int CINIExt::ClearAndLoad(const char* lpPath, int bTrimSpace)
{
    CINIOrderTracker::Clear(this);
    return CINI::ClearAndLoad(lpPath, bTrimSpace);
}

void CINIExt::Release()
{
    CINIOrderTracker::Clear(this);
    CINI::Release();
}

using INIPair = std::pair<ppmfc::CString, ppmfc::CString>;

namespace
{
    // Scoped to a single pass over one section. No dictionary pointers are
    // retained across include merges, deletes, or subsequent loads.
    struct ParsedSection
    {
        CINIExt* ini;
        INISection* section = nullptr;
        ppmfc::CString name;
        SequencedKeyList* order = nullptr;

        void Put(const ppmfc::CString& key, const ppmfc::CString& value)
        {
            auto& entities = section->GetEntities();
            auto [it, inserted] = ini->InsertPair(entities, key, value);
            if (!inserted)
                it->second = value;

            if (CINIExt::FnRecordKey == &CINIOrderTracker::RecordKey)
            {
                if (!order)
                    order = CINIOrderTracker::GetOrCreateKeyOrder(ini, name);
                if (order)
                    order->Add(key);
            }
            else if (CINIExt::FnRecordKey != &NoOpRecordKey)
                CINIExt::FnRecordKey(ini, name, key);

            // Repeated keys replace the value but keep the first index.
            RecordSourceIndex(section, key);
            if (ini == &CINIExt::CurrentDocument) MapObjects::AfterAccess(ini, name, key, value);
        }
    };
}

void CINIExt::LoadINIExt(uint8_t* pFile, size_t fileSize, const char* lpSection,
    bool bClear, bool bTrimSpace, bool bAllowInclude, std::vector<INIPair>* parentIncludeInis)
{
    MapObjects::IniBatch edit;
    MapObjects::BeforeDocument(this);
    if (this == &CINI::Rules || this == &CINI::Art || this == &CurrentDocument ||
        this == &CINI::Ai || this == &CINI::Sound || this == &CINI::Eva || this == &CINI::Theme)
    {
        ++TriggerRegistry::generation;
        Variables::RulesMap.ClearMap("OverlayTypes");
        Variables::Rules.ClearMap("OverlayTypes");
    }
    if (bClear)
    {
        if (this == &CurrentDocument)
        {
            INIIncludes::MapINIWarn = false;
            for (const char* name : MapObjects::Sections) MapObjects::AfterAccess(this, name);
            Logic::Active().ImportAll();
        }
        CINIOrderTracker::Clear(this);
        auto itr = Dict.end();
        for (size_t i = 0, sz = Dict.size(); i < sz && itr != Dict.begin(); ++i) {
            --itr;
            itr->second.~INISection();
            Dict.manual_erase(itr);
        }
    }

    auto encoding = STDHelpers::GetFileEncoding(pFile, fileSize);
    CINIManager::GetInstance().SetProperty(this, encoding);
    bool loadAsUTF8 = ExtConfigs::UTF8Support_InferEncoding && encoding == UTF8 || encoding == UTF8_BOM;
    std::string_view input = pFile ? std::string_view(reinterpret_cast<const char*>(pFile), fileSize)
                                   : std::string_view{};
    FString converted;
    if (loadAsUTF8)
    {
        converted.assign(input);
        converted.toANSI();
        input = converted;
    }

    ParsedSection current{ this };
    FString CurrentSectionName;
    FString PendingComment;

    static FMap<int> plusEuqal;
    FSet LoadedSections;
    if (bAllowInclude) plusEuqal.clear();
    bool findTargetSection = false;
    bool firstLine = true;
    bool keepComment = this == &CINIExt::CurrentDocument && ExtConfigs::SaveMap_KeepComments;

    // Full game files use the same parser as the index replay. FAData's [Include],
    // raw paste operations and section-only imports have editor-specific syntax.
    const bool gameFile = bAllowInclude && bTrimSpace && !lpSection && !IsLoadingFAini &&
        this != &CINI::FAData && this != &CINI::FALanguage;
    if (gameFile)
    {
        auto features = TriggerRegistry::Settings();
        const auto engine = GameRules::Engine::Vanilla;
        const bool editable = this != &CINI::Rules && this != &CINI::Art && this != &CINI::Ai &&
            this != &CINI::Sound && this != &CINI::Eva && this != &CINI::Theme;
        // Preserve empty values, long map lines and a final line without a newline in the editor.
        features.editor = editable;
        auto root = CINIManager::GetInstance().GetProperty(this).Name;
        if (root.empty()) root = "<document>";
        const char* directive = ExtConfigs::IncludeType ? "$Include" : "#include";
        bool first = true;
        auto read = [&](std::string_view file) -> std::optional<std::string> {
            if (first)
            {
                first = false;
                if (!parentIncludeInis) return std::string(input);
                std::string text = std::string("[") + directive + "]\n";
                for (const auto& [key,value] : *parentIncludeInis)
                    text.append(key.GetString()).append("=").append(value.GetString()).append("\n");
                return text;
            }
            if (file.empty() || file.front()=='/' || file.front()=='\\' ||
                file.find(':')!=file.npos || file.find("..")!=file.npos) return std::nullopt;
            DWORD size = 0;
            auto* bytes = static_cast<byte*>(CLoadingExt::GetExtension()->ReadWholeFile(
                std::string(file).c_str(), &size, false, false));
            if (!bytes) return std::nullopt;
            auto enc = STDHelpers::GetFileEncoding(bytes,size);
            FString text(std::string_view(reinterpret_cast<char*>(bytes),size));
            GameDeleteArray(bytes,size);
            if ((ExtConfigs::UTF8Support_InferEncoding && enc==UTF8) || enc==UTF8_BOM)
                text.toANSI();
            return text;
        };
        GameRules::Session session{engine,read,0,features};
        GameRules::Ini ini(session);
        ini.load(root.c_str(),this == &CurrentDocument);
        if (this == &CurrentDocument && ExtConfigs::AllowIncludes && ini.hasSection(directive))
            INIIncludes::MapINIWarn = true;
        for (const auto& section : ini.physical())
        {
            const auto& name = section.name;
            if (name.empty() || ((parentIncludeInis || (this == &CurrentDocument && ExtConfigs::AllowIncludes)) && name == directive) ||
                !LoadedSections.insert(name.c_str()).second) continue;
            ParsedSection target{this,AddOrGetSection(name.c_str()),name.c_str()};
            const bool phobos = this == &CurrentDocument && features.inherit==GameRules::Engine::Phobos &&
                ini.exists(name,"$Inherits");
            for (auto& entry : ini.effective(name))
            {
                // Editable maps store the decoded entries exactly once.
                if (phobos && entry.key=="$Inherits") continue;
                target.Put(entry.key.c_str(),entry.value.c_str());
            }
        }
        // The second pass only associates original comments with editable map keys.
        if (!keepComment) input = {};
    }

    FString line;
    while (!input.empty())
    {
        const auto end = input.find('\n');
        line.assign(input.substr(0, end));
        input.remove_prefix(end == std::string_view::npos ? input.size() : end + 1);
        line.Trim();
        if (!line.empty())
        {
            if (firstLine) {
                firstLine = false;
                if (encoding == UTF8_ASCII && line.find("UTF8") != FString::npos)
                    loadAsUTF8 = true;
            }
            if (!keepComment) {
                if (line[0] == ';') continue;
            }
            else {
                if (line[0] == ';') {
                    FString comment = line.substr(1);
                    comment.Trim();
                    PendingComment += comment + "\n";
                    continue;
                }
            }

            // ------------------- Section -------------------
            if (line[0] == '[') {
                size_t closePos = line.find(']');

                if (closePos == FString::npos) {
                    if (INIIncludes::SkipBracketFix) exit(1);
                    continue;
                }

                FString inlineSectionComment;
                if (keepComment) {
                    size_t commentPos = line.find(';', closePos + 1);
                    if (commentPos != FString::npos) {
                        inlineSectionComment = line.substr(commentPos + 1);
                        inlineSectionComment.Trim();
                        line = line.substr(0, commentPos);
                    }
                }

                CurrentSectionName = line.substr(1, closePos - 1);

                if (!CurrentSectionName.empty()) {
                    if (lpSection && CurrentSectionName != lpSection) {
                        current.section = nullptr;
                        continue;
                    }
                    else if (lpSection && CurrentSectionName == lpSection) {
                        findTargetSection = true;
                    }
                    else if (lpSection && findTargetSection) {
                        return;
                    }

                    // only read first repeated section in the main file
                    // for include files, all sections will be read
                    current.name = CurrentSectionName;
                    current.order = nullptr;
                    current.section = gameFile ? GetSection(current.name) :
                        bAllowInclude && !LoadedSections.insert(CurrentSectionName).second
                            ? nullptr : AddOrGetSection(current.name);

                    if (keepComment) {
                        PendingComment.Trim();
                        if (!PendingComment.empty()) {
                            CMapDataExt::MapFrontsectionComments[CurrentSectionName] = PendingComment;
                            PendingComment.clear();
                        }
                        inlineSectionComment.Trim();
                        if (!inlineSectionComment.empty()) {
                            CMapDataExt::MapInsectionComments[CurrentSectionName] = inlineSectionComment;
                        }
                    }
                }
                continue;
            }

            // -------------------  Key=Value -------------------
            if (current.section) {
                FString inlineComment;
                if (const auto comment = line.find(';'); comment != FString::npos) {
                    if (keepComment)
                        inlineComment.assign(line, comment + 1);
                    line.resize(comment);
                    if (keepComment)
                        line.TrimRight();
                }
                const auto eqPos = line.find('=');
                if (eqPos == FString::npos) continue;
                FString key(std::string_view(line).substr(0, eqPos));
                FString value(std::string_view(line).substr(eqPos + 1));

                if (bTrimSpace) {
                    key.Trim();
                    value.Trim();
                }

                if (ExtConfigs::AllowPlusEqual || IsLoadingFAini) {
                    if (key == "+") {
                        while (true)
                        {
                            auto& index = plusEuqal[CurrentSectionName];
                            key.Format("FA2sp%u", index);
                            ++index;
                            if (current.section->GetEntities().find(key) == current.section->GetEntities().end())
                                break;
                        }
                    }
                }

                if (!key.empty()) {
                    if (!gameFile) current.Put(key, value);

                    if (keepComment) {
                        PendingComment.Trim();
                        if (!PendingComment.empty()) {
                            CMapDataExt::MapFrontlineComments[CurrentSectionName][key] = PendingComment;
                            PendingComment.clear();
                        }
                        inlineComment.Trim();
                        if (!inlineComment.empty()) {
                            CMapDataExt::MapInlineComments[CurrentSectionName][key] = inlineComment;
                        }
                    }

                }
            }
            else {
                continue;
            }
        }
        else if (!PendingComment.IsEmpty())
        {
            PendingComment += "\n";
        }
    }
 
    if (IsLoadingFAini && bAllowInclude)
    {
        const char* includeSection = "Include";
        auto pIncludeSection = GetSection(includeSection);
        if (pIncludeSection) {
            std::set<ppmfc::CString> includedInis;

            std::vector<INIPair> currentIncludeInis;

            VisitIndexedIniEntries(*pIncludeSection, [&](const auto& key, const auto& value) {
                currentIncludeInis.emplace_back(key, value);
            });

            while (!currentIncludeInis.empty()) {
                std::vector<INIPair> nextIncludeInis;

                for (size_t i = 0; i < currentIncludeInis.size(); ++i) {
                    ppmfc::CString includeFile = currentIncludeInis[i].second;

                    if (!includeFile.IsEmpty()) {
                        if (includedInis.find(includeFile) == includedInis.end()) {
                            includedInis.insert(includeFile);

                            Logger::Debug("Include Ext Loaded File: %s\n", includeFile);
                            DWORD dwSize = 0;
                            auto pLoading = CLoadingExt::GetExtension();
                            CINIExt ini;

                            if (auto pBuffer = static_cast<byte*>(pLoading->ReadWholeFile(includeFile, &dwSize, IsLoadingFAini, false))) {
                                ini.LoadINIExt(pBuffer, dwSize, nullptr, true, true, false);
                                GameDeleteArray(pBuffer, dwSize);
                            }

                            for (auto& [sectionName, pSection] : ini.Dict) {
                                auto pTargetSection = AddOrGetSection(sectionName);

                                // Preserve untouched keys, then append overrides in source order.
                                std::vector<INIPair> incoming;
                                incoming.reserve(pSection.GetEntities().size());
                                VisitIndexedIniEntries(pSection, [&](const auto& key, const auto& value) {
                                    if (!key.IsEmpty())
                                        incoming.emplace_back(key, value);
                                });

                                std::vector<INIPair> merged;
                                if (pTargetSection->GetEntities().size()) {
                                    FHashSet overridden;
                                    overridden.reserve(incoming.size());
                                    for (const auto& [key, value] : incoming)
                                        overridden.emplace(key);
                                    merged.reserve(pTargetSection->GetEntities().size());
                                    VisitIndexedIniEntries(*pTargetSection, [&](const auto& key, const auto& value) {
                                        if (!overridden.contains(key))
                                            merged.emplace_back(key, value);
                                    });
                                }

                                if (sectionName == includeSection) {
                                    for (const auto& [key, value] : incoming) {
                                        nextIncludeInis.emplace_back(key, value);
                                        for (auto& [key2, value2] : currentIncludeInis)
                                            if (key2 == key)
                                                value2 = value;
                                    }
                                }

                                DeleteSection(sectionName);
                                pTargetSection = AddSection(sectionName);

                                ParsedSection target{ this, pTargetSection, sectionName };
                                for (const auto& [key, value] : merged)
                                    target.Put(key, value);
                                for (const auto& [key, value] : incoming)
                                    target.Put(key, value);
                            }


                        }
                    }
                }

                currentIncludeInis = std::move(nextIncludeInis);
            }
        }
    }
    if (CMapDataExt::IsLoadingMapFile && this == &CINIExt::CurrentDocument) {
        if (loadAsUTF8) {
            Logger::Debug("CINIExt::LoadINIExt(): Load map file using UTF8 encoding.\n");
            CMapDataExt::IsUTF8File = true;
        }
        else {
            CMapDataExt::IsUTF8File = false;
        }
    }

    if (CMapDataExt::IsLoadingMapFile)
    {
        auto theater = GetString("Map", "Theater");
        for (const auto& [o, n] : TheaterHelpers::GetIniTheaterNamePairs())
        {
            if (_strcmpi(n, theater) == 0)
            {
                WriteString("Map", "Theater", o);
            }
        }
    }
}

void CINIExt::LoadFASetting(const FString& path)
{
    DWORD size;
    if (auto pBuffer = (byte*)CLoadingExt::GetExtension()->ReadWholeFile(path, &size, true, false))
    {
        TempValueHolder<bool> scaled(IsLoadingFAini, true);
        LoadINIExt(pBuffer, size, nullptr, true, true, true);
        GameDeleteArray(pBuffer, size);
    }
}

// return values:
// 0 for success
// 1 for path not available
// 2 for fail to read file
DEFINE_HOOK(452CC0, CINI_ParseINI, 8)
{
    GET(CINIExt*, pThis, ECX);
    GET_STACK(const char*, lpPath, 0x4);
    GET_STACK(const char*, lpSection, 0x8);
    GET_STACK(int, bTrimSpace, 0xC);

    if (!lpPath) {
        R->EAX(1);
        return 0x4534C2;
    }
    std::ifstream file(lpPath, std::ios::binary | std::ios::ate);
    if (!file) {
        R->EAX(2);
        return 0x4534C2;
    }
    std::streampos pos = file.tellg();
    if (pos == -1) {
        R->EAX(2);
        return 0x4534C2;
    }
    size_t fileSize = static_cast<size_t>(pos);
    auto buffer = std::make_unique<uint8_t[]>(fileSize);
    file.seekg(0, std::ios::beg);
    if (!file.read(reinterpret_cast<char*>(buffer.get()), fileSize)) {
        file.close();
        R->EAX(2);
        return 0x4534C2;
    }
    file.close();

    CINIManager::GetInstance().SetProperty(pThis, lpPath);
    pThis->LoadINIExt(buffer.get(), fileSize, lpSection, false, /*bTrimSpace*/true, true);
 
    R->EAX(0);
    return 0x4534C2;
}

DEFINE_HOOK(47FFB0, CLoading_LoadTSINI, 7)
{
    GET(CLoadingExt*, pThis, ECX);
    GET_STACK(const char*, pFile, 0x4);
    GET_STACK(CINIExt*, pINI, 0x8);
    GET_STACK(BOOL, bMerge, 0xC);

    CINIManager::GetInstance().SetProperty(pINI, pFile);
    DWORD dwSize = 0;
    if (auto pBuffer = static_cast<byte*>(pThis->ReadWholeFile(pFile, &dwSize, false, false))) {
        pINI->LoadINIExt(pBuffer, dwSize, nullptr, !bMerge, true, true);
        GameDeleteArray(pBuffer, dwSize);
    }

    int theaterIniType = -1;
    if (pINI == &CINI::Temperate) {
        theaterIniType = 0;
    }
    else if (pINI == &CINI::Snow) {
        theaterIniType = 1;
    }
    else if (pINI == &CINI::Urban) {
        theaterIniType = 2;
    }
    else if (pINI == &CINI::NewUrban) {
        theaterIniType = 3;
    }
    else if (pINI == &CINI::Lunar) {
        theaterIniType = 4;
    }
    else if (pINI == &CINI::Desert) {
        theaterIniType = 5;
    }
    if (theaterIniType >= 0) {
        FString sName = "";
        auto& set = CMapDataExt::TileSetOriginSetNames[theaterIniType];
        set.clear();
        for (int index = 0; index < 10000; index++) {
            sName.Format("TileSet%04d", index);
            if (pINI->SectionExists(sName)) {
                auto setName = pINI->GetString(sName, "SetName");
                if (set.find(index) == set.end())
                {
                    set[index] = setName;
                }
            }
            else break;
        }
    }

    if ((pINI == &CINI::Temperate
       || pINI == &CINI::Snow
       || pINI == &CINI::Urban
       || pINI == &CINI::NewUrban
       || pINI == &CINI::Lunar
       || pINI == &CINI::Desert
       || pINI == &CINI::Rules
       || pINI == &CINI::Art
       || pINI == &CINI::Sound
       || pINI == &CINI::Eva
       || pINI == &CINI::Theme
       || pINI == &CINI::Ai)
        && FString(pFile).find("fa2extra_") == FString::npos) {
        FString extraFile = "fa2extra_";
        auto paths = FString::SplitString(pFile, "\\");
        extraFile += paths.back();
        Logger::Debug("Include Ext Loaded Extra File: %s\n", extraFile);
        DWORD dwSize = 0;
        if (auto pBuffer = static_cast<byte*>(pThis->ReadWholeFile(extraFile, &dwSize, false, false))) {
            CINIExt ini;
            ini.LoadINIExt(pBuffer, dwSize, nullptr, !bMerge, true, true);
            GameDeleteArray(pBuffer, dwSize);
            for (auto& [sectionName, pSourceSection] : ini.Dict) {
                auto pTargetSection = pINI->AddOrGetSection(sectionName);
                for (auto& [key, value] : pSourceSection.GetEntities()) {
                    pINI->WriteString(pTargetSection, key, value);
                }
            }
        }
    }

    if (theaterIniType >= 0) {
        FString sName = "";
        int index;
        std::map<int, FString> newMarbles;
        for (index = 0; index < 10000; index++) {
            FString sectionName;
            sectionName.Format("TileSet%04d", index);
            if (!pINI->SectionExists(sectionName)) {
                break;
            }
            else {
                auto nmm = pINI->GetString(sectionName, "NewMarbleMadness");
                if (nmm != "")  {
                    newMarbles[index] = nmm;
                }
            }
        }
        if (index > 0 && newMarbles.size() > 0) {
            for (auto& [i, secName] : newMarbles) {
                FString oldSectionName;
                FString newSectionName;
                oldSectionName.Format("TileSet%04d", i);
                newSectionName.Format("TileSet%04d", index);
                pINI->WriteString(oldSectionName, "MarbleMadness", std::to_string(index).c_str());

                auto section = pINI->AddOrGetSection(secName);
                auto newSection = pINI->AddOrGetSection(newSectionName);
                // explicitly define CustomPalette, to solve compatibility issues with newly added terrains
                auto pal = pINI->GetString(section, "CustomPalette", "iso");
                pINI->WriteString(newSection, "CustomPalette", pal);
                for (auto& pair : section->GetEntities())  {
                    pINI->WriteString(newSection, pair.first, pair.second);
                }
                index++;
            }
        }
    }

    return 0x480892;
}

DEFINE_HOOK(4536B0, CINI_WriteToFile, 8)
{
    GET(CINIExt*, pThis, ECX);
    MapObjects::BeforeDocument(pThis);
    GET_STACK(const char*, lpPath, 0x4);

    std::ofstream out(lpPath, std::ios::binary | std::ios::out);
    if (!out.is_open()) {
        R->EAX(0);
        return 0x453A10;
    }

    std::ostringstream oss;
    CINIOrderTracker::VisitSections(pThis, ExtConfigs::SaveMap_PreserveINISorting,
        [&](const auto& sectionName, auto* section) {
            oss << "[" << sectionName << "]\n";
            CINIOrderTracker::VisitEntries(pThis, sectionName, section, ExtConfigs::SaveMap_AdaptiveSorting,
                [&](const auto& key, const auto& value) { oss << key << "=" << value << "\n"; });
            oss << "\n";
        });

    const auto encoding = CINIManager::GetInstance().GetProperty(pThis).Encoding;
    auto output = IniOutput::Take(oss, encoding == UTF8 || encoding == UTF8_BOM);
    if (encoding == UTF8_BOM)
    {
        const unsigned char bom[3] = { 0xEF, 0xBB, 0xBF };
        out.write(reinterpret_cast<const char*>(bom), 3);
    }
    out.write(output.data(), output.size());
    if (!out.good()) {
        R->EAX(0);
        return 0x453A10;
    }
    R->EAX(1);
    return 0x453A10;
}

// Lua and FScript can request a free INI key while a new object is still
// only in memory. GetAvailableKey is a static host function.
DEFINE_HOOK(499E80, CINI_SyncBeforeAvailableKey, 7)
{
    MapObjects::BeforeAccess(&CINIExt::CurrentDocument, R->Stack<const char*>(8));
    return 0;
}

DEFINE_HOOK(446520, CINI_GetAvailableIndex, 7)
{
    GET_STACK(ppmfc::CString*, pRet, 0x4);

    auto index = CMapDataExt::GetAvailableIndex();
    new(pRet) ppmfc::CString(index);
    R->EAX(pRet);

    return 0x446FB3;
}