// Copyright Ashen Spire. All Rights Reserved.

#include "AshenGameplayAbility.h"
#include "AbilitySystemComponent.h"
#include "AshenAttributeSet.h"
#include "AshenCharacter.h"
#include "AshenCombatComponent.h"
#include "AshenFireballProjectile.h"
#include "AshenGameplayTags.h"
#include "AshenSkillComponent.h"
#include "Camera/CameraComponent.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameplayEffect.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "Sound/SoundBase.h"
#include "WeaponDataAsset.h"

// ============================================================================
// UAshenGameplayAbility (Base GAS Active Skill)
// ============================================================================

UAshenGameplayAbility::UAshenGameplayAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
}

const UAshenSkillDataAsset* UAshenGameplayAbility::GetSkillData() const
{
	return Cast<UAshenSkillDataAsset>(GetCurrentSourceObject());
}

EAshenSkillSlot UAshenGameplayAbility::GetAssignedSlot() const
{
	if (const FGameplayAbilitySpec* Spec = GetCurrentAbilitySpec())
	{
		if (Spec->InputID >= 0 && Spec->InputID <= static_cast<int32>(EAshenSkillSlot::ComboSkill))
		{
			return static_cast<EAshenSkillSlot>(Spec->InputID);
		}
	}
	if (const UAshenSkillDataAsset* Data = GetSkillData())
	{
		return Data->PreferredSlot;
	}
	return EAshenSkillSlot::MainSkill1;
}

AAshenCharacter* UAshenGameplayAbility::GetAshenCharacter() const
{
	return Cast<AAshenCharacter>(GetAvatarActorFromActorInfo());
}

UAshenAttributeSet* UAshenGameplayAbility::GetAshenAttributes() const
{
	if (const AAshenCharacter* Char = GetAshenCharacter())
	{
		return Char->GetAttributeSet();
	}
	if (const UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		return const_cast<UAshenAttributeSet*>(ASC->GetSet<UAshenAttributeSet>());
	}
	return nullptr;
}

UAshenCombatComponent* UAshenGameplayAbility::GetAshenCombatComponent() const
{
	if (AActor* Avatar = GetAvatarActorFromActorInfo())
	{
		return Avatar->FindComponentByClass<UAshenCombatComponent>();
	}
	return nullptr;
}

UAshenSkillComponent* UAshenGameplayAbility::GetAshenSkillComponent() const
{
	if (AActor* Avatar = GetAvatarActorFromActorInfo())
	{
		return Avatar->FindComponentByClass<UAshenSkillComponent>();
	}
	return nullptr;
}

FGameplayTag UAshenGameplayAbility::ResolveCooldownTag() const
{
	if (const UAshenSkillDataAsset* Data = GetSkillData())
	{
		if (Data->CooldownTag.IsValid())
		{
			return Data->CooldownTag;
		}
	}
	return UAshenSkillLoadoutDataAsset::GetDefaultCooldownTagForSlot(GetAssignedSlot());
}

bool UAshenGameplayAbility::CanActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayTagContainer* SourceTags,
	const FGameplayTagContainer* TargetTags,
	FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}

	if (ActorInfo && ActorInfo->AvatarActor.IsValid())
	{
		if (const UAshenCombatComponent* Combat = ActorInfo->AvatarActor->FindComponentByClass<UAshenCombatComponent>())
		{
			if (Combat->IsDead() || Combat->IsStaggered())
			{
				return false;
			}
		}

		// Prevent overlapping active cast/charge skills (Frost Aura can be popped even during neutral or alongside other skills)
		if (!IsA<UAshenGA_FrostAura>())
		{
			if (const UAshenSkillComponent* SkillComp = ActorInfo->AvatarActor->FindComponentByClass<UAshenSkillComponent>())
			{
				if (SkillComp->IsAnyBlockingSkillActive())
				{
					return false;
				}
			}
		}
	}

	return true;
}

bool UAshenGameplayAbility::CheckCost(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!ActorInfo || !ActorInfo->AbilitySystemComponent.IsValid())
	{
		return false;
	}

	const FGameplayAbilitySpec* Spec = ActorInfo->AbilitySystemComponent->FindAbilitySpecFromHandle(Handle);
	const UAshenSkillDataAsset* Data = Spec ? Cast<UAshenSkillDataAsset>(Spec->SourceObject.Get()) : nullptr;
	if (!Data || Data->ResourceType == EAshenSkillResourceType::None || Data->ResourceCost <= 0.f)
	{
		return true;
	}

	const UAshenAttributeSet* Attrs = ActorInfo->AbilitySystemComponent->GetSet<UAshenAttributeSet>();
	if (!Attrs)
	{
		return true;
	}

	if (Data->ResourceType == EAshenSkillResourceType::Stamina)
	{
		return Attrs->GetStamina() >= Data->ResourceCost;
	}
	if (Data->ResourceType == EAshenSkillResourceType::Mana)
	{
		return Attrs->GetMana() >= Data->ResourceCost;
	}
	return true;
}

