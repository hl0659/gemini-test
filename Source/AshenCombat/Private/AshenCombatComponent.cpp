// Copyright Ashen Spire. All Rights Reserved.

#include "AshenCombatComponent.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "AshenAttributeSet.h"
#include "AshenCombatModule.h"
#include "AshenGameplayTags.h"
#include "DrawDebugHelpers.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

UAshenCombatComponent::UAshenCombatComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UAshenCombatComponent::BeginPlay()
{
	Super::BeginPlay();

	if (!EquippedWeapon)
	{
		// Instantiate default Knight Longsword DataAsset so combat works out of the box
		EquippedWeapon = NewObject<UWeaponDataAsset>(this, TEXT("DefaultKnightLongsword"));
	}
}

void UAshenCombatComponent::InitializeCombat(UAbilitySystemComponent* InASC, UAshenAttributeSet* InAttributes)
{
	ASC = InASC;
	Attributes = InAttributes;
	SyncCombatTags();
	OnCombatPhaseChanged.Broadcast(CurrentPhase, CurrentAttack);
}

void UAshenCombatComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	LastEventAge += DeltaTime;
	if (DodgeCooldownRemaining > 0.f)
	{
		DodgeCooldownRemaining = FMath::Max(0.f, DodgeCooldownRemaining - DeltaTime);
	}

	// Hitstop micro-freeze (pauses swing progression briefly on heavy impact for tactile steel weight)
	if (HitstopTimer > 0.f)
	{
		HitstopTimer -= DeltaTime;
		return;
	}

	TimeSinceStaminaUse += DeltaTime;
	TimeSincePostureHit += DeltaTime;

	// Timed Parry window countdown
	if (bInParryWindow)
	{
		ParryWindowRemaining -= DeltaTime;
		if (ParryWindowRemaining <= 0.f)
		{
			bInParryWindow = false;
			SyncCombatTags();
		}
	}

	// State machine advancement
	if (CurrentPhase == EAshenCombatPhase::Windup)
	{
		PhaseElapsed += DeltaTime;

		// Optional Heavy Charge while LMB stays held during Slash Windup
		const bool bIsSlash = (CurrentAttack == EAshenAttackVector::SlashLeft || CurrentAttack == EAshenAttackVector::SlashRight);
		if (bIsSlash && bSlashButtonHeld && EquippedWeapon)
		{
			const float MaxChargeTime = 0.52f;
			if (PhaseElapsed >= EquippedWeapon->HeavyHoldThresholdSeconds)
			{
				bIsHeavyAttack = true;
				HeavyChargeAlpha = FMath::Clamp((PhaseElapsed - EquippedWeapon->HeavyHoldThresholdSeconds) / (MaxChargeTime - EquippedWeapon->HeavyHoldThresholdSeconds), 0.f, 1.f);
				if (PhaseElapsed >= MaxChargeTime)
				{
					TransitionPhase(EAshenCombatPhase::Active);
				}
			}
		}
		else if (PhaseElapsed >= PhaseDuration)
		{
			TransitionPhase(EAshenCombatPhase::Active);
		}
	}
	else if (CurrentPhase == EAshenCombatPhase::Active)
	{
		PhaseElapsed += DeltaTime;
		PerformActiveBladeSweep();

		if (PhaseElapsed >= PhaseDuration)
		{
			TransitionPhase(EAshenCombatPhase::Recovery);
		}
	}
	else if (CurrentPhase == EAshenCombatPhase::Recovery)
	{
		PhaseElapsed += DeltaTime;

		// Seamless combo chaining out of Recovery (65% through recovery)
		if (QueuedAttack != EAshenAttackVector::None && PhaseElapsed >= PhaseDuration * 0.65f)
		{
			const EAshenAttackVector Next = QueuedAttack;
			QueuedAttack = EAshenAttackVector::None;
			BeginAttack(Next);
		}
		else if (PhaseElapsed >= PhaseDuration)
		{
			if (bBlockButtonHeld)
			{
				StartBlock();
			}
			else
			{
				CurrentAttack = EAshenAttackVector::None;
				TransitionPhase(EAshenCombatPhase::Idle);
			}
		}
	}
	else if (CurrentPhase == EAshenCombatPhase::Staggered)
	{
		PhaseElapsed += DeltaTime;
		if (PhaseElapsed >= PhaseDuration)
		{
			TransitionPhase(EAshenCombatPhase::Idle);
		}
	}

	TickRegeneration(DeltaTime);
}

