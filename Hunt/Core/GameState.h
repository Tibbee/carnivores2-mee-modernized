// GameState.h: All global state declarations (replaces _EXTORNOT pattern)
// GLOBAL=extern normally, empty when GLOBAL_DEFINE is defined (StateDefs.cpp)
#pragma once

#ifdef GLOBAL_DEFINE
#define GLOBAL
#else
#define GLOBAL extern
#endif

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <cstdint>
#include "Memory.h"
#include "Core/Constants.h"
#include "Core/MathTypes.h"
#include "Core/SkyModeMapping.h"
#include "Core/AudioTypes.h"
#include "Core/Flashlight.h"
#include "Core/RenderTypes.h"
#include "Core/WaterWaveFade.h"
#include "Core/ModelTypes.h"
#include <array>
#include "ddraw.h"
#include "Core/GameTypes.h"
#include "Core/GameMode.h"
#include "Core/CharacterRoster.h"

class MemoryArena;
GLOBAL MemoryArena *LevelArena;

GLOBAL   char logt[128];

GLOBAL   float BackViewR;

GLOBAL   int   BackViewRR;

GLOBAL   int   UnderWaterT;

GLOBAL   int   TotalTreeTable, TotalAreaInfo, TotalSpawnGroup, TotalC, TotalW, TotalMA, TotalTrophy;// , TotalRegion, TotalAvoid;

GLOBAL   WSADATA wsaData;

GLOBAL   int iResult;

GLOBAL   struct addrinfo *result;

GLOBAL   struct addrinfo hints;

GLOBAL   HWND    hwndMain;

GLOBAL   HINSTANCE  hInst;

GLOBAL   HANDLE  Heap;

GLOBAL   HDC     hdcMain, hdcCMain;

GLOBAL   BOOL    blActive;

GLOBAL   BYTE    KeyboardState[256];

GLOBAL   int     KeyFlags, _shotcounter;

GLOBAL   TMessageList MessageList;

GLOBAL   char    ProjectName[128];

GLOBAL   int     _GameState, _MultiplayerState;//multiplayer

GLOBAL   TSFX    fxBlip;

GLOBAL   TSFX    fxClick[3];

GLOBAL   TSFX    fxBreathIn;

GLOBAL   TSFX    fxBreathOut;

GLOBAL   TSFX    fxCollect[3];

GLOBAL   TSFX    fxImpactAquatic[3];

GLOBAL   TSFX    fxImpactGround[3];

GLOBAL   TSFX    fxImpactModel[3];

GLOBAL   TSFX    fxImpactWater[3];

GLOBAL   TSFX    fxImpactChar[3];

GLOBAL   TSFX    fxCall[10][3], fxScream[4];

GLOBAL   TSFX	fxGunShot[11];

GLOBAL   TSFX    fxUnderwater, fxWaterIn, fxWaterOut, fxJump, fxStep[3], fxStepW[3];

GLOBAL   unsigned char HMap[ctMapSize][ctMapSize];

GLOBAL   unsigned char WMap[ctMapSize][ctMapSize];

GLOBAL   unsigned char HMapO[ctMapSize][ctMapSize];

GLOBAL   WORD FMap[ctMapSize][ctMapSize];

GLOBAL   unsigned char LMap[ctMapSize][ctMapSize];

GLOBAL   WORD TMap1[ctMapSize][ctMapSize];

GLOBAL   WORD TMap2[ctMapSize][ctMapSize];

GLOBAL   unsigned char OMap[ctMapSize][ctMapSize];

GLOBAL   unsigned char FogsMap[512][512];

GLOBAL   unsigned char AmbMap[512][512];

GLOBAL   TFogEntity    FogsList[256];

GLOBAL   TWaterEntity  WaterList[256];

GLOBAL   TWind       Wind;

GLOBAL   TShip       Ship;

GLOBAL   TShip       SShip;

GLOBAL   TShipTask   ShipTask;

GLOBAL   TBag        AmmoBag;

GLOBAL   int SkyR, SkyG, SkyB, WaterR, WaterG, WaterB, WaterA,
            SkyTR,SkyTG,SkyTB, CurFogColor;

