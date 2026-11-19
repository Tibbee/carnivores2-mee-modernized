// ==========================================================================
// PlayerMovement.cpp
// ==========================================================================

#include "Hunt.h"
#include "Core/KeyBindings.h"
#include "Core/MovementMode.h"
#include "Core/PlayerProne.h"
#include "Core/PlayerSettings.h"
#include "Core/PlayerSprint.h"
#include "Core/UnattendedCapture.h"
#ifdef _gl
#include "Workbench/WorkbenchUI.h"
#endif

void ProcessReload() {

	TWeapon *wptr = &Weapon;

	if (wptr->state == 2 && wptr->FTime == 0)
		if (WeapInfo[CurrentWeapon].Reload) {
			if (Chambered[CurrentWeapon] < WeapInfo[CurrentWeapon].Reload &&
				ShotsLeft[CurrentWeapon]) {

				wptr->ammoIn = WeapInfo[CurrentWeapon].Reload - Chambered[CurrentWeapon];
				if (ShotsLeft[CurrentWeapon] < WeapInfo[CurrentWeapon].Reload) wptr->ammoIn = ShotsLeft[CurrentWeapon];

				if ((Chambered[CurrentWeapon] || ShotsLeft[CurrentWeapon] < WeapInfo[CurrentWeapon].Reload)
					&& WeapInfo[CurrentWeapon].rldAnimPart >= 0) {
					TAni* animation = FindWeaponAnimation(*wptr, CurrentWeapon,
						WeapInfo[CurrentWeapon].rldAnimPart);

					//state 5
					if (animation && animation->AniTime)
					{
						wptr->state = 5;
						wptr->FTime = 1;
						if (IsUnderwater()) {
							const int sound = FindWeaponSound(*wptr, CurrentWeapon,
								WeapInfo[CurrentWeapon].rldAqSndPart);
							if (sound >= 0)
								AddVoicev(wptr->chinfo[CurrentWeapon].SoundFX[sound].length,
									wptr->chinfo[CurrentWeapon].SoundFX[sound].lpData.data(), 256);
						}
						else {
							int fx = FindWeaponAnimationSound(*wptr, CurrentWeapon,
								WeapInfo[CurrentWeapon].rldAnimPart);
							if (fx >= 0) AddVoicev(wptr->chinfo[CurrentWeapon].SoundFX[fx].length,
								wptr->chinfo[CurrentWeapon].SoundFX[fx].lpData.data(), 256);
						}
					}

				}
				else {
					TAni* animation = FindWeaponAnimation(*wptr, CurrentWeapon,
						WeapInfo[CurrentWeapon].rldAnim);

					//state 4
					if (animation && animation->AniTime)
					{
						wptr->state = 4;
						wptr->FTime = 1;
						if (IsUnderwater()) {
							const int sound = FindWeaponSound(*wptr, CurrentWeapon,
								WeapInfo[CurrentWeapon].rldAqSnd);
							if (sound >= 0)
								AddVoicev(wptr->chinfo[CurrentWeapon].SoundFX[sound].length,
									wptr->chinfo[CurrentWeapon].SoundFX[sound].lpData.data(), 256);
						}
						else {
							int fx = FindWeaponAnimationSound(*wptr, CurrentWeapon,
								WeapInfo[CurrentWeapon].rldAnim);
							if (fx >= 0) AddVoicev(wptr->chinfo[CurrentWeapon].SoundFX[fx].length,
								wptr->chinfo[CurrentWeapon].SoundFX[fx].lpData.data(), 256);
						}
					}

				}

			}

		}
		else if (AmmoMag[CurrentWeapon]) {

			if (Chambered[CurrentWeapon] && WeapInfo[CurrentWeapon].rldAnimPart >= 0) {
				TAni* animation = FindWeaponAnimation(*wptr, CurrentWeapon,
					WeapInfo[CurrentWeapon].rldAnimPart);

				if (animation && animation->AniTime)
				{

					wptr->state = 5;
					wptr->FTime = 1;
					if (IsUnderwater()) {
						const int sound = FindWeaponSound(*wptr, CurrentWeapon,
							WeapInfo[CurrentWeapon].rldAqSndPart);
						if (sound >= 0)
							AddVoicev(wptr->chinfo[CurrentWeapon].SoundFX[sound].length,
								wptr->chinfo[CurrentWeapon].SoundFX[sound].lpData.data(), 256);
					}
					else {
						int fx = FindWeaponAnimationSound(*wptr, CurrentWeapon,
							WeapInfo[CurrentWeapon].rldAnimPart);
						if (fx >= 0) AddVoicev(wptr->chinfo[CurrentWeapon].SoundFX[fx].length,
							wptr->chinfo[CurrentWeapon].SoundFX[fx].lpData.data(), 256);
					}
				}
			}
			else {
				TAni* animation = FindWeaponAnimation(*wptr, CurrentWeapon,
					WeapInfo[CurrentWeapon].rldAnim);

				if (animation && animation->AniTime)
				{

					wptr->state = 4;
					wptr->FTime = 1;
					if (IsUnderwater()) {
						const int sound = FindWeaponSound(*wptr, CurrentWeapon,
							WeapInfo[CurrentWeapon].rldAqSnd);
						if (sound >= 0)
							AddVoicev(wptr->chinfo[CurrentWeapon].SoundFX[sound].length,
								wptr->chinfo[CurrentWeapon].SoundFX[sound].lpData.data(), 256);
					}
					else {
						int fx = FindWeaponAnimationSound(*wptr, CurrentWeapon,
							WeapInfo[CurrentWeapon].rldAnim);
						if (fx >= 0) AddVoicev(wptr->chinfo[CurrentWeapon].SoundFX[fx].length,
							wptr->chinfo[CurrentWeapon].SoundFX[fx].lpData.data(), 256);
					}

				}

			}

		}

}

