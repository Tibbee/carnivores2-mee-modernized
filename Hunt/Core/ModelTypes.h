// ModelTypes.h: Model/animation-related type definitions
// Extracted from Hunt.h (Phase 0.1: Split god header into focused headers)
#pragma once

#include "Memory.h"
#include "Core/MathTypes.h"
#include <cstdint>
#include <type_traits>

struct TAni
{
  char aniName[32];
  int aniKPS, FramesCount, AniTime;
  unique_heap_ptr<short int[]> aniData;
};

struct TVTL
{
  int aniKPS, FramesCount, AniTime;
  unique_heap_ptr<short int[]> aniData;
};

struct TPoint3d
{
  float x;
  float y;
  float z;
  short owner;
  short hide;
};

struct TFace
{
  int v1, v2, v3;
#ifdef _soft
  // The x86 software rasterizer (DrawModelFace / DrawCorrectedTexturedFace in
  // renderasm.cpp) expects per-face UVs in 16.16 fixed-point int. ModelLoader's
  // _soft path (CorrectModel) bit-copies that fixed-point value into these
  // fields; the consumer does `mscrp.tx = fptr->tax` (int = int). Making these
  // float (as the Phase 1.4 TFace unification did) turns that read into an
  // int<-float VALUE conversion of garbage bits -> UVs collapse to 0 -> black
  // model textures. Keep int under _soft, float otherwise.
  int   tax, tbx, tcx, tay, tby, tcy;
#else
  float tax, tbx, tcx, tay, tby, tcy;
#endif
  unsigned short Flags, DMask;
  int Distant, Next, group;
  char reserv[12];
};

// TFacef is now identical to TFace (unified in Phase 1.4). Kept as an alias
// for compatibility; the union in TModel can use either.
using TFacef = TFace;

struct TObj
{
  char OName[32];
  float ox;
  float oy;
  float oz;
  short owner;
  short hide;
};

struct TObjInfo
{
  int  Radius;
  int  YLo, YHi;
  int  linelenght, lintensity;
  int  circlerad, cintensity;
  int  flags;
  int  GrRad;
  int  DefLight;
  int  LastAniTime;
  float BoundR;
  unsigned char res[16];
};

struct TBMPModel
{
  Vector3d  gVertex[4];
  unique_heap_ptr<unsigned short[]> lpTexture;
};

struct TBound
{
  float cx, cy, a, b, y1, y2;
  // Oriented-fit support (experimental, config.cfg "boundbox_fit"): the box's
  // u axis in model space, v = (-sinph, cosph). (1, 0) = legacy axis-aligned
  // box, which keeps the original inline test paths (Core/BoundFit.h).
  float cosph, sinph;
  // Sloped-top support (experimental, config.cfg "boundbox_slope"): the top
  // surface is the plane y(u,v) = y2 + gx*u + gz*v in the same local frame;
  // y2 is then the surface height at the box centre. (0, 0) = flat top at y2,
  // the legacy behaviour, which keeps the original test paths (Core/BoundFit.h).
  float gx, gz;
  // Independently fitted underside in the same frame: y1 is its height at
  // the box centre, bottomGx/bottomGz its gradients. Zero gradients retain
  // the legacy flat bottom. Runtime-only; no model/map format change.
  float bottomGx, bottomGz;
};

struct TModel
{
  int VCount, FCount, TextureSize, TextureHeight;
  unique_heap_ptr<TPoint3d[]> gVertex;

  union
  {
    TFace    *gFace = nullptr;
    TFacef   *gFacef;
  };

  unique_heap_ptr<unsigned short[]> lpTexture, lpTexture2, lpTexture3;

  float*    VLight[4] = {};

  TModel() = default;

  TModel(const TModel&) = delete;
  TModel& operator=(const TModel&) = delete;

  // Move ops are deleted because gFace and VLight[0-3] are raw pointers
  // tied to explicit allocation semantics. TModel is managed through
  // unique_obj_ptr, which moves the owning pointer rather than the object.
  TModel(TModel&& other) noexcept = delete;
  TModel& operator=(TModel&& other) noexcept = delete;

  // Free raw gFace and VLight[0] buffers automatically on destruction so
  // overwriting or resetting a unique_obj_ptr<TModel> (including on error
  // paths) cannot leak them. Idempotent with ReleaseModelBuffers(), and
  // safe for arena-owned models because _HeapFree ignores arena pointers.
  ~TModel()
  {
    if (gFace) {
      (void)_HeapFree(Heap, 0, gFace);
      gFace = nullptr;
    }
    if (VLight[0]) {
      (void)_HeapFree(Heap, 0, VLight[0]);
      for (int i = 0; i < 4; i++) {
        VLight[i] = nullptr;
      }
    }
  }
};

// ReleaseModelBuffers() (Hunt/Loaders/ModelLoader.cpp) frees VLight[0] through
// _HeapFree and then nulls all four slots. That only works while the field is a
// raw pointer, so migrating it to unique_heap_ptr would turn the shared base
// allocation into four independent frees.
static_assert(std::is_same<decltype(TModel::VLight), float*[4]>::value,
              "TModel::VLight must stay a raw float*[4]: VLight[0..3] point into "
              "one contiguous allocation freed by ~TModel() / ReleaseModelBuffers()");

struct TObject
{
  TObjInfo info;
  TBound   bound[8];
  TBMPModel bmpmodel;
  unique_obj_ptr<TModel> model;
  TVTL    vtl;
};
