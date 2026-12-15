// Copyright Ashen Spire. All Rights Reserved.

#include "AshenLocomotionData.h"

#include "AshenEnemyAnimInstance.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY_STATIC(LogAshenLocomotionData, Log, All);

bool AshenLocomotion::LoadLocomotionData(const FString& CreatureId, FLocomotionData& Out)
{
	Out = FLocomotionData();
	const FString JsonPath = FPaths::Combine(FPaths::ProjectConfigDir(), TEXT("Animation"), CreatureId + TEXT("_Locomotion.json"));
	FString Raw;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Raw, *JsonPath)
		|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Raw), Root) || !Root.IsValid())
	{
		UE_LOG(LogAshenLocomotionData, Error, TEXT("Missing or unparsable locomotion data: %s"), *JsonPath);
		return false;
	}
	FString ClipDir;
	const TSharedPtr<FJsonObject>* Clips = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* Samples = nullptr;
	double MaxRate = 0.0;
	if (!Root->TryGetStringField(TEXT("clip_dir"), ClipDir) || !Root->TryGetObjectField(TEXT("clips"), Clips)
		|| !Root->TryGetArrayField(TEXT("samples"), Samples) || !Root->TryGetNumberField(TEXT("max_play_rate"), MaxRate))
	{
		UE_LOG(LogAshenLocomotionData, Error, TEXT("%s: needs clip_dir, clips, samples, max_play_rate"), *JsonPath);
		return false;
	}
	if (MaxRate < 1.0 || MaxRate > UAshenEnemyAnimInstance::MaxAllowedLocoPlayRate)
	{
		UE_LOG(LogAshenLocomotionData, Error, TEXT("%s: max_play_rate %.3f outside [1, %.2f]"), *JsonPath, MaxRate,
			UAshenEnemyAnimInstance::MaxAllowedLocoPlayRate);
		return false;
	}
	Out.MaxPlayRate = static_cast<float>(MaxRate);
	Out.TopSpeedByHeading.Init(0.f, 8);
	for (const TSharedPtr<FJsonValue>& Val : *Samples)
	{
		const TSharedPtr<FJsonObject> Obj = Val.IsValid() ? Val->AsObject() : nullptr;
		FString Clip;
		double Dir = 0.0, Speed = -1.0;
		const TSharedPtr<FJsonObject>* ClipObj = nullptr;
		if (!Obj.IsValid() || !Obj->TryGetStringField(TEXT("clip"), Clip) || !Obj->TryGetNumberField(TEXT("dir_deg"), Dir)
			|| !(*Clips)->TryGetObjectField(Clip, ClipObj) || !(*ClipObj)->TryGetNumberField(TEXT("speed_cm_s"), Speed) || Speed < 0.0)
		{
			UE_LOG(LogAshenLocomotionData, Error, TEXT("%s: bad sample (clip '%s' missing from clips or no speed_cm_s)"), *JsonPath, *Clip);
			return false;
		}
		const float Heading = FRotator::NormalizeAxis(static_cast<float>(Dir));
		const float Slot = (Heading + 180.f) / 45.f;
		if (!FMath::IsNearlyEqual(Slot, FMath::RoundToFloat(Slot), 1e-3f))
		{
			UE_LOG(LogAshenLocomotionData, Error, TEXT("%s: sample %s dir %.1f is not on the 45 deg ring"), *JsonPath, *Clip, Dir);
			return false;
		}
		const int32 Idx = FMath::RoundToInt32(Slot) % 8;
		Out.TopSpeedByHeading[Idx] = FMath::Max(Out.TopSpeedByHeading[Idx], static_cast<float>(Speed));
		Out.MaxSpeed = FMath::Max(Out.MaxSpeed, static_cast<float>(Speed));
		Out.Specs.Add({ FString::Printf(TEXT("%s/%s"), *ClipDir, *Clip), static_cast<float>(Dir), static_cast<float>(Speed) });
	}
	for (int32 i = 0; i < 8; ++i)
	{
		if (!(Out.TopSpeedByHeading[i] > 0.f))
		{
			UE_LOG(LogAshenLocomotionData, Error, TEXT("%s: no moving sample at heading %d deg"), *JsonPath, -180 + 45 * i);
			return false;
		}
	}
	auto ClipSpeed = [&](const FString& Clip) -> float
	{
		const TSharedPtr<FJsonObject>* C = nullptr;
		double Speed = -1.0;
		return ((*Clips)->TryGetObjectField(Clip, C) && (*C)->TryGetNumberField(TEXT("speed_cm_s"), Speed)) ? static_cast<float>(Speed) : -1.f;
	};
	const TSharedPtr<FJsonObject>* Ref = nullptr;
	if (Root->TryGetObjectField(TEXT("ai_speed_reference"), Ref))
	{
		double Rally = 0.0;
		if ((*Ref)->TryGetNumberField(TEXT("rally_move_speed_multiplier"), Rally))
		{
			Out.RallyMoveSpeedMultiplier = static_cast<float>(Rally);
		}
		FString Prowl, Chase;
		if (!(*Ref)->TryGetStringField(TEXT("prowl"), Prowl) || !(*Ref)->TryGetStringField(TEXT("chase"), Chase))
		{
			UE_LOG(LogAshenLocomotionData, Error, TEXT("%s: ai_speed_reference needs prowl and chase clip names"), *JsonPath);
			return false;
		}
		Out.ProwlSpeed = ClipSpeed(Prowl);
		Out.ChaseSpeed = ClipSpeed(Chase);
		if (!(Out.ProwlSpeed > 0.f) || !(Out.ChaseSpeed >= Out.ProwlSpeed))
		{
			UE_LOG(LogAshenLocomotionData, Error, TEXT("%s: prowl clip %s speed %.1f must be > 0 and <= chase clip %s speed %.1f"),
				*JsonPath, *Prowl, Out.ProwlSpeed, *Chase, Out.ChaseSpeed);
			return false;
		}
	}
	const TSharedPtr<FJsonObject>* Turn = nullptr;
	if (Root->TryGetObjectField(TEXT("turn_in_place"), Turn))
	{
		FTurnInPlaceSpec& T = Out.TurnInPlace;
		const TSharedPtr<FJsonObject>* TurnClips = nullptr;
		double Th = 0.0, Big = 0.0, Frac = 0.0, Cool = 0.0, BIn = 0.0, BOut = 0.0;
		static const TCHAR* Keys[4] = { TEXT("left_90"), TEXT("right_90"), TEXT("left_180"), TEXT("right_180") };
		bool bOk = (*Turn)->TryGetNumberField(TEXT("threshold_deg"), Th) && (*Turn)->TryGetNumberField(TEXT("use_180_above_deg"), Big)
			&& (*Turn)->TryGetNumberField(TEXT("max_speed_frac_of_prowl"), Frac) && (*Turn)->TryGetNumberField(TEXT("cooldown_s"), Cool)
			&& (*Turn)->TryGetNumberField(TEXT("blend_in_s"), BIn) && (*Turn)->TryGetNumberField(TEXT("blend_out_s"), BOut)
			&& (*Turn)->TryGetStringField(TEXT("montage_dir"), T.MontageDir) && (*Turn)->TryGetObjectField(TEXT("clips"), TurnClips);
		for (int32 i = 0; bOk && i < 4; ++i)
		{
			FString Name;
			bOk = (*TurnClips)->TryGetStringField(Keys[i], Name) && !Name.IsEmpty();
			T.Clips[i] = FString::Printf(TEXT("%s/%s"), *ClipDir, *Name);
		}
		bOk = bOk && Th > 0.0 && Th < Big && Big < 180.0 && Frac > 0.0 && Cool >= 0.0 && BIn >= 0.0 && BOut >= 0.0 && Out.ProwlSpeed > 0.f;
		if (!bOk)
		{
			UE_LOG(LogAshenLocomotionData, Error, TEXT("%s: turn_in_place needs threshold_deg < use_180_above_deg < 180, max_speed_frac_of_prowl > 0, cooldown_s, blend_in_s, blend_out_s, montage_dir, clips.{left_90,right_90,left_180,right_180} and an ai_speed_reference"), *JsonPath);
			return false;
		}
		T.bPresent = true;
		T.ThresholdDeg = static_cast<float>(Th);
		T.Use180AboveDeg = static_cast<float>(Big);
		T.MaxSpeedFracOfProwl = static_cast<float>(Frac);
		T.CooldownSec = static_cast<float>(Cool);
		T.BlendInSec = static_cast<float>(BIn);
		T.BlendOutSec = static_cast<float>(BOut);
	}
	return Out.Specs.Num() > 0;
}

FString AshenLocomotion::TurnMontagePackage(const FTurnInPlaceSpec& Spec, int32 ClipIndex)
{
	const FString Clip = FPaths::GetBaseFilename(Spec.Clips[FMath::Clamp(ClipIndex, 0, 3)]);
	return FString::Printf(TEXT("%s/AM_%s"), *Spec.MontageDir, Clip.StartsWith(TEXT("A_")) ? *Clip.RightChop(2) : *Clip);
}
