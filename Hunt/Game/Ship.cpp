// ==========================================================================
// Ship.cpp
// ==========================================================================

#include "Hunt.h"

void AddWCircle(float x, float z, float scale)
{
  // Capacity guard. WCircles is a fixed 2096-entry array, and AddWCircle is
  // the only writer that increments WCCount. AnimateFish calls it once per
  // particle burst while the hunter is within the creature's particle range.
  // At high view distance with many swimmers, the spawn rate can outrun the
  // 2000 ms ripple lifetime. WCCount then walks past the end of the array and
  // overwrites the globals declared after it (Snow, DemoPoint, Players, ...),
  // which crashes the game.
  //
  // Drop the newest circle when full. The array is only reached in that
  // extreme case, and the dropped ripple is far away and short-lived. This
  // mirrors the Elements[700] guard in AddElementsA. The capacity comes from
  // the array itself, so the guard cannot drift from the declaration.
  static const int kWCircleCapacity =
      static_cast<int>(sizeof(WCircles) / sizeof(WCircles[0]));
  if (WCCount >= kWCircleCapacity) {
    static int hitCount = 0;
    ++hitCount;
    if (hitCount <= 20 || hitCount % 100 == 0) {
      char buf[128];
      sprintf(buf, "WARNING: WCircles hit %d cap (ctViewR=%d); water circle dropped (hit #%d)\n",
              kWCircleCapacity, ctViewR, hitCount);
      PrintLogVerbose(buf);
    }
    return;
  }

  WCircles[WCCount].pos.x = x;
  WCircles[WCCount].pos.z = z;
  WCircles[WCCount].pos.y = GetLandUpH(x, z);
  WCircles[WCCount].FTime = 0;
  WCircles[WCCount].scale = scale;
  WCCount++;
}

void AddShipTask(int cindex)
{

  TCharacter *cptr = &Characters[cindex];
  cptr->claimed = true;

  if (GetLandUpH(cptr->pos.x, cptr->pos.z) - GetLandH(cptr->pos.x, cptr->pos.z) < 100) {

    const int capacity = static_cast<int>(sizeof(ShipTask.clist) / sizeof(ShipTask.clist[0]));
    if (ShipTask.tcount < capacity) {
      ShipTask.clist[ShipTask.tcount] = cindex;
      ShipTask.tcount++;
      AddVoicev(ShipModel.SoundFX[3].length,
                ShipModel.SoundFX[3].lpData.data(), 256);
    }
    else {
      static bool reportedFull = false;
      if (!reportedFull) {
        PrintLog("Ship task queue full; pickup request dropped.\n");
        reportedFull = true;
      }
    }

  }

  //===== trophy =======//
  
  int t=0;
  bool foundSpareSlot = false;
  for (t = 0; t < TROPHY2_COUNT - 1; t++) {
	  bool validCType = false;
	  for (int type : trophyType[t].ctype) {
		  if (type == cptr->CType) validCType = true;
	  }
	  if (!TrophyRoom2.Body[t].ctype && validCType) {
		  foundSpareSlot = true;
		  break;
	  }
  }

	  if (foundSpareSlot) {
		  TrophyBody = t;
		  TrophyRoom2.Body[t].ctype = Characters[cindex].CType; //0 is blank trophy
		  TrophyRoom2.Body[t].scale = Characters[cindex].scale;
		  TrophyRoom2.Body[t].weapon = CurrentWeapon;
		  TrophyRoom2.Body[t].score = Characters[cindex].tempScore;
		  TrophyRoom2.Body[t].phase = (RealTime & 3);
		  TrophyRoom2.Body[t].time = Characters[cindex].tempTime;
		  TrophyRoom2.Body[t].date = Characters[cindex].tempDate;
		  TrophyRoom2.Body[t].range = Characters[cindex].tempRange;
		  PrintLogVerbose("Trophy added: ");
		  PrintLogVerbose(DinoInfo[Characters[cindex].CType].Name);
		  PrintLogVerbose("\n");
	  
  }
}

// Places a flying ship beyond the visible range so it cannot pop in. The old
// fixed 90-cell offset predates the increased view distance, and the SShip
// copy used to test Ship.pos here (fixed once; one rule keeps it fixed).
static void PlaceShipBeyondView(TShip& ship)
{
	int spawnCells = ctViewR + 30;
	if (spawnCells < 90) spawnCells = 90;
	ship.pos.x = PlayerX - spawnCells * 256;
	if (ship.pos.x < 256) ship.pos.x = PlayerX + spawnCells * 256;
	ship.pos.z = PlayerZ - spawnCells * 256;
	if (ship.pos.z < 256) ship.pos.z = PlayerZ + spawnCells * 256;
	const float minCoord = 256.0f;
	const float maxCoord = static_cast<float>((ctMapSize - 2) * 256);
	if (ship.pos.x < minCoord) ship.pos.x = minCoord;
	if (ship.pos.x > maxCoord) ship.pos.x = maxCoord;
	if (ship.pos.z < minCoord) ship.pos.z = minCoord;
	if (ship.pos.z > maxCoord) ship.pos.z = maxCoord;
	ship.pos.y = GetLandUpH(ship.pos.x, ship.pos.z) + ship.DeltaY + 1024;
}

void AddShipSupply(float tx, float tz) {

	if (SShip.State != 0) return;
	if (GetLandUpH(PlayerX, PlayerZ) > GetLandH(PlayerX, PlayerZ)) return;

	AddVoicev(SShipModel.SoundFX[1].length,
		SShipModel.SoundFX[1].lpData.data(), 256);

	SShip.DeltaY = 7048.f;

	PlaceShipBeyondView(SShip);

	SShip.tgpos.x = tx;
	SShip.tgpos.z = tz;
	SShip.tgpos.y = GetLandUpH(SShip.tgpos.x, SShip.tgpos.z) + 5048.f;
	SShip.State = 1;

	SShip.retpos = SShip.pos;
	SShip.retpos.y += SShip.DeltaY;
	SShip.FTime = 0;
}

void InitShip(int cindex){
  TCharacter *cptr = &Characters[cindex];

  Ship.DeltaY = 2048.f + DinoInfo[cptr->CType].ShDelta * cptr->scale;

  PlaceShipBeyondView(Ship);

  Ship.tgpos.x = cptr->pos.x;
  Ship.tgpos.z = cptr->pos.z;
  Ship.tgpos.y = GetLandUpH(Ship.tgpos.x, Ship.tgpos.z)  + Ship.DeltaY;
  Ship.State = 0;

  Ship.retpos = Ship.pos;
  Ship.cindex = cindex;
  Ship.FTime = 0;
}