GLOBAL   int RandomMap[32][32];

GLOBAL   unique_heap_ptr<Vector2df[]> PhongMapping;

GLOBAL   TPicture TFX_SPECULAR, TFX_ENVMAP;

GLOBAL   WORD SkyPic[256*256];

GLOBAL   WORD SkyFade[9][128*128];

GLOBAL   BYTE SkyMap[128*128];
GLOBAL   unsigned char CloudDeltaLUT[128][128];

// Phase 5B.2: Textures is now std::array<unique_obj_ptr<TEXTURE>, 1024>.
// std::array is used (not a raw C array) so the size is fixed at
// compile time (matching the original 1024-element behavior) and the
// type system enforces it. All elements default-construct to null
// unique_ptrs, matching the old BSS zero-initialization. Access
// pattern is unchanged: Textures[t] returns a unique_obj_ptr<TEXTURE>&
// that supports operator bool, operator->, and .reset() the same way
// a raw TEXTURE* did.
GLOBAL   std::array<unique_obj_ptr<TEXTURE>, 1024> Textures;

GLOBAL   TAmbient Ambient[256];

GLOBAL   TSFX     RandSound[256];

GLOBAL TSnowType SnowInfo[32];

GLOBAL int SnowCh;

GLOBAL int TargetDino, TargetArea, TargetWeapon, WeaponPres, TargetCall,
          ObservMode, CamSpin, CamFixed, CamTravel, Tranq, ObjectsOnLook, RenderHitBox,
          CurrentWeapon, ShotsLeft[10], AmmoMag[10],
	MagShotsLeft[10], Chambered[10], FiringMode[10]; //TrophyTime,
// FiringMode: 0 = semiauto, 1 = fullauto.

GLOBAL bool alreadyFired;

GLOBAL Vector3d answpos;

GLOBAL int answtime, answcall;

GLOBAL BOOL NightVisionMode, NightVisionOn;

GLOBAL BOOL ScentMode, CamoMode,
          RadarMode, LockLanding,
          TrophyMode, DoubleAmmo,
          DogMode, Multiplayer,
          Host, CiskMode, SonarMode,
          PlayersCount,
          ScannerMode, SurvivalMode;

// Score multipliers for accessories. Defaults are set in InitEngine()
// (Hunt/Game/EngineInit.cpp) and match the legacy hardcoded values from
// SubmitDinoScore() so a hunt launched without a Menu-supplied 'smod='
// argument behaves identically to the original game. The Menu passes
// 'smod=camo,radar,scent,double,tranq,observer' in the same order to
// override these from _RES.TXT (see Menu/ScriptParse.cpp ReadAccessories()).
GLOBAL float ScoreMod_Camo;

GLOBAL float ScoreMod_Radar;

GLOBAL float ScoreMod_Scent;

GLOBAL float ScoreMod_Double;

GLOBAL float ScoreMod_Tranq;

GLOBAL float ScoreMod_Observer;

GLOBAL float sonarPos;

GLOBAL TTrophyRoom TrophyRoom;

GLOBAL TTrophyRoom2 TrophyRoom2;

GLOBAL TPicture MapPic;

GLOBAL HFONT fnt_BIG, fnt_Small, fnt_Midd;

GLOBAL TLandingList LandingList;

GLOBAL TBullet bullet[256];

GLOBAL int bulletCh;

GLOBAL Vector3d TraceB;

GLOBAL TObject  MObjects[256];

GLOBAL TModel* mptr;

GLOBAL TWeapon Weapon;

GLOBAL int   OCount, iModelFade, iModelBaseFade, Current;

GLOBAL unique_heap_ptr<Vector3d[]> rVertex;

GLOBAL TObj      gObj[1024];

GLOBAL Vector2di *gScrp;

GLOBAL int MaxObjectVCount; // Maximum VCount of any (loaded) object

GLOBAL TPicture  PausePic, ExitPic, TrophyExit, TrophyPic, TrophyNoCollectPic, ScorePic;

GLOBAL unique_obj_ptr<TModel> SunModel;

GLOBAL TCharacterInfo WCircleModel;

