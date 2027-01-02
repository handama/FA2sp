#include "Common.h"
#include "../Helpers/TriggerRegistry.h"
#include "../MapObjects/ObjectStore.h"
#include "CNewTrigger/CNewTrigger.h"
#include "../Helpers/Helper.h"
#include "../Helpers/STDHelpers.h"
#include "../Helpers/WinVer.h"
#include "CNewScript/CNewScript.h"
#include "../Helpers/Translations.h"
#include "CObjectSearch/CObjectSearch.h"
#include "../Helpers/FString.h"
#include <regex>
#include <string>
#include <string_view>
#include <vector>
#include <cstring>
#include <algorithm>
#include <array>
#include <numeric>
#include <windowsx.h>
#include <CFinalSunApp.h>
#include <CLoading.h>
#include "../Miscs/StringtableLoader.h"
#include "../Miscs/DialogStyle.h"
#include "../Miscs/AudioBagSound.h"
#include "../Ext/CLoading/Body.h"
#include "../../FA2pp/FAMemory.h"
#include "../Ext/CMapData/Body.h"
#include "../Ext/CFinalSunApp/Body.h"
#include "ILexer.h"
#include "Scintilla.h"
#include "SciLexer.h"
#include "Lexilla.h"
#include <mbstring.h>
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")

CINIExt& ExtraWindow::map = CINIExt::CurrentDocument;
CINI& ExtraWindow::fadata = CINI::FAData;
MultimapHelper& ExtraWindow::rules = Variables::RulesMap;
std::vector<DropTarget> ExtraWindow::g_DropTargets;
std::vector<HWND> ExtraWindow::s_disabledWindows;

ATOM TargetHighlighter::window_class_atom_ = 0;
bool TargetHighlighter::class_registered_ = false;

FString ExtraWindow::GetTeamDisplayName(const char* id)
{
    if (auto object = Logic::Current().ByID(id)) return object->DisplayName;
    return FormatTriggerDisplayName(id, map.GetString(id, "Name"));
}

FString ExtraWindow::GetAITriggerDisplayName(const char* id)
{
    if (auto item = Logic::Get<AITrigger>(id)) return item->DisplayName;
    return {};
}

void ExtraWindow::SetEditControlFontSize(HWND hWnd, float nFontSizeMultiplier, bool richEdit, const char* newFont)
{
    if (richEdit)
    {
        CHARFORMAT cf;
        ZeroMemory(&cf, sizeof(cf));
        cf.cbSize = sizeof(cf);
        SendMessage(hWnd, EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);

        int currentSize = cf.yHeight / 10;
        int newSize = (int)(currentSize * nFontSizeMultiplier);

        ZeroMemory(&cf, sizeof(cf));
        cf.cbSize = sizeof(cf);
        cf.dwMask = CFM_SIZE | CFM_FACE;
        cf.yHeight = newSize * 10;
        if (strcmp(newFont, "") != 0)
            lstrcpy(cf.szFaceName, newFont);
        SendMessage(hWnd, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&cf);
    }
    else
    {
        HFONT hFont = (HFONT)SendMessage(hWnd, WM_GETFONT, 0, 0);
        LOGFONT logfont = { 0 };

        if (hFont) {
            GetObject(hFont, sizeof(LOGFONT), &logfont);
        }
        logfont.lfHeight *= nFontSizeMultiplier;        
        if (strcmp(newFont, "") != 0)
            lstrcpy(logfont.lfFaceName, newFont);


        HFONT hNewFont = CreateFontIndirect(&logfont);
        SendMessage(hWnd, WM_SETFONT, (WPARAM)hNewFont, TRUE);

    }
}

FString ExtraWindow::FormatTriggerDisplayName(const char* id, const char* name)
{
    FString ret;
    ret.Format("%s (%s)", id, name);
    return ret;
}

FString ExtraWindow::GetTriggerDisplayName(const char* id)
{
    if (strcmp(id, "<none>") == 0)
        return id;
    if (auto item = Logic::Get<Trigger>(id)) return item->DisplayName;
    return FormatTriggerDisplayName(id, "MISSING");
}

FString ExtraWindow::GetTriggerName(const char* id)
{
    if (strcmp(id, "<none>") == 0)
        return id;
    if (auto item = Logic::Get<Trigger>(id)) return item->Name;
    return "MISSING";
}

FString ExtraWindow::GetAITriggerName(const char* id)
{
    if (strcmp(id, "<none>") == 0)
        return id;
    if (auto item = Logic::Get<AITrigger>(id)) return item->Name;
    return "MISSING";
}

FString ExtraWindow::GetTagName(const char* id)
{
    if (strcmp(id, "<none>") == 0)
        return id;
    if (auto item = Logic::Get<Logic::Tag>(id)) return item->Name;
    return "MISSING";
}

FString ExtraWindow::GetTagDisplayName(const char* id)
{
    if (strcmp(id, "<none>") == 0 || strcmp(id, "None") == 0 )
        return id;
    if (auto item = Logic::Get<Logic::Tag>(id)) return item->DisplayName;
    return FormatTriggerDisplayName(id, "MISSING");
}

FString ExtraWindow::GetEventDisplayName(const char* id, int index, bool addIndex)
{
    FString name;
    FString name2;
    FString atom = FString::GetParam(fadata.GetString(ExtraWindow::GetTranslatedSectionName("EventsRA2"), id, "MISSING"), 0);
    atom = FString::ReplaceSpeicalString(atom);
    name.Format("%s %s", id, atom);
    if (index >= 0 && addIndex)
        name2.Format("[%d] %s", index, name);
    else name2 = name;
    return name2;
}

FString ExtraWindow::GetActionDisplayName(const char* id, int index, bool addIndex)
{
    FString name;
    FString name2;
    FString atom = FString::GetParam(fadata.GetString(ExtraWindow::GetTranslatedSectionName("ActionsRA2"), id, "MISSING"), 0);
    atom = FString::ReplaceSpeicalString(atom);
    name.Format("%s %s", id, atom);
    if (index >= 0 && addIndex)
        name2.Format("[%d] %s", index, name);
    else name2 = name;
    return name2;
}

FString ExtraWindow::GetTranslatedSectionName(const char* section)
{
    auto transed = FinalAlertConfig::Language + "-" + section;
    if (!CINI::FAData->SectionExists(transed))
        transed = section;
    return transed;
}

int ExtraWindow::FindCBStringExactStart(HWND hComboBox, const char* searchText)
{
	auto itr = VirtualComboBoxEx::VirtualComboBoxExMap.find(hComboBox);
	if (itr != VirtualComboBoxEx::VirtualComboBoxExMap.end())
    {
		return itr->second->FindStringExactStart(searchText);
	}

	int itemCount = SendMessage(hComboBox, CB_GETCOUNT, 0, 0);
	for (int i = 0; i < itemCount; ++i) {
        char buffer[256]{ 0 };
        SendMessage(hComboBox, CB_GETLBTEXT, i, reinterpret_cast<LPARAM>(buffer));

        if (strncmp(buffer, searchText, strlen(searchText)) == 0) {
            return i;
        }
    }
    return -1;
}

void ExtraWindow::AdjustDropdownWidth(HWND hWnd)
{
    if (ExtConfigs::AdjustDropdownWidth)
    {
        int itemCount = (int)SendMessage(hWnd, CB_GETCOUNT, 0, 0);
        int maxWidth = 120;
        for (int i = 0; i < itemCount; ++i)
        {
            TCHAR buffer[512];
            SendMessage(hWnd, CB_GETLBTEXT, i, (LPARAM)buffer);

            int thisSize = strlen(buffer) * ExtConfigs::AdjustDropdownWidth_Factor;
            if (thisSize > maxWidth)
                maxWidth = thisSize;
            if (maxWidth > ExtConfigs::AdjustDropdownWidth_Max)
            {
                maxWidth = ExtConfigs::AdjustDropdownWidth_Max;
                break;
            }
        }
        SendMessage(hWnd, CB_SETDROPPEDWIDTH, maxWidth, 0);
    }
}

