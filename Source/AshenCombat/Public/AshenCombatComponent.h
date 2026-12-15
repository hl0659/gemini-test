// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WeaponDataAsset.h"
#include "AshenCombatAudioConfig.h"
#include "AshenCombatComponent.generated.h"

class UAbilitySystemComponent;
class UAshenAttributeSet;
class UCurveFloat;
class UNiagaraSystem;
class USoundBase;

UENUM(BlueprintType)
enum class EAshenCombatPhase : uint8
{
	Idle      UMETA(DisplayName = "Idle"),
	Windup    UMETA(DisplayName = "Windup"),
	Active    UMETA(DisplayName = "Active"),
	Recovery  UMETA(DisplayName = "Recovery"),
	Blocking  UMETA(DisplayName = "Blocking"),
	Staggered UMETA(DisplayName = "Staggered")
};

UENUM(BlueprintType)
enum class EAshenHitOutcome : uint8
{
	CleanHit,
	Blocked,
	Parried,
	Clashed,
	GuardBroken,
	RiposteHit,
	LethalHit
};

USTRUCT(BlueprintType)
struct FAshenMeleeHitInfo
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<AActor> Attacker = nullptr;

	UPROPERTY()
	TObjectPtr<UAshenCombatComponent> AttackerCombat = nullptr;

	EAshenAttackVector AttackVector = EAshenAttackVector::None;
	FName ComboNodeId = NAME_None;
	float BaseDamage = 0.f;
	float PostureDamage = 0.f;
	float ArmorPierceRatio = 0.65f;
	float StaggerImpulse = 160.f;
	float KnockdownForce = 0.f;
	float HitstopSeconds = 0.05f;
	bool bIsHeavy = false;
	bool bBreaksGuard = false;
	/** Ignores a held Block (spells, scripted finishers). No melee combo node sets this. */
	bool bUnblockable = false;
	bool bIsMagical = false;
	bool bCanKnockdownRagdoll = false;
	FVector HitLocation = FVector::ZeroVector;
	FVector SwingDirection = FVector::ForwardVector;
	FName HitBoneName = NAME_None;
};

DECLARE_MULTICAST_DELEGATE_ThreeParams(FAshenHitImpactEvent, AActor* /*HitActor*/, const FHitResult& /*HitResult*/, bool /*bHeavy*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FAshenCombatActionEvent, EAshenCombatPhase /*NewPhase*/, EAshenAttackVector /*AttackVector*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FAshenReceivedHitEvent, const FAshenMeleeHitInfo& /*HitInfo*/, EAshenHitOutcome /*Outcome*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FAshenPoiseTriggeredSignature, AActor* /*LastAttacker*/);

/** Lightweight server-replicated combat phase/attack state so co-op simulated proxies drive synced montages. */
USTRUCT(BlueprintType)
struct ASHENCOMBAT_API FAshenReplicatedAttackState
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Net")
	EAshenCombatPhase Phase = EAshenCombatPhase::Idle;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Net")
	EAshenAttackVector AttackVector = EAshenAttackVector::None;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Net")
	FName ComboNodeId = NAME_None;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Net")
	float ServerPhaseStartTime = 0.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Net")
	float PhaseDuration = 0.f;

	/** Monotonic counter (1..255) incremented on every phase transition so repeated identical vectors replicate cleanly. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Net")
	uint8 SequenceId = 0;

	/** Monotonic swing counter incremented on Windup entry so server and clients pick identical attack montage variants. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Net")
	uint8 AttackSwingIndex = 0;

	/** True when Staggered phase represents a Riposte-vulnerable break (parry or posture break). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Net")
	bool bPostureBroken = false;

	/** True when Staggered phase was caused by a Timed Parry (standing deflected recoil, NOT kneeling posture break). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Net")
	bool bParriedStagger = false;
};

/** Headless-checkable combat timing counters (Milestone A1 telemetry). Reset by ResetCombatState(). */
USTRUCT(BlueprintType)
struct FAshenCombatTelemetry
{
	GENERATED_BODY()

