// ==========================================================================
// CharacterAI.cpp: Character awareness and noise-making logic
// ==========================================================================
// Extracted from Characters.cpp.

#include "Hunt.h"
#include "Core/HunterHearing.h"
#include "Core/HunterSight.h"
#include "Core/PlayerSettings.h"
#include "Game/CharacterAwareness.h"
#include "Game/CharacterInternal.h"

void MakeNoise(Vector3d pos, float range)
{
	THunterStimulus stimulus;
	stimulus.kind = HunterStimulusKind::GunshotHeard;
	stimulus.position = pos;
	stimulus.soundRange = range;
	for (int c = 0; c < ChCount; c++)
		ApplyHunterStimulus(Characters[c], stimulus);
}

void ReactToHunterCall(Vector3d pos, int callIndex)
{
	if (callIndex < 0 || callIndex >= 64) return;

	THunterStimulus stimulus;
	stimulus.kind = HunterStimulusKind::HunterCall;
	stimulus.position = pos;
	stimulus.callIndex = callIndex;
	for (int c = 0; c < ChCount; c++)
		ApplyHunterStimulus(Characters[c], stimulus);
}

namespace {

bool HunterSightBlocked(const TCharacter& character, float height)
{
	return TraceLook(character.pos.x, character.pos.y + 220, character.pos.z,
		PlayerX, PlayerY + height, PlayerZ) != 0;
}

float LegacySightCost(const TCharacter& character, float range, float lookAway,
                      float camouflage, float eyesight)
{
	const float stance = HeadY > 180 ? 0.7f : 1.2f;
	float cost = range * ((lookAway + 3.f) / 3.f) * stance * camouflage;
	if (lookAway > 0.3) cost *= 2.0f;
	if (lookAway > 0.8) cost *= 2.0f;
	cost /= eyesight;
	if (cost < 1.0f && HunterSightBlocked(character, HeadY / 2.f))
		cost *= 1.3f;
	if (cost < 1.0f && HunterSightBlocked(character, HeadY))
		cost = 2.0f;
	return cost * (1.f + static_cast<float>(ObjectsOnLook) / 6.f);
}

void ClearSightSuspicion(TCharacter& character)
{
	character.sightExposure = 0;
	character.sightGlance = 0;
}

void ClearHearingSuspicion(TCharacter& character)
{
	character.hearSuspicion = 0;
	character.hearGlance = 0;
	character.hearGlanceTimer = 0;
}

float PrototypeSightCost(TCharacter& character, const TDinoInfo& dino, float range,
                         float distance, float facing, float hunterSpeed, float camouflage)
{
	const auto temperament = HunterSightTemperament(character.Clone == AI_TREX,
		dino.aggress, dino.defensive, AIInfo[character.Clone].carnivore);
	float cost = 1.0f;
	bool clearClose = false;
	if (dino.LookK > 0.0f) {
		cost = HunterSightCost(temperament, range, facing, HeadY, hunterSpeed,
			g_PlayerSettings.runSpeed, camouflage, dino.LookK);
		if (cost < 1.0f) {
			const bool bodyBlocked = HunterSightBlocked(character, HeadY / 2.f);
			if (HunterSightBlocked(character, HeadY))
				cost = 1.0f;
			else {
				cost = HunterSightCoverCost(cost, bodyBlocked, ObjectsOnLook);
				clearClose = IsClearCloseSighting(cost, distance, facing, bodyBlocked);
			}
		}
	}

	const auto response = AdvanceHunterSight(character.sightExposure, temperament, TimeDt,
		cost, clearClose, TracksHunterExactly(&character));
	character.sightGlance = 0;
	if (response == SightResponse::Glance && !character.State && !IsHunterAware(&character)) {
		const float bearing = FindVectorAlpha(PlayerX - character.pos.x, PlayerZ - character.pos.z);
		character.sightGlance = static_cast<std::uint16_t>(1 + bearing * 1024.0f);
	}
	return response == SightResponse::Identified ? cost : 1.0f;
}

void TrackDetectedHunter(TCharacter& character, float range, float sight, float scent)
{
	const HunterAwarenessState prior = character.hunterAwareness;
	const float score = MIN(MIN(sight, scent), range);
	character.AfraidTime = static_cast<int>(1.0 / (score + 0.1) * 10.f * 1000.f);
	if (character.State == 0) character.State = 2;
	character.hunterAwareness = HunterAwarenessState::TrackingHunter;
	if (prior != HunterAwarenessState::TrackingHunter) {
		const float dx = character.pos.x - PlayerX;
		const float dz = character.pos.z - PlayerZ;
		TraceHunterEvent(&character, sight < scent ? "sight" : "scent",
			std::sqrt(dx * dx + dz * dz), 0.0f, 0.0f);
	}
	// A new T-Rex acquisition selects the authored look or smell cue.
	// An already-alert animal continues its current chase.
	if (character.Clone == AI_TREX && sight > scent && ShouldScheduleNoticeAnimation(prior))
		character.State = 3;
	character.NoFindCnt = 0;
}

} // namespace

