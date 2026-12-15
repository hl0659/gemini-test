// Copyright Ashen Spire. All Rights Reserved.

#include "AshenProjectileVfxSettings.h"
#include "AshenEnemyVisualsComponent.h"
#include "AshenEnemyAudioComponent.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "AshenAIController.h"
#include "AshenAnimInstance.h"
#include "AshenCombatModule.h"
#include "AshenEnemyAnimInstance.h"
#include "AshenEnemyCharacter.h"
#include "AshenEnemyVisualProfile.h"
#include "AshenEquipmentComponent.h"
#include "AshenHeadAnimInstance.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "WeaponDataAsset.h"

UAshenEnemyVisualsComponent::UAshenEnemyVisualsComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

AAshenEnemyCharacter* UAshenEnemyVisualsComponent::GetEnemyOwner() const
{
	return Cast<AAshenEnemyCharacter>(GetOwner());
}

void UAshenEnemyVisualsComponent::SetupEnemyWeaponProfiles()
{
	AAshenEnemyCharacter* Owner = GetEnemyOwner();
	if (!Owner)
	{
		return;
	}
	AAshenEnemyCharacter& E = *Owner;
	if (!E.CombatComponent)
	{
		return;
	}

	UWeaponDataAsset* SrcWeapon = Cast<UWeaponDataAsset>(E.CombatComponent->EquippedWeapon);
	if (!SrcWeapon)
	{
		SrcWeapon = LoadObject<UWeaponDataAsset>(nullptr, UWeaponDataAsset::DefaultArmingSwordAssetPath);
	}
	UWeaponDataAsset* EnemyWeapon = nullptr;
	if (SrcWeapon && SrcWeapon->GetOuter() == Owner)
	{
		// Already an enemy-owned runtime copy — safe to re-tune in place.
		EnemyWeapon = SrcWeapon;
	}
	else if (SrcWeapon)
	{
		// Never mutate a shared on-disk WeaponDataAsset (e.g. DA_Weapon_ArmingSword) in place!
		EnemyWeapon = DuplicateObject<UWeaponDataAsset>(SrcWeapon, Owner, MakeUniqueObjectName(Owner, UWeaponDataAsset::StaticClass(), TEXT("EnemySwordsmanWeapon")));
	}
	else
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::SetupEnemyWeaponProfiles: Failed to load base weapon DataAsset '%s'."),
			UWeaponDataAsset::DefaultArmingSwordAssetPath);
		return;
	}

	EnemyWeapon->WeaponDisplayName = FText::FromString(TEXT("Swordsman Longsword"));
	EnemyWeapon->WeaponMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Art/Meshes/Weapons/SM_Weapon_KnightLongsword_01.SM_Weapon_KnightLongsword_01")));
	EnemyWeapon->BladeLengthCm = 92.f;
	EnemyWeapon->BaseParryWindowSeconds = 0.0f; // Enemy uses a plain weapon Block (player gets Timed Parry!)

	// Modern AnimBP enemies (humanoid Rival Climbers, Training Dummies, and any VisualProfile creature like Goblin)
	// derive phase timings from authored montage notifies and use CMC montage root motion + MotionWarping.
	// Legacy Floor-1 monsters (Ash Hound / Troll / Vault Guardian) keep their legacy lunge impulses until A4.
	const UAshenEnemyVisualProfile* ActiveVisualProfile = E.ActiveVisualProfile;
	const bool bUseModernMontageTimings = E.bUseEnemyAnimBP && (ActiveVisualProfile != nullptr || E.IsTrainingDummy() || E.EnemyRole == EAshenEnemyRole::RivalSwordsman || E.EnemyRole == EAshenEnemyRole::RivalPyromancer);
	auto ApplyMontageTimingsOrLegacy = [&](EAshenAttackVector Vec, FAshenAttackProfile& Prof, float MinReadableWindup, float LegacyWindup, float LegacyActive, float LegacyRecovery, float LegacyLunge)
	{
		if (bUseModernMontageTimings)
		{
			if (const FAshenMontagePhaseTimings* T = E.AttackMontageTimings.Find(Vec))
			{
				if (T->bValid)
				{
					Prof.WindupTime = FMath::Max(MinReadableWindup, T->GetWindupDuration());
					Prof.ActiveTime = T->GetActiveDuration();
					Prof.RecoveryTime = T->GetRecoveryDuration();
					Prof.ForwardLungeImpulse = 0.f;
					return;
				}
			}
		}
		Prof.WindupTime = LegacyWindup;
		Prof.ActiveTime = LegacyActive;
		Prof.RecoveryTime = LegacyRecovery;
		Prof.ForwardLungeImpulse = LegacyLunge;
	};

	const float WindupFloorBase = ActiveVisualProfile ? ActiveVisualProfile->MinReadableWindupSec : 0.46f;
	const float LightDmgBase    = ActiveVisualProfile ? ActiveVisualProfile->BaseLightDamage : 24.f;
	const float HeavyDmgBase    = ActiveVisualProfile ? ActiveVisualProfile->BaseHeavyDamage : 36.f;
	const float PostureDmgBase  = ActiveVisualProfile ? ActiveVisualProfile->BasePostureDamage : 26.f;
	const float ReachBase       = ActiveVisualProfile ? ActiveVisualProfile->WeaponReachCm : 175.f;
	const float SweepBase       = ActiveVisualProfile ? ActiveVisualProfile->WeaponSweepRadiusCm : 28.f;
	if (ActiveVisualProfile)
	{
		EnemyWeapon->WeaponDisplayName = FText::FromString(E.EnemyDisplayName + TEXT(" Weapon"));
		if (!ActiveVisualProfile->PrimaryWeaponMesh.IsNull())
		{
			EnemyWeapon->WeaponMesh = ActiveVisualProfile->PrimaryWeaponMesh;
		}
		EnemyWeapon->BladeLengthCm = ActiveVisualProfile->WeaponBladeLengthCm;
	}

	EnemyWeapon->SlashRightProfile = FAshenAttackProfile();
	ApplyMontageTimingsOrLegacy(EAshenAttackVector::SlashRight, EnemyWeapon->SlashRightProfile, WindupFloorBase, 0.58f, 0.20f, 0.42f, 140.f);
	EnemyWeapon->SlashRightProfile.BaseDamage = LightDmgBase;
	EnemyWeapon->SlashRightProfile.PostureDamage = PostureDmgBase;
	EnemyWeapon->SlashRightProfile.ReachCm = ReachBase;
	EnemyWeapon->SlashRightProfile.SweepRadiusCm = SweepBase;

	EnemyWeapon->SlashLeftProfile = EnemyWeapon->SlashRightProfile;
	ApplyMontageTimingsOrLegacy(EAshenAttackVector::SlashLeft, EnemyWeapon->SlashLeftProfile, WindupFloorBase, 0.58f, 0.20f, 0.42f, 140.f);

	EnemyWeapon->ThrustProfile = FAshenAttackProfile();
	ApplyMontageTimingsOrLegacy(EAshenAttackVector::Thrust, EnemyWeapon->ThrustProfile, ActiveVisualProfile ? WindupFloorBase : 0.50f, 0.52f, 0.20f, 0.38f, 210.f);
	EnemyWeapon->ThrustProfile.BaseDamage = LightDmgBase * 0.92f;
	EnemyWeapon->ThrustProfile.PostureDamage = PostureDmgBase * 0.85f;
	EnemyWeapon->ThrustProfile.ReachCm = ReachBase + 18.f;
	EnemyWeapon->ThrustProfile.SweepRadiusCm = FMath::Max(18.f, SweepBase - 4.f);

	EnemyWeapon->OverheadProfile = FAshenAttackProfile();
	ApplyMontageTimingsOrLegacy(EAshenAttackVector::Overhead, EnemyWeapon->OverheadProfile, ActiveVisualProfile ? (WindupFloorBase + 0.08f) : 0.58f, 0.72f, 0.22f, 0.46f, 170.f);
	EnemyWeapon->OverheadProfile.BaseDamage = HeavyDmgBase;
	EnemyWeapon->OverheadProfile.PostureDamage = PostureDmgBase * 1.65f;
	EnemyWeapon->OverheadProfile.ReachCm = ReachBase + 10.f;
	EnemyWeapon->OverheadProfile.SweepRadiusCm = SweepBase;

	EnemyWeapon->DashAttackProfile = FAshenAttackProfile();
	ApplyMontageTimingsOrLegacy(EAshenAttackVector::DashAttack, EnemyWeapon->DashAttackProfile, ActiveVisualProfile ? (WindupFloorBase + 0.06f) : 0.54f, 0.56f, 0.18f, 0.48f, 260.f);
	EnemyWeapon->DashAttackProfile.BaseDamage = (LightDmgBase + HeavyDmgBase) * 0.5f;
	EnemyWeapon->DashAttackProfile.PostureDamage = PostureDmgBase * 1.2f;
	EnemyWeapon->DashAttackProfile.ReachCm = ReachBase + 22.f;
	EnemyWeapon->DashAttackProfile.SweepRadiusCm = SweepBase + 2.f;

	E.CombatComponent->SetUseMontageRootMotion(bUseModernMontageTimings && (!ActiveVisualProfile || ActiveVisualProfile->bUsesRootMotionMontages));

	if (E.EnemyRole == EAshenEnemyRole::HeavyBrute)
	{
		EnemyWeapon->SlashRightProfile.ReachCm = 235.f;
		EnemyWeapon->SlashLeftProfile.ReachCm = 235.f;
		EnemyWeapon->OverheadProfile.ReachCm = 250.f;
		EnemyWeapon->OverheadProfile.SweepRadiusCm = 38.f;
	}
	else if (E.EnemyRole == EAshenEnemyRole::DungeonMiniBoss)
	{
		EnemyWeapon->SlashRightProfile.ReachCm = 260.f;
		EnemyWeapon->SlashLeftProfile.ReachCm = 260.f;
		EnemyWeapon->ThrustProfile.ReachCm = 280.f;
		EnemyWeapon->OverheadProfile.ReachCm = 270.f;
		EnemyWeapon->OverheadProfile.SweepRadiusCm = 40.f;
	}
	else if (E.EnemyRole == EAshenEnemyRole::PackSwarmer)
	{
		EnemyWeapon->SlashRightProfile.ReachCm = 155.f;
		EnemyWeapon->SlashLeftProfile.ReachCm = 155.f;
		EnemyWeapon->OverheadProfile.ReachCm = 175.f;
		EnemyWeapon->ThrustProfile.ReachCm = 170.f;
	}

	E.CombatComponent->SetEquippedWeapon(EnemyWeapon);
}

