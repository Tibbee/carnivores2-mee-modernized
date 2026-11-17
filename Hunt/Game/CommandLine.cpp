// ==========================================================================
// CommandLine.cpp
// ==========================================================================

#include "Hunt.h"
#include "Core/CommandLineParse.h"
#include "Core/ScoreMod.h"
#include "Network/NetworkManager.h"

// The engine's destination for each wire slot. Kept here rather than in
// ScoreMod.h because these globals belong to the engine, not to the format.
static float* ScoreModTarget(ScoreModSlot slot)
{
  switch (slot) {
  case ScoreModSlot::Camo:     return &ScoreMod_Camo;
  case ScoreModSlot::Radar:    return &ScoreMod_Radar;
  case ScoreModSlot::Scent:    return &ScoreMod_Scent;
  case ScoreModSlot::Double:   return &ScoreMod_Double;
  case ScoreModSlot::Tranq:    return &ScoreMod_Tranq;
  case ScoreModSlot::Observer: return &ScoreMod_Observer;
  case ScoreModSlot::Count:    break;
  }
  return nullptr;
}

static bool equals_nocase(const char* lhs, const char* rhs)
{
  return _stricmp(lhs, rhs) == 0;
}

static void LogInvalidCommandLineOption(const char* option)
{
  char message[128];
  sprintf_s(message, sizeof(message),
            "Command line: ignoring invalid %s option value.\n", option);
  PrintLog(message);
}

