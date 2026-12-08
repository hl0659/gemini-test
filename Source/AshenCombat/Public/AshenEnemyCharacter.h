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
class UAshenEquipmentComponent;
class UMaterialInstanceDynamic;
class UNiagaraSystem;
class UPointLightComponent;
class USkeletalMeshComponent;
class USoundBase;
class UStaticMesh;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EAshenEnemyRole : uint8
{
	RivalSwordsman  UMETA(DisplayName = "Rival Knight"),
	RivalPyromancer UMETA(DisplayName = "Rival Pyromancer"),
	PackSwarmer     UMETA(DisplayName = "Ash Hound (Pack Swarmer)"),
	HeavyBrute      UMETA(DisplayName = "Highland Troll (Heavy Brute)"),
	DungeonMiniBoss UMETA(DisplayName = "Cairn Vault Guardian (Mini-Boss)")
};

UENUM(BlueprintType)
enum class EAshenKnockdownState : uint8
{
	Standing,
	Ragdolling,
	Recovering
};

DECLARE_MULTICAST_DELEGATE_OneParam(FAshenEnemyDefeatedEvent, class AAshenEnemyCharacter* /*DefeatedEnemy*/);

/**
 * Milestone 1 Combat Gauntlet Enemy Archetype #1: Humanoid Gothic Swordsman.
 * Driven by GAS (UAshenAttributeSet), shared UAshenCombatComponent (directional
 * Slash/Thrust/Overhead, Weapon Block, Parry/Clash, Kick Guard-Break), 10 60 FPS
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
	UAshenEquipmentComponent* GetEquipmentComponent() const { return EquipmentComponent; }

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	/** Display name rendered above enemy in the Combat Gauntlet HUD. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Identity")
	FString EnemyDisplayName = TEXT("IRON GAUNTLET SWORDSMAN");

	/** True when currently in a lethal ragdoll / defeated state. */
	bool IsDefeated() const { return bIsDefeated; }

	/** True on non-enemy training/sparring dummies placed in L_CombatTestRoom (filtered out of Gauntlet/AI loops). */
	virtual bool IsTrainingDummy() const { return false; }

	/** Live knockdown ragdoll & get-up recovery state queries. */
	bool IsKnockedDown() const { return KnockdownState != EAshenKnockdownState::Standing; }
	bool IsRagdolling() const { return KnockdownState == EAshenKnockdownState::Ragdolling; }
	EAshenKnockdownState GetKnockdownState() const { return KnockdownState; }
	float GetKnockdownResistanceThreshold() const { return KnockdownResistanceThreshold; }
	bool CanBeKnockedDownBy(const FAshenMeleeHitInfo& HitInfo, float* OutEffectiveThreshold = nullptr, bool bTreatAsPostureBroken = false) const;
	void TriggerKnockdownRagdoll(const FAshenMeleeHitInfo& HitInfo);

	/** Configures this enemy as one of the Floor 1 dungeon roles (Ash Hound, Highland Troll, Vault Guardian, Rival Knight, Rival Pyromancer). */
	UFUNCTION(BlueprintCallable, Category = "Ashen|Enemy")
	void ApplyEnemyRole(EAshenEnemyRole InRole, int32 DifficultyTier = 0, bool bDungeonLOSAggro = true);
	EAshenEnemyRole GetEnemyRole() const { return EnemyRole; }
	int32 GetAshShardReward() const { return AshShardReward; }
	int32 GetAssignedRoomIndex() const { return AssignedRoomIndex; }
	void SetAssignedRoomIndex(int32 InRoomIdx) { AssignedRoomIndex = InRoomIdx; }

	/** Stage 2 Pillar 3: Rival Climber lethal Class Soul-Shard identity & parry-tell queries. */
	bool IsRivalClimber() const { return bIsRivalClimber; }
	FName GetRivalClassShardId() const { return RivalClassShardId; }
	FString GetRivalClassDisplayName() const { return RivalClassDisplayName; }
	bool IsParryTellActive() const { return bParryTellActive; }
	bool IsCastingEmber() const { return EmberCastRemaining > 0.f; }
	bool TriggerRivalEmberCast(AActor* TargetActor);
	UStaticMeshComponent* GetHeadAccessoryMeshComp() const { return HeadAccessoryMeshComp; }
	UStaticMeshComponent* GetWeaponMeshComp() const { return WeaponMeshComp; }

	/** Broadcast once when this enemy enters the defeated state. */
	FAshenEnemyDefeatedEvent OnEnemyDefeated;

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
	USkeletalMeshComponent* GetRivalHeadMeshComp() const { return RivalHeadMeshComp; }
	bool IsUsingModularArmor() const { return bUsingModularArmor; }
	int32 GetSpawnedDebrisCount() const;
	FName GetLastSeveredBone() const { return LastSeveredBone; }