GLOBAL unique_obj_ptr<TModel> CompasModel;

GLOBAL unique_obj_ptr<TModel> Binocular;

// Definition/model/override storage is owned by CharacterRoster, not fixed arrays.
GLOBAL TMenuDinoInfo MenuDinoInfo[16];

GLOBAL int sendGunShot;

GLOBAL int mGunShot[4];

GLOBAL int sendHunterCall;

GLOBAL int sendHunterCallType;

GLOBAL int mHunterCall[4];

GLOBAL int mHunterCallType[4];

GLOBAL int sendDamage[LIVE_CHARACTER_MAX];

GLOBAL int mDamage[4][LIVE_CHARACTER_MAX];

GLOBAL bool TreeTable[255];

GLOBAL TAIInfo AIInfo[AI_FAMILY_CAPACITY];

GLOBAL TWeapInfo WeapInfo[10];

GLOBAL bool Muzz;

GLOBAL int MuzzFTime;

GLOBAL float MuzzGamma;

GLOBAL TCharacterInfo MuzzModel;

GLOBAL TCharacterInfo ShipModel;

GLOBAL TCharacterInfo SShipModel;

GLOBAL TCharacterInfo BagModel;

GLOBAL TSpawnGroup spawnGroup[256];

GLOBAL int trophyGroupCount;

GLOBAL TPackType packType[1024];

GLOBAL int packTypeCount;

GLOBAL TTrophyType trophyType[TROPHY2_COUNT];

GLOBAL int trophyTypeCount;

GLOBAL int ChCount, WCCount, ElCount,
          ShotDino, TrophyBody, HunterCount; //HunterCount is for multiplayer, up to 3 others

GLOBAL bool TrophyDisplay;

GLOBAL int TrophyDisplayC;

GLOBAL int ScoreDispTime;

GLOBAL int ScoreDisp;

GLOBAL TTrophyItem TrophyDisplayBody;

GLOBAL TCharacterInfo WindModel;

GLOBAL TCharacterInfo MPlayerInfo[3]; //multiplayer

GLOBAL TCharacterInfo HitBoxModel;

GLOBAL TPack          Packs[256];

// Pack hunt anchor: the live position of the packmate that is currently
// tracking the hunter, published every frame and consumed by
// SetPackLeaderTarget. Kept beside Packs instead of inside TPack because the
// pack record is size-locked (8 bytes). A fresh anchor replaces the leader
// position as the follow target; PackHuntTime == 0 means no member has
// reported since the pack was created.
GLOBAL float          PackHuntX[256];
GLOBAL float          PackHuntZ[256];
GLOBAL int            PackHuntTime[256];

GLOBAL int PackCount;

GLOBAL TCharacter     Characters[256];

GLOBAL TCharacter     MPlayers[3]; //multiplayer

GLOBAL THitBox     HitBox;

GLOBAL int SurvivalSpawnX; //survival

GLOBAL int SurvivalSpawnZ;

GLOBAL float SurvivalSpawnA;

GLOBAL TSpawnRegion SurvivalDinoSpawn; //dino spawn zone

GLOBAL int SurvivalWave;

GLOBAL int SurvivalIndex[128];

GLOBAL int SurvivalIndexCh;

GLOBAL TWCircle       WCircles[2096]; //increased

GLOBAL unique_heap_ptr<TSnowElement[]> Snow;

enum class DeathCameraMode
{
    None,
    BodyBacked,
    CapturedPlayer,
};

GLOBAL TDemoPoint     DemoPoint;
GLOBAL DeathCameraMode g_DeathCameraMode;
GLOBAL float g_DeathCameraX, g_DeathCameraY, g_DeathCameraZ;

GLOBAL TCharacter     *killerDino;

GLOBAL BOOL			 killedwater;

GLOBAL Vector3d       PlayerPos, CameraPos;

GLOBAL   LPDIRECTDRAW lpDD;

GLOBAL   BOOL DirectActive, FULLSCREEN, BORDERLESS, RestartMode;

GLOBAL   BOOL LoDetailSky;