void ProcessCommandLine()
{
  // Survival is a launch identity: reset it here so a prior -survival launch in
  // the same process cannot leak into a later normal hunt. The loop below sets
  // it again if -survival is present this launch.
  g_SurvivalSession = false;

  auto sync_resolution_option = [](int width, int height) {
    for (int r = 0; r < ResCount; r++) {
      if (ResolutionList[r].w == width && ResolutionList[r].h == height) {
        CurRes = r;
        OptRes = r;
        return;
      }
    }
  };

  int requestedWidth = WinW;
  int requestedHeight = WinH;
  BOOL requestedFullscreen = FULLSCREEN;
  BOOL requestedBorderless = BORDERLESS;
  bool hasRequestedResolution = false;
  bool hasRequestedFullscreen = false;
  bool hasRequestedBorderless = false;

  for (int a=0; a<__argc; a++)
  {
    LPSTR s = __argv[a];
    const char* value = nullptr;

    if (equals_nocase(s, "/nofullscreen") || equals_nocase(s, "-nofullscreen") ||
        equals_nocase(s, "/windowed") || equals_nocase(s, "-windowed")) {
      requestedFullscreen = false;
      requestedBorderless = false;
      hasRequestedFullscreen = true;
      hasRequestedBorderless = true;
      continue;
    }

    if (equals_nocase(s, "/fullscreen") || equals_nocase(s, "-fullscreen")) {
      requestedFullscreen = true;
      requestedBorderless = false;
      hasRequestedFullscreen = true;
      hasRequestedBorderless = true;
      continue;
    }

    if (equals_nocase(s, "/borderless") || equals_nocase(s, "-borderless")) {
      requestedFullscreen = false;
      requestedBorderless = true;
      hasRequestedFullscreen = true;
      hasRequestedBorderless = true;
      continue;
    }

    if (equals_nocase(s, "/vmode1")) { requestedWidth = 320; requestedHeight = 240; hasRequestedResolution = true; continue; }
    if (equals_nocase(s, "/vmode2")) { requestedWidth = 400; requestedHeight = 300; hasRequestedResolution = true; continue; }
    if (equals_nocase(s, "/vmode3")) { requestedWidth = 512; requestedHeight = 384; hasRequestedResolution = true; continue; }
    if (equals_nocase(s, "/vmode4")) { requestedWidth = 640; requestedHeight = 480; hasRequestedResolution = true; continue; }
    if (equals_nocase(s, "/vmode5")) { requestedWidth = 800; requestedHeight = 600; hasRequestedResolution = true; continue; }

    if (CommandLineOptionValue(s, "/res=", &value) ||
        CommandLineOptionValue(s, "-res=", &value)) {
      int width, height;
      if (ParseCommandLineResolution(value, width, height)) {
        requestedWidth = width;
        requestedHeight = height;
        hasRequestedResolution = true;
      } else {
        LogInvalidCommandLineOption("res=");
      }
      continue;
    }

    if (CommandLineOptionValue(s, "x=", &value))
    {
      float coordinate = 0.0f;
      if (ParseCommandLineFloat(value, coordinate)) {
        const float scaled = coordinate * 256.f;
        if (!std::isfinite(scaled)) {
          LogInvalidCommandLineOption("x=");
          continue;
        }
        PlayerX = scaled;
        LockLanding = true;
      } else {
        LogInvalidCommandLineOption("x=");
      }
      continue;
    }

    if (CommandLineOptionValue(s, "y=", &value))
    {
      float coordinate = 0.0f;
      if (ParseCommandLineFloat(value, coordinate)) {
        const float scaled = coordinate * 256.f;
        if (!std::isfinite(scaled)) {
          LogInvalidCommandLineOption("y=");
          continue;
        }
        PlayerZ = scaled;
        LockLanding = true;
      } else {
        LogInvalidCommandLineOption("y=");
      }
      continue;
    }

    if (CommandLineOptionValue(s, "reg=", &value))
    {
      int registration = 0;
      if (ParseCommandLineInt(value, registration))
        TrophyRoom.RegNumber = registration;
      else
        LogInvalidCommandLineOption("reg=");
      continue;
    }

    if (CommandLineOptionValue(s, "prj=", &value))
    {
      const CommandLineCopyResult result =
          CopyCommandLineOption(ProjectName, sizeof(ProjectName), s, "prj=");
      if (result == CommandLineCopyResult::Invalid)
        LogInvalidCommandLineOption("prj=");
      continue;
    }

    if (CommandLineOptionValue(s, "din=", &value))
    {
      int dinoFlags = 0;
      if (ParseCommandLineInt(value, dinoFlags) && dinoFlags >= 0 && dinoFlags <= 1023)
        TargetDino = dinoFlags * 1024;
      else
        LogInvalidCommandLineOption("din=");
      continue;
    }

    if (CommandLineOptionValue(s, "wep=", &value))
    {
      int weaponFlags = 0;
      if (ParseCommandLineInt(value, weaponFlags) && weaponFlags >= 0 && weaponFlags <= 1023)
        WeaponPres = weaponFlags;
      else
        LogInvalidCommandLineOption("wep=");
      continue;
    }

    if (CommandLineOptionValue(s, "dtm=", &value))
    {
      int dayNight = 0;
      if (ParseCommandLineInt(value, dayNight) && dayNight >= 0 && dayNight <= 2)
        OptDayNight = dayNight;
      else
        LogInvalidCommandLineOption("dtm=");
      continue;
    }

    if (CommandLineOptionValue(s, "server=", &value))
    {
      const CommandLineCopyResult result =
          CopyCommandLineOption(g_Network.m_serverAddress,
                                sizeof(g_Network.m_serverAddress), s, "server=");
      if (result == CommandLineCopyResult::Invalid)
        LogInvalidCommandLineOption("server=");
      continue;
    }

    if (equals_nocase(s, "-debug"))   DEBUG = true;
    if (equals_nocase(s, "-double"))  DoubleAmmo = true;
    if (equals_nocase(s, "-huntdog"))  g_GameMode = GameMode::DogMode;
    if (equals_nocase(s, "-nightvision")) { NightVisionMode = true; g_GameMode = GameMode::NightVision; }
    // Purchased accessory: the state only says "may be toggled". It is a
    // renderer flag like night vision, so it deliberately does not touch
    // g_GameMode -- the previous line only does that as a legacy quirk.
    if (equals_nocase(s, "-flashlight"))  FlashlightMode = true;
    if (equals_nocase(s, "-radar"))   RadarMode = true;
    if (equals_nocase(s, "-survival"))  g_GameMode = GameMode::SurvivalMode;
  // Survival is a launch identity, not just the mode slot: ReInitGame clears
  // the mode and a scoped survival weapon then reassigns OpticScope. Capture
  // the flag here so session-lifetime checks (InSurvivalSession) stay true for
  // the whole session instead of only while the slot still reads Survival.
  if (g_GameMode == GameMode::SurvivalMode) g_SurvivalSession = true;
    if (equals_nocase(s, "-sonar"))   { SonarMode = true; g_GameMode = GameMode::SonarMode; }
    if (equals_nocase(s, "-scanner"))   { ScannerMode = true; g_GameMode = GameMode::ScannerMode; }
    if (equals_nocase(s, "-scent"))   ScentMode = true;
    if (equals_nocase(s, "-camo"))   CamoMode = true;
    if (equals_nocase(s, "-multiplayer"))   Multiplayer = true;
    if (equals_nocase(s, "-host"))   Host = true;
    if (equals_nocase(s, "-cisk"))   CiskMode = true;
    if (equals_nocase(s, "-tranq")) Tranq = true;
    if (equals_nocase(s, "-observ")) ObservMode = true;
    if (equals_nocase(s, "-camspin")) CamSpin = true;
    if (equals_nocase(s, "-camfixed")) CamFixed = true;
    if (equals_nocase(s, "-camtravel")) { CamSpin = true; CamTravel = true; }

    // smod=camo,radar,scent,double,tranq,observer. The order lives in
    // Hunt/Core/ScoreMod.h and is shared with the Menu's assembly, so the two
    // cannot drift apart. Modders can override these via the 'accessories {}'
    // block in _RES.TXT (parsed by Menu/ScriptParse.cpp ReadAccessories()).
    if (CommandLineOptionValue(s, "smod=", &value)) {
      float mods[kScoreModSlotCount] = {0};
      const int got = ParseScoreModPayload(value, mods);
      for (int i = 0; i < got; ++i) {
        const ScoreModSlot slot = kScoreModWireOrder[i];
        float* target = ScoreModTarget(slot);
        if (target) *target = mods[static_cast<int>(slot)];
      }
    }

  }

  if (hasRequestedFullscreen) FULLSCREEN = requestedFullscreen;
  if (hasRequestedBorderless) BORDERLESS = requestedBorderless;

  if (hasRequestedResolution) {
    if (ResCount > 0) {
      sync_resolution_option(requestedWidth, requestedHeight);
    }
    WinW = requestedWidth;
    WinH = requestedHeight;
  }
}