	/** Attacks that reached Windup. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Telemetry")
	int32 AttacksStarted = 0;

	/** Seconds from parry-tell start to Active on the most recent swing (-1 = no tell this swing). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Telemetry")
	float LastTellToActiveSeconds = -1.f;

	/** Smallest tell-to-Active lead seen since reset (-1 = none yet). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Telemetry")
	float MinTellToActiveSeconds = -1.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Telemetry")
	int32 FlinchesTaken = 0;

	/** Longest flinch chain: flinches in a row with no attack/block started and no hit shrugged off in between. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Telemetry")
	int32 MaxConsecutiveFlinches = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Telemetry")
	int32 HitsAbsorbedByPoise = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Telemetry")
	int32 PoiseTriggers = 0;
};

/**
 * Core Melee Combat state machine supporting:
 * - Data-driven Vermintide-style Branching Weapon Combo Graphs (LMB Tap Light, LMB Hold Heavy,
 *   RMB Block / Timed Parry, RMB+LMB Push -> Push-Attack, Block-Cancel, Dodge-Step)
 * - Legacy direct AttackVector calls for Enemy AI wave duelists
 * - Bidirectional Timed Parry, Steel Clash, Weapon Block, Guard-Break, Riposte & Lethal Hits
 * - Functional combat foley SFX hooks
 */
UCLASS(ClassGroup = (AshenCombat), meta = (BlueprintSpawnableComponent))
class ASHENCOMBAT_API UAshenCombatComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAshenCombatComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	void InitializeCombat(UAbilitySystemComponent* InASC, UAshenAttributeSet* InAttributes);

	// --- Vermintide Flow Combat Input Actions ---
	// Co-op routing (docs/COOP_NET_CONTRACT.md): the player-input entry points below run the state machine directly where
	// the owner has authority (Standalone / ListenServer host / server-side AI). On an autonomous NM_Client they only forward
	// to the matching Server* RPC (no local prediction, so no double execution); the server's ReplicatedAttackState drives the
	// owner's animation. Simulated proxies ignore them.
	/** Unified LMB Pressed: enters Light combo (promotes to Heavy if held), or fires a Push if Blocking. */
	void RequestAttackPressed();
	/** Unified LMB Released: commits Light tap or releases charged Heavy / stops Push-Attack follow-up. */
	void RequestAttackReleased();

	UFUNCTION(Server, Reliable)
	void ServerRequestAttackPressed();
	UFUNCTION(Server, Reliable)
	void ServerRequestAttackReleased();
	UFUNCTION(Server, Reliable)
	void ServerStartBlock();
	UFUNCTION(Server, Reliable)
	void ServerStopBlock();
	UFUNCTION(Server, Reliable)
	void ServerRequestPushOrBash();
	/** Direction is client-supplied: the server rejects non-finite values, flattens Z and re-normalizes (zero = backstep). */
	UFUNCTION(Server, Reliable)
	void ServerRequestDodgeStep(FVector_NetQuantizeNormal WorldDirection);

	/**
	 * Cosmetic impact cue (blood / sparks / impact SFX) fanned out from the server to every relevant client (and the
	 * ListenServer host / Standalone player locally). Unreliable on purpose: a dropped cue is a missed spark, never a desync.
	 * Dedicated servers skip playback.
	 */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastPlayCombatImpactFX(FAshenImpactCueNet Cue);

	/** Sanitizes a client-supplied dodge direction (finite, flat, unit length; zero stays zero). Exposed for tests. */
	static FVector SanitizeDodgeDirection(const FVector& InDirection);

	/**
	 * True when Attacker and Target are both non-rival enemies (goblin packmates). The one ally test for enemy damage:
	 * melee sweeps skip pack allies, and enemy AoE splash uses it for its ally multiplier/knockdown data. Rival Climbers
	 * are neutral, not packmates, so they are never pack allies.
	 */
	static bool IsPackAlly(const AActor* Attacker, const AActor* Target);

	/** Explicit deterministic combo actions (useful for binds & automated testing). */
	bool RequestLightAttack();
	bool RequestHeavyAttack();
	bool RequestPushOrBash();
	bool RequestPushAttack();

