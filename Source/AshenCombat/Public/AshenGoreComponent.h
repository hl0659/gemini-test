// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AshenCombatComponent.h"
#include "AshenGoreTypes.h"
#include "Components/ActorComponent.h"
#include "AshenGoreComponent.generated.h"

class AAshenEnemyCharacter;
class UStaticMeshComponent;

/**
 * Live dismemberment, sever evaluation, stump/gib spawning, hidden-bone reapplication and bleed-out for
 * AAshenEnemyCharacter (A3 Branch 2). Server decides severs; the replicated SeveredZoneMask + LastSeverEvent
 * let clients (and late joiners) reproduce the visuals. Owner state is read via AAshenEnemyCharacter (friend).
 */
UCLASS(ClassGroup = (Ashen))
class ASHENCOMBAT_API UAshenGoreComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAshenGoreComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Active profile (set by the owner's visual-profile loader; nullptr when the enemy has no gore). */
	void SetGoreProfile(UAshenGoreProfile* InProfile) { ActiveGoreProfile = InProfile; }
	const UAshenGoreProfile* GetGoreProfile() const { return ActiveGoreProfile; }

	uint16 GetSeveredZoneMask() const { return SeveredZoneMask; }
	bool IsWeaponArmSevered() const { return bWeaponArmSevered; }
	bool IsLegSeveredDowned() const { return bLegSeveredDowned; }
	float GetActiveBleedDps() const { return ActiveBleedDps; }
	int32 GetAttachedStumpCount() const { return AttachedStumpComps.Num(); }
	AAshenSeveredGibActor* GetLastSpawnedGibActor() const { return LastSpawnedGibActor.Get(); }

	bool TrySeverZone(int32 ZoneIndex, const FVector& ImpactPoint, const FVector& ImpulseDir, int32 RandomSeed, const FAshenMeleeHitInfo* OptionalHitInfo = nullptr);
	bool TryEvaluateAndApplyDismemberment(const FAshenMeleeHitInfo& HitInfo, EAshenHitOutcome Outcome);
	void ReapplyHiddenSeveredBones();
	void ClearAllDismembermentVisuals();
	bool IsBoneOrAncestorSevered(FName BoneName) const;
	void TickBleedOut(float DeltaTime);

	/** Per-actor sever RNG seed (owner BeginPlay passes its UniqueID so seeds differ per enemy). */
	void SeedSeverCounter(uint32 OwnerUniqueId);

	/** Clears stumps, severed mask, arm/leg flags, bleed and last gib (owner RespawnForNewDuel). */
	void ResetForRespawn();

protected:
	bool ApplySeveredZoneVisuals(int32 ZoneIndex, const FAshenSeveredImpulseEvent& Evt, bool bSpawnFlyingGibAndBurst = true);

	UFUNCTION()
	void OnRep_SeveredZoneMask();

private:
	AAshenEnemyCharacter* GetEnemyOwner() const;

	UPROPERTY(Transient)
	TObjectPtr<UAshenGoreProfile> ActiveGoreProfile;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> AttachedStumpComps;

	UPROPERTY(Transient)
	TMap<int32, TObjectPtr<UStaticMeshComponent>> ZoneToStumpComp;

	TWeakObjectPtr<AAshenSeveredGibActor> LastSpawnedGibActor;

	UPROPERTY(ReplicatedUsing = OnRep_SeveredZoneMask)
	uint16 SeveredZoneMask = 0;

	UPROPERTY(Replicated)
	FAshenSeveredImpulseEvent LastSeverEvent;

	uint16 AppliedSeveredZoneMask = 0;
	uint8 LastAppliedSeverSequence = 0;
	bool bWeaponArmSevered = false;
	bool bLegSeveredDowned = false;
	float ActiveBleedDps = 0.f;
	float BleedDecalTimer = 0.f;
	int32 SeverSeedCounter = 1337;
	uint8 SeverSequenceCounter = 0;
};
