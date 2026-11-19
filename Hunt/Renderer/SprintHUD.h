#pragma once

#include "Core/PlayerSprint.h"

inline RECT DrawSprintMeter()
{
    if (!MyHealth || !UsesSprintMovement() || !lpVideoBuf ||
        g_PlayerSprint.StaminaPercent() == 100.0)
        return {};

    const int width = WinW / 4;
    const int height = (std::max)(3, WinH / 180);
    const int x = WinW - WinW / 20 - width;
    const int y = WinH / 40 + (std::max)(1, WinH / 200) + (std::max)(4, WinH / 100);
    if (width < 1 || x < 1 || x + width >= WinW || y < 1 || y + height >= WinH)
        return {};

    const auto position = [width](double percent) { return static_cast<int>(width * percent / 100.0); };
    const bool exhausted = g_PlayerSprint.Exhausted();
    const int filled = position(g_PlayerSprint.StaminaPercent());
    const float threshold = exhausted ? g_PlayerSettings.sprintRecoveryPercent
                                      : g_PlayerSettings.sprintExhaustionPercent;
    const int marker = (std::min)(width - 1, position(threshold));
    constexpr WORD border = 0x0001; // Nonzero for the OpenGL overlay.
    constexpr WORD background = (4 << 10) | (4 << 5) | 4;
    constexpr WORD gold = (29 << 10) | (23 << 5) | 8;
    constexpr WORD orange = (29 << 10) | (12 << 5) | 4;
    constexpr WORD tick = (31 << 10) | (31 << 5) | 27;
    const WORD fill = exhausted ? orange : gold;

    auto* pixels = static_cast<WORD*>(lpVideoBuf);
    for (int row = y - 1; row <= y + height; ++row) {
        auto* line = pixels + row * VideoPitch + x;
        line[-1] = line[width] = border;
        for (int column = 0; column < width; ++column) {
            if (row == y - 1 || row == y + height)
                line[column] = border;
            else if (column == marker)
                line[column] = tick;
            else
                line[column] = column < filled ? fill : background;
        }
    }
    return {x - 1, y - 1, x + width + 1, y + height + 1};
}
