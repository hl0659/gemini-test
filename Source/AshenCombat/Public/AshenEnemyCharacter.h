// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "AshenAnimNotifies.h"
#include "AshenCombatComponent.h"
#include "AshenEnemyArchetype.h"
#include "AshenEnemyVisualsComponent.h"
#include "AshenGoreComponent.h"
#include "AshenGoreTypes.h"
#include "AshenLootTypes.h"
#include "GameFramework/Character.h"
#include "AshenEnemyCharacter.generated.h"

class UAbilitySystemComponent;
class UAnimMontage;
class UAnimSequence;
class UAshenAnimInstance;
class UAshenAttributeSet;
class UAshenCombatComponent;
class UAshenEnemyAudioComponent;
class UAshenEnemyAnimInstance;
class UAshenEnemyVisualProfile;
class UAshenEquipmentComponent;
class UMaterialInstanceDynamic;
class UMotionWarpingComponent;
class UNiagaraSystem;
class UPointLightComponent;
class USkeletalMeshComponent;
class USoundBase;
class UStaticMesh;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EAshenKnockdownState : uint8
{
	Standing,
	Ragdolling,
	Recovering
};

DECLARE_MULTICAST_DELEGATE_OneParam(FAshenEnemyDefeatedEvent, class AAshenEnemyCharacter* /*DefeatedEnemy*/);

/**
 * Server-authoritative enemy pawn (humanoid Rival Climbers on ABP_Ashen_Enemy3P; legacy Floor-1 monsters until A3/A4).
 * Driven by GAS (UAshenAttributeSet) + shared UAshenCombatComponent; configured solely by a UAshenEnemyArchetype
 * DataAsset (ApplyArchetype / ApplyEnemyRole) and brained by AAshenAIController's ST_Ashen_HumanoidCombat StateTree.
 */
UCLASS()
class ASHENCOMBAT_API AAshenEnemyCharacter : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

	friend class UAshenGoreComponent;
	friend class UAshenEnemyVisualsComponent;

