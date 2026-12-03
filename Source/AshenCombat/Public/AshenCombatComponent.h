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

DECLARE_MULTICAST_DELEGATE_ThreeParams(FAshenHitImpactEvent, AActor* /*HitActor*/, const FHitResult& /*HitResult*/, bool /*bHeavy*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FAshenCombatActionEvent, EAshenCombatPhase /*NewPhase*/, EAshenAttackVector /*AttackVector*/);

/**
 * Core 4-Vector First-Person Melee Combat state machine (Slash L/R, Thrust, Overhead,
 * Block/Timed Parry, Feint, Kick, Dodge-Step) synced to GAS GameplayTags & Attributes.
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

	// --- Input Actions ---
	/** Deliberately sets the active slash guard side (called from intentional horizontal mouse intent with hysteresis). */
	void UpdateGuardStanceFromMouse(float MouseDeltaX);
	void RequestSlashPressed();
	void RequestSlashReleased();
	void RequestAttackVector(EAshenAttackVector Vector);
	void StartBlock();
	void StopBlock();
	bool RequestFeint();
	bool RequestDodgeStep(const FVector& WorldDirection);

	// --- Combat State Queries (used by FP Viewmodel & HUD) ---
	EAshenCombatPhase GetPhase() const { return CurrentPhase; }
	EAshenAttackVector GetCurrentAttack() const { return CurrentAttack; }
	EAshenAttackVector GetNextSlashVector() const { return bNextSlashIsRight ? EAshenAttackVector::SlashRight : EAshenAttackVector::SlashLeft; }
	float GetPhaseAlpha() const;
	float GetHeavyChargeAlpha() const { return HeavyChargeAlpha; }
	bool IsHeavyAttack() const { return bIsHeavyAttack; }
	bool IsInParryWindow() const { return bInParryWindow; }
	bool IsBlocking() const { return CurrentPhase == EAshenCombatPhase::Blocking; }
	bool IsInHitstop() const { return HitstopTimer > 0.f; }
	FString GetLastCombatEventText() const { return LastEventText; }
	float GetLastEventAge() const { return LastEventAge; }

	const UWeaponDataAsset* GetEquippedWeapon() const { return EquippedWeapon; }

	FAshenHitImpactEvent OnHitImpact;
	FAshenCombatActionEvent OnCombatPhaseChanged;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Loadout")
	TObjectPtr<UWeaponDataAsset> EquippedWeapon;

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