	/** Direct vector attack entry (used by Enemy AI duelists and legacy tests). */
	void RequestAttackVector(EAshenAttackVector Vector);

	void StartBlock();
	void StopBlock();
	bool RequestFeint();
	bool RequestDodgeStep(const FVector& WorldDirection);

	// --- Bidirectional Combat Resolution ---
	EAshenHitOutcome ReceiveMeleeHit(const FAshenMeleeHitInfo& HitInfo);
	void TriggerStagger(float DurationSeconds, bool bPostureBroken, const FString& EventBanner, bool bFromParry = false);
	void SetDead(bool bInDead);
	void SetDisarmed(bool bInDisarmed);
	bool IsDisarmed() const { return bIsDisarmed; }
	void ResetCombatState();
	/** Cleanly cancels any active melee windup/recovery/block so an active GAS skill can take priority. */
	void ForceCancelActionForSkill();
	/** Inflicts Combat.State.Chilled (40% move slow, 25% swing slow) for DurationSeconds. */
	void ApplyChill(float DurationSeconds);
	void ApplyHitstop(float Duration);
	void RecordCombatEvent(const FString& Text);

	// --- Combat State Queries ---
	EAshenCombatPhase GetPhase() const { return CurrentPhase; }
	EAshenAttackVector GetCurrentAttack() const { return CurrentAttack; }
	EAshenAttackVector GetQueuedAttack() const { return QueuedAttack; }
	int32 GetCurrentComboNodeIndex() const { return CurrentComboNodeIndex; }
	int32 GetLastCompletedNodeIndex() const { return LastCompletedNodeIndex; }
	const FAshenComboNode* GetActiveComboNode() const;
	FName GetCurrentComboNodeId() const;
	FString GetCurrentComboDisplayName() const;
	bool IsUsingComboGraphAttack() const { return bUsingComboGraphAttack; }
	bool IsPushAttackActive() const;
	float GetPhaseAlpha() const;
	float GetPhaseDuration() const { return PhaseDuration; }
	float GetPhaseElapsed() const { return PhaseElapsed; }
	const FAshenReplicatedAttackState& GetReplicatedAttackState() const { return ReplicatedAttackState; }
	uint8 GetReplicatedAttackSwingIndex() const { return ReplicatedAttackState.AttackSwingIndex; }
	/** When true, attack translation comes from CMC montage root motion + MotionWarping (disables LaunchCharacter lunges). */
	void SetUseMontageRootMotion(bool bInUseMontageRootMotion) { bUseMontageRootMotion = bInUseMontageRootMotion; }
	bool IsUsingMontageRootMotion() const { return bUseMontageRootMotion; }
	float GetHeavyChargeAlpha() const { return HeavyChargeAlpha; }
	bool IsHeavyAttack() const { return bIsHeavyAttack; }
	bool IsInParryWindow() const { return bInParryWindow; }
	bool IsBlocking() const { return CurrentPhase == EAshenCombatPhase::Blocking; }
	bool IsStaggered() const { return CurrentPhase == EAshenCombatPhase::Staggered; }
	bool IsKicking() const { return CurrentAttack == EAshenAttackVector::Kick && (CurrentPhase == EAshenCombatPhase::Windup || CurrentPhase == EAshenCombatPhase::Active || CurrentPhase == EAshenCombatPhase::Recovery); }
	/** True when RequestAttackVector(Vector) can start immediately or queue cleanly without being dropped. */
	bool CanAcceptAttackVector(EAshenAttackVector Vector) const;
	/** True when owner has at least the minimum stamina required to begin an attack (shared with BeginAttack). */
	bool HasMinimumAttackStamina() const;
	/** Computes STR-scaled knockdown force for KickProfile (docs/DECISIONS.md). */
	float ComputeKickKnockdownForce() const;
	bool IsPostureBroken() const { return CurrentPhase == EAshenCombatPhase::Staggered && bIsPostureBrokenStagger; }
	/** True when staggered specifically by a Timed Parry (standing deflected stagger, not dropping to knees). */
	bool IsParriedStagger() const { return CurrentPhase == EAshenCombatPhase::Staggered && bIsParriedStagger; }
	/** True when posture-broken via guard/posture depletion (drops to knees into Groggy loop). */
	bool IsKneelingPostureBreak() const { return IsPostureBroken() && !bIsParriedStagger; }
	bool IsChilled() const { return ChillTimeRemaining > 0.f; }
	float GetChillTimeRemaining() const { return ChillTimeRemaining; }
	bool IsDead() const { return bIsDead; }
	bool IsInHitstop() const { return HitstopTimer > 0.f; }
	bool IsInParryableTell() const;
	float GetWindupRemaining() const { return CurrentPhase == EAshenCombatPhase::Windup ? FMath::Max(0.f, PhaseDuration - PhaseElapsed) : 0.f; }