void UAshenEnemyVisualsComponent::LoadEnemy3PMontagesAndAnimBP()
{
	AAshenEnemyCharacter* Owner = GetEnemyOwner();
	if (!Owner)
	{
		return;
	}
	AAshenEnemyCharacter& E = *Owner;

	E.bUseEnemyAnimBP = false;
	if (!E.bIsRivalClimber && E.EquipmentComponent)
	{
		E.EquipmentComponent->TeardownEquipment();
	}

	E.ActiveVisualProfile = nullptr;
	E.GoreComponent->SetGoreProfile(nullptr);
	E.ProfileAttackMontages.Reset();
	E.ProfileAttackMontageVariants.Reset();
	E.MontagePhaseTimingsByAsset.Reset();
	E.AttackMontageTimings.Reset();
	E.CachedFeralRoarSFX = nullptr;

	auto LoadRequiredMontage = [](const TCHAR* AssetPath) -> UAnimMontage*
	{
		UAnimMontage* M = LoadObject<UAnimMontage>(nullptr, AssetPath);
		if (!M)
		{
			UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter: Missing required 3P AnimMontage '%s' (no silent fallback)."), AssetPath);
		}
		return M;
	};

	E.MontageSlashRight  = LoadRequiredMontage(TEXT("/Game/Art/Animations/Enemy3P/Montages/AM_Enemy3P_SlashRight.AM_Enemy3P_SlashRight"));
	E.MontageSlashLeft   = LoadRequiredMontage(TEXT("/Game/Art/Animations/Enemy3P/Montages/AM_Enemy3P_SlashLeft.AM_Enemy3P_SlashLeft"));
	E.MontageOverhead    = LoadRequiredMontage(TEXT("/Game/Art/Animations/Enemy3P/Montages/AM_Enemy3P_Overhead.AM_Enemy3P_Overhead"));
	E.MontageThrust      = LoadRequiredMontage(TEXT("/Game/Art/Animations/Enemy3P/Montages/AM_Enemy3P_Thrust.AM_Enemy3P_Thrust"));
	E.MontageHeavySlash  = LoadRequiredMontage(TEXT("/Game/Art/Animations/Enemy3P/Montages/AM_Enemy3P_HeavySlash.AM_Enemy3P_HeavySlash"));
	E.MontageDashAttack  = LoadRequiredMontage(TEXT("/Game/Art/Animations/Enemy3P/Montages/AM_Enemy3P_DashAttack.AM_Enemy3P_DashAttack"));
	E.MontageHitFront    = LoadRequiredMontage(TEXT("/Game/Art/Animations/Enemy3P/Montages/AM_Enemy3P_Hit_Front.AM_Enemy3P_Hit_Front"));
	E.MontageHitBack     = LoadRequiredMontage(TEXT("/Game/Art/Animations/Enemy3P/Montages/AM_Enemy3P_Hit_Back.AM_Enemy3P_Hit_Back"));
	E.MontageHitLeft     = LoadRequiredMontage(TEXT("/Game/Art/Animations/Enemy3P/Montages/AM_Enemy3P_Hit_Left.AM_Enemy3P_Hit_Left"));
	E.MontageHitRight    = LoadRequiredMontage(TEXT("/Game/Art/Animations/Enemy3P/Montages/AM_Enemy3P_Hit_Right.AM_Enemy3P_Hit_Right"));
	E.MontageParry       = LoadRequiredMontage(TEXT("/Game/Art/Animations/Enemy3P/Montages/AM_Enemy3P_Parry.AM_Enemy3P_Parry"));
	E.MontageGroggyStart = LoadRequiredMontage(TEXT("/Game/Art/Animations/Enemy3P/Montages/AM_Enemy3P_Groggy_Start.AM_Enemy3P_Groggy_Start"));
	E.MontageShout       = LoadRequiredMontage(TEXT("/Game/Art/Animations/Enemy3P/Montages/AM_Enemy3P_Shout.AM_Enemy3P_Shout"));
	E.MontageCastEmber   = LoadRequiredMontage(TEXT("/Game/Art/Animations/Enemy3P/Montages/AM_Enemy3P_Cast_Ember.AM_Enemy3P_Cast_Ember"));

	auto CacheAttackTimings = [&](EAshenAttackVector Vec, UAnimMontage* Montage)
	{
		FAshenMontagePhaseTimings Timings;
		if (UAshenANS_AttackPhaseWindow::ExtractMontagePhaseTimings(Montage, Timings))
		{
			E.AttackMontageTimings.Add(Vec, Timings);
		}
		else
		{
			UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter: Montage '%s' missing valid UAshenANS_AttackPhaseWindow notifies."), *GetNameSafe(Montage));
		}
	};
	// Map SlashLeft -> HeavySlash (0.338s windup -> ~0.73x natural speed; avoids 0.18s combo-hit slow-mo) and Thrust -> AM_Enemy3P_Thrust
	// (horizontal chest-height forward sword thrust with baked 130 cm Windup-only root-motion lunge, warped up to 220 cm via MotionWarping).
	// AM_Enemy3P_SlashLeft (combo follow-up) and AM_Enemy3P_DashAttack (3.2m gap-closer) stay loaded for Branch 2 StateTree variety.
	CacheAttackTimings(EAshenAttackVector::SlashRight, E.MontageSlashRight);
	CacheAttackTimings(EAshenAttackVector::SlashLeft,  E.MontageHeavySlash);
	CacheAttackTimings(EAshenAttackVector::Overhead,   E.MontageOverhead);
	CacheAttackTimings(EAshenAttackVector::Thrust,     E.MontageThrust);
	CacheAttackTimings(EAshenAttackVector::DashAttack, E.MontageDashAttack);

	UClass* EnemyABPClass = LoadClass<UAnimInstance>(nullptr, TEXT("/Game/Art/Animations/Enemy3P/ABP_Ashen_Enemy3P.ABP_Ashen_Enemy3P_C"));
	if (!EnemyABPClass)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter: Missing required AnimBlueprint '/Game/Art/Animations/Enemy3P/ABP_Ashen_Enemy3P.ABP_Ashen_Enemy3P_C' (no silent fallback)."));
		return;
	}

	if (E.GetMesh())
	{
		if (E.GetMesh()->GetAnimClass() != EnemyABPClass)
		{
			E.GetMesh()->SetAnimInstanceClass(EnemyABPClass);
		}
		E.GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		if (UAshenEnemyAnimInstance* EnemyAnim = Cast<UAshenEnemyAnimInstance>(E.GetMesh()->GetAnimInstance()))
		{
			EnemyAnim->SetRootMotionMode(E.IsTrainingDummy() ? ERootMotionMode::IgnoreRootMotion : ERootMotionMode::RootMotionFromMontagesOnly);
		}
		E.bUseEnemyAnimBP = true;
		if (E.CombatComponent)
		{
			E.CombatComponent->SetUseMontageRootMotion(true);
		}
	}
}

