#pragma once
#include "CsfText.h"
#include <Windows.h>
#include <fstream>
#include <filesystem>

namespace Csf
{
    inline bool Matches(const std::string& path, const std::string& bytes)
    {
        std::ifstream input(path, std::ios::binary | std::ios::ate);
        if (!input || input.tellg() != static_cast<std::streamoff>(bytes.size()))
            return false;
        input.seekg(0);
        std::string actual(bytes.size(), '\0');
        return input.read(actual.data(), actual.size()) && actual == bytes;
    }

    inline bool Write(const std::string& path, const std::string& bytes, bool overwrite, Format format = Format::Binary)
    {
        Document check;
        if (!TextTable::Parse(format, bytes, check))
            return false;
        auto dir = std::filesystem::path(path).parent_path().string();
        char temp[MAX_PATH]{};
        if (!GetTempFileNameA(dir.c_str(), "csf", 0, temp))
            return false;
        std::ofstream output(temp, std::ios::binary | std::ios::trunc);
        output.write(bytes.data(), bytes.size());
        output.close();
        if (output && Matches(temp, bytes) &&
            MoveFileExA(temp, path.c_str(), MOVEFILE_WRITE_THROUGH | (overwrite ? MOVEFILE_REPLACE_EXISTING : 0)))
            return true;
        DeleteFileA(temp);
        return false;
    }
}