GLOBAL   int  WinW,WinH,WinEX,WinEY,VideoCX,VideoCY,VideoPitch,VideoPitchB,iBytesPerLine,ts,r,MapMinY;

// Set by the water tile rasterisers (SoftWater.cpp :: ProcessMapW) while a
// water surface tile is being drawn. DrawTPlaneClip uses it to skip the
// per-triangle backface rejection: wave displacement gives the four corners
// of a tile different offsets, so the quad is non-planar and its two
// triangles can end up with opposing normals. At grazing angles the
// rejection then drops one half, and with no depth buffer anywhere in the
// software rasteriser nothing redraws it, the terrain behind shows through
// as a diagonal tear. GL has no equivalent problem because it culls nothing
// (glDisable(GL_CULL_FACE), GLRenderer.cpp).
GLOBAL   int  WaterTileDraw;

GLOBAL   float CameraW,CameraH,Soft_Persp_K, SunShadowK, FOVK;

GLOBAL   CLIPPLANE ClipA,ClipB,ClipC,ClipD,ClipZ,ClipW;

GLOBAL   int u,vused, CCX, CCY;

GLOBAL   DWORD Mask1,Mask2;

GLOBAL   DWORD HeapAllocated, HeapReleased;

GLOBAL   EPoint VMap[kViewGridSize][kViewGridSize];

GLOBAL   EPoint VMap2[kViewGridSize][kViewGridSize];

GLOBAL   EPoint ev[3];

GLOBAL   ClipPoint cp[16];

GLOBAL   ClipPoint hleft,hright;

GLOBAL   void  *HLineT;

GLOBAL   int   SKYMin, SKYDTime, GlassL, ctViewR, ctViewRM, charViewR,
            dFacesCount, ReverseOn, TDirection;

GLOBAL   WORD  FadeTab[65][0x8000];

GLOBAL   TElements Elements[700];

GLOBAL   TBTrail   BloodTrail;

GLOBAL   int     PrevTime, TimeDt, T, Takt, RealTime, StepTime, MyHealth, ExitTime, WaveNoteTime,
            ChCallTime, CallLockTime, NextCall;

GLOBAL   float   DeltaT;

GLOBAL   float   CameraX, CameraY, CameraZ, CameraAlpha, CameraBeta;
GLOBAL   float   CameraWaterDepthFactor;

// Underwater fog debug parameters (tweakable via F10 debug menu)
GLOBAL   int     UnderwaterDebugMenu;          // 0=off, 1=menu visible
GLOBAL   int     UnderwaterDebugSelected;       // which param is selected (0..N)
GLOBAL   float   UWFog_VertRange;               // vertical gradient range (units)
GLOBAL   float   UWFog_VertStrength;            // additive fog strength at max depth
GLOBAL   float   UWFog_CurveExp;               // curve exponent (higher = gentler start)
GLOBAL   float   UWFog_CapBase;                // soft cap base (added to FLimit)
GLOBAL   float   UWFog_CapCameraBoost;         // soft cap camera depth boost
GLOBAL   float   UWFog_BaseDensityMult;        // multiplier on base fog (Transp-based)
GLOBAL   float   UWFog_CameraDepthMult;        // Beer-Lambert camera depth multiplier

// Underwater debug menu tab state (0=fog, 1=waves, 2=sun)
GLOBAL   int     UnderwaterDebugTab;

// Water wave parameters (tweakable via F10 debug menu, tab 2)
GLOBAL   float   WWave1Amp;                    // primary swell amplitude
GLOBAL   float   WWave2Amp;                    // secondary cross-wave amplitude
GLOBAL   float   WWave3Amp;                    // fine detail amplitude
GLOBAL   float   WWaveSpeed;                   // time multiplier (1.0 = normal)

// Sun glare parameters (tweakable via F10 debug menu, tab 3). Multipliers
// over the computed values (1.0 = stock); 0 disables that layer entirely.
GLOBAL   float   SunGlare_Master;              // fullscreen blinding strength
GLOBAL   float   SunGlare_Disc;                // sky sun/moon disc alpha