void UAshenCombatComponent::UpdateGuardStanceFromMouse(float MouseDeltaX)
{
	// Only update neutral guard direction while Idle (never flip mid-combo!)
	if (CurrentPhase != EAshenCombatPhase::Idle)
	{
		return;
	}

	// Clean hysteresis deadzone so small camera drifts never randomly flip swing side.
	// Move mouse RIGHT -> chevron > on RIGHT (chambers on right side, cleaves Right-to-Left);
	// Move mouse LEFT  -> chevron < on LEFT  (chambers on left side, cleaves Left-to-Right)!
	if (MouseDeltaX > 0.32f)
	{
		bNextSlashIsRight = true;  // SlashRight (> chevron on right, swings Right-to-Left)
	}
	else if (MouseDeltaX < -0.32f)
	{
		bNextSlashIsRight = false; // SlashLeft (< chevron on left, swings Left-to-Right)
	}
}

void UAshenCombatComponent::RequestSlashPressed()
{
	bSlashButtonHeld = true;

	// Always strictly obeys the visible live Guard Stance chevron (100% deterministic!)
	const EAshenAttackVector Chosen = bNextSlashIsRight ? EAshenAttackVector::SlashRight : EAshenAttackVector::SlashLeft;
	RequestAttackVector(Chosen);
}

void UAshenCombatComponent::RequestSlashReleased()
{
	bSlashButtonHeld = false;
	// If player was charging a Heavy Slash and releases past minimum windup, release the strike immediately
	if (CurrentPhase == EAshenCombatPhase::Windup && PhaseElapsed >= PhaseDuration)
	{
		TransitionPhase(EAshenCombatPhase::Active);
	}
}

void UAshenCombatComponent::RequestAttackVector(EAshenAttackVector Vector)
{
	if (!EquippedWeapon || Vector == EAshenAttackVector::None)
	{
		return;
	}

	if (CurrentPhase == EAshenCombatPhase::Idle || CurrentPhase == EAshenCombatPhase::Blocking)
	{
		BeginAttack(Vector);
	}
	else if (CurrentPhase == EAshenCombatPhase::Active || CurrentPhase == EAshenCombatPhase::Recovery)
	{
		// Buffer next combo strike cleanly
		QueuedAttack = Vector;
	}
}

void UAshenCombatComponent::BeginAttack(EAshenAttackVector Vector)
{
	if (!EquippedWeapon)
	{
		return;
	}

	const FAshenAttackProfile& Profile = EquippedWeapon->GetAttackProfile(Vector);

	// Check stamina
	if (Attributes)
	{
		if (Attributes->GetStamina() < 4.f)
		{
			RecordCombatEvent(TEXT("LOW STAMINA"));
			return;
		}
		Attributes->SetStamina(FMath::Max(0.f, Attributes->GetStamina() - Profile.StaminaCost));
		TimeSinceStaminaUse = 0.f;
	}

	CurrentAttack = Vector;
	QueuedAttack = EAshenAttackVector::None;
	bIsHeavyAttack = false;
	HeavyChargeAlpha = 0.f;
	bInParryWindow = false;
	HitActorsThisSwing.Reset();
	bHasPrevSweepTip = false;

	// Flip next default slash side for fluid left-right combo alternation
	if (Vector == EAshenAttackVector::SlashLeft)
	{
		bNextSlashIsRight = true;
	}
	else if (Vector == EAshenAttackVector::SlashRight)
	{
		bNextSlashIsRight = false;
	}

	const float SpeedMult = Attributes ? Attributes->GetAttackSpeedMultiplier() : 1.0f;
	PhaseDuration = Profile.WindupTime / SpeedMult;
	TransitionPhase(EAshenCombatPhase::Windup);
}