	/** Effective windup after the single attack-speed scaling, floored so TellLeadSeconds always fits. */
	float ComputeWindupDuration(float AuthoredWindupSeconds) const;

	/** Combined attack-speed multiplier (Dexterity, plus Battle Surge when active and allowed for melee). */
	float GetEffectiveAttackSpeedMultiplier(bool bAllowBattleSurge = true) const;

	// --- Battle Surge (server-authoritative meter + timed melee surge, docs/DECISIONS.md) ---
	void ConfigureBattleSurge(bool bEnable, float InMaxMeter = 100.f, float InGainPerEvent = 12.5f, float InDefaultDuration = 6.0f, float InDefaultSpeedBonus = 0.25f);
	bool AddBattleSurgeMeter(float Amount);
	bool TryActivateBattleSurge(float DurationSeconds = -1.f, float SpeedBonus = -1.f);
	bool CanActivateBattleSurge() const;
	bool IsBattleSurgeEnabled() const { return bBattleSurgeEnabled; }
	bool IsBattleSurgeActive() const;
	float GetBattleSurgeMeter() const { return BattleSurgeMeter; }
	float GetBattleSurgeMaxMeter() const { return BattleSurgeMaxMeter; }
	float GetBattleSurgeMeterAlpha() const;
	float GetBattleSurgeTimeRemaining() const;
	float GetBattleSurgeActiveDuration() const { return BattleSurgeActiveDuration; }

	/** Configure honest timing + poise (enemies; player keeps defaults = legacy behaviour). */
	void ConfigureTimingAndPoise(float InTellLeadSeconds, bool bInLightHitsFlinch, int32 InFlinchBudget, float InFlinchWindowSeconds, float InPoiseSeconds);

	/**
	 * One-shot extra windup added to the NEXT BeginAttack (e.g. Director OffScreenExtraWindupSec for off-screen flank attacks).
	 * Consumed by the next attack start; cleared by ResetCombatState.
	 */
	void SetNextAttackExtraWindupSeconds(float ExtraSeconds) { PendingExtraWindupSeconds = FMath::Max(0.f, ExtraSeconds); }
	float GetLastAppliedExtraWindupSeconds() const { return LastAppliedExtraWindupSeconds; }

	int32 GetRecentFlinchCount() const;
	bool HasPoise() const { return PoiseRemaining > 0.f; }
	float GetTellLeadSeconds() const { return TellLeadSeconds; }
	/** True if the most recent ReceiveMeleeHit was shrugged off by poise (no flinch, no knockback). */
	bool WasLastHitAbsorbedByPoise() const { return bLastHitAbsorbedByPoise; }
	const FAshenCombatTelemetry& GetTelemetry() const { return Telemetry; }

	/** Fires when the flinch budget is spent and poise starts (AI uses it for a combo-breaker). */
	FAshenPoiseTriggeredSignature OnPoiseTriggered;
	FString GetLastCombatEventText() const { return LastEventText; }
	float GetLastEventAge() const { return LastEventAge; }

	const UWeaponDataAsset* GetEquippedWeapon() const { return EquippedWeapon; }