void UAshenEnemyVisualsComponent::LoadEnemyAssets()
{
	AAshenEnemyCharacter* Owner = GetEnemyOwner();
	if (!Owner)
	{
		return;
	}
	AAshenEnemyCharacter& E = *Owner;

	// Canonical MetaHuman Base Body + synchronized Head (SK_Ashen_MetaHuman). Fail loudly if missing (AGENTS Rule 6).
	USkeletalMesh* JohnBodySKM = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Body.MHC_JohnAshenSpire_Body"));
	if (!E.GetMesh() || !JohnBodySKM)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::LoadEnemyAssets: Missing required canonical body mesh '/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Body' (no silent fallback)."));
		return;
	}

	E.GetMesh()->SetSkeletalMeshAsset(JohnBodySKM);
	E.GetMesh()->SetRenderInMainPass(true);
	E.GetMesh()->SetCastShadow(true);

	LoadEnemy3PMontagesAndAnimBP();

	// Synchronize MetaHuman Head mesh onto Rival Climbers
	if (E.RivalHeadMeshComp)
	{
		USkeletalMesh* HeadSKM = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Head.MHC_JohnAshenSpire_Head"));
		if (!HeadSKM)
		{
			UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::LoadEnemyAssets: Missing required MetaHuman Head '/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Head'."));
		}
		else
		{
			E.RivalHeadMeshComp->SetSkeletalMeshAsset(HeadSKM);
			E.RivalHeadMeshComp->AttachToComponent(E.GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
			E.RivalHeadMeshComp->SetRelativeLocation(FVector::ZeroVector);
			E.RivalHeadMeshComp->SetRelativeRotation(FRotator::ZeroRotator);
			E.RivalHeadMeshComp->SetLeaderPoseComponent(nullptr);
			E.RivalHeadMeshComp->SetAnimationMode(EAnimationMode::AnimationBlueprint);
			E.RivalHeadMeshComp->SetAnimInstanceClass(UAshenMetaHumanHeadAnimInstance::StaticClass());
			E.RivalHeadMeshComp->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			E.RivalHeadMeshComp->SetVisibility(true);

			// Shared UE 5.9 Mutable + Hip Scabbard starter gear on Rival Climbers (Shared Gear Rule)
			if (E.EquipmentComponent && E.bIsRivalClimber)
			{
				FAshenEquipmentLoadout RivalLoadout;
				RivalLoadout.Chest = EAshenChestGear::MeshyGambeson;
				RivalLoadout.bPants = true;
				RivalLoadout.bBoots = true;
				RivalLoadout.bGloves = true;
				RivalLoadout.bBelt = true;
				RivalLoadout.bShoulders = false;
				RivalLoadout.bCloak = false;
				RivalLoadout.bHipScabbard = true;
				E.EquipmentComponent->InitializeForBodyMesh(E.GetMesh(), RivalLoadout);
			}
		}
	}

	if (E.CombatComponent)
	{
		// Impact surface is archetype data (bMetalBodyArmor / bMetalHelm), never the helm visual flag: the rival wears the gambeson above.
		const bool bWorn = !E.IsTrainingDummy() && E.ActiveArchetype;
		E.CombatComponent->bHasMetalHelm = bWorn && E.ActiveArchetype->bMetalHelm;
		E.CombatComponent->bHasMetalArmor = bWorn && E.ActiveArchetype->bMetalBodyArmor;
	}

	if (E.WeaponMeshComp)
	{
		UStaticMesh* SwordMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Art/Meshes/Weapons/SM_Weapon_KnightLongsword_01.SM_Weapon_KnightLongsword_01"));
		if (!SwordMesh)
		{
			UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::LoadEnemyAssets: Missing required weapon mesh '/Game/Art/Meshes/Weapons/SM_Weapon_KnightLongsword_01'."));
			E.WeaponMeshComp->SetStaticMesh(nullptr);
			E.WeaponMeshComp->SetVisibility(false);
		}
		else if (!E.GetMesh()->DoesSocketExist(TEXT("weapon_r_socket")))
		{
			UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::LoadEnemyAssets: Missing required socket 'weapon_r_socket' on %s."), *GetNameSafe(E.GetMesh()->GetSkeletalMeshAsset()));
			E.WeaponMeshComp->SetStaticMesh(nullptr);
			E.WeaponMeshComp->SetVisibility(false);
		}
		else
		{
			E.WeaponMeshComp->SetStaticMesh(SwordMesh);
			E.WeaponMeshComp->AttachToComponent(E.GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("weapon_r_socket"));
			E.WeaponMeshComp->SetRelativeLocation(FVector::ZeroVector);
			E.WeaponMeshComp->SetRelativeRotation(FRotator::ZeroRotator);
			E.WeaponMeshComp->SetRelativeScale3D(FVector(1.0f));
			E.WeaponMeshComp->SetVisibility(true);
		}
	}
}

void UAshenEnemyVisualsComponent::ApplyVisualProfileWeaponMesh()
{
	AAshenEnemyCharacter* Owner = GetEnemyOwner();
	if (!Owner)
	{
		return;
	}
	AAshenEnemyCharacter& E = *Owner;
	UAshenEnemyVisualProfile* ActiveVisualProfile = E.ActiveVisualProfile;
	if (!E.WeaponMeshComp || !ActiveVisualProfile || !E.GetMesh())
	{
		return;
	}
	TSoftObjectPtr<UStaticMesh> ChosenWeaponPtr = ActiveVisualProfile->PrimaryWeaponMesh;
	if (E.WeaponVariantIndex > 0 && ActiveVisualProfile->AlternateWeaponMeshes.Num() > 0)
	{
		const int32 TotalSlots = 1 + ActiveVisualProfile->AlternateWeaponMeshes.Num();
		const int32 ModIdx = E.WeaponVariantIndex % TotalSlots;
		if (ModIdx > 0 && !ActiveVisualProfile->AlternateWeaponMeshes[ModIdx - 1].IsNull())
		{
			ChosenWeaponPtr = ActiveVisualProfile->AlternateWeaponMeshes[ModIdx - 1];
		}
	}
	if (!ChosenWeaponPtr.IsNull())
	{
		UStaticMesh* WMesh = ChosenWeaponPtr.LoadSynchronous();
		if (!WMesh)
		{
			UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::ApplyVisualProfileWeaponMesh: missing weapon mesh '%s' on '%s'."),
				*ChosenWeaponPtr.ToString(), *GetNameSafe(ActiveVisualProfile));
			E.WeaponMeshComp->SetStaticMesh(nullptr);
			E.WeaponMeshComp->SetVisibility(false);
		}
		else if (!E.GetMesh()->DoesSocketExist(ActiveVisualProfile->WeaponSocketName))
		{
			UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::ApplyVisualProfileWeaponMesh: missing required socket '%s' on '%s'."),
				*ActiveVisualProfile->WeaponSocketName.ToString(), *GetNameSafe(E.GetMesh()->GetSkeletalMeshAsset()));
			E.WeaponMeshComp->SetStaticMesh(nullptr);
			E.WeaponMeshComp->SetVisibility(false);
		}
		else
		{
			E.WeaponMeshComp->SetStaticMesh(WMesh);
			E.WeaponMeshComp->AttachToComponent(E.GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, ActiveVisualProfile->WeaponSocketName);
			E.WeaponMeshComp->SetRelativeLocation(FVector::ZeroVector);
			E.WeaponMeshComp->SetRelativeRotation(FRotator::ZeroRotator);
			E.WeaponMeshComp->SetRelativeScale3D(FVector(1.0f));
			E.WeaponMeshComp->SetVisibility(!E.bWeaponDropped);
		}
	}
	else
	{
		E.WeaponMeshComp->SetStaticMesh(nullptr);
		E.WeaponMeshComp->SetVisibility(false);
	}
}

void UAshenEnemyVisualsComponent::ApplyVisualProfileHeadAccessoryMesh()
{
	AAshenEnemyCharacter* Owner = GetEnemyOwner();
	if (!Owner)
	{
		return;
	}
	AAshenEnemyCharacter& E = *Owner;
	UAshenEnemyVisualProfile* ActiveVisualProfile = E.ActiveVisualProfile;
	if (!E.HeadAccessoryMeshComp || !E.GetMesh())
	{
		return;
	}
	if (!ActiveVisualProfile || ActiveVisualProfile->HeadAccessoryMesh.IsNull())
	{
		E.HeadAccessoryMeshComp->SetStaticMesh(nullptr);
		E.HeadAccessoryMeshComp->SetVisibility(false);
		return;
	}

	UStaticMesh* HeadMesh = ActiveVisualProfile->HeadAccessoryMesh.LoadSynchronous();
	if (!HeadMesh)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::ApplyVisualProfileHeadAccessoryMesh: missing head accessory mesh '%s' on '%s' (no silent fallback)."),
			*ActiveVisualProfile->HeadAccessoryMesh.ToString(), *GetNameSafe(ActiveVisualProfile));
		E.HeadAccessoryMeshComp->SetStaticMesh(nullptr);
		E.HeadAccessoryMeshComp->SetVisibility(false);
		return;
	}
	const FName SocketName = ActiveVisualProfile->HeadAccessorySocketName;
	if (SocketName.IsNone() || !E.GetMesh()->DoesSocketExist(SocketName))
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::ApplyVisualProfileHeadAccessoryMesh: missing required socket '%s' on '%s' (no silent fallback)."),
			*SocketName.ToString(), *GetNameSafe(E.GetMesh()->GetSkeletalMeshAsset()));
		E.HeadAccessoryMeshComp->SetStaticMesh(nullptr);
		E.HeadAccessoryMeshComp->SetVisibility(false);
		return;
	}

	E.HeadAccessoryMeshComp->SetStaticMesh(HeadMesh);
	E.HeadAccessoryMeshComp->AttachToComponent(E.GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, SocketName);
	E.HeadAccessoryMeshComp->SetRelativeTransform(FTransform::Identity);
	const FName AttachedBone = E.GetMesh()->GetSocketBoneName(SocketName);
	const bool bAttachedBoneSevered = E.GoreComponent && !AttachedBone.IsNone() && E.GoreComponent->IsBoneOrAncestorSevered(AttachedBone);
	E.HeadAccessoryMeshComp->SetVisibility(!bAttachedBoneSevered && !E.bAshDissolveStarted);
}