void UAshenCombatComponent::StartBlock()
{
	bBlockButtonHeld = true;

	// Allow snappy block-cancel out of Idle or late Recovery
	if (CurrentPhase == EAshenCombatPhase::Idle ||
		(CurrentPhase == EAshenCombatPhase::Recovery && PhaseElapsed >= PhaseDuration * 0.55f))
	{
		CurrentAttack = EAshenAttackVector::None;
		QueuedAttack = EAshenAttackVector::None;

		const float BaseParry = EquippedWeapon ? EquippedWeapon->BaseParryWindowSeconds : 0.22f;
		const float PerceptionBonus = Attributes ? Attributes->GetParryWindowBonusSeconds() : 0.f;
		ParryWindowRemaining = BaseParry + PerceptionBonus;
		bInParryWindow = true;

		TransitionPhase(EAshenCombatPhase::Blocking);
		RecordCombatEvent(FString::Printf(TEXT("TIMED PARRY WINDOW (%.0fms)"), ParryWindowRemaining * 1000.f));
	}
}

void UAshenCombatComponent::StopBlock()
{
	bBlockButtonHeld = false;
	bInParryWindow = false;
	if (CurrentPhase == EAshenCombatPhase::Blocking)
	{
		TransitionPhase(EAshenCombatPhase::Idle);
	}
}

bool UAshenCombatComponent::RequestFeint()
{
	if (CurrentPhase != EAshenCombatPhase::Windup || !EquippedWeapon)
	{
		return false;
	}

	// Refund half the stamina cost on a clean Windup feint
	if (Attributes)
	{
		const FAshenAttackProfile& Profile = EquippedWeapon->GetAttackProfile(CurrentAttack);
		const float Refund = Profile.StaminaCost * EquippedWeapon->FeintStaminaRefundRatio;
		Attributes->SetStamina(FMath::Min(Attributes->GetMaxStamina(), Attributes->GetStamina() + Refund));
	}

	bSlashButtonHeld = false;
	bIsHeavyAttack = false;
	HeavyChargeAlpha = 0.f;
	CurrentAttack = EAshenAttackVector::None;
	QueuedAttack = EAshenAttackVector::None;
	TransitionPhase(EAshenCombatPhase::Idle);
	RecordCombatEvent(TEXT("FEINT CANCEL"));
	return true;
}

bool UAshenCombatComponent::RequestDodgeStep(const FVector& WorldDirection)
{
	if (DodgeCooldownRemaining > 0.f || CurrentPhase == EAshenCombatPhase::Staggered)
	{
		return false;
	}

	ACharacter* OwnerChar = Cast<ACharacter>(GetOwner());
	if (!OwnerChar || !OwnerChar->GetCharacterMovement() || !OwnerChar->GetCharacterMovement()->IsMovingOnGround())
	{
		return false;
	}

	const float DodgeCost = 18.f;
	if (Attributes)
	{
		if (Attributes->GetStamina() < 8.f)
		{
			RecordCombatEvent(TEXT("LOW STAMINA"));
			return false;
		}
		Attributes->SetStamina(FMath::Max(0.f, Attributes->GetStamina() - DodgeCost));
		TimeSinceStaminaUse = 0.f;
	}

	// Cancel Windup cleanly if dodging defensively
	if (CurrentPhase == EAshenCombatPhase::Windup || CurrentPhase == EAshenCombatPhase::Blocking)
	{
		bInParryWindow = false;
		CurrentAttack = EAshenAttackVector::None;
		TransitionPhase(EAshenCombatPhase::Idle);
	}

	FVector Dir = WorldDirection;
	Dir.Z = 0.f;
	if (Dir.IsNearlyZero())
	{
		// Default neutral Dodge-Step hops cleanly backward out of enemy swing arc
		Dir = -OwnerChar->GetActorForwardVector();
		Dir.Z = 0.f;
	}
	Dir.Normalize();

	const float AgilityMult = Attributes ? Attributes->GetDodgeDistanceMultiplier() : 1.0f;
	const FVector LaunchVel = Dir * (690.f * AgilityMult) + FVector(0.f, 0.f, 115.f);
	OwnerChar->LaunchCharacter(LaunchVel, true, true);

	DodgeCooldownRemaining = 0.55f;
	RecordCombatEvent(TEXT("DODGE-STEP"));
	return true;
}