void UAshenGameplayAbility::ApplyCost(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo) const
{
	if (!ActorInfo || !ActorInfo->AbilitySystemComponent.IsValid())
	{
		return;
	}

	const FGameplayAbilitySpec* Spec = ActorInfo->AbilitySystemComponent->FindAbilitySpecFromHandle(Handle);
	const UAshenSkillDataAsset* Data = Spec ? Cast<UAshenSkillDataAsset>(Spec->SourceObject.Get()) : nullptr;
	if (!Data || Data->ResourceType == EAshenSkillResourceType::None || Data->ResourceCost <= 0.f)
	{
		return;
	}

	UAshenAttributeSet* Attrs = const_cast<UAshenAttributeSet*>(ActorInfo->AbilitySystemComponent->GetSet<UAshenAttributeSet>());
	if (!Attrs)
	{
		return;
	}

	if (Data->ResourceType == EAshenSkillResourceType::Stamina)
	{
		Attrs->SetStamina(FMath::Max(0.f, Attrs->GetStamina() - Data->ResourceCost));
	}
	else if (Data->ResourceType == EAshenSkillResourceType::Mana)
	{
		Attrs->SetMana(FMath::Max(0.f, Attrs->GetMana() - Data->ResourceCost));
	}
}

bool UAshenGameplayAbility::CheckCooldown(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!ActorInfo || !ActorInfo->AbilitySystemComponent.IsValid())
	{
		return false;
	}

	const FGameplayAbilitySpec* Spec = ActorInfo->AbilitySystemComponent->FindAbilitySpecFromHandle(Handle);
	const UAshenSkillDataAsset* Data = Spec ? Cast<UAshenSkillDataAsset>(Spec->SourceObject.Get()) : nullptr;
	const EAshenSkillSlot Slot = (Spec && Spec->InputID >= 0 && Spec->InputID <= static_cast<int32>(EAshenSkillSlot::ComboSkill))
		? static_cast<EAshenSkillSlot>(Spec->InputID)
		: (Data ? Data->PreferredSlot : EAshenSkillSlot::MainSkill1);
	const FGameplayTag CdTag = (Data && Data->CooldownTag.IsValid())
		? Data->CooldownTag
		: UAshenSkillLoadoutDataAsset::GetDefaultCooldownTagForSlot(Slot);

	return !ActorInfo->AbilitySystemComponent->HasMatchingGameplayTag(CdTag);
}

void UAshenGameplayAbility::ApplyCooldown(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo) const
{
	if (!ActorInfo || !ActorInfo->AbilitySystemComponent.IsValid())
	{
		return;
	}

	const FGameplayAbilitySpec* Spec = ActorInfo->AbilitySystemComponent->FindAbilitySpecFromHandle(Handle);
	const UAshenSkillDataAsset* Data = Spec ? Cast<UAshenSkillDataAsset>(Spec->SourceObject.Get()) : nullptr;
	const float CooldownDur = Data ? Data->CooldownSeconds : 5.0f;
	if (CooldownDur <= 0.f)
	{
		return;
	}

	const EAshenSkillSlot Slot = (Spec && Spec->InputID >= 0 && Spec->InputID <= static_cast<int32>(EAshenSkillSlot::ComboSkill))
		? static_cast<EAshenSkillSlot>(Spec->InputID)
		: (Data ? Data->PreferredSlot : EAshenSkillSlot::MainSkill1);
	const FGameplayTag CdTag = (Data && Data->CooldownTag.IsValid())
		? Data->CooldownTag
		: UAshenSkillLoadoutDataAsset::GetDefaultCooldownTagForSlot(Slot);

	UAbilitySystemComponent* ASC = ActorInfo->AbilitySystemComponent.Get();
	UGameplayEffect* CooldownGE = NewObject<UGameplayEffect>(GetTransientPackage(), NAME_None);
	CooldownGE->DurationPolicy = EGameplayEffectDurationType::HasDuration;
	CooldownGE->DurationMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(CooldownDur));

	FGameplayEffectContextHandle Context = ASC->MakeEffectContext();
	Context.AddSourceObject(this);
	FGameplayEffectSpec CooldownSpec(CooldownGE, Context, 1.f);
	CooldownSpec.DynamicGrantedTags.AddTag(CdTag);
	ASC->ApplyGameplayEffectSpecToSelf(CooldownSpec);
}