bool UAshenEnemyVisualsComponent::LoadVisualProfileAssets(const UAshenEnemyVisualProfile* Profile)
{
	AAshenEnemyCharacter* Owner = GetEnemyOwner();
	if (!Owner)
	{
		return false;
	}
	AAshenEnemyCharacter& E = *Owner;

	E.bUseEnemyAnimBP = false;
	if (!E.bIsRivalClimber && E.EquipmentComponent)
	{
		E.EquipmentComponent->TeardownEquipment();
	}

	E.ActiveVisualProfile = nullptr;
	E.GoreComponent->SetGoreProfile(nullptr);
	E.ProfileAttackMontages.Reset();
	E.LoadedVisualProfileMontages.Reset();
	E.ProfileAttackMontageVariants.Reset();
	E.MontagePhaseTimingsByAsset.Reset();
	E.AttackMontageTimings.Reset();
	E.CachedFeralRoarSFX = nullptr;

	if (!Profile || !E.GetMesh())
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::LoadVisualProfileAssets: null Profile or Mesh on '%s'."), *E.GetName());
		return false;
	}
	FString Err;
	if (!Profile->Validate(Err))
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::LoadVisualProfileAssets: profile '%s' failed Validate(): %s"),
			*GetNameSafe(Profile), *Err);
		return false;
	}

	USkeletalMesh* SkelMesh = Profile->SkeletalMesh.LoadSynchronous();
	UClass* AnimClass = Profile->AnimBlueprintClass.LoadSynchronous();
	if (!SkelMesh || !AnimClass)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::LoadVisualProfileAssets: missing SkeletalMesh ('%s') or AnimClass ('%s') on '%s' (no silent fallback)."),
			*Profile->SkeletalMesh.ToString(), *Profile->AnimBlueprintClass.ToString(), *GetNameSafe(Profile));
		return false;
	}

	// Tear down any Rival Climber Mutable / modular armor / hip scabbard bindings so Mutable async updates
	// can NEVER overwrite this creature's SkeletalMeshAsset with headless MHC_JohnAshenSpire_Body!
	if (E.EquipmentComponent)
	{
		E.EquipmentComponent->TeardownEquipment();
	}

	// Hide MetaHuman-specific child visuals (non-MetaHuman single-mesh creatures)
	if (E.RivalHeadMeshComp)
	{
		E.RivalHeadMeshComp->SetLeaderPoseComponent(nullptr);
		E.RivalHeadMeshComp->SetSkeletalMeshAsset(nullptr);
		E.RivalHeadMeshComp->SetVisibility(false);
	}
	if (E.HeadAccessoryMeshComp)
	{
		E.HeadAccessoryMeshComp->SetVisibility(false);
	}

	if (E.GetCapsuleComponent())
	{
		E.GetCapsuleComponent()->SetCapsuleSize(Profile->CapsuleRadiusCm, Profile->CapsuleHalfHeightCm);
	}
	E.RoleMeshBaseZ = Profile->MeshZOffsetCm;
	E.RoleMeshBaseYaw = Profile->MeshYawDeg;
	E.GetMesh()->SetSkeletalMeshAsset(SkelMesh);
	E.GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, E.RoleMeshBaseZ));
	E.GetMesh()->SetRelativeRotation(FRotator(0.f, E.RoleMeshBaseYaw, 0.f));
	E.GetMesh()->SetRenderInMainPass(true);
	E.GetMesh()->SetCastShadow(true);

	// Optional VisualProfile material override (e.g. MI_Ashen_Goblin_Shaman war-paint variant — fail-closed Rule 6)
	if (!Profile->MaterialOverride.IsNull())
	{
		UMaterialInterface* OverrideMat = Profile->MaterialOverride.LoadSynchronous();
		if (!OverrideMat)
		{
			UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::LoadVisualProfileAssets: missing MaterialOverride '%s' on '%s'."),
				*Profile->MaterialOverride.ToString(), *GetNameSafe(Profile));
			return false;
		}
		const int32 NumMats = FMath::Max(1, E.GetMesh()->GetNumMaterials());
		for (int32 MatIdx = 0; MatIdx < NumMats; ++MatIdx)
		{
			E.GetMesh()->SetMaterial(MatIdx, OverrideMat);
		}
	}
	else
	{
		E.GetMesh()->EmptyOverrideMaterials();
	}

	if (E.GetMesh()->GetAnimClass() != AnimClass)
	{
		E.GetMesh()->SetAnimInstanceClass(AnimClass);
	}
	E.GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	if (UAshenEnemyAnimInstance* EnemyAnim = Cast<UAshenEnemyAnimInstance>(E.GetMesh()->GetAnimInstance()))
	{
		EnemyAnim->SetRootMotionMode((E.IsTrainingDummy() || !Profile->bUsesRootMotionMontages)
			? ERootMotionMode::IgnoreRootMotion
			: ERootMotionMode::RootMotionFromMontagesOnly);
	}

	// Clear legacy MetaHuman attack montages so a missing Goblin/creature montage can never fall back to a wrong skeleton (Rule 6)
	E.MontageSlashRight = nullptr;
	E.MontageHeavySlash = nullptr;
	E.MontageOverhead = nullptr;
	E.MontageThrust = nullptr;
	E.MontageDashAttack = nullptr;
	E.ProfileAttackMontages.Reset();
	E.LoadedVisualProfileMontages.Reset();
	E.ProfileAttackMontageVariants.Reset();
	E.MontagePhaseTimingsByAsset.Reset();
	E.AttackMontageTimings.Reset();

	// Load attack montages & cache single-source phase timings from UAshenANS_AttackPhaseWindow notifies (fail-closed)
	bool bAllMontagesLoaded = true;
	for (const TPair<EAshenAttackVector, TSoftObjectPtr<UAnimMontage>>& Pair : Profile->AttackMontages)
	{
		UAnimMontage* M = Pair.Value.LoadSynchronous();
		if (!M)
		{
			UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::LoadVisualProfileAssets: missing attack montage '%s' for vector %d on '%s'."),
				*Pair.Value.ToString(), static_cast<int32>(Pair.Key), *GetNameSafe(Profile));
			bAllMontagesLoaded = false;
			continue;
		}
		if (M->GetSkeleton() != SkelMesh->GetSkeleton())
		{
			UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::LoadVisualProfileAssets: montage '%s' skeleton '%s' does not match '%s'."),
				*GetNameSafe(M), *GetNameSafe(M->GetSkeleton()), *GetNameSafe(SkelMesh->GetSkeleton()));
			bAllMontagesLoaded = false;
			continue;
		}
		E.ProfileAttackMontages.Add(Pair.Key, M);
		E.LoadedVisualProfileMontages.AddUnique(M);
		E.ProfileAttackMontageVariants.FindOrAdd(Pair.Key).Add(M);
		FAshenMontagePhaseTimings Timings;
		if (UAshenANS_AttackPhaseWindow::ExtractMontagePhaseTimings(M, Timings))
		{
			E.AttackMontageTimings.Add(Pair.Key, Timings);
			E.MontagePhaseTimingsByAsset.Add(M, Timings);
		}
		else
		{
			UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::LoadVisualProfileAssets: montage '%s' missing valid UAshenANS_AttackPhaseWindow notifies."), *GetNameSafe(M));
			bAllMontagesLoaded = false;
		}
	}

	// Load optional variant attack montages (extra 1H slash / leap variety across a goblin pack)
	for (const TPair<EAshenAttackVector, FAshenAttackMontageVariantList>& Pair : Profile->AdditionalAttackMontages)
	{
		for (const TSoftObjectPtr<UAnimMontage>& VarPtr : Pair.Value.Variants)
		{
			if (VarPtr.IsNull())
			{
				continue;
			}
			UAnimMontage* VM = VarPtr.LoadSynchronous();
			if (!VM || VM->GetSkeleton() != SkelMesh->GetSkeleton())
			{
				UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::LoadVisualProfileAssets: variant montage '%s' missing or wrong skeleton on '%s'."),
					*VarPtr.ToString(), *GetNameSafe(Profile));
				continue;
			}
			FAshenMontagePhaseTimings VarTimings;
			if (!UAshenANS_AttackPhaseWindow::ExtractMontagePhaseTimings(VM, VarTimings))
			{
				UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::LoadVisualProfileAssets: variant montage '%s' missing valid attack phase notifies."), *GetNameSafe(VM));
				continue;
			}
			E.LoadedVisualProfileMontages.AddUnique(VM);
			E.ProfileAttackMontageVariants.FindOrAdd(Pair.Key).AddUnique(VM);
			E.MontagePhaseTimingsByAsset.Add(VM, VarTimings);
		}
	}
	if (!bAllMontagesLoaded || E.ProfileAttackMontages.Num() == 0)
	{
		if (!E.bIsRivalClimber && E.EquipmentComponent)
		{
			E.EquipmentComponent->TeardownEquipment();
		}

		E.ActiveVisualProfile = nullptr;
		E.bUseEnemyAnimBP = false;
		return false;
	}

	auto LoadOptionalReact = [&](const TSoftObjectPtr<UAnimMontage>& Ptr, const TCHAR* Label) -> UAnimMontage*
	{
		if (Ptr.IsNull()) { return nullptr; }
		UAnimMontage* M = Ptr.LoadSynchronous();
		if (!M)
		{
			UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::LoadVisualProfileAssets: missing reaction montage %s ('%s') on '%s'."),
				Label, *Ptr.ToString(), *GetNameSafe(Profile));
		}
		return M;
	};
	E.MontageHitFront    = LoadOptionalReact(Profile->MontageHitFront,    TEXT("HitFront"));
	E.MontageHitBack     = LoadOptionalReact(Profile->MontageHitBack,     TEXT("HitBack"));
	E.MontageHitLeft     = LoadOptionalReact(Profile->MontageHitLeft,     TEXT("HitLeft"));
	E.MontageHitRight    = LoadOptionalReact(Profile->MontageHitRight,    TEXT("HitRight"));
	E.MontageParry       = LoadOptionalReact(Profile->MontageParry,       TEXT("Parry"));
	E.MontageGroggyStart = LoadOptionalReact(Profile->MontageGroggyStart, TEXT("GroggyStart"));
	E.MontageShout       = LoadOptionalReact(Profile->MontageShout,       TEXT("Shout"));
	E.MontageCastEmber   = LoadOptionalReact(Profile->MontageCastSpell,   TEXT("CastSpell"));
	E.MontageRally       = LoadOptionalReact(Profile->MontageRally,       TEXT("Rally"));
	E.CachedFeralRoarSFX = !Profile->FeralRoarSFX.IsNull() ? Profile->FeralRoarSFX.LoadSynchronous() : nullptr;
	if (E.EnemyAudioComponent) { E.EnemyAudioComponent->Configure(&Profile->CreatureSounds); }

	if (E.CombatComponent)
	{
		E.CombatComponent->bHasMetalArmor = Profile->bHasMetalArmor;
		E.CombatComponent->bHasMetalHelm = Profile->bHasMetalHelm;
		E.CombatComponent->SetUseMontageRootMotion(Profile->bUsesRootMotionMontages);
	}

	E.ActiveVisualProfile = const_cast<UAshenEnemyVisualProfile*>(Profile);
	ApplyVisualProfileWeaponMesh();
	ApplyVisualProfileHeadAccessoryMesh();
	RefreshStaffEmberLight();
	if (!Profile->GoreProfile.IsNull())
	{
		UAshenGoreProfile* Gore = Profile->GoreProfile.LoadSynchronous();
		FString GoreErr;
		if (!Gore || !Gore->Validate(GoreErr))
		{
			UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::LoadVisualProfileAssets: GoreProfile '%s' failed to load/validate on '%s': %s"),
				*Profile->GoreProfile.ToString(), *GetNameSafe(Profile), *GoreErr);
			E.GoreComponent->SetGoreProfile(nullptr);
		}
		else
		{
			E.GoreComponent->SetGoreProfile(Gore);
			Gore->PreloadGoreAssets();
		}
	}
	else
	{
		E.GoreComponent->SetGoreProfile(nullptr);
	}
	E.bUseEnemyAnimBP = true;
	return true;
}

