// Copyright Ashen Spire. All Rights Reserved.

#include "AshenCombatComponent.h"
#include "AshenEnemyCharacter.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "AshenAnimInstance.h"
#include "AshenAttributeSet.h"
#include "AshenAudioSubsystem.h"
#include "AshenCharacter.h"
#include "AshenCombatAudioConfig.h"
#include "AshenCombatModule.h"
#include "AshenCombatVFXSubsystem.h"
#include "AshenDestructibleProp.h"
#include "AshenGameplayTags.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Curves/CurveFloat.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/RootMotionSource.h"
#include "Net/UnrealNetwork.h"

UAshenCombatComponent::UAshenCombatComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
	DefaultWeaponAsset = TSoftObjectPtr<UWeaponDataAsset>(FSoftObjectPath(UWeaponDataAsset::DefaultArmingSwordAssetPath));
}

void UAshenCombatComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UAshenCombatComponent, BattleSurgeMeter);
	DOREPLIFETIME(UAshenCombatComponent, BattleSurgeEndServerTime);
	DOREPLIFETIME(UAshenCombatComponent, BattleSurgeActiveDuration);
	DOREPLIFETIME(UAshenCombatComponent, BattleSurgeActiveSpeedBonus);
	// Owner included (was COND_SimulatedOnly): the autonomous client no longer runs a local state machine, so the
	// server's phase is the only thing that drives its own 1P / 3P swing, block and stagger presentation.
	DOREPLIFETIME(UAshenCombatComponent, ReplicatedAttackState);
}

bool UAshenCombatComponent::ShouldForwardInputToServer() const
{
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	return OwnerPawn && !OwnerPawn->HasAuthority() && OwnerPawn->IsLocallyControlled();
}

FVector UAshenCombatComponent::SanitizeDodgeDirection(const FVector& InDirection)
{
	if (InDirection.ContainsNaN())
	{
		return FVector::ZeroVector;
	}
	FVector Flat(InDirection.X, InDirection.Y, 0.f);
	if (!Flat.Normalize())
	{
		return FVector::ZeroVector;
	}
	return Flat;
}

void UAshenCombatComponent::ServerRequestAttackPressed_Implementation()
{
	RequestAttackPressed();
}

void UAshenCombatComponent::ServerRequestAttackReleased_Implementation()
{
	RequestAttackReleased();
}

void UAshenCombatComponent::ServerStartBlock_Implementation()
{
	StartBlock();
}

void UAshenCombatComponent::ServerStopBlock_Implementation()
{
	StopBlock();
}

void UAshenCombatComponent::ServerRequestPushOrBash_Implementation()
{
	RequestPushOrBash();
}

void UAshenCombatComponent::ServerRequestDodgeStep_Implementation(FVector_NetQuantizeNormal WorldDirection)
{
	RequestDodgeStep(SanitizeDodgeDirection(WorldDirection));
}

void UAshenCombatComponent::MulticastPlayCombatImpactFX_Implementation(FAshenImpactCueNet Cue)
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer || !EquippedWeapon)
	{
		return;
	}
	const FAshenImpactCue FullCue = Cue.ToCue();
	if (UAshenAudioSubsystem* AudioSub = World->GetSubsystem<UAshenAudioSubsystem>())
	{
		AudioSub->PlayImpactCue(EquippedWeapon, FullCue);
	}
	if (UAshenCombatVFXSubsystem* VfxSub = World->GetSubsystem<UAshenCombatVFXSubsystem>())
	{
		VfxSub->PlayImpactVFX(EquippedWeapon, FullCue, GetOwner());
	}
}

void UAshenCombatComponent::BeginPlay()
{
	Super::BeginPlay();

	if (!EquippedWeapon)
	{
		if (!DefaultWeaponAsset.IsNull())
		{
			EquippedWeapon = DefaultWeaponAsset.LoadSynchronous();
		}
		if (!EquippedWeapon)
		{
			UE_LOG(LogAshenCombat, Error, TEXT("UAshenCombatComponent::BeginPlay: Failed to load DefaultWeaponAsset '%s' (no silent C++ fallback)."),
				*DefaultWeaponAsset.ToString());
		}
	}
	if (EquippedWeapon)
	{
		SetEquippedWeapon(EquippedWeapon);
	}
	static const TCHAR* PushDecayCurvePath = TEXT("/Game/Data/Combat/Curve_PushStaggerDecay.Curve_PushStaggerDecay");
	CachedPushStaggerDecayCurve = LoadObject<UCurveFloat>(nullptr, PushDecayCurvePath);
	if (!CachedPushStaggerDecayCurve)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("UAshenCombatComponent::BeginPlay: Missing required push decay curve '%s' (run tools/ue5_build_combat_curves.py)."), PushDecayCurvePath);
	}
}

void UAshenCombatComponent::SetEquippedWeapon(UWeaponDataAsset* NewWeapon)
{
	EquippedWeapon = NewWeapon;
	if (UWorld* World = GetWorld())
	{
		if (UAshenAudioSubsystem* AudioSub = World->GetSubsystem<UAshenAudioSubsystem>())
		{
			AudioSub->PreloadWeaponAudio(EquippedWeapon);
		}
		if (UAshenCombatVFXSubsystem* VfxSub = World->GetSubsystem<UAshenCombatVFXSubsystem>())
		{
			VfxSub->PreloadWeaponVFX(EquippedWeapon);
		}
	}
}

void UAshenCombatComponent::InitializeCombat(UAbilitySystemComponent* InASC, UAshenAttributeSet* InAttributes)
{
	ASC = InASC;
	Attributes = InAttributes;
	SyncCombatTags();
	PublishReplicatedAttackState();
	OnCombatPhaseChanged.Broadcast(CurrentPhase, CurrentAttack);
}

void UAshenCombatComponent::SetDead(bool bInDead)
{
	bIsDead = bInDead;
	if (bIsDead)
	{
		bAttackButtonHeld = false;
		bBlockButtonHeld = false;
		bInParryWindow = false;
		bIsPostureBrokenStagger = false;
		bUsingComboGraphAttack = false;
		bPendingHeavyPromotion = false;
		bBufferedComboAttack = false;
		bBufferedComboIsHeavy = false;
		bBufferedPushAttack = false;
		CurrentComboNodeIndex = INDEX_NONE;
		LastCompletedNodeIndex = INDEX_NONE;
		PromotionOriginNodeIndex = INDEX_NONE;
		ComboGraceRemaining = 0.f;
		CurrentAttack = EAshenAttackVector::None;
		QueuedAttack = EAshenAttackVector::None;
		CurrentPhase = EAshenCombatPhase::Idle;
		if (HasCombatAuthority())
		{
			BattleSurgeEndServerTime = -1.f;
			BattleSurgeActiveDuration = 0.f;
		}
		bWasBattleSurgeActive = false;
		bBattleSurgeAwardedThisSwing = false;
		SyncCombatTags();
	}
}

void UAshenCombatComponent::SetDisarmed(bool bInDisarmed)
{
	bIsDisarmed = bInDisarmed;
	if (bIsDisarmed && !bIsDead)
	{
		ForceCancelActionForSkill();
	}
}

void UAshenCombatComponent::ResetCombatState()
{
	bIsDead = false;
	bIsDisarmed = false;
	bAttackButtonHeld = false;
	bBlockButtonHeld = false;
	bIsHeavyAttack = false;
	bInParryWindow = false;
	bIsPostureBrokenStagger = false;
	bIsParriedStagger = false;
	bUsingComboGraphAttack = false;
	bPendingHeavyPromotion = false;
	bBufferedComboAttack = false;
	bBufferedComboIsHeavy = false;
	bBufferedPushAttack = false;
	CurrentComboNodeIndex = INDEX_NONE;
	LastCompletedNodeIndex = INDEX_NONE;
	PromotionOriginNodeIndex = INDEX_NONE;
	ComboGraceRemaining = 0.f;
	AttackButtonHoldSeconds = 0.f;
	BufferedHoldSeconds = 0.f;
	HitstopTimer = 0.f;
	DodgeCooldownRemaining = 0.f;
	ChillTimeRemaining = 0.f;
	CurrentAttack = EAshenAttackVector::None;
	QueuedAttack = EAshenAttackVector::None;
	HitActorsThisSwing.Reset();
	bHasPrevSweepTip = false;
	bHasLockedSweepAim = false;
	PoiseRemaining = 0.f;
	PendingExtraWindupSeconds = 0.f;
	LastAppliedExtraWindupSeconds = 0.f;
	RecentFlinchTimes.Reset();
	ConsecutiveFlinches = 0;
	if (HasCombatAuthority())
	{
		BattleSurgeMeter = 0.f;
		BattleSurgeEndServerTime = -1.f;
		BattleSurgeActiveDuration = 0.f;
	}
	bWasBattleSurgeActive = false;
	bBattleSurgeAwardedThisSwing = false;
	bTellStartedThisSwing = false;
	TellStartPhaseElapsed = -1.f;
	Telemetry = FAshenCombatTelemetry();
	if (Attributes)
	{
		Attributes->SetHealth(Attributes->GetMaxHealth());
		Attributes->SetStamina(Attributes->GetMaxStamina());
		Attributes->SetMana(Attributes->GetMaxMana());
		Attributes->SetPosture(Attributes->GetMaxPosture());
	}
	TransitionPhase(EAshenCombatPhase::Idle);
}

void UAshenCombatComponent::ForceCancelActionForSkill()
{
	if (bIsDead || CurrentPhase == EAshenCombatPhase::Staggered)
	{
		return;
	}

	bAttackButtonHeld = false;
	bBlockButtonHeld = false;
	bIsHeavyAttack = false;
	bInParryWindow = false;
	bUsingComboGraphAttack = false;
	bPendingHeavyPromotion = false;
	bBufferedComboAttack = false;
	bBufferedComboIsHeavy = false;
	bBufferedPushAttack = false;
	CurrentComboNodeIndex = INDEX_NONE;
	PromotionOriginNodeIndex = INDEX_NONE;
	AttackButtonHoldSeconds = 0.f;
	BufferedHoldSeconds = 0.f;
	CurrentAttack = EAshenAttackVector::None;
	QueuedAttack = EAshenAttackVector::None;
	HitActorsThisSwing.Reset();
	bHasPrevSweepTip = false;

	if (CurrentPhase != EAshenCombatPhase::Idle)
	{
		TransitionPhase(EAshenCombatPhase::Idle);
	}
}

void UAshenCombatComponent::ApplyChill(float DurationSeconds)
{
	if (bIsDead || DurationSeconds <= 0.f)
	{
		return;
	}

	const bool bWasChilled = (ChillTimeRemaining > 0.f);
	ChillTimeRemaining = FMath::Max(ChillTimeRemaining, DurationSeconds);
	if (!bWasChilled)
	{
		SyncCombatTags();
	}
}

const FAshenComboNode* UAshenCombatComponent::GetActiveComboNode() const
{
	if (bUsingComboGraphAttack && EquippedWeapon)
	{
		return EquippedWeapon->GetComboNode(CurrentComboNodeIndex);
	}
	return nullptr;
}

FName UAshenCombatComponent::GetCurrentComboNodeId() const
{
	if (const FAshenComboNode* Node = GetActiveComboNode())
	{
		return Node->NodeId;
	}
	return NAME_None;
}

FString UAshenCombatComponent::GetCurrentComboDisplayName() const
{
	if (const FAshenComboNode* Node = GetActiveComboNode())
	{
		return Node->DisplayName;
	}
	return FString();
}