void ProcessFireMode() {
	TWeapon *wptr = &Weapon;

	if (!WeapInfo[CurrentWeapon].semiauto) return;
	if (!WeapInfo[CurrentWeapon].fullauto) return;
	if (WeapInfo[CurrentWeapon].modAnim <= 0) return;

	if (wptr->state == 2 && wptr->FTime == 0) {
		wptr->state = 7;
		wptr->FTime = 1;
		if (IsUnderwater()) {
			const int sound = FindWeaponSound(*wptr, CurrentWeapon,
				WeapInfo[CurrentWeapon].modAqSnd);
			if (sound >= 0)
				AddVoicev(wptr->chinfo[CurrentWeapon].SoundFX[sound].length,
					wptr->chinfo[CurrentWeapon].SoundFX[sound].lpData.data(), 256);
		}
		else {
			int fx = FindWeaponAnimationSound(*wptr, CurrentWeapon,
				WeapInfo[CurrentWeapon].modAnim);
			if (fx >= 0) AddVoicev(wptr->chinfo[CurrentWeapon].SoundFX[fx].length,
				wptr->chinfo[CurrentWeapon].SoundFX[fx].lpData.data(), 256);
		}
	}

}

void ProcessPump() {
	TWeapon *wptr = &Weapon;

	if (WeapInfo[CurrentWeapon].pmpAnim <= 0) return;

	if (wptr->state == 2 && wptr->FTime == 0)
		if (!WeapInfo[CurrentWeapon].Reload) {
			Chambered[CurrentWeapon] = 0;
			//if (!ShotsLeft[CurrentWeapon]) return;
			wptr->state = 6;
			wptr->FTime = 1;
			if (IsUnderwater()) {
				const int sound = FindWeaponSound(*wptr, CurrentWeapon,
					WeapInfo[CurrentWeapon].pmpAqSnd);
				if (sound >= 0)
					AddVoicev(wptr->chinfo[CurrentWeapon].SoundFX[sound].length,
						wptr->chinfo[CurrentWeapon].SoundFX[sound].lpData.data(), 256);
			}
			else {
				int fx = FindWeaponAnimationSound(*wptr, CurrentWeapon,
					WeapInfo[CurrentWeapon].pmpAnim);
				if (fx >= 0) AddVoicev(wptr->chinfo[CurrentWeapon].SoundFX[fx].length,
					wptr->chinfo[CurrentWeapon].SoundFX[fx].lpData.data(), 256);
			}
		}
}

