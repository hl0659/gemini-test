// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AshenAnimNotifies.h"
#include "Components/ActorComponent.h"
#include "AshenEnemyVisualsComponent.generated.h"

class AAshenEnemyCharacter;
class UAnimMontage;
class UAshenEnemyVisualProfile;
class UMaterialInstanceDynamic;
class UMeshComponent;

/**
 * Visual / asset / montage loading and presentation for AAshenEnemyCharacter: VisualProfile + role asset loaders,
 * Enemy3P AnimBP & montage binding, weapon profile setup, weapon-variant mesh, armor tint MIDs, staff ember light,
 * and pre-aggro / ambush ambient pose loops.
 *
 * The mesh subobjects (WeaponMeshComp, HeadAccessoryMeshComp, RivalHeadMeshComp, PyroCastLight) stay default
 * subobjects on the actor. Montage/timing caches shared with combat code stay on the actor (this component is its
 * friend); only visual-only state (tint MIDs, active ambient loop) lives here.
 */
UCLASS(ClassGroup = (Ashen))
class ASHENCOMBAT_API UAshenEnemyVisualsComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAshenEnemyVisualsComponent();

	void SetupEnemyWeaponProfiles();
	void LoadEnemyAssets();
	void LoadEnemy3PMontagesAndAnimBP();
	bool LoadVisualProfileAssets(const UAshenEnemyVisualProfile* Profile);
	void LoadRoleVisualAssets();
	void ApplyVisualProfileWeaponMesh();
	void ApplyVisualProfileHeadAccessoryMesh();
	void ApplyMaterialTintToMesh(UMeshComponent* MeshComp, const FLinearColor& ArmorTint, const FLinearColor& TrimTint, bool bEnableTint);
	void RefreshStaffEmberLight();

	/** Pre-aggro / ambush ambient pose loops (Goblins). */
	void ApplyPreAggroAmbientPose(int32 PoseSeed, int32 RoomSlotIndex = INDEX_NONE);
	void EnterAmbushCrouchPose(bool bDoorwayFlanker = false, int32 PoseSeed = 0);
	void ClearPreAggroAmbientPose(float BlendOutSec = 0.20f);
	bool HasActiveAmbientPose() const { return ActiveAmbientLoopMontage != nullptr; }

	/** Attack montage / timing / shout queries (backed by the actor's loaded caches). */
	UAnimMontage* GetAttackMontageForVector(EAshenAttackVector Vector) const;
	const FAshenMontagePhaseTimings* GetAttackMontageTimings(EAshenAttackVector Vector) const;
	int32 GetLoadedAttackMontageVariantCount(EAshenAttackVector Vector) const;
	bool PlayBarkShoutMontage();
	void StopFeralRoarMontage(float BlendOutSec = 0.18f);

private:
	AAshenEnemyCharacter* GetEnemyOwner() const;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> CachedTintMIDs;

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveAmbientLoopMontage;
};