void UAshenGameplayAbility::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	if (UAshenSkillComponent* SkillComp = GetAshenSkillComponent())
	{
		SkillComp->UnregisterActiveAbility(this);
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UAshenGameplayAbility::InterruptMeleeForSkill() const
{
	if (UAshenCombatComponent* Combat = GetAshenCombatComponent())
	{
		Combat->ForceCancelActionForSkill();
	}
}

void UAshenGameplayAbility::PlaySkillSFX(const TSoftObjectPtr<USoundBase>& SoundPtr, float Volume, float PitchMin, float PitchMax) const
{
	AActor* Avatar = GetAvatarActorFromActorInfo();
	if (!Avatar || !Avatar->GetWorld() || IsRunningCommandlet() || SoundPtr.IsNull())
	{
		return;
	}

	const FString PkgName = SoundPtr.ToSoftObjectPath().GetLongPackageName();
	if (PkgName.IsEmpty() || !FPackageName::DoesPackageExist(PkgName))
	{
		return;
	}

	if (USoundBase* Sound = SoundPtr.LoadSynchronous())
	{
		UGameplayStatics::PlaySoundAtLocation(Avatar, Sound, Avatar->GetActorLocation(), Volume, FMath::RandRange(PitchMin, PitchMax));
	}
}

// ============================================================================
// [Q] UAshenGA_ShieldCharge — Hold-to-Charge Shield Ram
// ============================================================================

UAshenGA_ShieldCharge::UAshenGA_ShieldCharge()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
}

void UAshenGA_ShieldCharge::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CheckCost(Handle, ActorInfo) || !CheckCooldown(Handle, ActorInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	InterruptMeleeForSkill();

	bIsChargingHold = true;
	bIsRamming = false;
	ChargeElapsed = 0.f;
	ChargeAlpha = 0.f;
	CommittedChargeAlpha = 0.f;
	RamElapsed = 0.f;
	HitActorsThisRam.Reset();

	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		ASC->AddLooseGameplayTag(AshenGameplayTags::Skill_State_Charging);
	}
	if (UAshenSkillComponent* SkillComp = GetAshenSkillComponent())
	{
		SkillComp->RegisterActiveAbility(this);
		SkillComp->RecordSkillEvent(TEXT("SHIELD CHARGE — HOLD TO BUILD MOMENTUM"));
	}
	if (const UAshenSkillDataAsset* Data = GetSkillData())
	{
		PlaySkillSFX(Data->SFX_Cast, 0.45f, 0.72f, 0.80f);
	}
}

void UAshenGA_ShieldCharge::InputReleased(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo)
{
	if (bIsChargingHold && !bIsRamming)
	{
		CommitAndLaunchRam();
	}
}

void UAshenGA_ShieldCharge::CommitAndLaunchRam()
{
	if (!bIsChargingHold || bIsRamming)
	{
		return;
	}

	if (!CommitAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo))
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}

	bIsChargingHold = false;
	bIsRamming = true;
	RamElapsed = 0.f;
	CommittedChargeAlpha = ChargeAlpha;

	// Scale duration & velocity smoothly with hold time!
	// Tap (~0.0): snappy 0.22s burst @ 920 cm/s (~2m) | Full Charge (1.0): thunderous 0.50s ram @ 1620 cm/s (~8m)!
	RamDuration = FMath::Lerp(0.22f, 0.50f, CommittedChargeAlpha);
	RamSpeed = FMath::Lerp(920.f, 1620.f, CommittedChargeAlpha);

	if (AAshenCharacter* Char = GetAshenCharacter())
	{
		FVector AimFwd = Char->GetControlRotation().Vector();
		AimFwd.Z = 0.f;
		RamDirection = AimFwd.IsNearlyZero() ? Char->GetActorForwardVector().GetSafeNormal2D() : AimFwd.GetSafeNormal();
		if (UCharacterMovementComponent* MoveComp = Char->GetCharacterMovement())
		{
			MoveComp->Velocity = RamDirection * RamSpeed;
		}
	}

	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		ASC->RemoveLooseGameplayTag(AshenGameplayTags::Skill_State_Charging);
		ASC->AddLooseGameplayTag(AshenGameplayTags::Skill_State_ShieldRamming);
	}

	if (UAshenSkillComponent* SkillComp = GetAshenSkillComponent())
	{
		SkillComp->NotifyCameraImpulse(-2.2f - 2.4f * CommittedChargeAlpha, 3.0f, 5.5f + 5.5f * CommittedChargeAlpha);
		SkillComp->RecordSkillEvent(FString::Printf(TEXT("SHIELD RAM! (%.0f%% CHARGE)"), CommittedChargeAlpha * 100.f));
	}

	if (const UAshenSkillDataAsset* Data = GetSkillData())
	{
		PlaySkillSFX(Data->SFX_Cast, 0.92f, 0.80f + 0.18f * CommittedChargeAlpha, 0.90f + 0.18f * CommittedChargeAlpha);
	}
}

