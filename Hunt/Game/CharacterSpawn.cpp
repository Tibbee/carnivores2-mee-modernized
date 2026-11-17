// ==========================================================================
// CharacterSpawn.cpp -- Character placement and spawning logic
// ==========================================================================
// Extracted from Characters.cpp.

#include "Hunt.h"
#include "Core/SpawnRegion.h"
#include "Core/SpawnMath.h"
#include "Core/UnattendedCapture.h"
#include "Game/CharacterInternal.h"

namespace {
constexpr int kCharacterCapacity = 256;
constexpr int kPackCapacity = 256;
constexpr int kPackMemberCapacity = 32;

void RequireSpawnCapacity(int index, int capacity, const char* what)
{
	if (index >= 0 && index < capacity) return;

	char message[192];
	sprintf_s(message, sizeof(message),
		"Character placement error: %s index %d outside capacity %d.",
		what, index, capacity);
	DoHalt(message);
}

void RequireSpawnCount(int count, int capacity, const char* what)
{
	if (count >= 0 && count <= capacity) return;

	char message[192];
	sprintf_s(message, sizeof(message),
		"Character placement error: %s count %d exceeds capacity %d.",
		what, count, capacity);
	DoHalt(message);
}

void RequireCharacterSlot()
{
	RequireSpawnCapacity(ChCount, kCharacterCapacity, "character");
}
}

void PlaceTrophy()
{
	ChCount = 0;
	PrintLog("Placing Trophies...");

	for (int c = 0; c < TROPHY2_COUNT; c++)
	{

		//MessageBox(hwndMain, c.tostring(), "boring", IDOK);

		if (!TrophyRoom2.Body[c].ctype) continue;

		// A body slot can reference a dino that no longer exists in this
		// install (stale save, roster changed since the kill). Mounting it
		// would index DinoInfo and the model files out of range, so skip
		// it loudly instead of dying quietly.
		if (TrophyRoom2.Body[c].ctype < 0 || TrophyRoom2.Body[c].ctype >= TotalC) {
			char msg[128];
			sprintf_s(msg, sizeof(msg),
				"Placing Trophies: slot %d has invalid ctype %d (roster holds %d) - skipped.\n",
				c, TrophyRoom2.Body[c].ctype, TotalC);
			PrintLog(msg);
			continue;
		}

			//do this in addshiptask too

		Characters[ChCount].CType = TrophyRoom2.Body[c].ctype;
//		Characters[ChCount].tropIndex = c;

//		if (DinoInfo[Characters[ChCount].CType].tCounter >= DinoInfo[TrophyIndex[TrophyRoom2.Body[c].ctype]].trophyTypeCount) continue;

		//Characters[ChCount].CType = TrophyRoom.Body[c].ctype;

		/*
		if (c < 6) Characters[ChCount].alpha = pi / 2;
		else if (c < 12) Characters[ChCount].alpha = pi;
		else if (c < 18) Characters[ChCount].alpha = pi * 3 / 2;
		else			*/

		ResetCharacter(&Characters[ChCount]);

		Characters[ChCount].State = c;
		Characters[ChCount].scale = TrophyRoom2.Body[c].scale;
		
		float scaleDif = Characters[ChCount].scale - (DinoInfo[Characters[ChCount].CType].Scale0 / 1000.f);
		if (scaleDif != 0) {
			if (DinoInfo[Characters[ChCount].CType].ScaleA != 0) scaleDif /= (DinoInfo[Characters[ChCount].CType].ScaleA / 1000.f);
			else scaleDif = 0;
		}
		int scaleDifx = static_cast<int>((scaleDif * trophyType[c].xoffsetScale));
		int scaleDifz = static_cast<int>((scaleDif * trophyType[c].zoffsetScale));
		int scaleDify = static_cast<int>((scaleDif * trophyType[c].yoffsetScale));

		Characters[ChCount].pos.x = LandingList.list[trophyType[c].trophyPos].x
			* 256 + 128 + trophyType[c].xoffset +scaleDifx;
		Characters[ChCount].pos.z = LandingList.list[trophyType[c].trophyPos].y
			* 256 + 128 + trophyType[c].zoffset +scaleDifz;

		Characters[ChCount].Phase = trophyType[c].anim;
		Characters[ChCount].PrevPhase = Characters[ChCount].Phase;

		Characters[ChCount].pos.y = GetLandH(Characters[ChCount].pos.x,
			Characters[ChCount].pos.z);

		Characters[ChCount].pos.y += trophyType[c].yoffset +scaleDify;
		
		float a = static_cast<float>(trophyType[c].alpha);
		float b = static_cast<float>(trophyType[c].beta);
		float g = static_cast<float>(trophyType[c].gamma);
		Characters[ChCount].alpha = pi * 2 * a / 360.f;
		Characters[ChCount].beta = pi * 2 * b / 360.f;
		Characters[ChCount].gamma = pi * 2 * g / 360.f;

		Characters[ChCount].xdata = static_cast<int>((LandingList.list[trophyType[c].trophyPos].x
			* 256 + 128 + trophyType[c].xdata));
		Characters[ChCount].zdata = static_cast<int>((LandingList.list[trophyType[c].trophyPos].y
			* 256 + 128 + trophyType[c].zdata));
		Characters[ChCount].ydata = trophyType[c].ydata;

		Characters[ChCount].animateTrophy = trophyType[c].playAnim;

		// Mounts are static exhibits, not live animals: remove them from AI
		// and animation processing (same sentinel the dropship uses for a
		// carried dino -- skipped by AnimateCharacters, still rendered).
		// Without this, mounts run the full hunt-AI path on setup-only
		// state and kill the room load on the first frame. Phase keeps the
		// mount's display pose (tropAnim) and FTime stays frozen at 0.
		Characters[ChCount].StateF = 0xFF;

		// Mounts are inert exhibits: Health 0 keeps them out of the bullet
		// damage path. Without it the array slot kept whatever Health the last
		// hunt left there, so shooting a mount could damage it, rewrite its
		// exhibit slot through registerDamage, or even submit a trophy score.
		Characters[ChCount].Health = 0;

		//DinoInfo[Characters[ChCount].CType].tCounter++;
		ChCount++;
	}
}

