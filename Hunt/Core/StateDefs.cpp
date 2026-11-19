// StateDefs.cpp -- Defines all global state (replaces the _MAIN_ role)
// This file is compiled once and provides storage for all extern declarations
// in GameState.h. It works by defining GLOBAL_DEFINE before including GameState.h,
// which makes the GLOBAL macro expand to nothing (instead of 'extern'), turning
// each declaration into a definition.

#define GLOBAL_DEFINE
#include "Core/GameState.h"
#include "Core/GameMode.h"
#include "Core/CameraBob.h"
#include "Core/PlayerProne.h"
#include "Core/PlayerSettings.h"
#include "Core/PlayerSprint.h"

PlayerSettings g_PlayerSettings;
PlayerSettings g_LoadedPlayerSettings;
PlayerHealthAccumulators g_PlayerHealthAccumulators;
PlayerSprint g_PlayerSprint;
CameraBob g_CameraBob;
PlayerProne g_PlayerProne;
CharacterRoster g_CharacterRoster;
RosterView<TDinoInfo> DinoInfo = g_CharacterRoster.Definitions();
RosterView<int> DinoAggressMulti = g_CharacterRoster.Aggression();
RosterView<TCharacterInfo> ChInfo = g_CharacterRoster.Models();

// Define the game mode global (declared extern in GameMode.h)
GameMode g_GameMode = GameMode::Normal;
// Captured once per launch from -survival (see CommandLine.cpp) so session
// identity survives the scope overlay that reassigns g_GameMode in Survival.
bool g_SurvivalSession = false;
// Overlay stash for menu round-trips (see GameMode.h); zero-init is Normal,
// which DismissMenuRestore() treats as "nothing to restore".
GameMode g_SavedOverlayMode = GameMode::Normal;
// NOTE: ScopePower/BinocularPower storage comes from GameState.h (GLOBAL
// tentatively defines them as zero). They are assigned sane defaults in
// InitEngine() so the first scoped frame never multiplies CameraW/H by 0.

// Hunt.cpp globals
char cheatcode[16] = "DEBUGUP";