public:
	AAshenEnemyCharacter();

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override { return AbilitySystemComponent; }
	UAshenAttributeSet* GetAttributeSet() const { return AttributeSet; }
	UAshenCombatComponent* GetCombatComponent() const { return CombatComponent; }
	UAshenEquipmentComponent* GetEquipmentComponent() const { return EquipmentComponent; }
	UAshenLootComponent* GetLootComponent() const { return LootComponent; }
	UMotionWarpingComponent* GetMotionWarpingComponent() const { return MotionWarpingComponent; }

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	/** Display name rendered above the enemy in the HUD (from UAshenEnemyArchetype::DisplayName). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Identity")
	FString EnemyDisplayName = TEXT("RIVAL KNIGHT");

	/** True when currently in a lethal ragdoll / defeated state. */
	bool IsDefeated() const { return bIsDefeated; }

	/** Live dismemberment, bleed-out, and physical weapon-drop queries & server entry points (A3 Branch 2). */
	UAshenGoreComponent* GetGoreComponent() const { return GoreComponent; }
	const UAshenGoreProfile* GetGoreProfile() const { return GoreComponent->GetGoreProfile(); }
	uint16 GetSeveredZoneMask() const { return GoreComponent->GetSeveredZoneMask(); }
	bool IsWeaponArmSevered() const { return GoreComponent->IsWeaponArmSevered(); }
	bool IsLegSeveredDowned() const { return GoreComponent->IsLegSeveredDowned(); }
	bool HasDroppedWeapon() const { return bWeaponDropped; }
	float GetActiveBleedDps() const { return GoreComponent->GetActiveBleedDps(); }
	int32 GetAttachedStumpCount() const { return GoreComponent->GetAttachedStumpCount(); }
	AAshenDroppedWeaponPickup* GetLastDroppedWeaponPickup() const { return LastDroppedWeaponPickup.Get(); }
	AAshenSeveredGibActor* GetLastSpawnedGibActor() const { return GoreComponent->GetLastSpawnedGibActor(); }
	bool TrySeverZone(int32 ZoneIndex, const FVector& ImpactPoint, const FVector& ImpulseDir, int32 RandomSeed, const FAshenMeleeHitInfo* OptionalHitInfo = nullptr)
	{
		return GoreComponent->TrySeverZone(ZoneIndex, ImpactPoint, ImpulseDir, RandomSeed, OptionalHitInfo);
	}
	AAshenDroppedWeaponPickup* DropHeldWeaponPhysically(const FVector& HitImpulse = FVector::ZeroVector);

	/** True on non-enemy training/sparring dummies placed in L_CombatTestRoom (filtered out of AI loops). */
	virtual bool IsTrainingDummy() const { return false; }

	/** Live knockdown ragdoll & get-up recovery state queries. */
	bool IsKnockedDown() const { return KnockdownState != EAshenKnockdownState::Standing; }
	bool IsRagdolling() const { return KnockdownState == EAshenKnockdownState::Ragdolling; }
	bool HasHyperArmorAttacks() const { return bHyperArmorAttacks; }
	EAshenKnockdownState GetKnockdownState() const { return KnockdownState; }
	float GetKnockdownResistanceThreshold() const { return KnockdownResistanceThreshold; }
	bool CanBeKnockedDownBy(const FAshenMeleeHitInfo& HitInfo, float* OutEffectiveThreshold = nullptr, bool bTreatAsPostureBroken = false) const;
	void TriggerKnockdownRagdoll(const FAshenMeleeHitInfo& HitInfo);

	/**
	 * Configures this enemy from its role's default on-disk archetype (/Game/Data/AI/DA_Archetype_*):
	 * RivalSwordsman -> Frontliner, RivalPyromancer -> FireballMage, legacy monsters -> their own DataAssets.
	 * Logs an error and leaves the enemy unconfigured if the DataAsset is missing (Rule 6).
	 */
	UFUNCTION(BlueprintCallable, Category = "Ashen|Enemy")
	void ApplyEnemyRole(EAshenEnemyRole InRole, int32 DifficultyTier = 0, bool bDungeonLOSAggro = true);

	/** Sole enemy config entry point: vitals, poise/timing, scaling, visuals, role identity & AI temperament. */
	void ApplyArchetype(const UAshenEnemyArchetype* Archetype, int32 DifficultyTier = 0);
	const UAshenEnemyArchetype* GetArchetype() const { return ActiveArchetype; }
	/** Archetype the brain should use: the applied one, else the role default (lazy-loaded, logged if missing). */
	const UAshenEnemyArchetype* ResolveBrainArchetype();
	/** AI-requested locomotion speed (interpolated in Tick; Chill still applies). */
	void SetAIDesiredMoveSpeed(float SpeedCmPerSec) { DesiredMoveSpeed = FMath::Max(0.f, SpeedCmPerSec); }
	float GetAIDesiredMoveSpeed() const { return DesiredMoveSpeed; }

	/** Unreliable multicast squad bark: sends ONLY the DataTable RowName; clients resolve FText from /Game/Data/AI/DT_AshenSquadBarks. */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastPlaySquadBark(FName BarkRowName);

	/** Unreliable multicast feral pack roar / panic screech (no English HUD subtitles; routed via UAshenAudioSubsystem). */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastPlayFeralRoar(bool bPlayMontage, int32 SoundSeed);

	/** Selects which VisualProfile weapon mesh variant to hold (0 = Primary Cleaver, 1+ = AlternateWeaponMeshes e.g. Shiv). */
	void SetWeaponVariantIndex(int32 InVariantIndex);
	int32 GetWeaponVariantIndex() const { return WeaponVariantIndex; }
	void StopFeralRoarMontage(float BlendOutSec = 0.18f) { VisualsComponent->StopFeralRoarMontage(BlendOutSec); }
	/** Plays a varied pre-aggro ambient loop on dungeon goblins (9-way grounded rest/crouch/hunch/look/looter/thief/blade/guard pool). */
	void ApplyPreAggroAmbientPose(int32 PoseSeed, int32 RoomSlotIndex = INDEX_NONE) { VisualsComponent->ApplyPreAggroAmbientPose(PoseSeed, RoomSlotIndex); }
	/** Puts a Goblin into a doorway-flank crouch/stalker or room-alert waiting stance during choke-point ambush. */
	void EnterAmbushCrouchPose(bool bDoorwayFlanker = false, int32 PoseSeed = 0) { VisualsComponent->EnterAmbushCrouchPose(bDoorwayFlanker, PoseSeed); }
	/** Blends out any active pre-aggro or ambush ambient pose loop when waking into combat. */
	void ClearPreAggroAmbientPose(float BlendOutSec = 0.20f) { VisualsComponent->ClearPreAggroAmbientPose(BlendOutSec); }
	bool HasActiveAmbientPose() const { return VisualsComponent->HasActiveAmbientPose(); }
	int32 GetLoadedAttackMontageVariantCount(EAshenAttackVector Vector) const { return VisualsComponent->GetLoadedAttackMontageVariantCount(Vector); }
	UAshenEnemyVisualsComponent* GetVisualsComponent() const { return VisualsComponent; }
	UAshenEnemyAudioComponent* GetEnemyAudioComponent() const { return EnemyAudioComponent; }
	EAshenEnemyRole GetEnemyRole() const { return EnemyRole; }
	int32 GetAshShardReward() const { return AshShardReward; }
	int32 GetAssignedRoomIndex() const { return AssignedRoomIndex; }
	void SetAssignedRoomIndex(int32 InRoomIdx) { AssignedRoomIndex = InRoomIdx; }

	/** Stage 2 Pillar 3: Rival Climber lethal Class Soul-Shard identity & Ember cast queries. */
	bool IsRivalClimber() const { return bIsRivalClimber; }
	FName GetRivalClassShardId() const { return RivalClassShardId; }
	FString GetRivalClassDisplayName() const { return RivalClassDisplayName; }
	bool IsCastingEmber() const { return EmberCastRemaining > 0.f; }
	bool TriggerRivalEmberCast(AActor* TargetActor, float ExtraWindupSec = 0.f, FGameplayTag SpellTag = FGameplayTag());
	FGameplayTag GetLastEmberSpellTag() const { return ActiveEmberSpellTag; }
	UStaticMeshComponent* GetHeadAccessoryMeshComp() const { return HeadAccessoryMeshComp; }
	UStaticMeshComponent* GetWeaponMeshComp() const { return WeaponMeshComp; }

	/** A4 Goblin Shaman Pack Frenzy buff state & server entry points (replicated to co-op clients). */
	bool IsFrenzied() const { return bIsFrenzied; }
	float GetFrenzyMoveSpeedMultiplier() const { return bIsFrenzied ? FrenzyMoveSpeedMult : 1.f; }
	float GetFrenzyAttackSpeedMultiplier() const { return bIsFrenzied ? FrenzyAttackSpeedMult : 1.f; }
	void ApplyPackFrenzyBuff(float DurationSec, float MoveSpeedMult, float AttackSpeedMult);
	int32 TriggerPackRallyBuff(float RadiusCm, float DurationSec, float MoveSpeedMult, float AttackSpeedMult);
	bool HasRallyableAlliesInRadius(float RadiusCm, int32 MinCount = 2) const;

	/** A2 Enemy 3P AnimBP + Montage + MotionWarping queries. */
	bool IsUsingEnemyAnimBP() const { return bUseEnemyAnimBP; }
	UAshenEnemyAnimInstance* GetEnemy3PAnimInstance() const;
	UAnimMontage* GetAttackMontageForVector(EAshenAttackVector Vector) const { return VisualsComponent->GetAttackMontageForVector(Vector); }
	const FAshenMontagePhaseTimings* GetAttackMontageTimings(EAshenAttackVector Vector) const { return VisualsComponent->GetAttackMontageTimings(Vector); }
	UAnimMontage* GetActiveAttackMontage() const { return ActiveAttackMontage.Get(); }
	UAnimMontage* GetCastEmberMontage() const { return MontageCastEmber; }
	bool PlayBarkShoutMontage() { return VisualsComponent->PlayBarkShoutMontage(); }

	/**
	 * Server: at idle/prowl speed with the target more than the archetype's TurnInPlace.ThresholdDeg off facing, plays the
	 * matching root-motion turn montage (90/180, left/right) and returns true. False (caller keeps its normal facing) when
	 * the archetype has no turn data, the creature is busy (attack, cast, block, montage, knockdown), too fast, or cooling down.
	 */
	bool TryStartTurnInPlace(float TargetYawDeg);
	/** True while a turn-in-place montage plays (AI facing must not fight the root-motion yaw). */
	bool IsTurningInPlace() const;
	EAshenTurnInPlaceChoice GetLastTurnInPlaceChoice() const { return LastTurnInPlaceChoice; }

	/** Plays the turn montage on server and clients (root motion: the server's moves replicate as usual). */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastPlayTurnInPlace(UAnimMontage* Montage);

	/** Cosmetic co-op multicast so simulated proxies play 4-way hit reacts, parry recoil, and guard-break montages (Rule 11). */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastPlayHitReaction(EAshenHitOutcome Outcome, FVector_NetQuantizeNormal FromDir, float PlayRate = 0.95f);

	/** Broadcast once when this enemy enters the defeated state. */
	FAshenEnemyDefeatedEvent OnEnemyDefeated;

	/** Corpse ash-dissolve lifecycle (empty corpses dissolve automatically; lootable corpses dissolve after menu open+close). */
	void BeginAshDissolve(float DelaySec = 0.10f);
	void NotifyLootMenuOpened();
	void NotifyLootMenuClosed();
	bool IsDissolvingIntoAsh() const { return bAshDissolvePending || bAshDissolveStarted; }
	bool HasDissolvedIntoAsh() const { return bAshDissolved; }

	/** Cleanly resets/respawns this enemy at its original transform (re-applies its archetype). */
	void RespawnForNewDuel();

	FTransform GetInitialSpawnTransform() const { return InitialSpawnTransform; }
	USkeletalMeshComponent* GetRivalHeadMeshComp() const { return RivalHeadMeshComp; }