void UAshenCombatComponent::TransitionPhase(EAshenCombatPhase NewPhase)
{
	CurrentPhase = NewPhase;
	PhaseElapsed = 0.f;

	if (EquippedWeapon && CurrentAttack != EAshenAttackVector::None)
	{
		const FAshenAttackProfile& Profile = EquippedWeapon->GetAttackProfile(CurrentAttack);
		const float SpeedMult = Attributes ? Attributes->GetAttackSpeedMultiplier() : 1.0f;

		if (NewPhase == EAshenCombatPhase::Active)
		{
			PhaseDuration = Profile.ActiveTime / SpeedMult;
			bHasPrevSweepTip = false;

			// Subtle forward footwork lunge on release for grounded combat weight
			if (ACharacter* OwnerChar = Cast<ACharacter>(GetOwner()))
			{
				if (OwnerChar->GetCharacterMovement() && OwnerChar->GetCharacterMovement()->IsMovingOnGround())
				{
					FVector Fwd = OwnerChar->GetActorForwardVector();
					Fwd.Z = 0.f;
					Fwd.Normalize();
					OwnerChar->LaunchCharacter(Fwd * Profile.ForwardLungeImpulse, false, false);
				}
			}

			const FString HeavyTag = bIsHeavyAttack ? TEXT(" [HEAVY]") : TEXT("");
			switch (CurrentAttack)
			{
			case EAshenAttackVector::SlashLeft:  RecordCombatEvent(TEXT("SLASH LEFT") + HeavyTag); break;
			case EAshenAttackVector::SlashRight: RecordCombatEvent(TEXT("SLASH RIGHT") + HeavyTag); break;
			case EAshenAttackVector::Thrust:     RecordCombatEvent(TEXT("THRUST")); break;
			case EAshenAttackVector::Overhead:   RecordCombatEvent(TEXT("OVERHEAD CHOP")); break;
			case EAshenAttackVector::Kick:       RecordCombatEvent(TEXT("GUARD-BREAK KICK")); break;
			default: break;
			}
		}
		else if (NewPhase == EAshenCombatPhase::Recovery)
		{
			PhaseDuration = Profile.RecoveryTime / SpeedMult;
		}
	}

	SyncCombatTags();
	OnCombatPhaseChanged.Broadcast(CurrentPhase, CurrentAttack);
}

void UAshenCombatComponent::SyncCombatTags()
{
	if (!ASC)
	{
		return;
	}

	auto SetTag = [this](const FGameplayTag& Tag, bool bEnabled)
	{
		const bool bHas = ASC->HasMatchingGameplayTag(Tag);
		if (bEnabled && !bHas)
		{
			ASC->AddLooseGameplayTag(Tag);
		}
		else if (!bEnabled && bHas)
		{
			ASC->RemoveLooseGameplayTag(Tag);
		}
	};

	const bool bAttacking = (CurrentPhase == EAshenCombatPhase::Windup || CurrentPhase == EAshenCombatPhase::Active || CurrentPhase == EAshenCombatPhase::Recovery);
	SetTag(AshenGameplayTags::Combat_State_Attacking, bAttacking);
	SetTag(AshenGameplayTags::Combat_State_Windup, CurrentPhase == EAshenCombatPhase::Windup);
	SetTag(AshenGameplayTags::Combat_State_Active, CurrentPhase == EAshenCombatPhase::Active);
	SetTag(AshenGameplayTags::Combat_State_Recovery, CurrentPhase == EAshenCombatPhase::Recovery);
	SetTag(AshenGameplayTags::Combat_State_Blocking, CurrentPhase == EAshenCombatPhase::Blocking);
	SetTag(AshenGameplayTags::Combat_State_ParryWindow, bInParryWindow);
	SetTag(AshenGameplayTags::Combat_State_Staggered, CurrentPhase == EAshenCombatPhase::Staggered);
}