bool UAshenCombatComponent::IsPushAttackActive() const
{
	return bUsingComboGraphAttack && EquippedWeapon && CurrentComboNodeIndex == EquippedWeapon->GetPushAttackNodeIndex();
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

	if (ChillTimeRemaining > 0.f)
	{
		ChillTimeRemaining = FMath::Max(0.f, ChillTimeRemaining - DeltaTime);
		if (ChillTimeRemaining <= 0.f)
		{
			SyncCombatTags();
		}
	}

	if (CurrentPhase == EAshenCombatPhase::Idle && ComboGraceRemaining > 0.f)
	{
		ComboGraceRemaining = FMath::Max(0.f, ComboGraceRemaining - DeltaTime);
		if (ComboGraceRemaining <= 0.f)
		{
			LastCompletedNodeIndex = INDEX_NONE;
		}
	}

	if (PoiseRemaining > 0.f)
	{
		PoiseRemaining = FMath::Max(0.f, PoiseRemaining - DeltaTime);
	}

	// Battle Surge expires on server world time (never extended by hitstop or chill); sync tags on both start and expiry (incl. clients).
	const bool bSurgeActiveNow = IsBattleSurgeActive();
	if (bSurgeActiveNow != bWasBattleSurgeActive)
	{
		bWasBattleSurgeActive = bSurgeActiveNow;
		SyncCombatTags();
	}

	// Hitstop micro-freeze (pauses swing progression briefly on impact for tactile weight)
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

	if (bAttackButtonHeld)
	{
		AttackButtonHoldSeconds += DeltaTime;
		if (bBufferedComboAttack)
		{
			BufferedHoldSeconds += DeltaTime;
			if (EquippedWeapon && BufferedHoldSeconds >= EquippedWeapon->HeavyHoldThresholdSeconds)
			{
				bBufferedComboIsHeavy = true;
			}
		}
		if (bUsingComboGraphAttack && EquippedWeapon && CurrentComboNodeIndex == EquippedWeapon->GetPushNodeIndex() && AttackButtonHoldSeconds >= 0.13f)
		{
			// Vermintide 2 RMB + Hold LMB automatically chains Push -> Push-Attack!
			bBufferedPushAttack = true;
		}
	}

	// State machine advancement (Chilled slows swing cadence by 25%)
	const float ActionDt = (ChillTimeRemaining > 0.f) ? (DeltaTime * 0.75f) : DeltaTime;
	if (CurrentPhase == EAshenCombatPhase::Windup)
	{
		PhaseElapsed += ActionDt;

		if (!bTellStartedThisSwing && IsInParryableTell())
		{
			bTellStartedThisSwing = true;
			TellStartPhaseElapsed = PhaseElapsed;
		}

		if (bUsingComboGraphAttack && EquippedWeapon)
		{
			// Seamless Light -> Heavy promotion when LMB stays held past HeavyHoldThresholdSeconds
			if (bPendingHeavyPromotion && bAttackButtonHeld && AttackButtonHoldSeconds >= EquippedWeapon->HeavyHoldThresholdSeconds)
			{
				const int32 HeavyIdx = EquippedWeapon->ResolveNextNodeIndex(PromotionOriginNodeIndex, true);
				if (HeavyIdx != INDEX_NONE && HeavyIdx != CurrentComboNodeIndex)
				{
					PromoteWindupToHeavyNode(HeavyIdx);
				}
				else
				{
					bPendingHeavyPromotion = false;
				}
			}

			if (bIsHeavyAttack && bAttackButtonHeld)
			{
				const float MaxCharge = FMath::Max(PhaseDuration, EquippedWeapon->MaxHeavyChargeSeconds);
				const float ChargeDenom = FMath::Max(0.05f, MaxCharge - EquippedWeapon->HeavyHoldThresholdSeconds);
				HeavyChargeAlpha = FMath::Clamp((PhaseElapsed - EquippedWeapon->HeavyHoldThresholdSeconds) / ChargeDenom, 0.f, 1.f);
				if (PhaseElapsed >= MaxCharge)
				{
					TransitionPhase(EAshenCombatPhase::Active);
				}
			}
			else if (PhaseElapsed >= PhaseDuration)
			{
				TransitionPhase(EAshenCombatPhase::Active);
			}
		}
		else
		{
			// Legacy AI vector windup
			if (PhaseElapsed >= PhaseDuration)
			{
				TransitionPhase(EAshenCombatPhase::Active);
			}
		}
	}
	else if (CurrentPhase == EAshenCombatPhase::Active)
	{
		PhaseElapsed += DeltaTime;
		if (!bSwingSfxPlayedThisAttack && PhaseElapsed >= SwingSfxTriggerActiveTime)
		{
			DispatchPendingSwingWhoosh();
		}
		PerformActiveBladeSweep();

		if (CurrentPhase == EAshenCombatPhase::Active && PhaseElapsed >= PhaseDuration)
		{
			TransitionPhase(EAshenCombatPhase::Recovery);
		}
	}
	else if (CurrentPhase == EAshenCombatPhase::Recovery)
	{
		PhaseElapsed += DeltaTime;

		float CancelFrac = (CurrentAttack == EAshenAttackVector::Kick) ? 1.0f : 0.65f;
		if (const FAshenComboNode* ActiveNode = GetActiveComboNode())
		{
			CancelFrac = FMath::Clamp(ActiveNode->ChainCancelFraction, 0.20f, 0.90f);
		}

		if (PhaseElapsed >= PhaseDuration * CancelFrac)
		{
			if (bBufferedPushAttack && EquippedWeapon && EquippedWeapon->GetPushAttackNodeIndex() != INDEX_NONE)
			{
				const int32 Origin = CurrentComboNodeIndex;
				bBufferedPushAttack = false;
				bBufferedComboAttack = false;
				bBufferedComboIsHeavy = false;
				BeginComboNode(EquippedWeapon->GetPushAttackNodeIndex(), Origin, false);
				return;
			}
			else if (bBufferedComboAttack && EquippedWeapon)
			{
				const bool bWantHeavy = bBufferedComboIsHeavy;
				const int32 Origin = CurrentComboNodeIndex;
				const float CarryHold = BufferedHoldSeconds;
				bBufferedComboAttack = false;
				bBufferedComboIsHeavy = false;
				BufferedHoldSeconds = 0.f;

				const int32 NextIdx = EquippedWeapon->ResolveNextNodeIndex(Origin, bWantHeavy);
				if (BeginComboNode(NextIdx, Origin, !bWantHeavy && bAttackButtonHeld))
				{
					if (!bWantHeavy && bAttackButtonHeld)
					{
						AttackButtonHoldSeconds = CarryHold;
					}
					return;
				}
			}
			else if (QueuedAttack != EAshenAttackVector::None)
			{
				const EAshenAttackVector Next = QueuedAttack;
				QueuedAttack = EAshenAttackVector::None;
				BeginAttack(Next);
				return;
			}
		}

		if (PhaseElapsed >= PhaseDuration)
		{
			if (bUsingComboGraphAttack)
			{
				LastCompletedNodeIndex = CurrentComboNodeIndex;
				ComboGraceRemaining = EquippedWeapon ? EquippedWeapon->ComboResetGraceSeconds : 0.28f;
			}

			if (bBlockButtonHeld)
			{
				StartBlock();
			}
			else
			{
				CurrentAttack = EAshenAttackVector::None;
				CurrentComboNodeIndex = INDEX_NONE;
				bUsingComboGraphAttack = false;
				bPendingHeavyPromotion = false;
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
			bIsParriedStagger = false;
			if (bWasBroken && Attributes)
			{
				Attributes->SetPosture(Attributes->GetMaxPosture() * 0.75f);
			}
			CurrentAttack = EAshenAttackVector::None;
			CurrentComboNodeIndex = INDEX_NONE;
			bUsingComboGraphAttack = false;
			TransitionPhase(EAshenCombatPhase::Idle);
		}
	}

	TickRegeneration(DeltaTime);
}

void UAshenCombatComponent::RequestAttackPressed()
{
	if (!HasCombatAuthority())
	{
		if (ShouldForwardInputToServer())
		{
			ServerRequestAttackPressed();
		}
		return;
	}
	if (bIsDead || !EquippedWeapon || CurrentPhase == EAshenCombatPhase::Staggered || IsKicking())
	{
		return;
	}

	bAttackButtonHeld = true;
	AttackButtonHoldSeconds = 0.f;

	// 1. RMB + LMB while Blocking -> Push from the sword guard (hold LMB to chain automatically into Push-Attack!)
	if (CurrentPhase == EAshenCombatPhase::Blocking)
	{
		const int32 PushIdx = EquippedWeapon->GetPushNodeIndex();
		if (PushIdx != INDEX_NONE && EquippedWeapon->GetComboNode(PushIdx))
		{
			bBufferedPushAttack = false;
			BeginComboNode(PushIdx, INDEX_NONE, false);
			return;
		}
	}

	// 2. From Idle -> immediately start Light opener (or grace-window follow-up), allowing smooth Heavy promotion if held!
	if (CurrentPhase == EAshenCombatPhase::Idle)
	{
		const int32 Origin = (ComboGraceRemaining > 0.f) ? LastCompletedNodeIndex : INDEX_NONE;
		const int32 NextLightIdx = EquippedWeapon->ResolveNextNodeIndex(Origin, false);
		if (NextLightIdx != INDEX_NONE)
		{
			BeginComboNode(NextLightIdx, Origin, true);
		}
		return;
	}

	// 3. Mid-Push -> pressing LMB again buffers Push-Attack!
	if (bUsingComboGraphAttack && CurrentComboNodeIndex == EquippedWeapon->GetPushNodeIndex())
	{
		bBufferedPushAttack = true;
		return;
	}

	// 4. Mid-Swing (Late Windup >= 45%, Active, or Recovery) -> buffer next combo link (accumulates hold for Heavy branch!)
	const bool bInLateWindup = (CurrentPhase == EAshenCombatPhase::Windup && bUsingComboGraphAttack && GetPhaseAlpha() >= 0.45f);
	if (bInLateWindup || CurrentPhase == EAshenCombatPhase::Active || CurrentPhase == EAshenCombatPhase::Recovery)
	{
		bBufferedComboAttack = true;
		bBufferedComboIsHeavy = false;
		BufferedHoldSeconds = 0.f;
	}
}

void UAshenCombatComponent::RequestAttackReleased()
{
	if (!HasCombatAuthority())
	{
		if (ShouldForwardInputToServer())
		{
			ServerRequestAttackReleased();
		}
		return;
	}
	bAttackButtonHeld = false;
	bPendingHeavyPromotion = false;

	if (bIsDead)
	{
		return;
	}

	if (CurrentPhase == EAshenCombatPhase::Windup && bIsHeavyAttack && PhaseElapsed >= PhaseDuration * 0.85f)
	{
		TransitionPhase(EAshenCombatPhase::Active);
	}
}

bool UAshenCombatComponent::RequestLightAttack()
{
	if (!HasCombatAuthority() || bIsDead || !EquippedWeapon || CurrentPhase == EAshenCombatPhase::Staggered || IsKicking())
	{
		return false;
	}

	if (CurrentPhase == EAshenCombatPhase::Blocking)
	{
		return RequestPushOrBash();
	}

	if (CurrentPhase == EAshenCombatPhase::Idle)
	{
		const int32 Origin = (ComboGraceRemaining > 0.f) ? LastCompletedNodeIndex : INDEX_NONE;
		const int32 NextIdx = EquippedWeapon->ResolveNextNodeIndex(Origin, false);
		return BeginComboNode(NextIdx, Origin, false);
	}

	if (CurrentPhase == EAshenCombatPhase::Active || CurrentPhase == EAshenCombatPhase::Recovery)
	{
		if (bUsingComboGraphAttack && CurrentComboNodeIndex == EquippedWeapon->GetPushNodeIndex())
		{
			bBufferedPushAttack = true;
			return true;
		}
		bBufferedComboAttack = true;
		bBufferedComboIsHeavy = false;
		BufferedHoldSeconds = 0.f;
		return true;
	}

	return false;
}

bool UAshenCombatComponent::RequestHeavyAttack()
{
	if (!HasCombatAuthority() || bIsDead || !EquippedWeapon || CurrentPhase == EAshenCombatPhase::Staggered || IsKicking())
	{
		return false;
	}

	if (CurrentPhase == EAshenCombatPhase::Idle || CurrentPhase == EAshenCombatPhase::Blocking)
	{
		const int32 Origin = (CurrentPhase == EAshenCombatPhase::Idle && ComboGraceRemaining > 0.f) ? LastCompletedNodeIndex : INDEX_NONE;
		const int32 NextIdx = EquippedWeapon->ResolveNextNodeIndex(Origin, true);
		return BeginComboNode(NextIdx, Origin, false);
	}

	if (CurrentPhase == EAshenCombatPhase::Windup && bPendingHeavyPromotion)
	{
		const int32 HeavyIdx = EquippedWeapon->ResolveNextNodeIndex(PromotionOriginNodeIndex, true);
		if (HeavyIdx != INDEX_NONE)
		{
			PromoteWindupToHeavyNode(HeavyIdx);
			return true;
		}
	}

	if (CurrentPhase == EAshenCombatPhase::Active || CurrentPhase == EAshenCombatPhase::Recovery)
	{
		if (bUsingComboGraphAttack && CurrentComboNodeIndex == EquippedWeapon->GetPushNodeIndex())
		{
			bBufferedPushAttack = true;
			return true;
		}
		bBufferedComboAttack = true;
		bBufferedComboIsHeavy = true;
		BufferedHoldSeconds = EquippedWeapon->HeavyHoldThresholdSeconds;
		return true;
	}

	return false;
}

bool UAshenCombatComponent::RequestPushOrBash()
{
	if (!HasCombatAuthority())
	{
		if (ShouldForwardInputToServer())
		{
			ServerRequestPushOrBash();
			return true;
		}
		return false;
	}
	if (bIsDead || !EquippedWeapon || CurrentPhase == EAshenCombatPhase::Staggered || IsKicking())
	{
		return false;
	}
	const int32 PushIdx = EquippedWeapon->GetPushNodeIndex();
	if (PushIdx == INDEX_NONE || !EquippedWeapon->GetComboNode(PushIdx))
	{
		return false;
	}
	if (CurrentPhase == EAshenCombatPhase::Idle || CurrentPhase == EAshenCombatPhase::Blocking ||
		(CurrentPhase == EAshenCombatPhase::Recovery && PhaseElapsed >= PhaseDuration * 0.35f))
	{
		bBufferedPushAttack = false;
		return BeginComboNode(PushIdx, INDEX_NONE, false);
	}
	return false;
}

bool UAshenCombatComponent::RequestPushAttack()
{
	if (!HasCombatAuthority() || bIsDead || !EquippedWeapon || CurrentPhase == EAshenCombatPhase::Staggered || IsKicking())
	{
		return false;
	}
	const int32 PushIdx = EquippedWeapon->GetPushNodeIndex();
	const int32 PushAtkIdx = EquippedWeapon->GetPushAttackNodeIndex();
	if (PushAtkIdx == INDEX_NONE || !EquippedWeapon->GetComboNode(PushAtkIdx))
	{
		return false;
	}

	if (bUsingComboGraphAttack && CurrentComboNodeIndex == PushIdx)
	{
		bBufferedPushAttack = true;
		return true;
	}

	if (CurrentPhase == EAshenCombatPhase::Idle || CurrentPhase == EAshenCombatPhase::Blocking)
	{
		return BeginComboNode(PushAtkIdx, PushIdx, false);
	}
	return false;
}

bool UAshenCombatComponent::BeginComboNode(int32 NodeIndex, int32 OriginNodeIndex, bool bAllowHeavyPromotion)
{
	if (!HasCombatAuthority() || bIsDead || !EquippedWeapon)
	{
		return false;
	}

	const FAshenComboNode* Node = EquippedWeapon->GetComboNode(NodeIndex);
	if (!Node)
	{
		return false;
	}

	if (Attributes)
	{
		if (Attributes->GetStamina() < 4.f)
		{
			RecordCombatEvent(TEXT("LOW STAMINA"));
			return false;
		}
		Attributes->SetStamina(FMath::Max(0.f, Attributes->GetStamina() - Node->StaminaCost));
		TimeSinceStaminaUse = 0.f;
	}

	bUsingComboGraphAttack = true;
	CurrentComboNodeIndex = NodeIndex;
	PromotionOriginNodeIndex = OriginNodeIndex;
	bPendingHeavyPromotion = bAllowHeavyPromotion && !Node->bIsHeavyNode;
	bBufferedComboAttack = false;
	bBufferedComboIsHeavy = false;
	bBufferedPushAttack = false;
	QueuedAttack = EAshenAttackVector::None;
	ComboGraceRemaining = 0.f;

	CurrentAttack = Node->SwingVector;
	bIsHeavyAttack = Node->bIsHeavyNode;
	HeavyChargeAlpha = 0.f;
	bInParryWindow = false;
	HitActorsThisSwing.Reset();
	bHasPrevSweepTip = false;
	bBattleSurgeAwardedThisSwing = false;

	PhaseDuration = ComputeWindupDuration(Node->WindupTime);
	TransitionPhase(EAshenCombatPhase::Windup);
	return true;
}

void UAshenCombatComponent::PromoteWindupToHeavyNode(int32 HeavyNodeIndex)
{
	if (!EquippedWeapon)
	{
		return;
	}
	const FAshenComboNode* OldNode = EquippedWeapon->GetComboNode(CurrentComboNodeIndex);
	const FAshenComboNode* HeavyNode = EquippedWeapon->GetComboNode(HeavyNodeIndex);
	if (!HeavyNode)
	{
		bPendingHeavyPromotion = false;
		return;
	}

	// Deduct only the delta stamina between Light and Heavy node
	if (Attributes && OldNode)
	{
		const float ExtraCost = FMath::Max(0.f, HeavyNode->StaminaCost - OldNode->StaminaCost);
		if (ExtraCost > 0.f)
		{
			Attributes->SetStamina(FMath::Max(0.f, Attributes->GetStamina() - ExtraCost));
			TimeSinceStaminaUse = 0.f;
		}
	}

	CurrentComboNodeIndex = HeavyNodeIndex;
	CurrentAttack = HeavyNode->SwingVector;
	bIsHeavyAttack = true;
	bPendingHeavyPromotion = false;

	PhaseDuration = ComputeWindupDuration(HeavyNode->WindupTime);
	bTellStartedThisSwing = false; // New, longer windup: its tell starts (and is measured) afresh

	SyncCombatTags();
	PublishReplicatedAttackState();
	OnCombatPhaseChanged.Broadcast(EAshenCombatPhase::Windup, CurrentAttack);
}

bool UAshenCombatComponent::CanAcceptAttackVector(EAshenAttackVector Vector) const
{
	if (bIsDead || bIsDisarmed || !EquippedWeapon || Vector == EAshenAttackVector::None || CurrentPhase == EAshenCombatPhase::Staggered)
	{
		return false;
	}
	if (Vector == EAshenAttackVector::Kick && IsKicking())
	{
		return false;
	}
	return CurrentPhase == EAshenCombatPhase::Idle
		|| CurrentPhase == EAshenCombatPhase::Blocking
		|| CurrentPhase == EAshenCombatPhase::Active
		|| CurrentPhase == EAshenCombatPhase::Recovery;
}

bool UAshenCombatComponent::HasMinimumAttackStamina() const
{
	return !Attributes || Attributes->GetStamina() >= 4.f;
}

bool UAshenCombatComponent::IsPackAlly(const AActor* Attacker, const AActor* Target)
{
	const AAshenEnemyCharacter* AttackerEnemy = Cast<AAshenEnemyCharacter>(Attacker);
	const AAshenEnemyCharacter* TargetEnemy = Cast<AAshenEnemyCharacter>(Target);
	return AttackerEnemy && TargetEnemy && AttackerEnemy != TargetEnemy
		&& !AttackerEnemy->IsRivalClimber() && !TargetEnemy->IsRivalClimber();
}

float UAshenCombatComponent::ComputeKickKnockdownForce() const
{
	if (!EquippedWeapon)
	{
		return 0.f;
	}
	const FAshenAttackProfile& KickProf = EquippedWeapon->GetAttackProfile(EAshenAttackVector::Kick);
	if (!KickProf.bCanKnockdownRagdoll)
	{
		return 0.f;
	}
	const float AttackerStr = Attributes ? Attributes->GetStrength() : 10.f;
	return KickProf.BaseKnockdownForce + FMath::Max(0.f, AttackerStr - 10.f) * KickProf.KnockdownForcePerStrength;
}

void UAshenCombatComponent::RequestAttackVector(EAshenAttackVector Vector)
{
	if (!CanAcceptAttackVector(Vector))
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
	if (!HasCombatAuthority() || bIsDead || bIsDisarmed || !EquippedWeapon)
	{
		return;
	}

	const FAshenAttackProfile& Profile = EquippedWeapon->GetAttackProfile(Vector);

	if (Attributes)
	{
		if (!HasMinimumAttackStamina())
		{
			RecordCombatEvent(TEXT("LOW STAMINA"));
			return;
		}
		Attributes->SetStamina(FMath::Max(0.f, Attributes->GetStamina() - Profile.StaminaCost));
		TimeSinceStaminaUse = 0.f;
	}

	bUsingComboGraphAttack = false;
	CurrentComboNodeIndex = INDEX_NONE;
	bPendingHeavyPromotion = false;
	bBufferedComboAttack = false;
	bBufferedPushAttack = false;

	CurrentAttack = Vector;
	QueuedAttack = EAshenAttackVector::None;
	bIsHeavyAttack = false;
	HeavyChargeAlpha = 0.f;
	bInParryWindow = false;
	HitActorsThisSwing.Reset();
	bHasPrevSweepTip = false;
	bBattleSurgeAwardedThisSwing = false;

	LastAppliedExtraWindupSeconds = PendingExtraWindupSeconds;
	PendingExtraWindupSeconds = 0.f;
	PhaseDuration = ComputeWindupDuration(Profile.WindupTime) + LastAppliedExtraWindupSeconds;
	TransitionPhase(EAshenCombatPhase::Windup);
}

void UAshenCombatComponent::StartBlock()
{
	if (!HasCombatAuthority())
	{
		if (ShouldForwardInputToServer())
		{
			ServerStartBlock();
		}
		return;
	}
	if (bIsDead || bIsDisarmed || CurrentPhase == EAshenCombatPhase::Staggered)
	{
		return;
	}

	bBlockButtonHeld = true;
	NoteSelfAction();

	// Vermintide Block-Cancel: cleanly cancel out of Idle, any Windup (including Heavy charge!), or Recovery (>= 20%)!
	const bool bCanBlockCancel =
		(CurrentPhase == EAshenCombatPhase::Idle) ||
		(CurrentPhase == EAshenCombatPhase::Windup && bUsingComboGraphAttack) ||
		(CurrentPhase == EAshenCombatPhase::Recovery && PhaseElapsed >= PhaseDuration * 0.20f);

	if (bCanBlockCancel)
	{
		CurrentAttack = EAshenAttackVector::None;
		QueuedAttack = EAshenAttackVector::None;
		CurrentComboNodeIndex = INDEX_NONE;
		LastCompletedNodeIndex = INDEX_NONE;
		ComboGraceRemaining = 0.f;
		bUsingComboGraphAttack = false;
		bPendingHeavyPromotion = false;
		bBufferedComboAttack = false;
		bBufferedComboIsHeavy = false;
		bBufferedPushAttack = false;
		bIsHeavyAttack = false;
		HeavyChargeAlpha = 0.f;

		const float BaseParry = EquippedWeapon ? EquippedWeapon->BaseParryWindowSeconds : 0.22f;
		const float PerceptionBonus = Attributes ? Attributes->GetParryWindowBonusSeconds() : 0.f;
		ParryWindowRemaining = BaseParry + PerceptionBonus;
		bInParryWindow = (ParryWindowRemaining > 0.001f);

		TransitionPhase(EAshenCombatPhase::Blocking);
		if (bInParryWindow)
		{
			RecordCombatEvent(FString::Printf(TEXT("TIMED PARRY WINDOW (%.0fms)"), ParryWindowRemaining * 1000.f));
		}
	}
}

void UAshenCombatComponent::StopBlock()
{
	if (!HasCombatAuthority())
	{
		if (ShouldForwardInputToServer())
		{
			ServerStopBlock();
		}
		return;
	}
	bBlockButtonHeld = false;
	bInParryWindow = false;
	if (!bIsDead && CurrentPhase == EAshenCombatPhase::Blocking)
	{
		TransitionPhase(EAshenCombatPhase::Idle);
	}
}

bool UAshenCombatComponent::RequestFeint()
{
	if (!HasCombatAuthority() || bIsDead || CurrentPhase != EAshenCombatPhase::Windup || !EquippedWeapon)
	{
		return false;
	}

	if (Attributes)
	{
		float BaseCost = EquippedWeapon->GetAttackProfile(CurrentAttack).StaminaCost;
		if (const FAshenComboNode* Node = GetActiveComboNode())
		{
			BaseCost = Node->StaminaCost;
		}
		const float Refund = BaseCost * EquippedWeapon->FeintStaminaRefundRatio;
		Attributes->SetStamina(FMath::Min(Attributes->GetMaxStamina(), Attributes->GetStamina() + Refund));
	}

	bAttackButtonHeld = false;
	bIsHeavyAttack = false;
	HeavyChargeAlpha = 0.f;
	bUsingComboGraphAttack = false;
	bPendingHeavyPromotion = false;
	bBufferedComboAttack = false;
	bBufferedPushAttack = false;
	CurrentComboNodeIndex = INDEX_NONE;
	LastCompletedNodeIndex = INDEX_NONE;
	CurrentAttack = EAshenAttackVector::None;
	QueuedAttack = EAshenAttackVector::None;
	TransitionPhase(EAshenCombatPhase::Idle);
	RecordCombatEvent(TEXT("FEINT CANCEL"));
	return true;
}

bool UAshenCombatComponent::RequestDodgeStep(const FVector& WorldDirection)
{
	if (!HasCombatAuthority())
	{
		// Optimistic ack for local-only camera/whoosh feedback; the server re-validates cooldown, stamina and grounding.
		if (ShouldForwardInputToServer() && !bIsDead && CurrentPhase != EAshenCombatPhase::Staggered)
		{
			ServerRequestDodgeStep(SanitizeDodgeDirection(WorldDirection));
			return true;
		}
		return false;
	}
	if (bIsDead || DodgeCooldownRemaining > 0.f || CurrentPhase == EAshenCombatPhase::Staggered)
	{
		return false;
	}

	ACharacter* OwnerChar = Cast<ACharacter>(GetOwner());
	if (!OwnerChar || !OwnerChar->GetCharacterMovement() || !OwnerChar->GetCharacterMovement()->IsMovingOnGround())
	{
		return false;
	}

	const float DodgeCost = 14.f;
	if (Attributes)
	{
		if (Attributes->GetStamina() < 6.f)
		{
			RecordCombatEvent(TEXT("LOW STAMINA"));
			return false;
		}
		Attributes->SetStamina(FMath::Max(0.f, Attributes->GetStamina() - DodgeCost));
		TimeSinceStaminaUse = 0.f;
	}

	// Dodge cancels Windup cleanly (while preserving Block if holding RMB — classic Vermintide dodge-while-blocking!)
	if (CurrentPhase == EAshenCombatPhase::Windup)
	{
		bInParryWindow = false;
		bPendingHeavyPromotion = false;
		bUsingComboGraphAttack = false;
		CurrentComboNodeIndex = INDEX_NONE;
		CurrentAttack = EAshenAttackVector::None;
		TransitionPhase(bBlockButtonHeld ? EAshenCombatPhase::Blocking : EAshenCombatPhase::Idle);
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
	const FVector LaunchVel = Dir * (720.f * AgilityMult) + FVector(0.f, 0.f, 105.f);
	OwnerChar->LaunchCharacter(LaunchVel, true, true);

	DodgeCooldownRemaining = 0.45f;
	RecordCombatEvent(TEXT("DODGE-STEP"));
	return true;
}

void UAshenCombatComponent::TriggerStagger(float DurationSeconds, bool bPostureBroken, const FString& EventBanner, bool bFromParry)
{
	if (bIsDead)
	{
		return;
	}

	bAttackButtonHeld = false;
	bBlockButtonHeld = false;
	bIsHeavyAttack = false;
	bInParryWindow = false;
	bIsPostureBrokenStagger = bPostureBroken;
	bIsParriedStagger = bFromParry;
	bUsingComboGraphAttack = false;
	bPendingHeavyPromotion = false;
	bBufferedComboAttack = false;
	bBufferedComboIsHeavy = false;
	bBufferedPushAttack = false;
	CurrentComboNodeIndex = INDEX_NONE;
	LastCompletedNodeIndex = INDEX_NONE;
	ComboGraceRemaining = 0.f;
	CurrentAttack = EAshenAttackVector::None;
	QueuedAttack = EAshenAttackVector::None;
	PhaseDuration = FMath::Max(0.25f, DurationSeconds);
	TransitionPhase(EAshenCombatPhase::Staggered);

	if (!EventBanner.IsEmpty())
	{
		RecordCombatEvent(EventBanner);
	}
}

bool UAshenCombatComponent::IsMetalArmorHit(FName HitBoneName) const
{
	if (bHasMetalHelm && !HitBoneName.IsNone())
	{
		const FString BoneStr = HitBoneName.ToString().ToLower();
		if (BoneStr.Contains(TEXT("head")) || BoneStr.Contains(TEXT("neck")))
		{
			return true;
		}
	}
	return bHasMetalArmor;
}

bool UAshenCombatComponent::ApplyGroundedStaggerSlide(ACharacter* TargetChar, const FVector& PushDir2D, float PeakSpeedCmPerSec, float DurationSeconds)
{
	if (!TargetChar || PushDir2D.IsNearlyZero() || PeakSpeedCmPerSec <= 1.f || DurationSeconds <= 0.01f)
	{
		return false;
	}
	UCharacterMovementComponent* CMC = TargetChar->GetCharacterMovement();
	if (!CMC)
	{
		return false;
	}
	if (!CachedPushStaggerDecayCurve)
	{
		static const TCHAR* PushDecayCurvePath = TEXT("/Game/Data/Combat/Curve_PushStaggerDecay.Curve_PushStaggerDecay");
		CachedPushStaggerDecayCurve = LoadObject<UCurveFloat>(nullptr, PushDecayCurvePath);
		if (!CachedPushStaggerDecayCurve)
		{
			UE_LOG(LogAshenCombat, Error, TEXT("UAshenCombatComponent::ApplyGroundedStaggerSlide: Missing '%s'."), PushDecayCurvePath);
		}
	}

	const FName SourceName(TEXT("AshenGroundedStaggerSlide"));
	CMC->RemoveRootMotionSource(SourceName);

	TSharedPtr<FRootMotionSource_ConstantForce> ForceSource = MakeShared<FRootMotionSource_ConstantForce>();
	ForceSource->InstanceName = SourceName;
	ForceSource->AccumulateMode = ERootMotionAccumulateMode::Override;
	ForceSource->Priority = 6;
	ForceSource->Force = PushDir2D.GetSafeNormal2D() * PeakSpeedCmPerSec;
	ForceSource->Duration = DurationSeconds;
	ForceSource->StrengthOverTime = CachedPushStaggerDecayCurve.Get();
	ForceSource->Settings.SetFlag(ERootMotionSourceSettingsFlags::IgnoreZAccumulate);
	ForceSource->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::SetVelocity;
	ForceSource->FinishVelocityParams.SetVelocity = FVector::ZeroVector;
	CMC->ApplyRootMotionSource(ForceSource);
	return true;
}

EAshenHitOutcome UAshenCombatComponent::ReceiveMeleeHit(const FAshenMeleeHitInfo& HitInfo)
{
	bLastHitAbsorbedByPoise = false;
	if (!HasCombatAuthority())
	{
		// Damage, posture, stagger, knockdown and Battle Surge are server-decided (AGENTS rule 11). A client resolving
		// a hit locally would fork health/stagger from the server, so non-authority callers are inert.
		UE_LOG(LogAshenCombat, Warning, TEXT("UAshenCombatComponent::ReceiveMeleeHit ignored on non-authority '%s' (server decides hits)."), *GetNameSafe(GetOwner()));
		return EAshenHitOutcome::CleanHit;
	}
	if (bIsDead)
	{
		return EAshenHitOutcome::CleanHit;
	}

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

	const bool bIsGuardBreakMove = HitInfo.bBreaksGuard
		|| HitInfo.AttackVector == EAshenAttackVector::Kick
		|| HitInfo.AttackVector == EAshenAttackVector::Push;

	// 1. TIMED PARRY (Zero damage, stamina reward, shatters attacker into wide-open Riposte stagger!)
	auto BuildImpactCue = [&](EAshenCombatSoundEvent SoundEv, const FVector& Loc, bool bParry, bool bBlocked, bool bGuardBrk, bool bPostureBrk, float Scale = 1.0f, float DmgAmount = 20.f, bool bKill = false) -> FAshenImpactCue
	{
		FAshenImpactCue Cue;
		Cue.SoundEvent = SoundEv;
		Cue.Location = Loc;
		const FVector SafeSwing = HitInfo.SwingDirection.IsNearlyZero() ? FVector::ForwardVector : HitInfo.SwingDirection.GetSafeNormal();
		const FVector AttackerLoc = HitInfo.Attacker ? HitInfo.Attacker->GetActorLocation() : (Loc - SafeSwing * 100.f);
		// Blood sprays OUTWARD past the struck body away from the attacker while preserving slash sweep momentum; sparks deflect BACK along -SwingDirection!
		Cue.SprayDirection = UAshenCombatVFXSubsystem::ComputeOutwardBloodSprayDirection(SafeSwing, AttackerLoc, Loc);
		Cue.SparkNormal = -SafeSwing;
		Cue.RandomSeed = static_cast<int32>(++ImpactSeedCounter);
		Cue.bIsHeavy = HitInfo.bIsHeavy;
		Cue.bIsGuardBreak = bGuardBrk;
		Cue.bIsPostureBreak = bPostureBrk;
		Cue.bIsParry = bParry;
		Cue.bIsBlocked = bBlocked;
		Cue.bIsLethal = bKill;
		Cue.DamageAmount = DmgAmount;
		Cue.IntensityScale = Scale;
		return Cue;
	};
	auto DispatchCue = [&](const FAshenImpactCue& Cue)
	{
		if (!EquippedWeapon || !GetWorld())
		{
			return;
		}
		// Single playback path: the multicast runs locally exactly once on the server (ListenServer host / Standalone) and
		// once per relevant remote client; dedicated servers skip playback inside the implementation.
		MulticastPlayCombatImpactFX(FAshenImpactCueNet::FromCue(Cue));
	};

	if (bFacingAttacker && bInParryWindow && !bIsGuardBreakMove && !HitInfo.bIsMagical)
	{
		ApplyHitstop(0.085f);
		if (Attributes)
		{
			Attributes->SetStamina(FMath::Min(Attributes->GetMaxStamina(), Attributes->GetStamina() + 18.f));
		}
		if (EquippedWeapon)
		{
			const FVector ImpactLoc = HitInfo.HitLocation.IsNearlyZero() ? (GetOwner() ? GetOwner()->GetActorLocation() + GetOwner()->GetActorForwardVector() * 60.f + FVector(0.f, 0.f, 45.f) : FVector::ZeroVector) : HitInfo.HitLocation;
			DispatchCue(BuildImpactCue(EAshenCombatSoundEvent::ParryRing, ImpactLoc, true, false, false, false, 1.08f));
		}
		RecordCombatEvent(TEXT("TIMED PARRY! — RIPOSTE OPEN!"));
		AddBattleSurgeMeter(BattleSurgeGainPerEvent);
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
			HitInfo.AttackerCombat->TriggerStagger(BreakDur, true, TEXT("PARRIED — RIPOSTE OPEN!"), /*bFromParry=*/true);
		}
		OnReceivedHit.Broadcast(HitInfo, EAshenHitOutcome::Parried);
		return EAshenHitOutcome::Parried;
	}

	// 2. SWORD CLASH / CHAMBER (Both combatants swinging Active blades simultaneously!)
	const bool bDefenderIsBash = (CurrentAttack == EAshenAttackVector::Kick || CurrentAttack == EAshenAttackVector::Push);
	if (bFacingAttacker && CurrentPhase == EAshenCombatPhase::Active && !bIsGuardBreakMove && !bDefenderIsBash && !HitInfo.bIsMagical)
	{
		ApplyHitstop(0.075f);
		if (EquippedWeapon)
		{
			const FVector ImpactLoc = HitInfo.HitLocation.IsNearlyZero() ? (GetOwner() ? GetOwner()->GetActorLocation() + GetOwner()->GetActorForwardVector() * 65.f + FVector(0.f, 0.f, 45.f) : FVector::ZeroVector) : HitInfo.HitLocation;
			DispatchCue(BuildImpactCue(EAshenCombatSoundEvent::ParryRing, ImpactLoc, true, false, false, false, 0.96f));
		}
		TriggerStagger(0.36f, false, TEXT("STEEL CLASH!"));
		if (HitInfo.AttackerCombat)
		{
			HitInfo.AttackerCombat->ApplyHitstop(0.075f);
			HitInfo.AttackerCombat->TriggerStagger(0.36f, false, TEXT("STEEL CLASH!"));
		}
		OnReceivedHit.Broadcast(HitInfo, EAshenHitOutcome::Clashed);
		return EAshenHitOutcome::Clashed;
	}

	// 3. WEAPON BLOCK (or PUSH / KICK GUARD-BREAK — bypassed by bUnblockable hits such as spells)
	if (bFacingAttacker && CurrentPhase == EAshenCombatPhase::Blocking && !HitInfo.bUnblockable)
	{
		TimeSincePostureHit = 0.f;
		TimeSinceStaminaUse = 0.f;

		if (bIsGuardBreakMove)
		{
			const float BashPosture = FMath::Max(HitInfo.PostureDamage, 52.f);
			if (Attributes)
			{
				Attributes->SetPosture(FMath::Max(0.f, Attributes->GetPosture() - BashPosture));
			}
			ApplyHitstop(0.065f);
			if (EquippedWeapon)
			{
				const FVector ImpactLoc = HitInfo.HitLocation.IsNearlyZero() ? (GetOwner() ? GetOwner()->GetActorLocation() + FVector(0.f, 0.f, 40.f) : FVector::ZeroVector) : HitInfo.HitLocation;
				DispatchCue(BuildImpactCue(EAshenCombatSoundEvent::PostureBreak, ImpactLoc, false, false, true, false, 1.02f));
			}
			const bool bBroke = !Attributes || Attributes->GetPosture() <= 0.f;
			const float BreakDur = (PostureBreakDurationOverride > 0.f) ? PostureBreakDurationOverride : 2.10f;
			TriggerStagger(bBroke ? BreakDur : 0.85f, bBroke, bBroke ? TEXT("GUARD SHATTERED — RIPOSTE!") : TEXT("GUARD BASHED OPEN!"));
			OnReceivedHit.Broadcast(HitInfo, EAshenHitOutcome::GuardBroken);
			return EAshenHitOutcome::GuardBroken;
		}

		// Standard steel-on-steel block
		const float BlockStaminaDrain = HitInfo.PostureDamage * 0.55f;
		const float BlockPostureDrain = HitInfo.PostureDamage * (HitInfo.bIsHeavy ? 0.95f : 0.65f);
		if (Attributes)
		{
			Attributes->SetStamina(FMath::Max(0.f, Attributes->GetStamina() - BlockStaminaDrain));
			Attributes->SetPosture(FMath::Max(0.f, Attributes->GetPosture() - BlockPostureDrain));
			if (HitInfo.bIsHeavy || HitInfo.AttackVector == EAshenAttackVector::Overhead)
			{
				Attributes->SetHealth(FMath::Max(1.f, Attributes->GetHealth() - HitInfo.BaseDamage * 0.14f));
			}
		}

		ApplyHitstop(0.045f);
		if (Attributes && Attributes->GetPosture() <= 0.f)
		{
			if (EquippedWeapon)
			{
				const FVector ImpactLoc = HitInfo.HitLocation.IsNearlyZero() ? (GetOwner() ? GetOwner()->GetActorLocation() + FVector(0.f, 0.f, 40.f) : FVector::ZeroVector) : HitInfo.HitLocation;
				DispatchCue(BuildImpactCue(EAshenCombatSoundEvent::PostureBreak, ImpactLoc, false, false, true, true, 1.02f));
			}
			const float BreakDur = (PostureBreakDurationOverride > 0.f) ? PostureBreakDurationOverride : 2.10f;
			TriggerStagger(BreakDur, true, TEXT("POSTURE BROKEN!"));
			OnReceivedHit.Broadcast(HitInfo, EAshenHitOutcome::GuardBroken);
			return EAshenHitOutcome::GuardBroken;
		}

		if (EquippedWeapon)
		{
			const FVector ImpactLoc = HitInfo.HitLocation.IsNearlyZero() ? (GetOwner() ? GetOwner()->GetActorLocation() + GetOwner()->GetActorForwardVector() * 55.f + FVector(0.f, 0.f, 40.f) : FVector::ZeroVector) : HitInfo.HitLocation;
			DispatchCue(BuildImpactCue(EAshenCombatSoundEvent::BlockThud, ImpactLoc, false, true, false, false, 0.96f));
		}
		RecordCombatEvent(TEXT("BLOCK"));
		AddBattleSurgeMeter(BattleSurgeGainPerEvent);
		OnReceivedHit.Broadcast(HitInfo, EAshenHitOutcome::Blocked);
		return EAshenHitOutcome::Blocked;
	}

	// 4. CLEAN HIT / RIPOSTE / LETHAL BLOW (Frost Aura grants 25% damage & posture mitigation!)
	TimeSincePostureHit = 0.f;
	const bool bIsRiposte = IsPostureBroken();
	const float RiposteMult = bIsRiposte ? 2.25f : 1.0f;
	const bool bHasFrostWard = ASC && ASC->HasMatchingGameplayTag(AshenGameplayTags::Skill_Buff_FrostAura);
	const float MitigationMult = bHasFrostWard ? 0.75f : 1.0f;
	const float FinalDamage = HitInfo.BaseDamage * RiposteMult * MitigationMult;
	const float FinalPosture = HitInfo.PostureDamage * (bIsRiposte ? 0.f : MitigationMult);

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

	// A1 poise + Battle Surge no-flinch: decide now (before knockback) whether a non-lethal hit is shrugged off.
	// Battle Surge ignores light/heavy/guard-break hit flinches, but full posture break and lethal blows still apply.
	const bool bHasSwingPoise = (CurrentPhase == EAshenCombatPhase::Active)
		|| (CurrentPhase == EAshenCombatPhase::Windup && GetPhaseAlpha() >= 0.50f);
	const bool bForcefulHit = HitInfo.bIsHeavy || bIsGuardBreakMove || HitInfo.AttackVector == EAshenAttackVector::Overhead;
	bool bAbsorbedByPoise = false;
	if (!bLethal && !bJustBrokePosture && !bIsRiposte && IsBattleSurgeActive())
	{
		bAbsorbedByPoise = true;
		Telemetry.HitsAbsorbedByPoise++;
		ConsecutiveFlinches = 0;
		bLastHitAbsorbedByPoise = true;
	}
	else if (!bLethal && !bJustBrokePosture && !bIsRiposte && !bForcefulHit && !bHasSwingPoise)
	{
		bAbsorbedByPoise = !bLightHitsFlinch || PoiseRemaining > 0.f || ConsumeFlinchBudget(HitInfo.Attacker);
		if (bAbsorbedByPoise)
		{
			Telemetry.HitsAbsorbedByPoise++;
			ConsecutiveFlinches = 0; // The flinch chain is broken
			bLastHitAbsorbedByPoise = true;
		}
	}

	// Directional knockback impulse on live target (none when poise shrugged the hit off)
	if (!bLethal && !bAbsorbedByPoise)
	{
		if (ACharacter* OwnerChar = Cast<ACharacter>(GetOwner()))
		{
			const bool bIsShove = (HitInfo.AttackVector == EAshenAttackVector::Push || HitInfo.AttackVector == EAshenAttackVector::Kick);
			FVector PushDir = FVector::ZeroVector;
			if (bIsShove && HitInfo.Attacker)
			{
				// Push & Kick always shove radially AWAY from the attacker (never sideways along the horizontal sweep!).
				PushDir = (OwnerChar->GetActorLocation() - HitInfo.Attacker->GetActorLocation()).GetSafeNormal2D();
				if (PushDir.IsNearlyZero())
				{
					PushDir = HitInfo.Attacker->GetActorForwardVector().GetSafeNormal2D();
				}
			}
			else
			{
				PushDir = HitInfo.SwingDirection.GetSafeNormal2D();
			}

			if (!PushDir.IsNearlyZero())
			{
				const AAshenEnemyCharacter* EnemyOwner = Cast<AAshenEnemyCharacter>(OwnerChar);
				float MassScale = 1.0f;
				if (EnemyOwner && (EnemyOwner->GetKnockdownResistanceThreshold() >= HeavyTargetKnockdownThreshold || EnemyOwner->HasHyperArmorAttacks()))
				{
					MassScale = HeavyTargetShoveScale;
				}
				if (bIsShove && EnemyOwner)
				{
					// Grounded VT2-style stagger slide (Z=0, MOVE_Walking via CMC RootMotionSource_ConstantForce with IgnoreZAccumulate).
					// Never kills montages at 0.0s or launches enemies airborne; MulticastPlayHitReaction crossfades cleanly into directional recoil.
					const bool bIsKick = (HitInfo.AttackVector == EAshenAttackVector::Kick);
					const float BasePeakSpeed = bIsKick ? KickShoveSpeedCmPerSec : PushShoveSpeedCmPerSec;
					const float ImpulsePeak = (HitInfo.StaggerImpulse > 320.f) ? (BasePeakSpeed * (HitInfo.StaggerImpulse / 320.f)) : BasePeakSpeed;
					const float SlideDuration = (bIsKick ? KickStaggerSlideDurationSec : PushStaggerSlideDurationSec) * FMath::Lerp(0.78f, 1.0f, MassScale);
					const float PeakSpeed = FMath::Min(ImpulsePeak, 920.f) * MassScale;
					ApplyGroundedStaggerSlide(OwnerChar, PushDir, PeakSpeed, SlideDuration);
				}
				else
				{
					// Preserve configured StaggerImpulse (Fireball AoE falloff, Cleave, combo-node & STR scaling) and avoid
					// server-only Override RMS movement lock on client-controlled players (co-op rubber-band safety).
					const float Impulse = (HitInfo.StaggerImpulse > 0.f)
						? HitInfo.StaggerImpulse
						: (HitInfo.bIsHeavy ? 260.f : 145.f);
					if (EnemyOwner && Impulse >= 180.f)
					{
						const float RecoilDur = FMath::Clamp(0.14f + (Impulse - 180.f) / 1800.f, 0.14f, 0.34f);
						ApplyGroundedStaggerSlide(OwnerChar, PushDir, Impulse * 1.45f * MassScale, RecoilDur);
					}
					else
					{
						OwnerChar->LaunchCharacter(PushDir * (Impulse * MassScale), false, false);
					}
				}
			}
		}
	}

	if (EquippedWeapon)
	{
		const FVector ImpactLoc = HitInfo.HitLocation.IsNearlyZero()
			? (GetOwner() ? GetOwner()->GetActorLocation() + FVector(0.f, 0.f, 35.f) : FVector::ZeroVector)
			: HitInfo.HitLocation;

		if (bIsGuardBreakMove)
		{
			// Unblocking Push/Kick hit: grounded shove impact thud + air-wave (never metal sparks on unarmored flesh!).
			const bool bArmorBreakVfx = bJustBrokePosture && IsMetalArmorHit(HitInfo.HitBoneName);
			DispatchCue(BuildImpactCue(EAshenCombatSoundEvent::GuardPush, ImpactLoc, false, false, false, bArmorBreakVfx, 1.0f, FinalDamage, bLethal));
		}
		else if (bJustBrokePosture && IsMetalArmorHit(HitInfo.HitBoneName))
		{
			DispatchCue(BuildImpactCue(EAshenCombatSoundEvent::PostureBreak, ImpactLoc, false, false, false, true, 1.05f, FinalDamage, bLethal));
		}
		else if (IsMetalArmorHit(HitInfo.HitBoneName))
		{
			DispatchCue(BuildImpactCue(EAshenCombatSoundEvent::HitArmor, ImpactLoc, false, false, false, false, 0.98f, FinalDamage, bLethal));
		}
		else if (HitInfo.bIsHeavy || bJustBrokePosture || HitInfo.ArmorPierceRatio >= 1.1f || bLethal)
		{
			DispatchCue(BuildImpactCue(EAshenCombatSoundEvent::HitFleshHeavy, ImpactLoc, false, false, false, false, 1.04f, FinalDamage, bLethal));
		}
		else
		{
			DispatchCue(BuildImpactCue(EAshenCombatSoundEvent::HitFlesh, ImpactLoc, false, false, false, false, 0.96f, FinalDamage, bLethal));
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
	else
	{
		// Late-windup swings (>= 50% windup) and Active swings have poise against light pokes so enemies can finish
		// telegraphed parryable swings; Heavy blows, Push/Kick, and Overheads still interrupt cleanly!
		if ((!bHasSwingPoise || bForcefulHit) && !bAbsorbedByPoise)
		{
			// Shove (Push/Kick) holds enemies in semi-stagger long enough for a clean Push -> Heavy Attack follow-up (~1.12s).
			const float FlinchDur = bIsGuardBreakMove ? 1.12f : 0.36f;
			TriggerStagger(FlinchDur, false, TEXT(""));
			if (GetWorld())
			{
				const float Now = GetWorld()->GetTimeSeconds();
				RecentFlinchTimes.RemoveAll([this, Now](float T) { return Now - T > FlinchWindowSeconds; });
				RecentFlinchTimes.Add(Now);
			}
			Telemetry.FlinchesTaken++;
			ConsecutiveFlinches++;
			Telemetry.MaxConsecutiveFlinches = FMath::Max(Telemetry.MaxConsecutiveFlinches, ConsecutiveFlinches);
		}
	}

	OnReceivedHit.Broadcast(HitInfo, Outcome);
	return Outcome;
}

void UAshenCombatComponent::TransitionPhase(EAshenCombatPhase NewPhase)
{
	const float PrevPhaseElapsed = PhaseElapsed;
	CurrentPhase = NewPhase;
	PhaseElapsed = 0.f;

	if (NewPhase == EAshenCombatPhase::Windup)
	{
		Telemetry.AttacksStarted++;
		bTellStartedThisSwing = false;
		TellStartPhaseElapsed = -1.f;
		bHasLockedSweepAim = false;
		NoteSelfAction();
	}
	else if (NewPhase == EAshenCombatPhase::Active)
	{
		if (bTellStartedThisSwing)
		{
			const float Lead = PrevPhaseElapsed - TellStartPhaseElapsed;
			Telemetry.LastTellToActiveSeconds = Lead;
			Telemetry.MinTellToActiveSeconds = (Telemetry.MinTellToActiveSeconds < 0.f) ? Lead : FMath::Min(Telemetry.MinTellToActiveSeconds, Lead);
		}
		else
		{
			Telemetry.LastTellToActiveSeconds = -1.f;
		}

		// AI swings (CombatTargetActor set) lock their aim now: the strike commits to where the target was when the
		// blade started moving. Player swings keep following the camera (no target actor).
		bHasLockedSweepAim = false;
		const AActor* OwnerActor = GetOwner();
		const AActor* Target = CombatTargetActor.Get();
		if (OwnerActor && Target)
		{
			FVector EyeLoc;
			FRotator EyeRot;
			OwnerActor->GetActorEyesViewPoint(EyeLoc, EyeRot);
			const FVector ToTarget = (Target->GetActorLocation() + FVector(0.f, 0.f, 22.f)) - EyeLoc;
			LockedSweepAim = ToTarget.IsNearlyZero() ? EyeRot : ToTarget.Rotation();
			bHasLockedSweepAim = true;
		}
	}

	if (EquippedWeapon && CurrentAttack != EAshenAttackVector::None)
	{
		const float SpeedMult = GetEffectiveAttackSpeedMultiplier(CurrentAttack != EAshenAttackVector::Kick);
		const FAshenComboNode* ActiveNode = GetActiveComboNode();

		if (NewPhase == EAshenCombatPhase::Active)
		{
			const float ActiveTime = ActiveNode ? ActiveNode->ActiveTime : EquippedWeapon->GetAttackProfile(CurrentAttack).ActiveTime;
			const float ForwardLunge = ActiveNode ? ActiveNode->ForwardLungeImpulse : EquippedWeapon->GetAttackProfile(CurrentAttack).ForwardLungeImpulse;

			PhaseDuration = ActiveTime / FMath::Max(0.25f, SpeedMult);
			bHasPrevSweepTip = false;
			bPendingHeavyPromotion = false;

			// Lunge is movement: server-only (a client-side LaunchCharacter is unpredicted and would just be corrected).
			if (ACharacter* OwnerChar = HasCombatAuthority() ? Cast<ACharacter>(GetOwner()) : nullptr)
			{
				bool bDrivenByAnimRootMotion = bUseMontageRootMotion;
				if (!bDrivenByAnimRootMotion)
				{
					if (const USkeletalMeshComponent* MeshComp = OwnerChar->GetMesh())
					{
						if (const UAshenAnimInstance* AshenAnim = Cast<UAshenAnimInstance>(MeshComp->GetAnimInstance()))
						{
							bDrivenByAnimRootMotion = AshenAnim->IsPrimaryActionUsingRootMotion();
						}
					}
				}
				if (!bDrivenByAnimRootMotion && OwnerChar->GetCharacterMovement() && OwnerChar->GetCharacterMovement()->IsMovingOnGround())
				{
					FVector Fwd = OwnerChar->GetActorForwardVector();
					Fwd.Z = 0.f;
					if (!Fwd.IsNearlyZero())
					{
						Fwd.Normalize();
						OwnerChar->LaunchCharacter(Fwd * ForwardLunge, false, false);
					}
				}
			}

			// Schedule weapon swing whoosh synced to peak blade-tip velocity (minus SwingSfxLeadSeconds) so audio locks to the visual arc!
			bSwingSfxPlayedThisAttack = false;
			SwingSfxTriggerActiveTime = 0.f;
			if (ActiveNode && ActiveNode->SwingPath.bEnabled && CurrentAttack != EAshenAttackVector::Push && CurrentAttack != EAshenAttackVector::Kick)
			{
				const float PeakAlpha = ActiveNode->SwingPath.ComputePeakTipSpeedActiveAlpha(EquippedWeapon->BladeLengthCm);
				SwingSfxTriggerActiveTime = FMath::Max(0.f, PeakAlpha * PhaseDuration - FMath::Max(0.f, ActiveNode->SwingSfxLeadSeconds));
			}
			if (SwingSfxTriggerActiveTime <= KINDA_SMALL_NUMBER)
			{
				DispatchPendingSwingWhoosh();
			}

			if (ActiveNode && !ActiveNode->DisplayName.IsEmpty())
			{
				RecordCombatEvent(ActiveNode->DisplayName);
			}
			else
			{
				const FString HeavyTag = bIsHeavyAttack ? TEXT(" [HEAVY]") : TEXT("");
				switch (CurrentAttack)
				{
				case EAshenAttackVector::SlashLeft:  RecordCombatEvent(TEXT("SLASH LEFT") + HeavyTag); break;
				case EAshenAttackVector::SlashRight: RecordCombatEvent(TEXT("SLASH RIGHT") + HeavyTag); break;
				case EAshenAttackVector::Thrust:     RecordCombatEvent(TEXT("THRUST")); break;
				case EAshenAttackVector::Overhead:   RecordCombatEvent(TEXT("OVERHEAD CHOP")); break;
				case EAshenAttackVector::Kick:       RecordCombatEvent(TEXT("GUARD-BREAK KICK")); break;
				case EAshenAttackVector::Push:       RecordCombatEvent(TEXT("PUSH")); break;
				case EAshenAttackVector::DashAttack: RecordCombatEvent(TEXT("DASH ATTACK")); break;
				default: break;
				}
			}
		}
		else if (NewPhase == EAshenCombatPhase::Recovery)
		{
			const float RecoveryTime = ActiveNode ? ActiveNode->RecoveryTime : EquippedWeapon->GetAttackProfile(CurrentAttack).RecoveryTime;
			PhaseDuration = RecoveryTime / FMath::Max(0.25f, SpeedMult);
		}
	}

	SyncCombatTags();
	PublishReplicatedAttackState();
	OnCombatPhaseChanged.Broadcast(CurrentPhase, CurrentAttack);
}

void UAshenCombatComponent::PublishReplicatedAttackState()
{
	if (!HasCombatAuthority())
	{
		return;
	}
	ReplicatedAttackState.Phase = CurrentPhase;
	ReplicatedAttackState.AttackVector = CurrentAttack;
	ReplicatedAttackState.ComboNodeId = GetCurrentComboNodeId();
	ReplicatedAttackState.ServerPhaseStartTime = GetCombatServerWorldTimeSeconds();
	ReplicatedAttackState.PhaseDuration = PhaseDuration;
	ReplicatedAttackState.bPostureBroken = (CurrentPhase == EAshenCombatPhase::Staggered) && bIsPostureBrokenStagger;
	ReplicatedAttackState.bParriedStagger = (CurrentPhase == EAshenCombatPhase::Staggered) && bIsParriedStagger;
	if (CurrentPhase == EAshenCombatPhase::Windup)
	{
		ReplicatedAttackState.AttackSwingIndex = static_cast<uint8>((ReplicatedAttackState.AttackSwingIndex + 1u) & 0xFFu);
	}
	ReplicatedAttackState.SequenceId = static_cast<uint8>((ReplicatedAttackState.SequenceId % 255u) + 1u);
}

void UAshenCombatComponent::OnRep_ReplicatedAttackState()
{
	if (HasCombatAuthority())
	{
		return;
	}
	CurrentPhase = ReplicatedAttackState.Phase;
	CurrentAttack = ReplicatedAttackState.AttackVector;
	bIsPostureBrokenStagger = ReplicatedAttackState.bPostureBroken;
	bIsParriedStagger = ReplicatedAttackState.bParriedStagger;
	PhaseDuration = FMath::Max(0.f, ReplicatedAttackState.PhaseDuration);
	const float Elapsed = GetCombatServerWorldTimeSeconds() - ReplicatedAttackState.ServerPhaseStartTime;
	PhaseElapsed = (PhaseDuration > 0.f) ? FMath::Clamp(Elapsed, 0.f, PhaseDuration) : 0.f;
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
	SetTag(AshenGameplayTags::Combat_State_Chilled, ChillTimeRemaining > 0.f);
	SetTag(AshenGameplayTags::Combat_State_BattleSurge, IsBattleSurgeActive());
	SetTag(AshenGameplayTags::Combat_Attack_Push, bAttacking && CurrentAttack == EAshenAttackVector::Push);
	SetTag(AshenGameplayTags::Combat_Attack_PushAttack, bAttacking && IsPushAttackActive());
}

void UAshenCombatComponent::ComputeActiveSweepSegmentWorld(const FAshenComboNode* ActiveNode, EAshenAttackVector AttackVector, float Alpha,
	const FVector& SweepOrigin, const FRotator& AimRot, float ReachCm,
	FVector& OutBladeStart, FVector& OutBladeTip, FVector& OutWorldDir) const
{
	FVector HiltCam = FVector::ZeroVector;
	FVector TipCam = FVector::ZeroVector;
	if (EquippedWeapon && ActiveNode && EquippedWeapon->ComputeBladeSweepSampleCam(*ActiveNode, Alpha, HiltCam, TipCam))
	{
		const FVector LocalDir = TipCam.GetSafeNormal(SMALL_NUMBER, FVector::ForwardVector);
		OutWorldDir = AimRot.RotateVector(LocalDir).GetSafeNormal();
		OutBladeStart = SweepOrigin + AimRot.RotateVector(HiltCam);
		OutBladeTip = SweepOrigin + OutWorldDir * ReachCm;
		return;
	}

	FVector LocalDir = FVector::ForwardVector;
	if (AttackVector == EAshenAttackVector::SlashLeft)
	{
		const float YawDeg = FMath::Lerp(44.f, -48.f, Alpha);
		LocalDir = FRotator(-6.f, YawDeg, 0.f).Vector();
	}
	else if (AttackVector == EAshenAttackVector::SlashRight)
	{
		const float YawDeg = FMath::Lerp(-44.f, 48.f, Alpha);
		LocalDir = FRotator(-6.f, YawDeg, 0.f).Vector();
	}
	else if (AttackVector == EAshenAttackVector::Overhead)
	{
		const float PitchDeg = FMath::Lerp(40.f, -38.f, Alpha);
		LocalDir = FRotator(PitchDeg, 0.f, 0.f).Vector();
	}
	else if (AttackVector == EAshenAttackVector::Thrust)
	{
		LocalDir = FVector::ForwardVector;
	}
	else if (AttackVector == EAshenAttackVector::DashAttack)
	{
		const float YawDeg = FMath::Lerp(-36.f, 40.f, Alpha);
		LocalDir = FRotator(-4.f, YawDeg, 0.f).Vector();
	}
	else if (AttackVector == EAshenAttackVector::Push)
	{
		const float YawDeg = FMath::Lerp(-58.f, 58.f, Alpha);
		LocalDir = FRotator(-4.f, YawDeg, 0.f).Vector();
	}
	else if (AttackVector == EAshenAttackVector::Kick)
	{
		LocalDir = FRotator(-12.f, 0.f, 0.f).Vector();
	}

	OutWorldDir = AimRot.RotateVector(LocalDir).GetSafeNormal();
	OutBladeStart = SweepOrigin + OutWorldDir * 24.f;
	OutBladeTip = SweepOrigin + OutWorldDir * ReachCm;
}

void UAshenCombatComponent::PerformActiveBladeSweep()
{
	ACharacter* OwnerChar = Cast<ACharacter>(GetOwner());
	// Hit detection is server-only: clients (autonomous owner and simulated proxies) still advance the swing for presentation
	// but never trace, damage, award Battle Surge or shatter props; the server's sweep result reaches them via replication + cues.
	if (!HasCombatAuthority() || !OwnerChar || !EquippedWeapon || !GetWorld())
	{
		return;
	}

	const FAshenComboNode* ActiveNode = GetActiveComboNode();
	const FAshenAttackProfile& LegacyProfile = EquippedWeapon->GetAttackProfile(CurrentAttack);

	float ReachCm = ActiveNode ? ActiveNode->ReachCm : LegacyProfile.ReachCm;
	float SweepRadiusCm = ActiveNode ? ActiveNode->SweepRadiusCm : LegacyProfile.SweepRadiusCm;
	int32 MaxCleave = ActiveNode ? FMath::Max(1, ActiveNode->MaxCleaveTargets) : 3;
	if (CurrentAttack == EAshenAttackVector::Push)
	{
		// Open-palm Push clears an entire front wave of swarming goblins (Vermintide 2 pack shove)
		ReachCm = FMath::Max(ReachCm, MinPushReachCm);
		SweepRadiusCm = FMath::Max(SweepRadiusCm, MinPushSweepRadiusCm);
		MaxCleave = FMath::Max(MaxCleave, MinPushCleaveTargets);
	}
	const float BaseDamage = ActiveNode ? ActiveNode->BaseDamage : LegacyProfile.BaseDamage;
	const float PostureDamage = ActiveNode ? ActiveNode->PostureDamage : LegacyProfile.PostureDamage;
	const float HitstopSeconds = ActiveNode ? ActiveNode->HitstopSeconds : LegacyProfile.HitstopSeconds;
	const float ArmorPierceRatio = ActiveNode ? ActiveNode->ArmorPierceRatio : 0.70f;
	const bool bUseKickProfileImpulse = (CurrentAttack == EAshenAttackVector::Kick) && (LegacyProfile.StaggerImpulse > 0.f);
	const float LegacyFallbackImpulse = bUseKickProfileImpulse ? LegacyProfile.StaggerImpulse : (bIsHeavyAttack ? 260.f : 145.f);
	const float StaggerImpulse = ActiveNode ? ActiveNode->StaggerImpulse : LegacyFallbackImpulse;
	const bool bBreaksGuard = ActiveNode ? ActiveNode->bBreaksGuard : (CurrentAttack == EAshenAttackVector::Kick || CurrentAttack == EAshenAttackVector::Push);

	if (HitActorsThisSwing.Num() >= MaxCleave)
	{
		return;
	}

	const float Alpha = GetPhaseAlpha();

	FVector EyeLoc;
	FRotator EyeRot;
	OwnerChar->GetActorEyesViewPoint(EyeLoc, EyeRot);

	// For path-driven player swings (T2), originate sweeps at deterministic FirstPersonCameraBaseWorldLocation
	// so the swept ray aligns with the 1P camera-space blade tip without BaseEyeHeight (~18 cm) vertical offset.
	FVector SweepOrigin = EyeLoc;
	if (ActiveNode && ActiveNode->SwingPath.bEnabled)
	{
		if (const AAshenCharacter* AshenChar = Cast<AAshenCharacter>(OwnerChar))
		{
			SweepOrigin = AshenChar->GetFirstPersonCameraBaseWorldLocation();
		}
	}

	// Use locked aim when set (AI swings lock aim at Active start so sidesteps work; players steer live with ControlRotation).
	if (bHasLockedSweepAim)
	{
		EyeRot = LockedSweepAim;
	}

	FVector BladeStart = FVector::ZeroVector;
	FVector BladeTip = FVector::ZeroVector;
	FVector WorldDir = FVector::ForwardVector;
	ComputeActiveSweepSegmentWorld(ActiveNode, CurrentAttack, Alpha, SweepOrigin, EyeRot, ReachCm, BladeStart, BladeTip, WorldDir);

	const FVector SwingVelocityDir = bHasPrevSweepTip
		? (BladeTip - PrevSweepTipWorld).GetSafeNormal(SMALL_NUMBER, WorldDir)
		: WorldDir;

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(AshenMeleeSweep), false, OwnerChar);
	FCollisionObjectQueryParams ObjParams;
	ObjParams.AddObjectTypesToQuery(ECC_Pawn);
	ObjParams.AddObjectTypesToQuery(ECC_WorldDynamic);
	ObjParams.AddObjectTypesToQuery(ECC_PhysicsBody);

	const FCollisionShape SphereShape = FCollisionShape::MakeSphere(SweepRadiusCm);
	TArray<FHitResult> Hits;

	// 1. Full blade-length sweep (hilt -> tip) every Active tick so close/mid-range foes NEVER slip inside the tip arc!
	GetWorld()->SweepMultiByObjectType(Hits, BladeStart, BladeTip, FQuat::Identity, ObjParams, SphereShape, QueryParams);

	// 2. Swept tip-arc segment (prev tip -> current tip) to prevent fast swings tunneling between frames
	if (bHasPrevSweepTip)
	{
		TArray<FHitResult> ArcHits;
		GetWorld()->SweepMultiByObjectType(ArcHits, PrevSweepTipWorld, BladeTip, FQuat::Identity, ObjParams, SphereShape, QueryParams);
		Hits.Append(MoveTemp(ArcHits));
	}

	PrevSweepTipWorld = BladeTip;
	bHasPrevSweepTip = true;

	if (Hits.Num() == 0)
	{
		return;
	}

	// The enemy capsule (Pawn) is usually reported before the skeletal mesh, and only one hit per actor counts.
	// Keep one hit per actor in first-seen order, preferring that actor's hit that carries a real bone, so
	// HitBoneName (dismemberment zones, hit reactions) isn't NAME_None and cleave order is unchanged.
	{
		TArray<FHitResult> PerActorHits;
		TMap<const AActor*, int32> ActorToHitIndex;
		for (const FHitResult& Candidate : Hits)
		{
			const AActor* CandidateActor = Candidate.GetActor();
			if (!CandidateActor)
			{
				continue;
			}
			if (const int32* Existing = ActorToHitIndex.Find(CandidateActor))
			{
				if (PerActorHits[*Existing].BoneName == NAME_None && Candidate.BoneName != NAME_None)
				{
					PerActorHits[*Existing] = Candidate;
				}
			}
			else
			{
				ActorToHitIndex.Add(CandidateActor, PerActorHits.Add(Candidate));
			}
		}
		Hits = MoveTemp(PerActorHits);
	}

	for (const FHitResult& Hit : Hits)
	{
		if (HitActorsThisSwing.Num() >= MaxCleave)
		{
			break;
		}

		AActor* HitActor = Hit.GetActor();
		if (!HitActor || HitActor == OwnerChar || HitActorsThisSwing.Contains(HitActor))
		{
			continue;
		}

		// Enemy melee never hurts its own side (goblin pack members circling the player). The sweep is the single path
		// every melee swing takes.
		if (IsPackAlly(OwnerChar, HitActor))
		{
			continue;
		}

		// Wall & floor occlusion guard: prevent melee hits connecting through solid dungeon walls or ceiling slabs!
		{
			FHitResult WallHit;
			FCollisionQueryParams WallParams(SCENE_QUERY_STAT(AshenMeleeWallGuard), false, OwnerChar);
			WallParams.AddIgnoredActor(HitActor);
			const FVector TargetChest = HitActor->GetActorLocation() + FVector(0.f, 0.f, 20.f);
			if (GetWorld()->LineTraceSingleByChannel(WallHit, EyeLoc, TargetChest, ECC_WorldStatic, WallParams))
			{
				continue;
			}
		}

		const float StrMult = Attributes ? (1.0f + FMath::Max(0.f, Attributes->GetStrength() - 10.f) * 0.04f) : 1.0f;
		// Combo nodes already bake their heavy damage into BaseDamage; add a crisp charge bonus (up to +20%) for full heavy hold
		const float ChargeBonus = (bUsingComboGraphAttack && bIsHeavyAttack) ? (1.0f + HeavyChargeAlpha * 0.20f) : 1.0f;
		const float LegacyHeavyDmgMult = (!bUsingComboGraphAttack && bIsHeavyAttack) ? LegacyProfile.HeavyDamageMultiplier : 1.0f;
		const float LegacyHeavyPosMult = (!bUsingComboGraphAttack && bIsHeavyAttack) ? LegacyProfile.HeavyPostureMultiplier : 1.0f;
		const float FinalDamage = BaseDamage * StrMult * ChargeBonus * LegacyHeavyDmgMult;
		const float FinalPostureDmg = PostureDamage * StrMult * ChargeBonus * LegacyHeavyPosMult;

		if (UAshenCombatComponent* TargetCombat = HitActor->FindComponentByClass<UAshenCombatComponent>())
		{
			if (TargetCombat->IsDead())
			{
				continue;
			}
			HitActorsThisSwing.Add(HitActor);

			FAshenMeleeHitInfo Info;
			Info.Attacker = OwnerChar;
			Info.AttackerCombat = this;
			Info.AttackVector = CurrentAttack;
			Info.ComboNodeId = ActiveNode ? ActiveNode->NodeId : NAME_None;
			Info.BaseDamage = FinalDamage;
			Info.PostureDamage = FinalPostureDmg;
			Info.ArmorPierceRatio = ArmorPierceRatio;
			Info.StaggerImpulse = StaggerImpulse;
			Info.HitstopSeconds = HitstopSeconds;
			Info.bIsHeavy = bIsHeavyAttack;
			Info.bBreaksGuard = bBreaksGuard;
			// STR-scaled Kick impact (strictly Kick, never Push even though Push shares KickProfile)
			if (CurrentAttack == EAshenAttackVector::Kick && LegacyProfile.bCanKnockdownRagdoll)
			{
				const float AttackerStr = Attributes ? Attributes->GetStrength() : 10.f;
				Info.bCanKnockdownRagdoll = true;
				Info.KnockdownForce = ComputeKickKnockdownForce();
				Info.StaggerImpulse += FMath::Max(0.f, AttackerStr - 10.f) * LegacyProfile.StaggerImpulsePerStrength;
			}
			Info.HitLocation = Hit.ImpactPoint.IsNearlyZero() ? HitActor->GetActorLocation() : FVector(Hit.ImpactPoint);
			Info.SwingDirection = SwingVelocityDir;
			Info.HitBoneName = Hit.BoneName;

			const EAshenHitOutcome Outcome = TargetCombat->ReceiveMeleeHit(Info);
			const bool bCleanDamagingHit = (CurrentAttack != EAshenAttackVector::Push) && (FinalDamage > 0.f)
				&& (Outcome == EAshenHitOutcome::CleanHit
					|| Outcome == EAshenHitOutcome::RiposteHit
					|| Outcome == EAshenHitOutcome::LethalHit
					|| Outcome == EAshenHitOutcome::GuardBroken);
			if (bCleanDamagingHit && !bBattleSurgeAwardedThisSwing)
			{
				bBattleSurgeAwardedThisSwing = true;
				AddBattleSurgeMeter(BattleSurgeGainPerEvent);
			}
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
				RecordCombatEvent(TEXT("BLOCKED"));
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
				ApplyHitstop(HitstopSeconds);
				RecordCombatEvent(FString::Printf(TEXT("HIT (%.0f DMG)"), FinalDamage));
				break;
			}

			OnHitImpact.Broadcast(HitActor, Hit, bIsHeavyAttack || Outcome == EAshenHitOutcome::LethalHit || Outcome == EAshenHitOutcome::RiposteHit);
			if (CurrentPhase != EAshenCombatPhase::Active)
			{
				break;
			}
		}
		else if (AAshenDestructibleProp* Destructible = Cast<AAshenDestructibleProp>(HitActor))
		{
			if (Destructible->IsDestroyed())
			{
				continue;
			}
			HitActorsThisSwing.Add(HitActor);

			const FVector HitLoc = Hit.ImpactPoint.IsNearlyZero() ? (HitActor->GetActorLocation() + FVector(0.f, 0.f, 32.f)) : FVector(Hit.ImpactPoint);
			const FVector PushDir = (SwingVelocityDir * 0.65f + WorldDir * 0.35f).GetSafeNormal(SMALL_NUMBER, WorldDir);
			const float PropImpulse = FMath::Max(13500.f, StaggerImpulse * 52.f) * (bIsHeavyAttack ? 1.45f : 1.0f);
			const float PropDamage = FMath::Max(22.f, FinalDamage * (bIsHeavyAttack ? 1.55f : 0.95f));

			const bool bShattered = Destructible->ApplyMeleeImpact(HitLoc, PushDir, PropDamage, PropImpulse, bIsHeavyAttack);
			ApplyHitstop(bShattered ? 0.044f : 0.024f);
			OnHitImpact.Broadcast(HitActor, Hit, bShattered || bIsHeavyAttack);
			if (bShattered)
			{
				RecordCombatEvent(TEXT("SHATTERED PROP!"));
			}
		}
		else
		{
			// Require a genuine vertical solid wall/pillar hit away from initial overlap when no living enemy was already hit this swing!
			const UPrimitiveComponent* HitComp = Hit.GetComponent();
			const bool bSolidWorldWall = HitActorsThisSwing.Num() == 0
				&& Hit.bBlockingHit
				&& !Hit.bStartPenetrating
				&& Hit.Distance > 25.f
				&& HitComp != nullptr
				&& HitComp->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block
				&& Hit.ImpactNormal.Z < 0.55f;
			if (!bSolidWorldWall)
			{
				continue;
			}
			HitActorsThisSwing.Add(HitActor);

			ApplyHitstop(HitstopSeconds * 0.45f);
			if (UWorld* W = GetWorld())
			{
				if (UAshenAudioSubsystem* AudioSub = W->GetSubsystem<UAshenAudioSubsystem>())
				{
					const EAshenCombatSoundEvent WallEv = UAshenAudioSubsystem::ResolveSurfaceImpactEvent(Hit, true);
					AudioSub->PlayCombatSoundAtLocation(EquippedWeapon, WallEv, Hit.ImpactPoint, 0.58f, 0.85f, 0.96f, 0, false);
				}
				if (UAshenCombatVFXSubsystem* VfxSub = W->GetSubsystem<UAshenCombatVFXSubsystem>())
				{
					VfxSub->SpawnNiagaraBurst(EquippedWeapon->VFX_SparksMetal, Hit.ImpactPoint, Hit.ImpactNormal, 0.30f);
				}
			}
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

	if (TimeSinceStaminaUse >= 0.55f &&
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

	if (Attributes->GetMana() < Attributes->GetMaxMana())
	{
		Attributes->SetMana(FMath::Min(Attributes->GetMaxMana(), Attributes->GetMana() + Attributes->GetManaRegen() * DeltaTime));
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

USceneComponent* UAshenCombatComponent::ResolveAudioAttachComponent() const
{
	if (const AAshenCharacter* AshenChar = Cast<AAshenCharacter>(GetOwner()))
	{
		if (AshenChar->IsLocalFirstPersonViewer() && AshenChar->GetFirstPersonWeaponMeshComp())
		{
			return AshenChar->GetFirstPersonWeaponMeshComp();
		}
		if (AshenChar->GetWeaponMeshComp())
		{
			return AshenChar->GetWeaponMeshComp();
		}
	}
	return GetOwner() ? GetOwner()->GetRootComponent() : nullptr;
}

void UAshenCombatComponent::DispatchPendingSwingWhoosh()
{
	bSwingSfxPlayedThisAttack = true;
	if (!EquippedWeapon || !GetWorld())
	{
		return;
	}
	UAshenAudioSubsystem* AudioSub = GetWorld()->GetSubsystem<UAshenAudioSubsystem>();
	if (!AudioSub)
	{
		return;
	}

	// Key whoosh selection strictly on move type / node weight (NOT SwingVector == Overhead, so Kruber light L3 plays light whoosh!)
	EAshenCombatSoundEvent Event = EAshenCombatSoundEvent::SwingLight;
	float Vol = 0.88f;
	float PitchLo = 0.95f;
	float PitchHi = 1.07f;

	if (CurrentAttack == EAshenAttackVector::Push)
	{
		Event = EAshenCombatSoundEvent::GuardPush;
		Vol = 0.86f;
		PitchLo = 0.90f;
		PitchHi = 1.02f;
	}
	else if (CurrentAttack == EAshenAttackVector::Kick)
	{
		Event = EAshenCombatSoundEvent::KickWhoosh;
		Vol = 0.88f;
		PitchLo = 0.88f;
		PitchHi = 1.00f;
	}
	else if (bIsHeavyAttack)
	{
		Event = EAshenCombatSoundEvent::SwingHeavy;
		Vol = 0.96f;
		PitchLo = 0.90f;
		PitchHi = 1.02f;
	}

	AudioSub->PlayAttachedCombatSound(EquippedWeapon, Event, ResolveAudioAttachComponent(), Vol, PitchLo, PitchHi, 0, true);
}

bool UAshenCombatComponent::IsInParryableTell() const
{
	if (CurrentPhase == EAshenCombatPhase::Active)
	{
		return true;
	}
	if (CurrentPhase != EAshenCombatPhase::Windup)
	{
		return false;
	}
	// Fixed lead before the strike when configured (enemies); legacy windup fraction otherwise (player).
	return (TellLeadSeconds > 0.f) ? (GetWindupRemaining() <= TellLeadSeconds) : (GetPhaseAlpha() >= 0.45f);
}

float UAshenCombatComponent::GetEffectiveAttackSpeedMultiplier(bool bAllowBattleSurge) const
{
	const float BaseMult = Attributes ? Attributes->GetAttackSpeedMultiplier() : 1.0f;
	if (bAllowBattleSurge && IsBattleSurgeActive())
	{
		return BaseMult * (1.0f + FMath::Max(0.f, BattleSurgeActiveSpeedBonus));
	}
	return BaseMult;
}

bool UAshenCombatComponent::HasCombatAuthority() const
{
	const AActor* OwnerActor = GetOwner();
	return !OwnerActor || OwnerActor->HasAuthority();
}

float UAshenCombatComponent::GetCombatServerWorldTimeSeconds() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return 0.f;
	}
	if (const AGameStateBase* GS = World->GetGameState())
	{
		return GS->GetServerWorldTimeSeconds();
	}
	return World->GetTimeSeconds();
}

void UAshenCombatComponent::ConfigureBattleSurge(bool bEnable, float InMaxMeter, float InGainPerEvent, float InDefaultDuration, float InDefaultSpeedBonus)
{
	bBattleSurgeEnabled = bEnable;
	BattleSurgeMaxMeter = FMath::Max(1.f, InMaxMeter);
	BattleSurgeGainPerEvent = FMath::Max(0.f, InGainPerEvent);
	BattleSurgeDefaultDuration = FMath::Max(0.5f, InDefaultDuration);
	BattleSurgeDefaultSpeedBonus = FMath::Max(0.f, InDefaultSpeedBonus);

	if (!bBattleSurgeEnabled && HasCombatAuthority())
	{
		BattleSurgeMeter = 0.f;
		BattleSurgeEndServerTime = -1.f;
		BattleSurgeActiveDuration = 0.f;
		bWasBattleSurgeActive = false;
		bBattleSurgeAwardedThisSwing = false;
		SyncCombatTags();
	}
	else if (HasCombatAuthority())
	{
		BattleSurgeMeter = FMath::Clamp(BattleSurgeMeter, 0.f, BattleSurgeMaxMeter);
	}
}

bool UAshenCombatComponent::AddBattleSurgeMeter(float Amount)
{
	if (!HasCombatAuthority() || !bBattleSurgeEnabled || bIsDead || IsBattleSurgeActive() || Amount <= 0.f)
	{
		return false;
	}
	const float Prev = BattleSurgeMeter;
	BattleSurgeMeter = FMath::Clamp(BattleSurgeMeter + Amount, 0.f, BattleSurgeMaxMeter);
	return BattleSurgeMeter > Prev;
}

bool UAshenCombatComponent::CanActivateBattleSurge() const
{
	return bBattleSurgeEnabled
		&& !bIsDead
		&& !IsBattleSurgeActive()
		&& BattleSurgeMaxMeter > 0.f
		&& BattleSurgeMeter >= BattleSurgeMaxMeter - KINDA_SMALL_NUMBER;
}

bool UAshenCombatComponent::IsBattleSurgeActive() const
{
	if (BattleSurgeEndServerTime < 0.f || !GetWorld())
	{
		return false;
	}
	return GetCombatServerWorldTimeSeconds() < BattleSurgeEndServerTime;
}

float UAshenCombatComponent::GetBattleSurgeMeterAlpha() const
{
	return (BattleSurgeMaxMeter > KINDA_SMALL_NUMBER) ? FMath::Clamp(BattleSurgeMeter / BattleSurgeMaxMeter, 0.f, 1.f) : 0.f;
}

float UAshenCombatComponent::GetBattleSurgeTimeRemaining() const
{
	if (!IsBattleSurgeActive() || !GetWorld())
	{
		return 0.f;
	}
	return FMath::Max(0.f, BattleSurgeEndServerTime - GetCombatServerWorldTimeSeconds());
}

bool UAshenCombatComponent::TryActivateBattleSurge(float DurationSeconds, float SpeedBonus)
{
	if (!HasCombatAuthority() || !CanActivateBattleSurge() || !GetWorld())
	{
		return false;
	}
	const float Dur = (DurationSeconds > 0.f) ? DurationSeconds : BattleSurgeDefaultDuration;
	const float Bonus = (SpeedBonus >= 0.f) ? SpeedBonus : BattleSurgeDefaultSpeedBonus;
	BattleSurgeMeter = 0.f;
	BattleSurgeActiveDuration = Dur;
	BattleSurgeActiveSpeedBonus = Bonus;
	BattleSurgeEndServerTime = GetCombatServerWorldTimeSeconds() + Dur;
	bWasBattleSurgeActive = true;
	SyncCombatTags();
	RecordCombatEvent(TEXT("BATTLE SURGE!"));
	return true;
}

float UAshenCombatComponent::ComputeWindupDuration(float AuthoredWindupSeconds) const
{
	// Single attack-speed scaling (Dexterity + Battle Surge for melee swings), then a floor so TellLeadSeconds fits.
	const float SpeedMult = GetEffectiveAttackSpeedMultiplier(CurrentAttack != EAshenAttackVector::Kick);
	const float Scaled = AuthoredWindupSeconds / FMath::Max(0.25f, SpeedMult);
	constexpr float MinAnticipationBeforeTell = 0.12f;
	return (TellLeadSeconds > 0.f) ? FMath::Max(Scaled, TellLeadSeconds + MinAnticipationBeforeTell) : Scaled;
}

void UAshenCombatComponent::ConfigureTimingAndPoise(float InTellLeadSeconds, bool bInLightHitsFlinch, int32 InFlinchBudget, float InFlinchWindowSeconds, float InPoiseSeconds)
{
	TellLeadSeconds = FMath::Max(0.f, InTellLeadSeconds);
	bLightHitsFlinch = bInLightHitsFlinch;
	FlinchBudget = FMath::Max(0, InFlinchBudget);
	FlinchWindowSeconds = FMath::Max(0.f, InFlinchWindowSeconds);
	PoiseSeconds = FMath::Max(0.f, InPoiseSeconds);
	PoiseRemaining = 0.f;
	RecentFlinchTimes.Reset();
}

int32 UAshenCombatComponent::GetRecentFlinchCount() const
{
	if (!GetWorld())
	{
		return 0;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	int32 Count = 0;
	for (const float T : RecentFlinchTimes)
	{
		if (Now - T <= FlinchWindowSeconds)
		{
			++Count;
		}
	}
	return Count;
}

void UAshenCombatComponent::NoteSelfAction()
{
	ConsecutiveFlinches = 0;
}

bool UAshenCombatComponent::ConsumeFlinchBudget(AActor* Attacker)
{
	if (FlinchBudget <= 0 || !GetWorld())
	{
		return false; // Unlimited flinches (legacy / player default)
	}
	const float Now = GetWorld()->GetTimeSeconds();
	RecentFlinchTimes.RemoveAll([this, Now](float T) { return Now - T > FlinchWindowSeconds; });
	if (RecentFlinchTimes.Num() < FlinchBudget)
	{
		return false; // Budget left: this hit flinches normally
	}

	// Budget spent: shrug this hit off and gain poise for a moment. Flinch history is kept, so the budget still
	// counts over the whole window after poise ends and the AI keeps its pressure-block bonus.
	PoiseRemaining = PoiseSeconds;
	Telemetry.PoiseTriggers++;
	RecordCombatEvent(TEXT("UNSHAKEN"));
	OnPoiseTriggered.Broadcast(Attacker);
	return true;
}

float UAshenCombatComponent::GetPhaseAlpha() const
{
	if (PhaseDuration <= KINDA_SMALL_NUMBER)
	{
		return 0.f;
	}
	return FMath::Clamp(PhaseElapsed / PhaseDuration, 0.f, 1.f);
}
