// Copyright Ashen Spire. All Rights Reserved.

#include "AshenReviewManifest.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Class.h"
#include "UObject/UnrealType.h"

namespace
{
	const TSet<FString>& TopKeys()
	{
		static const TSet<FString> K = { TEXT("schema_version"), TEXT("build"), TEXT("stations") };
		return K;
	}

	const TSet<FString>& StationKeys()
	{
		static const TSet<FString> K = { TEXT("id"), TEXT("title"), TEXT("map"), TEXT("lookdev_preset"), TEXT("viewpoint"),
			TEXT("spawner"), TEXT("probe"), TEXT("judge_only"), TEXT("known_broken"), TEXT("notes") };
		return K;
	}

	void CheckKeys(const FJsonObject& Obj, const TSet<FString>& Allowed, const FString& Where, TArray<FString>& Errors)
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : Obj.Values)
		{
			if (!Allowed.Contains(Pair.Key))
			{
				Errors.Add(FString::Printf(TEXT("%s: unknown key '%s'"), *Where, *Pair.Key));
			}
		}
	}

	bool ReadString(const FJsonObject& Obj, const TCHAR* Key, bool bRequired, FString& Out, const FString& Where, TArray<FString>& Errors)
	{
		const TSharedPtr<FJsonValue> V = Obj.TryGetField(Key);
		if (!V.IsValid())
		{
			if (bRequired) { Errors.Add(FString::Printf(TEXT("%s: missing '%s'"), *Where, Key)); }
			return false;
		}
		if (V->Type != EJson::String || V->AsString().TrimStartAndEnd().IsEmpty())
		{
			Errors.Add(FString::Printf(TEXT("%s: '%s' must be a non-empty string"), *Where, Key));
			return false;
		}
		Out = V->AsString();
		return true;
	}

	void ReadLines(const FJsonObject& Obj, const TCHAR* Key, bool bNonEmpty, TArray<FString>& Out, const FString& Where, TArray<FString>& Errors)
	{
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		if (!Obj.TryGetArrayField(Key, Arr) || !Arr)
		{
			Errors.Add(FString::Printf(TEXT("%s: '%s' must be a list of strings"), *Where, Key));
			return;
		}
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			if (!V.IsValid() || V->Type != EJson::String || V->AsString().TrimStartAndEnd().IsEmpty())
			{
				Errors.Add(FString::Printf(TEXT("%s: '%s' entries must be non-empty strings"), *Where, Key));
				return;
			}
			Out.Add(V->AsString());
		}
		if (bNonEmpty && Out.Num() == 0)
		{
			Errors.Add(FString::Printf(TEXT("%s: '%s' needs at least one line"), *Where, Key));
		}
	}

	bool ReadVector3(const FJsonObject& Obj, const TCHAR* Key, double Out[3], const FString& Where, TArray<FString>& Errors)
	{
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		if (!Obj.TryGetArrayField(Key, Arr) || !Arr || Arr->Num() != 3)
		{
			Errors.Add(FString::Printf(TEXT("%s: '%s' must be a list of 3 numbers"), *Where, Key));
			return false;
		}
		for (int32 i = 0; i < 3; ++i)
		{
			if (!(*Arr)[i].IsValid() || (*Arr)[i]->Type != EJson::Number)
			{
				Errors.Add(FString::Printf(TEXT("%s: '%s' must be a list of 3 numbers"), *Where, Key));
				return false;
			}
			Out[i] = (*Arr)[i]->AsNumber();
		}
		return true;
	}

	void ParseViewpoint(const FJsonObject& Obj, FAshenReviewViewpoint& Out, const FString& Where, TArray<FString>& Errors)
	{
		static const TSet<FString> Keys = { TEXT("lookdev"), TEXT("location"), TEXT("rotation") };
		CheckKeys(Obj, Keys, Where, Errors);
		const bool bLookDev = Obj.HasField(TEXT("lookdev"));
		const bool bTransform = Obj.HasField(TEXT("location")) || Obj.HasField(TEXT("rotation"));
		if (bLookDev == bTransform)
		{
			Errors.Add(FString::Printf(TEXT("%s: give either 'lookdev' or 'location'+'rotation'"), *Where));
			return;
		}
		if (bLookDev)
		{
			if (ReadString(Obj, TEXT("lookdev"), true, Out.LookDevName, Where, Errors)) { Out.Kind = FAshenReviewViewpoint::EKind::LookDev; }
			return;
		}
		double L[3], R[3];
		if (ReadVector3(Obj, TEXT("location"), L, Where, Errors) && ReadVector3(Obj, TEXT("rotation"), R, Where, Errors))
		{
			Out.Kind = FAshenReviewViewpoint::EKind::Transform;
			Out.Location = FVector(L[0], L[1], L[2]);
			Out.Rotation = FRotator(R[0], R[1], R[2]);  // pitch, yaw, roll
		}
	}

	void ParseSpawner(const FJsonObject& Obj, FAshenReviewSpawner& Out, const FString& Where, TArray<FString>& Errors)
	{
		static const TSet<FString> Keys = { TEXT("function"), TEXT("args") };
		CheckKeys(Obj, Keys, Where, Errors);
		ReadString(Obj, TEXT("function"), true, Out.Function, Where, Errors);
		if (!Obj.HasField(TEXT("args"))) { return; }
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		if (!Obj.TryGetArrayField(TEXT("args"), Arr) || !Arr)
		{
			Errors.Add(FString::Printf(TEXT("%s: 'args' must be a list of integers"), *Where));
			return;
		}
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const double D = (V.IsValid() && V->Type == EJson::Number) ? V->AsNumber() : 0.5;
			if (FMath::Frac(D) != 0.0 || D < MIN_int32 || D > MAX_int32)
			{
				Errors.Add(FString::Printf(TEXT("%s: 'args' must be a list of integers"), *Where));
				return;
			}
			Out.Args.Add(static_cast<int32>(D));
		}
	}

	/** Required number in [Min, Max] (integer when bInt). Same keys, ranges and messages as tools/review_manifest.py. */
	bool ReadProbeNumber(const FJsonObject& Obj, const TCHAR* Key, double Min, double Max, bool bInt, double& Out,
		const FString& Where, TArray<FString>& Errors)
	{
		const TSharedPtr<FJsonValue> V = Obj.TryGetField(Key);
		const double D = (V.IsValid() && V->Type == EJson::Number) ? V->AsNumber() : 0.0;
		if (!V.IsValid() || V->Type != EJson::Number || (bInt && FMath::Frac(D) != 0.0) || D < Min || D > Max)
		{
			Errors.Add(FString::Printf(TEXT("%s: '%s' must be %s from %g to %g"), *Where, Key, bInt ? TEXT("an integer") : TEXT("a number"), Min, Max));
			return false;
		}
		Out = D;
		return true;
	}

	void ParseProbe(const FJsonObject& Obj, FAshenReviewProbe& Out, const FString& Where, TArray<FString>& Errors)
	{
		static const TSet<FString> Keys = { TEXT("duration_s"), TEXT("min_creatures"), TEXT("min_moved_cm"), TEXT("engage_cm"),
			TEXT("min_attacks"), TEXT("floor_tolerance_cm"), TEXT("max_pitch_deg"), TEXT("min_head_height_cm"), TEXT("min_sound_events"),
			TEXT("creature_radius_cm"), TEXT("max_body_pitch_deg"), TEXT("min_spacing_median_cm"), TEXT("crowd_radius_cm"), TEXT("max_crowded"),
			TEXT("max_idle_s"), TEXT("min_facing_median_deg"), TEXT("spawn_max_slope_deg"), TEXT("spawn_min_enemy_cm") };
		CheckKeys(Obj, Keys, Where, Errors);
		double D = 0.0;
		if (ReadProbeNumber(Obj, TEXT("duration_s"), 3.0, 60.0, false, D, Where, Errors)) { Out.DurationSec = D; }
		if (ReadProbeNumber(Obj, TEXT("min_creatures"), 1.0, 32.0, true, D, Where, Errors)) { Out.MinCreatures = static_cast<int32>(D); }
		if (ReadProbeNumber(Obj, TEXT("min_moved_cm"), 0.0, 5000.0, false, D, Where, Errors)) { Out.MinMovedCm = D; }
		if (ReadProbeNumber(Obj, TEXT("engage_cm"), 50.0, 3000.0, false, D, Where, Errors)) { Out.EngageCm = D; }
		if (ReadProbeNumber(Obj, TEXT("min_attacks"), 0.0, 1000.0, true, D, Where, Errors)) { Out.MinAttacks = static_cast<int32>(D); }
		if (ReadProbeNumber(Obj, TEXT("floor_tolerance_cm"), 1.0, 200.0, false, D, Where, Errors)) { Out.FloorToleranceCm = D; }
		if (ReadProbeNumber(Obj, TEXT("max_pitch_deg"), 1.0, 90.0, false, D, Where, Errors)) { Out.MaxPitchDeg = D; }
		if (ReadProbeNumber(Obj, TEXT("min_head_height_cm"), 0.0, 500.0, false, D, Where, Errors)) { Out.MinHeadHeightCm = D; }
		if (ReadProbeNumber(Obj, TEXT("min_sound_events"), 0.0, 10000.0, true, D, Where, Errors)) { Out.MinSoundEvents = static_cast<int32>(D); }
		if (ReadProbeNumber(Obj, TEXT("creature_radius_cm"), 0.0, 10000.0, false, D, Where, Errors)) { Out.CreatureRadiusCm = D; }
		if (ReadProbeNumber(Obj, TEXT("max_body_pitch_deg"), 1.0, 180.0, false, D, Where, Errors)) { Out.MaxBodyPitchDeg = D; }
		if (ReadProbeNumber(Obj, TEXT("min_spacing_median_cm"), 0.0, 1000.0, false, D, Where, Errors)) { Out.MinSpacingMedianCm = D; }
		if (ReadProbeNumber(Obj, TEXT("crowd_radius_cm"), 0.0, 500.0, false, D, Where, Errors)) { Out.CrowdRadiusCm = D; }
		if (ReadProbeNumber(Obj, TEXT("max_crowded"), 0.0, 32.0, true, D, Where, Errors)) { Out.MaxCrowded = static_cast<int32>(D); }
		if (ReadProbeNumber(Obj, TEXT("max_idle_s"), 0.5, 60.0, false, D, Where, Errors)) { Out.MaxIdleSec = D; }
		if (ReadProbeNumber(Obj, TEXT("min_facing_median_deg"), 0.0, 90.0, false, D, Where, Errors)) { Out.MinFacingMedianDeg = D; }
		if (ReadProbeNumber(Obj, TEXT("spawn_max_slope_deg"), 0.0, 90.0, false, D, Where, Errors)) { Out.SpawnMaxSlopeDeg = D; }
		if (ReadProbeNumber(Obj, TEXT("spawn_min_enemy_cm"), 0.0, 10000.0, false, D, Where, Errors)) { Out.SpawnMinEnemyCm = D; }
	}
}