void UAshenEnemyVisualsComponent::LoadRoleVisualAssets()
{
	AAshenEnemyCharacter* Owner = GetEnemyOwner();
	if (!Owner)
	{
		return;
	}
	AAshenEnemyCharacter& E = *Owner;

	E.RoleWindupSFX = nullptr;
	E.RoleImpactSFX = nullptr;
	if (E.EnemyAudioComponent) { E.EnemyAudioComponent->Configure(nullptr); }
	if (E.PyroCastLight) { E.PyroCastLight->SetVisibility(false); E.PyroCastLight->SetIntensity(0.f); }

	// Data-driven VisualProfile path (Goblin and future A4 creatures — Rule 6: fail loud & never fall back to MetaHuman/John)
	auto HandleProfileLoadFailure = [&](const TCHAR* Reason)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::LoadRoleVisualAssets: %s — clearing mesh/anim instead of falling back to MetaHuman."), Reason);
		if (!E.bIsRivalClimber && E.EquipmentComponent)
		{
			E.EquipmentComponent->TeardownEquipment();
		}

		E.ActiveVisualProfile = nullptr;
		E.ProfileAttackMontages.Reset();
		E.AttackMontageTimings.Reset();
		E.bUseEnemyAnimBP = false;
		if (E.GetMesh())
		{
			E.GetMesh()->SetSkeletalMeshAsset(nullptr);
			E.GetMesh()->SetAnimInstanceClass(nullptr);
		}
		if (E.RivalHeadMeshComp)
		{
			E.RivalHeadMeshComp->SetVisibility(false);
		}
		if (E.WeaponMeshComp)
		{
			E.WeaponMeshComp->SetStaticMesh(nullptr);
			E.WeaponMeshComp->SetVisibility(false);
		}
		if (E.HeadAccessoryMeshComp)
		{
			E.HeadAccessoryMeshComp->SetStaticMesh(nullptr);
			E.HeadAccessoryMeshComp->SetVisibility(false);
		}
	};
	if (E.ActiveArchetype && !E.ActiveArchetype->VisualProfile.IsNull())
	{
		UAshenEnemyVisualProfile* Profile = E.ActiveArchetype->VisualProfile.LoadSynchronous();
		if (!LoadVisualProfileAssets(Profile))
		{
			HandleProfileLoadFailure(TEXT("archetype VisualProfile failed to load"));
		}
		return;
	}
	if (E.EnemyRole == EAshenEnemyRole::Goblin)
	{
		UAshenEnemyVisualProfile* DefaultGoblinProfile = LoadObject<UAshenEnemyVisualProfile>(nullptr, UAshenEnemyVisualProfile::GoblinFloor1Path);
		if (!LoadVisualProfileAssets(DefaultGoblinProfile))
		{
			HandleProfileLoadFailure(TEXT("default Goblin VisualProfile failed to load"));
		}
		return;
	}

	if (!E.bIsRivalClimber && E.EquipmentComponent)
	{
		E.EquipmentComponent->TeardownEquipment();
	}

	E.ActiveVisualProfile = nullptr;
	E.ProfileAttackMontages.Reset();
	auto SafeLoadAnim = [](const TCHAR* PkgPath, const TCHAR* ObjPath) -> UAnimSequence*
	{
		return FPackageName::DoesPackageExist(PkgPath) ? LoadObject<UAnimSequence>(nullptr, ObjPath) : nullptr;
	};
	auto SafeLoadSound = [](const TCHAR* MsPkg, const TCHAR* MsObj, const TCHAR* WavPkg, const TCHAR* WavObj) -> USoundBase*
	{
		if (FPackageName::DoesPackageExist(MsPkg)) { return LoadObject<USoundBase>(nullptr, MsObj); }
		if (FPackageName::DoesPackageExist(WavPkg)) { return LoadObject<USoundBase>(nullptr, WavObj); }
		return nullptr;
	};

	auto ConfigureNativeMonster = [&](
		const TCHAR* SkmPkg, const TCHAR* SkmObj,
		const TCHAR* AnimDir, const TCHAR* AnimPrefix,
		float CapsuleRadius, float CapsuleHalfH,
		const TCHAR* WeaponPkg, const TCHAR* WeaponObj,
		const FRotator& WeaponRelRot,
		const FVector& WeaponRelLoc = FVector::ZeroVector,
		float MeshYawDeg = 90.f) -> bool
	{
		if (!E.GetMesh() || !FPackageName::DoesPackageExist(SkmPkg))
		{
			return false;
		}
		USkeletalMesh* MonsterSKM = LoadObject<USkeletalMesh>(nullptr, SkmObj);
		if (!MonsterSKM)
		{
			return false;
		}

		// Hide MetaHuman Head — native Floor 1 monsters are cohesive single meshes (stay on legacy UAshenAnimInstance until A3/A4)
		E.bUseEnemyAnimBP = false;
		if (E.CombatComponent)
		{
			E.CombatComponent->SetUseMontageRootMotion(false);
		}
		if (E.RivalHeadMeshComp)
		{
			E.RivalHeadMeshComp->SetLeaderPoseComponent(nullptr);
			E.RivalHeadMeshComp->SetSkeletalMeshAsset(nullptr);
			E.RivalHeadMeshComp->SetVisibility(false);
		}
		if (E.HeadAccessoryMeshComp) { E.HeadAccessoryMeshComp->SetVisibility(false); }

		if (E.GetCapsuleComponent())
		{
			E.GetCapsuleComponent()->SetCapsuleSize(CapsuleRadius, CapsuleHalfH);
		}
		E.RoleMeshBaseZ = -CapsuleHalfH;
		E.RoleMeshBaseYaw = MeshYawDeg;
		E.GetMesh()->SetSkeletalMeshAsset(MonsterSKM);
		E.GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, E.RoleMeshBaseZ));
		E.GetMesh()->SetRelativeRotation(FRotator(0.f, E.RoleMeshBaseYaw, 0.f));
		E.GetMesh()->SetRenderInMainPass(true);
		E.GetMesh()->SetCastShadow(true);
		E.GetMesh()->SetAnimInstanceClass(UAshenAnimInstance::StaticClass());

		auto LoadMAnim = [&](const TCHAR* Suffix) -> UAnimSequence*
		{
			const FString Pkg = FString::Printf(TEXT("%s/%s_%s"), AnimDir, AnimPrefix, Suffix);
			const FString Obj = FString::Printf(TEXT("%s.%s_%s"), *Pkg, AnimPrefix, Suffix);
			return SafeLoadAnim(*Pkg, *Obj);
		};
		E.AnimIdleGuard      = LoadMAnim(TEXT("Idle"));
		E.AnimWalkCombat     = LoadMAnim(TEXT("Walk"));
		E.AnimSlashRight     = LoadMAnim(TEXT("SlashRight"));
		E.AnimSlashLeft      = LoadMAnim(TEXT("SlashLeft"));
		E.AnimOverhead       = LoadMAnim(TEXT("Overhead"));
		E.AnimThrust         = LoadMAnim(TEXT("Thrust"));
		E.AnimBlock          = E.AnimIdleGuard;
		E.AnimHitFlinchLeft  = LoadMAnim(TEXT("HitFlinch"));
		E.AnimHitFlinchRight = E.AnimHitFlinchLeft;
		E.AnimPostureBreak   = LoadMAnim(TEXT("PostureBreak"));

		if (E.WeaponMeshComp)
		{
			if (WeaponPkg && FPackageName::DoesPackageExist(WeaponPkg))
			{
				if (UStaticMesh* WMesh = LoadObject<UStaticMesh>(nullptr, WeaponObj))
				{
					const FName Sock = E.GetMesh()->DoesSocketExist(TEXT("weapon_r_socket"))
						? FName(TEXT("weapon_r_socket"))
						: (E.GetMesh()->DoesSocketExist(TEXT("hand_r")) ? FName(TEXT("hand_r")) : FName(NAME_None));
					if (Sock.IsNone())
					{
						UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::ConfigureNativeMonster: Neither 'weapon_r_socket' nor 'hand_r' exists on %s."), *GetNameSafe(E.GetMesh()->GetSkeletalMeshAsset()));
						E.WeaponMeshComp->SetStaticMesh(nullptr);
						E.WeaponMeshComp->SetVisibility(false);
					}
					else
					{
						E.WeaponMeshComp->SetStaticMesh(WMesh);
						E.WeaponMeshComp->AttachToComponent(E.GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, Sock);
						E.WeaponMeshComp->SetRelativeLocation(WeaponRelLoc);
						E.WeaponMeshComp->SetRelativeRotation(WeaponRelRot);
						E.WeaponMeshComp->SetRelativeScale3D(FVector(1.0f));
						E.WeaponMeshComp->SetVisibility(true);
					}
				}
			}
			else
			{
				E.WeaponMeshComp->SetStaticMesh(nullptr);
				E.WeaponMeshComp->SetVisibility(false);
			}
		}

		if (UAshenAnimInstance* AnimInst = E.EnsureLegacyMonsterAnimInstance())
		{
			AnimInst->ResetAnimState();
			AnimInst->SetLocomotionState(E.AnimIdleGuard, E.AnimWalkCombat, 0.f);
		}
		return true;
	};

	if (E.EnemyRole == EAshenEnemyRole::PackSwarmer)
	{
		E.RoleWindupSFX = SafeLoadSound(TEXT("/Game/Audio/MetaSounds/MS_Ashen_HoundSnarl"), TEXT("/Game/Audio/MetaSounds/MS_Ashen_HoundSnarl.MS_Ashen_HoundSnarl"),
			TEXT("/Game/Audio/Combat/SFX_Monster_Hound_Snarl"), TEXT("/Game/Audio/Combat/SFX_Monster_Hound_Snarl.SFX_Monster_Hound_Snarl"));
		E.RoleImpactSFX = SafeLoadSound(TEXT("/Game/Audio/MetaSounds/MS_Ashen_HoundBite"), TEXT("/Game/Audio/MetaSounds/MS_Ashen_HoundBite.MS_Ashen_HoundBite"),
			TEXT("/Game/Audio/Combat/SFX_Monster_Hound_Bite"), TEXT("/Game/Audio/Combat/SFX_Monster_Hound_Bite.SFX_Monster_Hound_Bite"));
		ConfigureNativeMonster(
			TEXT("/Game/Art/Characters/Monsters/SKM_Monster_AshHound/SKM_Monster_AshHound"),
			TEXT("/Game/Art/Characters/Monsters/SKM_Monster_AshHound/SKM_Monster_AshHound.SKM_Monster_AshHound"),
			TEXT("/Game/Art/Animations/Monsters/SKM_Monster_AshHound"), TEXT("A_AshHound"),
			46.f, 52.f, nullptr, nullptr, FRotator::ZeroRotator, FVector::ZeroVector, -90.f);
		return;
	}

	if (E.EnemyRole == EAshenEnemyRole::HeavyBrute)
	{
		E.RoleWindupSFX = SafeLoadSound(TEXT("/Game/Audio/Combat/Fab/SC_Ashen_Fab_TrollRoar"), TEXT("/Game/Audio/Combat/Fab/SC_Ashen_Fab_TrollRoar.SC_Ashen_Fab_TrollRoar"),
			TEXT("/Game/Audio/Combat/SFX_Monster_Troll_Roar"), TEXT("/Game/Audio/Combat/SFX_Monster_Troll_Roar.SFX_Monster_Troll_Roar"));
		E.RoleSwingSFX = LoadObject<USoundBase>(nullptr, TEXT("/Game/Audio/Combat/SFX_Monster_Troll_MaulWhoosh.SFX_Monster_Troll_MaulWhoosh"));
		if (!E.RoleSwingSFX) { UE_LOG(LogAshenCombat, Error, TEXT("HeavyBrute '%s': /Game/Audio/Combat/SFX_Monster_Troll_MaulWhoosh missing (Rule 6)."), *E.GetName()); }
		E.RoleImpactSFX = SafeLoadSound(TEXT("/Game/Audio/MetaSounds/MS_Ashen_TrollSlam"), TEXT("/Game/Audio/MetaSounds/MS_Ashen_TrollSlam.MS_Ashen_TrollSlam"),
			TEXT("/Game/Audio/Combat/SFX_Monster_Troll_Slam"), TEXT("/Game/Audio/Combat/SFX_Monster_Troll_Slam.SFX_Monster_Troll_Slam"));
		ConfigureNativeMonster(
			TEXT("/Game/Art/Characters/Monsters/SKM_Monster_HighlandTroll/SKM_Monster_HighlandTroll"),
			TEXT("/Game/Art/Characters/Monsters/SKM_Monster_HighlandTroll/SKM_Monster_HighlandTroll.SKM_Monster_HighlandTroll"),
			TEXT("/Game/Art/Animations/Monsters/SKM_Monster_HighlandTroll"), TEXT("A_HighlandTroll"),
			54.f, 114.f,
			TEXT("/Game/Art/Meshes/Weapons/SM_Weapon_TrollMaul_01"),
			TEXT("/Game/Art/Meshes/Weapons/SM_Weapon_TrollMaul_01.SM_Weapon_TrollMaul_01"),
			FRotator(32.f, 0.f, -90.f),
			FVector::ZeroVector,
			-90.f);
		return;
	}

	if (E.EnemyRole == EAshenEnemyRole::DungeonMiniBoss)
	{
		E.RoleWindupSFX = SafeLoadSound(TEXT("/Game/Audio/MetaSounds/MS_Ashen_GuardianToll"), TEXT("/Game/Audio/MetaSounds/MS_Ashen_GuardianToll.MS_Ashen_GuardianToll"),
			TEXT("/Game/Audio/Combat/SFX_Monster_Guardian_Toll"), TEXT("/Game/Audio/Combat/SFX_Monster_Guardian_Toll.SFX_Monster_Guardian_Toll"));
		E.RoleImpactSFX = SafeLoadSound(TEXT("/Game/Audio/MetaSounds/MS_Ashen_TrollSlam"), TEXT("/Game/Audio/MetaSounds/MS_Ashen_TrollSlam.MS_Ashen_TrollSlam"),
			TEXT("/Game/Audio/Combat/SFX_Monster_Troll_Slam"), TEXT("/Game/Audio/Combat/SFX_Monster_Troll_Slam.SFX_Monster_Troll_Slam"));
		ConfigureNativeMonster(
			TEXT("/Game/Art/Characters/Monsters/SKM_Monster_VaultGuardian/SKM_Monster_VaultGuardian"),
			TEXT("/Game/Art/Characters/Monsters/SKM_Monster_VaultGuardian/SKM_Monster_VaultGuardian.SKM_Monster_VaultGuardian"),
			TEXT("/Game/Art/Animations/Monsters/SKM_Monster_VaultGuardian"), TEXT("A_VaultGuardian"),
			58.f, 126.f,
			TEXT("/Game/Art/Meshes/Weapons/SM_Weapon_VaultHalberd_01"),
			TEXT("/Game/Art/Meshes/Weapons/SM_Weapon_VaultHalberd_01.SM_Weapon_VaultHalberd_01"),
			FRotator(-60.f, -90.f, 45.f));
		return;
	}

	// Rival Climbers (RivalSwordsman / RivalPyromancer) share canonical John AshenSpire (6'4" / 193 cm -> half-height 96 cm)
	E.RoleMeshBaseZ = -96.f;
	E.RoleMeshBaseYaw = -90.f;
	if (E.GetCapsuleComponent()) { E.GetCapsuleComponent()->SetCapsuleSize(40.f, 96.f); }
	if (E.GetMesh())
	{
		E.GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, E.RoleMeshBaseZ));
		E.GetMesh()->SetRelativeRotation(FRotator(0.f, E.RoleMeshBaseYaw, 0.f));
	}
	LoadEnemyAssets();

	if (E.HeadAccessoryMeshComp && E.GetMesh())
	{
		if (E.EnemyRole == EAshenEnemyRole::RivalPyromancer)
		{
			// Rival Pyromancer shares canonical Knight armor/helm (no unapproved enemy-only conehead buckets!)
			// differentiated via charred-iron crimson finish, PyroFocusBlade, and left-hand ember cast glow.
			E.HeadAccessoryMeshComp->SetVisibility(false);

			if (FPackageName::DoesPackageExist(TEXT("/Game/Art/Materials/MI_Ashen_RivalPyroArmor")))
			{
				if (UMaterialInterface* PyroArmorMI = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Art/Materials/MI_Ashen_RivalPyroArmor.MI_Ashen_RivalPyroArmor")))
				{
					if (E.GetMesh())
					{
						for (int32 MatIdx = 0; MatIdx < E.GetMesh()->GetNumMaterials(); ++MatIdx)
						{
							E.GetMesh()->SetMaterial(MatIdx, PyroArmorMI);
						}
					}
				}
			}

			if (E.WeaponMeshComp && FPackageName::DoesPackageExist(TEXT("/Game/Art/Meshes/Weapons/SM_Weapon_PyroFocusBlade_01")))
			{
				if (UStaticMesh* PyroBlade = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Art/Meshes/Weapons/SM_Weapon_PyroFocusBlade_01.SM_Weapon_PyroFocusBlade_01")))
				{
					if (!E.GetMesh()->DoesSocketExist(TEXT("weapon_r_socket")))
					{
						UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter (RivalPyromancer): Missing required socket 'weapon_r_socket' on %s."), *GetNameSafe(E.GetMesh()->GetSkeletalMeshAsset()));
						E.WeaponMeshComp->SetStaticMesh(nullptr);
						E.WeaponMeshComp->SetVisibility(false);
					}
					else
					{
						E.WeaponMeshComp->SetStaticMesh(PyroBlade);
						E.WeaponMeshComp->AttachToComponent(E.GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("weapon_r_socket"));
						E.WeaponMeshComp->SetRelativeLocation(FVector::ZeroVector);
						E.WeaponMeshComp->SetRelativeRotation(FRotator::ZeroRotator);
						E.WeaponMeshComp->SetRelativeScale3D(FVector(1.15f));
						E.WeaponMeshComp->SetVisibility(true);
					}
				}
			}
			if (E.PyroCastLight)
			{
				E.PyroCastLight->AttachToComponent(E.GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("hand_l"));
				E.PyroCastLight->SetRelativeLocation(FVector(0.f, 12.f, 4.f));
			}
		}
		else if (E.EnemyRole == EAshenEnemyRole::RivalSwordsman)
		{
			if (E.WeaponMeshComp) { E.WeaponMeshComp->SetVisibility(E.WeaponMeshComp->GetStaticMesh() != nullptr); }
			E.HeadAccessoryMeshComp->SetVisibility(false);
		}
		else
		{
			E.HeadAccessoryMeshComp->SetVisibility(false);
		}
	}
}

UAnimMontage* UAshenEnemyVisualsComponent::GetAttackMontageForVector(EAshenAttackVector Vector) const
{
	const AAshenEnemyCharacter* Owner = GetEnemyOwner();
	if (!Owner)
	{
		return nullptr;
	}
	if (Owner->ActiveVisualProfile)
	{
		const TObjectPtr<UAnimMontage>* Found = Owner->ProfileAttackMontages.Find(Vector);
		return Found ? Found->Get() : nullptr;
	}
	switch (Vector)
	{
	case EAshenAttackVector::SlashRight: return Owner->MontageSlashRight;
	case EAshenAttackVector::SlashLeft:  return Owner->MontageHeavySlash;
	case EAshenAttackVector::Overhead:   return Owner->MontageOverhead;
	case EAshenAttackVector::Thrust:     return Owner->MontageThrust;
	case EAshenAttackVector::DashAttack: return Owner->MontageDashAttack;
	default:                             return nullptr;
	}
}

const FAshenMontagePhaseTimings* UAshenEnemyVisualsComponent::GetAttackMontageTimings(EAshenAttackVector Vector) const
{
	const AAshenEnemyCharacter* Owner = GetEnemyOwner();
	return Owner ? Owner->AttackMontageTimings.Find(Vector) : nullptr;
}

int32 UAshenEnemyVisualsComponent::GetLoadedAttackMontageVariantCount(EAshenAttackVector Vector) const
{
	const AAshenEnemyCharacter* Owner = GetEnemyOwner();
	if (!Owner)
	{
		return 0;
	}
	if (const TArray<TObjectPtr<UAnimMontage>>* List = Owner->ProfileAttackMontageVariants.Find(Vector))
	{
		return List->Num();
	}
	return GetAttackMontageForVector(Vector) ? 1 : 0;
}

bool UAshenEnemyVisualsComponent::PlayBarkShoutMontage()
{
	AAshenEnemyCharacter* Owner = GetEnemyOwner();
	if (!Owner)
	{
		return false;
	}
	if (UAshenEnemyAnimInstance* EnemyAnim = Owner->GetEnemy3PAnimInstance())
	{
		return EnemyAnim->PlayEnemyMontage(Owner->MontageShout, 1.0f, 0.f);
	}
	return false;
}

void UAshenEnemyVisualsComponent::StopFeralRoarMontage(float BlendOutSec)
{
	AAshenEnemyCharacter* Owner = GetEnemyOwner();
	if (Owner && Owner->MontageShout)
	{
		if (UAshenEnemyAnimInstance* EnemyAnim = Owner->GetEnemy3PAnimInstance())
		{
			if (EnemyAnim->Montage_IsPlaying(Owner->MontageShout))
			{
				EnemyAnim->Montage_Stop(FMath::Max(0.f, BlendOutSec), Owner->MontageShout);
			}
		}
	}
}

void UAshenEnemyVisualsComponent::ApplyPreAggroAmbientPose(int32 PoseSeed, int32 RoomSlotIndex)
{
	AAshenEnemyCharacter* Owner = GetEnemyOwner();
	if (!Owner || !Owner->bUseEnemyAnimBP || Owner->bIsDefeated || Owner->EnemyRole != EAshenEnemyRole::Goblin)
	{
		return;
	}
	// Never start an ambient idle/crouch loop if this goblin already aggroed during FinishSpawning/BeginPlay!
	if (const AAshenAIController* AI = Cast<AAshenAIController>(Owner->GetController()))
	{
		if (AI->HasAggroed())
		{
			return;
		}
	}
	UAshenEnemyAnimInstance* EnemyAnim = Owner->GetEnemy3PAnimInstance();
	if (!EnemyAnim || EnemyAnim->IsAnyMontagePlaying())
	{
		return;
	}
	const int32 TimingSeed = (RoomSlotIndex >= 0)
		? static_cast<int32>(static_cast<uint32>(PoseSeed) ^ (static_cast<uint32>(RoomSlotIndex) * 3266489917u))
		: PoseSeed;
	FRandomStream Rng(TimingSeed);
	// 9-way grounded Goblin ambient pose pool (never A_Goblin_Groggy_Loop on-all-fours stun or A_Goblin_Flee cower):
	// mixes floor-resting, bipedal stealth crouch, gnarled hunch, feral sniffing/scanning, looting, shifty stalking,
	// blade-ready idle, fidget break, and weapon guard with desynced phase & rate.
	static const TCHAR* PreAggroPool[] = {
		TEXT("/Game/Art/Animations/Goblin/A_Goblin_Ambient_Rest.A_Goblin_Ambient_Rest"),
		TEXT("/Game/Art/Animations/Goblin/A_Goblin_Ambient_Crouch.A_Goblin_Ambient_Crouch"),
		TEXT("/Game/Art/Animations/Goblin/A_Goblin_Ambient_Hunched.A_Goblin_Ambient_Hunched"),
		TEXT("/Game/Art/Animations/Goblin/A_Goblin_Ambient_LookAround.A_Goblin_Ambient_LookAround"),
		TEXT("/Game/Art/Animations/Goblin/A_Goblin_Ambient_Looter.A_Goblin_Ambient_Looter"),
		TEXT("/Game/Art/Animations/Goblin/A_Goblin_Ambient_Thief.A_Goblin_Ambient_Thief"),
		TEXT("/Game/Art/Animations/Goblin/A_Goblin_Ambient_Dagger.A_Goblin_Ambient_Dagger"),
		TEXT("/Game/Art/Animations/Goblin/A_Goblin_Ambient_StandBreak.A_Goblin_Ambient_StandBreak"),
		TEXT("/Game/Art/Animations/Goblin/A_Goblin_Guard_Loop.A_Goblin_Guard_Loop"),
	};
	constexpr int32 PoolCount = UE_ARRAY_COUNT(PreAggroPool);
	// Coprime stride (gcd(4, 9) == 1) guarantees zero duplicate poses in any room of <= 9 goblins!
	const int32 PoolIdx = (RoomSlotIndex >= 0)
		? ((static_cast<int32>(static_cast<uint32>(PoseSeed) % PoolCount) + RoomSlotIndex * 4) % PoolCount)
		: Rng.RandRange(0, PoolCount - 1);
	const TCHAR* ClipPath = PreAggroPool[PoolIdx];
	const float PlayRate = Rng.FRandRange(0.84f, 1.14f);
	if (UAnimSequence* Seq = LoadObject<UAnimSequence>(nullptr, ClipPath))
	{
		const float Dur = Seq->GetPlayLength();
		const float StartPos = (Dur > 0.1f) ? Rng.FRandRange(0.f, Dur * 0.92f) : 0.f;
		if (UAnimMontage* Dyn = EnemyAnim->PlaySlotAnimationAsDynamicMontage(
			Seq, FName(TEXT("DefaultSlot")), 0.15f, 0.20f, PlayRate, /*LoopCount=*/9999, -1.f, StartPos))
		{
			ActiveAmbientLoopMontage = Dyn;
		}
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("ApplyPreAggroAmbientPose: missing Goblin ambient anim '%s'"), ClipPath);
	}
}