void UAshenGA_ShieldCharge::TickSkill(float DeltaTime)
{
	const UAshenSkillDataAsset* Data = GetSkillData();
	const float MaxCharge = Data ? FMath::Max(0.15f, Data->MaxChargeSeconds) : 1.15f;

	if (bIsChargingHold)
	{
		ChargeElapsed += DeltaTime;
		ChargeAlpha = FMath::Clamp(ChargeElapsed / MaxCharge, 0.f, 1.f);

		// Auto-launch if held well past peak tension so player never locks up
		if (ChargeElapsed >= MaxCharge + 0.45f)
		{
			CommitAndLaunchRam();
		}
		return;
	}

	if (bIsRamming)
	{
		RamElapsed += DeltaTime;

		if (AAshenCharacter* Char = GetAshenCharacter())
		{
			// Allow subtle responsive steering into targets during the charge
			FVector SteerFwd = Char->GetControlRotation().Vector();
			SteerFwd.Z = 0.f;
			if (!SteerFwd.IsNearlyZero())
			{
				RamDirection = FMath::VInterpNormalRotationTo(RamDirection, SteerFwd.GetSafeNormal(), DeltaTime, 70.f);
			}

			if (UCharacterMovementComponent* MoveComp = Char->GetCharacterMovement())
			{
				const float RamProgress = FMath::Clamp(RamElapsed / FMath::Max(0.05f, RamDuration), 0.f, 1.f);
				const float SpeedCurve = FMath::Lerp(1.0f, 0.72f, RamProgress * RamProgress);
				const float CurrentZ = MoveComp->Velocity.Z;
				MoveComp->Velocity = RamDirection * (RamSpeed * SpeedCurve) + FVector(0.f, 0.f, CurrentZ);
			}
		}

		PerformRamCollisionSweep();

		if (RamElapsed >= RamDuration)
		{
			EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
		}
	}
}

void UAshenGA_ShieldCharge::PerformRamCollisionSweep()
{
	AAshenCharacter* Char = GetAshenCharacter();
	UWorld* World = Char ? Char->GetWorld() : nullptr;
	if (!Char || !World)
	{
		return;
	}

	const UAshenSkillDataAsset* Data = GetSkillData();
	const UAshenAttributeSet* Attrs = GetAshenAttributes();
	UAshenCombatComponent* OwnerCombat = GetAshenCombatComponent();

	const float SweepRadius = Data ? Data->RangeOrRadius : 92.f;
	const FVector Start = Char->GetActorLocation() + FVector(0.f, 0.f, 10.f);
	const FVector End = Start + RamDirection * 115.f;

	TArray<FHitResult> Hits;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(AshenShieldCharge), false, Char);
	World->SweepMultiByObjectType(Hits, Start, End, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(SweepRadius), QueryParams);

	const float StrMult = Attrs ? (1.0f + FMath::Max(0.f, Attrs->GetStrength() - 10.f) * 0.04f) : 1.0f;
	const float ChargeDmgMult = FMath::Lerp(1.0f, 2.4f, CommittedChargeAlpha);
	const float BaseDmg = (Data ? Data->BaseDamage : 24.f) * ChargeDmgMult * StrMult;
	const float PostureDmg = (Data ? Data->BasePostureDamage : 48.f) * ChargeDmgMult * StrMult;
	const float Knockback = (Data ? Data->ImpulseStrength : 340.f) * FMath::Lerp(1.0f, 2.35f, CommittedChargeAlpha);

	for (const FHitResult& Hit : Hits)
	{
		AActor* HitActor = Hit.GetActor();
		if (!HitActor || HitActor == Char || HitActorsThisRam.Contains(HitActor))
		{
			continue;
		}

		UAshenCombatComponent* TargetCombat = HitActor->FindComponentByClass<UAshenCombatComponent>();
		if (!TargetCombat || TargetCombat->IsDead())
		{
			continue;
		}

		HitActorsThisRam.Add(HitActor);

		const float KnockdownForce = FMath::Lerp(260.f, 760.f, CommittedChargeAlpha) * StrMult;

		FAshenMeleeHitInfo RamInfo;
		RamInfo.Attacker = Char;
		RamInfo.AttackerCombat = OwnerCombat;
		RamInfo.AttackVector = EAshenAttackVector::ShieldBash;
		RamInfo.ComboNodeId = TEXT("Skill_ShieldCharge");
		RamInfo.BaseDamage = BaseDmg;
		RamInfo.PostureDamage = PostureDmg;
		RamInfo.ArmorPierceRatio = 0.80f;
		RamInfo.StaggerImpulse = Knockback;
		RamInfo.KnockdownForce = KnockdownForce;
		RamInfo.HitstopSeconds = 0.065f;
		RamInfo.bIsHeavy = true;
		RamInfo.bBreaksGuard = true; // Shatters enemy shields cleanly!
		RamInfo.bIgnoresShield = (CommittedChargeAlpha >= 0.65f);
		RamInfo.bCanKnockdownRagdoll = true;
		RamInfo.HitLocation = Hit.ImpactPoint.IsNearlyZero() ? HitActor->GetActorLocation() : FVector(Hit.ImpactPoint);
		RamInfo.SwingDirection = RamDirection;

		const EAshenHitOutcome Outcome = TargetCombat->ReceiveMeleeHit(RamInfo);
		if (OwnerCombat)
		{
			OwnerCombat->ApplyHitstop(0.060f);
		}
		if (UAshenSkillComponent* SkillComp = GetAshenSkillComponent())
		{
			SkillComp->NotifyCameraImpulse(-4.8f - 2.5f * CommittedChargeAlpha, 3.8f, -2.5f);
			SkillComp->RecordSkillEvent(Outcome == EAshenHitOutcome::GuardBroken
				? FString::Printf(TEXT("SHIELD RAM SHATTER! (%.0f DMG)"), BaseDmg)
				: FString::Printf(TEXT("SHIELD RAM IMPACT! (%.0f DMG)"), BaseDmg));
		}
		if (Data)
		{
			PlaySkillSFX(Data->SFX_Impact, 1.0f, 0.86f, 0.96f);
		}
	}
}

