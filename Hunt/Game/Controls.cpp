// ==========================================================================
// Controls.cpp
// ==========================================================================

#include "Hunt.h"
#include <algorithm>
#include <cmath>
#include "Core/CameraBob.h"
#include "Core/HunterHearing.h"
#include "Core/PlayerProne.h"
#include "Core/PlayerSettings.h"
#include "Core/PlayerSprint.h"
#include "Core/UnattendedCapture.h"
#include "Core/WaterColor.h"  // water-colour-aware depth modulation
#include "Audio/AudioMath.h"
#ifdef _gl
#include "Workbench/WorkbenchUI.h"
#endif

static constexpr float kPlayerCeilingMargin = 64.0f;

void CaptureMouse(BOOL capture)
{
  if (!hwndMain || unattended_capture::options.enabled) return;
#ifdef _gl
  if (workbench::UIOwnsInput()) capture = false;
#endif

  if (capture) {
    RECT rect;
    GetClientRect(hwndMain, &rect);

    POINT p1 = { rect.left, rect.top };
    POINT p2 = { rect.right, rect.bottom };
    ClientToScreen(hwndMain, &p1);
    ClientToScreen(hwndMain, &p2);
    SetRect(&rect, p1.x, p1.y, p2.x, p2.y);

    ClipCursor(&rect);
    while (ShowCursor(false) >= 0);
    ResetMousePos();
  } else {
    ClipCursor(nullptr);
    while (ShowCursor(true) < 0);
  }
}

void ResetMousePos()
{
  if (!hwndMain) return;
#ifdef _gl
  if (workbench::UIOwnsInput()) return;
#endif

  if (!unattended_capture::options.enabled && blActive && _GameState && !IsPaused()) {
    POINT p = { VideoCX, VideoCY };
    ClientToScreen(hwndMain, &p);
    SetCursorPos(p.x, p.y);
  }
}

void SwitchMode(LPSTR lps, BOOL& b)
{
  b = !b;
  char buf[200];
  if (b) sprintf_s(buf, sizeof(buf),"%s is ON", lps);
  else sprintf_s(buf, sizeof(buf),"%s is OFF", lps);
  MessageBeep(0xFFFFFFFF);
  AddMessage(buf);
}

void ChangeViewR(int d1, int d2, int d3)
{
  char buf[200];
  (void)d2;
  ctViewR +=d1;
  ctViewRM+=d3;
  if (ctViewR<kViewDistanceMin) ctViewR = kViewDistanceMin;
  if (ctViewR>kViewDistanceMax) ctViewR = kViewDistanceMax;
  charViewR = (std::min)(ctViewR, 120);
  if (ctViewRM < kObjectDetailMin) ctViewRM = kObjectDetailMin;
  if (ctViewRM > kObjectDetailMax) ctViewRM = kObjectDetailMax;

  sprintf_s(buf, sizeof(buf),"ViewR = %d BMP at %d", ctViewR, ctViewRM);
  AddMessage(buf);

}

void ChangeCall()
{
  if (!TargetDino) return;
  if (ChCallTime)
    for (int t=0; t<32; t++)
    {
      TargetCall++;
      if (TargetCall>32) TargetCall=10;
      if (TargetDino & (1<<TargetCall)) break;
    }
  ChCallTime = 2048;
}

void ToggleBinocular()
{
  if (Weapon.state) return;
  if (IsUnderwater()) return;
  if (!MyHealth) return;
  g_GameMode = (g_GameMode == GameMode::Binocular) ? GameMode::Normal : GameMode::Binocular;
  // Note: unlike the original engine's separate MapMode flag, g_GameMode is a
  // single enum, so raising binoculars over an open map already replaces the
  // map with the binocular view (the map closes), no extra handling needed.
  // The weapon case is different (HideWeapon does not touch g_GameMode) and is
  // handled by the per-frame close in Hunt.cpp's weapon block.
  if (g_GameMode == GameMode::Binocular) AddMessage("Binocular view");
}

void ToggleRunMode()
{
  RunMode = !RunMode;
  if (RunMode) AddMessage("Run mode is ON");
  else AddMessage("Run mode is OFF");
}

void ToggleWalkMode()
{
  RunMode = !RunMode;
  AddMessage(RunMode ? "Walk mode is OFF" : "Walk mode is ON");
}