protected:
	void SetupEnemyWeaponProfiles();
	void LoadEnemyAssets();
	void LoadRoleVisualAssets();
	void TriggerParryGlintTell();
	void TickEmberCast(float DeltaTime);
	bool SetupModularSlot(USkeletalMeshComponent* SlotComp, const TCHAR* PackagePath, const TCHAR* ObjectPath);
	void ApplyMaterialTintToMesh(UMeshComponent* MeshComp, const FLinearColor& ArmorTint, const FLinearColor& TrimTint, bool bEnableTint);
	void ApplyStoredWaveConfig();
	UAshenAnimInstance* EnsureEnemyAnimInstance();
	void HandleCombatPhaseChanged(EAshenCombatPhase NewPhase, EAshenAttackVector AttackVector);
	void HandleReceivedHit(const FAshenMeleeHitInfo& HitInfo, EAshenHitOutcome Outcome);
	void TickKnockdownRagdoll(float DeltaTime);
	void BeginKnockdownRecovery();
	void FinishKnockdownRecovery();
	FVector GetRagdollPelvisLocation() const;
	void TriggerLethalRagdollAndDismember(const FAshenMeleeHitInfo& HitInfo);
	void SpawnSeveredPhysicsChunk(UStaticMesh* ChunkMesh, const FTransform& WorldXform, const FVector& Impulse);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GAS")
	TObjectPtr<UAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY()
	TObjectPtr<UAshenAttributeSet> AttributeSet;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat")
	TObjectPtr<UAshenCombatComponent> CombatComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Equipment")
	TObjectPtr<UAshenEquipmentComponent> EquipmentComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Visuals")
	TObjectPtr<USkeletalMeshComponent> HelmMeshComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Visuals")
	TObjectPtr<USkeletalMeshComponent> CuirassMeshComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Visuals")
	TObjectPtr<USkeletalMeshComponent> ArmsMeshComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Visuals")
	TObjectPtr<USkeletalMeshComponent> GreavesMeshComp;

	/** MetaHuman Head mesh synchronized to GetMesh() on humanoid Rival Climbers via SetLeaderPoseComponent. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Visuals")
	TObjectPtr<USkeletalMeshComponent> RivalHeadMeshComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Visuals")
	TObjectPtr<UStaticMeshComponent> WeaponMeshComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Visuals")
	TObjectPtr<UStaticMeshComponent> HeadAccessoryMeshComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Visuals")
	TObjectPtr<UPointLightComponent> PyroCastLight;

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
	UPROPERTY() TObjectPtr<UAnimSequence> AnimCastEmber;

	UPROPERTY() TObjectPtr<UNiagaraSystem> ParryTellNiagaraSystem;
	UPROPERTY() TObjectPtr<USoundBase> RoleWindupSFX;
	UPROPERTY() TObjectPtr<USoundBase> RoleImpactSFX;
	UPROPERTY() TObjectPtr<USoundBase> ParryGlintSFX;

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

	// --- Stage 1 Enemy Role & Live Knockdown Ragdoll Tuning ---
	EAshenEnemyRole EnemyRole = EAshenEnemyRole::RivalSwordsman;
	float BaseMoveSpeed = 300.f;
	float NaturalWalkSpeedCmS = 165.f;
	float KnockdownResistanceThreshold = 460.f;
	bool bHyperArmorAttacks = false;
	bool bUseDungeonLOSAggro = false;
	int32 AshShardReward = 25;
	int32 AssignedRoomIndex = INDEX_NONE;

	// --- Stage 2 Pillar 3: Rival Identity, Parry Tell & Pyromancer Ember Cast ---
	bool bIsRivalClimber = true;
	FName RivalClassShardId = TEXT("Knight");
	FString RivalClassDisplayName = TEXT("KNIGHT");
	float RoleMeshBaseZ = -90.f;
	float RoleMeshBaseYaw = -90.f;
	bool bParryGlintTriggeredThisSwing = false;
	bool bParryTellActive = false;

	float EmberCastRemaining = 0.f;
	bool bEmberProjectileLaunched = false;
	TWeakObjectPtr<AActor> EmberCastTarget;

	EAshenKnockdownState KnockdownState = EAshenKnockdownState::Standing;
	float KnockdownElapsed = 0.f;
	float KnockdownDuration = 1.45f;
	float RecoveryElapsed = 0.f;
	float RecoveryDuration = 0.55f;
};