void ExtraWindow::SyncComboBoxContent(HWND hSource, HWND hTarget, bool addNone)
{
    char buffer[512]{ 0 };
    GetWindowText(hTarget, buffer, 511);

    SendMessage(hTarget, WM_SETREDRAW, FALSE, 0);
    SendMessage(hTarget, CB_RESETCONTENT, 0, 0);

    int count = (int)SendMessage(hSource, CB_GETCOUNT, 0, 0);
    SendMessage(hTarget, CB_INITSTORAGE, count + (addNone ? 1 : 0), 512);

    int insertIndex = 0;

    if (addNone)
    {
        SendMessage(hTarget, CB_ADDSTRING, 0, (LPARAM)"<none>");
        insertIndex = 1;
    }

    for (int i = 0; i < count; i++)
    {
        char buffer2[512]{ 0 };
        SendMessage(hSource, CB_GETLBTEXT, i, (LPARAM)buffer2);
        SendMessage(hTarget, CB_ADDSTRING, 0, (LPARAM)buffer2);
    }

    int index = SendMessage(hTarget, CB_FINDSTRINGEXACT, 0, (LPARAM)buffer);
    if (index != CB_ERR)
        SendMessage(hTarget, CB_SETCURSEL, index, 0);

    SendMessage(hTarget, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(hTarget, NULL, TRUE);
}

void ExtraWindow::LoadParams(VirtualComboBoxEx& vcb, FString idx, CNewTrigger* instance)
{
    FString addonN1 = "-1 - ";
    FString addonN2 = "-2 - ";
    FString addonN3 = "-3 - ";

	auto isColoredSection = [&](const FString& section, const FString& loadfrom) {
        if ((section == "TeamTypes" 
            || section == "TaskForces" 
            || section == "ScriptTypes" 
            || section == "AITriggerTypes")
            && (loadfrom == "3" || loadfrom == "map"
            || loadfrom == "7" || loadfrom == "ai+map"
            || loadfrom == "10" || loadfrom == "ai")
        )
        {
			return true;
		}
        if ((section == "Triggers" 
            || section == "Actions" 
            || section == "Events" 
            || section == "Tags")
            && (loadfrom == "3" || loadfrom == "map")
        )
        {
			return true;
		}
		return false;
	};

	FString editText = vcb.GetEditText();
    vcb.Clear();
    vcb.SetEditText(editText);
    switch (atoi(idx)) {
    case 1:
        LoadParam_Waypoints(vcb);
        break;
    case 2:
        LoadParam_ActionList(vcb);
        break;
    case 3:
        LoadParam_CountryList(vcb);
        LoadParam_HouseAddon_Multi(vcb);
        vcb.AddString(addonN1 + Translations::TranslateOrDefault("NonNeutralrandomhouse", "Non-Neutral random house"));
        vcb.AddString(addonN2 + Translations::TranslateOrDefault("FirstNeutralhouse", "First Neutral house"));
        vcb.AddString(addonN3 + Translations::TranslateOrDefault("RandomHumanplayer", "Random Human player"));
        break;
    case 4:
        LoadParam_CountryList(vcb);
        LoadParam_HouseAddon_Multi(vcb);
        vcb.AddString(addonN1 + Translations::TranslateOrDefault("Anyhouse", "Any house"));
        vcb.AddString(addonN2 + Translations::TranslateOrDefault("Triggerhouse", "Trigger house"));
        break;
    case 5:
        LoadParam_CountryList(vcb);
        LoadParam_HouseAddon_Multi(vcb);
        break;
    case 6:
        LoadParam_CountryList(vcb);
        LoadParam_HouseAddon_MultiAres(vcb);
        vcb.AddString(addonN1 + Translations::TranslateOrDefault("Anyhouse", "Any house"));
        break;
    case 7:
        LoadParam_CountryList(vcb);
        LoadParam_HouseAddon_MultiAres(vcb);
        break;
    case 8:
        LoadParam_TechnoTypes(vcb);
        break;
    case 9:
        LoadParam_Triggers(vcb, instance);
        break;
    case 10:
        if (!ExtConfigs::TutorialTexts_Viewer || (instance && instance->HeadlessMode))
            LoadParam_Stringtables(vcb);
        break;
    case 11:
        LoadParam_Tags(vcb);
        break;
    case 12: // float
        if (instance)
            instance->ActionParamUsesFloat = true;
        break;
    case 13:
        LoadParam_CountryList(vcb);
        LoadParam_HouseAddon_Multi(vcb);
        vcb.AddString(addonN1 + Translations::TranslateOrDefault("Allhouse", "All house"));
        break;
    case 14:
        LoadParam_CountryList(vcb);
        LoadParam_HouseAddon_Multi(vcb);
        vcb.AddString(addonN1 + Translations::TranslateOrDefault("CancelForceEnemy", "Cancel force enemy"));
        vcb.AddString(addonN2 + Translations::TranslateOrDefault("ForceNoEnemy", "Force no enemy"));
        break;
    case 15:
        LoadParam_Teamtypes(vcb);
        break;
    case 16:
        LoadParam_Aircrafts(vcb);
        break;
    case 17:
        LoadParam_Infantries(vcb);
        break;
    case 18:
        LoadParam_Units(vcb);
        break;
    case 19:
        LoadParam_Structures(vcb);
        break;
    case 20:
        LoadParam_Scenarios(vcb);
        break;
    default:
        if (atoi(idx) >= 500)
        {
            if (auto pSectionNewParamTypes = fadata.GetSection("NewParamTypes"))
            {
                auto atoms3 = FString::SplitString(fadata.GetString("NewParamTypes", idx), 4);
                auto sectionName = atoms3[0];
                auto& loadFrom = atoms3[1];
                auto& strictOrder = atoms3[2];
                auto& showUIName = atoms3[3];
                auto& useValue = atoms3[4];
                // StrictOrder stores the engine array index. Registered types supply their own
                // source layers, including implicit allocations and map additions.
                if (strictOrder == "1" && useValue != "1")
                {
                    int index = 0;
                    const bool colored = isColoredSection(sectionName, loadFrom);
                    auto addIndex = [&](const FString& id)
                    {
                        FString output;
                        output.Format("%d - %s", index++, id.c_str());
                        if (showUIName == "1")
                        {
                            FString label = CViewObjectsExt::QueryUIName(id, true);
                            if (!label.empty() && label != id)
                                output += " - " + label;
                        }
                        if (colored) vcb.AddString(output, GetTriggerColor(id));
                        else vcb.AddString(output);
                    };
                    const bool editorList = loadFrom == "0" || loadFrom == "fadata";
                    if (!editorList)
                    {
                        if (auto type = GameRules::Registry::typeOf(sectionName.c_str()))
                        {
                            if (auto* tables = TriggerRegistry::Current(*type, loadFrom.c_str()))
                            {
                                for (const auto& entry : tables->entries(*type))
                                    addIndex(entry.id);
                                return;
                            }
                            // An editor-sorted substitute would silently change the stored ID.
                            if (TriggerRegistry::ParseSource(loadFrom.c_str()))
                            {
                                vcb.AddString(Translations::TranslateOrDefault("RegistryUnavailable",
                                    "Type registry unavailable. Keep the original numeric value."));
                                return;
                            }
                        }
                    }
                    // FAData and unrecognized extension lists keep their configured source order.
                    MultimapHelper source;
                    LoadFrom(source, loadFrom);
                    if (editorList) sectionName = ExtraWindow::GetTranslatedSectionName(sectionName);
                    for (auto* ini : source.GetINIData())
                        if (ini == &CINIExt::CurrentDocument)
                            CMapDataExt::UpdateMapSectionIndicies(sectionName);
                    for (const auto& value : source.ParseIndicies(sectionName, true))
                        addIndex(value.GetString());
                    return;
                }
                // Only map IDs can use the shared model. Literal values,
                // positional indices and mixed AI/map lists keep their formats.
                const auto kind = Logic::SectionKind(sectionName);
                if ((loadFrom == "3" || loadFrom == "map") && kind != Logic::Kind::Count &&
                    sectionName == Logic::Section(kind) && showUIName != "1" &&
                    (Logic::Listed(kind) ? useValue == "1" : useValue != "1" && strictOrder != "1"))
                {
                    LoadMapLabelChoices(vcb, sectionName, false, true);
                    return;
                }
                MultimapHelper mmh;
                
                LoadFrom(mmh, loadFrom);

                if (loadFrom == "0" || loadFrom == "fadata")
                    sectionName = ExtraWindow::GetTranslatedSectionName(sectionName);

				bool colored = isColoredSection(sectionName, loadFrom);

				if (useValue == "1")
                {
                    auto section = mmh.GetSection(sectionName);
                    for (auto& kvp : section)
                    {
                        FString output;
                        output.Format("%s", kvp.second);
                        if (showUIName == "1")
                        {
                            FString uiname = CViewObjectsExt::QueryUIName(kvp.second, true);
                            if (uiname != kvp.second && uiname != "")
                            {
                                output.Format("%s - %s", output, uiname);
                            }
                        }
                        if (colored)
                        {
                            vcb.AddString(output, GetTriggerColor(kvp.second));
                        }
                        else
                        {
                            vcb.AddString(output);
                        }
                    }
                }
                else
                {
                    int i = 0;
                    auto section = mmh.GetUnorderedUnionSection(sectionName);
                    for (auto& kvp : section)
                    {
                        FString output;
                        output.Format("%s - %s", kvp.first, kvp.second);
                        if (showUIName == "1")
                        {
                            FString uiname = CViewObjectsExt::QueryUIName(kvp.second, true);
                            if (uiname != kvp.second && uiname != "")
                            {
                                output.Format("%s - %s", output, uiname);
                            }
                        }
                        if (colored)
                        {
                            vcb.AddString(output, GetTriggerColor(kvp.second));
                        }
                        else
                        {
                            vcb.AddString(output);
                        }
                        i++;
                    }
                }
            }
        }
        break;
    }
}

void ExtraWindow::LoadParam_Waypoints(VirtualComboBoxEx& vcb)
{
    const auto& waypoints = MapObjects::Objects(MapObjects::Kind::Waypoint);
    for (int slot : waypoints.Ordered())
    {
        const auto& wp = *waypoints.At(slot);
        FString output;
        output.Format("%s - (%d, %d)", wp.Key, wp.Y, wp.X);
        vcb.AddString(output);
    }
}

void ExtraWindow::LoadParam_ActionList(VirtualComboBoxEx& vcb)
{
    auto& editor = CNewScript::Combined.OwnsParameter(vcb) ? CNewScript::Combined : CNewScript::Instance;
    FString key;
    FString text;
    for (int i = 0; i < 50; i++)
    {
        key.Format("%d", i);
        auto value = map.GetString(editor.CurrentScriptID, key.c_str());
        auto atoms = FString::SplitString(value, 1);
        key.Format("%d", i + 1);
        if (value != "")
        {
            if (editor.ActionHasExtraParam[atoms[0]])
            {
                int param = atoi(atoms[1]);
                int high = param / 0x10000;
                int low = param % 0x10000;
                text.Format("%s - [%s - (%d, %d)]", key, atoms[0], low, high);
            }
            else
                text.Format("%s - [%s - %s]", key, atoms[0], atoms[1]);

            vcb.AddString(text);
        }
    }
}

void ExtraWindow::LoadParam_CountryList(VirtualComboBoxEx& vcb)
{
    MultimapHelper mmh;
    mmh.AddINI(&CINI::Rules);
    mmh.AddINI(&CINIExt::CurrentDocument);

    int rIdx = 0;
    const auto& indicies = Variables::RulesMap.ParseIndicies("Countries", true);
    for (auto& value : indicies)
    {
        if (value == "Nod" || value == "GDI") {
            rIdx++;
            continue;
        }
        FString output;
        output.Format("%d - %s", rIdx, value);
        FString uiname = CViewObjectsExt::QueryUIName(value, true);
        if (uiname != value && uiname != "")
        {
            output.Format("%s - %s", output, uiname);
        }

        vcb.AddString(output);
        rIdx++;
    }
}

void ExtraWindow::LoadParam_TechnoTypes(VirtualComboBoxEx& vcb, int specificType, int style, bool sort)
{
    int idx = 0;
    std::vector<FString> technos;
    auto addValueList = [&](const char* secName)
    {
        for (auto& [key, value] : Variables::RulesMap.GetSection(secName))
        {
            technos.push_back(value);
        } 
    };

    switch (specificType)
    {
    case 0:
        addValueList("BuildingTypes");
        break;
    case 1:
        addValueList("AircraftTypes");
        break;
    case 2:
        addValueList("InfantryTypes");
        break;
    case 3:
        addValueList("VehicleTypes");
        break;
    case 4:
        addValueList("AircraftTypes");
        addValueList("InfantryTypes");
        addValueList("VehicleTypes");
        break;
    default:
        addValueList("BuildingTypes");
        addValueList("AircraftTypes");
        addValueList("InfantryTypes");
        addValueList("VehicleTypes");
        break;
    }

    vcb.Clear();
    if (sort)
        SortRawStrings(technos);
    for (auto& value : technos)
    {
        FString uiname = CViewObjectsExt::QueryUIName(value, true);
        switch (style)
        {
        case 0:
        {
            value.Format("%s - %s", value, uiname);
        }
        break;
        case 1:
        {
            value.Format("%s - %s", value, uiname);
        }
        break;
        default:
            break;
        }
    }

    vcb.AddStrings(technos);
}

void ExtraWindow::LoadParam_HouseAddon_Multi(VirtualComboBoxEx& vcb)
{
    if (CMapData::Instance->IsMultiOnly())
    {
        vcb.AddString("4475 - <Player @ A>");
        vcb.AddString("4476 - <Player @ B>");
        vcb.AddString("4477 - <Player @ C>");
        vcb.AddString("4478 - <Player @ D>");
        vcb.AddString("4479 - <Player @ E>");
        vcb.AddString("4480 - <Player @ F>");
        vcb.AddString("4481 - <Player @ G>");
        vcb.AddString("4482 - <Player @ H>");
    }
}

void ExtraWindow::LoadParam_HouseAddon_MultiAres(VirtualComboBoxEx& vcb)
{
    if (CMapData::Instance->IsMultiOnly())
    {
        vcb.AddString("4475 - <Player @ A> (Ares0.A+)");
        vcb.AddString("4476 - <Player @ B> (Ares0.A+)");
        vcb.AddString("4477 - <Player @ C> (Ares0.A+)");
        vcb.AddString("4478 - <Player @ D> (Ares0.A+)");
        vcb.AddString("4479 - <Player @ E> (Ares0.A+)");
        vcb.AddString("4480 - <Player @ F> (Ares0.A+)");
        vcb.AddString("4481 - <Player @ G> (Ares0.A+)");
        vcb.AddString("4482 - <Player @ H> (Ares0.A+)");
    }
}

void ExtraWindow::LoadParam_Triggers(VirtualComboBoxEx& vcb, CNewTrigger* instance)
{
    LoadMapLabelChoices(vcb, "Triggers");
}

void ExtraWindow::LoadParam_Tags(VirtualComboBoxEx& vcb)
{
    LoadMapLabelChoices(vcb, "Tags", false, true);
}

void ExtraWindow::LoadParam_Teamtypes(VirtualComboBoxEx& vcb)
{
    LoadMapLabelChoices(vcb, "TeamTypes");
}

namespace
{
    void LoadTechnoChoices(VirtualComboBoxEx& vcb, MapObjects::Kind kind)
    {
        const auto& pool = MapObjects::Objects(kind);
        int index = 0;
        for (int slot : pool.Ordered())
        {
            const auto& obj = *pool.At(slot);
            const auto uiName = CViewObjectsExt::QueryUIName(obj.TypeID, true);
            const auto house = Translations::ParseHouseName(obj.House, true);
            FString text;
            text.Format("%d - %s (%s), %s, (%d, %d)", index++, obj.TypeID, uiName, house, obj.Y, obj.X);
            vcb.AddString(text);
        }
    }
}

void ExtraWindow::LoadParam_Infantries(VirtualComboBoxEx& vcb)
{
    LoadTechnoChoices(vcb, MapObjects::Kind::Infantry);
}

void ExtraWindow::LoadParam_Units(VirtualComboBoxEx& vcb)
{
    LoadTechnoChoices(vcb, MapObjects::Kind::Unit);
}

void ExtraWindow::LoadParam_Aircrafts(VirtualComboBoxEx& vcb)
{
    LoadTechnoChoices(vcb, MapObjects::Kind::Aircraft);
}

void ExtraWindow::LoadParam_Structures(VirtualComboBoxEx& vcb)
{
    LoadTechnoChoices(vcb, MapObjects::Kind::Building);
}

void ExtraWindow::LoadParam_Scenarios(VirtualComboBoxEx& vcb)
{
	CINI mapsel;
    CLoading::Instance->LoadTSINI(CINI::FAData->GetString("Filenames", "MapselYR", "mapselmd.ini"), &mapsel, TRUE);
    for (auto& [_, section] : mapsel.Dict) {
        auto map = section.GetString("Scenario");
        if (!map.IsEmpty())
            vcb.AddString(map);
    }
}

#define MAX_COMBOBOX_STRING_LENGTH 128
void ExtraWindow::LoadParam_Stringtables(VirtualComboBoxEx& vcb)
{
    for (auto& x : StringtableLoader::CSFFiles_Stringtable)
    {
        char buffer[MAX_COMBOBOX_STRING_LENGTH + 1];
        _tcsncpy(buffer, x.first + " - " + x.second, MAX_COMBOBOX_STRING_LENGTH);
        buffer[MAX_COMBOBOX_STRING_LENGTH] = _T('\0');
        vcb.AddString(buffer);
    }
}

void ExtraWindow::LoadParams_Houses(VirtualComboBoxEx& vcb, bool multiOnly, bool countries, bool players,
    const char* current)
{
    const char* playersAtX[8]
    {
        "<Player @ A>",
        "<Player @ B>",
        "<Player @ C>",
        "<Player @ D>",
        "<Player @ E>",
        "<Player @ F>",
        "<Player @ G>",
        "<Player @ H>"
    };
    vcb.Clear();

    if (!multiOnly)
        players = false;

    auto pCountry = CINI::Rules->GetSection("Countries");
    auto pHouse = CINIExt::CurrentDocument->GetSection("Houses");
    INISection* pSection = nullptr;

    if (CMapDataExt::IsInitingPropertyDialog)
        pSection = multiOnly ? pCountry : pHouse;
    else
        pSection = countries ? pCountry : pHouse;

	auto addColoredHouse = [&](const char* house, const char* text = nullptr)
	{
        if (!text)
            text = house;
        if (!CMapDataExt::IsInitingPropertyDialog)
        {
            vcb.AddString(text);
        }
        else
        {
			auto color = Miscs::GetColorRef(house);
			vcb.AddString(text, CLR_INVALID, color, true);
        }
	};

	if (pSection)
    {
        if (players)
        {
			for (int i = 0; i < 8; ++i)
            {    
				addColoredHouse(playersAtX[i]);
            }
        }

        for (const auto& [key, value] : pSection->GetEntities())
        {
            if (value == "Nod" || value == "GDI")
                continue;

            FString text = Translations::ParseHouseName(value, true);

            if (ExtConfigs::ObjectBrowser_SafeHouses
                && CMapDataExt::IsInitingPropertyDialog
                && pSection == pCountry)
            {
                if (value != "Neutral" && value != "Special")
                    continue;
            }

            addColoredHouse(value, text);
        }
    }
    else if (players)
    {
        for (int i = 0; i < 8; ++i)
        {    
            addColoredHouse(playersAtX[i]);
        }
    }
    // A map can already contain an owner hidden by SafeHouses. Keep just
    // this object's current owner available while editing other fields.
    if (current && *current)
    {
        const auto name = Translations::ParseHouseName(current, true);
        int index = vcb.FindStringExact(name);
        if (index == CB_ERR)
        {
            index = vcb.GetCount();
            vcb.AddString(name);
        }
        vcb.SetCurSel(index);
    }
}

void ExtraWindow::LoadParams_Tags(VirtualComboBoxEx& vcb, bool addNone)
{
    LoadMapLabelChoices(vcb, "Tags", addNone, true);
}

struct SortLabelParts
{
    std::string_view id;
    std::string_view name;
    bool dashSeparated = false;
};

static SortLabelParts SplitSortLabel(std::string_view label)
{
    const auto dash = label.find(" - ");
    const auto paren = label.find(" (");
    // A legacy ID (name) label may contain " - " inside the parentheses.
    if (paren != 0 && paren < dash && label.back() == ')' &&
        label.substr(0, paren).find_first_of(" \t") == std::string_view::npos)
    {
        return { label.substr(0, paren), label.substr(paren + 2, label.size() - paren - 3) };
    }

    if (dash != std::string_view::npos)
        return { label.substr(0, dash), label.substr(dash + 3), true };

    return { label, label };
}

static bool IsSortDigit(char ch)
{
    return ch >= '0' && ch <= '9';
}

static bool IsDecimalSortId(std::string_view id)
{
    return !id.empty() && std::all_of(id.begin(), id.end(), IsSortDigit);
}

static SortLabelKey BuildSortKey(const FString& original, std::string_view text)
{
    SortLabelKey key;
    key.original = original;

    size_t first = 0;
    while (first < text.size())
    {
        const bool numeric = IsSortDigit(text[first]);
        size_t end = first + 1;
        while (end < text.size() && IsSortDigit(text[end]) == numeric)
            ++end;

        std::string part(text.substr(first, end - first));
        if (numeric)
            key.parts.push_back({ "", std::move(part), true });
        else
            key.parts.push_back({ std::move(part), "", false });
        first = end;
    }

    return key;
}

static SortLabelKey BuildKey(const FString& input)
{
    return BuildSortKey(input, SplitSortLabel(input).name);
}

static int CompareNumber(std::string_view a, std::string_view b)
{
    size_t i = 0; while (i < a.size() && a[i] == '0') ++i;
    size_t j = 0; while (j < b.size() && b[j] == '0') ++j;

    size_t lenA = a.size() - i;
    size_t lenB = b.size() - j;

    if (lenA != lenB)
        return (lenA < lenB) ? -1 : 1;

    int cmp = std::memcmp(a.data() + i, b.data() + j, lenA);
    if (cmp < 0) return -1;
    if (cmp > 0) return 1;

    return 0;
}

static bool CompareKey(const SortLabelKey& a, const SortLabelKey& b)
{
    const auto& pa = a.parts;
    const auto& pb = b.parts;

    size_t n = std::min(pa.size(), pb.size());

    for (size_t i = 0; i < n; ++i)
    {
        const auto& A = pa[i];
        const auto& B = pb[i];

        if (!A.isNumber && !B.isNumber)
        {
            if (A.text != B.text)
                return A.text < B.text;
        }
        else if (A.isNumber && B.isNumber)
        {
            int cmp = CompareNumber(A.number, B.number);
            if (cmp != 0)
                return cmp < 0;
        }
        else
        {
            return A.isNumber;
        }
    }

    if (pa.size() != pb.size())
        return pa.size() < pb.size();

    return a.original < b.original;
}

std::optional<LabelSortOrder> ExtraWindow::ReadLabelSort(const char* key, const char* legacyKey)
{
    FinalAlertConfig::ReadString("UserInterface", key);
    const auto* value = FinalAlertConfig::pLastRead;
    if (_stricmp(value, "NameAsc") == 0)
        return LabelSortOrder{ true, false };
    if (_stricmp(value, "NameDesc") == 0)
        return LabelSortOrder{ true, true };
    if (_stricmp(value, "IdAsc") == 0)
        return LabelSortOrder{ false, false };
    if (_stricmp(value, "IdDesc") == 0)
        return LabelSortOrder{ false, true };

    if (legacyKey)
    {
        const bool fallback = fadata.GetBool("ExtConfigs", legacyKey, true);
        FinalAlertConfig::ReadString("Options", legacyKey);
        if (FinalAlertConfig::pLastRead[0])
        {
            const LabelSortOrder migrated{ STDHelpers::IsTrue(FinalAlertConfig::pLastRead, fallback), false };
            WriteLabelSort(key, migrated);
            return migrated;
        }
        return LabelSortOrder{ fallback, false };
    }

    return std::nullopt;
}

void ExtraWindow::WriteLabelSort(const char* key, LabelSortOrder order)
{
    static constexpr const char* values[2][2] = {
        { "IdAsc", "IdDesc" },
        { "NameAsc", "NameDesc" }
    };
    FinalAlertConfig::WriteString("UserInterface", key, values[order.byName][order.descending]);
}

std::optional<LabelSortOrder> ExtraWindow::ShowLabelSortMenu(HWND owner, POINT point, LabelSortOrder current)
{
    enum : UINT { ById = 1, ByName, Ascending, Descending };
    HMENU menu = CreatePopupMenu();
    if (!menu)
        return std::nullopt;

    AppendMenuA(menu, MF_STRING, ById, Translations::TranslateOrDefault("LabelSort.ById", "By ID"));
    AppendMenuA(menu, MF_STRING, ByName, Translations::TranslateOrDefault("LabelSort.ByName", "By name"));
    AppendMenuA(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(menu, MF_STRING, Ascending, Translations::TranslateOrDefault("LabelSort.Ascending", "Ascending"));
    AppendMenuA(menu, MF_STRING, Descending, Translations::TranslateOrDefault("LabelSort.Descending", "Descending"));
    CheckMenuRadioItem(menu, ById, ByName, current.byName ? ByName : ById, MF_BYCOMMAND);
    CheckMenuRadioItem(menu, Ascending, Descending, current.descending ? Descending : Ascending, MF_BYCOMMAND);
    const UINT command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
        point.x, point.y, 0, owner, nullptr);
    DestroyMenu(menu);

    switch (command)
    {
    case ById:
    case ByName:
        current.byName = command == ByName;
        return current;
    case Ascending:
    case Descending:
        current.descending = command == Descending;
        return current;
    default:
        return std::nullopt;
    }
}

static SortLabelKey BuildRawKey(const FString& input)
{
    return BuildSortKey(input, input);
}

void ExtraWindow::SortRawStrings(std::vector<FString>& labels)
{
    std::vector<SortLabelKey> keys;
    keys.reserve(labels.size());

    for (const auto& l : labels)
        keys.push_back(BuildRawKey(l));

    std::sort(keys.begin(), keys.end(), CompareKey);

    for (size_t i = 0; i < labels.size(); ++i)
        labels[i] = std::move(keys[i].original);
}

void ExtraWindow::SortRawStrings(std::vector<std::pair<FString, FString>>& labels, bool first, bool descending)
{
    std::vector<SortKeyIndex> keys;
    keys.reserve(labels.size());

    for (size_t i = 0; i < labels.size(); ++i)
    {
        const FString& target = first ? labels[i].first : labels[i].second;
        keys.push_back({ BuildRawKey(target), i });
    }

    std::sort(keys.begin(), keys.end(),
        [descending](const SortKeyIndex& a, const SortKeyIndex& b)
    {
        return descending ? CompareKey(b.key, a.key) : CompareKey(a.key, b.key);
    });

    std::vector<std::pair<FString, FString>> temp;
    temp.reserve(labels.size());

    for (auto& k : keys)
    {
        temp.push_back(std::move(labels[k.index]));
    }

    labels = std::move(temp);
}

void ExtraWindow::SortRawStrings(std::vector<std::pair<std::string, std::string>>& labels, bool first)
{
    std::vector<SortKeyIndex> keys;
    keys.reserve(labels.size());

    for (size_t i = 0; i < labels.size(); ++i)
    {
        const std::string& target = first ? labels[i].first : labels[i].second;
        keys.push_back({ BuildRawKey(target), i });
    }

    std::sort(keys.begin(), keys.end(),
        [](const SortKeyIndex& a, const SortKeyIndex& b)
    {
        return CompareKey(a.key, b.key);
    });

    std::vector<std::pair<std::string, std::string>> temp;
    temp.reserve(labels.size());

    for (auto& k : keys)
    {
        temp.push_back(std::move(labels[k.index]));
    }

    labels = std::move(temp);
}

void ExtraWindow::SortTeams(VirtualComboBoxEx& vcb, FString section, int& selectedIndex, FString id)
{
    LoadMapLabelChoices(vcb, section);
    if (!id.IsEmpty())
    {
        selectedIndex = vcb.FindObject(id);
        vcb.SetCurSel(selectedIndex);
    }
    else if (vcb.GetCurSel() != CB_ERR)
    {
        selectedIndex = vcb.GetCurSel();
    }
}


bool ExtraWindow::IsLabelMatch(const char* target, const char* source, bool exactMatch)
{
    FString simple_target = target;
    FString simple_source = source;

    if (!exactMatch)
    {
        simple_target.MakeUpper();
        simple_source.MakeUpper();
        simple_target = STDHelpers::ChineseTraditional_ToSimple(simple_target);
        simple_source = STDHelpers::ChineseTraditional_ToSimple(simple_source);
    }

    simple_source.Trim();
    auto splits = FString::SplitString(simple_source, "|");
    for (auto& split : splits)
    {
        auto atoms = FString::SplitString(split, "*");
        if (atoms.size() > 1)
        {
            FString compare = simple_target;
            bool match = true;
            for (int i = 0; i < atoms.size(); i++)
            {
                auto& atom = atoms[i];
                if (i == 0 && exactMatch)
                {
                    if (atom == "")
                        continue;
                    else
                    {
                        if (auto pSub = (char*)_mbsstr((const unsigned char*)compare.c_str(), (const unsigned char*)atom.c_str()))
                            if (strcmp(compare, pSub) != 0)
                            {
                                match = false;
                                break;
                            }
                    }
                }
                else if (i == atoms.size() - 1 && exactMatch)
                {
                    if (atom == "")
                        continue;
                    else
                    {
                        if (strcmp(compare, atom) != 0)
                        {
                            match = false;
                            break;
                        }
                    }
                }

                if (atom == "")
                    continue;
                auto pSub = (char*)_mbsstr((const unsigned char*)compare.c_str(), (const unsigned char*)atom.c_str());
                if (pSub != NULL)
                {
                    compare = pSub;
                }
                else
                {
                    match = false;
                    break;
                }
            }
            if (match)
                return true;
        }
        else
        {
            if (exactMatch)
            {
                if (strcmp(simple_target.c_str(), split) == 0)
                    return true;
            }
            else
            {
                if ((char*)_mbsstr((unsigned char*)simple_target.c_str(), (unsigned char*)split.c_str()) != NULL)
                    return true;
            }

        }
    }
    return false;
}

FString ExtraWindow::GetCloneName(FString oriName)
{
    FString newName = oriName;
    if (ExtConfigs::CloneWithOrderedID)
    {
        std::string input(oriName);
        size_t pos = input.size();
        while (pos > 0 && std::isdigit(input[pos - 1])) {
            --pos;
        }

        if (pos == input.size()) {
            return newName + " 02";
        }

        std::string prefix = input.substr(0, pos);
        std::string numberStr = input.substr(pos);

        int number = INT_MAX;
        VEHGuard guard(false);
        try {
            number = std::stoi(numberStr);
        }
        catch (const std::out_of_range& e) {
            UNREFERENCED_PARAMETER(e);
        }
        if (number < INT_MAX) {
            ++number;
        }
        else {
            return newName + " 02";
        }
        
        std::string newNumberStr = std::to_string(number);
        while (newNumberStr.size() < numberStr.size()) {
            newNumberStr = "0" + newNumberStr;
        }

        newName = prefix.c_str();
        newName += newNumberStr.c_str();
    }
    else
        newName = oriName + " Clone";

    return newName;
}

void ExtraWindow::LoadFrom(MultimapHelper& mmh, FString loadfrom)
{
    if (loadfrom == "0" || loadfrom == "fadata")
        mmh.AddINI(&CINI::FAData);
    else if (loadfrom == "1" || loadfrom == "rules")
    {
        mmh = Variables::Rules;
    }
    else if (loadfrom == "2" || loadfrom == "rules+map")
    {
        mmh = Variables::RulesMap;
    }
    else if (loadfrom == "3" || loadfrom == "map")
        mmh.AddINI(&CINIExt::CurrentDocument);
    else if (loadfrom == "4" || loadfrom == "art")
        mmh.AddINI(&CINI::Art);
    else if (loadfrom == "5" || loadfrom == "sound")
        mmh.AddINI(&CINI::Sound);
    else if (loadfrom == "6" || loadfrom == "theme")
        mmh.AddINI(&CINI::Theme);
    else if (loadfrom == "7" || loadfrom == "ai+map")
    {
        mmh.AddINI(&CINI::Ai);
        mmh.AddINI(&CINIExt::CurrentDocument);
    }
    else if (loadfrom == "8" || loadfrom == "eva")
        mmh.AddINI(&CINI::Eva);
    else if (loadfrom == "9" || loadfrom == "theater")
        mmh.AddINI(CINI::CurrentTheater);
    else if (loadfrom == "10" || loadfrom == "ai")
        mmh.AddINI(&CINI::Ai);

}

void ExtraWindow::TrimStringIndex(FString& str) {
    str.Trim();
    int spaceIndex = str.Find(" - ");
    if (spaceIndex > 0) {
        str = str.Mid(0, spaceIndex);
    }
    str.Trim();
}

void ExtraWindow::ClearComboKeepText(HWND hWnd)
{
    char buffer[512]{ 0 };
    GetWindowText(hWnd, buffer, 511);
    SendMessage(hWnd, CB_RESETCONTENT, 0, 0);
    SetWindowText(hWnd, buffer);
}

void ExtraWindow::RegisterDropTarget(HWND hWnd, DropType type, CNewTrigger* trigger)
{
    RECT rc;
    GetWindowRect(hWnd, &rc);

    g_DropTargets.push_back({ hWnd, rc, type, trigger, GetAncestor(hWnd, GA_ROOT) });
}

struct UnregisterCtx
{
    HWND hParent;
};

static void UpdateDropTargetRectChild(HWND hWnd)
{
    for (auto& t : ExtraWindow::g_DropTargets)
    {
        if (t.hWnd == hWnd)
        {
            GetWindowRect(hWnd, &t.screenRect);
            return;
        }
    }
}

static BOOL CALLBACK EnumChildProcUpdate(HWND hWnd, LPARAM lParam)
{
    auto* ctx = reinterpret_cast<UnregisterCtx*>(lParam);
    UpdateDropTargetRectChild(hWnd);
    return TRUE;
}

void ExtraWindow::UpdateDropTargetRect(HWND hWnd)
{
    UpdateDropTargetRectChild(hWnd);
    UnregisterCtx ctx{ hWnd };
    EnumChildWindows(hWnd, EnumChildProcUpdate, (LPARAM)&ctx);
}

bool IsWindowAbove(HWND a, HWND b)
{
    for (HWND h = a; h; h = GetWindow(h, GW_HWNDNEXT))
    {
        if (h == b)
            return true;
    }
    return false;
}

DropTarget ExtraWindow::FindDropTarget(POINT screenPt)
{
    std::vector<DropTarget*> sorted;
    for (auto& t : g_DropTargets)
        sorted.push_back(&t);

    std::sort(sorted.begin(), sorted.end(),
        [](DropTarget* a, DropTarget* b)
    {
        return IsWindowAbove(a->hRoot, b->hRoot);
    });

    for (auto* t : sorted)
    {
        if (PtInRect(&t->screenRect, screenPt))
            return *t;
    }
    return { nullptr, {0,0}, DropType::Unknown, nullptr, nullptr };
}

void ExtraWindow::UnregisterDropTarget(HWND hWnd)
{
    g_DropTargets.erase(
        std::remove_if(
            g_DropTargets.begin(),
            g_DropTargets.end(),
            [hWnd](const DropTarget& t)
    {
        return t.hWnd == hWnd;
    }
        ),
        g_DropTargets.end()
    );
}

static BOOL CALLBACK EnumChildProcUnregister(HWND hWnd, LPARAM lParam)
{
    auto* ctx = reinterpret_cast<UnregisterCtx*>(lParam);
    ExtraWindow::UnregisterDropTarget(hWnd);
    return TRUE;
}

void ExtraWindow::UnregisterDropTargetsOfWindow(HWND hMainWnd)
{
    UnregisterDropTarget(hMainWnd);

    UnregisterCtx ctx{ hMainWnd };
    EnumChildWindows(hMainWnd, EnumChildProcUnregister, (LPARAM)&ctx);
}

namespace
{
    constexpr const char* EntryClipMagic = "[FA2spEntryClip:v1]";

    const char* EntryClipKindName(EntryClipKind kind)
    {
        switch (kind)
        {
        case EntryClipKind::Event:        return "Event";
        case EntryClipKind::Action:       return "Action";
        case EntryClipKind::ScriptAction: return "ScriptAction";
        default:                          return "";
        }
    }

    EntryClipKind EntryClipKindFromName(const std::string& name)
    {
        if (_stricmp(name.c_str(), "Event") == 0)        return EntryClipKind::Event;
        if (_stricmp(name.c_str(), "Action") == 0)       return EntryClipKind::Action;
        if (_stricmp(name.c_str(), "ScriptAction") == 0) return EntryClipKind::ScriptAction;
        return EntryClipKind::None;
    }

    HWND GetEntryClipboardOwner()
    {
        auto pMainWnd = CFinalSunApp::Instance->m_pMainWnd;
        return pMainWnd ? pMainWnd->m_hWnd : nullptr;
    }

    void TrimLineInPlace(std::string& line)
    {
        while (!line.empty() && static_cast<unsigned char>(line.front()) <= 0x20)
            line.erase(line.begin());
        while (!line.empty() && static_cast<unsigned char>(line.back()) <= 0x20)
            line.pop_back();
    }
}

std::vector<FString> ExtraWindow::SplitKeepEmpty(const char* source, char separator)
{
    std::vector<FString> result;
    if (!source)
    {
        result.emplace_back("");
        return result;
    }

    const char* start = source;
    for (const char* p = source; ; ++p)
    {
        if (*p == separator || *p == '\0')
        {
            result.emplace_back(std::string(start, p - start));
            if (*p == '\0')
                break;
            start = p + 1;
        }
    }

    return result;
}

bool ExtraWindow::IsEntryClipboardShortcut(WPARAM vk)
{
    if (vk != 'X' && vk != 'C' && vk != 'V')
        return false;

    return (GetKeyState(VK_MENU) & 0x8000) != 0 &&
           (GetKeyState(VK_CONTROL) & 0x8000) == 0 &&
           (GetKeyState(VK_SHIFT) & 0x8000) == 0;
}

bool ExtraWindow::IsEntryClipboardShortcutChar(WPARAM ch)
{
    char c = static_cast<char>(ch);
    if (c >= 'A' && c <= 'Z')
        c = static_cast<char>(c - 'A' + 'a');

    return c == 'x' || c == 'c' || c == 'v';
}

WPARAM ExtraWindow::ShowEntryClipboardMenu(HWND hList, LPARAM clickPosition)
{
    POINT point{ GET_X_LPARAM(clickPosition), GET_Y_LPARAM(clickPosition) };
    RECT client;
    if (!GetClientRect(hList, &client) || !PtInRect(&client, point) || !ClientToScreen(hList, &point))
        return 0;

    HMENU menu = CreatePopupMenu();
    if (!menu)
        return 0;

    auto appendItem = [menu](UINT key, const char* translationKey, const char* defaultLabel)
    {
        FString label = Translations::TranslateOrDefault(translationKey, defaultLabel);
        // Reuse the Edit menu's translation with the entry-list shortcut.
        const int tab = label.Find('\t');
        if (tab >= 0)
            label.resize(tab);
        label += "\tAlt+";
        label += static_cast<char>(key);
        AppendMenuA(menu, MF_STRING, key, label);
    };

    appendItem('X', "Menu.Edit.Cut", "Cut");
    appendItem('C', "Menu.Edit.Copy", "Copy");
    appendItem('V', "Menu.Edit.Paste", "Paste");

    const UINT command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
        point.x, point.y, 0, hList, nullptr);
    DestroyMenu(menu);
    return IsWindow(hList) ? command : 0;
}