void ProcessShoot()
{
  //if (HeadBackR) return;
  // No firing in the trophy room: entering it never lowers a raised
  // weapon (HideWeapon early-returns in TrophyMode), so without this the
  // previously-raised gun stays live while walking the exhibits.
  // Observers are exploration-only (observe.nfo: no weapons), and the
  // survival raise path can leave state == 2, so gate that too.
  // InTrophyRoomMap() backs the mode check: the mode has many writers,
  // the map name is set once from the command line.
  if (ObservMode || g_GameMode == GameMode::TrophyMode || InTrophyRoomMap()) return;
	
  TWeapon *wptr = &Weapon;
  if (IsUnderwater() && !WeapInfo[CurrentWeapon].harpoon)
  {
    HideWeapon();
    return;
  }

  if (wptr->state == 2 && wptr->FTime==0)
  {
	  int clickNo = rRand(2);
	  if (!Chambered[CurrentWeapon]) {
		  if (!alreadyFired && !IsUnderwater()) AddVoicev(fxClick[clickNo].length, fxClick[clickNo].lpData.data(), 256);
		  return;
	  }

	  if (alreadyFired && FiringMode[CurrentWeapon] == 0) return;

    wptr->FTime = 1;
    HeadBackR=64;
	Recoil.y = -static_cast<float>(WeapInfo[CurrentWeapon].recoil) / 100.f;
	float rx = rRand(8);
	rx -= 4;
	rx /= 8;
	rx *= static_cast<float>(WeapInfo[CurrentWeapon].recoil) / 100.f;
	Recoil.x += rx;

	if (IsUnderwater()) {
		const int sound = FindWeaponSound(*wptr, CurrentWeapon,
			WeapInfo[CurrentWeapon].shtAqSnd);
		if (sound >= 0)
			AddVoicev(wptr->chinfo[CurrentWeapon].SoundFX[sound].length,
				wptr->chinfo[CurrentWeapon].SoundFX[sound].lpData.data(), 256);
	}
	else {
		int fx = FindWeaponAnimationSound(*wptr, CurrentWeapon,
			WeapInfo[CurrentWeapon].shtAnim);
		if (fx >= 0) AddVoicev(wptr->chinfo[CurrentWeapon].SoundFX[fx].length,
			wptr->chinfo[CurrentWeapon].SoundFX[fx].lpData.data(), 256);
	}
	
	TrophyRoom.Last.smade++;

	if (WeapInfo[CurrentWeapon].MuzzFlash|| WeapInfo[CurrentWeapon].ChamFlash)wptr->FlashP = 1;

	if (WeapInfo[CurrentWeapon].MuzzFlash) {
		Muzz = true;
		MuzzGamma = rRand(100);
		MuzzGamma /= 50;
		MuzzGamma *= pi;
	}

    for (int s=0; s<=WeapInfo[CurrentWeapon].TraceC; s++)
    {
      float rA = 0;
      float rB = 0;

	  if (IsUnderwater()) {
		  rA = siRand(128) * 0.00010 * (2.f - WeapInfo[CurrentWeapon].PrecAq);
		  rB = siRand(128) * 0.00010 * (2.f - WeapInfo[CurrentWeapon].PrecAq);
	  }else{
		  rA = siRand(128) * 0.00010 * (2.f - WeapInfo[CurrentWeapon].Prec);
		  rB = siRand(128) * 0.00010 * (2.f - WeapInfo[CurrentWeapon].Prec);
	  }

      float ca = static_cast<float>(cos(PlayerAlpha + wpnDAlpha + rA));
      float sa = static_cast<float>(sin(PlayerAlpha + wpnDAlpha + rA));
      float cb = static_cast<float>(cos(PlayerBeta + wpnDBeta + rB));
      float sb = static_cast<float>(sin(PlayerBeta + wpnDBeta + rB));

      nv.x=sa;
      nv.y=0;
      nv.z=-ca;

      nv.x*=cb;
      nv.y=-sb;
      nv.z*=cb;

	  float v = WeapInfo[CurrentWeapon].Veloc;
	  if (IsUnderwater()) v = WeapInfo[CurrentWeapon].VelocAq;
	  float l = WeapInfo[CurrentWeapon].Veloc;
	  if (WeapInfo[CurrentWeapon].aqLow) l = WeapInfo[CurrentWeapon].VelocAq;

      AddBullet(PlayerX, PlayerY+HeadY, PlayerZ,
               nv.x * 64* v,
               nv.y * 64* v,
	           nv.z * 64* v,
		  nv.x * 64 * l,
		  nv.y * 64 * l,
		  nv.z * 64 * l,
			   CurrentWeapon,
			   false);
    }

	//Multiplayer)
	sendGunShot = CurrentWeapon;

    Vector3d v;
    v.x = PlayerX;
    v.y = PlayerY;
    v.z = PlayerZ;
    if (!IsUnderwater())
      MakeNoise(v, GunshotNoiseRangeWorld(ctViewR, WeapInfo[CurrentWeapon].Loud));
    Chambered[CurrentWeapon]-=1;
  }
}