static void ChangeProneStance(PlayerProne::RiseTarget target)
{
  if (!MyHealth || !UsesSprintMovement() || Multiplayer || DemoPoint.DemoTime
      || IsPaused() || IsExitCountdown() || ONWATER || IsUnderwater() || IsSwimming() || FLY)
    return;

  const float floor = GetLandQH(PlayerX, PlayerZ);
  if (YSpeed > 0.0f || PlayerY > floor + 4.0f)
    return;

  const float headroom = GetLandCeilH(PlayerX, PlayerZ) - kPlayerCeilingMargin
      - (std::max)(floor, PlayerY);
  const bool entering = !g_PlayerProne.Active();
  const bool toCrouch = target == PlayerProne::RiseTarget::Crouch;
  if (headroom < g_PlayerProne.RequiredHeadroom(target)) {
    AddMessage((entering || toCrouch) ? "Need room to crouch" : "Need room to stand");
    return;
  }
  if (g_PlayerProne.Toggle(HeadY, headroom, target)) {
    CrouchMode = 0;
    HitBox.phase = 0;
    AddMessage(entering ? "Prone" : (toCrouch ? "Getting up to crouch" : "Standing up"));
  }
}

void ToggleProne()
{
  ChangeProneStance(PlayerProne::RiseTarget::Stand);
}

void ToggleCrouchMode()
{
	if (g_PlayerProne.Active()) {
		ChangeProneStance(PlayerProne::RiseTarget::Crouch);
		return;
	}

	// Stance is independent of GameMode. Crouch used to BE a game mode, so
	// drawing a scoped weapon stood the player back up (HideWeapon overwrote
	// it with OpticScope, leaving even HitBox.phase stale) and crouching
	// silently killed an active scope with no way back except re-drawing.
	CrouchMode = !CrouchMode;
	HitBox.phase = CrouchMode;
	if (CrouchMode) AddMessage("Crouch mode is ON");
	else AddMessage("Crouch mode is OFF");
}

void ToggleMapMode()
{
  if (!CanUseMap()) return;
  if (!MyHealth) return;
  if (g_GameMode == GameMode::Binocular) return;
  if (Weapon.state) return;
  g_GameMode = (g_GameMode == GameMode::MapMode) ? GameMode::Normal : GameMode::MapMode;
}