FString AshenReview::GetManifestPath()
{
	return FPaths::Combine(FPaths::ProjectConfigDir(), TEXT("Review"), TEXT("review_manifest.json"));
}

bool AshenReview::ParseManifestJson(const FString& Json, FAshenReviewManifest& Out, TArray<FString>& OutErrors)
{
	const int32 ErrorsBefore = OutErrors.Num();
	Out = FAshenReviewManifest();
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		OutErrors.Add(TEXT("manifest: not a JSON object"));
		return false;
	}
	CheckKeys(*Root, TopKeys(), TEXT("manifest"), OutErrors);
	double Schema = 0.0;
	if (!Root->TryGetNumberField(TEXT("schema_version"), Schema) || Schema != 1.0)
	{
		OutErrors.Add(TEXT("manifest: 'schema_version' must be 1"));
	}
	if (Root->HasField(TEXT("build")))
	{
		ReadString(*Root, TEXT("build"), false, Out.Build, TEXT("manifest"), OutErrors);
	}

	const TArray<TSharedPtr<FJsonValue>>* Stations = nullptr;
	if (!Root->TryGetArrayField(TEXT("stations"), Stations) || !Stations)
	{
		OutErrors.Add(TEXT("manifest: 'stations' must be a list"));
		return false;
	}
	if (Stations->Num() < 1 || Stations->Num() > MaxStations)
	{
		OutErrors.Add(FString::Printf(TEXT("manifest: %d stations; keys 1-9 allow 1 to %d"), Stations->Num(), MaxStations));
	}

	TSet<FString> SeenIds;
	for (int32 i = 0; i < Stations->Num(); ++i)
	{
		const FString Where = FString::Printf(TEXT("station %d"), i + 1);
		const TSharedPtr<FJsonValue>& V = (*Stations)[i];
		if (!V.IsValid() || V->Type != EJson::Object)
		{
			OutErrors.Add(Where + TEXT(": must be an object"));
			continue;
		}
		const FJsonObject& S = *V->AsObject();
		CheckKeys(S, StationKeys(), Where, OutErrors);
		FAshenReviewStation St;
		if (ReadString(S, TEXT("id"), true, St.Id, Where, OutErrors))
		{
			bool bIdOk = true;
			for (const TCHAR C : St.Id) { bIdOk &= (FChar::IsLower(C) || FChar::IsDigit(C) || C == TEXT('_') || C == TEXT('-')); }
			if (!bIdOk) { OutErrors.Add(Where + TEXT(": 'id' may hold only a-z, 0-9, _ and -")); }
			if (SeenIds.Contains(St.Id)) { OutErrors.Add(FString::Printf(TEXT("%s: duplicate id '%s'"), *Where, *St.Id)); }
			SeenIds.Add(St.Id);
		}
		ReadString(S, TEXT("title"), true, St.Title, Where, OutErrors);
		if (ReadString(S, TEXT("map"), true, St.Map, Where, OutErrors) && !St.Map.StartsWith(TEXT("/Game/")))
		{
			OutErrors.Add(FString::Printf(TEXT("%s: 'map' must be a /Game/ package path, got '%s'"), *Where, *St.Map));
		}
		if (S.HasField(TEXT("lookdev_preset"))) { ReadString(S, TEXT("lookdev_preset"), true, St.LookDevPreset, Where, OutErrors); }
		if (S.HasField(TEXT("notes"))) { ReadString(S, TEXT("notes"), true, St.Notes, Where, OutErrors); }
		if (S.HasField(TEXT("viewpoint")))
		{
			const TSharedPtr<FJsonObject>* VP = nullptr;
			if (S.TryGetObjectField(TEXT("viewpoint"), VP) && VP && VP->IsValid()) { ParseViewpoint(**VP, St.Viewpoint, Where + TEXT(" viewpoint"), OutErrors); }
			else { OutErrors.Add(Where + TEXT(": 'viewpoint' must be an object")); }
		}
		if (S.HasField(TEXT("spawner")))
		{
			const TSharedPtr<FJsonObject>* SP = nullptr;
			if (S.TryGetObjectField(TEXT("spawner"), SP) && SP && SP->IsValid())
			{
				St.bHasSpawner = true;
				ParseSpawner(**SP, St.Spawner, Where + TEXT(" spawner"), OutErrors);
			}
			else { OutErrors.Add(Where + TEXT(": 'spawner' must be an object")); }
		}
		if (S.HasField(TEXT("probe")))
		{
			const TSharedPtr<FJsonObject>* PR = nullptr;
			if (S.TryGetObjectField(TEXT("probe"), PR) && PR && PR->IsValid())
			{
				St.bHasProbe = true;
				ParseProbe(**PR, St.Probe, Where + TEXT(" probe"), OutErrors);
			}
			else { OutErrors.Add(Where + TEXT(": 'probe' must be an object")); }
		}
		ReadLines(S, TEXT("judge_only"), true, St.JudgeOnly, Where, OutErrors);
		ReadLines(S, TEXT("known_broken"), false, St.KnownBroken, Where, OutErrors);
		Out.Stations.Add(MoveTemp(St));
	}
	return OutErrors.Num() == ErrorsBefore;
}