void UAshenGA_ShieldCharge::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	if (bIsRamming)
	{
		if (AAshenCharacter* Char = GetAshenCharacter())
		{
			if (UCharacterMovementComponent* MoveComp = Char->GetCharacterMovement())
			{
				MoveComp->Velocity.X *= 0.35f;
				MoveComp->Velocity.Y *= 0.35f;
			}
		}
	}

	bIsChargingHold = false;
	bIsRamming = false;
	ChargeAlpha = 0.f;

	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		ASC->RemoveLooseGameplayTag(AshenGameplayTags::Skill_State_Charging);
		ASC->RemoveLooseGameplayTag(AshenGameplayTags::Skill_State_ShieldRamming);
	}

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

// ============================================================================
// [E] UAshenGA_OverheadStrike — Devastating Overhead Execution Cleave
// ============================================================================

UAshenGA_OverheadStrike::UAshenGA_OverheadStrike()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
}

void UAshenGA_OverheadStrike::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	InterruptMeleeForSkill();

	const UAshenSkillDataAsset* Data = GetSkillData();
	const UAshenAttributeSet* Attrs = GetAshenAttributes();
	// Deliberate, heavy windup — only lightly sped up by Dexterity so it always feels drastic & high-risk
	const float RawSpeed = Attrs ? Attrs->GetAttackSpeedMultiplier() : 1.0f;
	const float SpeedMult = FMath::Lerp(1.0f, FMath::Clamp(RawSpeed, 0.85f, 1.35f), 0.45f);

	WindupDur = (Data ? Data->WindupSeconds : 0.56f) / SpeedMult;
	ActiveDur = (Data ? Data->ActiveSeconds : 0.18f) / SpeedMult;
	RecoveryDur = (Data ? Data->RecoverySeconds : 0.42f) / SpeedMult;
	TotalDuration = WindupDur + ActiveDur + RecoveryDur;
	Elapsed = 0.f;
	bActive = true;
	bHasStruck = false;

	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		ASC->AddLooseGameplayTag(AshenGameplayTags::Skill_State_Casting);
	}
	if (AAshenCharacter* Char = GetAshenCharacter())
	{
		if (const UAshenCombatComponent* Combat = GetAshenCombatComponent())
		{
			if (const UWeaponDataAsset* Weapon = Combat->GetEquippedWeapon())
			{
				Char->PlaySkillAnim(Weapon->AnimOverhead.LoadSynchronous(), TotalDuration);
			}
		}
	}
	if (UAshenSkillComponent* SkillComp = GetAshenSkillComponent())
	{
		SkillComp->RegisterActiveAbility(this);
		SkillComp->NotifyCameraImpulse(+4.2f, 0.f, -3.5f);
		SkillComp->RecordSkillEvent(TEXT("OVERHEAD SLAM — WINDING UP!"));
	}
}

