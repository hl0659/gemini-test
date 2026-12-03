// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WeaponDataAsset.h"
#include "AshenCombatComponent.generated.h"

class UAbilitySystemComponent;
class UAshenAttributeSet;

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
	float BaseDamage = 0.f;
	float PostureDamage = 0.f;
	float HitstopSeconds = 0.05f;
	bool bIsHeavy = false;
	FVector HitLocation = FVector::ZeroVector;
	FVector SwingDirection = FVector::ForwardVector;
	FName HitBoneName = NAME_None;
};

DECLARE_MULTICAST_DELEGATE_ThreeParams(FAshenHitImpactEvent, AActor* /*HitActor*/, const FHitResult& /*HitResult*/, bool /*bHeavy*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FAshenCombatActionEvent, EAshenCombatPhase /*NewPhase*/, EAshenAttackVector /*AttackVector*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FAshenReceivedHitEvent, const FAshenMeleeHitInfo& /*HitInfo*/, EAshenHitOutcome /*Outcome*/);

/**
 * Core 4-Vector Melee Combat state machine (Slash L/R, Thrust, Overhead,
 * Block/Timed Parry, Feint, Kick, Dodge-Step) shared by both Player Knight and
 * Humanoid Enemies — supporting bidirectional Parry, Block, Clash, Riposte & Lethal Hits.
 */
UCLASS(ClassGroup = (AshenCombat), meta = (BlueprintSpawnableComponent))
class ASHENCOMBAT_API UAshenCombatComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAshenCombatComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	void InitializeCombat(UAbilitySystemComponent* InASC, UAshenAttributeSet* InAttributes);

	// --- Input / AI Actions ---
	/** Deliberately sets the active slash guard side (called from intentional horizontal mouse intent with hysteresis). */
	void UpdateGuardStanceFromMouse(float MouseDeltaX);
	void RequestSlashPressed();
	void RequestSlashReleased();
	void RequestAttackVector(EAshenAttackVector Vector);
	void StartBlock();
	void StopBlock();
	bool RequestFeint();
	bool RequestDodgeStep(const FVector& WorldDirection);

	// --- Bidirectional Combat Resolution ---
	/** Resolves an incoming melee strike (Timed Parry, Steel Clash, Shield Block, Kick Guard-Break, Riposte, or Clean/Lethal Hit). */
	EAshenHitOutcome ReceiveMeleeHit(const FAshenMeleeHitInfo& HitInfo);

	/** Forces this combatant into a readable stagger / posture-broken riposte window. */
	void TriggerStagger(float DurationSeconds, bool bPostureBroken, const FString& EventBanner);

	/** Marks combatant dead so state machine & regen halt cleanly. */
	void SetDead(bool bInDead);

	/** Resets combat state & vitals cleanly for Gauntlet duel respawns. */
	void ResetCombatState();

	// --- Combat State Queries (used by FP Viewmodel, Enemy Anim, AI & HUD) ---
	EAshenCombatPhase GetPhase() const { return CurrentPhase; }
	EAshenAttackVector GetCurrentAttack() const { return CurrentAttack; }
	EAshenAttackVector GetQueuedAttack() const { return QueuedAttack; }
	EAshenAttackVector GetNextSlashVector() const { return bNextSlashIsRight ? EAshenAttackVector::SlashRight : EAshenAttackVector::SlashLeft; }
	float GetPhaseAlpha() const;
	float GetHeavyChargeAlpha() const { return HeavyChargeAlpha; }
	bool IsHeavyAttack() const { return bIsHeavyAttack; }
	bool IsInParryWindow() const { return bInParryWindow; }
	bool IsBlocking() const { return CurrentPhase == EAshenCombatPhase::Blocking; }
	bool IsStaggered() const { return CurrentPhase == EAshenCombatPhase::Staggered; }
	bool IsPostureBroken() const { return CurrentPhase == EAshenCombatPhase::Staggered && bIsPostureBrokenStagger; }
	bool IsDead() const { return bIsDead; }
	bool IsInHitstop() const { return HitstopTimer > 0.f; }
	bool IsInParryableTell() const { return (CurrentPhase == EAshenCombatPhase::Windup && GetPhaseAlpha() >= 0.45f) || CurrentPhase == EAshenCombatPhase::Active; }
	FString GetLastCombatEventText() const { return LastEventText; }
	float GetLastEventAge() const { return LastEventAge; }

	const UWeaponDataAsset* GetEquippedWeapon() const { return EquippedWeapon; }

	FAshenHitImpactEvent OnHitImpact;
	FAshenCombatActionEvent OnCombatPhaseChanged;
	FAshenReceivedHitEvent OnReceivedHit;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Loadout")
	TObjectPtr<UWeaponDataAsset> EquippedWeapon;

	/** Optional wave-driven PostureBreak stagger duration override (seconds; 0 uses built-in default). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Tuning")
	float PostureBreakDurationOverride = 0.f;

	/** Optional world-space aim target override for AI combatants so swings aim cleanly at opponent chest. */
	UPROPERTY(Transient)
	TWeakObjectPtr<AActor> CombatTargetActor;

protected:
	void BeginAttack(EAshenAttackVector Vector);
	void TransitionPhase(EAshenCombatPhase NewPhase);
	void SyncCombatTags();
	void PerformActiveBladeSweep();
	void TickRegeneration(float DeltaTime);
	void ApplyHitstop(float Duration);
	void RecordCombatEvent(const FString& Text);

	UPROPERTY()
	TObjectPtr<UAbilitySystemComponent> ASC;

	UPROPERTY()
	TObjectPtr<UAshenAttributeSet> Attributes;

	EAshenCombatPhase CurrentPhase = EAshenCombatPhase::Idle;
	EAshenAttackVector CurrentAttack = EAshenAttackVector::None;
	EAshenAttackVector QueuedAttack = EAshenAttackVector::None;

	bool bNextSlashIsRight = false;
	bool bSlashButtonHeld = false;
	bool bBlockButtonHeld = false;
	bool bIsHeavyAttack = false;
	bool bInParryWindow = false;
	bool bIsPostureBrokenStagger = false;
	bool bIsDead = false;

	float PhaseElapsed = 0.f;
	float PhaseDuration = 0.f;
	float HeavyChargeAlpha = 0.f;
	float ParryWindowRemaining = 0.f;
	float HitstopTimer = 0.f;
	float DodgeCooldownRemaining = 0.f;
	float TimeSinceStaminaUse = 10.f;
	float TimeSincePostureHit = 10.f;

	FVector PrevSweepTipWorld = FVector::ZeroVector;
	bool bHasPrevSweepTip = false;

	UPROPERTY()
	TArray<TWeakObjectPtr<AActor>> HitActorsThisSwing;

	FString LastEventText;
	float LastEventAge = 99.f;
};