bool ExtraWindow::SetEntryClipboard(EntryClipKind kind, const std::vector<FString>& entries)
{
    if (kind == EntryClipKind::None || entries.empty())
        return false;

    std::string text;
    text.reserve(32 + entries.size() * 32);
    text += EntryClipMagic;
    text += "\r\nKind=";
    text += EntryClipKindName(kind);
    text += "\r\nCount=";
    text += std::to_string(entries.size());
    text += "\r\n";
    for (auto& entry : entries)
    {
        text += entry;
        text += "\r\n";
    }

    HGLOBAL hUnicode = GlobalAlloc(GMEM_MOVEABLE, (text.size() + 1) * sizeof(wchar_t));
    if (!hUnicode)
        return false;

    if (auto* wide = static_cast<wchar_t*>(GlobalLock(hUnicode)))
    {
        int wideLen = MultiByteToWideChar(CP_ACP, 0, text.c_str(), -1, wide,
            static_cast<int>(text.size() + 1));
        GlobalUnlock(hUnicode);
        if (wideLen <= 0)
        {
            GlobalFree(hUnicode);
            return false;
        }
    }
    else
    {
        GlobalFree(hUnicode);
        return false;
    }

    HGLOBAL hAnsi = GlobalAlloc(GMEM_MOVEABLE, text.size() + 1);
    if (hAnsi)
    {
        if (auto* ansi = static_cast<char*>(GlobalLock(hAnsi)))
        {
            memcpy(ansi, text.c_str(), text.size() + 1);
            GlobalUnlock(hAnsi);
        }
        else
        {
            GlobalFree(hAnsi);
            hAnsi = nullptr;
        }
    }

    if (!OpenClipboard(GetEntryClipboardOwner()))
    {
        GlobalFree(hUnicode);
        if (hAnsi) GlobalFree(hAnsi);
        return false;
    }

    EmptyClipboard();

    bool ok = SetClipboardData(CF_UNICODETEXT, hUnicode) != nullptr;
    if (ok)
        hUnicode = nullptr;

    if (hAnsi && SetClipboardData(CF_TEXT, hAnsi))
        hAnsi = nullptr;

    CloseClipboard();

    if (hUnicode) GlobalFree(hUnicode);
    if (hAnsi) GlobalFree(hAnsi);

    return ok;
}

bool ExtraWindow::GetEntryClipboard(EntryClipKind expectedKind, std::vector<FString>& entries)
{
    entries.clear();
    if (expectedKind == EntryClipKind::None)
        return false;

    if (!OpenClipboard(GetEntryClipboardOwner()))
        return false;

    std::string text;
    if (HANDLE hData = GetClipboardData(CF_UNICODETEXT))
    {
        if (auto* wide = static_cast<const wchar_t*>(GlobalLock(hData)))
        {
            int ansiLen = WideCharToMultiByte(CP_ACP, 0, wide, -1, nullptr, 0, nullptr, nullptr);
            if (ansiLen > 1)
            {
                std::vector<char> buffer(ansiLen);
                WideCharToMultiByte(CP_ACP, 0, wide, -1, buffer.data(), ansiLen, nullptr, nullptr);
                text.assign(buffer.data(), ansiLen - 1);
            }
            GlobalUnlock(hData);
        }
    }
    else if (HANDLE hAnsi = GetClipboardData(CF_TEXT))
    {
        if (auto* ansi = static_cast<const char*>(GlobalLock(hAnsi)))
        {
            text = ansi;
            GlobalUnlock(hAnsi);
        }
    }

    CloseClipboard();

    if (text.empty())
        return false;

    if (text.compare(0, 3, "\xEF\xBB\xBF") == 0)
        text.erase(0, 3);

    std::vector<std::string> lines;
    {
        std::string current;
        for (char ch : text)
        {
            if (ch == '\r')
                continue;
            if (ch == '\n')
            {
                lines.push_back(std::move(current));
                current.clear();
            }
            else
            {
                current += ch;
            }
        }
        lines.push_back(std::move(current));
    }

    bool magicFound = false;
    EntryClipKind foundKind = EntryClipKind::None;
    int declaredCount = -1;
    std::vector<FString> parsed;

    for (auto& raw : lines)
    {
        std::string line = raw;
        TrimLineInPlace(line);

        if (!magicFound)
        {
            if (line.empty())
                continue;
            if (_stricmp(line.c_str(), EntryClipMagic) != 0)
                return false;
            magicFound = true;
            continue;
        }

        if (line.empty())
            continue;

        if (_strnicmp(line.c_str(), "Kind=", 5) == 0)
        {
            foundKind = EntryClipKindFromName(line.substr(5));
            continue;
        }

        if (_strnicmp(line.c_str(), "Count=", 6) == 0)
        {
            declaredCount = atoi(line.c_str() + 6);
            continue;
        }

        parsed.emplace_back(line);
    }

    if (!magicFound || foundKind != expectedKind || parsed.empty())
        return false;

    if (declaredCount >= 0 && declaredCount != static_cast<int>(parsed.size()))
        return false;

    entries = std::move(parsed);
    return true;
}

bool ExtraWindow::IsPointOnIsoViewAndNotCovered(POINT ptScreen)
{
    if (!CFinalSunDlg::Instance) return false;
    auto hIsoView = CIsoView::GetInstance()->GetSafeHwnd();
    RECT rc;
    GetWindowRect(hIsoView, &rc);
    if (!PtInRect(&rc, ptScreen))
        return false;

    HWND hTop = WindowFromPoint(ptScreen);

    while (hTop && hTop != hIsoView)
    {
        hTop = GetParent(hTop);
    }

    return hTop == hIsoView;
}

FString ExtraWindow::GetScintillaText(HWND hScintilla)
{
    if (!hScintilla) return {};

    size_t len = ::SendMessage(hScintilla, SCI_GETTEXTLENGTH, 0, 0);
    FString text(len + 1, '\0');
    ::SendMessage(hScintilla, SCI_GETTEXT, len + 1, (LPARAM)text.data());
    text.resize(len);
    text.toANSI();

    return text;
}

void ExtraWindow::SetScintillaText(HWND hScintilla, FString& text)
{
    if (!hScintilla) return;

    text.toUTF8();
    SendMessage(hScintilla, SCI_SETTEXT, 0, text);
    ::SendMessage(hScintilla, SCI_EMPTYUNDOBUFFER, 0, 0);

    return;
}

bool ExtraWindow::HitTestListView(
    HWND hListView,
    POINT ptScreen,
    ListViewHitResult& out
)
{
    POINT ptClient = ptScreen;
    ScreenToClient(hListView, &ptClient);

    LVHITTESTINFO hti = {};
    hti.pt = ptClient;

    int item = ListView_SubItemHitTest(hListView, &hti);
    if (item < 0)
        return false;

    out.item = item;
    out.subItem = hti.iSubItem;
    out.flags = hti.flags;
    return true;
}

void ExtraWindow::UpdateListBoxHScroll(HWND hListBox)
{
    HDC hdc = GetDC(hListBox);
    HFONT hFont = (HFONT)SendMessage(hListBox, WM_GETFONT, 0, 0);
    HFONT old = (HFONT)SelectObject(hdc, hFont);

    int count = (int)SendMessage(hListBox, LB_GETCOUNT, 0, 0);
    int maxWidth = 0;

    for (int i = 0; i < count; ++i)
    {
        int len = (int)SendMessageW(hListBox, LB_GETTEXTLEN, i, 0);
        if (len <= 0) continue;

        std::wstring text(len + 1, L'\0');
        SendMessageW(hListBox, LB_GETTEXT, i, (LPARAM)text.data());

        SIZE sz{};
        GetTextExtentPoint32W(hdc, text.c_str(), len, &sz);
        maxWidth = MAX(maxWidth, (int)sz.cx);
    }

    SelectObject(hdc, old);
    ReleaseDC(hListBox, hdc);

    SendMessage(hListBox, LB_SETHORIZONTALEXTENT, maxWidth + 10, 0);
}

COLORREF ExtraWindow::GetTriggerColor(const FString& trigger)
{
    auto item = Logic::Current().ByID(trigger);
    auto color = item ? item->Color : map.GetColor("FA2spColors", trigger, CLR_INVALID);
    if (color == CLR_INVALID)
    {
        auto itr = CMapDataExt::WAETriggerColors.find(trigger);
        if (itr != CMapDataExt::WAETriggerColors.end())
        {
            return itr->second;
        }
    }
	return color;
}

void ExtraWindow::SetTriggerColor(const FString& trigger, COLORREF color)
{
    if (Logic::Current().ByID(trigger))
    {
        Logic::Current().SetColor(trigger, color);
        return;
    }
    if (color == CLR_INVALID)
    {
        map.DeleteKey("FA2spColors", trigger);
        return;
    }

    ppmfc::CString value;
    value.Format("%d,%d,%d", GetRValue(color), GetGValue(color), GetBValue(color));
    map.WriteString("FA2spColors", trigger, value);
}

ParamType ExtraWindow::GetParamType(const FString& paramIdx)
{
	auto intParamIdx = atoi(paramIdx);
	if (intParamIdx < 500)
    {
        if (paramIdx == "10")
        {
            return ParamType::CSF;
        }
        else if (paramIdx == "1")
        {
            return ParamType::Waypoint;
        }
        else if (paramIdx == "9")
        {
            return ParamType::Trigger;
        }
        else if (paramIdx == "15")
        {
            return ParamType::Team;
        }
        else if (paramIdx == "11")
        {
            return ParamType::Tag;
        }
    }
    else
    {
        auto atoms = FString::SplitString(fadata.GetString("NewParamTypes", paramIdx), 4);
        auto sectionName = atoms[0];
        auto& loadFrom = atoms[1]; 
        bool loadFromMapOrAi = (loadFrom == "3" || loadFrom == "map" || loadFrom == "7" || loadFrom == "ai+map" || loadFrom == "10" || loadFrom == "ai");
        bool loadFromMap = (loadFrom == "3" || loadFrom == "map");
        if (sectionName == "TeamTypes" && loadFromMapOrAi)
        {
            return ParamType::Team;
        }
        else if (sectionName == "TaskForces" && loadFromMapOrAi)
        {
            return ParamType::Taskforce;
        }
        else if (sectionName == "ScriptTypes" && loadFromMapOrAi)
        {
            return ParamType::Script;
        }
        else if (sectionName == "AITriggerTypes" && loadFromMapOrAi)
        {
            return ParamType::AITrigger;
        }
        else if ((sectionName == "Triggers" 
            || sectionName == "Actions" 
            || sectionName == "Events")
            && loadFromMap
        )
        {
            return ParamType::Trigger;
        }
        else if (sectionName == "Tags" && loadFromMap)
        {
            return ParamType::Tag;
        }
        else if (sectionName == "VariableNames" && loadFromMap)
        {
            return ParamType::LocalVariable;
        }
        else if (sectionName == "Themes" && (loadFrom == "6" || loadFrom == "theme"))
        {
            return ParamType::Theme;
        }
        else if (sectionName == "SoundList" && (loadFrom == "5" || loadFrom == "sound"))
        {
            return ParamType::Sound;
        }
        else if (sectionName == "DialogList" && (loadFrom == "8" || loadFrom == "eva"))
        {
            return ParamType::Eva;
        }
        else if (sectionName == "Animations" && (loadFromMap || loadFrom == "1" || loadFrom == "rules"))
        {
            return ParamType::Animation;
        }
    }

	return ParamType::None;
}

void HelpDlg::CreateHelpDlg(HWND& hParent, const FString& Title, const FString& Text)
{
    if (hDlg) return;

    hDlg = CreateDialogParam(
        static_cast<HINSTANCE>(FA2sp::hInstance),
        MAKEINTRESOURCE(334),
        hParent,
        HelpDlgProc,
        reinterpret_cast<LPARAM>(this)
    );

    if (hDlg)
    {
        ShowWindow(hDlg, SW_SHOW);
        hText = GetDlgItem(hDlg, 1000);
        SetWindowText(hDlg, Title);
        SetWindowText(hText, Text);
        ExtraWindow::SetEditControlFontSize(hText, 1.2f);

        RECT rect;
        GetClientRect(hDlg, &rect);
        origWndWidth = rect.right - rect.left;
        origWndHeight = rect.bottom - rect.top;
        minSizeSet = false;
    }
    else
    {
        Logger::Error("Failed to create HelpDlg.\n");
    }
}

BOOL CALLBACK HelpDlg::HelpDlgProc(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam)
{
    HelpDlg* self = nullptr;

    if (Msg == WM_INITDIALOG)
    {
        self = reinterpret_cast<HelpDlg*>(lParam);
        if (self == nullptr) return FALSE;

        self->hDlg = hWnd;
        SetWindowLongPtr(hWnd, GWLP_USERDATA, (LONG_PTR)self);
        return TRUE;
    }

    self = reinterpret_cast<HelpDlg*>(GetWindowLongPtr(hWnd, GWLP_USERDATA));
    if (self == nullptr)
        return FALSE;
    return self->HandleMsg(hWnd, Msg, wParam, lParam);
}

BOOL CALLBACK HelpDlg::HandleMsg(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam)
{
    switch (Msg)
    {
    case WM_INITDIALOG:
    {
        m_transparency.Init(hWnd, "HelpDlgOpacity");
        return TRUE;
    }
    case WM_GETMINMAXINFO: 
    {
        if (!minSizeSet) {
            int borderWidth = GetSystemMetrics(SM_CXBORDER);
            int borderHeight = GetSystemMetrics(SM_CYBORDER);
            int captionHeight = GetSystemMetrics(SM_CYCAPTION);
            minWndWidth = origWndWidth + 2 * borderWidth;
            minWndHeight = origWndHeight + captionHeight + 2 * borderHeight;
            minSizeSet = true;
        }
        MINMAXINFO* pMinMax = (MINMAXINFO*)lParam;
        pMinMax->ptMinTrackSize.x = minWndWidth;
        pMinMax->ptMinTrackSize.y = minWndHeight;
        return TRUE;
    }
    case WM_SIZE: 
    {
        int newWndWidth = LOWORD(lParam);
        int newWndHeight = HIWORD(lParam);

        RECT rect;
        GetWindowRect(hText, &rect);
        POINT topLeft = { rect.left, rect.top };
        ScreenToClient(hWnd, &topLeft);
        int newWidth = rect.right - rect.left + newWndWidth - origWndWidth;
        int newHeight = rect.bottom - rect.top + newWndHeight - origWndHeight;
        MoveWindow(hText, topLeft.x, topLeft.y, newWidth, newHeight, TRUE);

        origWndWidth = newWndWidth;
        origWndHeight = newWndHeight;
        break;
    }
    case WM_CLOSE:
    {
        CloseHelpDlg();
        return TRUE;
    }
    default:
    {
        if (m_transparency.HandleMessage(hWnd, Msg, wParam, lParam, "HelpDlgOpacity"))
        return TRUE;
    break;
    }
    }
    return FALSE;
}

void HelpDlg::CloseHelpDlg()
{
    EndDialog(hDlg, NULL);
    hDlg = NULL;
    hText = NULL;
}

TargetHighlighter::TargetHighlighter() = default;

TargetHighlighter::~TargetHighlighter() {
    Detach();
}

bool TargetHighlighter::RegisterWindowClassIfNeeded() {
    if (class_registered_) return true;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(WNDCLASSEXW);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"TargetHighlighterBorder";
    wc.hbrBackground = (HBRUSH)GetStockObject(NULL_BRUSH);

    window_class_atom_ = RegisterClassExW(&wc);
    if (window_class_atom_ == 0) {
        return false;
    }

    class_registered_ = true;
    return true;
}

HWND TargetHighlighter::CreateHighlightWindow(const RECT& rect) {
    int width = rect.right - rect.left;
    int height = rect.bottom - rect.top;

    if (width < 4 || height < 4) return nullptr;

    HWND hwnd = CreateWindowEx(
        WS_EX_TOPMOST |
        WS_EX_TOOLWINDOW |
        WS_EX_TRANSPARENT |
        WS_EX_NOACTIVATE,
        MAKEINTATOM(window_class_atom_),
        "",
        WS_POPUP,
        rect.left,
        rect.top,
        width,
        height,
        nullptr,
        nullptr,
        GetModuleHandle(nullptr),
        this
    );

    if (!hwnd) return nullptr;

    UpdateRegion(hwnd, width, height);

    ShowWindow(hwnd, SW_SHOWNA);
    return hwnd;
}

void TargetHighlighter::UpdateRegion(HWND hwnd, int width, int height)
{
    int t = border_thickness_;
    if (t <= 0) return;

    HRGN outer;
    HRGN inner;

    if (border_radius_ > 0) {
        outer = CreateRoundRectRgn(
            0, 0, width, height,
            border_radius_ * 2,
            border_radius_ * 2);

        inner = CreateRoundRectRgn(
            t, t, width - t, height - t,
            border_radius_ * 2,
            border_radius_ * 2);
    }
    else {
        outer = CreateRectRgn(0, 0, width, height);
        inner = CreateRectRgn(t, t, width - t, height - t);
    }

    CombineRgn(outer, outer, inner, RGN_DIFF);

    SetWindowRgn(hwnd, outer, TRUE);

    DeleteObject(inner);
}

void TargetHighlighter::Attach(DropTarget target) {
    Detach();

    auto hTarget = target.hWnd;
    if (!IsWindow(hTarget)) {
        return;
    }

    if (!RegisterWindowClassIfNeeded()) {
        return;
    }

    target_hwnd_ = hTarget;

    RECT rc{};

    if (target.type == DropType::BatchTriggerListView)
    {
        ListViewHitResult hit;
        POINT pt;
        GetCursorPos(&pt);
        if (ExtraWindow::HitTestListView(hTarget, pt, hit))
        {
            auto row = hit.item;
            auto col = hit.subItem;
            RECT sub{};
            sub.top = col;

            if (col == 0)
            {
                if (!ListView_GetItemRect(hTarget, row, &sub, LVIR_BOUNDS))
                {
                    target_hwnd_ = nullptr;
                    return;
                }

                int colWidth = ListView_GetColumnWidth(hTarget, 0);
                sub.right = sub.left + colWidth;
            }
            else
            {
                sub.top = col;

                if (!ListView_GetSubItemRect(hTarget, row, col, LVIR_BOUNDS, &sub))
                {
                    target_hwnd_ = nullptr;
                    return;
                }
            }

            POINT pt1{ sub.left, sub.top };
            POINT pt2{ sub.right, sub.bottom };

            ClientToScreen(hTarget, &pt1);
            ClientToScreen(hTarget, &pt2);

            rc.left = pt1.x;
            rc.top = pt1.y;
            rc.right = pt2.x;
            rc.bottom = pt2.y;

            col_ = col;
            row_ = row;
        }
        else
        {
            target_hwnd_ = nullptr;
            return;
        }
    }
    else
    {
        if (!GetWindowRect(target_hwnd_, &rc)) {
            target_hwnd_ = nullptr;
            return;
        }
    }

    highlight_hwnd_ = CreateHighlightWindow(rc);
    if (!highlight_hwnd_) {
        target_hwnd_ = nullptr;
    }
}

void TargetHighlighter::Detach() {
    DestroyHighlightWindow();
    target_hwnd_ = nullptr;
}

void TargetHighlighter::DestroyHighlightWindow() {
    if (highlight_hwnd_) {
        DestroyWindow(highlight_hwnd_);
        highlight_hwnd_ = nullptr;
    }
}

void TargetHighlighter::UpdatePosition() {
    if (!IsActive()) return;

    RECT rc{};
    if (!GetWindowRect(target_hwnd_, &rc)) {
        Detach();
        return;
    }

    int width = rc.right - rc.left;
    int height = rc.bottom - rc.top;

    SetWindowPos(
        highlight_hwnd_,
        HWND_TOPMOST,
        rc.left,
        rc.top,
        width,
        height,
        SWP_NOACTIVATE);

    UpdateRegion(highlight_hwnd_, width, height);
}

bool TargetHighlighter::IsSameTarget(DropTarget target)
{
    if (target.type == DropType::BatchTriggerListView)
    {
        ListViewHitResult hit;
        POINT pt;
        GetCursorPos(&pt);
        if (ExtraWindow::HitTestListView(target.hWnd, pt, hit))
        {
            auto row = hit.item;
            auto col = hit.subItem;
            return target.hWnd == target_hwnd_ && row_ == row && col_ == col;
        }
        else
        {
            return false;
        }
    }
    else
    {
        return target.hWnd == target_hwnd_;
    }
}

LRESULT CALLBACK TargetHighlighter::WndProc(
    HWND hwnd,
    UINT msg,
    WPARAM wParam,
    LPARAM lParam)
{
    TargetHighlighter* self = nullptr;

    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<TargetHighlighter*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA,
            reinterpret_cast<LONG_PTR>(self));
    }
    else {
        self = reinterpret_cast<TargetHighlighter*>(
            GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }

    switch (msg) {
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);

        RECT rc;
        GetClientRect(hwnd, &rc);

        HBRUSH brush = CreateSolidBrush(self->border_color_);
        FillRect(hdc, &rc, brush);
        DeleteObject(brush);

        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_NCHITTEST:
        return HTTRANSPARENT;

    case WM_ERASEBKGND:
        return 1;
    }

    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

