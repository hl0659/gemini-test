// Copyright Ashen Spire. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "CoreMinimal.h"
#include "AshenLookDevRig.h"
#include "AshenReviewManifest.h"
#include "AshenReviewSubsystem.h"
#include "AshenTestRoomGameMode.h"
#include "Dom/JsonObject.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace AshenReviewHubTestHelpers
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter;

	TSet<FString> LoadLookDevPresetIds()
	{
		TSet<FString> Ids;
		FString Json;
		TSharedPtr<FJsonObject> Root;
		if (FFileHelper::LoadFileToString(Json, *AAshenLookDevRig::GetDefaultPresetsFilePath())
			&& FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) && Root.IsValid())
		{
			const TArray<TSharedPtr<FJsonValue>>* Presets = nullptr;
			if (Root->TryGetArrayField(TEXT("presets"), Presets) && Presets)
			{
				for (const TSharedPtr<FJsonValue>& V : *Presets)
				{
					FString Id;
					if (V.IsValid() && V->Type == EJson::Object && V->AsObject()->TryGetStringField(TEXT("preset_id"), Id)) { Ids.Add(Id); }
				}
			}
		}
		return Ids;
	}

	/** GameMode class saved in the map's WorldSettings (loads the map package without starting a world). */
	UClass* LoadMapGameModeClass(const FString& MapPackage)
	{
		const FString ObjectPath = MapPackage + TEXT(".") + FPackageName::GetShortName(MapPackage);
		UWorld* World = LoadObject<UWorld>(nullptr, *ObjectPath);
		const AWorldSettings* WS = (World && World->PersistentLevel) ? World->PersistentLevel->GetWorldSettings(false) : nullptr;
		return (WS && WS->DefaultGameMode) ? WS->DefaultGameMode.Get() : nullptr;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenReviewHubManifestTest,
	"AshenWorld.ReviewHub.SampleManifestStationsAndAllowList",
	AshenReviewHubTestHelpers::TestFlags)

