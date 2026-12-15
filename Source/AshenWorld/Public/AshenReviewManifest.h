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