void ApplyHunterSightGlance(TCharacter& character)
{
	if (!MyHealth || character.State || IsHunterAware(&character))
		return;

	if (character.sightGlance && g_SightOverhaul)
		character.tgalpha = (character.sightGlance - 1) / 1024.0f;
	else if (character.hearGlance && character.hearGlanceTimer && g_HearingOverhaul)
		character.tgalpha = (character.hearGlance - 1) / 1024.0f;
}

void NotifyHunterMovementNoise(Vector3d pos, float baseRange, const char* kind)
{
	if (!g_HearingOverhaul || baseRange <= 0.0f || !MyHealth ||
	    g_GameMode == GameMode::TrophyMode || DEBUG || IsUnderwater() ||
	    ObservMode || InSurvivalSession() || InTrophyRoom() || Multiplayer) {
		return;
	}

	const float sensitivity = 2.5f / static_cast<float>(1.5 + OptSens / 128.f);
	const float maxWorldRange = static_cast<float>(GameplayViewRadiusCells(ctViewR)) * 256.0f;

	for (int c = 0; c < ChCount; ++c) {
		TCharacter& character = Characters[c];
		if (character.StateF == 0xFF || !character.Health ||
		    !GetHunterCapabilities(character).hearsShots) {
			continue;
		}
		if (!CanAcceptSoundAwarenessUpdate(&character)) {
			continue;
		}

		const auto& dino = DinoInfo[character.CType];
		const float effectiveRange = EffectiveMovementHearingRange(
			baseRange, dino.HearK, sensitivity, maxWorldRange);
		if (effectiveRange <= 0.0f) continue;

		const float distance = VectorLength(SubVectors(pos, character.pos));
		if (distance >= effectiveRange) continue;

		const bool occluded = TraceLook(character.pos.x, character.pos.y + 220.0f, character.pos.z,
			pos.x, pos.y + HeadY, pos.z) != 0;
		const float strength = MovementSoundStrength(distance, effectiveRange, occluded);
		const bool immediate = IsImmediateLoudMovementAlert(strength, baseRange, occluded);
		const auto temperament = HunterSightTemperament(character.Clone == AI_TREX,
			dino.aggress, dino.defensive, AIInfo[character.Clone].carnivore);
		const auto response = AdvanceHunterHearing(
			character.hearSuspicion, temperament, strength, immediate);

		if (response == HearingResponse::Alert) {
			character.hearGlance = 0;
			character.hearGlanceTimer = 0;
			THunterStimulus stimulus;
			stimulus.kind = HunterStimulusKind::MovementHeard;
			stimulus.position = pos;
			stimulus.soundRange = effectiveRange;
			stimulus.soundLabel = kind;
			ApplyHunterStimulus(character, stimulus);
		}
		else if (response == HearingResponse::Glance && !character.State && !IsHunterAware(&character)) {
			const bool wasGlancing = character.hearGlance != 0 && character.hearGlanceTimer > 0;
			const float bearing = FindVectorAlpha(pos.x - character.pos.x, pos.z - character.pos.z);
			character.hearGlance = static_cast<std::uint16_t>(1 + bearing * 1024.0f);
			character.hearGlanceTimer = kHearingGlanceDurationMs;
			if (!wasGlancing)
				TraceHunterEvent(&character, "hear_glance", distance, 0.0f, effectiveRange);
		}
	}
}

