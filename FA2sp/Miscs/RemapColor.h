#pragma once

#include <CPalette.h>
#include <Drawing.h>
#include <compare>
#include <functional>

// House colors from [Colors] carry their original HSV channels through rendering.
// RGB inputs also support editor-only colors, such as the RGB house color option.
class RemapColor
{
public:
    RemapColor(COLORREF rgb = 0)
        : First(GetRValue(rgb)), Second(GetGValue(rgb)), Third(GetBValue(rgb)), IsHSV(false)
    {
    }

    RemapColor(const BGRStruct& rgb)
        : RemapColor(RGB(rgb.R, rgb.G, rgb.B))
    {
    }

    explicit RemapColor(HSVClass hsv)
        : First(hsv.H), Second(hsv.S), Third(hsv.V), IsHSV(true)
    {
    }

    bool HasHSV() const { return IsHSV; }

    HSVClass ToHSV() const
    {
        if (IsHSV)
            return { First, Second, Third };

        return RGBClass{ First, Second, Third };
    }

    COLORREF ToRGB() const
    {
        if (IsHSV)
        {
            const RGBClass rgb = HSVClass{ First, Second, Third };
            return RGB(rgb.R, rgb.G, rgb.B);
        }

        return RGB(First, Second, Third);
    }

    unsigned int CacheKey() const
    {
        return RGB(First, Second, Third) | (static_cast<unsigned int>(IsHSV) << 24);
    }

    auto operator<=>(const RemapColor&) const = default;

private:
    unsigned char First, Second, Third;
    bool IsHSV;
};

template<>
struct std::hash<RemapColor>
{
    size_t operator()(const RemapColor& color) const noexcept
    {
        return std::hash<unsigned int>{}(color.CacheKey());
    }
};