void UAshenGA_OverheadStrike::TickSkill(float DeltaTime)
{
	if (!bActive)
	{
		return;
	}

	Elapsed += DeltaTime;

	if (!bHasStruck && Elapsed >= WindupDur)
	{
		bHasStruck = true;
		ExecuteOverheadCleave();
	}

	if (Elapsed >= TotalDuration)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

float UAshenGA_OverheadStrike::GetOverheadPhaseNormalized() const
{
	if (!bActive || TotalDuration <= KINDA_SMALL_NUMBER)
	{
		return 0.f;
	}
	return FMath::Clamp(Elapsed / TotalDuration, 0.f, 1.f);
}

void UAshenGA_OverheadStrike::ExecuteOverheadCleave()
{
	AAshenCharacter* Char = GetAshenCharacter();
	UWorld* World = Char ? Char->GetWorld() : nullptr;
	if (!Char || !World)
	{
		return;
	}

	const UAshenSkillDataAsset* Data = GetSkillData();
	const UAshenAttributeSet* Attrs = GetAshenAttributes();
	UAshenCombatComponent* OwnerCombat = GetAshenCombatComponent();

	FVector Fwd = Char->GetControlRotation().Vector();
	Fwd.Z = 0.f;
	Fwd = Fwd.IsNearlyZero() ? Char->GetActorForwardVector().GetSafeNormal2D() : Fwd.GetSafeNormal();

	// Heavy forward step lunge into the crushing slam
	if (Char->GetCharacterMovement() && Char->GetCharacterMovement()->IsMovingOnGround())
	{
		Char->LaunchCharacter(Fwd * 345.f, false, false);
	}

	if (Data)
	{
		PlaySkillSFX(Data->SFX_Cast, 1.0f, 0.72f, 0.80f);
	}
	if (UAshenSkillComponent* SkillComp = GetAshenSkillComponent())
	{
		SkillComp->NotifyCameraImpulse(-9.5f, FMath::RandRange(-1.8f, 1.8f), +5.5f);
	}

	const float Reach = Data ? Data->RangeOrRadius : 255.f;
	const float StrMult = Attrs ? (1.0f + FMath::Max(0.f, Attrs->GetStrength() - 10.f) * 0.05f) : 1.0f;
	const float FinalDmg = (Data ? Data->BaseDamage : 92.f) * StrMult;
	const float FinalPosture = (Data ? Data->BasePostureDamage : 125.f) * StrMult;
	const float Impulse = Data ? Data->ImpulseStrength : 440.f;

	const FVector Origin = Char->GetActorLocation() + FVector(0.f, 0.f, 25.f);
	const FVector SweepEnd = Origin + Fwd * Reach;

	TArray<FHitResult> Hits;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(AshenOverheadSkill), false, Char);
	World->SweepMultiByObjectType(Hits, Origin, SweepEnd, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeCapsule(84.f, 76.f), QueryParams);

	TArray<AActor*> HitTargets;
	for (const FHitResult& Hit : Hits)
	{
		AActor* HitActor = Hit.GetActor();
		if (!HitActor || HitActor == Char || HitTargets.Contains(HitActor) || HitTargets.Num() >= 3)
		{
			continue;
		}
		UAshenCombatComponent* TargetCombat = HitActor->FindComponentByClass<UAshenCombatComponent>();
		if (!TargetCombat || TargetCombat->IsDead())
		{
			continue;
		}
		HitTargets.Add(HitActor);

		FAshenMeleeHitInfo CleaveInfo;
		CleaveInfo.Attacker = Char;
		CleaveInfo.AttackerCombat = OwnerCombat;
		CleaveInfo.AttackVector = EAshenAttackVector::Overhead;
		CleaveInfo.ComboNodeId = TEXT("Skill_OverheadStrike");
		CleaveInfo.BaseDamage = FinalDmg;
		CleaveInfo.PostureDamage = FinalPosture;
		CleaveInfo.ArmorPierceRatio = 1.0f;
		CleaveInfo.StaggerImpulse = Impulse;
		CleaveInfo.HitstopSeconds = 0.115f;
		CleaveInfo.bIsHeavy = true;
		CleaveInfo.bBreaksGuard = true;
		CleaveInfo.bIgnoresShield = false;
		CleaveInfo.HitLocation = Hit.ImpactPoint.IsNearlyZero() ? HitActor->GetActorLocation() : FVector(Hit.ImpactPoint);
		CleaveInfo.SwingDirection = Fwd;

		const EAshenHitOutcome Outcome = TargetCombat->ReceiveMeleeHit(CleaveInfo);
		if (OwnerCombat)
		{
			OwnerCombat->ApplyHitstop(0.115f);
		}
		if (Data)
		{
			PlaySkillSFX(Data->SFX_Impact, 1.0f, 0.78f, 0.88f);
		}
		if (UAshenSkillComponent* SkillComp = GetAshenSkillComponent())
		{
			SkillComp->RecordSkillEvent(Outcome == EAshenHitOutcome::LethalHit
				? TEXT("OVERHEAD EXECUTION!")
				: (Outcome == EAshenHitOutcome::RiposteHit
					? FString::Printf(TEXT("DEVASTATING RIPOSTE SLAM! (%.0f DMG)"), FinalDmg * 2.25f)
					: FString::Printf(TEXT("OVERHEAD SLAM! (%.0f DMG)"), FinalDmg)));
		}
	}
}

void UAshenGA_OverheadStrike::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	bActive = false;
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		ASC->RemoveLooseGameplayTag(AshenGameplayTags::Skill_State_Casting);
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

// ============================================================================
// [R] UAshenGA_Fireball — Sword-Point Gathering Flame -> Explosive Fireball
// ============================================================================

UAshenGA_Fireball::UAshenGA_Fireball()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
}