void CheckAfraid(float hunterSpeed)
{
	if (!MyHealth || g_GameMode == GameMode::TrophyMode || DEBUG || IsUnderwater() || ObservMode) {
		if (g_SightOverhaul)
			for (int c = 0; c < ChCount; ++c) ClearSightSuspicion(Characters[c]);
		if (g_HearingOverhaul)
			for (int c = 0; c < ChCount; ++c) ClearHearingSuspicion(Characters[c]);
		return;
	}

	const bool prototype = g_SightOverhaul && !InSurvivalSession() &&
		!InTrophyRoom() && !Multiplayer;
	const bool hearingActive = g_HearingOverhaul && !InSurvivalSession() &&
		!InTrophyRoom() && !Multiplayer;
	const float camouflage = CamoMode ? 1.5f : 1.0f;
	const float scentCover = ScentMode ? 1.5f : 1.0f;
	const float sightRange = 32.f + GameplayViewRadiusCells(ctViewR) / 2.f;
	const float sensitivity = 2.5f / static_cast<float>(1.5 + OptSens / 128.f);

	for (int c = 0; c < ChCount; ++c) {
		TCharacter& character = Characters[c];
		// Decay hearing suspicion and glance timers before sight-range skips so
		// timers keep draining when the hunter leaves sight range.
		if (g_HearingOverhaul) {
			if (!hearingActive || character.StateF == 0xFF || !character.Health ||
			    !CanAcceptSoundAwarenessUpdate(&character))
				ClearHearingSuspicion(character);
			else
				DecayHunterHearing(character.hearSuspicion, character.hearGlance,
					character.hearGlanceTimer, TimeDt);
		}
		if (character.StateF == 0xFF || !character.Health || !GetHunterCapabilities(character).sniffs) {
			if (prototype) ClearSightSuspicion(character);
			continue;
		}

		// Preserve wave acquisition, which bypasses ordinary sight and scent.
		if (g_GameMode == GameMode::SurvivalMode) {
			TrackDetectedHunter(character, 1.0f, 1.0f, 1.0f);
			continue;
		}

		Vector3d toHunter = SubVectors(PlayerPos, character.pos);
		const float distance = VectorLength(toHunter);
		const float range = distance / 256.f / sightRange * sensitivity;
		if (range > 3.0f) {
			if (prototype) ClearSightSuspicion(character);
			continue;
		}
		NormVector(toHunter, 1.0f);

		float wind, facing;
		MulVectorsScal(Wind.nv, toHunter, wind);
		wind *= Wind.speed / 10;
		const Vector3d look{character.lookx, 0.0f, character.lookz};
		MulVectorsScal(look, toHunter, facing);
		const float lookAway = -facing;
		const auto& dino = DinoInfo[character.CType];

		const bool wasGlancing = character.sightGlance != 0;
		const float sight = prototype
			? PrototypeSightCost(character, dino, range, distance, facing, hunterSpeed, camouflage)
			: LegacySightCost(character, range, lookAway, camouflage, dino.LookK);
		float scent = range * ((wind + 2.0f) / 2.0f) * ((lookAway + 3.f) / 3.f) * scentCover;
		if (wind > 0) scent *= 2.0f;
		scent /= dino.SmellK;

		if (MIN(sight, scent) < 1.0f) {
			if (prototype) ClearSightSuspicion(character);
			TrackDetectedHunter(character, range, sight, scent);
		}
		else if (prototype && character.sightGlance && !wasGlancing)
			TraceHunterEvent(&character, "sight_glance", distance, 0.0f, 0.0f);
	}
}
