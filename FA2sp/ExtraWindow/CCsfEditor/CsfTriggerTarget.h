#pragma once
#include <Windows.h>
#include <span>

namespace Csf
{
    struct TriggerTarget
    {
        int editor;
        bool event;
        int slot;
        HWND control;
    };

    // Only live, enabled CSF parameters are candidates. A previous popup or focus
    // is a hint, never a prerequisite for applying a label.
    inline const TriggerTarget* ChooseTarget(std::span<const TriggerTarget> candidates,
        int activeEditor, HWND preferred)
    {
        const TriggerTarget* fallback = nullptr;
        int count = 0;
        for (const auto& candidate : candidates)
        {
            if (activeEditor >= 0 && candidate.editor != activeEditor)
                continue;
            if (candidate.editor == activeEditor && preferred && candidate.control == preferred)
                return &candidate;
            fallback = &candidate;
            ++count;
        }
        return count == 1 ? fallback : nullptr;
    }
}