GLOBAL   float   PlayerX, PlayerY, PlayerZ, PlayerAlpha, PlayerBeta,
            HeadY, HeadBackR, HeadBSpeed, HeadAlpha, HeadBeta,
            SSpeed,VSpeed,RSpeed,YSpeed;

GLOBAL   Vector3d PlayerNv;

GLOBAL   float   ca,sa,cb,sb, wpnDAlpha, wpnDBeta;

GLOBAL   void    *lpVideoBuf, *lpTextureAddr;

GLOBAL   HBITMAP hbmpVideoBuf;

GLOBAL   HCURSOR hcArrow;

GLOBAL   int     DivTbl[10240];

GLOBAL   Vector3d  v[3];

GLOBAL   ScrPoint  scrp[3];

GLOBAL   MScrPoint mscrp[3];

GLOBAL   Vector3d  nv, waterclipbase, Sun3dPos;

GLOBAL   struct _t
{
  int fkForward, fkBackward, fkReload, fkResupply, fkHoldBreath, fkFiringMode, fkFire, fkShow, fkSLeft, fkSRight, fkStrafe, fkJump, fkRun, fkCrouch, fkCall, fkCCall, fkBinoc;
} KeyMap;

GLOBAL int WATERANI, Clouds, SKY, GOURAUD,
          MODELS, TIMER, BITMAPP, MIPMAP,
          NOCLIP, CLIP3D, NODARKBACK, CORRECTION, LOWRESTX,
          FOGENABLE, FOGON, CAMERAINFOG,
          WATERREVERSE, waterclip, UNDERWATER, ONWATER, NeedWater,
          SWIM, FLY, PAUSE, OPTICMODE, BINMODE, EXITMODE, MapMode, RunMode, CrouchMode;
GLOBAL int PrecachePointsSwept, PrecacheWaterCells, PrecacheFogOn;

GLOBAL int  CameraFogI;

GLOBAL int OptDayNight, OptAgres, OptDens, OptSens, OptRes, OptViewR,
          OptMsSens, OptBrightness, OptSound, OptRender, OptObjectDetail,
          OptText, OptSys, WaitKey, OPT_ALPHA_COLORKEY;

// ── Sky cloud-texture placement (config.cfg "sky_mode") ─────────────────
// Selects how the legacy sky texture is mapped, so the C1-look variants can
// be compared in-game without rebuilding. Default is the world-level
// projected plane (set in InitEngine()).
//   0 = legacy camera-coupled pitch offset (C2 dynamic 0.10..0.20 rad)
//   1 = world-level projected plane (C1-look experiment, stashed default)
//   2 = direction-based dome/cylinder sampling (shaders/sky.frag)
enum SkyMappingMode : int {
    kSkyModeLegacy = 0,
    kSkyModeLevel  = 1,
    kSkyModeDome   = 2,
    kSkyModeCount  = 3,
};
// The shared, renderer-agnostic implementation lives in Core/SkyModeMapping.h
// so the software renderer can implement the same modes on the CPU. These
// enumerators must keep agreeing with it.
static_assert(static_cast<int>(kSkyModeLegacy) == skyl::kModeLegacy, "SkyMappingMode drifted from SkyModeMapping.h");
static_assert(static_cast<int>(kSkyModeLevel) == skyl::kModeLevel, "SkyMappingMode drifted from SkyModeMapping.h");
static_assert(static_cast<int>(kSkyModeDome) == skyl::kModeDome, "SkyMappingMode drifted from SkyModeMapping.h");
static_assert(static_cast<int>(kSkyModeCount) == skyl::kModeCount, "SkyMappingMode drifted from SkyModeMapping.h");
GLOBAL int OptSkyMode;

// Software renderer only, mirroring OptSkyMode (config.cfg sky_mode_soft).
// Both renderers read the same config.cfg but want different defaults:
// OpenGL resolves the level plane cleanly with its mip chain, while the
// software sky has none and bands on it. A separate key lets each ship
// its preferred default at the same time, and stops a sky_mode tuned for
// OpenGL from silently degrading the software renderer's sky.
GLOBAL int OptSkyModeSoft;

