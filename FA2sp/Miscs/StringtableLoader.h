#pragma once
#include "../FA2sp.h"

#include "CsfDocument.h"
#include <map>
#include <fstream>

class StringtableLoader
{
public:
    static void LoadCSFFiles();
    static bool LoadCSFFile(const char* pName, bool fa2path = false);
    struct File
    {
        std::string name, path, archive, original;
        Csf::Document data;
    };
    static inline std::vector<File> Files;
    static inline unsigned Revision = 0;
    static FString QueryUIName(const char* pRegName, bool bOnlyOneLine = false);

    static FMap<FString> CSFFiles_Stringtable;
    static wchar_t pStringBuffer[0x400];
};