void ProcessSlide()
{
  if (NOCLIP || IsUnderwater()) return;
  float ch = GetLandQHNoObj(PlayerX, PlayerZ);
  float mh = ch;
  float chh;
  int   sd = 0;

  chh=GetLandQHNoObj(PlayerX - 16, PlayerZ);
  if (chh<mh)
  {
    mh = chh;
    sd = 1;
  }
  chh=GetLandQHNoObj(PlayerX + 16, PlayerZ);
  if (chh<mh)
  {
    mh = chh;
    sd = 2;
  }
  chh=GetLandQHNoObj(PlayerX, PlayerZ - 16);
  if (chh<mh)
  {
    mh = chh;
    sd = 3;
  }
  chh=GetLandQHNoObj(PlayerX, PlayerZ + 16);
  if (chh<mh)
  {
    mh = chh;
    sd = 4;
  }

  chh=GetLandQHNoObj(PlayerX - 12, PlayerZ - 12);
  if (chh<mh)
  {
    mh = chh;
    sd = 5;
  }
  chh=GetLandQHNoObj(PlayerX + 12, PlayerZ - 12);
  if (chh<mh)
  {
    mh = chh;
    sd = 6;
  }
  chh=GetLandQHNoObj(PlayerX - 12, PlayerZ + 12);
  if (chh<mh)
  {
    mh = chh;
    sd = 7;
  }
  chh=GetLandQHNoObj(PlayerX + 12, PlayerZ + 12);
  if (chh<mh)
  {
    mh = chh;
    sd = 8;
  }

  if (!NOCLIP)
    if (mh<ch-16)
    {
      float delta = (ch-mh) / 4;
      if (sd == 1)
      {
        PlayerX -= delta;
      }
      if (sd == 2)
      {
        PlayerX += delta;
      }
      if (sd == 3)
      {
        PlayerZ -= delta;
      }
      if (sd == 4)
      {
        PlayerZ += delta;
      }

      delta*=0.7f;
      if (sd == 5)
      {
        PlayerX -= delta;
        PlayerZ -= delta;
      }
      if (sd == 6)
      {
        PlayerX += delta;
        PlayerZ -= delta;
      }
      if (sd == 7)
      {
        PlayerX -= delta;
        PlayerZ += delta;
      }
      if (sd == 8)
      {
        PlayerX += delta;
        PlayerZ += delta;
      }
    }
}

