#pragma once

#include "FString.h"

#include <sstream>
#include <utility>

namespace IniOutput
{
    // Consume the completed stream once. The owner must outlive any
    // non-owning FileInfo in a MixPacker.
    inline FString Take(std::ostringstream& stream, bool utf8)
    {
        auto bytes = std::move(stream).str();
        FString result;
        result.swap(bytes);
        if (utf8)
            result.toUTF8();
        return result;
    }
}
