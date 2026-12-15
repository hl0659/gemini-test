// Copyright Ashen Spire. All Rights Reserved.

#include "AshenEnemyVisualProfile.h"

const TCHAR* UAshenEnemyVisualProfile::GoblinFloor1Path = TEXT("/Game/Data/AI/VP_Ashen_Goblin_Floor1.VP_Ashen_Goblin_Floor1");
const TCHAR* UAshenEnemyVisualProfile::GoblinShamanPath = TEXT("/Game/Data/AI/VP_Ashen_Goblin_Shaman.VP_Ashen_Goblin_Shaman");

bool UAshenEnemyVisualProfile::Validate(FString& OutError) const
{
	if (SkeletalMesh.IsNull())
	{
		OutError = TEXT("VisualProfile SkeletalMesh must not be null");
		return false;
	}
	if (AnimBlueprintClass.IsNull())
	{
		OutError = TEXT("VisualProfile AnimBlueprintClass must not be null");
		return false;
	}
	if (CapsuleRadiusCm < 15.f || CapsuleHalfHeightCm < 30.f)
	{
		OutError = FString::Printf(TEXT("VisualProfile capsule (R=%.1f, H=%.1f) out of bounds"), CapsuleRadiusCm, CapsuleHalfHeightCm);
		return false;
	}
	if (AttackMontages.Num() == 0)
	{
		OutError = TEXT("VisualProfile must bind at least one AttackMontage");
		return false;
	}
	if (!HeadAccessoryMesh.IsNull() && HeadAccessorySocketName.IsNone())
	{
		OutError = TEXT("VisualProfile HeadAccessoryMesh requires a non-None HeadAccessorySocketName");
		return false;
	}
	OutError.Empty();
	return true;
}

FPrimaryAssetId UAshenEnemyVisualProfile::GetPrimaryAssetId() const
{
	return FPrimaryAssetId(TEXT("EnemyVisualProfile"), GetFName());
}