void UAshenGA_Fireball::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	InterruptMeleeForSkill();

	const UAshenSkillDataAsset* Data = GetSkillData();
	const UAshenAttributeSet* Attrs = GetAshenAttributes();
	// Cast speed scales cleanly with Intelligence (baseline 8 = 1.0x weighty gather; future ClassLevel hook slots in here!)
	const float IntDelta = Attrs ? FMath::Max(0.f, Attrs->GetIntelligence() - 8.f) : 0.f;
	const float CastSpeedMult = FMath::Clamp(1.0f + IntDelta * 0.03f, 0.85f, 1.75f);

	WindupDur = (Data ? FMath::Max(0.25f, Data->WindupSeconds) : 0.62f) / CastSpeedMult;
	RecoveryDur = (Data ? FMath::Max(0.12f, Data->RecoverySeconds) : 0.28f) / CastSpeedMult;
	TotalDuration = WindupDur + RecoveryDur;
	Elapsed = 0.f;
	bActive = true;
	bHasFired = false;

	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		ASC->AddLooseGameplayTag(AshenGameplayTags::Skill_State_Casting);
	}
	if (AAshenCharacter* Char = GetAshenCharacter())
	{
		if (const UAshenCombatComponent* Combat = GetAshenCombatComponent())
		{
			if (const UWeaponDataAsset* Weapon = Combat->GetEquippedWeapon())
			{
				// Extend blade straight forward while flames gather along it to the tip!
				Char->PlaySkillAnim(Weapon->AnimThrust.LoadSynchronous(), TotalDuration * 1.15f);
			}
		}
	}
	if (UAshenSkillComponent* SkillComp = GetAshenSkillComponent())
	{
		SkillComp->RegisterActiveAbility(this);
		SkillComp->NotifyCameraImpulse(-0.8f, 0.f, -2.5f);
		SkillComp->RecordSkillEvent(TEXT("GATHERING FLAME..."));
	}
	if (Data)
	{
		// Low gathering rush sound during windup
		PlaySkillSFX(Data->SFX_Cast, 0.55f, 0.65f, 0.75f);
	}
}

void UAshenGA_Fireball::TickSkill(float DeltaTime)
{
	if (!bActive)
	{
		return;
	}

	Elapsed += DeltaTime;

	if (!bHasFired && Elapsed >= WindupDur)
	{
		bHasFired = true;
		FireProjectileFromSwordTip();
	}

	if (Elapsed >= TotalDuration)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UAshenGA_Fireball::FireProjectileFromSwordTip()
{
	AAshenCharacter* Char = GetAshenCharacter();
	UWorld* World = Char ? Char->GetWorld() : nullptr;
	if (!Char || !World)
	{
		return;
	}

	const UAshenSkillDataAsset* Data = GetSkillData();
	const UAshenAttributeSet* Attrs = GetAshenAttributes();

	// Compute dead-center aim target from camera crosshair so the sword-tip shot flies straight on reticle
	FVector CamLoc = Char->GetActorLocation() + FVector(0.f, 0.f, 78.f);
	FVector CamFwd = Char->GetControlRotation().Vector();
	FVector CamRight = FRotationMatrix(Char->GetControlRotation()).GetScaledAxis(EAxis::Y);
	if (const UCameraComponent* Cam = Char->GetFirstPersonCamera())
	{
		CamLoc = Cam->GetComponentLocation();
		CamFwd = Cam->GetForwardVector();
		CamRight = Cam->GetRightVector();
	}

	FVector AimTarget = CamLoc + CamFwd * 4000.f;
	FHitResult AimHit;
	FCollisionQueryParams AimParams(SCENE_QUERY_STAT(AshenFireballAim), false, Char);
	if (World->LineTraceSingleByChannel(AimHit, CamLoc + CamFwd * 45.f, AimTarget, ECC_Visibility, AimParams))
	{
		AimTarget = AimHit.ImpactPoint;
	}

	// Spawn cleanly at the extended sword tip in front of the Knight
	const FVector SpawnLoc = CamLoc + CamFwd * 88.f + CamRight * 10.f - FVector(0.f, 0.f, 6.f);
	FVector LaunchDir = (AimTarget - SpawnLoc).GetSafeNormal();
	if (LaunchDir.IsNearlyZero() || FVector::DotProduct(LaunchDir, CamFwd) < 0.25f)
	{
		LaunchDir = CamFwd;
	}

	const float IntMult = Attrs ? (1.0f + FMath::Max(0.f, Attrs->GetIntelligence() - 8.f) * 0.05f) : 1.0f;
	const float BaseDmg = (Data ? Data->BaseDamage : 50.f) * IntMult;
	const float PostureDmg = (Data ? Data->BasePostureDamage : 38.f) * IntMult;
	const float BlastRadius = Data ? Data->RangeOrRadius : 280.f;
	const float Impulse = Data ? Data->ImpulseStrength : 410.f;

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = Char;
	SpawnParams.Instigator = Char;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	if (AAshenFireballProjectile* Proj = World->SpawnActor<AAshenFireballProjectile>(AAshenFireballProjectile::StaticClass(), SpawnLoc, LaunchDir.Rotation(), SpawnParams))
	{
		Proj->InitializeFireball(Char, LaunchDir, BaseDmg, PostureDmg, BlastRadius, Impulse, Data ? Data->SFX_Impact : TSoftObjectPtr<USoundBase>());
	}

	if (Data)
	{
		PlaySkillSFX(Data->SFX_Cast, 0.95f, 1.05f, 1.18f);
	}
	if (UAshenSkillComponent* SkillComp = GetAshenSkillComponent())
	{
		SkillComp->NotifyCameraImpulse(+3.2f, -1.2f, +3.0f);
		SkillComp->RecordSkillEvent(TEXT("BLADE FIREBALL!"));
	}
}

void UAshenGA_Fireball::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	bActive = false;
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		ASC->RemoveLooseGameplayTag(AshenGameplayTags::Skill_State_Casting);
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

// ============================================================================
// [F] UAshenGA_FrostAura — Knight + Elementalist Synergy Glacial Ward Aura
// ============================================================================

UAshenGA_FrostAura::UAshenGA_FrostAura()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
}

