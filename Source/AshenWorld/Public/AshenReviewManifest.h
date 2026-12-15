// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * Review hub manifest (Config/Review/review_manifest.json): numbered stations the packaged Review Build opens with
 * keys 1-9. Plain structs plus pure parse/validate helpers so the runtime subsystem and the logic test share one
 * implementation. tools/review_manifest.py applies the same rules in CI without Unreal.
 */
struct ASHENWORLD_API FAshenReviewSpawner
{
	/** GameMode UFUNCTION name; must be in UAshenReviewSubsystem::AllowedSpawners. */
	FString Function;
	/** Positional int args (bool params take 0/1). Count must equal the function's parameter count. */
	TArray<int32> Args;
};

struct ASHENWORLD_API FAshenReviewViewpoint
{
	enum class EKind : uint8 { None, Transform, LookDev };
	EKind Kind = EKind::None;
	FVector Location = FVector::ZeroVector;
	FRotator Rotation = FRotator::ZeroRotator;
	/** AAshenLookDevRig viewpoint name (AAshenLookDevRig::GetViewpointNames). */
	FString LookDevName;
};

/**
 * Behaviour probe expectations for a creature station ("probe" in the manifest; every key required). With -ReviewProbe
 * the hub samples every spawned enemy for DurationSec after READY and logs one REVIEW_PROBE line (UAshenReviewSubsystem).
 */
struct ASHENWORLD_API FAshenReviewProbe
{
	double DurationSec = 10.0;        // duration_s, 3-60
	int32 MinCreatures = 1;           // min_creatures, 0-32: fewer live enemies at the first sample fails (0: a no-enemy station, e.g. player movement)
	double MinMovedCm = 300.0;        // min_moved_cm: each creature's peak 2D displacement from where it was first seen
	double EngageCm = 250.0;          // engage_cm: each creature gets this close to the player (casters: their RangedCastMaxCm) or starts an attack
	int32 MinAttacks = 1;             // min_attacks: attacks started (melee, gap-closer, ranged) summed over creatures
	double FloorToleranceCm = 20.0;   // floor_tolerance_cm: |capsule bottom - floor trace| while walking
	double MaxPitchDeg = 35.0;        // max_pitch_deg: mesh pitch/roll
	double MinHeadHeightCm = 50.0;    // min_head_height_cm: head bone above the floor trace
	int32 MinSoundEvents = 0;         // min_sound_events: creature vocal + footstep events played through UAshenAudioSubsystem
	                                  // ("Creature.*" telemetry labels); > 0 also needs at least one vocal and one step (0 = not checked)
	double CreatureRadiusCm = 0.0;    // creature_radius_cm: probe only enemies this close to the player (same floor, in sight) at the
	                                  // first sample (0 = every enemy; a whole dungeon would otherwise count rooms the player never entered)
	double MaxBodyPitchDeg = 80.0;    // max_body_pitch_deg: pelvis->head lean from vertical (0 upright, 90 horizontal, >90 head below pelvis)
	// Pack behaviour, sampled only on aggroed creatures that are not attacking, staggered, knocked down or casting:
	double MinSpacingMedianCm = 0.0;  // min_spacing_median_cm: median nearest-neighbour distance (0 = not checked)
	double CrowdRadiusCm = 80.0;      // crowd_radius_cm: two creatures closer than this are "crowded"
	int32 MaxCrowded = 32;            // max_crowded: 90th percentile over samples of how many creatures are crowded
	double MaxIdleSec = 60.0;         // max_idle_s: longest time one creature stands still (< 25 cm/s)
	double MinFacingMedianDeg = 0.0;  // min_facing_median_deg: median |yaw error to the player| (0 = not checked; perfect facing = 0)
	// Player start, measured once at the first sample (right after the station's spawner placed the player):
	double SpawnMaxSlopeDeg = 90.0;   // spawn_max_slope_deg: floor slope under the player (90 = not checked)
	double SpawnMinEnemyCm = 0.0;     // spawn_min_enemy_cm: distance to the nearest living enemy, any room (0 = not checked)
};

struct ASHENWORLD_API FAshenReviewStation
{
	FString Id;
	FString Title;
	/** /Game package path of the map, e.g. /Game/Maps/L_CombatTestRoom. */
	FString Map;
	FString LookDevPreset;
	FAshenReviewViewpoint Viewpoint;
	bool bHasSpawner = false;
	FAshenReviewSpawner Spawner;
	bool bHasProbe = false;
	FAshenReviewProbe Probe;
	TArray<FString> JudgeOnly;
	TArray<FString> KnownBroken;
	FString Notes;
};

struct ASHENWORLD_API FAshenReviewManifest
{
	FString Build;
	TArray<FAshenReviewStation> Stations;
};

namespace AshenReview
{
	constexpr int32 MaxStations = 9;

	/** <ProjectConfigDir>/Review/review_manifest.json (staged as UFS in a packaged build). */
	ASHENWORLD_API FString GetManifestPath();

	/** Strict parse: unknown keys, wrong types, missing required fields and 0 or >9 stations are errors. */
	ASHENWORLD_API bool ParseManifestJson(const FString& Json, FAshenReviewManifest& Out, TArray<FString>& OutErrors);

	ASHENWORLD_API bool LoadManifestFile(const FString& Path, FAshenReviewManifest& Out, TArray<FString>& OutErrors);

	/**
	 * Resolves Spawner on GameModeClass: name on the allow-list, a UFUNCTION exists, every parameter is int32 or bool
	 * (no out params) and the arg count matches. Returns the function or nullptr with OutError set.
	 */
	ASHENWORLD_API UFunction* ResolveSpawner(const UClass* GameModeClass, const FAshenReviewSpawner& Spawner,
		const TArray<FString>& AllowList, FString& OutError);

	/** ResolveSpawner, then ProcessEvent on Target. A bool return value of false counts as failure. */
	ASHENWORLD_API bool CallSpawner(UObject* Target, const FAshenReviewSpawner& Spawner,
		const TArray<FString>& AllowList, FString& OutError);
}