	/**
	 * Deterministic, server-safe T2 sweep segment computation. Uses `ActiveNode->SwingPath` when enabled
	 * (aligning the swept ray with the visible camera-space blade tip), else falls back to legacy per-vector yaw/pitch tables.
	 */
	void ComputeActiveSweepSegmentWorld(const FAshenComboNode* ActiveNode, EAshenAttackVector AttackVector, float Alpha,
		const FVector& SweepOrigin, const FRotator& AimRot, float ReachCm,
		FVector& OutBladeStart, FVector& OutBladeTip, FVector& OutWorldDir) const;

	FAshenHitImpactEvent OnHitImpact;
	FAshenCombatActionEvent OnCombatPhaseChanged;
	FAshenReceivedHitEvent OnReceivedHit;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Loadout")
	TSoftObjectPtr<UWeaponDataAsset> DefaultWeaponAsset;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Loadout")
	TObjectPtr<UWeaponDataAsset> EquippedWeapon;

	/** Equips a weapon asset and preloads its audio/VFX caches in world subsystems (zero runtime LoadSynchronous hitches). */
	void SetEquippedWeapon(UWeaponDataAsset* NewWeapon);

	/** Target armor flags for honest impact audio routing (metal clang ONLY when hitting actual metal armor/helm, never flesh/gambeson). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Audio")
	bool bHasMetalArmor = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Audio")
	bool bHasMetalHelm = false;

	/** Returns true if hitting HitBoneName on this combatant strikes metal armor rather than flesh/cloth. */
	bool IsMetalArmorHit(FName HitBoneName) const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Tuning")
	float PostureBreakDurationOverride = 0.f;

	/** Designer-tunable grounded Vermintide 2 stagger-slide physics (Z=0, MOVE_Walking, ~0.75-0.85 goblin body-heights). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Combat|Tuning")
	float PushShoveSpeedCmPerSec = 410.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Combat|Tuning")
	float KickShoveSpeedCmPerSec = 680.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Combat|Tuning")
	float PushStaggerSlideDurationSec = 0.36f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Combat|Tuning")
	float KickStaggerSlideDurationSec = 0.42f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Combat|Tuning")
	float HeavyTargetShoveScale = 0.42f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Combat|Tuning")
	float HeavyTargetKnockdownThreshold = 700.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Combat|Tuning")
	float MinPushReachCm = 195.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Combat|Tuning")
	float MinPushSweepRadiusCm = 42.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Combat|Tuning")
	int32 MinPushCleaveTargets = 8;

	UPROPERTY(Transient)
	TWeakObjectPtr<AActor> CombatTargetActor;

protected:
	bool BeginComboNode(int32 NodeIndex, int32 OriginNodeIndex, bool bAllowHeavyPromotion = false);
	void PromoteWindupToHeavyNode(int32 HeavyNodeIndex);
	void BeginAttack(EAshenAttackVector Vector);
	void TransitionPhase(EAshenCombatPhase NewPhase);
	void SyncCombatTags();
	void PerformActiveBladeSweep();
	void TickRegeneration(float DeltaTime);
	void DispatchPendingSwingWhoosh();
	/** True on an autonomous (locally controlled, non-authority) owner whose input must be forwarded to a Server* RPC. */
	bool ShouldForwardInputToServer() const;
	USceneComponent* ResolveAudioAttachComponent() const;
	bool ApplyGroundedStaggerSlide(ACharacter* TargetChar, const FVector& PushDir2D, float PeakSpeedCmPerSec, float DurationSeconds);

	UPROPERTY(Transient)
	TObjectPtr<UCurveFloat> CachedPushStaggerDecayCurve = nullptr;

	UPROPERTY()
	TObjectPtr<UAbilitySystemComponent> ASC;

	UPROPERTY()
	TObjectPtr<UAshenAttributeSet> Attributes;

	EAshenCombatPhase CurrentPhase = EAshenCombatPhase::Idle;
	EAshenAttackVector CurrentAttack = EAshenAttackVector::None;
	EAshenAttackVector QueuedAttack = EAshenAttackVector::None;