bool LabelMatcher::Match(const char* target) const
{
    FString simple_target = target;

    if (!m_exactMatch)
    {
        simple_target.MakeUpper();
        simple_target = STDHelpers::ChineseTraditional_ToSimple(simple_target);
    }

    for (const auto& pattern : m_patterns)
    {
        if (MatchPattern(simple_target, pattern))
            return true;
    }
    return false;
}

void LabelMatcher::Build(const char* source)
{
    FString simple_source = source;

    if (!m_exactMatch)
    {
        simple_source.MakeUpper();
        simple_source = STDHelpers::ChineseTraditional_ToSimple(simple_source);
    }

    simple_source.Trim();

    auto splits = FString::SplitString(simple_source, "|");

    for (auto& split : splits)
    {
        Pattern pattern;
        pattern.atoms = FString::SplitString(split, "*");
        m_patterns.emplace_back(std::move(pattern));
    }
}

bool LabelMatcher::MatchPattern(const FString& target, const Pattern& pattern) const
{
    const auto& atoms = pattern.atoms;

    if (atoms.size() == 1)
    {
        const FString& atom = atoms[0];

        if (m_exactMatch)
        {
            return strcmp(target.c_str(), atom.c_str()) == 0;
        }
        else
        {
            return _mbsstr(
                (const unsigned char*)target.c_str(),
                (const unsigned char*)atom.c_str()
            ) != nullptr;
        }
    }

    const char* compare = target.c_str();

    for (size_t i = 0; i < atoms.size(); ++i)
    {
        const FString& atom = atoms[i];

        if (atom.empty())
            continue;

        const char* pSub = (const char*)_mbsstr(
            (const unsigned char*)compare,
            (const unsigned char*)atom.c_str()
        );

        if (!pSub)
            return false;

        if (m_exactMatch)
        {
            if (i == 0 && pSub != compare)
                return false;

            if (i == atoms.size() - 1)
            {
                size_t remainLen = strlen(pSub);
                if (remainLen != atom.length())
                    return false;
            }
        }
        compare = pSub + atom.length();
    }
    return true;
}

namespace VCBColorHelpers
{
    static inline double Linearize(double value)
    {
        return (value <= 0.03928) ? (value / 12.92) : pow((value + 0.055) / 1.055, 2.4);
    }

    double GetLuminance(COLORREF color)
    {
        double r = Linearize(GetRValue(color) * (1.0 / 255.0));
        double g = Linearize(GetGValue(color) * (1.0 / 255.0));
        double b = Linearize(GetBValue(color) * (1.0 / 255.0));
        return 0.2126 * r + 0.7152 * g + 0.0722 * b;
    }

    double GetContrastRatio(COLORREF foreground, COLORREF background)
    {
        double l1 = GetLuminance(foreground);
        double l2 = GetLuminance(background);
        double lighter = (l1 > l2) ? l1 : l2;
        double darker = (l1 > l2) ? l2 : l1;
        return (lighter + 0.05) / (darker + 0.05);
    }

    void RGBToHSL(COLORREF rgb, double& h, double& s, double& l)
    {
        double r = GetRValue(rgb) * (1.0 / 255.0);
        double g = GetGValue(rgb) * (1.0 / 255.0);
        double b = GetBValue(rgb) * (1.0 / 255.0);

        double max = (r > g) ? ((r > b) ? r : b) : ((g > b) ? g : b);
        double min = (r < g) ? ((r < b) ? r : b) : ((g < b) ? g : b);
        double delta = max - min;

        l = (max + min) * 0.5;

        if (delta == 0.0)
        {
            h = s = 0.0;
        }
        else
        {
            s = (l < 0.5) ? (delta / (max + min)) : (delta / (2.0 - max - min));

            double invDelta = 1.0 / delta;
            double deltaR = (((max - r) * (1.0 / 6.0)) + (delta * 0.5)) * invDelta;
            double deltaG = (((max - g) * (1.0 / 6.0)) + (delta * 0.5)) * invDelta;
            double deltaB = (((max - b) * (1.0 / 6.0)) + (delta * 0.5)) * invDelta;

            if (r == max)
                h = deltaB - deltaG;
            else if (g == max)
                h = 0.333333 + deltaR - deltaB;
            else
                h = 0.666667 + deltaG - deltaR;

            if (h < 0.0) h += 1.0;
            if (h > 1.0) h -= 1.0;
        }
    }

    static inline double HueToRGB(double p, double q, double t)
    {
        if (t < 0.0) t += 1.0;
        if (t > 1.0) t -= 1.0;
        if (t < 0.166667) return p + (q - p) * 6.0 * t;
        if (t < 0.5) return q;
        if (t < 0.666667) return p + (q - p) * (0.666667 - t) * 6.0;
        return p;
    }

    COLORREF HSLToRGB(double h, double s, double l)
    {
        double r, g, b;

        if (s == 0.0)
        {
            r = g = b = l;
        }
        else
        {
            double q = (l < 0.5) ? (l * (1.0 + s)) : (l + s - l * s);
            double p = 2.0 * l - q;
            r = HueToRGB(p, q, h + 0.333333);
            g = HueToRGB(p, q, h);
            b = HueToRGB(p, q, h - 0.333333);
        }

        return RGB((BYTE)(r * 255.0 + 0.5), (BYTE)(g * 255.0 + 0.5), (BYTE)(b * 255.0 + 0.5));
    }

    COLORREF EnsureContrast(COLORREF textColor, COLORREF backgroundColor, double minContrast)
    {
        double currentContrast = GetContrastRatio(textColor, backgroundColor);
        if (currentContrast >= minContrast)
            return textColor;

        double h, s, l;
        RGBToHSL(textColor, h, s, l);

        double bgLuminance = GetLuminance(backgroundColor);
        bool makeLighter = (bgLuminance < 0.5);

        double left = makeLighter ? l : 0.01;
        double right = makeLighter ? 0.99 : l;
        double bestL = l;

        for (int iter = 0; iter < 12; ++iter)
        {
            double mid = (left + right) * 0.5;
            COLORREF testColor = HSLToRGB(h, s, mid);
            double testContrast = GetContrastRatio(testColor, backgroundColor);

            if (testContrast >= minContrast)
            {
                bestL = mid;
                if (makeLighter)
                    right = mid;
                else
                    left = mid;
            }
            else
            {
                if (makeLighter)
                    left = mid;
                else
                    right = mid;
            }
        }

        return HSLToRGB(h, s, bestL);
    }
}

#define VCB_TIMER_SELECT   1
#define VCB_TIMER_RESTORE  2
#define VCB_TIMER_CLEARFIX 3
#define ITEM_HEIGHT  15

// The first item is the optional <none> row. Sorting caches store indices into
// this vector. Each control retains its own selection and filtered rows.
struct VirtualComboBoxEx::SharedItems
{
    std::vector<VCBItemEntry> entries;
    Logic::Kind kind = Logic::Kind::Count;
    uint64_t document = 0, version = 0;
    bool dash = false;
    FHashMap<int> byID;
    std::array<std::vector<int>, 4> sortedRows;
    DashIdSort dashIdSort = DashIdSort::Unchecked;
};

namespace
{
    void BindEntry(VCBItemEntry& entry, const Logic::Ptr& p, bool dash)
    {
        entry.Bind(p, dash);
        if (p->Id.Type == Logic::Kind::Trigger)
            entry.subtextSegments = CNewTrigger::GetTriggerEnableText(static_cast<const Trigger*>(p.get()));
        auto color = ExtraWindow::GetTriggerColor(p->ID);
        entry.textColor = color == CLR_INVALID ? color : VCBColorHelpers::EnsureContrast(color,
            ExtConfigs::EnableDarkMode ? RGB(32, 32, 32) : GetSysColor(COLOR_WINDOW), 3.0);
    }
}

void ExtraWindow::LoadMapLabelChoices(VirtualComboBoxEx& vcb, const char* section, bool includeNone, bool dash)
{
    const auto kind = Logic::SectionKind(section);
    if (kind == Logic::Kind::Count) return;
    auto& store = Logic::Current();
    using Model = VirtualComboBoxEx::SharedItems;
    static std::weak_ptr<Model> cache[Logic::KindCount][2];
    auto& slot = cache[Logic::Index(kind)][dash];
    auto model = slot.lock();
    if (!model || model->document != store.Document() || model->version != store.ListVersion(kind))
    {
        model = std::make_shared<Model>();
        model->kind = kind;
        model->document = store.Document();
        model->version = store.ListVersion(kind);
        model->dash = dash;
        const auto& choices = store.Sorted(kind);
        model->entries.reserve(choices.size() + 1);
        model->entries.emplace_back(kind == Logic::Kind::Tag ? "None" : "<none>");
        for (const auto& p : choices)
        {
            model->byID.emplace(p->ID, static_cast<int>(model->entries.size()));
            BindEntry(model->entries.emplace_back(), p, dash);
        }
        slot = model;
    }
    vcb.UseSharedItems(std::move(model), includeNone ? 0 : 1);
}

Logic::Handle VirtualComboBoxEx::ObjectAt(int index) const
{
    const auto entries = Items();
    if (index < 0 || index >= entries.size() || !entries[index].object) return {};
    return entries[index].object->Id;
}

int VirtualComboBoxEx::FindObject(const FString& id) const
{
    if (!m_sharedItems) return CB_ERR;
    auto it = m_sharedItems->byID.find(id);
    return it == m_sharedItems->byID.end() ? CB_ERR : it->second - m_sharedOffset;
}

void VirtualComboBoxEx::SelectReference(Logic::Handle source, Logic::Field field, const FString& fallback)
{
    const auto target = Logic::Current().Related(source, field);
    int row = target ? FindObject(target->ID) : CB_ERR;
    if (row < 0 && m_sharedItems && !m_sharedOffset &&
        (fallback.empty() || fallback == "<none>" || fallback == "None")) row = 0;
    SetCurSel(row);
    if (row < 0) SetEditText(fallback);
}

void VirtualComboBoxEx::LogicChanged(const Logic::Changes& changes)
{
    // Group by candidate model so renaming a team updates one row even with
    // several trigger dialogs open. Selection and filter stay local to a combo.
    std::map<std::shared_ptr<SharedItems>, std::vector<VirtualComboBoxEx*>> groups;
    for (const auto& [hwnd, combo] : VirtualComboBoxExMap)
        if (auto model = combo->m_sharedItems; model && model->kind != Logic::Kind::Count)
            groups[model].push_back(combo);
    auto& store = Logic::Current();
    std::vector<HWND> refresh;
    for (const auto& [model, controls] : groups)
    {
        const auto kind = model->kind;
        const auto first = changes.lower_bound({kind, {}});
        if (first == changes.end() || first->first.first != kind) continue;
        bool rebuild = model->document != store.Document();
        std::vector<int> changed;
        for (auto it = first; it != changes.end() && it->first.first == kind; ++it)
        {
            if (it->second.Structure) { rebuild = true; break; }
            if (!it->second.Display) continue;
            auto row = model->byID.find(it->first.second);
            if (row == model->byID.end()) continue;
            if (auto p = store.Resolve(it->second.Id))
            {
                BindEntry(model->entries[row->second], p, model->dash);
                changed.push_back(row->second);
            }
        }
        for (auto* combo : controls)
        {
            if (!combo->m_editorIndex || GetParent(combo->hCombo) == EditingWindow) continue;
            auto item = store.Resolve(combo->ObjectAt(combo->curSel));
            if (!item ? rebuild : changes.contains({kind, item->ID})) refresh.push_back(combo->hCombo);
        }
        if (rebuild)
        {
            for (auto* combo : controls)
                ExtraWindow::LoadMapLabelChoices(*combo, Logic::Section(kind), combo->m_sharedOffset == 0, model->dash);
            continue;
        }
        if (changed.empty()) continue;
        model->version = store.ListVersion(kind);
        for (auto& order : model->sortedRows) order.clear();
        model->dashIdSort = DashIdSort::Unchecked;
        for (auto* combo : controls)
        {
            combo->m_listDirty = true;
            combo->m_cachedMaxWidth = 0;
            const int selected = combo->curSel + combo->m_sharedOffset;
            if (combo->curSel >= 0 && std::find(changed.begin(), changed.end(), selected) != changed.end())
            {
                if (!combo->m_filterActive && !(combo->m_allowFreeText && GetFocus() == combo->hEdit))
                    SetWindowTextA(combo->hEdit, model->entries[selected].Text());
                combo->UpdateItemAppearance(combo->curSel, nullptr);
            }
            else if (IsWindowVisible(combo->hList))
                combo->RefreshList();
        }
    }
    // Rebind after all candidate models are current, since displaying an
    // editor can itself change which parameter controls are attached.
    for (auto hwnd : refresh)
    {
        auto it = VirtualComboBoxExMap.find(hwnd);
        if (it == VirtualComboBoxExMap.end()) continue;
        auto* combo = it->second;
        if (!combo->m_refreshEditor || !IsWindow(hwnd)) continue;
        if (combo->curSel < 0 && combo->GetCount() > 0)
            combo->SetCurSel(combo->GetAdjacentItemIndex(-1));
        TempValueHolder<HWND> origin(EditingWindow, GetParent(hwnd));
        combo->m_refreshEditor();
    }
}

std::span<const VCBItemEntry> VirtualComboBoxEx::Items() const
{
    if (m_sharedItems)
        return std::span(m_sharedItems->entries).subspan(m_sharedOffset);
    return items;
}

std::span<VCBItemEntry> VirtualComboBoxEx::MutableItems()
{
    if (m_sharedItems)
        return std::span(m_sharedItems->entries).subspan(m_sharedOffset);
    return items;
}

int VirtualComboBoxEx::m_itemHeight = ITEM_HEIGHT;
std::map<HWND, VirtualComboBoxEx*> VirtualComboBoxEx::VirtualComboBoxExMap;
VirtualComboBoxEx::VirtualComboBoxEx() {}
VirtualComboBoxEx::~VirtualComboBoxEx() { Detach(); }

COLORREF VirtualComboBoxEx::GetCurEditTextColor(HWND hCombo)
{
    auto itr = VirtualComboBoxExMap.find(hCombo);
    if (itr == VirtualComboBoxExMap.end())
        return CLR_INVALID;

    auto* pThis = itr->second;
    if (pThis->curSel < 0 || pThis->curSel >= (int)pThis->Items().size())
        return CLR_INVALID;

    return pThis->Items()[pThis->curSel].textColor;
}

void VirtualComboBoxEx::Attach(HWND hwnd, bool allowFreeText)
{
    Detach();
    hCombo = hwnd;

    COMBOBOXINFO cbi = { sizeof(cbi) };
    GetComboBoxInfo(hwnd, &cbi);

    hEdit = cbi.hwndItem;
    hList = cbi.hwndList;

    // Install the theme proc below ComboProc so virtual selection and edit
    // colors still take precedence over the default control behavior.
    if (ExtConfigs::EnableDarkMode)
        DarkTheme::AttachToComboBox(hCombo, true);

    SetWindowLongPtr(hCombo, GWLP_USERDATA, (LONG_PTR)this);
    oldComboProc = (WNDPROC)SetWindowLongPtr(hCombo, GWLP_WNDPROC, (LONG_PTR)ComboProc);

    SetWindowLongPtr(hEdit, GWLP_USERDATA, (LONG_PTR)this);
    oldEditProc = (WNDPROC)SetWindowLongPtr(hEdit, GWLP_WNDPROC, (LONG_PTR)EditProc);

    SetWindowLongPtr(hList, GWLP_USERDATA, (LONG_PTR)this);
    oldListProc = (WNDPROC)SetWindowLongPtr(hList, GWLP_WNDPROC, (LONG_PTR)ListProc);

    m_filterActive = false;
    m_filterText.clear();
    m_dashIdSort = DashIdSort::Unchecked;
    m_listDirty = true;
    m_programmaticDropdown = false;
    m_programmaticPostDropdown = false;
    m_sortMenuOpen = false;
    m_allowFreeText = allowFreeText;
    RefreshList(false);

	VirtualComboBoxExMap[hCombo] = this;
    if (ExtConfigs::EnableDarkMode)
        InvalidateRect(hCombo, nullptr, TRUE);
}

void VirtualComboBoxEx::SetAutoSearchRestriction(bool* restrict)
{
    m_allowFilter = restrict;
}

void VirtualComboBoxEx::EnableSortMenu(const char* key, const char* legacyKey)
{
    const char* sortKey = key ? key : "";
    if (m_sortKey == sortKey)
        return;

    m_sortKey = sortKey;
    m_sortOrder = key ? ExtraWindow::ReadLabelSort(key, legacyKey) : std::nullopt;
    m_listDirty = true;
    if (IsWindowVisible(hList))
        RefreshList();
}

void VirtualComboBoxEx::SetWindowHeight(HWND hwnd, LPARAM lParam)
{
    LPMEASUREITEMSTRUCT mis = (LPMEASUREITEMSTRUCT)lParam;
    mis->itemHeight = ITEM_HEIGHT * CFinalSunAppExt::ProgramScaleFactor;
    m_itemHeight = mis->itemHeight;
}

void VirtualComboBoxEx::Detach()
{
    m_editorIndex = nullptr;
    m_refreshEditor = {};
    if (m_hCurBrush)
    {
        DeleteObject(m_hCurBrush);
        m_hCurBrush = nullptr;
    }

    if (m_hGlyphFont)
    {
        DeleteObject(m_hGlyphFont);
        m_hGlyphFont = nullptr;
    }

    if (oldComboProc && IsWindow(hCombo) && GetWindowLongPtr(hCombo, GWLP_USERDATA) == (LONG_PTR)this)
        SetWindowLongPtr(hCombo, GWLP_WNDPROC, (LONG_PTR)oldComboProc);

    if (oldEditProc && IsWindow(hEdit) && GetWindowLongPtr(hEdit, GWLP_USERDATA) == (LONG_PTR)this)
        SetWindowLongPtr(hEdit, GWLP_WNDPROC, (LONG_PTR)oldEditProc);

    if (oldListProc && IsWindow(hList) && GetWindowLongPtr(hList, GWLP_USERDATA) == (LONG_PTR)this)
        SetWindowLongPtr(hList, GWLP_WNDPROC, (LONG_PTR)oldListProc);

	VirtualComboBoxExMap.erase(hCombo);

	hCombo = hEdit = hList = nullptr;
    m_sortKey.clear();
    m_sharedItems.reset();
    m_sharedOffset = 0;
}

void VirtualComboBoxEx::CopyFrom(const VirtualComboBoxEx& other, std::optional<bool> includeSharedNone)
{
    if (this == &other)
        return;

    if (other.m_sharedItems)
    {
        int offset = other.m_sharedOffset;
        if (includeSharedNone.has_value())
            offset = *includeSharedNone ? 0 : 1;
        const int width = m_showSubtext == other.m_showSubtext ? other.m_cachedMaxWidth : 0;
        UseSharedItems(other.m_sharedItems, offset, width);
    }
    else
    {
        const auto source = other.Items();
        const char* text = GetItemText(curSel);
        const FString selected = text ? text : "";
        m_sharedItems.reset();
        m_sharedOffset = 0;
        items.assign(source.begin(), source.end());
        m_dashIdSort = DashIdSort::Unchecked;
        m_cachedMaxWidth = other.m_cachedMaxWidth;
        curSel = selected.IsEmpty() ? -1 : FindStringExact(selected);
        pendingSelect = -1;
        m_listDirty = true;
        if (IsWindowVisible(hList))
            RefreshList();
    }
}

void VirtualComboBoxEx::UseSharedItems(std::shared_ptr<SharedItems> shared, int offset, int maxWidth)
{
    if (m_sharedItems == shared && m_sharedOffset == offset)
        return;

    const char* text = GetItemText(curSel);
    const FString selected = text ? text : "";
    const auto old = ObjectAt(curSel);
    m_sharedItems = std::move(shared);
    m_sharedOffset = offset;
    m_cachedMaxWidth = maxWidth;
    items.clear();
    if (old && m_sharedItems->kind != Logic::Kind::Count)
    {
        auto item = Logic::Current().Resolve(old);
        curSel = item ? FindObject(item->ID) : -1;
        if (!m_filterActive && hEdit) SetWindowTextA(hEdit, curSel < 0 ? "" : GetItemText(curSel));
    }
    else curSel = selected.IsEmpty() ? -1 : FindStringExact(selected);
    if (m_editorIndex) *m_editorIndex = curSel;
    pendingSelect = -1;
    m_listDirty = true;
    if (IsWindowVisible(hList))
        RefreshList();
}

void VirtualComboBoxEx::ShareItemsWithNone()
{
    if (m_sharedItems)
        return;

    auto shared = std::make_shared<SharedItems>();
    items.emplace(items.begin(), "<none>");
    shared->entries = std::move(items);
    m_sharedOffset = 1;
    m_sharedItems = std::move(shared);
    m_listDirty = true;
}

void VirtualComboBoxEx::EnsureOwnedItems()
{
    if (!m_sharedItems)
        return;

    const auto source = Items();
    items.assign(source.begin(), source.end());
    m_sharedItems.reset();
    m_sharedOffset = 0;
    m_dashIdSort = DashIdSort::Unchecked;
}

VirtualComboBoxEx::DashIdSort VirtualComboBoxEx::GetDashIdSort()
{
    auto& mode = m_sharedItems ? m_sharedItems->dashIdSort : m_dashIdSort;
    if (mode != DashIdSort::Unchecked)
        return mode;

    mode = DashIdSort::NoDashLabels;
    for (const auto& entry : Items())
    {
        const auto parts = SplitSortLabel(entry.Text());
        if (!parts.dashSeparated)
            continue;
        if (!IsDecimalSortId(parts.id))
        {
            mode = DashIdSort::Unsortable;
            break;
        }
        mode = DashIdSort::NumericIds;
    }
    return mode;
}

LabelSortOrder VirtualComboBoxEx::EffectiveSortOrder(DashIdSort mode) const
{
    return m_sortOrder.value_or(LabelSortOrder{ mode != DashIdSort::NumericIds, false });
}

void VirtualComboBoxEx::InvalidateSharedOrder()
{
    m_sharedItems->dashIdSort = DashIdSort::Unchecked;
    for (auto& rows : m_sharedItems->sortedRows)
        rows.clear();
}