bool AshenReview::LoadManifestFile(const FString& Path, FAshenReviewManifest& Out, TArray<FString>& OutErrors)
{
	FString Json;
	if (!FFileHelper::LoadFileToString(Json, *Path))
	{
		OutErrors.Add(FString::Printf(TEXT("manifest: cannot read %s"), *Path));
		return false;
	}
	return ParseManifestJson(Json, Out, OutErrors);
}

UFunction* AshenReview::ResolveSpawner(const UClass* GameModeClass, const FAshenReviewSpawner& Spawner,
	const TArray<FString>& AllowList, FString& OutError)
{
	if (!AllowList.Contains(Spawner.Function))
	{
		OutError = FString::Printf(TEXT("spawner '%s' is not on the allow-list (AllowedSpawners in Config/DefaultGame.ini)"), *Spawner.Function);
		return nullptr;
	}
	if (!GameModeClass)
	{
		OutError = FString::Printf(TEXT("spawner '%s': the map has no GameMode"), *Spawner.Function);
		return nullptr;
	}
	UFunction* Fn = GameModeClass->FindFunctionByName(FName(*Spawner.Function));
	if (!Fn)
	{
		OutError = FString::Printf(TEXT("spawner '%s' is not a UFUNCTION on %s"), *Spawner.Function, *GameModeClass->GetName());
		return nullptr;
	}
	int32 NumParams = 0;
	for (TFieldIterator<FProperty> It(Fn); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
	{
		if (It->HasAnyPropertyFlags(CPF_ReturnParm)) { continue; }
		if (It->HasAnyPropertyFlags(CPF_OutParm) || !(It->IsA<FIntProperty>() || It->IsA<FBoolProperty>()))
		{
			OutError = FString::Printf(TEXT("spawner '%s': parameter '%s' is not an int32/bool input"), *Spawner.Function, *It->GetName());
			return nullptr;
		}
		++NumParams;
	}
	if (NumParams != Spawner.Args.Num())
	{
		OutError = FString::Printf(TEXT("spawner '%s' takes %d args, manifest gives %d"), *Spawner.Function, NumParams, Spawner.Args.Num());
		return nullptr;
	}
	return Fn;
}

bool AshenReview::CallSpawner(UObject* Target, const FAshenReviewSpawner& Spawner, const TArray<FString>& AllowList, FString& OutError)
{
	UFunction* Fn = ResolveSpawner(Target ? Target->GetClass() : nullptr, Spawner, AllowList, OutError);
	if (!Fn) { return false; }

	TArray<uint8> Params;
	Params.SetNumZeroed(FMath::Max<int32>(Fn->ParmsSize, 1));
	bool bReturnFalse = false;
	int32 ArgIndex = 0;
	for (TFieldIterator<FProperty> It(Fn); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
	{
		It->InitializeValue_InContainer(Params.GetData());
		if (It->HasAnyPropertyFlags(CPF_ReturnParm)) { continue; }
		if (const FIntProperty* IntP = CastField<FIntProperty>(*It)) { IntP->SetPropertyValue_InContainer(Params.GetData(), Spawner.Args[ArgIndex]); }
		else if (const FBoolProperty* BoolP = CastField<FBoolProperty>(*It)) { BoolP->SetPropertyValue_InContainer(Params.GetData(), Spawner.Args[ArgIndex] != 0); }
		++ArgIndex;
	}
	Target->ProcessEvent(Fn, Params.GetData());
	for (TFieldIterator<FProperty> It(Fn); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
	{
		if (It->HasAnyPropertyFlags(CPF_ReturnParm))
		{
			if (const FBoolProperty* Ret = CastField<FBoolProperty>(*It)) { bReturnFalse = !Ret->GetPropertyValue_InContainer(Params.GetData()); }
		}
		It->DestroyValue_InContainer(Params.GetData());
	}
	if (bReturnFalse)
	{
		OutError = FString::Printf(TEXT("spawner '%s' returned false"), *Spawner.Function);
		return false;
	}
	return true;
}