	// Branching Combo Graph State
	int32 CurrentComboNodeIndex = INDEX_NONE;
	int32 LastCompletedNodeIndex = INDEX_NONE;
	int32 PromotionOriginNodeIndex = INDEX_NONE;
	bool bUsingComboGraphAttack = false;
	bool bPendingHeavyPromotion = false;
	bool bBufferedComboAttack = false;
	bool bBufferedComboIsHeavy = false;
	bool bBufferedPushAttack = false;
	float ComboGraceRemaining = 0.f;
	float AttackButtonHoldSeconds = 0.f;
	float BufferedHoldSeconds = 0.f;

	bool bAttackButtonHeld = false;
	bool bBlockButtonHeld = false;
	bool bIsHeavyAttack = false;
	bool bInParryWindow = false;
	bool bIsPostureBrokenStagger = false;
	bool bIsParriedStagger = false;
	bool bIsDead = false;
	bool bIsDisarmed = false;

	float PhaseElapsed = 0.f;
	float PhaseDuration = 0.f;
	float HeavyChargeAlpha = 0.f;
	float ParryWindowRemaining = 0.f;
	float HitstopTimer = 0.f;
	float DodgeCooldownRemaining = 0.f;
	float ChillTimeRemaining = 0.f;
	float TimeSinceStaminaUse = 10.f;
	float TimeSincePostureHit = 10.f;

	FVector PrevSweepTipWorld = FVector::ZeroVector;
	bool bHasPrevSweepTip = false;

	// Peak-blade-speed synced swing whoosh state (per-attack)
	bool bSwingSfxPlayedThisAttack = false;
	float SwingSfxTriggerActiveTime = 0.f;
	uint32 ImpactSeedCounter = 1337u;

	// Strike aim is locked when Active begins so a sidestep during the swing actually dodges it.
	FRotator LockedSweepAim = FRotator::ZeroRotator;
	bool bHasLockedSweepAim = false;

	// --- Honest timing & poise (A1). Defaults = legacy behaviour (player). ---
	float TellLeadSeconds = 0.f;
	float PendingExtraWindupSeconds = 0.f;
	float LastAppliedExtraWindupSeconds = 0.f;
	bool bLightHitsFlinch = true;
	int32 FlinchBudget = 0;
	float FlinchWindowSeconds = 2.0f;
	float PoiseSeconds = 1.2f;
	float PoiseRemaining = 0.f;
	TArray<float> RecentFlinchTimes;
	int32 ConsecutiveFlinches = 0;
	bool bLastHitAbsorbedByPoise = false;
	float TellStartPhaseElapsed = -1.f; // Windup PhaseElapsed when the tell began (phase time, so hitstop doesn't inflate the lead)
	bool bTellStartedThisSwing = false;
	FAshenCombatTelemetry Telemetry;

	void NoteSelfAction();
	bool ConsumeFlinchBudget(AActor* Attacker);

	// --- Battle Surge (replicated end server time avoids per-tick dirty replication) ---
	bool HasCombatAuthority() const;
	float GetCombatServerWorldTimeSeconds() const;

	bool bBattleSurgeEnabled = false;
	bool bWasBattleSurgeActive = false;
	bool bBattleSurgeAwardedThisSwing = false;
	float BattleSurgeMaxMeter = 100.f;
	float BattleSurgeGainPerEvent = 12.5f;
	float BattleSurgeDefaultDuration = 6.0f;
	float BattleSurgeDefaultSpeedBonus = 0.25f;

	UPROPERTY(Replicated)
	float BattleSurgeMeter = 0.f;

	UPROPERTY(Replicated)
	float BattleSurgeEndServerTime = -1.f;

	UPROPERTY(Replicated)
	float BattleSurgeActiveDuration = 0.f;

	UPROPERTY(Replicated)
	float BattleSurgeActiveSpeedBonus = 0.25f;

	UPROPERTY(ReplicatedUsing = OnRep_ReplicatedAttackState)
	FAshenReplicatedAttackState ReplicatedAttackState;

	UFUNCTION()
	void OnRep_ReplicatedAttackState();

	void PublishReplicatedAttackState();

	bool bUseMontageRootMotion = false;

	UPROPERTY()
	TArray<TWeakObjectPtr<AActor>> HitActorsThisSwing;

	FString LastEventText;
	float LastEventAge = 99.f;
};
