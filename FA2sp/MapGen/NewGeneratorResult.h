#pragma once

#include "CMapGenPatch.h"
#include "../Algorithms/base64.h"
#include "../Algorithms/lcw.h"
#include "../Algorithms/lzo.h"
#include <sstream>

namespace NewGeneratorImport
{
    // Read only the verified YRM produced by the child process. Scenario
    // metadata and player waypoints belong to the open editor document.
    inline GeneratedMap ReadResult(std::istream& input, int stride)
    {
        GeneratedMap map;
        map.stride = stride;
        map.cells.resize(stride * stride);
        if (!input) throw std::runtime_error("NewGenerator produced no map");
        std::string section, line, iso, overlays, data;
        const auto object = [stride](int x, int y, const std::string& type) {
            if (x <= 0 || y <= 0 || x >= stride || y >= stride || type.empty())
                throw std::runtime_error("Invalid generated object");
            return GeneratedMap::Object{{x, y}, type};
        };
        while (std::getline(input, line))
        {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty() || line[0] == ';') continue;
            if (line[0] == '[') { section = line; continue; }
            const auto split = line.find('=');
            if (split == line.npos) continue;
            const auto value = line.substr(split + 1);
            if (section == "[IsoMapPack5]") iso += value;
            else if (section == "[OverlayPack]") overlays += value;
            else if (section == "[OverlayDataPack]") data += value;
            else if (section == "[Terrain]")
            {
                const int key = std::stoi(line);
                map.trees.push_back(object(key % 1000, key / 1000, value));
            }
            else if (section == "[Structures]")
            {
                std::istringstream fields(value);
                std::string owner, type, health, x, y;
                std::getline(fields, owner, ',');
                std::getline(fields, type, ',');
                std::getline(fields, health, ',');
                std::getline(fields, x, ',');
                std::getline(fields, y, ',');
                map.structures.push_back(object(std::stoi(x), std::stoi(y), type));
            }
        }
        const auto plane = [](const std::string& text) {
            const auto packed = base64::decode(text);
            auto bytes = lcw::decompress(packed.data(), static_cast<int>(packed.size()));
            if (bytes.size() != 512 * 512) throw std::runtime_error("Invalid overlay plane");
            return bytes;
        };
        const auto types = plane(overlays), frames = plane(data);
        const auto packed = base64::decode(iso);
        const auto raw = lzo::decompress(packed.data(), static_cast<int>(packed.size()));
        if (raw.empty() || raw.size() % sizeof(IsoMapPack5Entry))
            throw std::runtime_error("Invalid IsoMapPack5");
        for (size_t i = 0; i < raw.size(); i += sizeof(IsoMapPack5Entry))
        {
            IsoMapPack5Entry entry;
            memcpy(&entry, raw.data() + i, sizeof(entry));
            const int x = entry.X, y = entry.Y;
            if (x <= 0 || y <= 0 || x >= stride || y >= stride)
                throw std::runtime_error("Invalid generated coordinate");
            const int index = x + 512 * y;
            const auto overlay = static_cast<BYTE>(types[index]);
            map.cells[x + stride * y] = {entry.TileIndex, entry.TileSubIndex, entry.Level,
                overlay == 255 ? -1 : overlay, static_cast<BYTE>(frames[index])};
        }
        return map;
    }
}
