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

void UAshenCombatComponent::SetDead(bool bInDead)
{
	bIsDead = bInDead;
	if (bIsDead)
	{
		bSlashButtonHeld = false;
		bBlockButtonHeld = false;
		bInParryWindow = false;
		bIsPostureBrokenStagger = false;
		CurrentAttack = EAshenAttackVector::None;
		QueuedAttack = EAshenAttackVector::None;
		CurrentPhase = EAshenCombatPhase::Idle;
		SyncCombatTags();
	}
}

void UAshenCombatComponent::ResetCombatState()
{
	bIsDead = false;
	bSlashButtonHeld = false;
	bBlockButtonHeld = false;
	bIsHeavyAttack = false;
	bInParryWindow = false;
	bIsPostureBrokenStagger = false;
	HitstopTimer = 0.f;
	DodgeCooldownRemaining = 0.f;
	CurrentAttack = EAshenAttackVector::None;
	QueuedAttack = EAshenAttackVector::None;
	HitActorsThisSwing.Reset();
	bHasPrevSweepTip = false;
	if (Attributes)
	{
		Attributes->SetHealth(Attributes->GetMaxHealth());
		Attributes->SetStamina(Attributes->GetMaxStamina());
		Attributes->SetPosture(Attributes->GetMaxPosture());
	}
	TransitionPhase(EAshenCombatPhase::Idle);
}

void UAshenCombatComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	LastEventAge += DeltaTime;
	if (bIsDead)
	{
		return;
	}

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

		if (CurrentPhase == EAshenCombatPhase::Active && PhaseElapsed >= PhaseDuration)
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
			const bool bWasBroken = bIsPostureBrokenStagger;
			bIsPostureBrokenStagger = false;
			if (bWasBroken && Attributes)
			{
				// Restore posture cleanly once enemy/player recovers from a Posture Break
				Attributes->SetPosture(Attributes->GetMaxPosture() * 0.75f);
			}
			CurrentAttack = EAshenAttackVector::None;
			TransitionPhase(EAshenCombatPhase::Idle);
		}
	}

	TickRegeneration(DeltaTime);
}

void UAshenCombatComponent::UpdateGuardStanceFromMouse(float MouseDeltaX)
{
	if (CurrentPhase != EAshenCombatPhase::Idle || bIsDead)
	{
		return;
	}

	if (MouseDeltaX > 0.32f)
	{
		bNextSlashIsRight = true;
	}
	else if (MouseDeltaX < -0.32f)
	{
		bNextSlashIsRight = false;
	}
}

void UAshenCombatComponent::RequestSlashPressed()
{
	if (bIsDead)
	{
		return;
	}
	bSlashButtonHeld = true;
	const EAshenAttackVector Chosen = bNextSlashIsRight ? EAshenAttackVector::SlashRight : EAshenAttackVector::SlashLeft;
	RequestAttackVector(Chosen);
}

void UAshenCombatComponent::RequestSlashReleased()
{
	bSlashButtonHeld = false;
	if (!bIsDead && CurrentPhase == EAshenCombatPhase::Windup && PhaseElapsed >= PhaseDuration)
	{
		TransitionPhase(EAshenCombatPhase::Active);
	}
}

void UAshenCombatComponent::RequestAttackVector(EAshenAttackVector Vector)
{
	if (bIsDead || !EquippedWeapon || Vector == EAshenAttackVector::None || CurrentPhase == EAshenCombatPhase::Staggered)
	{
		return;
	}

	if (CurrentPhase == EAshenCombatPhase::Idle || CurrentPhase == EAshenCombatPhase::Blocking)
	{
		BeginAttack(Vector);
	}
	else if (CurrentPhase == EAshenCombatPhase::Active || CurrentPhase == EAshenCombatPhase::Recovery)
	{
		QueuedAttack = Vector;
	}
}