void spawnPositionPackLeader() {
	TSpawnGroup& group = spawnGroup[Characters[ChCount].SpawnGroupType];
	const int regionCapacity = static_cast<int>(sizeof(group.spawnRegion) / sizeof(group.spawnRegion[0]));
	TSpawnRegion fallback = {988, 988, 12, 12};
	TSpawnRegion* sr = &fallback;
	if (group.spawnRegionCh > 0 && group.spawnRegionCh <= regionCapacity) {
		sr = &group.spawnRegion[rRand(group.spawnRegionCh - 1)];
	}
	else {
		static bool reportedMissingRegion = false;
		if (!reportedMissingRegion) {
			PrintLog("Spawn group has no valid region; using the default map region.\n");
			reportedMissingRegion = true;
		}
	}

    const int spanX = SpawnRegionRandomMaximum(sr->XMin, sr->XMax);
    const int spanZ = SpawnRegionRandomMaximum(sr->YMin, sr->YMax);
	Characters[ChCount].pos.x = sr->XMin * 256
		+ abs(rRand(spanX) * 256);

	Characters[ChCount].pos.z = sr->YMin * 256
		+ abs(rRand(spanZ) * 256);
}

void spawnPositionPackFollower(int leader) {
	//spawn on same spot, so the pack doesn't spawn over a cliff edge or something
	Characters[ChCount].pos.x = Characters[leader].pos.x;
	Characters[ChCount].pos.z = Characters[leader].pos.z;
}