void VirtualComboBoxEx::AddString(const char* str, COLORREF textColor, COLORREF backgroundColor, bool leftSideBackground)
{
    EnsureOwnedItems();
    VCBItemEntry e(str);

    COLORREF bgColorForContrast = backgroundColor;
    if (bgColorForContrast == CLR_INVALID)
    {
        if (ExtConfigs::EnableDarkMode)
            bgColorForContrast = RGB(32, 32, 32);
        else
            bgColorForContrast = GetSysColor(COLOR_WINDOW);
    }

    if (textColor != CLR_INVALID)
    {
        e.textColor = VCBColorHelpers::EnsureContrast(textColor, bgColorForContrast, 3.0);
    }
    else
    {
        e.textColor = CLR_INVALID;
    }

    e.backgroundColor = backgroundColor;
    e.leftSideBackground = leftSideBackground;
    if (!m_sortKey.empty())
        e.key = BuildKey(e.Text());
    items.push_back(std::move(e));

    if (!m_deferringDropWidth && m_dropWidthMode == DropWidth_AutoMax)
    {
        int thisWidth = CalcItemWidth(Items().size() - 1);
        if (m_cachedMaxWidth < thisWidth)
        {
            m_cachedMaxWidth = thisWidth;
            UpdateDropWidth();
        }
    }

    m_dashIdSort = DashIdSort::Unchecked;
    m_listDirty = true;
    if (!m_deferringDropWidth && IsWindowVisible(hList))
        RefreshList();
}

void VirtualComboBoxEx::AddSubtextString(const char* text, const std::vector<SubtextSegment>& segments, COLORREF textColor, COLORREF backgroundColor)
{
    EnsureOwnedItems();
    VCBItemEntry e(text);
    e.subtextSegments = segments;

    COLORREF bgColorForContrast = backgroundColor;
    if (bgColorForContrast == CLR_INVALID)
    {
        if (ExtConfigs::EnableDarkMode)
            bgColorForContrast = RGB(32, 32, 32);
        else
            bgColorForContrast = GetSysColor(COLOR_WINDOW);
    }

    if (textColor != CLR_INVALID)
    {
        e.textColor = VCBColorHelpers::EnsureContrast(textColor, bgColorForContrast, 3.0);
    }
    else
    {
        e.textColor = CLR_INVALID;
    }

    e.backgroundColor = backgroundColor;
    if (!m_sortKey.empty())
        e.key = BuildKey(e.Text());
    items.push_back(std::move(e));

    if (!m_deferringDropWidth && m_dropWidthMode == DropWidth_AutoMax)
    {
        int thisWidth = CalcItemWidth(Items().size() - 1);
        if (m_cachedMaxWidth < thisWidth)
        {
            m_cachedMaxWidth = thisWidth;
            UpdateDropWidth();
        }
    }

    m_dashIdSort = DashIdSort::Unchecked;
    m_listDirty = true;
    if (!m_deferringDropWidth && IsWindowVisible(hList))
        RefreshList();
}

void VirtualComboBoxEx::AddStrings(const std::vector<FString>& ret, const char* oriText)
{
    EnsureOwnedItems();
    if (ret.empty())
        return;

    int index = -1;

    items.reserve(Items().size() + ret.size());

    int base = (int)Items().size();

    if (oriText)
    {
        for (size_t i = 0; i < ret.size(); ++i)
        {
            if (ret[i] == oriText)
                index = base + (int)i;

            VCBItemEntry e(ret[i]);
            if (!m_sortKey.empty())
                e.key = BuildKey(e.Text());

            items.push_back(std::move(e));
        }
    }
    else
    {
        for (size_t i = 0; i < ret.size(); ++i)
        {
            VCBItemEntry e(ret[i]);
            if (!m_sortKey.empty())
                e.key = BuildKey(e.Text());

            items.push_back(std::move(e));
        }
    }

    m_cachedMaxWidth = 0;
    m_dashIdSort = DashIdSort::Unchecked;
    m_listDirty = true;
    RefreshList(false);

    if(oriText)
        SendMessage(hCombo, CB_SETCURSEL, index, NULL);
}

void VirtualComboBoxEx::AddBatch(size_t count, const std::function<void()>& addItems)
{
    if (count == 0)
        return;

    items.reserve(Items().size() + count);
    {
        TempValueHolder<bool> deferWidth(m_deferringDropWidth, true);
        addItems();
    }

    if (!m_deferringDropWidth && m_dropWidthMode == DropWidth_AutoMax)
    {
        m_cachedMaxWidth = 0;
        UpdateDropWidth();
    }
    if (!m_deferringDropWidth && IsWindowVisible(hList))
        RefreshList();
}

int VirtualComboBoxEx::InsertString(int index, const char* str, COLORREF textColor, COLORREF backgroundColor, bool leftSideBackground)
{
    EnsureOwnedItems();
    if (!str)
        return -1;

    if (index < 0 || index >(int)Items().size())
        index = (int)Items().size();

    VCBItemEntry e(str);

    COLORREF bgColorForContrast = backgroundColor;
    if (bgColorForContrast == CLR_INVALID)
    {
        if (ExtConfigs::EnableDarkMode)
            bgColorForContrast = RGB(32, 32, 32);
        else
            bgColorForContrast = GetSysColor(COLOR_WINDOW);
    }

    if (textColor != CLR_INVALID)
    {
        e.textColor = VCBColorHelpers::EnsureContrast(textColor, bgColorForContrast, 3.0);
    }
    else
    {
        e.textColor = CLR_INVALID;
    }

    e.backgroundColor = backgroundColor;
    e.leftSideBackground = leftSideBackground;
    if (!m_sortKey.empty())
        e.key = BuildKey(e.Text());

    items.insert(items.begin() + index, std::move(e));

    if (m_dropWidthMode == VirtualComboBoxEx::DropWidthMode::DropWidth_AutoMax)
    {
        int thisWidth = CalcItemWidth(index);
        if (m_cachedMaxWidth < thisWidth)
        {
            m_cachedMaxWidth = thisWidth;
            UpdateDropWidth();
        }
    }

    m_dashIdSort = DashIdSort::Unchecked;
    m_listDirty = true;
    if (!m_deferringDropWidth && IsWindowVisible(hList))
        RefreshList();

    return index;
}

int VirtualComboBoxEx::ReplaceString(int index, const char* str, COLORREF textColor, COLORREF backgroundColor, bool leftSideBackground)
{
    if (!str)
        return -1;

    if (index < 0 || index >= (int)Items().size())
        return -1;

    auto& oldItem = MutableItems()[index];
    if (oldItem.object) return index;
    const FString previousText = oldItem.Text();
    VCBItemEntry e(str);

    COLORREF bgColorForContrast = backgroundColor;
    if (bgColorForContrast == CLR_INVALID)
    {
        if (ExtConfigs::EnableDarkMode)
            bgColorForContrast = RGB(32, 32, 32);
        else
            bgColorForContrast = GetSysColor(COLOR_WINDOW);
    }

    if (textColor != CLR_INVALID)
    {
        e.textColor = VCBColorHelpers::EnsureContrast(textColor, bgColorForContrast, 3.0);
    }
    else
    {
        e.textColor = CLR_INVALID;
    }

    e.backgroundColor = backgroundColor;
    e.leftSideBackground = leftSideBackground;
    e.subtextSegments = oldItem.subtextSegments;
    if (!m_sortKey.empty())
        e.key = BuildKey(e.Text());

    oldItem = std::move(e);
    if (m_sharedItems)
    {
        InvalidateSharedOrder();
        const int sharedIndex = index + m_sharedOffset;
        for (const auto& [hwnd, combo] : VirtualComboBoxExMap)
            if (combo->m_sharedItems == m_sharedItems && sharedIndex >= combo->m_sharedOffset)
                combo->UpdateItemAppearance(sharedIndex - combo->m_sharedOffset, &previousText);
    }
    else
        UpdateItemAppearance(index, &previousText);

    return index;
}

int VirtualComboBoxEx::ReplaceSubtext(int index, const std::vector<SubtextSegment>& segments)
{
    if (index < 0 || index >= (int)Items().size())
        return -1;

    MutableItems()[index].subtextSegments = segments;
    if (m_sharedItems)
    {
        const int sharedIndex = index + m_sharedOffset;
        for (const auto& [hwnd, combo] : VirtualComboBoxExMap)
            if (combo->m_sharedItems == m_sharedItems && sharedIndex >= combo->m_sharedOffset)
                combo->UpdateItemAppearance(sharedIndex - combo->m_sharedOffset, nullptr);
    }
    else
        UpdateItemAppearance(index, nullptr);

    return index;
}

void VirtualComboBoxEx::SetItemColors(int index, COLORREF textColor, COLORREF backgroundColor, bool leftSideBackground)
{
    if (index < 0 || index >= (int)Items().size())
        return;

    COLORREF bgColorForContrast = backgroundColor;
    if (bgColorForContrast == CLR_INVALID)
    {
        if (ExtConfigs::EnableDarkMode)
            bgColorForContrast = RGB(32, 32, 32);
        else
            bgColorForContrast = GetSysColor(COLOR_WINDOW);
    }

    if (textColor != CLR_INVALID)
    {
        MutableItems()[index].textColor = VCBColorHelpers::EnsureContrast(textColor, bgColorForContrast, 3.0);
    }
    else
    {
        MutableItems()[index].textColor = CLR_INVALID;
    }

    MutableItems()[index].backgroundColor = backgroundColor;
    MutableItems()[index].leftSideBackground = leftSideBackground;

    if (m_sharedItems)
    {
        const int sharedIndex = index + m_sharedOffset;
        for (const auto& [hwnd, combo] : VirtualComboBoxExMap)
            if (combo->m_sharedItems == m_sharedItems && sharedIndex >= combo->m_sharedOffset)
                combo->UpdateItemAppearance(sharedIndex - combo->m_sharedOffset, nullptr);
    }
    else
        UpdateItemAppearance(index, nullptr);
}

void VirtualComboBoxEx::UpdateItemAppearance(int index, const FString* previousText)
{
    const auto& item = Items()[index];
    if (previousText)
    {
        m_dashIdSort = DashIdSort::Unchecked;
        m_listDirty = true;
        if (index == curSel || (!m_filterActive && *previousText == GetEditText()))
        {
            if (!m_filterActive)
                SetWindowTextA(hEdit, item.Text());
        }
    }

    if (index == curSel)
    {
        if (m_hCurBrush)
        {
            DeleteObject(m_hCurBrush);
            m_hCurBrush = nullptr;
        }
        if (item.backgroundColor != CLR_INVALID && !item.leftSideBackground)
            m_hCurBrush = CreateSolidBrush(item.backgroundColor);
        InvalidateRect(hEdit, nullptr, TRUE);
    }

    if (m_dropWidthMode == DropWidth_AutoMax && IsWindow(hCombo))
    {
        const int width = CalcItemWidth(index);
        if (width > m_cachedMaxWidth)
        {
            m_cachedMaxWidth = width;
            UpdateDropWidth();
        }
    }

    if (IsWindowVisible(hList))
    {
        RefreshList();
        InvalidateRect(hList, nullptr, TRUE);
    }
}

void VirtualComboBoxEx::GetItemColors(int index, COLORREF& textColor, COLORREF& backgroundColor) const
{
    if (index >= 0 && index < (int)Items().size())
    {
        textColor = Items()[index].textColor;
        backgroundColor = Items()[index].backgroundColor;
    }
    else
    {
        textColor = CLR_INVALID;
        backgroundColor = CLR_INVALID;
    }
}

void VirtualComboBoxEx::Clear()
{
    if (m_hCurBrush)
    {
        DeleteObject(m_hCurBrush);
        m_hCurBrush = nullptr;
    }
    items.clear();
    m_sharedItems.reset();
    m_sharedOffset = 0;
    curSel = pendingSelect = -1;
    m_cachedMaxWidth = 0;
    m_dashIdSort = DashIdSort::Unchecked;
    m_listDirty = true;
    if (m_sortKey.empty() || IsWindowVisible(hList))
        RefreshList(false);
}

int VirtualComboBoxEx::GetCurSel() const
{
    return curSel;
}

void VirtualComboBoxEx::SetCurSel(int idx)
{
    SendMessage(hCombo, CB_SETCURSEL, idx, NULL);
}

static void SortLabelRows(std::span<VCBItemEntry> entries, std::vector<int>& rows,
    LabelSortOrder order, bool numericIds)
{
    struct IdKey
    {
        std::string_view text;
        bool numeric = false;
    };
    std::vector<IdKey> ids;
    if (order.byName)
    {
        for (int index : rows)
        {
            auto& item = entries[index];
            if (item.key.original != item.Text())
                item.key = BuildKey(item.Text());
        }
    }
    else
    {
        ids.resize(entries.size());
        for (int index : rows)
        {
            const auto id = SplitSortLabel(entries[index].Text()).id;
            ids[index] = { id, numericIds && IsDecimalSortId(id) };
        }
    }

    const auto isPlaceholder = [](const FString& text) {
        return text.IsEmpty() || text[0] == '<' || text == "None";
    };
    std::stable_sort(rows.begin(), rows.end(), [&](int left, int right) {
        const auto& a = entries[left];
        const auto& b = entries[right];
        const bool aPlaceholder = isPlaceholder(a.Text());
        const bool bPlaceholder = isPlaceholder(b.Text());
        if (aPlaceholder || bPlaceholder)
            return aPlaceholder && !bPlaceholder;

        const int first = order.descending ? right : left;
        const int second = order.descending ? left : right;
        if (order.byName)
            return CompareKey(entries[first].key, entries[second].key);

        const auto& firstId = ids[first];
        const auto& secondId = ids[second];
        if (firstId.numeric != secondId.numeric)
            return firstId.numeric;
        if (firstId.numeric)
        {
            const int cmp = CompareNumber(firstId.text, secondId.text);
            if (cmp != 0)
                return cmp < 0;
        }
        else if (firstId.text != secondId.text)
        {
            return firstId.text < secondId.text;
        }

        return entries[first].Text() < entries[second].Text();
    });
}

bool VirtualComboBoxEx::CanDeferList() const
{
    // Editable combos display the selection in a separate edit control.
    // Other styles may need the native selected row even when closed.
    return hEdit && hEdit != hCombo && hList && !IsWindowVisible(hList);
}

void VirtualComboBoxEx::RefreshList(bool requireNative)
{
    if (m_listDirty)
        RebuildRows();
    if (m_nativeListDirty && (requireNative || !CanDeferList()))
    {
        m_nativeListDirty = false;
        SyncListCount();
    }
}

void VirtualComboBoxEx::RebuildRows()
{
    m_listDirty = false;
    m_nativeListDirty = true;
    filtered.clear();
    const auto entries = Items();
    filtered.reserve(entries.size());

    std::optional<LabelMatcher> matcher;
    if (m_filterActive && !m_filterText.IsEmpty())
        matcher.emplace(m_filterText.c_str());

    const auto mode = m_sortKey.empty() ? DashIdSort::NoDashLabels : GetDashIdSort();
    const bool canSort = !m_sortKey.empty() && mode != DashIdSort::Unsortable;
    const bool numericIds = mode == DashIdSort::NumericIds;
    const auto order = EffectiveSortOrder(mode);
    if (m_sharedItems && canSort)
    {
        auto& shared = *m_sharedItems;
        auto& rows = shared.sortedRows[2 * order.byName + order.descending];
        if (rows.empty())
        {
            rows.resize(shared.entries.size());
            std::iota(rows.begin(), rows.end(), 0);
            SortLabelRows(shared.entries, rows, order, numericIds);
        }
        for (int row : rows)
        {
            const int index = row - m_sharedOffset;
            if (index >= 0 && (!matcher || matcher->Match(entries[index].Text())))
                filtered.push_back(index);
        }
    }
    else
    {
        for (int index = 0; index < (int)entries.size(); ++index)
            if (!matcher || matcher->Match(entries[index].Text()))
                filtered.push_back(index);

        if (canSort)
            SortLabelRows(MutableItems(), filtered, order, numericIds);
    }
}

int VirtualComboBoxEx::FindVisibleRow(int itemIndex) const
{
    if (itemIndex < 0)
        return LB_ERR;
    const auto it = std::find(filtered.begin(), filtered.end(), itemIndex);
    return it == filtered.end() ? LB_ERR : (int)(it - filtered.begin());
}

void VirtualComboBoxEx::SyncListCount()
{
    if (!hList)
        return;

    TempValueHolder<bool> fixingSelection(m_inFixSelection, true);
    int count = (int)SendMessage(hList, LB_GETCOUNT, 0, 0);
    const int wanted = (int)filtered.size();
    if (count != wanted)
    {
        SendMessage(hList, WM_SETREDRAW, FALSE, 0);
        // Rows are identical placeholders. Only the filtered index maps them
        // to actual items. Keep the common prefix when the filter changes.
        if (count < 0 || count - wanted > wanted)
        {
            SendMessage(hList, LB_RESETCONTENT, 0, 0);
            count = 0;
        }
        if (count < wanted)
        {
            const int added = wanted - count;
            SendMessage(hList, LB_INITSTORAGE, added, added * 32);
            for (int i = 0; i < added; ++i)
                SendMessageA(hList, LB_ADDSTRING, 0, (LPARAM)"");
        }
        else
        {
            while (count > wanted)
                SendMessage(hList, LB_DELETESTRING, --count, 0);
        }
        if (wanted)
            SendMessage(hList, LB_SETTOPINDEX, 0, 0);
        SendMessage(hList, WM_SETREDRAW, TRUE, 0);
    }

    SendMessage(hList, LB_SETCURSEL, FindVisibleRow(curSel), 0);
    InvalidateRect(hList, nullptr, TRUE);
    UpdateDropWidth();
}

void VirtualComboBoxEx::Filter(const char* text)
{
    if (m_preFilterCallback)
    {
        DWORD selStart = 0, selEnd = 0;
        SendMessage(hEdit, EM_GETSEL, (WPARAM)&selStart, (LPARAM)&selEnd);
        m_preFilterCallback();
        SendMessage(hEdit, EM_SETSEL, selStart, selEnd);
    }

    if (!m_EnterKeyPressed 
        && (m_allowFilter && !*m_allowFilter || ExtConfigs::SearchCombobox_Disabled)
        && !m_filterActive)
        return;

    m_filterText = text ? text : "";
    m_filterActive = !m_filterText.IsEmpty() || IsWindowVisible(hList);
    m_listDirty = true;
    RefreshList();

    if (!filtered.empty())
    {
        m_programmaticDropdown = true;
        SendMessage(hCombo, CB_SHOWDROPDOWN, TRUE, 0);
        m_programmaticDropdown = false;
        HCURSOR hCursor = LoadCursor(NULL, IDC_ARROW);
        SetCursor(hCursor);
    }
    else if (!IsWindowVisible(hList))
    {
        m_filterActive = false;
        m_filterText.clear();
        m_listDirty = true;
    }
}

int VirtualComboBoxEx::GetCount() const
{
    return (int)Items().size();
}

void VirtualComboBoxEx::AdjustCurSel(int& selectedIndex)
{
    int count = GetCount();
    if (selectedIndex < 0)
        selectedIndex = 0;
    if (selectedIndex > count - 1)
        selectedIndex = count - 1;
    SetCurSel(selectedIndex);
}

int VirtualComboBoxEx::GetFilteredCount() const
{
    return (int)filtered.size();
}

const char* VirtualComboBoxEx::GetItemText(int index) const
{
    if (index < 0 || index >= (int)Items().size())
        return nullptr;

    return Items()[index].Text();
}

const char* VirtualComboBoxEx::GetEditText() const
{
    static char text[512];
    memset(text, 0, sizeof(text));
    GetWindowTextA(hEdit, text, sizeof(text));
    return text;
}

void VirtualComboBoxEx::SetEditText(const char* text) const
{
    SetWindowTextA(hEdit, text);
}

const char* VirtualComboBoxEx::GetFilteredText(int index) const
{
    if (index < 0 || index >= (int)filtered.size())
        return nullptr;

    return Items()[filtered[index]].Text();
}

const char* VirtualComboBoxEx::GetSelectedText(bool allowEdit) const
{
    if (allowEdit)
    {
        return GetEditText();
    }

    if (curSel < 0 || curSel >= (int)Items().size())
    {
        return "";
    }    

    return Items()[curSel].Text();
}

int VirtualComboBoxEx::FindStringExact(const char* str) const
{
    if (!str) return CB_ERR;

    if (m_sharedItems)
    {
        // Native CB_FINDSTRINGEXACT callers still pass a full label.
        // Resolve the ID prefix before falling back to a literal search.
        const auto key = std::string_view(str);
        const int row = FindObject(FString(key.substr(0, key.find(' '))));
        if (row >= 0 && row < Items().size() && Items()[row].Text() == str)
            return row;
    }

    for (int i = 0; i < (int)Items().size(); ++i)
    {
        if (strcmp(Items()[i].Text(), str) == 0)
            return i;
    }
    return CB_ERR;
}

int VirtualComboBoxEx::FindStringExactStart(const char* str) const
{
    if (!str) return CB_ERR;

    for (int i = 0; i < (int)Items().size(); ++i)
    {
        if (Items()[i].Text().starts_with(str))
            return i;
    }
    return CB_ERR;
}

int VirtualComboBoxEx::FindString(const char* str) const
{
    if (!str) return CB_ERR;

    LabelMatcher matcher(str);
    for (int i = 0; i < (int)Items().size(); ++i)
    {
        if (matcher.Match(Items()[i].Text()))
            return i;
    }
    return CB_ERR;
}

int VirtualComboBoxEx::DeleteString(int index)
{
    if (index < 0 || index >= (int)Items().size())
        return -1;

    if (m_sharedItems && index + m_sharedOffset > 0)
    {
        const auto model = m_sharedItems;
        auto& shared = *model;
        const int sharedIndex = index + m_sharedOffset;
        shared.entries.erase(shared.entries.begin() + sharedIndex);
        InvalidateSharedOrder();
        // Adjust each subscriber before the next paint can use its old rows.
        for (const auto& [hwnd, combo] : VirtualComboBoxExMap)
        {
            if (combo->m_sharedItems == model)
                combo->UpdateSelectionAfterDeletion(sharedIndex - combo->m_sharedOffset);
        }
    }
    else
    {
        EnsureOwnedItems();
        items.erase(items.begin() + index);
        UpdateSelectionAfterDeletion(index);
    }

    return (int)Items().size();
}

void VirtualComboBoxEx::UpdateSelectionAfterDeletion(int index)
{
    if (curSel == index)
    {
        curSel = -1;
        if (m_hCurBrush)
        {
            DeleteObject(m_hCurBrush);
            m_hCurBrush = nullptr;
        }
        InvalidateRect(hEdit, nullptr, TRUE);
    }
    else if (curSel > index)
        --curSel;

    if (pendingSelect == index)
        pendingSelect = -1;
    else if (pendingSelect > index)
        --pendingSelect;

    m_dashIdSort = DashIdSort::Unchecked;
    m_listDirty = true;
    if (IsWindowVisible(hList))
        RefreshList();
}