void UAshenEnemyVisualsComponent::EnterAmbushCrouchPose(bool bDoorwayFlanker, int32 PoseSeed)
{
	AAshenEnemyCharacter* Owner = GetEnemyOwner();
	if (!Owner || !Owner->bUseEnemyAnimBP || Owner->bIsDefeated || Owner->EnemyRole != EAshenEnemyRole::Goblin || ActiveAmbientLoopMontage != nullptr)
	{
		return;
	}
	UAshenEnemyAnimInstance* EnemyAnim = Owner->GetEnemy3PAnimInstance();
	if (!EnemyAnim || EnemyAnim->IsAnyMontagePlaying())
	{
		return;
	}
	FRandomStream Rng(PoseSeed != 0 ? PoseSeed : static_cast<int32>(GetTypeHash(Owner->GetFName())));
	const TCHAR* ClipPath = nullptr;
	if (bDoorwayFlanker)
	{
		// Tucked doorway flankers use upright coiled crouch or shifty thief stalker (never beaten on-all-fours groggy).
		ClipPath = (Rng.RandRange(0, 9) <= 5)
			? TEXT("/Game/Art/Animations/Goblin/A_Goblin_Ambient_Crouch.A_Goblin_Ambient_Crouch")
			: TEXT("/Game/Art/Animations/Goblin/A_Goblin_Ambient_Thief.A_Goblin_Ambient_Thief");
	}
	else
	{
		// Alerted room allies hold varied combat-ready waiting stances facing the doorway.
		const int32 Roll = Rng.RandRange(0, 19);
		if (Roll <= 5)
		{
			ClipPath = TEXT("/Game/Art/Animations/Goblin/A_Goblin_Guard_Loop.A_Goblin_Guard_Loop");
		}
		else if (Roll <= 10)
		{
			ClipPath = TEXT("/Game/Art/Animations/Goblin/A_Goblin_Ambient_Dagger.A_Goblin_Ambient_Dagger");
		}
		else if (Roll <= 14)
		{
			ClipPath = TEXT("/Game/Art/Animations/Goblin/A_Goblin_Ambient_Thief.A_Goblin_Ambient_Thief");
		}
		else if (Roll <= 17)
		{
			ClipPath = TEXT("/Game/Art/Animations/Goblin/A_Goblin_Ambient_LookAround.A_Goblin_Ambient_LookAround");
		}
		else
		{
			ClipPath = TEXT("/Game/Art/Animations/Goblin/A_Goblin_Ambient_Crouch.A_Goblin_Ambient_Crouch");
		}
	}
	const float PlayRate = Rng.FRandRange(0.86f, 1.12f);
	if (UAnimSequence* CrouchSeq = LoadObject<UAnimSequence>(nullptr, ClipPath))
	{
		const float Dur = CrouchSeq->GetPlayLength();
		const float StartPos = (Dur > 0.1f) ? Rng.FRandRange(0.f, Dur * 0.90f) : 0.f;
		if (UAnimMontage* Dyn = EnemyAnim->PlaySlotAnimationAsDynamicMontage(
			CrouchSeq, FName(TEXT("DefaultSlot")), 0.18f, 0.18f, PlayRate, /*LoopCount=*/9999, -1.f, StartPos))
		{
			ActiveAmbientLoopMontage = Dyn;
		}
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("EnterAmbushCrouchPose: missing Goblin ambush anim '%s'"), ClipPath);
	}
}