void UAshenCombatComponent::BeginAttack(EAshenAttackVector Vector)
{
	if (bIsDead || !EquippedWeapon)
	{
		return;
	}

	const FAshenAttackProfile& Profile = EquippedWeapon->GetAttackProfile(Vector);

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
	if (bIsDead || CurrentPhase == EAshenCombatPhase::Staggered)
	{
		return;
	}

	bBlockButtonHeld = true;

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
	if (!bIsDead && CurrentPhase == EAshenCombatPhase::Blocking)
	{
		TransitionPhase(EAshenCombatPhase::Idle);
	}
}

bool UAshenCombatComponent::RequestFeint()
{
	if (bIsDead || CurrentPhase != EAshenCombatPhase::Windup || !EquippedWeapon)
	{
		return false;
	}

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
	if (bIsDead || DodgeCooldownRemaining > 0.f || CurrentPhase == EAshenCombatPhase::Staggered)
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

void UAshenCombatComponent::TriggerStagger(float DurationSeconds, bool bPostureBroken, const FString& EventBanner)
{
	if (bIsDead)
	{
		return;
	}

	bSlashButtonHeld = false;
	bBlockButtonHeld = false;
	bIsHeavyAttack = false;
	bInParryWindow = false;
	bIsPostureBrokenStagger = bPostureBroken;
	CurrentAttack = EAshenAttackVector::None;
	QueuedAttack = EAshenAttackVector::None;
	PhaseDuration = FMath::Max(0.25f, DurationSeconds);
	TransitionPhase(EAshenCombatPhase::Staggered);

	if (!EventBanner.IsEmpty())
	{
		RecordCombatEvent(EventBanner);
	}
}

EAshenHitOutcome UAshenCombatComponent::ReceiveMeleeHit(const FAshenMeleeHitInfo& HitInfo)
{
	if (bIsDead)
	{
		return EAshenHitOutcome::CleanHit;
	}

	// Check if defender is facing roughly toward the attacker (within 120-deg front arc) for Block/Parry
	bool bFacingAttacker = true;
	if (AActor* Owner = GetOwner())
	{
		if (HitInfo.Attacker)
		{
			FVector ToAttacker = HitInfo.Attacker->GetActorLocation() - Owner->GetActorLocation();
			ToAttacker.Z = 0.f;
			if (!ToAttacker.IsNearlyZero())
			{
				ToAttacker.Normalize();
				FVector OwnerFwd = Owner->GetActorForwardVector();
				OwnerFwd.Z = 0.f;
				OwnerFwd.Normalize();
				bFacingAttacker = FVector::DotProduct(OwnerFwd, ToAttacker) > 0.25f;
			}
		}
	}

	// 1. TIMED PARRY (Zero damage, stamina reward, shatters attacker into wide-open Riposte stagger!)
	if (bFacingAttacker && bInParryWindow && HitInfo.AttackVector != EAshenAttackVector::Kick)
	{
		ApplyHitstop(0.085f);
		if (Attributes)
		{
			Attributes->SetStamina(FMath::Min(Attributes->GetMaxStamina(), Attributes->GetStamina() + 18.f));
		}
		RecordCombatEvent(TEXT("TIMED PARRY! — RIPOSTE OPEN!"));
		if (HitInfo.AttackerCombat)
		{
			HitInfo.AttackerCombat->ApplyHitstop(0.085f);
			if (HitInfo.AttackerCombat->Attributes)
			{
				HitInfo.AttackerCombat->Attributes->SetPosture(0.f);
			}
			const float BreakDur = (HitInfo.AttackerCombat->PostureBreakDurationOverride > 0.f)
				? HitInfo.AttackerCombat->PostureBreakDurationOverride
				: 2.15f;
			HitInfo.AttackerCombat->TriggerStagger(BreakDur, true, TEXT("PARRIED — POSTURE BROKEN!"));
		}
		OnReceivedHit.Broadcast(HitInfo, EAshenHitOutcome::Parried);
		return EAshenHitOutcome::Parried;
	}

	// 2. SWORD CLASH / CHAMBER (Both combatants swinging Active simultaneously!)
	if (bFacingAttacker && CurrentPhase == EAshenCombatPhase::Active && HitInfo.AttackVector != EAshenAttackVector::Kick && CurrentAttack != EAshenAttackVector::Kick)
	{
		ApplyHitstop(0.075f);
		TriggerStagger(0.36f, false, TEXT("STEEL CLASH!"));
		if (HitInfo.AttackerCombat)
		{
			HitInfo.AttackerCombat->ApplyHitstop(0.075f);
			HitInfo.AttackerCombat->TriggerStagger(0.36f, false, TEXT("STEEL CLASH!"));
		}
		OnReceivedHit.Broadcast(HitInfo, EAshenHitOutcome::Clashed);
		return EAshenHitOutcome::Clashed;
	}

	// 3. SHIELD BLOCK (or KICK GUARD-BREAK!)
	if (bFacingAttacker && CurrentPhase == EAshenCombatPhase::Blocking)
	{
		TimeSincePostureHit = 0.f;
		TimeSinceStaminaUse = 0.f;

		if (HitInfo.AttackVector == EAshenAttackVector::Kick)
		{
			// Kick shatters held shield blocks for massive posture damage!
			const float KickPosture = FMath::Max(HitInfo.PostureDamage, 52.f);
			if (Attributes)
			{
				Attributes->SetPosture(FMath::Max(0.f, Attributes->GetPosture() - KickPosture));
			}
			ApplyHitstop(0.065f);
			const bool bBroke = !Attributes || Attributes->GetPosture() <= 0.f;
			const float BreakDur = (PostureBreakDurationOverride > 0.f) ? PostureBreakDurationOverride : 2.10f;
			TriggerStagger(bBroke ? BreakDur : 0.85f, bBroke, bBroke ? TEXT("GUARD SHATTERED — RIPOSTE!") : TEXT("GUARD KICKED OPEN!"));
			OnReceivedHit.Broadcast(HitInfo, EAshenHitOutcome::GuardBroken);
			return EAshenHitOutcome::GuardBroken;
		}

		// Standard steel-on-shield block
		const float BlockStaminaDrain = HitInfo.PostureDamage * 0.55f;
		const float BlockPostureDrain = HitInfo.PostureDamage * (HitInfo.bIsHeavy ? 0.95f : 0.65f);
		if (Attributes)
		{
			Attributes->SetStamina(FMath::Max(0.f, Attributes->GetStamina() - BlockStaminaDrain));
			Attributes->SetPosture(FMath::Max(0.f, Attributes->GetPosture() - BlockPostureDrain));
			if (HitInfo.bIsHeavy || HitInfo.AttackVector == EAshenAttackVector::Overhead)
			{
				// Heavy overhead bleeds a sliver of blunt chip damage through shield
				Attributes->SetHealth(FMath::Max(1.f, Attributes->GetHealth() - HitInfo.BaseDamage * 0.14f));
			}
		}

		ApplyHitstop(0.045f);
		if (Attributes && Attributes->GetPosture() <= 0.f)
		{
			const float BreakDur = (PostureBreakDurationOverride > 0.f) ? PostureBreakDurationOverride : 2.10f;
			TriggerStagger(BreakDur, true, TEXT("POSTURE BROKEN!"));
			OnReceivedHit.Broadcast(HitInfo, EAshenHitOutcome::GuardBroken);
			return EAshenHitOutcome::GuardBroken;
		}

		RecordCombatEvent(TEXT("SHIELD BLOCK"));
		OnReceivedHit.Broadcast(HitInfo, EAshenHitOutcome::Blocked);
		return EAshenHitOutcome::Blocked;
	}

	// 4. CLEAN HIT / RIPOSTE / LETHAL BLOW
	TimeSincePostureHit = 0.f;
	const bool bIsRiposte = IsPostureBroken();
	const float RiposteMult = bIsRiposte ? 2.25f : 1.0f;
	const float FinalDamage = HitInfo.BaseDamage * RiposteMult;
	const float FinalPosture = HitInfo.PostureDamage * (bIsRiposte ? 0.f : 1.0f);

	bool bLethal = false;
	bool bJustBrokePosture = false;
	if (Attributes)
	{
		const float NewHp = FMath::Max(0.f, Attributes->GetHealth() - FinalDamage);
		Attributes->SetHealth(NewHp);
		bLethal = (NewHp <= 0.f);

		if (!bLethal && FinalPosture > 0.f)
		{
			const float NewPosture = FMath::Max(0.f, Attributes->GetPosture() - FinalPosture);
			Attributes->SetPosture(NewPosture);
			bJustBrokePosture = (NewPosture <= 0.f);
		}
	}

	ApplyHitstop(bLethal ? 0.085f : (bIsRiposte ? 0.080f : HitInfo.HitstopSeconds));

	// Directional knockback impulse on live target
	if (!bLethal)
	{
		if (ACharacter* OwnerChar = Cast<ACharacter>(GetOwner()))
		{
			FVector Push = HitInfo.SwingDirection;
			Push.Z = 0.f;
			if (!Push.IsNearlyZero())
			{
				Push.Normalize();
				OwnerChar->LaunchCharacter(Push * (HitInfo.bIsHeavy ? 260.f : 145.f), false, false);
			}
		}
	}

	EAshenHitOutcome Outcome = EAshenHitOutcome::CleanHit;
	if (bLethal)
	{
		Outcome = EAshenHitOutcome::LethalHit;
		SetDead(true);
		if (Attributes)
		{
			Attributes->OnHealthDepleted.Broadcast(HitInfo.Attacker);
		}
	}
	else if (bJustBrokePosture)
	{
		Outcome = EAshenHitOutcome::GuardBroken;
		const float BreakDur = (PostureBreakDurationOverride > 0.f) ? PostureBreakDurationOverride : 2.20f;
		TriggerStagger(BreakDur, true, TEXT("POSTURE BROKEN!"));
		if (Attributes)
		{
			Attributes->OnPostureBroken.Broadcast(HitInfo.Attacker);
		}
	}
	else if (bIsRiposte)
	{
		Outcome = EAshenHitOutcome::RiposteHit;
		TriggerStagger(0.42f, false, TEXT("RIPOSTE IMPACT!"));
	}
	else if (CurrentPhase != EAshenCombatPhase::Active || HitInfo.bIsHeavy || HitInfo.AttackVector == EAshenAttackVector::Overhead)
	{
		// Interrupt idle/windup/recovery into a crisp directional flinch (heavy blows interrupt active too!)
		TriggerStagger(0.38f, false, TEXT(""));
	}

	OnReceivedHit.Broadcast(HitInfo, Outcome);
	return Outcome;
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
	const float Alpha = GetPhaseAlpha();

	FVector EyeLoc;
	FRotator EyeRot;
	OwnerChar->GetActorEyesViewPoint(EyeLoc, EyeRot);

	// For AI combatants with an explicit target, aim sweep cleanly toward target chest height
	if (AActor* Target = CombatTargetActor.Get())
	{
		const FVector ToTarget = (Target->GetActorLocation() + FVector(0.f, 0.f, 22.f)) - EyeLoc;
		if (!ToTarget.IsNearlyZero())
		{
			EyeRot = ToTarget.Rotation();
		}
	}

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
	const FVector SwingVelocityDir = (BladeTip - SweepStart).GetSafeNormal(SMALL_NUMBER, WorldDir);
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
		if (!HitActor || HitActor == OwnerChar || HitActorsThisSwing.Contains(HitActor))
		{
			continue;
		}
		HitActorsThisSwing.Add(HitActor);

		const float StrMult = Attributes ? (1.0f + FMath::Max(0.f, Attributes->GetStrength() - 10.f) * 0.04f) : 1.0f;
		const float HeavyDmgMult = bIsHeavyAttack ? Profile.HeavyDamageMultiplier : 1.0f;
		const float HeavyPosMult = bIsHeavyAttack ? Profile.HeavyPostureMultiplier : 1.0f;
		const float FinalDamage = Profile.BaseDamage * StrMult * HeavyDmgMult;
		const float FinalPostureDmg = Profile.PostureDamage * StrMult * HeavyPosMult;

		// Route through target's UAshenCombatComponent for full Parry / Block / Clash / Riposte / Lethal resolution!
		if (UAshenCombatComponent* TargetCombat = HitActor->FindComponentByClass<UAshenCombatComponent>())
		{
			if (TargetCombat->IsDead())
			{
				continue;
			}

			FAshenMeleeHitInfo Info;
			Info.Attacker = OwnerChar;
			Info.AttackerCombat = this;
			Info.AttackVector = CurrentAttack;
			Info.BaseDamage = FinalDamage;
			Info.PostureDamage = FinalPostureDmg;
			Info.HitstopSeconds = Profile.HitstopSeconds;
			Info.bIsHeavy = bIsHeavyAttack;
			Info.HitLocation = Hit.ImpactPoint.IsNearlyZero() ? HitActor->GetActorLocation() : FVector(Hit.ImpactPoint);
			Info.SwingDirection = SwingVelocityDir;
			Info.HitBoneName = Hit.BoneName;

			const EAshenHitOutcome Outcome = TargetCombat->ReceiveMeleeHit(Info);
			switch (Outcome)
			{
			case EAshenHitOutcome::Parried:
				RecordCombatEvent(TEXT("PARRIED!"));
				break;
			case EAshenHitOutcome::Clashed:
				RecordCombatEvent(TEXT("STEEL CLASH!"));
				break;
			case EAshenHitOutcome::Blocked:
				ApplyHitstop(0.048f);
				RecordCombatEvent(TEXT("BLOCKED BY SHIELD"));
				break;
			case EAshenHitOutcome::GuardBroken:
				ApplyHitstop(0.072f);
				RecordCombatEvent(TEXT("POSTURE BROKEN! — RIPOSTE!"));
				break;
			case EAshenHitOutcome::RiposteHit:
				ApplyHitstop(0.080f);
				RecordCombatEvent(FString::Printf(TEXT("RIPOSTE! (%.0f DMG)"), FinalDamage * 2.25f));
				break;
			case EAshenHitOutcome::LethalHit:
				ApplyHitstop(0.090f);
				RecordCombatEvent(TEXT("LETHAL BLOW!"));
				break;
			default:
				ApplyHitstop(Profile.HitstopSeconds);
				RecordCombatEvent(FString::Printf(TEXT("HIT (%.0f DMG)"), FinalDamage));
				break;
			}

			OnHitImpact.Broadcast(HitActor, Hit, bIsHeavyAttack || Outcome == EAshenHitOutcome::LethalHit || Outcome == EAshenHitOutcome::RiposteHit);
			// If our swing was Parried or Clashed, stop sweeping immediately
			if (CurrentPhase != EAshenCombatPhase::Active)
			{
				break;
			}
		}
		else
		{
			// World stone/iron impact — crisp shorter steel-clang hitstop!
			ApplyHitstop(Profile.HitstopSeconds * 0.45f);
			RecordCombatEvent(TEXT("STEEL CLANG (WORLD)"));
			OnHitImpact.Broadcast(HitActor, Hit, bIsHeavyAttack);
			break;
		}
	}
}

void UAshenCombatComponent::TickRegeneration(float DeltaTime)
{
	if (!Attributes || bIsDead)
	{
		return;
	}

	if (TimeSinceStaminaUse >= 0.65f &&
		CurrentPhase != EAshenCombatPhase::Windup &&
		CurrentPhase != EAshenCombatPhase::Active &&
		Attributes->GetStamina() < Attributes->GetMaxStamina())
	{
		const float BlockPenalty = (CurrentPhase == EAshenCombatPhase::Blocking) ? 0.35f : 1.0f;
		Attributes->SetStamina(FMath::Min(Attributes->GetMaxStamina(), Attributes->GetStamina() + Attributes->GetStaminaRegen() * BlockPenalty * DeltaTime));
	}

	if (TimeSincePostureHit >= 1.25f &&
		CurrentPhase != EAshenCombatPhase::Staggered &&
		Attributes->GetPosture() < Attributes->GetMaxPosture())
	{
		Attributes->SetPosture(FMath::Min(Attributes->GetMaxPosture(), Attributes->GetPosture() + Attributes->GetPostureRegen() * DeltaTime));
	}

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