int VirtualComboBoxEx::CalcMaxItemWidth()
{
    HDC hdc = GetDC(hCombo);

    HFONT hFont = (HFONT)SendMessage(hCombo, WM_GETFONT, 0, 0);
    HFONT oldFont = (HFONT)SelectObject(hdc, hFont);

    float scale = CFinalSunAppExt::ProgramScaleFactor;

    TEXTMETRIC tm;
    GetTextMetrics(hdc, &tm);
	int glyphSize = std::max(6, int(tm.tmHeight * 3) / 5);
	int glyphGap = 1;

	SIZE sz = {};
	int maxW = 0;

    for (const auto& s : Items())
    {
        GetTextExtentPoint32A(hdc, s.Text(), (int)s.Text().length(), &sz);
        int itemW = sz.cx;

        if (m_showSubtext && !s.subtextSegments.empty())
        {
            int subWidth = 0;
            for (size_t i = 0; i < s.subtextSegments.size(); ++i)
            {
                int w = (s.subtextSegments[i].type == SubtextGlyph::Space) ? (glyphSize / 2) : glyphSize;
                if (i + 1 < s.subtextSegments.size())
                    w += glyphGap;
                subWidth += w;
            }
            itemW += subWidth + (int)(10 * scale);
        }

        if (itemW > maxW)
            maxW = itemW;
        if (maxW >= ExtConfigs::AdjustDropdownWidth_Max)
            break;
    }

    SelectObject(hdc, oldFont);
    ReleaseDC(hCombo, hdc);

    maxW += (int)(12 * scale);
    maxW += GetSystemMetrics(SM_CXVSCROLL);

    maxW = std::min(maxW, ExtConfigs::AdjustDropdownWidth_Max);

    return maxW;
}

int VirtualComboBoxEx::CalcItemWidth(int index)
{
    // A pending full measurement must include earlier entries. Measuring
    // only a later insertion would turn a partial width into a cache hit.
    if (!m_cachedMaxWidth && m_nativeListDirty && CanDeferList())
        return 0;
    if (index < 0 || index >= (int)Items().size())
        return 0;

    HDC hdc = GetDC(hCombo);

    HFONT hFont = (HFONT)SendMessage(hCombo, WM_GETFONT, 0, 0);
    HFONT oldFont = (HFONT)SelectObject(hdc, hFont);

    float scale = CFinalSunAppExt::ProgramScaleFactor;

    SIZE sz = {};
    GetTextExtentPoint32A(hdc, Items()[index].Text(), (int)Items()[index].Text().length(), &sz);
    int maxW = sz.cx;

    static const std::vector<SubtextSegment> noSegments;
    const auto& segments = m_showSubtext ? Items()[index].subtextSegments : noSegments;
    if (!segments.empty())
    {
        TEXTMETRIC tm;
        GetTextMetrics(hdc, &tm);
		int glyphSize = std::max(6, int(tm.tmHeight * 3) / 5);
		float scale = CFinalSunAppExt::ProgramScaleFactor;
		int glyphGap = 1;

		int subWidth = 0;
		for (size_t i = 0; i < segments.size(); ++i)
        {
            int w = (segments[i].type == SubtextGlyph::Space) ? (glyphSize / 2) : glyphSize;
            if (i + 1 < segments.size())
                w += glyphGap;
            subWidth += w;
        }
        maxW += subWidth + (int)(10 * scale);
    }

    SelectObject(hdc, oldFont);
    ReleaseDC(hCombo, hdc);

    maxW += (int)(12 * scale);
    maxW += GetSystemMetrics(SM_CXVSCROLL);

    maxW = std::min(maxW, ExtConfigs::AdjustDropdownWidth_Max);

    return maxW;
}

void VirtualComboBoxEx::UpdateDropWidth()
{
    if (!hCombo) return;

    int width = 0;

    if (m_dropWidthMode == VirtualComboBoxEx::DropWidthMode::DropWidth_FollowCombo)
    {
        RECT rc;
        GetWindowRect(hCombo, &rc);
        width = rc.right - rc.left;
    }
    else
    {
        if (m_cachedMaxWidth == 0)
            m_cachedMaxWidth = CalcMaxItemWidth();

        width = m_cachedMaxWidth;
    }

    SendMessage(hCombo, CB_SETDROPPEDWIDTH, width, 0);
}

void VirtualComboBoxEx::SetDropWidthMode(DropWidthMode mode)
{
    m_dropWidthMode = mode;
    UpdateDropWidth();
}

int VirtualComboBoxEx::GetAdjacentItemIndex(int index)
{
    RefreshList(false);
    const int row = FindVisibleRow(index);
    if (row == LB_ERR)
        return filtered.empty() ? -1 : filtered.front();
    if (row + 1 < (int)filtered.size())
        return filtered[row + 1];
    return row > 0 ? filtered[row - 1] : -1;
}

void VirtualComboBoxEx::ShowSortMenu(POINT point)
{
    const HWND owner = hCombo;
    const bool wasDropped = IsWindowVisible(hList);
    const std::string key = m_sortKey;
    m_sortMenuOpen = true;
    const auto order = ExtraWindow::ShowLabelSortMenu(owner, point, EffectiveSortOrder(GetDashIdSort()));
    const auto binding = VirtualComboBoxExMap.find(owner);
    if (binding == VirtualComboBoxExMap.end() || binding->second != this)
        return;

    m_sortMenuOpen = false;
    if (order && m_sortKey == key && GetDashIdSort() != DashIdSort::Unsortable)
    {
        ExtraWindow::WriteLabelSort(key.c_str(), *order);
        for (const auto& [hwnd, combo] : VirtualComboBoxExMap)
        {
            if (combo->m_sortKey != key)
                continue;
            combo->m_sortOrder = *order;
            combo->m_listDirty = true;
            if (combo == this || IsWindowVisible(combo->hList))
                combo->RefreshList();
        }
    }

    if (wasDropped && !IsWindowVisible(hList))
    {
        TempValueHolder<bool> programmatic(m_programmaticDropdown, true);
        SendMessage(hCombo, CB_SHOWDROPDOWN, TRUE, 0);
    }
}

LRESULT VirtualComboBoxEx::OnComboMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    case CB_GETCURSEL:
    {
        return curSel;
    }
    case CB_GETCOUNT:
    {
        return (LRESULT)Items().size();
    }
    case CB_GETLBTEXTLEN:
    {
        int idx = (int)wParam;

        if (idx < 0 || idx >= (int)Items().size())
            return CB_ERR;

        const auto& s = Items()[idx].Text();

        return (LRESULT)s.length();
    }
    case CB_GETLBTEXT:
    {
        int idx = (int)wParam;
        char* buf = (char*)lParam;

        if (!buf || idx < 0 || idx >= (int)Items().size())
            return CB_ERR;

        const auto& s = Items()[idx];

        strcpy(buf, s.Text());

        return (LRESULT)s.Text().length();
    }
    case CB_FINDSTRING:
    {
        const char* str = (const char*)lParam;
        return FindString(str);
    }
    case CB_FINDSTRINGEXACT:
    {
        const char* str = (const char*)lParam;
        return FindStringExact(str);
    }
    case CB_RESETCONTENT:
    {
        Clear();
        return 0;
    }
    case CB_ADDSTRING:
    {
        const char* str = (const char*)lParam;

        AddString(str);

        return Items().size() - 1;
    }
    case CB_INSERTSTRING:
    {
        int idx = (int)wParam;
        const char* str = (const char*)lParam;

        return InsertString(idx, str);
    }
    case CB_DELETESTRING:
    {
        int idx = (int)wParam;
        return DeleteString(idx);
    }
    }

    return 0;
}

static bool NeedVScrollBar(HWND window, HWND hList)
{
    int total = (int)SendMessage(hList, LB_GETCOUNT, 0, 0);
    if (total <= 0)
        return false;

    RECT rc;
    GetClientRect(hList, &rc);

    int listHeight = rc.bottom - rc.top;
    if (listHeight <= 0)
        return false;

    int visible = listHeight / VirtualComboBoxEx::m_itemHeight;

    return total > visible;
};

