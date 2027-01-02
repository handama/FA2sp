#include <CMixFile.h>
#include <CLoading.h>
#include <FAMemory.h>
#include <CFinalSunApp.h>
#include <CFinalSunDlg.h>

#include "../Helpers/STDHelpers.h"
#include "../FA2sp.h"
#include "StringtableLoader.h"
#include "CsfText.h"

#include <map>
#include <fstream>
#include "../Helpers/TheaterHelpers.h"
#include "../Ext/CFinalSunApp/Body.h"
#include "../Ext/CLoading/Body.h"
#include "Hooks.INI.h"
#include "../Ext/CLoading/AssetLookup.h"

wchar_t StringtableLoader::pStringBuffer[0x400] = {};
FMap<FString> StringtableLoader::CSFFiles_Stringtable;

FString StringtableLoader::QueryUIName(const char* pRegName, bool bOnlyOneLine)
{
    auto uiname = Variables::RulesMap.GetString(pRegName, "UIName", "");
    uiname.MakeLower();
    FString ccstring = "";
    if (uiname != "" && StringtableLoader::CSFFiles_Stringtable.find(uiname) != StringtableLoader::CSFFiles_Stringtable.end())
        ccstring = StringtableLoader::CSFFiles_Stringtable[uiname];
    if (ccstring == "")
        ccstring = Variables::RulesMap.GetString(pRegName, "Name", "");
    if (ccstring == "")
        ccstring = "MISSING";

    if (uiname.Find("nostr:") == 0) {
        ccstring = Variables::RulesMap.GetString(pRegName, "UIName", "").Mid(6);
    }

    auto lang = FinalAlertConfig::Language + "-";
    auto theater = TheaterHelpers::GetCurrentSuffix();
    theater.MakeUpper();
    theater = "RenameID" + theater;
    if (auto pString = CINI::FALanguage().TryGetString(lang + theater, pRegName))
    {
        ccstring = *pString;
    }
    else
    {
        if (auto pString = CINI::FALanguage().TryGetString(lang + "RenameID", pRegName))
        {
            ccstring = *pString;
        }
    }

    if (bOnlyOneLine)
    {
        ccstring.Replace("\r", "");
        int idx = ccstring.Find('\n');
        return idx == -1 ? ccstring : ccstring.Mid(0, idx);
    }

    return ccstring;
}

DEFINE_HOOK(4B2610, QueryUIName, 7)
{
    GET_STACK(char*, pRegName, 0x4);

    FString ccstring = StringtableLoader::QueryUIName(pRegName);

    memset(StringtableLoader::pStringBuffer, 0, sizeof(StringtableLoader::pStringBuffer));

    int len = MultiByteToWideChar(
        CP_ACP, 0,
        ccstring.c_str(), -1,
        StringtableLoader::pStringBuffer,
        0x400
    );

    if (len == 0) {
        StringtableLoader::pStringBuffer[0] = L'\0';
    }

    R->EAX(StringtableLoader::pStringBuffer);
    return 0x4B33EB;
}

DEFINE_HOOK(492C40, CSFFiles_Stringtables_Support, 7)
{
    CFinalSunDlg::LastSucceededOperation = 9;
    StringtableLoader::CSFFiles_Stringtable.clear();
    StringtableLoader::LoadCSFFiles();
    Logger::Debug("Successfully loaded %d csf labels.\n", StringtableLoader::CSFFiles_Stringtable.size());

    return 0x494341;
}

void StringtableLoader::LoadCSFFiles()
{
    AssetLookup::Batch batch(AssetLookup::Batch::Mode::Bulk);
    Files.clear();
    ++Revision;
    char nameBuffer[0x400];
    if (CLoading::HasMdFile())
        strcpy_s(nameBuffer, CINI::FAData->GetString("Filenames", "CSFYR", "RA2MD.CSF"));
    else
        strcpy_s(nameBuffer, CINI::FAData->GetString("Filenames", "CSF", "RA2.CSF"));
    LoadCSFFile(nameBuffer);
    char stringtable[20];
    for (int i = 0; i <= 99; ++i)
    {
        sprintf_s(stringtable, "stringtable%02d.csf", i);
        LoadCSFFile(stringtable);
    }
    for (int i = 0; i <= 99; ++i)
    {
        sprintf_s(stringtable, "stringtable%02d.llf", i);
        LoadCSFFile(stringtable);
    }
    for (int i = 0; i <= 99; ++i)
    {
        sprintf_s(stringtable, "lcstring%02d.ecs", i);
        LoadCSFFile(stringtable);
    }

    auto loadTranslatedCsf = [](const char* name)
    {
        auto fullName = FinalAlertConfig::Language + "-" + name;
        if (LoadCSFFile(fullName))
            return;
        LoadCSFFile(name);
    };

    loadTranslatedCsf("fa2extra.csf");
    loadTranslatedCsf("fa2extra.llf");
    loadTranslatedCsf("fa2extra.ecs");
    if (ExtConfigs::LoadCivilianStringtable)
    {
        loadTranslatedCsf("fa2civilian.csf");
        loadTranslatedCsf("fa2civilian.llf");
        loadTranslatedCsf("fa2civilian.ecs");
    }

    if (auto pSection = CINI::FAData->GetSection("ExtraStringtables"))
    {
        std::map<int, FString> collector;

        for (const auto& [key, index] : pSection->GetIndices())
            collector[index] = key;

        for (const auto& [_, key] : collector)
        {
            LoadCSFFile(key, CINI::FAData->GetBool("ExtraStringtables", key));
        }
    }
}

bool StringtableLoader::LoadCSFFile(const char* pName, bool fa2path)
{
    File file;
    file.name = AssetLookup::BaseName(pName);
    if (!AssetLookup::ReadLocated(pName, fa2path, file.original, file.path, file.archive))
        return false;

    if (!Csf::TextTable::Parse(Csf::FileFormat(file.name), file.original, file.data))
    {
        Logger::Error("Invalid string table: %s\n", pName);
        return false;
    }
    // The host hook and all editor queries use the merged in-memory table.
    for (const auto& entry : file.data.entries)
        CSFFiles_Stringtable[Csf::Key(entry.label).c_str()] = Csf::EncodeString(entry.Text(), CP_ACP).c_str();
    Files.emplace_back(std::move(file));
    return true;
}