void UAshenCombatComponent::PerformActiveBladeSweep()
{
	ACharacter* OwnerChar = Cast<ACharacter>(GetOwner());
	if (!OwnerChar || !EquippedWeapon || !GetWorld())
	{
		return;
	}

	const FAshenAttackProfile& Profile = EquippedWeapon->GetAttackProfile(CurrentAttack);
	const float Alpha = GetPhaseAlpha(); // 0..1 across Active window

	FVector EyeLoc;
	FRotator EyeRot;
	OwnerChar->GetActorEyesViewPoint(EyeLoc, EyeRot);

	// Compute directional blade arc offset in camera space so Slash/Thrust/Overhead trace true paths
	FVector LocalDir = FVector::ForwardVector;
	if (CurrentAttack == EAshenAttackVector::SlashLeft)
	{
		const float YawDeg = FMath::Lerp(42.f, -46.f, Alpha);
		LocalDir = FRotator(-6.f, YawDeg, 0.f).Vector();
	}
	else if (CurrentAttack == EAshenAttackVector::SlashRight)
	{
		const float YawDeg = FMath::Lerp(-42.f, 46.f, Alpha);
		LocalDir = FRotator(-6.f, YawDeg, 0.f).Vector();
	}
	else if (CurrentAttack == EAshenAttackVector::Overhead)
	{
		const float PitchDeg = FMath::Lerp(40.f, -38.f, Alpha);
		LocalDir = FRotator(PitchDeg, 0.f, 0.f).Vector();
	}
	else if (CurrentAttack == EAshenAttackVector::Thrust)
	{
		LocalDir = FVector::ForwardVector;
	}
	else if (CurrentAttack == EAshenAttackVector::Kick)
	{
		LocalDir = FRotator(-12.f, 0.f, 0.f).Vector();
	}

	const FVector WorldDir = EyeRot.RotateVector(LocalDir).GetSafeNormal();
	const FVector BladeStart = EyeLoc + WorldDir * 35.f;
	const FVector BladeTip = EyeLoc + WorldDir * Profile.ReachCm;

	const FVector SweepStart = bHasPrevSweepTip ? PrevSweepTipWorld : BladeStart;
	PrevSweepTipWorld = BladeTip;
	bHasPrevSweepTip = true;

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(AshenMeleeSweep), false, OwnerChar);
	TArray<FHitResult> Hits;
	const bool bHit = GetWorld()->SweepMultiByChannel(
		Hits,
		SweepStart,
		BladeTip,
		FQuat::Identity,
		ECC_Visibility,
		FCollisionShape::MakeSphere(Profile.SweepRadiusCm),
		QueryParams
	);

	if (!bHit)
	{
		return;
	}

	for (const FHitResult& Hit : Hits)
	{
		AActor* HitActor = Hit.GetActor();
		if (!HitActor || HitActor == OwnerChar)
		{
			continue;
		}
		if (HitActorsThisSwing.Contains(HitActor))
		{
			continue;
		}

		HitActorsThisSwing.Add(HitActor);

		// Compute damage scaled by Strength & Heavy charge
		const float StrMult = Attributes ? (1.0f + FMath::Max(0.f, Attributes->GetStrength() - 10.f) * 0.04f) : 1.0f;
		const float HeavyDmgMult = bIsHeavyAttack ? Profile.HeavyDamageMultiplier : 1.0f;
		const float HeavyPosMult = bIsHeavyAttack ? Profile.HeavyPostureMultiplier : 1.0f;

		const float FinalDamage = Profile.BaseDamage * StrMult * HeavyDmgMult;
		const float FinalPostureDmg = Profile.PostureDamage * StrMult * HeavyPosMult;

		// Route damage into GAS if target implements IAbilitySystemInterface
		if (IAbilitySystemInterface* TargetASI = Cast<IAbilitySystemInterface>(HitActor))
		{
			if (UAbilitySystemComponent* TargetASC = TargetASI->GetAbilitySystemComponent())
			{
				if (UAshenAttributeSet* TargetAttrs = const_cast<UAshenAttributeSet*>(TargetASC->GetSet<UAshenAttributeSet>()))
				{
					TargetAttrs->SetHealth(FMath::Max(0.f, TargetAttrs->GetHealth() - FinalDamage));
					TargetAttrs->SetPosture(FMath::Max(0.f, TargetAttrs->GetPosture() - FinalPostureDmg));
					if (TargetAttrs->GetHealth() <= 0.f)
					{
						TargetAttrs->OnHealthDepleted.Broadcast(OwnerChar);
					}
					else if (TargetAttrs->GetPosture() <= 0.f)
					{
						TargetAttrs->OnPostureBroken.Broadcast(OwnerChar);
					}
				}
			}
			ApplyHitstop(Profile.HitstopSeconds);
			RecordCombatEvent(FString::Printf(TEXT("HIT %s (%.0f DMG)"), *HitActor->GetName(), FinalDamage));
		}
		else
		{
			// World stone/iron impact — crisp shorter steel-clang hitstop!
			ApplyHitstop(Profile.HitstopSeconds * 0.45f);
			RecordCombatEvent(TEXT("STEEL CLANG (WORLD IMPACT)"));
		}

		OnHitImpact.Broadcast(HitActor, Hit, bIsHeavyAttack);
		// Stop after hitting solid world geometry so blade doesn't cleave through thick Gothic stone pillars
		if (!Cast<IAbilitySystemInterface>(HitActor))
		{
			break;
		}
	}
}