[[nodiscard]] bool spawnMapAmbient(int &tr, int leader, bool moveForward) {

 replaceSMA:
	RequireCharacterSlot();

	if (moveForward && tr < 1024) {
		Characters[ChCount].pos.x = PlayerX + siRand(10040);
		Characters[ChCount].pos.z = PlayerZ + siRand(10040);

		BOOL outside = true;
		for (int sr = 0; sr < spawnGroup[Characters[ChCount].SpawnGroupType].spawnRegionCh; sr++) {
			if (Characters[ChCount].pos.x > spawnGroup[Characters[ChCount].SpawnGroupType].spawnRegion[sr].XMin * 256 &&
				Characters[ChCount].pos.x < spawnGroup[Characters[ChCount].SpawnGroupType].spawnRegion[sr].XMax * 256 &&
				Characters[ChCount].pos.z > spawnGroup[Characters[ChCount].SpawnGroupType].spawnRegion[sr].YMin * 256 &&
				Characters[ChCount].pos.z < spawnGroup[Characters[ChCount].SpawnGroupType].spawnRegion[sr].YMax * 256) outside = false;
		}
		if (outside) {
			tr++;
			goto replaceSMA;
		}
		
	} else {
	
		if (leader >= 0) {
			spawnPositionPackFollower(leader);
		}
		else {
			spawnPositionPackLeader();
		}

	}

	Characters[ChCount].pos.y = GetLandH(Characters[ChCount].pos.x,
		Characters[ChCount].pos.z);
	float wy = GetLandUpH(Characters[ChCount].pos.x,
		Characters[ChCount].pos.z) - Characters[ChCount].pos.y;
	tr++;
	if (tr > 10240) return false;

	// Survival regions are authored around the hunter. A large view-distance
	// setting can exceed the entire region, so it cannot be used as a spawn
	// exclusion radius here; the shared 40-cell safety check still applies.
	int mindist = 40;

	if (fabs(Characters[ChCount].pos.x - PlayerX) +
		fabs(Characters[ChCount].pos.z - PlayerZ) < 256 * mindist) {
		goto replaceSMA;
	}

	if (DinoInfo[Characters[ChCount].CType].Clone == AI_BRACH ||
		DinoInfo[Characters[ChCount].CType].Clone == AI_BRACHDANGER ||
		DinoInfo[Characters[ChCount].CType].Clone == AI_ICTH) {

		if (wy > 380) goto replaceSMA;
		if (wy < 220) goto replaceSMA;

	}

	if (DinoInfo[Characters[ChCount].CType].Clone == AI_FISH ||
		DinoInfo[Characters[ChCount].CType].Clone == AI_MOSA) {
		if (wy < DinoInfo[Characters[ChCount].CType].minDepth) goto replaceSMA;
		if (wy > DinoInfo[Characters[ChCount].CType].maxDepth) goto replaceSMA;
	}

	if (spawnGroup[Characters[ChCount].SpawnGroupType].avoidRegionCh) {
		for (int ar = 0; ar < spawnGroup[Characters[ChCount].SpawnGroupType].avoidRegionCh; ar++) {
			if (Characters[ChCount].pos.x > spawnGroup[Characters[ChCount].SpawnGroupType].avoidRegion[ar].XMin * 256 &&
				Characters[ChCount].pos.x < spawnGroup[Characters[ChCount].SpawnGroupType].avoidRegion[ar].XMax * 256 &&
				Characters[ChCount].pos.z > spawnGroup[Characters[ChCount].SpawnGroupType].avoidRegion[ar].YMin * 256 &&
				Characters[ChCount].pos.z < spawnGroup[Characters[ChCount].SpawnGroupType].avoidRegion[ar].YMax * 256) goto replaceSMA;
		}
	}

	if (!moveForward)
		if (fabs(Characters[ChCount].pos.x - PlayerX) +
			fabs(Characters[ChCount].pos.z - PlayerZ) < 256 * 40)
			goto replaceSMA;

	//note character not reset yet, cpcpAquatic not set.
	if (DinoInfo[Characters[ChCount].CType].Clone == AI_BRACH ||
		DinoInfo[Characters[ChCount].CType].Clone == AI_BRACHDANGER ||
		DinoInfo[Characters[ChCount].CType].Clone == AI_ICTH ||
		DinoInfo[Characters[ChCount].CType].Clone == AI_FISH ||
		DinoInfo[Characters[ChCount].CType].Clone == AI_MOSA) {
		if (CheckPlaceCollisionP(Characters[ChCount].pos, true)) goto replaceSMA;
	}
	else if (CheckPlaceCollisionP(Characters[ChCount].pos, false)) goto replaceSMA;

	Characters[ChCount].tgx = Characters[ChCount].pos.x;
	Characters[ChCount].tgz = Characters[ChCount].pos.z;
	Characters[ChCount].tgtime = 0;

	if (DinoInfo[Characters[ChCount].CType].Clone == AI_BRACH ||
		DinoInfo[Characters[ChCount].CType].Clone == AI_BRACHDANGER ||
		DinoInfo[Characters[ChCount].CType].Clone == AI_LANDBRACH ||
		DinoInfo[Characters[ChCount].CType].Clone == AI_ICTH) {

		Characters[ChCount].spawnAlt = GetLandUpH(Characters[ChCount].pos.x,
			Characters[ChCount].pos.z);

	}

	if (DinoInfo[Characters[ChCount].CType].Clone == AI_FISH ||
		DinoInfo[Characters[ChCount].CType].Clone == AI_MOSA) {

		Characters[ChCount].depth = GetLandH(Characters[ChCount].tgx, Characters[ChCount].tgz) +
			((GetLandUpH(Characters[ChCount].tgx, Characters[ChCount].tgz) - GetLandH(Characters[ChCount].tgx, Characters[ChCount].tgz) / 2)
				);
		Characters[ChCount].tdepth = Characters[ChCount].depth;

	}

	ResetCharacter(&Characters[ChCount]);
	return true;
}