void UAshenGA_FrostAura::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	const UAshenSkillDataAsset* Data = GetSkillData();
	AuraDuration = (Data && Data->EffectDuration > 0.f) ? Data->EffectDuration : 6.0f;
	AuraRadius = (Data && Data->RangeOrRadius > 0.f) ? Data->RangeOrRadius : 445.f;
	AuraElapsed = 0.f;
	PulseAccumulator = 0.f;
	bAuraActive = true;

	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		ASC->AddLooseGameplayTag(AshenGameplayTags::Skill_Buff_FrostAura);
	}
	if (UAshenSkillComponent* SkillComp = GetAshenSkillComponent())
	{
		SkillComp->RegisterActiveAbility(this);
		SkillComp->NotifyCameraImpulse(-1.6f, 0.f, +3.5f);
		SkillComp->RecordSkillEvent(TEXT("FROST AURA ACTIVE! (-25% DMG TAKEN / CHILL)"));
	}
	if (Data)
	{
		// Shimmering crystalline ring sound on activation
		PlaySkillSFX(Data->SFX_Cast, 0.80f, 1.24f, 1.34f);
	}

	// Immediate opening frost burst on cast!
	TriggerFrostPulse();
}

void UAshenGA_FrostAura::TickSkill(float DeltaTime)
{
	if (!bAuraActive)
	{
		return;
	}

	AuraElapsed += DeltaTime;
	PulseAccumulator += DeltaTime;

	while (PulseAccumulator >= PulseInterval && AuraElapsed < AuraDuration)
	{
		PulseAccumulator -= PulseInterval;
		TriggerFrostPulse();
	}

	if (AuraElapsed >= AuraDuration)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UAshenGA_FrostAura::TriggerFrostPulse()
{
	AActor* Avatar = GetAvatarActorFromActorInfo();
	UWorld* World = Avatar ? Avatar->GetWorld() : nullptr;
	if (!Avatar || !World)
	{
		return;
	}

	const UAshenSkillDataAsset* Data = GetSkillData();
	const UAshenAttributeSet* Attrs = GetAshenAttributes();
	UAshenCombatComponent* OwnerCombat = GetAshenCombatComponent();

	const float IntMult = Attrs ? (1.0f + FMath::Max(0.f, Attrs->GetIntelligence() - 8.f) * 0.04f) : 1.0f;
	const float PulseDmg = (Data ? Data->BaseDamage : 10.f) * IntMult;
	const float PulsePosture = (Data ? Data->BasePostureDamage : 10.f) * IntMult;
	const FVector Center = Avatar->GetActorLocation();

	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Candidate = *It;
		if (!Candidate || Candidate == Avatar)
		{
			continue;
		}
		UAshenCombatComponent* TargetCombat = Candidate->FindComponentByClass<UAshenCombatComponent>();
		if (!TargetCombat || TargetCombat->IsDead())
		{
			continue;
		}

		if (FVector::Dist2D(Candidate->GetActorLocation(), Center) > AuraRadius)
		{
			continue;
		}

		// Inflict 2.2s Chill (40% move slow + 25% swing slow)
		TargetCombat->ApplyChill(2.2f);

		FAshenMeleeHitInfo FrostInfo;
		FrostInfo.Attacker = Avatar;
		FrostInfo.AttackerCombat = OwnerCombat;
		FrostInfo.AttackVector = EAshenAttackVector::None;
		FrostInfo.ComboNodeId = TEXT("Skill_FrostAura");
		FrostInfo.BaseDamage = PulseDmg;
		FrostInfo.PostureDamage = PulsePosture;
		FrostInfo.ArmorPierceRatio = 1.0f;
		FrostInfo.StaggerImpulse = 0.f;
		FrostInfo.HitstopSeconds = 0.f; // Smooth pulsing aura should never stutter-freeze player combat flow
		FrostInfo.bIsHeavy = false;
		FrostInfo.bBreaksGuard = false;
		FrostInfo.bIgnoresShield = true;
		FrostInfo.bIsMagical = true;
		FrostInfo.HitLocation = Candidate->GetActorLocation();
		FrostInfo.SwingDirection = (Candidate->GetActorLocation() - Center).GetSafeNormal2D();

		TargetCombat->ReceiveMeleeHit(FrostInfo);
	}
}

void UAshenGA_FrostAura::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	bAuraActive = false;
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		ASC->RemoveLooseGameplayTag(AshenGameplayTags::Skill_Buff_FrostAura);
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