bool UsesSprintMovement()
{
  return g_MovementMode == MovementMode::Modern &&
      !InSurvivalSession() && !InTrophyRoom() && !ObservMode;
}

void ProcessPlayerMovement()
{

  if (!unattended_capture::options.enabled
#ifdef _gl
      && !workbench::UIBlocksLook()
#endif
  ) {
    POINT ms;
    GetCursorPos(&ms);
    ScreenToClient(hwndMain, &ms);
    if (REVERSEMS) ms.y = -ms.y+VideoCY*2;
    // The per-frame mouse delta naturally scales with frame time because
    // the cursor is reset to the centre every frame, so ms-VideoCX/Y ~= V*T.
    // `rav += D * K` is already framerate-independent in per-second
    // sensitivity. Do NOT normalize by TimeDt: that would make sensitivity
    // scale linearly with framerate (4x at 240 FPS versus 60 FPS).
    rav += static_cast<float>((ms.x-VideoCX)) * (OptMsSens+64) / 600.f / 192.f;
    rbv += static_cast<float>((ms.y-VideoCY)) * (OptMsSens+64) / 600.f / 192.f;
    PlayerAlpha += rav;
    PlayerBeta += rbv;

    // Per-second exponential decay (10 ms time constant) so smoothing is
    // framerate-independent, unlike the old `/(2 + TimeDt/20)` decay.
    const float decay = expf(-static_cast<float>(TimeDt) / 10.0f);
    rav *= decay;
    rbv *= decay;
    ResetMousePos();
  }

  const bool swimming = g_GameMode == GameMode::Swimming;
  const bool forward = (KeyFlags & kfForward) != 0;
  const bool backward = (KeyFlags & kfBackward) != 0;
  const bool stepRight = (KeyFlags & kfSRight) != 0;
  const bool stepLeft = (KeyFlags & kfSLeft) != 0;
  const bool prone = g_PlayerProne.Active();
  const bool proneTransition = prone && !g_PlayerProne.CanCrawl();
  const bool modernMovement = UsesSprintMovement();
  const bool canRun = !prone && !swimming && RunMode && HeadY == 220.0f
                      && (!modernMovement || !IsCrouching())
                      && (Weapon.state == 0 || WeapInfo[CurrentWeapon].canRun);
  const auto& player = g_PlayerSettings;
  const float sprintSpeedLimit = player.SprintSpeedLimit();
  bool sprinting = false;
  if (MyHealth && modernMovement) {
    const bool sprintHeld = IsKeyHeld(KeyboardState, KeyMap.fkRun);
    const bool canSprint = !prone && IsNormal() && forward && !backward
        && !IsCrouching() && g_PlayerSprint.CanSprintAtHeight(HeadY, PlayerProne::standingHeight)
        && Weapon.state == 0
        && !ONWATER && !IsUnderwater() && !FLY
        && sprintSpeedLimit > (std::max)(player.runSpeed, player.walkSpeed);
    const bool wasExhausted = g_PlayerSprint.Exhausted();
    const bool running = canRun && (forward != backward || stepRight != stepLeft);
    sprinting = g_PlayerSprint.Advance(player, TimeDt, sprintHeld, canSprint, running);
    if (!wasExhausted && g_PlayerSprint.Exhausted())
      AddVoicev(fxBreathOut.length, fxBreathOut.lpData.data(), 256);
  }
  const bool regularRun = canRun && !g_PlayerSprint.Exhausted();
  float speedLimit = player.SpeedLimit(swimming, regularRun, IsCrouching());
  if (prone)
    speedLimit = proneTransition ? 0.0f : player.proneSpeed;
  else if (!swimming && g_PlayerSprint.Exhausted())
    speedLimit = (std::min)(speedLimit, player.walkSpeed);
  const float forwardLimit = sprinting ? sprintSpeedLimit : speedLimit;
  const float backwardMultiplier = (swimming || prone) ? 1.0f : player.backwardSpeedMultiplier;
  VSpeed = player.UpdateAxisSpeed(VSpeed, forward, backward, DeltaT,
                                 forwardLimit, backwardMultiplier, sprinting);
  SSpeed = player.UpdateAxisSpeed(SSpeed, stepRight, stepLeft, DeltaT, speedLimit);
  if (prone) {
    const float scale = player.ProneMovementScale(VSpeed, SSpeed);
    VSpeed *= scale;
    SSpeed *= scale;
  }

  if (KeyboardState[KeyMap.fkFire] & 128) {
	  ProcessShoot();
	  alreadyFired = true;
  } else alreadyFired = false;

  //STRAFE - PUMP
  if (KeyboardState[KeyMap.fkStrafe] & 128) ProcessPump(); 

  //FIRING MODE
  if (KeyboardState[KeyMap.fkFiringMode] & 128) ProcessFireMode();

  if (KeyboardState[KeyMap.fkReload] & 128) ProcessReload();

  //menu option/already used check needed - TODO
  if (KeyboardState[KeyMap.fkResupply] & 128) AddShipSupply(PlayerX,PlayerZ);

  if (Weapon.state) {
	  if (KeyboardState[KeyMap.fkHoldBreath] & 128 && !IsUnderwater()) {
		  if (Weapon.breathPressed == 0) {
			  AddVoicev(fxBreathIn.length, fxBreathIn.lpData.data(), 256);
			  Weapon.breathPressed = 1;
		  }
		  if (!Weapon.HoldBreath) {
			  Weapon.HoldBreath = true;
		  }
	  }
	  else {
		  if (Weapon.HoldBreath) {
			  Weapon.HoldBreath = false;
			  if (Weapon.breathPressed == 1 && !IsUnderwater()) AddVoicev(fxBreathOut.length, fxBreathOut.lpData.data(), 256);
		  }
		  Weapon.breathPressed = 0;
	  }
  }

  if (Multiplayer && Host) {
	  for (int c = 0; c < 6; c++) {
		  if (mDamage[0][c]) {
			  Characters[c].Health -= mDamage[0][c];
			  mDamage[0][c] = 0;
			  if (Characters[c].Health < 0) Characters[c].Health = 0;
			  registerDamage(c, true, MPlayers[0].pos);
		  }
	  }
  }

  if (KeyboardState[VK_RETURN] & 128) if (TrophyDisplay && !ScoreDispTime && !Characters[TrophyDisplayC].claimed && !Tranq) AddShipTask(TrophyDisplayC);

  if (KeyboardState [KeyMap.fkShow] & 128) HideWeapon();

  if (g_GameMode == GameMode::Binocular)
  {
    BinocularPower = player.UpdateBinocularZoom(BinocularPower,
        (KeyboardState[VK_ADD] & 128) != 0, (KeyboardState[VK_SUBTRACT] & 128) != 0, TimeDt);
  }

  if (g_GameMode == GameMode::OpticScope)
  {
    // Breath-driven aim zoom. Scoped weapons rest at their optic value
    // (the scope mask is authored to fill the screen at that
    // magnification, so going below it would reveal the mask border) and
    // holding breath eases toward a 1.5x focus ceiling (stock sniper:
    // 3.0x -> 4.5x). Breath-aim weapons (stock rifle) rest unzoomed and
    // only reach their optic while held (1.0x -> 1.6x); releasing eases
    // back. The hold is self-limiting: Hunt.cpp caps Weapon.BTime at ~4s
    // and then forces an exhale, so zoom can never be parked. No free
    // Numpad zoom on purpose -- one mechanic (focus), one sensible cap.
    const float opticFloor = (WeapInfo[CurrentWeapon].Optic > 1.0f) ? WeapInfo[CurrentWeapon].Optic : 1.0f;
    const bool breathAim = WeapInfo[CurrentWeapon].breathaim;
    const float restLevel = breathAim ? 1.0f : opticFloor;
    const float focusCeil = breathAim ? opticFloor : opticFloor * 1.5f;
    const float target = (Weapon.HoldBreath ? focusCeil : restLevel);
    // Slow exponential approach (~900ms time constant): a deliberate focus
    // pull, not a snap. Frame-rate independent via TimeDt.
    const float k = 1.f - expf(-static_cast<float>(TimeDt) / 900.f);
    ScopePower += (target - ScopePower) * k;
    // Hard clamp: also repairs any stale wide zoom (e.g. 10x from older
    // Numpad-zoom builds) the first scoped frame after loading.
    if (ScopePower < restLevel) ScopePower = restLevel;
    if (ScopePower > focusCeil) ScopePower = focusCeil;
  }

  if (KeyFlags & kfCall) MakeCall();

  if (DEBUG && !prone)
    if (KeyboardState [VK_CONTROL] & 128)
      if (KeyFlags & kfBackward) VSpeed =-8;
      else VSpeed = 8;

  if (KeyFlags & kfJump)
    if (YSpeed == 0 && g_GameMode != GameMode::Swimming && player.jumpStrength > 0.0f)
    {
      const float jumpSpeed = sprinting ? (std::min)(VSpeed, player.runSpeed) : VSpeed;
      YSpeed = player.JumpVelocity(jumpSpeed);
      g_PlayerSprint.LeaveGround();
      AddVoicev(fxJump.length, fxJump.lpData.data(), 256);
    }

//=========  rotation =========//
  if (KeyFlags & kfRight)  PlayerAlpha+=DeltaT*1.5f;
  if (KeyFlags & kfLeft )  PlayerAlpha-=DeltaT*1.5f;

//========= movement ==========//

  ca = static_cast<float>(cos(PlayerAlpha));
  sa = static_cast<float>(sin(PlayerAlpha));
  cb = static_cast<float>(cos(PlayerBeta));
  sb = static_cast<float>(sin(PlayerBeta));

  nv.x=sa;
  nv.y=0;
  nv.z=-ca;

  PlayerNv = nv;
  if (IsUnderwater() || FLY)
  {
    nv.x*=cb;
    nv.y=-sb;
    nv.z*=cb;
    PlayerNv = nv;
  }
  else
  {
    PlayerNv.x*=cb;
    PlayerNv.y=-sb;
    PlayerNv.z*=cb;
  }

  Vector3d sv = nv;
  nv.x*=static_cast<float>(TimeDt)*VSpeed;
  nv.y*=static_cast<float>(TimeDt)*VSpeed;
  nv.z*=static_cast<float>(TimeDt)*VSpeed;

  sv.x*=static_cast<float>(TimeDt)*SSpeed;
  sv.y=0;
  sv.z*=static_cast<float>(TimeDt)*SSpeed;

  // The trophy room is not a hunt. Exclude it by session identity: the room
  // plays in Normal mode, so a TrophyMode check never fires and room walking
  // used to leak into the all-time path/time totals at exit.
  if (!InTrophyRoom())
  {
    TrophyRoom.Last.path+=(TimeDt*VSpeed) / 128.f;
    TrophyRoom.Last.time+=TimeDt/1000.f;
  }

  // Lowering and standing up lock translation while aim and weapon controls
  // above continue to run.
  if (proneTransition) return;

  int mvi = 1 + TimeDt / 16;

  for (int mvc = 0; mvc<mvi; mvc++)
  {
    PlayerX+=nv.x / mvi;
    PlayerY+=nv.y / mvi;
    PlayerZ+=nv.z / mvi;

    PlayerX-=sv.z / mvi;
    PlayerZ+=sv.x / mvi;

    if (!NOCLIP) CheckCollision(PlayerX, PlayerZ);

    if (PlayerY <= GetLandQHNoObj(PlayerX, PlayerZ)+16)
    {
      ProcessSlide();
      ProcessSlide();
    }
  }

  if (PlayerY <= GetLandQHNoObj(PlayerX, PlayerZ)+16)
  {
    ProcessSlide();
    ProcessSlide();
  }
//===========================================================
}