//multiplayer
void PlaceMHunters() {

	//1 player test
	MPlayers[0].pos.x = PlayerX;
	MPlayers[0].pos.z = PlayerZ;
	MPlayers[0].pos.y = PlayerY;

	MPlayers[0].pinfo = &MPlayerInfo[0];

	MPlayers[0].alpha = 0;

	MPlayers[0].State = 0;
	MPlayers[0].StateF = 0;
	MPlayers[0].Phase = 0;
	MPlayers[0].FTime = 0;
	MPlayers[0].PrevPhase = 0;
	MPlayers[0].PrevPFTime = 0;
	MPlayers[0].PPMorphTime = 0;
	MPlayers[0].beta = 0;
	MPlayers[0].gamma = 0;
	MPlayers[0].tggamma = 0;
	MPlayers[0].bend = 0;
	MPlayers[0].rspeed = 0;
	MPlayers[0].AfraidTime = 0;
	MPlayers[0].BloodTTime = 0;
	MPlayers[0].BloodTime = 0;
	MPlayers[0].lookx = static_cast<float>(cos(MPlayers[0].alpha));
	MPlayers[0].lookz = static_cast<float>(sin(MPlayers[0].alpha));
	MPlayers[0].scale = 1;

	HunterCount = 1;

}

void PlaceCharactersSurvival()
{
	if (SurvivalWave > TrophyRoom2.survivalHighScore) TrophyRoom2.survivalHighScore = SurvivalWave;
	SaveTrophy();
	SurvivalWave++;
	if (SurvivalWave >= 27) DoHalt("Limit Exceeded");
	int tr = 0;
	int waveTotal = 1;
	int dinoCost = 1;
	for (int w = 0; w < SurvivalWave; w++) waveTotal *= 2;
	for (int d = 0; d < SurvivalIndexCh - 1; d++) dinoCost *= 3;
	int dinoIndex = SurvivalIndexCh;
	
	//char buff[100];
	//sprintf(buff, "SurvivalIndexCh %i", SurvivalIndexCh);
	//MessageBox(hwndMain, buff, "TEST", IDOK);
	//sprintf(buff, "/nSurvivalWave = %i", SurvivalWave);
	//MessageBox(hwndMain, buff, "TEST", IDOK);
	//sprintf(buff, "START-waveTotal %i", waveTotal);
	//MessageBox(hwndMain, buff, "TEST", IDOK);
	//sprintf(buff, "START-dinoCost  %i", dinoCost);
	//MessageBox(hwndMain, buff, "TEST", IDOK);
	//sprintf(buff, "START-dinoIndex %i", dinoIndex);
	//MessageBox(hwndMain, buff, "TEST", IDOK);

	while (waveTotal < dinoCost) {
		dinoCost /= 3;
		dinoIndex --;
	}
	while (dinoIndex > 0) {
		while (waveTotal >= dinoCost) {
			if (tr > 10500) DoHalt("Cannot spawn characters");
			if (ChCount > 254) DoHalt("Character limit exceeded");
			Characters[ChCount].CType = SurvivalIndex[dinoIndex];
			Characters[ChCount].SpawnGroupType = 0;
			Characters[ChCount].packId = -1;
			if (!spawnMapAmbient(tr, -1, false))
			{
				// The usual cause is an area that carries no survival spawn
				// data: _RES.TXT defines survivalPlayer*/survivalDino* only for
				// the survival area (stock: 8), and an explicit prj= overrides
				// the survivalArea default. Name the project so the halt is
				// diagnosable instead of a bare placement error.
				char message[512];
				sprintf_s(message,
				          "Character placement error: no valid Survival spawn point "
				          "for '%s'.\n\n"
				          "This area has no usable survival spawn data. Check "
				          "survivalArea in HUNTDAT\\_RES.TXT (stock uses area 8) and "
				          "whether an explicit prj= overrides it.",
				          ProjectName);
				DoHalt(message);
			}
			Characters[ChCount].State = 2;
			ChCount++;
			waveTotal -= dinoCost;
		}
		dinoCost /= 3;
		dinoIndex--;
	}
}