void UAshenEnemyVisualsComponent::ClearPreAggroAmbientPose(float BlendOutSec)
{
	if (UAnimMontage* Dyn = ActiveAmbientLoopMontage.Get())
	{
		if (AAshenEnemyCharacter* Owner = GetEnemyOwner())
		{
			if (UAshenEnemyAnimInstance* EnemyAnim = Owner->GetEnemy3PAnimInstance())
			{
				if (EnemyAnim->Montage_IsPlaying(Dyn))
				{
					EnemyAnim->Montage_Stop(FMath::Max(0.f, BlendOutSec), Dyn);
				}
			}
		}
	}
	ActiveAmbientLoopMontage = nullptr;
}

void UAshenEnemyVisualsComponent::ApplyMaterialTintToMesh(UMeshComponent* MeshComp, const FLinearColor& ArmorTint, const FLinearColor& TrimTint, bool bEnableTint)
{
	if (!MeshComp)
	{
		return;
	}

	const int32 NumMats = MeshComp->GetNumMaterials();
	const TArray<FName> SlotNames = MeshComp->GetMaterialSlotNames();

	for (int32 MatIdx = 0; MatIdx < NumMats; ++MatIdx)
	{
		UMaterialInterface* Mat = MeshComp->GetMaterial(MatIdx);
		if (!Mat)
		{
			continue;
		}

		UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(Mat);
		if (!MID)
		{
			MID = MeshComp->CreateAndSetMaterialInstanceDynamic(MatIdx);
			if (MID)
			{
				CachedTintMIDs.AddUnique(MID);
			}
		}
		if (!MID)
		{
			continue;
		}

		FLinearColor TargetTint = FLinearColor::White;
		if (bEnableTint)
		{
			const FString SlotStr = SlotNames.IsValidIndex(MatIdx) ? SlotNames[MatIdx].ToString() : FString();
			const FString MatStr = Mat->GetName();
			const bool bIsTrim = SlotStr.Contains(TEXT("Bronze")) || SlotStr.Contains(TEXT("Trim")) || SlotStr.Contains(TEXT("Gold"))
				|| MatStr.Contains(TEXT("Bronze")) || MatStr.Contains(TEXT("Trim")) || MatStr.Contains(TEXT("Gold"));
			TargetTint = bIsTrim ? TrimTint : ArmorTint;
		}

		MID->SetVectorParameterValue(TEXT("AlbedoTint"), TargetTint);
	}
}

