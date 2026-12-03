// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "AshenCombatComponent.h"
#include "AshenDuelWaveDataAsset.h"
#include "GameFramework/Character.h"
#include "AshenEnemyCharacter.generated.h"

class UAbilitySystemComponent;
class UAnimSequence;
class UAshenAnimInstance;
class UAshenAttributeSet;
class UAshenCombatComponent;
class UMaterialInstanceDynamic;
class USkeletalMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * Milestone 1 Combat Gauntlet Enemy Archetype #1: Humanoid Gothic Swordsman.
 * Driven by GAS (UAshenAttributeSet), shared UAshenCombatComponent (directional
 * Slash/Thrust/Overhead, Shield Block, Parry/Clash, Kick Guard-Break), 10 60 FPS
 * Skeletal Animations, directional hit-reacts, Posture Break riposte window,
 * and lethal Physics Asset Ragdoll + clean Head/Sword-Arm Dismemberment!
 */
UCLASS()
class ASHENCOMBAT_API AAshenEnemyCharacter : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	AAshenEnemyCharacter();

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override { return AbilitySystemComponent; }
	UAshenAttributeSet* GetAttributeSet() const { return AttributeSet; }
	UAshenCombatComponent* GetCombatComponent() const { return CombatComponent; }

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	/** Display name rendered above enemy in the Combat Gauntlet HUD. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Identity")
	FString EnemyDisplayName = TEXT("IRON GAUNTLET SWORDSMAN");

	/** True when currently in a lethal ragdoll / defeated state. */
	bool IsDefeated() const { return bIsDefeated; }

	/** Cleanly resets/respawns this duelist at its original arena transform for another round. */
	void RespawnForNewDuel();

	/** Applies wave stats, weapon cadence/damage scaling, scale, helm visibility, armor tint & AI config. */
	void ApplyWaveConfig(const FAshenDuelWaveConfig& Config, int32 WaveNumber);
	bool HasWaveConfig() const { return bHasWaveConfig; }
	const FAshenDuelWaveConfig& GetWaveConfig() const { return ActiveWaveConfig; }
	int32 GetActiveWaveNumber() const { return ActiveWaveNumber; }

	FTransform GetInitialSpawnTransform() const { return InitialSpawnTransform; }
	USkeletalMeshComponent* GetHelmMeshComp() const { return HelmMeshComp; }
	USkeletalMeshComponent* GetCuirassMeshComp() const { return CuirassMeshComp; }
	USkeletalMeshComponent* GetArmsMeshComp() const { return ArmsMeshComp; }
	USkeletalMeshComponent* GetGreavesMeshComp() const { return GreavesMeshComp; }
	bool IsUsingModularArmor() const { return bUsingModularArmor; }
	int32 GetSpawnedDebrisCount() const;
	FName GetLastSeveredBone() const { return LastSeveredBone; }

protected:
	void SetupEnemyWeaponProfiles();
	void LoadEnemyAssets();
	bool SetupModularSlot(USkeletalMeshComponent* SlotComp, const TCHAR* PackagePath, const TCHAR* ObjectPath);
	void ApplyMaterialTintToMesh(UMeshComponent* MeshComp, const FLinearColor& ArmorTint, const FLinearColor& TrimTint, bool bEnableTint);
	void ApplyStoredWaveConfig();
	UAshenAnimInstance* EnsureEnemyAnimInstance();
	void HandleCombatPhaseChanged(EAshenCombatPhase NewPhase, EAshenAttackVector AttackVector);
	void HandleReceivedHit(const FAshenMeleeHitInfo& HitInfo, EAshenHitOutcome Outcome);
	void TriggerLethalRagdollAndDismember(const FAshenMeleeHitInfo& HitInfo);
	void SpawnSeveredPhysicsChunk(UStaticMesh* ChunkMesh, const FTransform& WorldXform, const FVector& Impulse);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GAS")
	TObjectPtr<UAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY()
	TObjectPtr<UAshenAttributeSet> AttributeSet;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat")
	TObjectPtr<UAshenCombatComponent> CombatComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Visuals")
	TObjectPtr<USkeletalMeshComponent> HelmMeshComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Visuals")
	TObjectPtr<USkeletalMeshComponent> CuirassMeshComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Visuals")
	TObjectPtr<USkeletalMeshComponent> ArmsMeshComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Visuals")
	TObjectPtr<USkeletalMeshComponent> GreavesMeshComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Visuals")
	TObjectPtr<UStaticMeshComponent> WeaponMeshComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Visuals")
	TObjectPtr<UStaticMeshComponent> ShieldMeshComp;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> CachedWaveMIDs;

	// --- Loaded 60 FPS Enemy Animations ---
	UPROPERTY() TObjectPtr<UAnimSequence> AnimIdleGuard;
	UPROPERTY() TObjectPtr<UAnimSequence> AnimWalkCombat;
	UPROPERTY() TObjectPtr<UAnimSequence> AnimSlashRight;
	UPROPERTY() TObjectPtr<UAnimSequence> AnimSlashLeft;
	UPROPERTY() TObjectPtr<UAnimSequence> AnimOverhead;
	UPROPERTY() TObjectPtr<UAnimSequence> AnimThrust;
	UPROPERTY() TObjectPtr<UAnimSequence> AnimBlock;
	UPROPERTY() TObjectPtr<UAnimSequence> AnimHitFlinchLeft;
	UPROPERTY() TObjectPtr<UAnimSequence> AnimHitFlinchRight;
	UPROPERTY() TObjectPtr<UAnimSequence> AnimPostureBreak;

	UPROPERTY() TObjectPtr<UStaticMesh> SeveredHelmMesh;
	UPROPERTY() TObjectPtr<UStaticMesh> SeveredArmRMesh;

	UPROPERTY(Transient)
	TArray<TWeakObjectPtr<AActor>> SpawnedDebrisActors;

	FTransform BaseSpawnTransform;
	FTransform InitialSpawnTransform;
	FAshenDuelWaveConfig ActiveWaveConfig;
	int32 ActiveWaveNumber = 1;
	bool bHasWaveConfig = false;
	bool bUsingModularArmor = false;
	bool bIsDefeated = false;
	bool bPlayingLocomotionWalk = false;
	float FlinchTimer = 0.f;
	FName LastSeveredBone = NAME_None;
};