void PlaceCharacters()
{

	int c, tr;
	for (int i = 0; i < ChCount; i++) {
		Characters[i] = {};
	}
	ChCount = 0;
	PackCount = 0;

	PrintLog("Placing...");

	for (c = 10; c < 30; c++)
		if ((TargetDino & (1 << c)) > 0)
		{
			TargetCall = c;
			break;
		}

	// NEW SYSTEM

	//TODO - NO PACK HUNTING WITH MOVEFORWARD
	//TODO - HALF AMBIENT SPAWN AT NIGHT MANUALLY IN RES?

	if (!RestartMode) {
		for (int sg = 0; sg < TotalSpawnGroup; ++sg) spawnGroup[sg].links.clear();

		for (int di = 0; di < DinoInfo.size(); di++) {
			if (DinoInfo[di].packMember2Ch) {
				for (int pin = 0; pin < DinoInfo[di].packMember2Ch; pin++) {
					const int packGroup = DinoInfo[di].packMember2[pin].packGroup;
					RequireSpawnCapacity(packGroup, packTypeCount, "pack group reference");
					TPackType& pack = packType[packGroup];
					RequireSpawnCapacity(pack.packMemberCh, kPackMemberCapacity,
						"pack member");
					pack.packMember[pack.packMemberCh].ctype = di;
					pack.packMember[pack.packMemberCh].ratio = DinoInfo[di].packMember2[pin].ratio;
					pack.packMemberCh++;
				}
			}
		}

		for (int di = 0; di < DinoInfo.size(); di++) {
			if (DinoInfo[di].SpawnInfoCh) {
				RequireSpawnCapacity(packTypeCount, 1024, "generated pack type");
				TPackType& generatedPack = packType[packTypeCount];
				RequireSpawnCapacity(generatedPack.packMemberCh, kPackMemberCapacity,
					"generated pack member");
				generatedPack.packMember[generatedPack.packMemberCh].ctype = di;
				generatedPack.packMember[generatedPack.packMemberCh].ratio = 1;
				generatedPack.packMax = 1;
				generatedPack.packMin = 1;
				generatedPack.packMemberCh++;
				for (int si = 0; si < DinoInfo[di].SpawnInfoCh; si++) {
					RequireSpawnCapacity(generatedPack.SpawnInfoCh, kPackMemberCapacity,
						"generated pack spawn-info entry");
					generatedPack.SpawnInfo[generatedPack.SpawnInfoCh].spawnGroup = DinoInfo[di].SpawnInfo[si].spawnGroup;
					generatedPack.SpawnInfo[generatedPack.SpawnInfoCh].spawnRatio = DinoInfo[di].SpawnInfo[si].spawnRatio;
					generatedPack.SpawnInfoCh++;
				}
				packTypeCount++;
			}
		}

		for (int p = 0; p < packTypeCount; p++) {
			if (packType[p].SpawnInfoCh){
				// A pack type with no members cannot place anything. Unused
				// "template" pack groups in legacy mods reference spawn groups
				// without defining members; skip them instead of aborting.
				if (packType[p].packMemberCh <= 0) {
					char packSkip[128];
					sprintf_s(packSkip, sizeof(packSkip),
						"Character placement: skipping pack type %d with no members.\n", p);
					PrintLog(packSkip);
					continue;
				}
				for (int si = 0; si < packType[p].SpawnInfoCh; si++) {
					const int spawnGroupIndex = packType[p].SpawnInfo[si].spawnGroup;
					RequireSpawnCapacity(spawnGroupIndex, TotalSpawnGroup,
						"spawn group reference");
					TSpawnGroup& group = spawnGroup[spawnGroupIndex];
					group.links.push_back({p, si});
				}
			}
		}

	}

	for (int sg = 0; sg < TotalSpawnGroup; sg++){
	//for (TSpawnGroup sg : spawnGroup) {

		if (!spawnGroup[sg].links.empty()) {
			const auto& links = spawnGroup[sg].links;
			const int linkCount = static_cast<int>(links.size());
			int spawnNo = spawnGroup[sg].SpawnMin;
			for (int i = 0; i < spawnGroup[sg].SpawnMax - spawnGroup[sg].SpawnMin; i++) {
				if (spawnGroup[sg].SpawnRate * 30000 > rRand(30000)) spawnNo++;
			}
			if (spawnGroup[sg].densityMulti != 0) {
				float m = OptDens - 128;
				m /= 128.f;
				m *= spawnGroup[sg].densityMulti;
				spawnNo += static_cast<int>(m);
				if (spawnNo < 0) spawnNo = 0;
			}
			if (spawnNo < 0 || spawnNo > kCharacterCapacity)
				DoHalt("Character placement error: spawn count exceeds capacity.");

			std::vector<float> ratioScores(links.size(), 0.f);
			float totalRatio = 0;
			//int counter[256];
			for (c = 0; c < linkCount; c++) {
				ratioScores[c] = 0.f;
				//counter[c] = 0;
				const float ratio = packType[links[c].packType].SpawnInfo[links[c].spawnInfo].spawnRatio;
				if (!IsValidSelectionRatio(ratio))
					DoHalt("Character placement error: spawn ratios must be non-negative.");
				totalRatio += ratio;
			}
			if (!std::isfinite(totalRatio))
				DoHalt("Character placement error: spawn ratio total is invalid.");
			int posi = 0;
			tr = 0;

			for (c = 0; c < spawnNo; c++) {
				RequireCharacterSlot();

				int packInd = -1;

				// select ctype accounting for spawn ratio. Zero ratios
				// disable an entry; an all-zero group keeps the legacy
				// first-entry fallback used by pack-member selection.
				if (!(totalRatio > 0.0f)) {
					packInd = links[0].packType;
				}
				else if (spawnGroup[sg].Randomised) {
					float selector = rRand(30000);
					selector /= 30000;
					selector *= totalRatio;
					int lastPositive = 0;
					for (int ch = 0; ch < linkCount; ch++) {
						const float ratio = packType[links[ch].packType].SpawnInfo[links[ch].spawnInfo].spawnRatio;
						if (!(ratio > 0.0f)) continue;
						lastPositive = ch;
						if (selector <= ratio) {
							packInd = links[ch].packType;
							break;
						}
						selector -= ratio;
					}
					if (packInd == -1)
						packInd = links[lastPositive].packType;
				} else {
					while (packInd == -1) {
						int post = posi % linkCount;
						if (ratioScores[post] >= 1.f) {
							ratioScores[post] -= 1.f;
							packInd = links[post].packType;
						}
						else {
							ratioScores[post] += packType[links[post].packType].SpawnInfo[links[post].spawnInfo].spawnRatio;
							posi++;
						}
					}
				}
				RequireSpawnCapacity(packInd, packTypeCount, "selected pack type");
				RequireSpawnCount(packType[packInd].packMemberCh,
					kPackMemberCapacity, "pack member");
				// Memberless pack types are excluded when linking, so this is
				// a defensive guard: never abort a hunt over an empty pack.
				if (packType[packInd].packMemberCh <= 0)
					continue;

				float memberRatios[kPackMemberCapacity];
				float memberRatio = 0.0f;
				for (int pm = 0; pm < packType[packInd].packMemberCh; pm++) {
					const float ratio = packType[packInd].packMember[pm].ratio;
					if (!IsValidSelectionRatio(ratio))
						DoHalt("Character placement error: pack member ratios must be non-negative.");
					memberRatios[pm] = ratio;
					memberRatio += ratio;
				}
				if (!std::isfinite(memberRatio))
					DoHalt("Character placement error: pack member ratio total is invalid.");

				/*
				std::list<int> spawnList;
				for (int indx = 0; indx < spawnGroup[sg].dinoIndexCh; indx++) {
					for (int rat = 0; rat < DinoInfo[spawnGroup[sg].dinoIndex[indx]].SpawnInfo[spawnGroup[sg].spawnInfoIndex[indx]].spawnRatio; rat++) {
						spawnList.push_back(spawnGroup[sg].dinoIndex[indx]);
					}
				}

				auto it = spawnList.begin();
				if (spawnGroup[sg].Randomised) {	
					std::advance(it, rRand(spawnList.size() - 1));	
				} else {
					std::advance(it, c % spawnList.size());
				}
				Characters[ChCount].CType = *it;
				*/

				//DinoInfo[spawnGroup[sg].dinoIndex[indx]].SpawnInfo[spawnGroup[sg].spawnInfoIndex[indx]].spawnRatio;
				/*
				if (spawnGroup[sg].Randomised) Characters[ChCount].CType = spawnGroup[sg].dinoIndex[rRand(spawnGroup[sg].dinoIndexCh - 1)];
				else Characters[ChCount].CType = spawnGroup[sg].dinoIndex[c % spawnGroup[sg].dinoIndexCh];
				*/

				Characters[ChCount].CType = packType[packInd].packMember[0].ctype;
				Characters[ChCount].Clone = DinoInfo[Characters[ChCount].CType].Clone;
				Characters[ChCount].packDensity = packType[packInd].packDensity;
				Characters[ChCount].SpawnGroupType = sg;
				
				int leaderIndex = ChCount;
				// pack leaders
				if (!spawnMapAmbient(tr, -1, spawnGroup[sg].moveForward))
					break;

				//pack size
				if (spawnGroup[sg].moveForward) {
					Characters[ChCount].packId = -1;
					ChCount++;
				} else {
				
					int packNo = 1;
					if (packType[packInd].packMax > 1) {//!spawnGroup[sg].moveForward
						packNo = packType[packInd].packMin;
						if (packType[packInd].packMax != packType[packInd].packMin) {
							for (int i = 0; i < packType[packInd].packMax - packType[packInd].packMin; i++) {
								if (1 == rRand(2)) packNo++;
							}
						}
					}
					const int requiredCharacters = packNo > 1 ? packNo : 1;
					if (packNo < 0 || requiredCharacters > kCharacterCapacity - ChCount)
						DoHalt("Character limit exceeded while placing a pack.");

					ChCount++;

					//pack members
					if (packNo > 1) {
						RequireSpawnCapacity(PackCount, kPackCapacity, "pack");
						Packs[PackCount].leader = &Characters[leaderIndex];
						Packs[PackCount].alert = false;
						Packs[PackCount].attack = false;
						Packs[PackCount]._alert = false;
						Packs[PackCount]._attack = false;
						PackHuntTime[PackCount] = 0;
						Characters[leaderIndex].packId = PackCount;

						int placedFollowers = 0;
						for (int packN = 0; packN < packNo - 1; packN++) {
							RequireCharacterSlot();
							Characters[ChCount].packId = PackCount;

							float memberSelector = rRand(30000);
							memberSelector /= 30000;
							memberSelector *= memberRatio;
							const int memberIndex = SelectWeightedRatioIndex(
								memberRatios, packType[packInd].packMemberCh,
								memberSelector);
							RequireSpawnCapacity(memberIndex,
								packType[packInd].packMemberCh, "selected pack member");
							Characters[ChCount].CType =
								packType[packInd].packMember[memberIndex].ctype;

							//Characters[ChCount].CType = packType[packInd].packMember[rRand(packType[packInd].packMemberCh - 1)].ctype;//Characters[leaderIndex].CType;
							Characters[ChCount].SpawnGroupType = sg;
							Characters[ChCount].packDensity = Characters[leaderIndex].packDensity;
							if (!spawnMapAmbient(tr, leaderIndex, false))
								break;
							ChCount++;
							placedFollowers++;
						}
						if (placedFollowers > 0) {
							PackCount++;
						}
						else {
							Characters[leaderIndex].packId = -1;
						}
					}
					else Characters[leaderIndex].packId = -1;

				}

				//ChCount++;

				if (tr > 10500) break;

			}
		}
		
	}

	//END NEW SYSTEM

	PrintLog("\n");
	DemoPoint.DemoTime = 0;
}