// Dome mode (sky_mode 2) canopy scale: texture texels per radian at the
// horizon (the zenith is half that, so clouds are 2x larger overhead).
// Tune via config.cfg "sky_dome_scale" without rebuilding.
constexpr float kSkyDomeScaleDefault = 384.0f;
constexpr float kSkyDomeScaleMin     = 32.0f;
constexpr float kSkyDomeScaleMax     = 4096.0f;
GLOBAL float OptSkyDomeScale;

// Mode 1 (world-level plane) horizon drop, in degrees: lowers the plane's
// compression singularity to a fixed elevation below the true horizon, the
// way C1's fixed pitch offset did (~17 deg), but as a world-elevation shift
// applied uniformly in azimuth, so the cloud layer stays world-anchored
// and never leans while turning.  0 disables the drop (plain level plane).
constexpr float kSkyHorizonDropDefault = 12.0f;
constexpr float kSkyHorizonDropMin     = 0.0f;
constexpr float kSkyHorizonDropMax     = 30.0f;
GLOBAL float OptSkyHorizonDrop;

GLOBAL int  NightVisionKey;

// Flashlight accessory.
//   FlashlightMode: purchased/equipped for this hunt (menu sends -flashlight)
//   FlashlightOn, player-toggled; only meaningful while FlashlightMode
// Like night vision this is an orthogonal renderer flag, not a GameMode: it
// must never touch g_GameMode or toggling it while scoped would clobber the
// zoom state.
GLOBAL BOOL FlashlightMode, FlashlightOn;
GLOBAL int  FlashlightKey;
GLOBAL int  WalkKey;
GLOBAL int  ProneKey;
// Beam shape, from config.cfg. Plain ints so the existing ParseConfigInt
// range guard can validate them; see Core/Flashlight.h for the units.
GLOBAL int  OptFlashlightInnerAngleDeg;
GLOBAL int  OptFlashlightOuterAngleDeg;
GLOBAL int  OptFlashlightRange;
GLOBAL int  OptFlashlightIntensityPct;

GLOBAL int  OptFov;

// ── Terrain/water mip chain (see Core/TerrainMip.h) ──
// Highest mip level the OpenGL terrain/water sampler may select from the
// GL_TEXTURE_2D_ARRAY chain (0 = DataA 128, 1 = DataB 64, 2 = DataC 32,
// 3 = DataD 16). Tune via config.cfg "terrain_mip_level" without rebuilding.
GLOBAL int  OptTerrainMaxMipLevel;

// Software-renderer water mipmapping. The legacy source computed the water
// mip level and then discarded it (ProcessMapW's unconditional "ts = 128"),
// so water always rasterised from DataA at full resolution; the terrain path
// beside it always honoured the result. 1 = honour the computed level (the
// fix), 0 = legacy full-resolution water. config.cfg "water_mipmap".
GLOBAL int  OptWaterMipmap;

// Rings over which the water wave displacement fades to zero before the
// legacy cutoff. Shared by both renderers: PreCashGroundModel writes the
// displaced vertices into VMap2 before either draws. 0 = legacy hard cutoff
// (seam where the last displaced ring meets flat water). config.cfg
// "water_wave_fade_rings"; the range and default live in Core/WaterWaveFade.h.
GLOBAL int  OptWaterWaveFadeRings;

// ── ofBOUND collision-box fit (experimental; see Core/BoundFit.h) ──
// 0 = legacy axis-aligned boxes from CalcBoundBox (default; stock
// behaviour). 1 = fit an oriented rectangle per mesh part (any baked
// angle). A fit replaces the legacy box only when its padded footprint
// wins by boundbox_fit_win
// percent, so axis-aligned and organic parts are untouched. Vertical
// (y1/y2) values never change; only the X/Z footprint does.
// config.cfg "boundbox_fit" / "boundbox_fit_win".
constexpr int kBoundBoxFitWinDefault = 20;
GLOBAL int  OptBoundBoxFit;
GLOBAL int  OptBoundBoxFitWin;

