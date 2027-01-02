#pragma once
#include <optional>
#include <string>

namespace GameRules
{
    // Lookup by candidate name first. The caller resolves the actual loose/MIX source.
    template<typename Probe>
    std::string AnimationFile(const std::string& id, const std::string& image,
        bool theater, const std::string& extension, std::optional<bool> originalFlag,
        std::optional<bool> aliasFlag, char letter, bool ares, Probe present)
    {
        if (theater)
        {
            if (present(id + extension)) return id + extension;
            return present(id + ".SHP") ? id + ".SHP" : "";
        }
        auto original = image + ".SHP";
        auto generic = original;
        if (image.size() >= 2) generic[1] = 'G';
        bool replace = originalFlag.value_or(false);
        // A successful first load suppresses the subsequent original-section override.
        if (aliasFlag && (!originalFlag || present(original) || present(generic)))
            replace = *aliasFlag;
        auto file = original;
        if (replace && image.size() >= 2 && letter)
        {
            const char first = image[0] & ~0x20;
            const char second = image[1] & ~0x20;
            const bool supported = ares ? first >= 'A' && first <= 'Z' :
                first == 'G' || first == 'C' || first == 'N' || first == 'Y';
            if (supported && (second == 'A' || second == 'T')) file[1] = letter;
        }
        if (present(file)) return file;
        return generic != file && present(generic) ? generic : "";
    }
}