void UAshenEnemyVisualsComponent::RefreshStaffEmberLight()
{
	AAshenEnemyCharacter* Owner = GetEnemyOwner();
	if (!Owner || !Owner->PyroCastLight)
	{
		return;
	}
	AAshenEnemyCharacter& E = *Owner;
	if (E.ActiveVisualProfile && E.ActiveVisualProfile->bHasStaffTipEmberLight && E.WeaponMeshComp)
	{
		E.PyroCastLight->AttachToComponent(E.WeaponMeshComp, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		E.PyroCastLight->SetRelativeLocation(FVector(0.f, 0.f, E.ActiveVisualProfile->StaffTipOffsetCm));
		E.PyroCastLight->SetLightColor(UAshenProjectileVfxSettings::Get()->ShamanRallyColor);
		E.PyroCastLight->SetAttenuationRadius(240.f);
		const bool bStaffLit = !E.bIsDefeated && !E.bWeaponDropped && !E.IsWeaponArmSevered() && E.WeaponMeshComp->IsVisible();
		E.PyroCastLight->SetVisibility(bStaffLit);
		E.PyroCastLight->SetIntensity(bStaffLit ? UAshenProjectileVfxSettings::Get()->ClampCastLightCd(14.f) : 0.f);
	}
	else if (E.GetMesh() && E.GetMesh()->DoesSocketExist(TEXT("hand_l")))
	{
		E.PyroCastLight->AttachToComponent(E.GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("hand_l"));
		E.PyroCastLight->SetRelativeLocation(FVector::ZeroVector);
		E.PyroCastLight->SetVisibility(false);
		E.PyroCastLight->SetIntensity(0.f);
	}
	else
	{
		E.PyroCastLight->SetVisibility(false);
		E.PyroCastLight->SetIntensity(0.f);
	}
}