LRESULT CALLBACK VirtualComboBoxEx::ComboProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    auto* pThis = (VirtualComboBoxEx*)GetWindowLongPtr(hwnd, GWLP_USERDATA);
    switch (msg)
    {
    case WM_NCDESTROY:
    {
        const WNDPROC original = pThis->oldComboProc;
        pThis->Detach();
        return CallWindowProc(original, hwnd, msg, wParam, lParam);
    }
    // Populate the native list before the combo sizes its popup. Filtering,
    // arrow navigation and the mouse wheel also call RefreshList directly.
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
        pThis->RefreshList();
        break;
    case CB_SHOWDROPDOWN:
        if (wParam)
            pThis->RefreshList();
        break;
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        if (wParam == VK_F4 || wParam == VK_DOWN || wParam == VK_UP ||
            wParam == VK_PRIOR || wParam == VK_NEXT)
            pThis->RefreshList();
        break;
    case CB_SETCURSEL:
    {
        const bool deferList = (pThis->m_listDirty || pThis->m_nativeListDirty) && pThis->CanDeferList();
        if (!deferList)
            pThis->RefreshList();
        const int idx = (int)wParam;
        pThis->curSel = idx >= 0 && idx < pThis->GetCount() ? idx : -1;
        if (!deferList)
        {
            TempValueHolder<bool> fixingSelection(pThis->m_inFixSelection, true);
            const int row = pThis->FindVisibleRow(pThis->curSel);
            CallWindowProc(pThis->oldComboProc, hwnd, msg, row, lParam);
        }

        if (pThis->m_hCurBrush)
        {
            DeleteObject(pThis->m_hCurBrush);
            pThis->m_hCurBrush = nullptr;
        }

        const auto entries = pThis->Items();
        if (pThis->curSel >= 0 && pThis->curSel < (int)entries.size())
        {
            const auto& entry = entries[pThis->curSel];
            if (entry.backgroundColor != CLR_INVALID && !entry.leftSideBackground)
                pThis->m_hCurBrush = CreateSolidBrush(entry.backgroundColor);
            SetWindowTextA(pThis->hEdit, entry.Text());
        }
        else
        {
            SetWindowTextA(pThis->hEdit, "");
        }

        InvalidateRect(pThis->hEdit, NULL, TRUE);
        return pThis->curSel;
    }
    case CB_GETCURSEL:
    case CB_GETCOUNT:
    case CB_GETLBTEXT:
    case CB_GETLBTEXTLEN:
    case CB_FINDSTRING:
    case CB_FINDSTRINGEXACT:
    case CB_RESETCONTENT:
    case CB_ADDSTRING:
    case CB_INSERTSTRING:
    case CB_DELETESTRING:
    {
        return pThis->OnComboMessage(hwnd, msg, wParam, lParam);
    }

    }
    switch (msg)
    {
    case WM_RBUTTONUP:
    {
        if (pThis->m_sortKey.empty() || pThis->GetDashIdSort() == DashIdSort::Unsortable)
            break;
        COMBOBOXINFO info{ sizeof(info) };
        POINT point{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        if (!GetComboBoxInfo(hwnd, &info) || !PtInRect(&info.rcButton, point))
            break;
        ClientToScreen(hwnd, &point);
        pThis->ShowSortMenu(point);
        return 0;
    }
    case WM_COMMAND:
    {
        auto CODE = HIWORD(wParam);

        if (CODE == LBN_SELCHANGE)
        {
            HWND hList = (HWND)lParam;

            if (hList == pThis->hList)
            {
                int sel = (int)SendMessage(hList, LB_GETCURSEL, 0, 0);

                if (sel >= 0 && sel < (int)pThis->filtered.size())
                {
                    const int real = pThis->filtered[sel];
                    pThis->m_programmaticDropdown = true;
                    SendMessage(pThis->hCombo, CB_SHOWDROPDOWN, FALSE, 0);
                    pThis->m_programmaticDropdown = false;


                    pThis->SetCurSel(real);

                    HWND hParent = GetParent(pThis->hCombo);
                    SendMessage(hParent,
                        WM_COMMAND,
                        MAKEWPARAM(GetDlgCtrlID(pThis->hCombo), CBN_SELCHANGE),
                        (LPARAM)pThis->hCombo);
                }
            }
            return 0;
        }
        break;
    }
    case WM_MOUSEWHEEL:
    {
        POINT pt;
        pt.x = ((int)(short)LOWORD(lParam));
        pt.y = ((int)(short)HIWORD(lParam));

        RECT rc;
        GetWindowRect(pThis->hCombo, &rc);

        if (!PtInRect(&rc, pt))
            return CallWindowProc(pThis->oldComboProc, hwnd, msg, wParam, lParam);

        pThis->RefreshList();
        int row = pThis->FindVisibleRow(pThis->curSel);
        if ((short)HIWORD(wParam) > 0)
            --row;
        else if ((short)HIWORD(wParam) < 0)
            ++row;

        if (row >= 0 && row < (int)pThis->filtered.size())
        {
            pThis->SetCurSel(pThis->filtered[row]);

            HWND hParent = GetParent(pThis->hCombo);
            SendMessage(hParent,
                WM_COMMAND,
                MAKEWPARAM(GetDlgCtrlID(pThis->hCombo), CBN_SELCHANGE),
                (LPARAM)pThis->hCombo);
        }

        return 0;
    }
    case WM_DRAWITEM:
    {
        const auto* dis = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
        if (!pThis || !dis) break;

        // The collapsed field holds an item index, the popup a filtered row.
        // Resolve both to the same entry before looking up its live label.
        int index = pThis->curSel;
        if (dis->itemID != static_cast<UINT>(-1))
        {
            if (dis->itemID >= pThis->filtered.size()) break;
            index = pThis->filtered[dis->itemID];
        }
        const auto entries = pThis->Items();
        if (static_cast<size_t>(index) >= entries.size()) break;
        const auto& item = entries[index];
        const auto& text = item.Text();

        HDC hdc = dis->hDC;
        RECT rc = dis->rcItem;

        HFONT hFont = (HFONT)SendMessage(hwnd, WM_GETFONT, 0, 0);
        HFONT oldFont = (HFONT)SelectObject(hdc, hFont);

        SetBkMode(hdc, TRANSPARENT);

        if (dis->itemState & ODS_SELECTED)
        {
            FillRect(hdc, &rc, (HBRUSH)(COLOR_HIGHLIGHT + 1));
            SetTextColor(hdc, ExtConfigs::EnableDarkMode ?
                DarkTheme::MyGetSysColor(COLOR_HIGHLIGHTTEXT) :
                GetSysColor(COLOR_HIGHLIGHTTEXT));
        }
        else
        {
            if (item.backgroundColor != CLR_INVALID && !item.leftSideBackground)
            {
                HBRUSH brush = CreateSolidBrush(item.backgroundColor);
                FillRect(hdc, &rc, brush);
                DeleteObject(brush);
            }
            else
            {
                FillRect(hdc, &rc, ExtConfigs::EnableDarkMode ?
                    DarkTheme::MyGetSysColorBrush(COLOR_WINDOW) :
                    (HBRUSH)(COLOR_WINDOW + 1));
            }

            if (item.textColor != CLR_INVALID)
                SetTextColor(hdc, item.textColor);
            else
                SetTextColor(hdc, ExtConfigs::EnableDarkMode ?
                    DarkTheme::MyGetSysColor(COLOR_WINDOWTEXT) :
                    GetSysColor(COLOR_WINDOWTEXT));
        }

        static const std::vector<SubtextSegment> noSegments;
        const auto& segments = pThis->m_showSubtext ? item.subtextSegments : noSegments;
        if (dis->itemID != (UINT)-1 && !segments.empty())
        {
            TEXTMETRIC tm;
            GetTextMetrics(hdc, &tm);
            int glyphSize = std::max(6, int(tm.tmHeight * 3) / 5);
            float scale = CFinalSunAppExt::ProgramScaleFactor;
            int glyphGap = 1;

            // Calculate total subtext width
            int totalSubWidth = 0;
            for (size_t i = 0; i < segments.size(); ++i)
            {
                int w = (segments[i].type == SubtextGlyph::Space) ? (glyphSize / 2) : glyphSize;
                if (i + 1 < segments.size())
                    w += glyphGap;
                totalSubWidth += w;
            }

            RECT rcText = rc;
            rcText.left += (int)(4 * scale);
            if (item.leftSideBackground)
                rcText.left += m_itemHeight;
            rcText.right = rc.right - totalSubWidth - (int)(10 * scale);
            DrawTextA(hdc, text, -1, &rcText,
                DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_END_ELLIPSIS);

            if (item.backgroundColor != CLR_INVALID && item.leftSideBackground)
            {                     
                HPEN hollowPen = CreatePen(PS_SOLID, 1, item.backgroundColor);
                HBRUSH solidBrush = CreateSolidBrush(item.backgroundColor);
                HPEN oldPen = (HPEN)SelectObject(hdc, hollowPen);
                HBRUSH oldBrush = (HBRUSH)SelectObject(hdc, solidBrush);
        
                int padding = m_itemHeight / 7;
                RECT rcRight = {};        
                SelectObject(hdc, solidBrush);
                SelectObject(hdc, hollowPen);
                Rectangle(hdc, rc.left + padding - 4, rc.top + padding, 
                    rc.left + m_itemHeight - padding - 4, rc.bottom - padding);
                    
                SelectObject(hdc, oldPen);
                SelectObject(hdc, oldBrush);
                DeleteObject(hollowPen);
                DeleteObject(solidBrush);
            }

            // Draw GDI glyphs
            int rcHeight = rc.bottom - rc.top;
            int top = rc.top + (rcHeight - glyphSize) / 2;
            int x = rc.right - (int)(4 * scale) - totalSubWidth;

            COLORREF curColor = GetTextColor(hdc);
            HPEN hollowPen = CreatePen(PS_SOLID, 1, curColor);
            HBRUSH solidBrush = CreateSolidBrush(curColor);
            HPEN oldPen = (HPEN)SelectObject(hdc, hollowPen);
            HBRUSH oldBrush = (HBRUSH)SelectObject(hdc, solidBrush);

            for (size_t i = 0; i < segments.size(); ++i)
            {
                int w = (segments[i].type == SubtextGlyph::Space) ? (glyphSize / 2) : glyphSize;
                int circlePadding = glyphSize / 4;
                int circlePaddingSmall = glyphSize / 8;

                switch (segments[i].type)
                {
                case SubtextGlyph::Space:
                    // draw nothing, just advance
                    break;
				case SubtextGlyph::Character:
				{
					if (!pThis->m_hGlyphFont)
					{
						HFONT hMainFont = (HFONT)SendMessage(pThis->hCombo, WM_GETFONT, 0, 0);
						if (hMainFont)
						{
							LOGFONTA lf = {};
							GetObjectA(hMainFont, sizeof(lf), &lf);
                            if (CFinalSunAppExt::ProgramScaleFactor > 1.25f)
							    lf.lfHeight *= 0.8f;
							else
                                lf.lfHeight *= 0.9f;
							pThis->m_hGlyphFont = CreateFontIndirectA(&lf);
						}
					}

					HFONT oldGlyphFont = pThis->m_hGlyphFont
											 ? (HFONT)SelectObject(hdc, pThis->m_hGlyphFont)
											 : nullptr;

					char ch[2] = {segments[i].character, '\0'};

					SIZE sz{};
					GetTextExtentPoint32A(hdc, ch, 1, &sz);

					RECT rcChar = {
						x + (glyphSize - sz.cx) / 2,
						top + (glyphSize - sz.cy) / 2 - (CFinalSunAppExt::ProgramScaleFactor > 1.25f ? 1 : 0),
						x + (glyphSize - sz.cx) / 2 + sz.cx,
						top + (glyphSize - sz.cy) / 2 + sz.cy};

					SetTextColor(hdc, curColor);
					SetBkMode(hdc, TRANSPARENT);

					DrawTextA(hdc, ch, 1, &rcChar,
							  DT_SINGLELINE | DT_LEFT | DT_TOP);

					if (oldGlyphFont)
						SelectObject(hdc, oldGlyphFont);
				}
				break;

                case SubtextGlyph::FilledCircle:
                    SelectObject(hdc, solidBrush);
                    SelectObject(hdc, hollowPen);
                    Ellipse(hdc, x + circlePadding, top + circlePadding, 
                        x + glyphSize - circlePadding, top + glyphSize - circlePadding);
                    break;

                case SubtextGlyph::HollowCircle:
                    SelectObject(hdc, GetStockObject(HOLLOW_BRUSH));
                    SelectObject(hdc, hollowPen);
                    Ellipse(hdc, x + circlePadding, top + circlePadding, 
                        x + glyphSize - circlePadding, top + glyphSize - circlePadding);
                    break;

                case SubtextGlyph::FilledRect:
                    SelectObject(hdc, solidBrush);
                    SelectObject(hdc, hollowPen);
                    Rectangle(hdc, x, top, x + glyphSize, top + glyphSize);
                    break;

                case SubtextGlyph::HollowRect:
                    SelectObject(hdc, GetStockObject(HOLLOW_BRUSH));
                    SelectObject(hdc, hollowPen);
                    Rectangle(hdc, x, top, x + glyphSize, top + glyphSize);
                    break;

                case SubtextGlyph::BandedCircle:
                {
                    HPEN redPen1 = CreatePen(PS_SOLID, 1, RGB(220, 40, 40));
                    HPEN redPen2 = CreatePen(PS_SOLID, 2, RGB(220, 40, 40));
                
                    HBRUSH oldLocalBrush =
                        (HBRUSH)SelectObject(hdc, GetStockObject(HOLLOW_BRUSH));
                
                    HPEN oldLocalPen = (HPEN)SelectObject(hdc, redPen1);
                
                    Rectangle(hdc,
                        x + circlePaddingSmall,
                        top + circlePaddingSmall,
                        x + glyphSize - circlePaddingSmall,
                        top + glyphSize - circlePaddingSmall);
                
                    SelectObject(hdc, redPen2);
                
                    MoveToEx(hdc,
                        x + circlePaddingSmall,
                        top + circlePaddingSmall,
                        nullptr);
                
                    LineTo(hdc,
                        x + glyphSize - circlePaddingSmall - 1,
                        top + glyphSize - circlePaddingSmall - 1);
                
                    SelectObject(hdc, oldLocalPen);
                    SelectObject(hdc, oldLocalBrush);
                
                    DeleteObject(redPen1);
                    DeleteObject(redPen2);
                }
                break;
                
                case SubtextGlyph::AllowCircle:
                {
                    HPEN greenPen = CreatePen(PS_SOLID, 1, RGB(40, 200, 40));
                
                    HPEN oldLocalPen = (HPEN)SelectObject(hdc, greenPen);
                    HBRUSH oldLocalBrush = (HBRUSH)SelectObject(hdc, GetStockObject(HOLLOW_BRUSH));
                
                    Rectangle(hdc,
                        x + circlePaddingSmall,
                        top + circlePaddingSmall,
                        x + glyphSize - circlePaddingSmall,
                        top + glyphSize - circlePaddingSmall);
                
                    SelectObject(hdc, oldLocalPen);
                    SelectObject(hdc, oldLocalBrush);
                
                    DeleteObject(greenPen);
                }
                break;
                }

                x += w;
                if (i + 1 < segments.size())
                    x += glyphGap;
            }

            SelectObject(hdc, oldPen);
            SelectObject(hdc, oldBrush);
            DeleteObject(hollowPen);
            DeleteObject(solidBrush);
        }
        else
        {
            float scale = CFinalSunAppExt::ProgramScaleFactor;
            rc.left += (int)(4 * scale);
            if (item.leftSideBackground)
                rc.left += m_itemHeight;

            DrawTextA(hdc, text, -1, &rc,
                DT_SINGLELINE | DT_VCENTER | DT_LEFT);

            if (item.backgroundColor != CLR_INVALID && item.leftSideBackground)
            {                     
                HPEN hollowPen = CreatePen(PS_SOLID, 1, item.backgroundColor);
                HBRUSH solidBrush = CreateSolidBrush(item.backgroundColor);
                HPEN oldPen = (HPEN)SelectObject(hdc, hollowPen);
                HBRUSH oldBrush = (HBRUSH)SelectObject(hdc, solidBrush);
        
                int padding = m_itemHeight / 7;
                RECT rcRight = {};        
                SelectObject(hdc, solidBrush);
                SelectObject(hdc, hollowPen);
                Rectangle(hdc, rc.left - m_itemHeight - 4 + padding, rc.top + padding, 
                    rc.left + m_itemHeight - padding - m_itemHeight - 4, rc.bottom - padding);

                SelectObject(hdc, oldPen);
                SelectObject(hdc, oldBrush);
                DeleteObject(hollowPen);
                DeleteObject(solidBrush);
            }
        }

        SelectObject(hdc, oldFont);
        return TRUE;
    }
    case WM_MEASUREITEM:
    {
        LPMEASUREITEMSTRUCT mis = (LPMEASUREITEMSTRUCT)lParam;
        mis->itemHeight = m_itemHeight;
        return TRUE;
    }
    case WM_CTLCOLOREDIT:
    {
        HDC hdc = (HDC)wParam;
        COLORREF textColor = CLR_INVALID, bgColor = CLR_INVALID;
        if (pThis->curSel >= 0 && pThis->curSel < (int)pThis->Items().size())
            pThis->GetItemColors(pThis->curSel, textColor, bgColor);

        // Let the original combo proc produce the default brush / colors first.
        LRESULT ret = CallWindowProc(pThis->oldComboProc, hwnd, msg, wParam, lParam);

        // Override text color when the current item specifies one.
        if (textColor != CLR_INVALID)
            SetTextColor(hdc, textColor);

        // Override background brush when the current item specifies one.
        if (pThis->m_hCurBrush)
        {
            SetBkColor(hdc, bgColor);
            SetBkMode(hdc, OPAQUE);
            ret = (LRESULT)pThis->m_hCurBrush;
        }

        return ret;
    }
    }

    return CallWindowProc(pThis->oldComboProc, hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK VirtualComboBoxEx::EditProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    auto* pThis = (VirtualComboBoxEx*)GetWindowLongPtr(hwnd, GWLP_USERDATA);

    switch (msg)
    {
    case WM_CHAR:
    {
        if (GetKeyState(VK_CONTROL) & 0x8000 || (GetKeyState(VK_MENU) & 0x8000))
            break;

        if (wParam == VK_RETURN)
            return 0;

        LRESULT ret = CallWindowProc(pThis->oldEditProc, hwnd, msg, wParam, lParam);

        char buf[512];
        GetWindowTextA(hwnd, buf, sizeof(buf));
        pThis->Filter(buf);

        if (wParam == VK_BACK)
        {
            if (!NeedVScrollBar(hwnd, pThis->hList))
            {
                ShowScrollBar(pThis->hList, SB_VERT, FALSE);
            }
        }

        return ret;
    }
    case WM_PASTE:
    {
        if ((GetKeyState(VK_MENU) & 0x8000))
            break;

        LRESULT ret = CallWindowProc(pThis->oldEditProc, hwnd, msg, wParam, lParam);

        char buf[512];
        GetWindowTextA(hwnd, buf, sizeof(buf));
        pThis->Filter(buf);

        return ret;
    }

    case WM_KEYDOWN:
    {
        if (wParam == VK_RETURN && !IsWindowVisible(pThis->hList))
        {
            LRESULT ret = CallWindowProc(pThis->oldEditProc, hwnd, msg, wParam, lParam);

            char buf[512];
            GetWindowTextA(hwnd, buf, sizeof(buf));
            pThis->m_EnterKeyPressed = true;
            pThis->Filter(buf);
            pThis->m_EnterKeyPressed = false;
            return ret;
        }
        if (wParam == VK_DELETE)
        {
            LRESULT ret = CallWindowProc(pThis->oldEditProc, hwnd, msg, wParam, lParam);

            char buf[512];
            GetWindowTextA(hwnd, buf, sizeof(buf));
            pThis->Filter(buf);
            return ret;
        }
        else if (wParam == VK_DOWN || wParam == VK_UP)
        {
            pThis->RefreshList();
            int count = (int)pThis->filtered.size();
            if (count == 0)
                return 0;

            int sel = (int)SendMessage(pThis->hList, LB_GETCURSEL, 0, 0);

            if (sel == LB_ERR)
            {
                auto text = pThis->GetEditText();
                sel = pThis->FindVisibleRow(pThis->FindString(text));
            }

            if (wParam == VK_DOWN)
                sel = std::min(sel + 1, count - 1);
            else
                sel = std::max(sel - 1, 0);

            SendMessage(pThis->hList, LB_SETCURSEL, sel, 0);

            int real = pThis->filtered[sel];
            pThis->SetCurSel(real);

            HWND hParent = GetParent(pThis->hCombo);
            SendMessage(hParent,
                WM_COMMAND,
                MAKEWPARAM(GetDlgCtrlID(pThis->hCombo), CBN_SELCHANGE),
                (LPARAM)pThis->hCombo);

            SendMessage(pThis->hEdit, EM_SETSEL, 0, -1);

            return 0;
        }
        else if (wParam == VK_RETURN && pThis->m_filterActive)
        {
            HWND hParent = GetParent(pThis->hCombo);
            int row = (int)SendMessage(pThis->hList, LB_GETCURSEL, 0, 0);
            if (row == LB_ERR && !pThis->m_allowFreeText && !pThis->filtered.empty())
                row = 0;
            const int real = row >= 0 && row < (int)pThis->filtered.size() ? pThis->filtered[row] : -1;

            pThis->m_programmaticDropdown = true;
            SendMessage(pThis->hCombo, CB_SHOWDROPDOWN, FALSE, 0);
            pThis->m_programmaticDropdown = false;
            pThis->m_filterActive = false;
            pThis->m_filterText.clear();
            pThis->m_listDirty = true;

            if (real >= 0)
            {
                pThis->SetCurSel(real);

                SendMessage(pThis->hEdit, EM_SETSEL, 0, -1);

                SendMessage(hParent,
                    WM_COMMAND,
                    MAKEWPARAM(GetDlgCtrlID(pThis->hCombo), CBN_SELCHANGE),
                    (LPARAM)pThis->hCombo);
            }
            else
            {
                SendMessage(hParent,
                    WM_COMMAND,
                    MAKEWPARAM(GetDlgCtrlID(pThis->hCombo), CBN_EDITCHANGE),
                    (LPARAM)pThis->hCombo);
            }

            return 0;
        }

        break;
    }
    }

    return CallWindowProc(pThis->oldEditProc, hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK VirtualComboBoxEx::ListProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    auto* pThis = (VirtualComboBoxEx*)GetWindowLongPtr(hwnd, GWLP_USERDATA);

    if (msg == LB_SETCURSEL && pThis && !pThis->m_inFixSelection)
    {
        const int newSel = (int)wParam;
        const int currentRow = pThis->FindVisibleRow(pThis->curSel);

        if (pThis->m_needFixSelection && currentRow != LB_ERR)
        {
            if (newSel != currentRow)
            {
                pThis->m_inFixSelection = true;
                LRESULT ret = CallWindowProc(pThis->oldListProc, hwnd, LB_SETCURSEL, currentRow, 0);
                pThis->m_inFixSelection = false;
                pThis->m_fixTopIndex = (int)SendMessage(hwnd, LB_GETTOPINDEX, 0, 0);
                return ret;
            }
        }
        else if (newSel == -1 && currentRow != LB_ERR)
        {
            return 0;
        }
    }

    if (msg == LB_SETTOPINDEX && pThis && pThis->m_needFixSelection && pThis->m_fixTopIndex >= 0)
    {
        int newTop = (int)wParam;
        if (newTop != pThis->m_fixTopIndex)
        {
            return CallWindowProc(pThis->oldListProc, hwnd, LB_SETTOPINDEX, pThis->m_fixTopIndex, 0);
        }
    }

    if (msg == WM_VSCROLL && pThis && pThis->m_needFixSelection && pThis->m_fixTopIndex >= 0)
    {
        int scrollCode = LOWORD(wParam);
        if (scrollCode == SB_TOP || scrollCode == SB_LINEUP || scrollCode == SB_PAGEUP)
        {
            return 0;
        }
    }

    switch (msg)
    {
    case WM_WINDOWPOSCHANGED:
    {
        WINDOWPOS* wp = (WINDOWPOS*)lParam;

        if (wp->flags & SWP_SHOWWINDOW)
        {
            if (!pThis->m_programmaticDropdown &&
                !pThis->m_filterActive)
            {
                pThis->RefreshList();

                char buf[512];
                GetWindowTextA(pThis->hEdit, buf, sizeof(buf));

                if (buf[0])
                {
                    int match = -1;
                    for (int i = 0; i < (int)pThis->Items().size(); ++i)
                    {
                        if (strcmp(pThis->Items()[i].Text(), buf) == 0)
                        {
                            match = i;
                            break;
                        }
                    }

                    if (match >= 0)
                    {
                        pThis->pendingSelect = match;
                        pThis->m_needFixSelection = true;

                        SetTimer(hwnd, VCB_TIMER_SELECT, 0, NULL);
                    }
                }

                if (!NeedVScrollBar(hwnd, pThis->hList))
                {
                    ShowScrollBar(pThis->hList, SB_VERT, FALSE);
                    InvalidateRect(pThis->hList, NULL, TRUE);
                }
            }
        }
        break;
    }
    case WM_SHOWWINDOW:
    {
        if (!wParam)
        {
            pThis->m_needFixSelection = false;
            pThis->m_fixTopIndex = -1;
            KillTimer(hwnd, VCB_TIMER_CLEARFIX);
            KillTimer(hwnd, VCB_TIMER_SELECT);
            if (!pThis->m_sortMenuOpen)
            {
                SetTimer(hwnd, VCB_TIMER_RESTORE, 0, NULL);
                if (pThis->m_programmaticDropdown)
                    pThis->m_programmaticPostDropdown = true;
            }

        }
        break;
    }
    case WM_TIMER:
    {
        if (wParam == VCB_TIMER_SELECT)
        {
            KillTimer(hwnd, VCB_TIMER_SELECT);

            const int match = pThis->pendingSelect;
            const int row = pThis->FindVisibleRow(match);

            if (row != LB_ERR)
            {
                pThis->m_inFixSelection = true;
                SendMessage(hwnd, LB_SETCURSEL, row, 0);
                pThis->m_inFixSelection = false;
                pThis->curSel = match;
                pThis->m_fixTopIndex = (int)SendMessage(hwnd, LB_GETTOPINDEX, 0, 0);
                if (pThis->m_fixTopIndex >= 0)
                    SendMessage(hwnd, LB_SETTOPINDEX, pThis->m_fixTopIndex, 0);
                pThis->m_needFixSelection = true;
                SetTimer(hwnd, VCB_TIMER_CLEARFIX, 100, NULL);
            }
            return 0;
        }
        else if (wParam == VCB_TIMER_CLEARFIX)
        {
            KillTimer(hwnd, VCB_TIMER_CLEARFIX);
            pThis->m_needFixSelection = false;
            return 0;
        }
        else if (wParam == VCB_TIMER_RESTORE)
        {
            KillTimer(hwnd, VCB_TIMER_RESTORE);

            if (pThis->m_sortMenuOpen)
                return 0;

            if (pThis->m_filterActive)
            {
                pThis->m_filterActive = false;
                pThis->m_filterText.clear();
                pThis->m_listDirty = true;
            }
            pThis->RefreshList();

            if (pThis->m_programmaticPostDropdown)
            {
                pThis->m_programmaticPostDropdown = false;
                break;
            }

            char buf[512];
            GetWindowTextA(pThis->hEdit, buf, sizeof(buf));

            int match = -1;

            if (buf[0])
            {
                for (int i : pThis->filtered)
                {
                    const auto& s = pThis->Items()[i].Text();

                    if (_strnicmp(s.c_str(), buf, strlen(buf)) == 0)
                    {
                        match = i;
                        break;
                    }
                }
            }

            HWND hParent = GetParent(pThis->hCombo);
            if (match == -1 && !pThis->m_allowFreeText && !pThis->filtered.empty())
                match = pThis->filtered.front();

            if (match >= 0)
            {
                pThis->SetCurSel(match);
                SendMessage(hParent,
                    WM_COMMAND,
                    MAKEWPARAM(GetDlgCtrlID(pThis->hCombo), CBN_SELCHANGE),
                    (LPARAM)pThis->hCombo);
            }
            else
            {
                SendMessage(hParent,
                    WM_COMMAND,
                    MAKEWPARAM(GetDlgCtrlID(pThis->hCombo), CBN_EDITCHANGE),
                    (LPARAM)pThis->hCombo);
            }

            return 0;
        }
        break;
    }
    }

    return CallWindowProc(pThis->oldListProc, hwnd, msg, wParam, lParam);
}

void CINIDialog::ShowDialog()
{
    if (::IsWindow(GetSafeHwnd()))
    {
        DestroyWindow();
    }
    if (!Create(m_dialogResource, CFinalSunDlg::Instance)) 
    {
        Logger::Error("Failed to create CINIDialog.\n");
        return;
    }
	ShowWindow(SW_SHOW);    
	::SetWindowPos(GetSafeHwnd(), HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
}

void CINIDialog::SetControlInfo(int id, const ControlInfo& info)
{
	m_controlInfos[id] = info;
}

CINIDialog::ControlHandleInfo CINIDialog::GetControlInfo(int id)
{
    ControlHandleInfo result{ nullptr, ControlType::Button };
    auto itr = m_controlInfos.find(id);
    if (itr != m_controlInfos.end())
    {
        result.Type = itr->second.Type;
    }
    auto pWnd = GetDlgItem(id);
    if (pWnd)
    {
        result.hWnd = pWnd->GetSafeHwnd();
    }
    return result;
}

void CINIDialog::DisableControl(int id)
{
	m_disabledControls.push_back(id);
}

void CINIDialog::Translate(int id, const FString& text)
{
	m_controlTranslations[id] = text;
}

void CINIDialog::TranslateTitle(const FString& text)
{
	m_title = text;
}

CINIDialog::CINIDialog(int resource)
{
	m_dialogResource = resource;
}

BOOL CINIDialog::OnInitDialog()
{
	CDialog::OnInitDialog();
	if (!m_transparencyKey.IsEmpty())
		m_transparency.Init(GetSafeHwnd(), m_transparencyKey);
	FString buffer;

	auto translate = [&buffer, this](int nItem, const char* lpLabel)
	{
		if (Translations::GetTranslationItem(lpLabel, buffer))
			GetDlgItem(nItem)->SetWindowTextA(buffer);
	};

    for (auto& [id, text] : m_controlTranslations)   
        translate(id, text);

	if (Translations::GetTranslationItem(m_title, buffer))
		SetWindowTextA(buffer);

    for (const auto& [id, info] : m_controlInfos)
    {
        if (info.Type == ControlType::CheckBox)
        {
            CheckDlgButton(GetSafeHwnd(), id, CINIExt::CurrentDocument->GetBool(info.IniSection, info.IniKey) ? BST_CHECKED : BST_UNCHECKED); 
        }
        else if (info.Type == ControlType::Edit)
        {
            GetDlgItem(id)->SetWindowText(CINIExt::CurrentDocument->GetString(info.IniSection, info.IniKey));
        }
        else if (info.Type == ControlType::Combobox)
        {
            ppmfc::CComboBox* box = (ppmfc::CComboBox*)GetDlgItem(id);
            for (const auto& label : info.Labels)
            {
				box->AddString(label);
			}
            ExtraWindow::AdjustDropdownWidth(box->GetSafeHwnd());
			auto text = CINIExt::CurrentDocument->GetString(info.IniSection, info.IniKey);
			int idx = box->FindStringExact(0, text);
            if (idx != CB_ERR)
            {
				box->SetCurSel(idx);
			}
            else
            {               
                box->SetWindowText(text);
            }
        }
    }

    for (const auto& id : m_disabledControls)
    {
		GetDlgItem(id)->EnableWindow(FALSE);
	}

	return TRUE;
}

void CINIDialog::SetTransparencyKey(const char* key)
{
	m_transparencyKey = key;
}

BOOL CINIDialog::OnCommand(WPARAM wParam, LPARAM lParam)
{
    WORD nID = LOWORD(wParam);
    WORD nNotify = HIWORD(wParam);

    CINIDialog* const self = this;
    (void)&self;

    if (!m_transparencyKey.IsEmpty()) {
        int alpha = -1;
        if (nID == TransparencyHelper::IDM_OPAQUE)           alpha = 255;
        else if (nID == TransparencyHelper::IDM_NEAR_FULL)   alpha = 191;
        else if (nID == TransparencyHelper::IDM_HALF)        alpha = 128;
        else if (nID == TransparencyHelper::IDM_TRANSPARENT) alpha = 64;
        else if (nID == TransparencyHelper::IDM_FULL_TRANSPARENT) alpha = 1;

        if (alpha != -1) {
            m_transparency.ApplyTransparency(GetSafeHwnd(), alpha, m_transparencyKey);
            return TRUE;
        }
    }

	auto itr = m_controlInfos.find(nID);
	if (itr != m_controlInfos.end())
	{
		const auto& info = itr->second;
		if (info.Type == ControlType::CheckBox && nNotify == BN_CLICKED)
        {
            bool checked = (IsDlgButtonChecked(GetSafeHwnd(), nID) == BST_CHECKED);
            CINIExt::CurrentDocument->WriteString(info.IniSection, info.IniKey, checked ? "yes" : "no");
			info.CallBack();
		}
		else if (info.Type == ControlType::Edit && nNotify == EN_CHANGE)
        {
			ppmfc::CString buffer;
			GetDlgItem(nID)->GetWindowText(buffer);
            buffer.Trim();
            if (!buffer.IsEmpty())
                CINIExt::CurrentDocument->WriteString(info.IniSection, info.IniKey, buffer);
            else
                CINIExt::CurrentDocument->DeleteKey(info.IniSection, info.IniKey);
			info.CallBack();
        }
		else if (info.Type == ControlType::Combobox && nNotify == CBN_SELCHANGE)
        {
            ppmfc::CComboBox* box = (ppmfc::CComboBox*)GetDlgItem(nID);
			ppmfc::CString buffer;
			int idx = box->GetCurSel();
            if (idx != CB_ERR)
				box->GetLBText(idx, buffer);
            else
                box->GetWindowText(buffer);
            buffer.Trim();
            if (!buffer.IsEmpty())
                CINIExt::CurrentDocument->WriteString(info.IniSection, info.IniKey, buffer);
            else
                CINIExt::CurrentDocument->DeleteKey(info.IniSection, info.IniKey);
			info.CallBack();
        }
		else if (info.Type == ControlType::Combobox && nNotify == CBN_EDITCHANGE)
        {
			ppmfc::CString buffer;
			GetDlgItem(nID)->GetWindowText(buffer);
            buffer.Trim();
            if (!buffer.IsEmpty())
                CINIExt::CurrentDocument->WriteString(info.IniSection, info.IniKey, buffer);
            else
                CINIExt::CurrentDocument->DeleteKey(info.IniSection, info.IniKey);
			info.CallBack();
        }
		else if (info.Type == ControlType::Button && nNotify == BN_CLICKED)
        {
            info.CallBack();
        }
	}

    return self->CDialog::OnCommand(wParam, lParam);
}

void CINIDialog::DoDataExchange(ppmfc::CDataExchange* pDX)
{
	CDialog::DoDataExchange(pDX);
}

void CINIDialog::OnClose()
{
	m_controlTranslations.clear();
	m_controlInfos.clear();    
    if (::IsWindow(GetSafeHwnd()))
    {
        DestroyWindow();
    }
}

void CINIDialog::OnCancel()
{
	OnClose();
}

BOOL CINIDialog::PreTranslateMessage(MSG* pMsg)
{
    if (pMsg->message == WM_LAUNCH_RANDOM_TREE)
    {
        LaunchRandomTreeDeferred();
        return TRUE;
    }
    if (!m_transparencyKey.IsEmpty() && m_transparency.HandleMessage(GetSafeHwnd(), pMsg->message, pMsg->wParam, pMsg->lParam, m_transparencyKey))
        return TRUE;
    return CDialog::PreTranslateMessage(pMsg);
}

void ExtraWindow::DisableOtherWindows(HWND hDlg)
{
    s_disabledWindows.clear();
    DisableOtherCtx ctx = { hDlg, &s_disabledWindows };
    EnumThreadWindows(GetCurrentThreadId(), DisableOtherWindowsProc,
        reinterpret_cast<LPARAM>(&ctx));
}

BOOL CALLBACK ExtraWindow::DisableOtherWindowsProc(HWND hEnum, LPARAM lParam)
{
    auto* ctx = reinterpret_cast<DisableOtherCtx*>(lParam);
    if (hEnum != ctx->hDlg && IsWindowEnabled(hEnum))
    {
        EnableWindow(hEnum, FALSE);
        ctx->pDisabled->push_back(hEnum);
    }
    return TRUE;
}

void ExtraWindow::RestoreDisabledWindows()
{
    for (HWND h : s_disabledWindows)
    {
        if (IsWindow(h) && !IsWindowEnabled(h))
            EnableWindow(h, TRUE);
    }
    s_disabledWindows.clear();
}

namespace
{
    std::vector<byte> g_SoundWavData;
    bool g_ThemeSoundPlaying = false;
    DWORD g_ThemeSoundStartTick = 0;
    DWORD g_ThemeSoundDurationMs = 0;
    bool g_BagSoundPlaying = false;
    DWORD g_BagSoundStartTick = 0;
    DWORD g_BagSoundDurationMs = 0;
    int g_JumpLastSource = -1;
    int g_JumpLastIndex = -1;
    FString g_JumpLastName;

    DWORD GetSoundWavDurationMs(const byte* pData, DWORD dwSize)
    {
        if (dwSize < 44 || memcmp(pData, "RIFF", 4) != 0 || memcmp(pData + 8, "WAVE", 4) != 0)
            return 0;
        DWORD byteRate = 0, dataSize = 0, pos = 12;
        while (pos + 8 <= dwSize)
        {
            const byte* p = pData + pos;
            DWORD chunkSize = p[4] | (p[5] << 8) | (p[6] << 16) | ((DWORD)p[7] << 24);
            if (!byteRate && memcmp(p, "fmt ", 4) == 0 && pos + 24 <= dwSize)
                byteRate = p[16] | (p[17] << 8) | (p[18] << 16) | ((DWORD)p[19] << 24);
            else if (!dataSize && memcmp(p, "data", 4) == 0)
                dataSize = chunkSize < dwSize - pos - 8 ? chunkSize : dwSize - pos - 8;
            if (byteRate && dataSize)
                break;
            pos += 8 + chunkSize + (chunkSize & 1);
        }
        if (!byteRate || !dataSize)
            return 0;
        return (DWORD)((unsigned long long)dataSize * 1000 / byteRate);
    }

    bool IsSoundPlayingNow()
    {
        DWORD nowTick = GetTickCount();
        if (g_ThemeSoundPlaying && g_ThemeSoundDurationMs
            && nowTick - g_ThemeSoundStartTick >= g_ThemeSoundDurationMs)
            g_ThemeSoundPlaying = false;
        if (g_BagSoundPlaying && g_BagSoundDurationMs
            && nowTick - g_BagSoundStartTick >= g_BagSoundDurationMs)
            g_BagSoundPlaying = false;
        return g_ThemeSoundPlaying || g_BagSoundPlaying;
    }
}

void SoundPlayer::Stop()
{
    if (IsSoundPlayingNow())
        PlaySound(NULL, NULL, 0);
    g_ThemeSoundPlaying = false;
    g_BagSoundPlaying = false;
}

bool SoundPlayer::IsPlaying()
{
    return IsSoundPlayingNow();
}

void SoundPlayer::PlayThemeSoundFile(const char* pFileName)
{
    if (!pFileName || !*pFileName)
        return;
    DWORD dwSize = 0;
    if (auto pBuffer = static_cast<byte*>(CLoadingExt::GetExtension()->ReadWholeFile(pFileName, &dwSize)))
    {
        Stop();
        g_SoundWavData.assign(pBuffer, pBuffer + dwSize);
        GameDeleteArray(pBuffer, dwSize);
        if (dwSize > 0 && PlaySound(reinterpret_cast<LPCSTR>(g_SoundWavData.data()), NULL, SND_MEMORY | SND_ASYNC))
        {
            g_ThemeSoundPlaying = true;
            g_ThemeSoundStartTick = GetTickCount();
            g_ThemeSoundDurationMs = GetSoundWavDurationMs(g_SoundWavData.data(), dwSize);
        }
    }
}

void SoundPlayer::PlayBagSound(const char* pSoundName, int volume)
{
    if (!pSoundName || !*pSoundName)
        return;
    std::vector<byte> wavData;
    if ((!AudioBagSound::TryBuildWavFromFile(pSoundName, wavData, volume) || wavData.empty())
        && (!AudioBagSound::TryBuildWav(pSoundName, wavData, volume) || wavData.empty()))
        return;
    Stop();
    g_SoundWavData.assign(wavData.begin(), wavData.end());
    if (PlaySound(reinterpret_cast<LPCSTR>(g_SoundWavData.data()), NULL, SND_MEMORY | SND_ASYNC))
    {
        g_BagSoundPlaying = true;
        g_BagSoundStartTick = GetTickCount();
        g_BagSoundDurationMs = GetSoundWavDurationMs(g_SoundWavData.data(), (DWORD)g_SoundWavData.size());
    }
}

bool SoundPlayer::IsSameJumpTarget(int source, int index, const FString& soundName)
{
    return g_JumpLastSource == source && g_JumpLastIndex == index && g_JumpLastName == soundName;
}

void SoundPlayer::SetJumpTarget(int source, int index, const FString& soundName)
{
    g_JumpLastSource = source;
    g_JumpLastIndex = index;
    g_JumpLastName = soundName;
}

// ============================================================
// TransparencyHelper implementation
// ============================================================

void TransparencyHelper::Init(HWND hWnd, const char* iniKey)
{
	if (m_initialized)
		return;
	m_initialized = true;

	int opacity = 255;
	CINI fa2;
	FString path = CFinalSunAppExt::ExePathExt;
	path += "\\FinalAlert.ini";
	fa2.ClearAndLoad(path);
	opacity = fa2.GetInteger("UserInterface", iniKey, 255);
	opacity = std::max(1, std::min(255, opacity));

	DWORD dwEx = ::GetWindowLong(hWnd, GWL_EXSTYLE);
	dwEx |= WS_EX_LAYERED;
	::SetWindowLong(hWnd, GWL_EXSTYLE, dwEx);
	::SetLayeredWindowAttributes(hWnd, 0, opacity, LWA_ALPHA);
	::SetWindowPos(hWnd, NULL, 0, 0, 0, 0,
		SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
        m_restingAlpha = opacity;

	if (opacity < 255)
	{
		ArmMouseLeave(hWnd);
		::SetTimer(hWnd, HOVER_TIMER_ID, HOVER_INTERVAL, nullptr);
	}
}

void TransparencyHelper::ArmMouseLeave(HWND hWnd)
{
	// Track WM_MOUSELEAVE for the client area.
	// When the mouse leaves, we'll do a one-shot check to decide
	// whether to restore transparency (vs. mouse is over a dropdown).
	TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hWnd, 0 };
	::TrackMouseEvent(&tme);
}

void TransparencyHelper::SetTransparency(HWND hWnd, int alpha)
{
	DWORD dwEx = ::GetWindowLong(hWnd, GWL_EXSTYLE);
	if (!(dwEx & WS_EX_LAYERED))
	{
		dwEx |= WS_EX_LAYERED;
		::SetWindowLong(hWnd, GWL_EXSTYLE, dwEx);
	}
	else
	{
		// Reapplying the same alpha on every mouse move recomposes the window.
		// Query the HWND itself since multiple instances can change opacity.
		BYTE current = 0;
		DWORD flags = 0;
		if (::GetLayeredWindowAttributes(hWnd, nullptr, &current, &flags)
			&& flags == LWA_ALPHA && current == alpha)
			return;
	}
	::SetLayeredWindowAttributes(hWnd, 0, alpha, LWA_ALPHA);
}

void TransparencyHelper::ApplyTransparency(HWND hWnd, int alpha, const char* iniKey)
{
	SetTransparency(hWnd, alpha);
	m_restingAlpha = alpha;

	if (alpha == 255)
	{
		::KillTimer(hWnd, HOVER_TIMER_ID);
		RemoveProp(hWnd, "TransparencyHover");
	}
	else
	{
		ArmMouseLeave(hWnd);
		::SetTimer(hWnd, HOVER_TIMER_ID, HOVER_INTERVAL, nullptr);
	}

	CINI fa2;
	FString path = CFinalSunAppExt::ExePathExt;
	path += "\\FinalAlert.ini";
	fa2.ClearAndLoad(path);
	fa2.WriteString("UserInterface", iniKey, std::to_string(alpha).c_str());
	fa2.WriteToFile(path);
}

bool TransparencyHelper::IsCursorOverWindow(HWND hWnd)
{
	POINT pt;
	::GetCursorPos(&pt);
	HWND hWndUnder = ::WindowFromPoint(pt);

	if (!hWndUnder)
		return false;
	if (hWnd == hWndUnder || ::IsChild(hWnd, hWndUnder))
		return true;

	// Walk owner chain for popup windows (e.g., tooltips)
	HWND hOwner = hWndUnder;
	while ((hOwner = ::GetWindow(hOwner, GW_OWNER)) != NULL)
	{
		if (hOwner == hWnd || ::IsChild(hWnd, hOwner))
			return true;
	}

	return false;
}

bool TransparencyHelper::HasAnyDropdownOpen(HWND hWnd)
{
	bool hasOpen = false;
	::EnumChildWindows(hWnd, [](HWND hChild, LPARAM lParam) -> BOOL {
		bool* pResult = reinterpret_cast<bool*>(lParam);

		// GetComboBoxInfo is safe to call even when the ComboBox is in a
		// modal dropdown loop ?C it doesn't send a message, just reads state.
		COMBOBOXINFO cbi = { sizeof(cbi) };
		if (::GetComboBoxInfo(hChild, &cbi))
		{
			if (cbi.hwndList && ::IsWindowVisible(cbi.hwndList))
			{
				*pResult = true;
				return FALSE; // stop enumeration
			}
		}

		return TRUE;
	}, reinterpret_cast<LPARAM>(&hasOpen));

	return hasOpen;
}

void TransparencyHelper::ShowTransparencyMenu(HWND hWnd)
{
	HMENU hMenu = ::CreatePopupMenu();
	::AppendMenu(hMenu, MF_STRING, IDM_OPAQUE,
		Translations::TranslateOrDefault("TransparencyMenu.100", "Opaque (100%)"));
	::AppendMenu(hMenu, MF_STRING, IDM_NEAR_FULL,
		Translations::TranslateOrDefault("TransparencyMenu.75", "75% Opacity"));
	::AppendMenu(hMenu, MF_STRING, IDM_HALF,
		Translations::TranslateOrDefault("TransparencyMenu.50", "50% Opacity"));
	::AppendMenu(hMenu, MF_STRING, IDM_TRANSPARENT,
		Translations::TranslateOrDefault("TransparencyMenu.25", "25% Opacity"));
	::AppendMenu(hMenu, MF_STRING, IDM_FULL_TRANSPARENT,
		Translations::TranslateOrDefault("TransparencyMenu.1", "1% Opacity"));

	POINT pt;
	::GetCursorPos(&pt);
	::SetForegroundWindow(hWnd);
	::TrackPopupMenu(hMenu, TPM_LEFTALIGN | TPM_LEFTBUTTON, pt.x, pt.y, 0, hWnd, nullptr);
	::DestroyMenu(hMenu);
}

bool TransparencyHelper::HandleMessage(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam, const char* iniKey)
{
	switch (msg)
	{
	case WM_NCRBUTTONDOWN:
		if (wParam == HTCAPTION)
		{
			ShowTransparencyMenu(hWnd);
			return true;
		}
		break;

	case WM_INITMENUPOPUP:
		if (::GetMenuState((HMENU)wParam, IDM_OPAQUE, MF_BYCOMMAND) != -1)
			return true;
		break;

	case WM_SETFOCUS:
	{
		// Window got focus (mouse click, Alt+Tab, etc.) - make opaque.
		// Covers the case where the user clicks on this window to dismiss
		// a ComboBox dropdown in another window.
		SetProp(hWnd, "TransparencyHover", (HANDLE)TRUE);
		SetTransparency(hWnd, 255);
		ArmMouseLeave(hWnd);
		return false; // don't consume, let default handler run
	}

	case WM_MOUSEMOVE:
	case WM_NCMOUSEMOVE:
	{
		// Mouse entered our window (or moved within it) - make opaque immediately
		// and re-arm WM_MOUSELEAVE tracking.
		SetProp(hWnd, "TransparencyHover", (HANDLE)TRUE);
		SetTransparency(hWnd, 255);
		ArmMouseLeave(hWnd);
		return false; // don't consume, let default handler run
	}

	case WM_MOUSELEAVE:
	case WM_NCMOUSELEAVE:
	{
		// The polling timer (started in Init) handles leave detection.
		// No need to start a new timer here - the continuous poller
		// will check IsCursorOverWindow and restore transparency if needed.
		return false; // let MFC process WM_MOUSELEAVE for control hover state
	}

	case WM_TIMER:
		if (wParam == HOVER_TIMER_ID)
		{
			if (m_restingAlpha == 255)
			{
				::KillTimer(hWnd, HOVER_TIMER_ID);
				RemoveProp(hWnd, "TransparencyHover");
				return true;
			}

			// If any ComboBox dropdown is open, keep the window opaque
			// while the dropdown is visible.
			if (HasAnyDropdownOpen(hWnd))
			{
				SetTransparency(hWnd, 255);
				SetProp(hWnd, "TransparencyHover", (HANDLE)TRUE);
				return true;
			}

			// Continuous polling: check if the mouse is over our window
			// and correct the transparency state accordingly.
			// This catches edge cases where WM_MOUSEMOVE/WM_MOUSELEAVE
			// may not fire (e.g. external window on top, window closure).
			bool isOver = IsCursorOverWindow(hWnd);
			bool wasHover = GetProp(hWnd, "TransparencyHover") != nullptr;

			if (isOver && !wasHover)
			{
				// Mouse entered our window (missed by WM_MOUSEMOVE) - make opaque
				SetTransparency(hWnd, 255);
				SetProp(hWnd, "TransparencyHover", (HANDLE)TRUE);
				ArmMouseLeave(hWnd);
			}
			else if (!isOver && wasHover)
			{
				// Mouse left our window (missed by WM_MOUSELEAVE) - restore transparency
				SetTransparency(hWnd, m_restingAlpha);
				RemoveProp(hWnd, "TransparencyHover");
			}
			// else: state is consistent, nothing to do

			return true;
		}
		break;

	case WM_COMMAND:
	{
		UINT id = LOWORD(wParam);
		int alpha = -1;
		if (id == IDM_OPAQUE)           alpha = 255;
		else if (id == IDM_NEAR_FULL)   alpha = 191;
		else if (id == IDM_HALF)        alpha = 128;
		else if (id == IDM_TRANSPARENT) alpha = 64;
		else if (id == IDM_FULL_TRANSPARENT) alpha = 1;
		else
			return false;

		ApplyTransparency(hWnd, alpha, iniKey);
		return true;
	}
	}

	return false;
}

std::map<HWND, TooltipHelper*> TooltipHelper::TooltipHelperMap;

void TooltipHelper::Attach(HWND hTarget, const char* text)
{
	Detach();

	hStatic = hTarget;
	m_text = text ? text : "";

	// Subclass the static control to owner-draw a circle around its text.
	SetWindowLongPtr(hStatic, GWLP_USERDATA, (LONG_PTR)this);
	oldStaticProc = (WNDPROC)SetWindowLongPtr(hStatic, GWLP_WNDPROC, (LONG_PTR)StaticProc);
	TooltipHelperMap[hStatic] = this;

	hTooltip = CreateWindowEx(
		WS_EX_TOPMOST,
		TOOLTIPS_CLASS,
		nullptr,
		WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP,
		CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
		hTarget, nullptr, static_cast<HINSTANCE>(FA2sp::hInstance), nullptr);

	if (!hTooltip)
		return;

	TOOLINFO ti = { sizeof(ti) };
	// Tracking tooltip: visibility is controlled by this class instead of the
	// system's hover timing, which is unreliable for these small icons.
	ti.uFlags = TTF_IDISHWND | TTF_TRACK | TTF_ABSOLUTE | TTF_TRANSPARENT;
	ti.hwnd = hTarget;
	ti.uId = (UINT_PTR)hTarget;
	ti.lpszText = const_cast<char*>(m_text.c_str());
	SendMessage(hTooltip, TTM_ADDTOOL, 0, (LPARAM)&ti);
	SendMessage(hTooltip, TTM_SETMAXTIPWIDTH, 0, 400); // allow multiline

	if (ExtConfigs::EnableDarkMode)
	{
		SendMessage(hTooltip, TTM_SETTIPBKCOLOR, (WPARAM)RGB(30, 30, 30), 0);
		SendMessage(hTooltip, TTM_SETTIPTEXTCOLOR, (WPARAM)RGB(220, 220, 220), 0);
	}
	else
	{
		SendMessage(hTooltip, TTM_SETTIPBKCOLOR, (WPARAM)GetSysColor(COLOR_INFOBK), 0);
		SendMessage(hTooltip, TTM_SETTIPTEXTCOLOR, (WPARAM)GetSysColor(COLOR_INFOTEXT), 0);
	}

	InvalidateRect(hStatic, nullptr, TRUE);
}

void TooltipHelper::SetText(const char* text)
{
	m_text = text ? text : "";
	if (!hTooltip || !hStatic)
		return;

	TOOLINFO ti = { sizeof(ti) };
	ti.uFlags = TTF_IDISHWND;
	ti.hwnd = hStatic;
	ti.uId = (UINT_PTR)hStatic;
	ti.lpszText = const_cast<char*>(m_text.c_str());
	SendMessage(hTooltip, TTM_UPDATETIPTEXT, 0, (LPARAM)&ti);
}

void TooltipHelper::Detach()
{
	if (hStatic)
	{
		KillTimer(hStatic, HoverTimerId);
		KillTimer(hStatic, CheckTimerId);
	}

	if (IsWindow(hTooltip))
	{
		DestroyWindow(hTooltip);
	}
	hTooltip = nullptr;

	if (hStatic && IsWindow(hStatic))
	{
		if (oldStaticProc)
		{
			SetWindowLongPtr(hStatic, GWLP_WNDPROC, (LONG_PTR)oldStaticProc);
		}
		SetWindowLongPtr(hStatic, GWLP_USERDATA, 0);
		TooltipHelperMap.erase(hStatic);
	}

	oldStaticProc = nullptr;
	hStatic = nullptr;
	m_text.clear();
	m_shown = false;
	m_hovered = false;
}

bool TooltipHelper::IsCursorInside() const
{
	if (!hStatic || !IsWindow(hStatic))
		return false;

	RECT rc = {};
	if (!GetWindowRect(hStatic, &rc))
		return false;

	POINT pt = {};
	GetCursorPos(&pt);

	return PtInRect(&rc, pt) != FALSE;
}

void TooltipHelper::ShowTip()
{
	if (!hTooltip || !hStatic || m_text.empty())
		return;

	// Only one tip is visible at a time.
	for (auto& pair : TooltipHelperMap)
	{
		if (pair.second != this)
			pair.second->HideTip();
	}

	RECT rc = {};
	if (!GetWindowRect(hStatic, &rc))
		return;

	TOOLINFO ti = { sizeof(ti) };
	ti.uFlags = TTF_IDISHWND | TTF_TRACK | TTF_ABSOLUTE | TTF_TRANSPARENT;
	ti.hwnd = hStatic;
	ti.uId = (UINT_PTR)hStatic;
	ti.lpszText = const_cast<char*>(m_text.c_str());

	// Anchor the tip just below the icon; the system keeps it on screen.
	KillTimer(hStatic, HoverTimerId);
	SendMessage(hTooltip, TTM_TRACKPOSITION, 0, MAKELPARAM(rc.left, rc.bottom + 4));
	SendMessage(hTooltip, TTM_TRACKACTIVATE, TRUE, (LPARAM)&ti);

	m_shown = true;
	SetTimer(hStatic, CheckTimerId, CheckIntervalMs, nullptr);
	InvalidateRect(hStatic, nullptr, TRUE);
}

void TooltipHelper::HideTip()
{
	if (!m_shown)
		return;

	if (hTooltip && hStatic)
	{
		TOOLINFO ti = { sizeof(ti) };
		ti.uFlags = TTF_IDISHWND | TTF_TRACK | TTF_ABSOLUTE | TTF_TRANSPARENT;
		ti.hwnd = hStatic;
		ti.uId = (UINT_PTR)hStatic;
		SendMessage(hTooltip, TTM_TRACKACTIVATE, FALSE, (LPARAM)&ti);
	}

	m_shown = false;
	if (hStatic && IsWindow(hStatic))
	{
		KillTimer(hStatic, CheckTimerId);
		InvalidateRect(hStatic, nullptr, TRUE);
	}
}

LRESULT CALLBACK TooltipHelper::StaticProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	auto itr = TooltipHelperMap.find(hWnd);
	if (itr != TooltipHelperMap.end())
		return itr->second->OnStaticMessage(hWnd, msg, wParam, lParam);

	return DefWindowProc(hWnd, msg, wParam, lParam);
}

LRESULT TooltipHelper::OnStaticMessage(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	switch (msg)
	{
	case WM_PAINT:
	{
		PAINTSTRUCT ps;
		HDC hdc = BeginPaint(hWnd, &ps);
		DrawCircle(hWnd, hdc);
		EndPaint(hWnd, &ps);
		return 0;
	}
	case WM_MOUSEMOVE:
		if (!m_hovered)
		{
			m_hovered = true;
			TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hWnd, 0 };
			TrackMouseEvent(&tme);

			// Show the tip automatically after a short hover.
			SetTimer(hWnd, HoverTimerId, HoverDelayMs, nullptr);
			InvalidateRect(hWnd, nullptr, TRUE);
		}

		// Keep the state in sync in case the system hid the tip window.
		if (m_shown && !IsWindowVisible(hTooltip))
		{
			m_shown = false;
			InvalidateRect(hWnd, nullptr, TRUE);
		}
		break;
	case WM_MOUSELEAVE:
		// A tip covering the icon may cause a spurious leave while the cursor
		// is still on the icon, so verify with the actual cursor position.
		if (IsCursorInside())
			break;

		if (m_hovered)
		{
			m_hovered = false;
			InvalidateRect(hWnd, nullptr, TRUE);
		}
		KillTimer(hWnd, HoverTimerId);
		HideTip();
		break;
	case WM_LBUTTONDOWN:
	case WM_RBUTTONDOWN:
		// Click shows the tip immediately; clicking again hides it.
		if (IsWindowVisible(hTooltip))
			HideTip();
		else
			ShowTip();
		return 0;
	case WM_TIMER:
		if (wParam == HoverTimerId)
		{
			KillTimer(hWnd, HoverTimerId);
			if (m_hovered && IsCursorInside())
				ShowTip();
		}
		else if (wParam == CheckTimerId)
		{
			// Fallback in case the leave notification got lost.
			if (!IsCursorInside())
				HideTip();
		}
		break;
	case WM_NCDESTROY:
	{
		// The tip is a child of the icon and is already gone at this point.
		WNDPROC oldProc = oldStaticProc;

		KillTimer(hWnd, HoverTimerId);
		KillTimer(hWnd, CheckTimerId);
		hTooltip = nullptr;
		oldStaticProc = nullptr;
		hStatic = nullptr;
		TooltipHelperMap.erase(hWnd);
		m_shown = false;
		m_hovered = false;
		m_text.clear();
		SetWindowLongPtr(hWnd, GWLP_USERDATA, 0);

		return oldProc ? CallWindowProc(oldProc, hWnd, msg, wParam, lParam)
			: DefWindowProc(hWnd, msg, wParam, lParam);
	}
	}

	if (!oldStaticProc)
		return DefWindowProc(hWnd, msg, wParam, lParam);

	return CallWindowProc(oldStaticProc, hWnd, msg, wParam, lParam);
}

void TooltipHelper::DrawCircle(HWND hWnd, HDC hdc)
{
	RECT rc;
	GetClientRect(hWnd, &rc);

	bool dark = ExtConfigs::EnableDarkMode;
	COLORREF bgColor = dark ? RGB(32, 32, 32) : GetSysColor(COLOR_BTNFACE);
	COLORREF textColor;
	if (m_shown)
		textColor = dark ? RGB(255, 215, 120) : RGB(210, 120, 0);
	else if (m_hovered)
		textColor = dark ? RGB(180, 225, 255) : RGB(0, 140, 255);
	else
		textColor = dark ? RGB(120, 190, 255) : RGB(0, 90, 200);

	HBRUSH bg = CreateSolidBrush(bgColor);
	FillRect(hdc, &rc, bg);
	DeleteObject(bg);

	SetBkMode(hdc, TRANSPARENT);
	SetTextColor(hdc, textColor);
	DrawText(hdc, "?", -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}