void ProcessDemoMovement()
{
  // Bug fix: previously stomped g_GameMode = GameMode::Normal here
  // three times in a row, every frame during the death cinematic.
  // That silently reverted any user-initiated overlay state, most
  // importantly ExitCountdown, which is what the WndProc sets when
  // the player presses Escape, so the exit prompt wouldn't show
  // up until the 6-second auto-transition below kicked in. The
  // cinematic movement itself is camera/health/animation state and
  // does not read GameMode, so the per-frame outer reset was
  // redundant and harmful.
  //
  // We still want to clear Binocular / OpticScope if the player
  // somehow toggles them mid-cinematic (AddDeadBody() already does
  // a one-shot clear at kill time). Other UI overlays (Map,
  // ExitCountdown, Paused, TrophyMode) are left alone so Escape
  // works immediately after the kill.
  if (IsBinocular() || IsOpticScope()) {
      g_GameMode = GameMode::Normal;
  }

  if (DemoPoint.DemoTime>6*1000)
    if (!IsPaused())
    {
      EnterExitCountdownNoStash();
      ResetMousePos();
    }

  if (DemoPoint.DemoTime>12*1000)
  {
    DoQuit("hunt ended (death cinematic)");
    return;
  }

  VSpeed = 0.f;

  if (g_DeathCameraMode == DeathCameraMode::BodyBacked &&
      DemoPoint.CIndex >= 0 && DemoPoint.CIndex < ChCount)
  {
    DemoPoint.pos = Characters[DemoPoint.CIndex].pos;
    g_DeathCameraX = DemoPoint.pos.x;
    g_DeathCameraY = DemoPoint.pos.y;
    g_DeathCameraZ = DemoPoint.pos.z;
  }
  else
  {
    if (g_DeathCameraMode == DeathCameraMode::None)
    {
      g_DeathCameraX = PlayerX;
      g_DeathCameraY = PlayerY;
      g_DeathCameraZ = PlayerZ;
    }
    g_DeathCameraMode = DeathCameraMode::CapturedPlayer;
    killerDino = nullptr;
    DemoPoint.CIndex = -1;
    DemoPoint.pos.x = g_DeathCameraX;
    DemoPoint.pos.y = g_DeathCameraY;
    DemoPoint.pos.z = g_DeathCameraZ;
  }
  float base;
  if (killerDino) {
	  base = DinoInfo[killerDino->CType].camBase;
	  if (killedwater) {
		  base = DinoInfo[killerDino->CType].camBaseWater;
		  DemoPoint.pos.y += DinoInfo[killerDino->CType].camDemoPointWater;
	  }
	  else {
		  DemoPoint.pos.y += DinoInfo[killerDino->CType].camDemoPoint;
	  }
  } else base = 824; //for drowning/poison fog

  Vector3d nv = SubVectors(DemoPoint.pos,  CameraPos);
  Vector3d pp = DemoPoint.pos;
  pp.y = CameraPos.y;
  float l = VectorLength( SubVectors(pp,  CameraPos) );

  if (DemoPoint.DemoTime==1)
    if (l < base) DemoPoint.DemoTime = 2;
  NormVector(nv, 1.0f);

  if (DemoPoint.DemoTime == 1)
  {
    DeltaFunc(CameraX, DemoPoint.pos.x, static_cast<float>(fabs(nv.x)) * TimeDt * 3.f);
    DeltaFunc(CameraZ, DemoPoint.pos.z, static_cast<float>(fabs(nv.z)) * TimeDt * 3.f);
  }
  else
  {
    DemoPoint.DemoTime+=TimeDt;
    CameraAlpha+=TimeDt / 1224.f;
    ca = static_cast<float>(cos(CameraAlpha));
    sa = static_cast<float>(sin(CameraAlpha));
    DeltaFunc(CameraX, DemoPoint.pos.x  - sa * base, static_cast<float>(TimeDt) );
    DeltaFunc(CameraZ, DemoPoint.pos.z  + ca * base, static_cast<float>(TimeDt) );
  }

  float b = FindVectorAlpha( static_cast<float>(sqrt ( (DemoPoint.pos.x - CameraX)*(DemoPoint.pos.x - CameraX) +
                                    (DemoPoint.pos.z - CameraZ)*(DemoPoint.pos.z - CameraZ) )),
                             DemoPoint.pos.y - CameraY - 400.f);
  if (b>pi) b = b - 2*pi;
  DeltaFunc(CameraBeta, -b, TimeDt / 4000.f);

  float h = GetLandQH(CameraX, CameraZ);
  DeltaFunc(CameraY, h+128, TimeDt / 8.f);
  if (CameraY < h + 80) CameraY = h + 80;
}

static void ApplyPlayerHealthDrain(float rate, PlayerHealthRate& accumulator,
                                   int deathAnimation, int healthCap = MAX_HEALTH)
{
  if (MyHealth <= 0 || rate <= 0.0f)
    return;

  MyHealth = std::min(MyHealth, healthCap);
  const int damage = accumulator.Advance(rate, TimeDt, MyHealth);
  // AddDeadBody needs a living hunter to start the death sequence.
  if (damage == MyHealth)
    AddDeadBody(nullptr, deathAnimation, true);
  else
    MyHealth -= damage;
}

