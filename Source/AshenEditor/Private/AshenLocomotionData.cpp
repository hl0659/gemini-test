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
	const TSharedPtr<FJsonObject>* Ref = nullptr;
	double Rally = 0.0;
	if (Root->TryGetObjectField(TEXT("ai_speed_reference"), Ref) && (*Ref)->TryGetNumberField(TEXT("rally_move_speed_multiplier"), Rally))
	{
		Out.RallyMoveSpeedMultiplier = static_cast<float>(Rally);
	}
	return Out.Specs.Num() > 0;
}