void UAshenCombatComponent::TickRegeneration(float DeltaTime)
{
	if (!Attributes)
	{
		return;
	}

	// Stamina regeneration (delayed briefly after swinging/dodging, slowed while holding shield guard)
	if (TimeSinceStaminaUse >= 0.65f &&
		CurrentPhase != EAshenCombatPhase::Windup &&
		CurrentPhase != EAshenCombatPhase::Active &&
		Attributes->GetStamina() < Attributes->GetMaxStamina())
	{
		const float BlockPenalty = (CurrentPhase == EAshenCombatPhase::Blocking) ? 0.35f : 1.0f;
		const float NewStam = FMath::Min(Attributes->GetMaxStamina(), Attributes->GetStamina() + Attributes->GetStaminaRegen() * BlockPenalty * DeltaTime);
		Attributes->SetStamina(NewStam);
	}

	// Posture recovery
	if (TimeSincePostureHit >= 1.25f && Attributes->GetPosture() < Attributes->GetMaxPosture())
	{
		const float NewPost = FMath::Min(Attributes->GetMaxPosture(), Attributes->GetPosture() + Attributes->GetPostureRegen() * DeltaTime);
		Attributes->SetPosture(NewPost);
	}

	// Passive Health regeneration (Vitality-driven; lays foundation for capstones like Paragon of Physical Will)
	if (Attributes->GetHealth() > 0.f && Attributes->GetHealth() < Attributes->GetMaxHealth())
	{
		Attributes->SetHealth(FMath::Min(Attributes->GetMaxHealth(), Attributes->GetHealth() + Attributes->GetHealthRegen() * DeltaTime));
	}
}

void UAshenCombatComponent::ApplyHitstop(float Duration)
{
	HitstopTimer = FMath::Max(HitstopTimer, Duration);
}

void UAshenCombatComponent::RecordCombatEvent(const FString& Text)
{
	LastEventText = Text;
	LastEventAge = 0.f;
}

float UAshenCombatComponent::GetPhaseAlpha() const
{
	if (PhaseDuration <= KINDA_SMALL_NUMBER)
	{
		return 0.f;
	}
	return FMath::Clamp(PhaseElapsed / PhaseDuration, 0.f, 1.f);
}