// ── ofBOUND sloped surfaces (experimental; see Core/BoundFit.h) ──
// 0 = flat top/bottom limits (default; stock behaviour). 1 = independently
// fit each part's upper/lower envelope when near-planar and no steeper than
// tan 60°. Floor/wall/ceiling tests evaluate those surfaces at the query:
// ramps become walkable and tilted slabs retain underside clearance.
// Rejected/flat surfaces keep legacy limits; an accepted underside cannot
// cross the retained top in the padded box. Works with or without
// boundbox_fit. No asset-format change. config.cfg "boundbox_slope".
GLOBAL int  OptBoundBoxSlope;

// ── GPU performance-optimization feature flags (global runtime kill-switch) ──
// Single bitmask read by each new GPU optimization. Set the mask to 0 in
// config.cfg ("gpufeatures 0") to disable ALL new GPU optimizations at once;
// individual bits toggle features granularly. This is a runtime switch only;
// no per-feature build tasks / presets.
enum GpuFeature : uint32_t {
    GPUF_ELEMENTS_INSTANCING   = 1u << 0,  // 2.17 elements batching
    GPUF_SHADOWS_INSTANCING    = 1u << 1,  // 2.19 shadows instancing
    GPUF_CHARACTERS_INSTANCING = 1u << 2,  // 2.16 characters instancing
    GPUF_WATER_CLIP_GPU        = 1u << 3,  // 2.10 water-plane clip on GPU
    GPUF_NEAR_CLIP_GPU         = 1u << 4,  // 2.11 near-plane clip on GPU
    GPUF_BACKFACE_CULL         = 1u << 5,  // 2.8  GPU back-face cull
    GPUF_ANIMATED_SCENERY      = 1u << 6,  // shared-pose animated map-object instancing
    GPUF_TERRAIN_GPU           = 1u << 7,  // GPU terrain and water
};
GLOBAL uint32_t g_gpuFeatures;
inline bool GpuFeatureEnabled(GpuFeature f) {
    return (g_gpuFeatures & static_cast<uint32_t>(f)) != 0;
}
constexpr uint32_t kGpuFeaturesDefault =
    GPUF_ELEMENTS_INSTANCING | GPUF_SHADOWS_INSTANCING | GPUF_CHARACTERS_INSTANCING |
    GPUF_WATER_CLIP_GPU | GPUF_NEAR_CLIP_GPU | GPUF_BACKFACE_CULL |
    GPUF_ANIMATED_SCENERY | GPUF_TERRAIN_GPU;

GLOBAL int  OptFpsLimit;

GLOBAL float UIScale;

GLOBAL int  CurRes, ResCount;

GLOBAL TRes ResolutionList[resolutions::kMaxResolutions];

GLOBAL BOOL SHADOWS3D,REVERSEMS;

GLOBAL BOOL SLOW, DEBUG, MORPHP, MORPHA;
GLOBAL int CurDino;
GLOBAL BOOL NewPhase;
GLOBAL HANDLE hfile;
GLOBAL DWORD l;
GLOBAL float rav;
GLOBAL float rbv;
GLOBAL float BinocularPower;
GLOBAL float ScopePower;
GLOBAL float wpshy;
GLOBAL float wpshz;
GLOBAL float wpnb;
GLOBAL int wpnlight;
GLOBAL int cheati;
extern char cheatcode[16];

GLOBAL bool g_VerboseLogging;

// Opt-in AI awareness trace (set via config.cfg "ai_logging 1"). Independent
// of g_VerboseLogging, which also enables it so existing debug setups keep
// working. It writes one line per hunter event plus a roughly per-second state
// line for every reacting creature to render.log.
GLOBAL bool g_AILogging;
GLOBAL bool g_SightOverhaul;
GLOBAL bool g_HearingOverhaul;

// Runtime toggle for GL perf logging (set via config.cfg "glperf_logging 1").
// Only effective when GL_PERF_HOOKS is compiled in.
GLOBAL bool g_glperfLoggingEnabled;

GLOBAL HANDLE hlog;

GLOBAL int AudioFCount;

GLOBAL AudioQuad data[8192];

GLOBAL void UploadGeometry();

GLOBAL int Env;

GLOBAL BOOL HARD3D;

GLOBAL char KeysName[256][24];

GLOBAL Vector3d Recoil;