protected:
	// Visual/asset loading lives in UAshenEnemyVisualsComponent; these are thin forwarders for existing call sites.
	void SetupEnemyWeaponProfiles() { VisualsComponent->SetupEnemyWeaponProfiles(); }
	void LoadEnemyAssets() { VisualsComponent->LoadEnemyAssets(); }
	void LoadRoleVisualAssets() { VisualsComponent->LoadRoleVisualAssets(); }
	void TickEmberCast(float DeltaTime);
	void UpdateAttackMotionWarpTarget();
	void ClearAttackMotionWarpTarget();
	void ApplyMaterialTintToMesh(UMeshComponent* MeshComp, const FLinearColor& ArmorTint, const FLinearColor& TrimTint, bool bEnableTint)
	{
		VisualsComponent->ApplyMaterialTintToMesh(MeshComp, ArmorTint, TrimTint, bEnableTint);
	}
	void ApplyStoredArchetype();
	void ApplyRoleIdentity(EAshenEnemyRole InRole, int32 DifficultyTier);
	UAshenAnimInstance* EnsureLegacyMonsterAnimInstance();
	void HandleCombatPhaseChanged(EAshenCombatPhase NewPhase, EAshenAttackVector AttackVector);
	void HandleReceivedHit(const FAshenMeleeHitInfo& HitInfo, EAshenHitOutcome Outcome);
	void PopulateCorpseLoot();
	void ApplyLethalRagdollPhysics(const FVector& KillImpulseDir);
	UFUNCTION()
	void OnRep_IsDefeated();

	UFUNCTION()
	void OnRep_WeaponVariantIndex();

	UFUNCTION()
	void OnRep_WeaponDropped();
	void TickKnockdownRagdoll(float DeltaTime);
	void TickDefeatedCorpse(float DeltaTime);
	void BeginKnockdownRecovery();
	void FinishKnockdownRecovery();
	FVector GetRagdollPelvisLocation() const;
	void TriggerLethalRagdoll(const FAshenMeleeHitInfo& HitInfo);
	UFUNCTION()
	void OnRep_AshDissolveStarted();
	UFUNCTION()
	void OnRep_IsFrenzied();
	void RefreshStaffEmberLight() { VisualsComponent->RefreshStaffEmberLight(); }

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GAS")
	TObjectPtr<UAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY()
	TObjectPtr<UAshenAttributeSet> AttributeSet;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat")
	TObjectPtr<UAshenCombatComponent> CombatComponent;

	/** Live dismemberment / bleed-out component (owns severed-zone replication + stump/gib visuals). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Gore")
	TObjectPtr<UAshenGoreComponent> GoreComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Equipment")
	TObjectPtr<UAshenEquipmentComponent> EquipmentComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Loot")
	TObjectPtr<UAshenLootComponent> LootComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Motion")
	TObjectPtr<UMotionWarpingComponent> MotionWarpingComponent;

	/** MetaHuman Head mesh synchronized to GetMesh() on humanoid Rival Climbers via UAshenMetaHumanHeadAnimInstance. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Visuals")
	TObjectPtr<USkeletalMeshComponent> RivalHeadMeshComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Visuals")
	TObjectPtr<UStaticMeshComponent> WeaponMeshComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Visuals")
	TObjectPtr<UStaticMeshComponent> HeadAccessoryMeshComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Visuals")
	TObjectPtr<UPointLightComponent> PyroCastLight;

	/** Visual/asset/montage loading + presentation component (tint MIDs & ambient pose state live there). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Visuals")
	TObjectPtr<UAshenEnemyVisualsComponent> VisualsComponent;

	/** Creature vocals + footsteps from the VisualProfile's CreatureSounds (UAshenEnemyAudioComponent). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Audio")
	TObjectPtr<UAshenEnemyAudioComponent> EnemyAudioComponent;

	// --- A2 Enemy 3P AnimBP + Montages (humanoid Rival Climbers & Training Dummies) ---
	UPROPERTY() TObjectPtr<UAnimMontage> MontageSlashRight;
	UPROPERTY() TObjectPtr<UAnimMontage> MontageSlashLeft;
	UPROPERTY() TObjectPtr<UAnimMontage> MontageOverhead;
	UPROPERTY() TObjectPtr<UAnimMontage> MontageThrust;
	UPROPERTY() TObjectPtr<UAnimMontage> MontageHeavySlash;
	UPROPERTY() TObjectPtr<UAnimMontage> MontageDashAttack;
	UPROPERTY() TObjectPtr<UAnimMontage> MontageHitFront;
	UPROPERTY() TObjectPtr<UAnimMontage> MontageHitBack;
	UPROPERTY() TObjectPtr<UAnimMontage> MontageHitLeft;
	UPROPERTY() TObjectPtr<UAnimMontage> MontageHitRight;
	UPROPERTY() TObjectPtr<UAnimMontage> MontageParry;
	UPROPERTY() TObjectPtr<UAnimMontage> MontageGroggyStart;
	UPROPERTY() TObjectPtr<UAnimMontage> MontageShout;
	UPROPERTY() TObjectPtr<UAnimMontage> MontageCastEmber;
	UPROPERTY() TObjectPtr<UAnimMontage> MontageRally;

	UPROPERTY(Transient)
	TObjectPtr<UAshenEnemyVisualProfile> ActiveVisualProfile;

	TWeakObjectPtr<AAshenDroppedWeaponPickup> LastDroppedWeaponPickup;

	UPROPERTY(Transient)
	TMap<EAshenAttackVector, TObjectPtr<UAnimMontage>> ProfileAttackMontages;

	/** Strong GC root for all primary and variant attack montages loaded from ActiveVisualProfile. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UAnimMontage>> LoadedVisualProfileMontages;

	TMap<EAshenAttackVector, TArray<TObjectPtr<UAnimMontage>>> ProfileAttackMontageVariants;
	TMap<TObjectPtr<UAnimMontage>, FAshenMontagePhaseTimings> MontagePhaseTimingsByAsset;
	UPROPERTY(Transient)
	TObjectPtr<USoundBase> CachedFeralRoarSFX;

	UPROPERTY(ReplicatedUsing = OnRep_WeaponVariantIndex)
	int32 WeaponVariantIndex = 0;

	TMap<EAshenAttackVector, FAshenMontagePhaseTimings> AttackMontageTimings;
	TWeakObjectPtr<UAnimMontage> ActiveAttackMontage;
	EAshenAttackVector ActiveMontageVector = EAshenAttackVector::None;
	FVector WindupStartLocation = FVector::ZeroVector;
	float BasePhaseMontageRate = 1.f;
	bool bWasChilledDuringMontage = false;
	bool bUseEnemyAnimBP = false;

	// --- Legacy Monster-Only Sequences (Ash Hound / Highland Troll / Vault Guardian until A3/A4) ---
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

	UPROPERTY() TObjectPtr<USoundBase> RoleWindupSFX;
	UPROPERTY() TObjectPtr<USoundBase> RoleImpactSFX;
	/** Heavy melee swing whoosh (Highland Troll maul); played at the Active phase. Null = none. */
	UPROPERTY() TObjectPtr<USoundBase> RoleSwingSFX;

	FTransform BaseSpawnTransform;
	FTransform InitialSpawnTransform;

	/** Applied archetype (sole config source). */
	UPROPERTY(Transient)
	TObjectPtr<UAshenEnemyArchetype> ActiveArchetype;

	/** Role-default archetype resolved for the brain when no archetype was applied (bare-spawned test pawns). */
	UPROPERTY(Transient)
	TObjectPtr<UAshenEnemyArchetype> BrainDefaultArchetype;

	int32 ActiveDifficultyTier = 0;

	UPROPERTY(ReplicatedUsing = OnRep_IsDefeated)
	bool bIsDefeated = false;

	UPROPERTY(ReplicatedUsing = OnRep_AshDissolveStarted)
	bool bAshDissolveStarted = false;

	bool bAshDissolvePending = false;
	bool bAshDissolved = false;
	bool bRagdollPutToSleep = false;
	bool bWasLootMenuInspected = false;
	int32 ActiveLootViewers = 0;
	float DefeatedAgeSec = 0.f;
	float AshDissolveDelayRemaining = 0.f;
	float AshDissolveElapsed = 0.f;
	FVector DissolveStartMeshScale = FVector::OneVector;
	FVector DissolveStartMeshRelLoc = FVector::ZeroVector;

	UPROPERTY(ReplicatedUsing = OnRep_WeaponDropped)
	bool bWeaponDropped = false;

	bool bPlayingLocomotionWalk = false;
	float FlinchTimer = 0.f;

	// --- Stage 1 Enemy Role & Live Knockdown Ragdoll Tuning ---
	EAshenEnemyRole EnemyRole = EAshenEnemyRole::RivalSwordsman;
	float DesiredMoveSpeed = 300.f;
	float NaturalWalkSpeedCmS = 165.f;
	float KnockdownResistanceThreshold = 460.f;
	bool bHyperArmorAttacks = false;
	bool bUseDungeonLOSAggro = false;
	int32 AshShardReward = 25;
	int32 AssignedRoomIndex = INDEX_NONE;

	// --- Stage 2 Pillar 3: Rival Identity & Pyromancer Ember Cast ---
	bool bIsRivalClimber = true;
	FName RivalClassShardId = TEXT("Knight");
	FString RivalClassDisplayName = TEXT("KNIGHT");
	float RoleMeshBaseZ = -90.f;
	float RoleMeshBaseYaw = -90.f;

	float EmberCastRemaining = 0.f;
	float ActiveCastDurationSec = 1.18f;
	float ActiveCastReleaseRemainingSec = 0.56f;
	bool bEmberProjectileLaunched = false;
	FGameplayTag ActiveEmberSpellTag;
	TWeakObjectPtr<AActor> EmberCastTarget;
	TWeakObjectPtr<UAnimMontage> ActiveCastMontage;

	UPROPERTY(ReplicatedUsing = OnRep_IsFrenzied)
	bool bIsFrenzied = false;
	float FrenzyRemainingSec = 0.f;
	UPROPERTY(Replicated)
	float FrenzyMoveSpeedMult = 1.f;
	UPROPERTY(Replicated)
	float FrenzyAttackSpeedMult = 1.f;

	TWeakObjectPtr<UAnimMontage> ActiveTurnMontage;
	float TurnInPlaceCooldownRemaining = 0.f;
	EAshenTurnInPlaceChoice LastTurnInPlaceChoice = EAshenTurnInPlaceChoice::None;

	EAshenKnockdownState KnockdownState = EAshenKnockdownState::Standing;
	float KnockdownElapsed = 0.f;
	float KnockdownDuration = 1.45f;
	float RecoveryElapsed = 0.f;
	float RecoveryDuration = 0.55f;
};