void ProcessControls()
{
  const unsigned stepIndex = FootstepIndex(RealTime);
  int _KeyFlags = KeyFlags;
  KeyFlags = 0;
  if (unattended_capture::options.enabled) ZeroMemory(KeyboardState, sizeof(KeyboardState));
  else if (!GetKeyboardState(KeyboardState)) {
    // GetKeyboardState fails only when the thread has no input queue; fall
    // back to the unattended path instead of keeping stale key state.
    ZeroMemory(KeyboardState, sizeof(KeyboardState));
  }
#ifdef _gl
  workbench::FilterGameplayKeys(KeyboardState);
#endif

  if (KeyboardState[KeyMap.fkReload] & 128)  KeyFlags += kfLookUp;
  if (KeyboardState[KeyMap.fkResupply] & 128)  KeyFlags += kfLookDn;

  if (g_GameMode != GameMode::SurvivalMode) {
    if (KeyboardState [KeyMap.fkStrafe] & 128) KeyFlags+=kfStrafe;

	if (KeyboardState [KeyMap.fkForward ] & 128) KeyFlags+=kfForward;
	if (KeyboardState [KeyMap.fkBackward] & 128) KeyFlags+=kfBackward;

  // Crouch used to be added to KeyFlags here. CrouchMode and PlayerProne own
  // the stance now.
  if (KeyboardState [KeyMap.fkSLeft]  & 128) KeyFlags+=kfSLeft;
  if (KeyboardState [KeyMap.fkSRight] & 128) KeyFlags+=kfSRight;

  if (KeyboardState [KeyMap.fkJump] & 128) KeyFlags+=kfJump;

  if (KeyboardState [KeyMap.fkCall] & 128)
    if (!(_KeyFlags & kfCall)) KeyFlags+=kfCall;

  }

  DeltaT = static_cast<float>(TimeDt) / 1000.f;

  if (g_PlayerProne.Active() &&
      (!MyHealth || DemoPoint.DemoTime || ONWATER || IsUnderwater() || IsSwimming() || FLY))
    g_PlayerProne = {};
  if (g_PlayerProne.SuppressJump((KeyFlags & kfJump) != 0))
    KeyFlags &= ~kfJump;

  if ( DemoPoint.DemoTime) ProcessDemoMovement();
  if (!DemoPoint.DemoTime) ProcessPlayerMovement();

//======= Y movement ===========//
  HeadAlpha = HeadBackR / 20000;
  HeadBeta =-HeadBackR / 10000;
  if (HeadBackR)
  {
    HeadBackR-=DeltaT*(80 + (32-static_cast<float>(fabs(HeadBackR - 32)))*4);
    if (HeadBackR<=0)
    {
      HeadBackR = 0;
      HeadBSpeed = 0;
    }
  }

  const float h = GetLandQH(PlayerX, PlayerZ);
  const float hu = GetLandCeilH(PlayerX, PlayerZ) - kPlayerCeilingMargin;
  const float hwater = GetLandUpH(PlayerX, PlayerZ);

  if (g_PlayerProne.Active()) {
    HeadY = g_PlayerProne.Advance(g_PlayerSettings, TimeDt, HeadY, hu - (std::max)(h, PlayerY));
    if (!g_PlayerProne.Active()) {
      CrouchMode = g_PlayerProne.RisesToCrouch();
      HitBox.phase = CrouchMode;
    }
  }
  else if (CrouchMode | IsUnderwater())
  {
    const float crouchHeight = PlayerProne::crouchHeight;
    if (HeadY<crouchHeight) HeadY = crouchHeight;
    HeadY-=DeltaT*(60 + (HeadY-crouchHeight)*5);
    if (HeadY<crouchHeight) HeadY = crouchHeight;
  }
  else
  {
    if (HeadY>220.f) HeadY = 220.f;
    HeadY+=DeltaT*(60 + (220 - HeadY) * 5);
    if (HeadY>220.f) HeadY = 220.f;
  }

  if (DemoPoint.DemoTime) goto SKIPYMOVE;

  if (!IsUnderwater())
  {
    if (PlayerY>h) YSpeed-=DeltaT*g_PlayerSettings.landGravity;
  }
  else if (YSpeed<0)
  {
    YSpeed+=DeltaT*4000;
    if (YSpeed>0) YSpeed=0;
  }

  if (FLY) YSpeed=0;
  PlayerY+=YSpeed*DeltaT;

  if (PlayerY+HeadY>hu)
  {
    if (YSpeed>0) YSpeed=-1;
    PlayerY = hu - HeadY;
    if (PlayerY<h)
    {
      PlayerY = h;
      HeadY = hu - PlayerY;
      const float minHeadHeight = g_PlayerProne.Active()
          ? g_PlayerSettings.proneEyeHeight : PlayerProne::crouchHeight;
      if (HeadY < minHeadHeight) HeadY = minHeadHeight;
    }
  }

  if (PlayerY<h)
  {
    if (YSpeed<-800) HeadY+=YSpeed/100;
    if (PlayerY < h-80) PlayerY = h - 80;
    PlayerY+=(h-PlayerY+32)*DeltaT*4;
    if (PlayerY>h) PlayerY = h;
    if (YSpeed<-600) {
      const float impactSpeed = -YSpeed;
      AddVoicev(fxStep[stepIndex].length,
                fxStep[stepIndex].lpData.data(), 64);
      NotifyHunterMovementNoise({PlayerX, PlayerY, PlayerZ},
        LandingNoiseRange(impactSpeed, ONWATER != 0), "hear_land");
    }
    YSpeed = 0;
  }
  g_PlayerSprint.UpdateGroundSupport(PlayerY - h, YSpeed);

SKIPYMOVE:

  SWIM = false;
  if (g_GameMode == GameMode::Swimming && !UNDERWATER && !(KeyFlags & kfJump)) {
    g_GameMode = GameMode::Normal;
  }
  if (!IsUnderwater() && (KeyFlags & kfJump) )
    if (PlayerY<hwater-148)
    {
      SWIM = true;
      g_GameMode = GameMode::Swimming;
      PlayerY = hwater-148;
      YSpeed = 0;
    }

  const auto bob = g_CameraBob.Advance(TimeDt, VSpeed, SSpeed, IsSwimming());
  if (bob.footfall && !g_PlayerProne.Active() && !IsUnderwater() && PlayerY < h + 64)
  {
    if (ONWATER)
    {
      AddWCircle(CameraX, CameraZ, 1.2);
      AddVoicev(fxStepW[stepIndex].length,
                fxStepW[stepIndex].lpData.data(), FootstepVolume(VSpeed, true));
    }
    else
      AddVoicev(fxStep[stepIndex].length,
                fxStep[stepIndex].lpData.data(), FootstepVolume(VSpeed, false));
    const float moveSpeed = std::hypot(VSpeed, SSpeed);
    NotifyHunterMovementNoise({PlayerX, PlayerY, PlayerZ},
      FootstepNoiseRange(moveSpeed, g_PlayerSettings.runSpeed, IsCrouching(), ONWATER != 0),
      ONWATER ? "hear_splash" : "hear_step");
  }

  if (PlayerBeta> 1.46f) {
    PlayerBeta= 1.46f;
    // Don't let rbv keep accumulating against the clamp, when the user
    // reverses direction the accumulated positive rbv would otherwise
    // need 3-10 frames to decay before the new negative deltas can move
    // PlayerBeta back down, causing a sluggish "push through" section
    // and a jittery release near the vertical extremes.
    if (rbv > 0) rbv = 0;
  }
  if (PlayerBeta<-1.26f) {
    PlayerBeta=-1.26f;
    if (rbv < 0) rbv = 0;
  }

//======== set camera pos ===================//

  if (Recoil.y < 0) {
	  Recoil.y += 0.005;
	  if (Recoil.y > 0) Recoil.y = 0;
  }
  if (Recoil.x != 0) DeltaFunc(Recoil.x, 0, 0.005);

  if (!DemoPoint.DemoTime)
  {

	PlayerAlpha += Recoil.x;
	PlayerBeta += Recoil.y;

    CameraAlpha = PlayerAlpha + HeadAlpha;
    CameraBeta  = PlayerBeta  + HeadBeta;

	CameraX = PlayerX - sa * HeadBackR;
    CameraY = PlayerY + HeadY + bob.height;
    CameraZ = PlayerZ + ca * HeadBackR;
  }

  if (CLIP3D)
  {
    // Scale the cull distance by the aspect ratio so terrain triangles
    // at the screen edges aren't culled on widescreen displays. At 4:3
    // aspectScale=1.0 (no change vs the legacy hardcoded values); at
    // 16:9 it's 1.333, at 21:9 it's 1.75. Floor at 1.0 so a taller
    // screen never shrinks the cull distance. C1 has the same logic
    // here and at the binocular near-model site in InsertModelList.
    float aspectScale = (static_cast<float>(WinW) / static_cast<float>(WinH)) / (4.0f / 3.0f);
    if (aspectScale < 1.0f) aspectScale = 1.0f;
    if (sb<0) BackViewR = (320.f - 1024.f * sb) * aspectScale;
    else BackViewR = (320.f + 512.f * sb) * aspectScale;
    BackViewRR = static_cast<int>(((380 + static_cast<int>((1024 * fabs(sb)))) * aspectScale));
    if (IsUnderwater()) BackViewR -= 512.f * static_cast<float>(MIN(0,sb)) * aspectScale;
  }
  else
  {
    BackViewR = 300;
    BackViewRR = 380;
  }

//==================== SWIM & UNDERWATER =========================//
  // "Standing in water" requires the feet to be at or below the water
  // surface, not merely a flooded tile underneath. The legacy test (water
  // level > terrain height) is true for every flooded tile, so walking on an
  // object above water (a bridge/causeway deck over a river) played the
  // water footstep set and spawned ripple circles on the water surface below
  // the player. Sampling the water at the feet position keeps shallow-water
  // wading and surface swimming on the water footsteps (feet below the
  // surface) and gives land footsteps on a deck above it.
  ONWATER = (hwater > GetLandH(PlayerX, PlayerZ)) && (PlayerY <= hwater);

  // Only GameMode states that represent in-world movement should be silently
  // overwritten by an underwater transition. Anything else (MapMode,
  // ExitCountdown, Paused, TrophyMode, Binocular, OpticScope, InfoMode,
  // SonarMode, MessageMode) is a UI overlay the player explicitly opened
  // (e.g. Tab -> map, Escape -> exit prompt). Stomping on it every frame
  // makes the map and exit menu unreachable while the camera is submerged,
  // and breaks other overlays similarly. We still apply the side effects
  // (camera tweak, splash sound, water circle) when transitioning, they're
  // pure visual feedback from the physical state change, independent of
  // whether the logical game mode also flips to Underwater.
  const bool canEnterUnderwaterFrom = IsInWorldMovementMode(g_GameMode);

  if (UNDERWATER)
  {
    // We entered this branch because the boolean was true on the
    // PREVIOUS frame; recompute it from the current camera height to
    // detect surface <-> submerged transitions.
    UNDERWATER = (GetLandUpH(CameraX, CameraZ)-4>= CameraY);
    if (!UNDERWATER)
    {
      HeadY+=20;
      CameraY+=20;
      AddVoicev(fxWaterOut.length, fxWaterOut.lpData.data(), 256);
      AddWCircle(CameraX, CameraZ, 2.0);
      // Surfaced from underwater. Only normalise the mode if we were
      // actually in the underwater (or swimming) mode; otherwise an
      // overlay state (MapMode, ExitCountdown, Paused, ...) would be
      // silently cleared when the camera rises out of the water.
      if (g_GameMode == GameMode::Underwater ||
          g_GameMode == GameMode::Swimming) {
        g_GameMode = GameMode::Normal;
      }
    }
    // NOTE: do NOT unconditionally write g_GameMode = GameMode::Underwater
    // when still submerged. That previously fired every single frame and
    // clobbered MapMode / ExitCountdown / PauseMode / Binocular etc. as
    // soon as the player opened them. The state machine must only enter
    // the underwater mode on the surface -> underwater transition below.
  }
  else
  {
    UNDERWATER = (GetLandUpH(CameraX, CameraZ)+28 >= CameraY);
    if (UNDERWATER)
    {
      HeadY-=20;
      CameraY-=20;
      AddVoicev(fxWaterIn.length, fxWaterIn.lpData.data(), 256);
      AddWCircle(CameraX, CameraZ, 2.0);
      // Only transition to the underwater GameMode when the player was
      // actually moving around. If the player is in an overlay mode
      // (MapMode, ExitCountdown, Paused, ...) we leave them alone, they
      // should still be able to use the map/exit menu even while their
      // camera is physically under water. The visual submersion cues draw
      // independently via the renderer / underwater fog; g_GameMode is
      // only the logical state and won't be forced into Underwater.
      if (canEnterUnderwaterFrom) {
        g_GameMode = GameMode::Underwater;
      }
    }
  }

  if (IsUnderwater())
    ApplyPlayerHealthDrain(g_PlayerSettings.underwaterHealthDrain,
                           g_PlayerHealthAccumulators.underwater, HUNT_BREATH);

  if (IsUnderwater() && !WeapInfo[CurrentWeapon].harpoon)
    if (Weapon.state) HideWeapon();

  if (!IsUnderwater()) UnderWaterT = 0;
  else if (UnderWaterT<512) UnderWaterT += TimeDt;
  else UnderWaterT = 512;

  if (IsUnderwater())
  {
	  if (MyHealth) {
		// Underwater camera has a wobble + dive-recovery effect. The base
		// FovScaleFromDegrees(OptFov) is the same as the above-water case
		// (drives vertical FOV) and the wobble terms add to it. C1 uses
		// VideoCY for the base too, so the underwater H-FOV matches
		// above-water H-FOV (i.e. the wobble affects both axes equally).
		CameraH = static_cast<float>(VideoCY) * (FovScaleFromDegrees(OptFov) + (1.f + static_cast<float>(sin(RealTime / 180.f))) / 30 - (1.f - static_cast<float>(sin(UnderWaterT / 512.f*pi / 2))) / 16.f);
		CameraW = static_cast<float>(VideoCY) * (FovScaleFromDegrees(OptFov) + (1.f + static_cast<float>(cos(RealTime / 180.f))) / 30 + (1.f - static_cast<float>(sin(UnderWaterT / 512.f*pi / 2))) / 1.5f);
		// Keep square pixels (see SetVideoMode comment).
		// The old C2 ME code dropped the *1.25f from C1 and used
		// VideoCX (a horizontal term) which made the underwater effect
		// aspect-dependent in confusing ways. Mirroring C1's structure
		// here keeps the underwater camera consistent across resolutions.

		CameraAlpha += static_cast<float>(cos(RealTime / 360.f)) / 120;
		CameraBeta += static_cast<float>(sin(RealTime / 360.f)) / 100;
		CameraY -= static_cast<float>(sin(RealTime / 360.f)) * 4;
	  }

	int w = WMap[((static_cast<int>((CameraZ)))>>8) ][ ((static_cast<int>((CameraX)))>>8) ];
    FogsList[127].YBegin = static_cast<float>(WaterList[w].wlevel);
    FogsList[127].fogRGB = WaterList[w].fogRGB;
  }
  else
  {
    // See Interface.cpp:SetVideoMode for why we use VideoCY (not
    // VideoCX) and FovScaleFromDegrees(OptFov) here. Matches the
    // SetVideoMode() formula so the per-frame camera matches the
    // startup camera, with no drift between SetVideoMode and the
    // per-frame reset.
    CameraH = static_cast<float>(VideoCY) * FovScaleFromDegrees(OptFov);
    CameraW = CameraH;
  }

  // Cache the camera's underwater depth factor (0..1) once per frame for
  // fog/FX calculations.  CalcFogLevel() is called many times per frame
  // from multiple renderers; this avoids repeating the heightmap lookup.
  if (IsUnderwater()) {
    const float waterLevel = GetLandUpH(CameraX, CameraZ);
    // Use the larger of 1024 (minimum reference depth) or the actual water
    // depth at the camera position.  This ensures shallow water stays clear
    // (depthFactor < 1.0 at the floor) while deep water reaches full effect
    // at the sea floor instead of plateauing early.
    const float terrainFloor = GetLandH(CameraX, CameraZ);
    const float maxDepth = (std::max)(1024.0f, waterLevel - terrainFloor);
    CameraWaterDepthFactor = std::clamp((waterLevel - CameraY) / maxDepth, 0.0f, 1.0f);

    // Depth-dependent fog colour.  Different wavelengths of light are
    // absorbed at different rates, but the *rates* are no longer fixed to a
    // blue ocean: they are derived from the water body's own surface colour
    // (see ModulateWaterColorByDepth in Core/WaterColor.h).  The dominant
    // channel(s) of the surface colour are transmitted (survive with depth)
    // while the weaker channels are absorbed, so blue ocean deepens to dark
    // blue and brown swamp water deepens to dark brown, a darker shade of
    // the water's OWN hue, instead of always shifting toward navy.
    //
    // The mutation is self-correcting: the per-water-body update above resets
    // fogRGB from WaterList[w].fogRGB every frame, so the attenuated colour
    // never persists.  fogRGB is packed BGR (DecodeFogColorBGR reads bits
    // 0-7 = Blue, 8-15 = Green, 16-23 = Red), which the helper understands.
    FogsList[127].fogRGB = ModulateWaterColorByDepthBGR(FogsList[127].fogRGB,
                                                         CameraWaterDepthFactor);
  } else {
    CameraWaterDepthFactor = 0.0f;
  }

  if (IsBinocularView())
  {
    CameraW*=BinocularPower;
    CameraH*=BinocularPower;
  }
  else
  {
	  // Single source of truth for the scoped-raise condition (see Hunt.h);
	  // inactive it returns 1.0f, which is a no-op multiply.
	  const float worldZoom = ActiveWorldZoom();
	  CameraW *= worldZoom;
	  CameraH *= worldZoom;
  }

  // FOVK is a frustum-cull coefficient used by the renderer (e.g.
  // RenderSoft.cpp: `if (fabs(xx*FOVK) > -zz + BackR) return;`). The
  // correct coefficient for the new projection is CameraW/VideoCX:
  // solving `|xx| * FOVK = -zz` for the screen edge gives
  // FOVK = CameraW/VideoCX. The old `CameraW / (VideoCX*1.25f)` was
  // tied to the previous CameraW = VideoCX*1.25f formula and gave
  // FOVK = 1.0 at 4:3; the new projection is calibrated by V-FOV
  // instead, so the 1.25f no longer applies.
  FOVK = CameraW / static_cast<float>(VideoCX);

  InitClips();

  if (g_GameMode == GameMode::Swimming)
  {
    if (!(Takt & 31)) AddWCircle(CameraX, CameraZ, 1.5);
    CameraBeta -=static_cast<float>(cos(RealTime/360.f)) / 80;
    PlayerX+=DeltaT*32;
    PlayerZ+=DeltaT*32;
  }

  CameraFogI = FogsMap [(static_cast<int>(CameraZ))>>9][(static_cast<int>(CameraX))>>9];
  if (IsUnderwater()) CameraFogI=127;
  if (FogsList[CameraFogI].YBegin*ctHScale> CameraY)
    CAMERAINFOG = (CameraFogI>0);
  else
    CAMERAINFOG = false;

  if (CAMERAINFOG && MyHealth > 0 && FogsList[CameraFogI].Mortal)
    ApplyPlayerHealthDrain(g_PlayerSettings.mortalFogHealthDrain,
                           g_PlayerHealthAccumulators.mortalFog, HUNT_EAT, 100000);

  int CameraAmb = AmbMap [(static_cast<int>(CameraZ))>>9][(static_cast<int>(CameraX))>>9];

  if (IsUnderwater())
  {
    SetAmbient(fxUnderwater.length,
               fxUnderwater.lpData.data(),
               240);
    Audio_SetEnvironment(8, ctViewR*256);
  }
  else
  {
    SetAmbient(Ambient[CameraAmb].sfx.length,
               Ambient[CameraAmb].sfx.lpData.data(),
               Ambient[CameraAmb].AVolume);
    Audio_SetEnvironment(Ambient[CameraAmb].rdata[0].REnvir, ctViewR*256);

    Env = Ambient[CameraAmb].rdata[0].REnvir;

    if (Ambient[CameraAmb].RSFXCount)
    {
      Ambient[CameraAmb].RndTime-=TimeDt;
      if (Ambient[CameraAmb].RndTime<=0)
      {
        Ambient[CameraAmb].RndTime = (Ambient[CameraAmb].rdata[0].RFreq / 2 + rRand(Ambient[CameraAmb].rdata[0].RFreq)) * 1000;
        int rr = (rand() % Ambient[CameraAmb].RSFXCount);
        int r = Ambient[CameraAmb].rdata[rr].RNumber;
        AddVoice3dv(RandSound[r].length, RandSound[r].lpData.data(),
                    CameraX + siRand(4096),
                    CameraY + siRand(256),
                    CameraZ + siRand(4096),
                    Ambient[CameraAmb].rdata[rr].RVolume);
      }
    }
  }

  if (NOCLIP) CameraY+=1024;
  //======= results ==========//
  if (CameraBeta> 1.46f) CameraBeta= 1.46f;
  if (CameraBeta<-1.26f) CameraBeta=-1.26f;

  PlayerPos.x = PlayerX;
  PlayerPos.y = PlayerY;
  PlayerPos.z = PlayerZ;

  CameraPos.x = CameraX;
  CameraPos.y = CameraY;
  CameraPos.z = CameraZ;
#ifdef _gl
  workbench::FinishGameplayInputFrame();
#endif

}
