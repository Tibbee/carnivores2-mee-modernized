#pragma once
#include <windows.h>

inline constexpr int kWalkKeyDefault = 'Q';
inline constexpr int kProneKeyDefault = 'Z';

inline int MouseButtonDownKey(UINT message, WPARAM button)
{
    switch (message) {
    case WM_LBUTTONDOWN: return VK_LBUTTON;
    case WM_RBUTTONDOWN: return VK_RBUTTON;
    case WM_MBUTTONDOWN: return VK_MBUTTON;
    case WM_XBUTTONDOWN: return HIWORD(button) == XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2;
    default: return 0;
    }
}

inline bool IsKeyHeld(const BYTE* state, int binding)
{
    return binding > 0 && binding <= 255 && (state[binding] & 128) != 0;
}

// Prefer the specific side when capturing a modifier in the Controls menu.
inline int CaptureModifierSide(const BYTE* state, int key)
{
    switch (key) {
    case VK_SHIFT:
        if (IsKeyHeld(state, VK_LSHIFT)) return VK_LSHIFT;
        if (IsKeyHeld(state, VK_RSHIFT)) return VK_RSHIFT;
        break;
    case VK_CONTROL:
        if (IsKeyHeld(state, VK_LCONTROL)) return VK_LCONTROL;
        if (IsKeyHeld(state, VK_RCONTROL)) return VK_RCONTROL;
        break;
    case VK_MENU:
        if (IsKeyHeld(state, VK_LMENU)) return VK_LMENU;
        if (IsKeyHeld(state, VK_RMENU)) return VK_RMENU;
        break;
    }
    return key;
}

inline bool KeyBindingsOverlap(int first, int second)
{
    if (first == 0 || second == 0) return false;
    if (first == second) return true;
    const auto isSideOf = [](int key, int generic) {
        return (generic == VK_SHIFT && (key == VK_LSHIFT || key == VK_RSHIFT)) ||
               (generic == VK_CONTROL && (key == VK_LCONTROL || key == VK_RCONTROL)) ||
               (generic == VK_MENU && (key == VK_LMENU || key == VK_RMENU));
    };
    return isSideOf(first, second) || isSideOf(second, first);
}

// Config-backed movement defaults yield to keys the active profile uses.
template <typename Keys>
int EffectiveMovementKey(int key, const Keys& keys, int nightVision, int flashlight,
                         int otherMovementKey = 0)
{
    const int occupied[] = {
        keys.fkForward, keys.fkBackward, keys.fkReload, keys.fkResupply,
        keys.fkHoldBreath, keys.fkFiringMode, keys.fkFire, keys.fkShow,
        keys.fkSLeft, keys.fkSRight, keys.fkStrafe, keys.fkJump, keys.fkRun,
        keys.fkCrouch, keys.fkCall, keys.fkCCall, keys.fkBinoc, nightVision, flashlight,
        otherMovementKey
    };
    for (int binding : occupied)
        if (KeyBindingsOverlap(key, binding)) return 0;
    return key;
}
// WM_KEYDOWN uses generic modifier VKs; saved defaults may name a side.
// Keep generic bindings working for either side without rewriting user saves.
inline bool KeyDownMatches(int binding, unsigned int key, unsigned int keyData)
{
    if (binding <= 0 || binding > 255) return false;
    if (binding == static_cast<int>(key)) return true;

    unsigned int sidedKey = key;
    if (key == VK_SHIFT)
        sidedKey = MapVirtualKey((keyData >> 16) & 0xFF, MAPVK_VSC_TO_VK_EX);
    else if (key == VK_CONTROL)
        sidedKey = (keyData & (1u << 24)) ? VK_RCONTROL : VK_LCONTROL;
    else if (key == VK_MENU)
        sidedKey = (keyData & (1u << 24)) ? VK_RMENU : VK_LMENU;
    return binding == static_cast<int>(sidedKey);
}

inline bool IsInitialKeyDown(unsigned int keyData)
{
    return (keyData & (1u << 30)) == 0;
}

// Map a virtual-key code to the scan code used by the key-name tables.
// The mouse buttons have no MapVirtualKey code, so they keep the legacy
// 124..129 range that the menu's key display expects.
inline int MapVKKey(int k)
{
    if (k == VK_LBUTTON) return 124;
    if (k == VK_RBUTTON) return 125;
    if (k == VK_MBUTTON) return 126;
    if (k == VK_XBUTTON1) return 128;
    if (k == VK_XBUTTON2) return 129;
    return MapVirtualKey(k, MAPVK_VK_TO_VSC);
}