bool FAshenReviewHubManifestTest::RunTest(const FString& Parameters)
{
	using namespace AshenReviewHubTestHelpers;
	const UAshenReviewSubsystem* Config = GetDefault<UAshenReviewSubsystem>();
	const TArray<FString>& Allow = Config->AllowedSpawners;
	TestTrue(TEXT("AllowedSpawners is configured in DefaultGame.ini"), Allow.Num() > 0);
	TestTrue(FString::Printf(TEXT("HubMap %s exists"), *Config->HubMap), !Config->HubMap.IsEmpty() && FPackageName::DoesPackageExist(Config->HubMap));

	// 1. The shipped manifest parses with zero errors and resolves every station.
	FAshenReviewManifest Manifest;
	TArray<FString> Errors;
	const bool bParsed = AshenReview::LoadManifestFile(AshenReview::GetManifestPath(), Manifest, Errors);
	for (const FString& E : Errors) { AddError(TEXT("sample manifest: ") + E); }
	if (!TestTrue(TEXT("sample manifest parses"), bParsed)) { return false; }
	TestTrue(TEXT("1-9 stations"), Manifest.Stations.Num() >= 1 && Manifest.Stations.Num() <= AshenReview::MaxStations);

	const TSet<FString> PresetIds = LoadLookDevPresetIds();
	int32 SpawnersResolved = 0;
	for (const FAshenReviewStation& S : Manifest.Stations)
	{
		const FString Where = FString::Printf(TEXT("station '%s'"), *S.Id);
		TestTrue(Where + TEXT(" map exists: ") + S.Map, FPackageName::DoesPackageExist(S.Map));
		TestFalse(Where + TEXT(" map is not the hub"), S.Map.Equals(Config->HubMap, ESearchCase::IgnoreCase));
		TestTrue(Where + TEXT(" has Judge ONLY lines"), S.JudgeOnly.Num() > 0);
		if (!S.LookDevPreset.IsEmpty())
		{
			TestTrue(Where + TEXT(" lookdev preset exists: ") + S.LookDevPreset, PresetIds.Contains(S.LookDevPreset));
		}
		if (S.Viewpoint.Kind == FAshenReviewViewpoint::EKind::LookDev)
		{
			TestTrue(Where + TEXT(" lookdev viewpoint exists: ") + S.Viewpoint.LookDevName,
				AAshenLookDevRig::FindViewpointIndexByName(S.Viewpoint.LookDevName) != INDEX_NONE);
		}
		if (S.bHasSpawner)
		{
			UClass* GameModeClass = LoadMapGameModeClass(S.Map);
			FString Err;
			const UFunction* Fn = AshenReview::ResolveSpawner(GameModeClass, S.Spawner, Allow, Err);
			TestNotNull(Where + TEXT(" spawner resolves on the map's GameMode: ") + Err, Fn);
			SpawnersResolved += Fn ? 1 : 0;
		}
	}
	TestTrue(TEXT("sample exercises at least one spawner"), SpawnersResolved > 0);

	// 2. A spawner name that is not on the allow-list is rejected even though the UFUNCTION exists.
	UClass* TestRoom = AAshenTestRoomGameMode::StaticClass();
	FString Err;
	FAshenReviewSpawner ResetRoom{ TEXT("ResetTestRoom"), {} };
	TestNotNull(TEXT("ResetTestRoom is a real UFUNCTION"), TestRoom->FindFunctionByName(TEXT("ResetTestRoom")));
	TestNull(TEXT("ResetTestRoom (not allow-listed) is rejected"), AshenReview::ResolveSpawner(TestRoom, ResetRoom, Allow, Err));
	TestTrue(TEXT("rejection names the allow-list"), Err.Contains(TEXT("allow-list")));

	FAshenReviewSpawner Pack{ TEXT("StartLiveGoblinPack"), { 8, 1337 } };
	TestNull(TEXT("an empty allow-list rejects everything"), AshenReview::ResolveSpawner(TestRoom, Pack, TArray<FString>(), Err));
	TestNotNull(TEXT("StartLiveGoblinPack(8,1337) resolves"), AshenReview::ResolveSpawner(TestRoom, Pack, Allow, Err));
	FAshenReviewSpawner PackWrongArgs{ TEXT("StartLiveGoblinPack"), { 8 } };
	TestNull(TEXT("wrong arg count is rejected"), AshenReview::ResolveSpawner(TestRoom, PackWrongArgs, Allow, Err));
	TestFalse(TEXT("CallSpawner on a null GameMode fails"), AshenReview::CallSpawner(nullptr, Pack, Allow, Err));

	// 3. The strict parser rejects what the CI validator rejects.
	auto ParseFails = [this](const TCHAR* What, const FString& Json, const TCHAR* Needle)
	{
		FAshenReviewManifest M;
		TArray<FString> E;
		const bool bOk = AshenReview::ParseManifestJson(Json, M, E);
		TestFalse(FString::Printf(TEXT("parser rejects %s"), What), bOk);
		TestTrue(FString::Printf(TEXT("%s error mentions '%s' (got: %s)"), What, Needle, *FString::Join(E, TEXT(" | "))),
			E.ContainsByPredicate([Needle](const FString& S) { return S.Contains(Needle); }));
	};
	const FString Station = TEXT("{\"id\":\"a\",\"title\":\"A\",\"map\":\"/Game/Maps/L_CombatTestRoom\",\"judge_only\":[\"x\"],\"known_broken\":[]}");
	ParseFails(TEXT("an unknown station key"),
		TEXT("{\"schema_version\":1,\"stations\":[{\"id\":\"a\",\"title\":\"A\",\"map\":\"/Game/Maps/L_CombatTestRoom\",\"judge_only\":[\"x\"],\"known_broken\":[],\"camera\":1}]}"),
		TEXT("unknown key 'camera'"));
	ParseFails(TEXT("zero stations"), TEXT("{\"schema_version\":1,\"stations\":[]}"), TEXT("0 stations"));
	TArray<FString> Ten;
	for (int32 i = 0; i < 10; ++i) { Ten.Add(Station.Replace(TEXT("\"id\":\"a\""), *FString::Printf(TEXT("\"id\":\"s%d\""), i))); }
	ParseFails(TEXT("ten stations"), FString::Printf(TEXT("{\"schema_version\":1,\"stations\":[%s]}"), *FString::Join(Ten, TEXT(","))), TEXT("10 stations"));
	ParseFails(TEXT("non-integer spawner args"),
		TEXT("{\"schema_version\":1,\"stations\":[{\"id\":\"a\",\"title\":\"A\",\"map\":\"/Game/Maps/L_CombatTestRoom\",\"judge_only\":[\"x\"],\"known_broken\":[],\"spawner\":{\"function\":\"StartLiveGoblinPack\",\"args\":[8.5]}}]}"),
		TEXT("list of integers"));

	// 4. Behaviour probe expectations (same planted defects as tools/test_review_manifest.py).
	int32 Probed = 0;
	for (const FAshenReviewStation& S : Manifest.Stations) { Probed += S.bHasProbe ? 1 : 0; }
	TestTrue(TEXT("sample probes the two creature stations"), Probed >= 2);
	const FString GoodProbe = TEXT("\"duration_s\":10,\"min_creatures\":8,\"min_moved_cm\":300,\"engage_cm\":450,\"min_attacks\":1,")
		TEXT("\"floor_tolerance_cm\":20,\"max_pitch_deg\":35,\"min_head_height_cm\":50,\"min_sound_events\":0,")
		TEXT("\"creature_radius_cm\":0,\"max_body_pitch_deg\":75,\"min_spacing_median_cm\":120,\"crowd_radius_cm\":80,")
		TEXT("\"max_crowded\":2,\"max_idle_s\":2,\"min_facing_median_deg\":10,\"spawn_max_slope_deg\":5,\"spawn_min_enemy_cm\":800");
	auto WithProbe = [](const FString& ProbeBody)
	{
		return FString::Printf(TEXT("{\"schema_version\":1,\"stations\":[{\"id\":\"a\",\"title\":\"A\",\"map\":\"/Game/Maps/L_CreatureArena\",")
			TEXT("\"judge_only\":[\"x\"],\"known_broken\":[],\"probe\":%s}]}"), *ProbeBody);
	};
	{
		FAshenReviewManifest M;
		TArray<FString> E;
		TestTrue(TEXT("a full probe parses"), AshenReview::ParseManifestJson(WithProbe(TEXT("{") + GoodProbe + TEXT("}")), M, E));
		TestTrue(TEXT("probe values land in the struct"), M.Stations.Num() == 1 && M.Stations[0].bHasProbe
			&& M.Stations[0].Probe.MinCreatures == 8 && FMath::IsNearlyEqual(M.Stations[0].Probe.EngageCm, 450.0) && M.Stations[0].Probe.MinSoundEvents == 0
			&& M.Stations[0].Probe.MaxCrowded == 2 && FMath::IsNearlyEqual(M.Stations[0].Probe.MinSpacingMedianCm, 120.0)
			&& FMath::IsNearlyEqual(M.Stations[0].Probe.MaxIdleSec, 2.0) && FMath::IsNearlyEqual(M.Stations[0].Probe.MinFacingMedianDeg, 10.0)
			&& FMath::IsNearlyEqual(M.Stations[0].Probe.SpawnMaxSlopeDeg, 5.0) && FMath::IsNearlyEqual(M.Stations[0].Probe.SpawnMinEnemyCm, 800.0));
	}
	ParseFails(TEXT("a probe that is not an object"), WithProbe(TEXT("5")), TEXT("'probe' must be an object"));
	ParseFails(TEXT("an unknown probe key"), WithProbe(TEXT("{") + GoodProbe + TEXT(",\"min_fps\":30}")), TEXT("unknown key 'min_fps'"));
	ParseFails(TEXT("a missing probe key"), WithProbe(TEXT("{") + GoodProbe.Replace(TEXT("\"min_moved_cm\":300,"), TEXT("")) + TEXT("}")),
		TEXT("'min_moved_cm' must be a number from 0 to 5000"));
	ParseFails(TEXT("a too-short probe"), WithProbe(TEXT("{") + GoodProbe.Replace(TEXT("\"duration_s\":10"), TEXT("\"duration_s\":1")) + TEXT("}")),
		TEXT("'duration_s' must be a number from 3 to 60"));
	ParseFails(TEXT("a fractional creature count"), WithProbe(TEXT("{") + GoodProbe.Replace(TEXT("\"min_creatures\":8"), TEXT("\"min_creatures\":2.5")) + TEXT("}")),
		TEXT("'min_creatures' must be an integer from 1 to 32"));
	ParseFails(TEXT("an out-of-range pitch"), WithProbe(TEXT("{") + GoodProbe.Replace(TEXT("\"max_pitch_deg\":35"), TEXT("\"max_pitch_deg\":120")) + TEXT("}")),
		TEXT("'max_pitch_deg' must be a number from 1 to 90"));
	ParseFails(TEXT("a fractional crowded count"), WithProbe(TEXT("{") + GoodProbe.Replace(TEXT("\"max_crowded\":2"), TEXT("\"max_crowded\":1.5")) + TEXT("}")),
		TEXT("'max_crowded' must be an integer from 0 to 32"));
	ParseFails(TEXT("a missing facing key"), WithProbe(TEXT("{") + GoodProbe.Replace(TEXT(",\"min_facing_median_deg\":10"), TEXT("")) + TEXT("}")),
		TEXT("'min_facing_median_deg' must be a number from 0 to 90"));
	ParseFails(TEXT("an out-of-range spawn slope"), WithProbe(TEXT("{") + GoodProbe.Replace(TEXT("\"spawn_max_slope_deg\":5"), TEXT("\"spawn_max_slope_deg\":95")) + TEXT("}")),
		TEXT("'spawn_max_slope_deg' must be a number from 0 to 90"));
	ParseFails(TEXT("a missing spawn distance key"), WithProbe(TEXT("{") + GoodProbe.Replace(TEXT(",\"spawn_min_enemy_cm\":800"), TEXT("")) + TEXT("}")),
		TEXT("'spawn_min_enemy_cm' must be a number from 0 to 10000"));
	ParseFails(TEXT("a boolean sound count"), WithProbe(TEXT("{") + GoodProbe.Replace(TEXT("\"min_sound_events\":0"), TEXT("\"min_sound_events\":true")) + TEXT("}")),
		TEXT("'min_sound_events' must be an integer"));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
