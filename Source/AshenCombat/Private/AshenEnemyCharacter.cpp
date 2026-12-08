// Copyright Ashen Spire. All Rights Reserved.

#include "AshenEnemyCharacter.h"
#include "AshenHeadAnimInstance.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "AshenAIController.h"
#include "AshenAnimInstance.h"
#include "AshenAttributeSet.h"
#include "AshenCombatModule.h"
#include "AshenEnemyAnimInstance.h"
#include "AshenEquipmentComponent.h"
#include "AshenFireballProjectile.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Misc/PackageName.h"
#include "MotionWarpingComponent.h"
#include "Sound/SoundBase.h"
#include "WeaponDataAsset.h"

AAshenEnemyCharacter::AAshenEnemyCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	// 180cm Canonical UE5 Manny Humanoid capsule (+Y mesh forward -> Yaw = -90 faces Actor +X!)
	GetCapsuleComponent()->InitCapsuleSize(40.f, 90.f);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	GetCharacterMovement()->bOrientRotationToMovement = false;
	GetCharacterMovement()->bUseControllerDesiredRotation = false; // AAshenAIController::FaceTargetSmoothly locks enemy onto player cleanly!
	GetCharacterMovement()->RotationRate = FRotator(0.f, 720.f, 0.f);
	GetCharacterMovement()->MaxWalkSpeed = 300.f;
	GetCharacterMovement()->BrakingDecelerationWalking = 1800.f;

	// UE5 Manny +Y forward -> Yaw = -90 faces Actor +X! Feet grounded at capsule bottom (-90cm).
	GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, -90.f));
	GetMesh()->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	GetMesh()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	GetMesh()->SetCastShadow(true);
	GetMesh()->bReceivesDecals = false;
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

	RivalHeadMeshComp = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("RivalHeadMeshComp"));
	RivalHeadMeshComp->SetupAttachment(GetMesh());
	RivalHeadMeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RivalHeadMeshComp->SetCastShadow(true);
	RivalHeadMeshComp->bReceivesDecals = false;
	RivalHeadMeshComp->SetVisibility(false);

	WeaponMeshComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WeaponMeshComp"));
	WeaponMeshComp->SetupAttachment(GetMesh());
	WeaponMeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WeaponMeshComp->SetCastShadow(true);
	WeaponMeshComp->bReceivesDecals = false;

	HeadAccessoryMeshComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HeadAccessoryMeshComp"));
	HeadAccessoryMeshComp->SetupAttachment(GetMesh());
	HeadAccessoryMeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HeadAccessoryMeshComp->SetCastShadow(true);
	HeadAccessoryMeshComp->bReceivesDecals = false;
	HeadAccessoryMeshComp->SetVisibility(false);

	PyroCastLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("PyroCastLight"));
	PyroCastLight->SetupAttachment(GetMesh());
	PyroCastLight->SetIntensityUnits(ELightUnits::Candelas);
	PyroCastLight->SetIntensity(0.f);
	PyroCastLight->SetAttenuationRadius(320.f);
	PyroCastLight->SetLightColor(FLinearColor(1.0f, 0.34f, 0.08f));
	PyroCastLight->SetCastShadows(false);
	PyroCastLight->SetVisibility(false);

	EquipmentComponent = CreateDefaultSubobject<UAshenEquipmentComponent>(TEXT("EquipmentComponent"));
	MotionWarpingComponent = CreateDefaultSubobject<UMotionWarpingComponent>(TEXT("MotionWarpingComponent"));

	AbilitySystemComponent = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AttributeSet = CreateDefaultSubobject<UAshenAttributeSet>(TEXT("AttributeSet"));
	CombatComponent = CreateDefaultSubobject<UAshenCombatComponent>(TEXT("CombatComponent"));

	AIControllerClass = AAshenAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
}

void AAshenEnemyCharacter::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	LoadEnemyAssets();
}

void AAshenEnemyCharacter::BeginPlay()
{
	Super::BeginPlay();

	BaseSpawnTransform = GetActorTransform();
	InitialSpawnTransform = BaseSpawnTransform;

	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->InitAbilityActorInfo(this, this);
		if (AttributeSet)
		{
			AbilitySystemComponent->AddAttributeSetSubobject(AttributeSet.Get());
		}
	}

	if (AttributeSet)
	{
		AttributeSet->InitializeKnightDefaults();
		// Balanced baseline duelist pool (overridden when ApplyWaveConfig runs)
		AttributeSet->SetMaxHealth(150.f);
		AttributeSet->SetHealth(150.f);
		AttributeSet->SetHealthRegen(0.f);
		AttributeSet->SetMaxPosture(85.f);
		AttributeSet->SetPosture(85.f);
		AttributeSet->SetPostureRegen(10.f);
		AttributeSet->SetStrength(11.f);
		AttributeSet->SetDexterity(10.f);
	}

	LoadEnemyAssets();
	SetupEnemyWeaponProfiles();

	if (CombatComponent)
	{
		CombatComponent->InitializeCombat(AbilitySystemComponent, AttributeSet);
		CombatComponent->OnCombatPhaseChanged.AddUObject(this, &AAshenEnemyCharacter::HandleCombatPhaseChanged);
		CombatComponent->OnReceivedHit.AddUObject(this, &AAshenEnemyCharacter::HandleReceivedHit);
	}

	if (bHasWaveConfig)
	{
		ApplyStoredWaveConfig();
	}

	if (!bUseEnemyAnimBP)
	{
		if (UAshenAnimInstance* AnimInst = EnsureLegacyMonsterAnimInstance())
		{
			AnimInst->SetLocomotionState(AnimIdleGuard, AnimWalkCombat, 0.f);
		}
	}
}

void AAshenEnemyCharacter::SetupEnemyWeaponProfiles()
{
	if (!CombatComponent)
	{
		return;
	}

	UWeaponDataAsset* SrcWeapon = Cast<UWeaponDataAsset>(CombatComponent->EquippedWeapon);
	if (!SrcWeapon)
	{
		SrcWeapon = LoadObject<UWeaponDataAsset>(nullptr, UWeaponDataAsset::DefaultArmingSwordAssetPath);
	}
	UWeaponDataAsset* EnemyWeapon = nullptr;
	if (SrcWeapon && SrcWeapon->GetOuter() == this)
	{
		// Already an enemy-owned runtime copy — safe to re-tune in place.
		EnemyWeapon = SrcWeapon;
	}
	else if (SrcWeapon)
	{
		// Never mutate a shared on-disk WeaponDataAsset (e.g. DA_Weapon_ArmingSword) in place!
		EnemyWeapon = DuplicateObject<UWeaponDataAsset>(SrcWeapon, this, MakeUniqueObjectName(this, UWeaponDataAsset::StaticClass(), TEXT("EnemySwordsmanWeapon")));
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

	// Humanoid enemies (Rival Climbers & Training Dummies) derive phase timings from authored AM_Enemy3P_* montage notifies
	// and use CMC montage root motion + MotionWarping. Legacy Floor-1 monsters (Ash Hound / Troll / Vault Guardian) keep
	// their legacy lunge impulses and timings untouched until A3/A4.
	const bool bIsHumanoidAnimBP = bUseEnemyAnimBP && (IsTrainingDummy() || EnemyRole == EAshenEnemyRole::RivalSwordsman || EnemyRole == EAshenEnemyRole::RivalPyromancer);
	auto ApplyMontageTimingsOrLegacy = [&](EAshenAttackVector Vec, FAshenAttackProfile& Prof, float MinReadableWindup, float LegacyWindup, float LegacyActive, float LegacyRecovery, float LegacyLunge)
	{
		if (bIsHumanoidAnimBP)
		{
			if (const FAshenMontagePhaseTimings* T = AttackMontageTimings.Find(Vec))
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

	EnemyWeapon->SlashRightProfile = FAshenAttackProfile();
	ApplyMontageTimingsOrLegacy(EAshenAttackVector::SlashRight, EnemyWeapon->SlashRightProfile, 0.46f, 0.58f, 0.20f, 0.42f, 140.f);
	EnemyWeapon->SlashRightProfile.BaseDamage = 24.f;
	EnemyWeapon->SlashRightProfile.PostureDamage = 26.f;
	EnemyWeapon->SlashRightProfile.ReachCm = 175.f;
	EnemyWeapon->SlashRightProfile.SweepRadiusCm = 28.f;

	EnemyWeapon->SlashLeftProfile = EnemyWeapon->SlashRightProfile;
	ApplyMontageTimingsOrLegacy(EAshenAttackVector::SlashLeft, EnemyWeapon->SlashLeftProfile, 0.46f, 0.58f, 0.20f, 0.42f, 140.f);

	EnemyWeapon->ThrustProfile = FAshenAttackProfile();
	ApplyMontageTimingsOrLegacy(EAshenAttackVector::Thrust, EnemyWeapon->ThrustProfile, 0.50f, 0.52f, 0.20f, 0.38f, 210.f);
	EnemyWeapon->ThrustProfile.BaseDamage = 22.f;
	EnemyWeapon->ThrustProfile.PostureDamage = 22.f;
	EnemyWeapon->ThrustProfile.ReachCm = 195.f;
	EnemyWeapon->ThrustProfile.SweepRadiusCm = 22.f;

	EnemyWeapon->OverheadProfile = FAshenAttackProfile();
	ApplyMontageTimingsOrLegacy(EAshenAttackVector::Overhead, EnemyWeapon->OverheadProfile, 0.58f, 0.72f, 0.22f, 0.46f, 170.f);
	EnemyWeapon->OverheadProfile.BaseDamage = 36.f;
	EnemyWeapon->OverheadProfile.PostureDamage = 44.f;
	EnemyWeapon->OverheadProfile.ReachCm = 185.f;
	EnemyWeapon->OverheadProfile.SweepRadiusCm = 28.f;

	CombatComponent->SetUseMontageRootMotion(bIsHumanoidAnimBP);

	if (EnemyRole == EAshenEnemyRole::HeavyBrute)
	{
		EnemyWeapon->SlashRightProfile.ReachCm = 235.f;
		EnemyWeapon->SlashLeftProfile.ReachCm = 235.f;
		EnemyWeapon->OverheadProfile.ReachCm = 250.f;
		EnemyWeapon->OverheadProfile.SweepRadiusCm = 38.f;
	}
	else if (EnemyRole == EAshenEnemyRole::DungeonMiniBoss)
	{
		EnemyWeapon->SlashRightProfile.ReachCm = 260.f;
		EnemyWeapon->SlashLeftProfile.ReachCm = 260.f;
		EnemyWeapon->ThrustProfile.ReachCm = 280.f;
		EnemyWeapon->OverheadProfile.ReachCm = 270.f;
		EnemyWeapon->OverheadProfile.SweepRadiusCm = 40.f;
	}
	else if (EnemyRole == EAshenEnemyRole::PackSwarmer)
	{
		EnemyWeapon->SlashRightProfile.ReachCm = 155.f;
		EnemyWeapon->SlashLeftProfile.ReachCm = 155.f;
		EnemyWeapon->OverheadProfile.ReachCm = 175.f;
		EnemyWeapon->ThrustProfile.ReachCm = 170.f;
	}

	CombatComponent->SetEquippedWeapon(EnemyWeapon);
}

void AAshenEnemyCharacter::LoadEnemy3PMontagesAndAnimBP()
{
	bUseEnemyAnimBP = false;
	AttackMontageTimings.Reset();

	auto LoadRequiredMontage = [](const TCHAR* AssetPath) -> UAnimMontage*
	{
		UAnimMontage* M = LoadObject<UAnimMontage>(nullptr, AssetPath);
		if (!M)
		{
			UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter: Missing required 3P AnimMontage '%s' (no silent fallback)."), AssetPath);
		}
		return M;
	};

	MontageSlashRight  = LoadRequiredMontage(TEXT("/Game/Art/Animations/Enemy3P/Montages/AM_Enemy3P_SlashRight.AM_Enemy3P_SlashRight"));
	MontageSlashLeft   = LoadRequiredMontage(TEXT("/Game/Art/Animations/Enemy3P/Montages/AM_Enemy3P_SlashLeft.AM_Enemy3P_SlashLeft"));
	MontageOverhead    = LoadRequiredMontage(TEXT("/Game/Art/Animations/Enemy3P/Montages/AM_Enemy3P_Overhead.AM_Enemy3P_Overhead"));
	MontageThrust      = LoadRequiredMontage(TEXT("/Game/Art/Animations/Enemy3P/Montages/AM_Enemy3P_Thrust.AM_Enemy3P_Thrust"));
	MontageHeavySlash  = LoadRequiredMontage(TEXT("/Game/Art/Animations/Enemy3P/Montages/AM_Enemy3P_HeavySlash.AM_Enemy3P_HeavySlash"));
	MontageDashAttack  = LoadRequiredMontage(TEXT("/Game/Art/Animations/Enemy3P/Montages/AM_Enemy3P_DashAttack.AM_Enemy3P_DashAttack"));
	MontageHitFront    = LoadRequiredMontage(TEXT("/Game/Art/Animations/Enemy3P/Montages/AM_Enemy3P_Hit_Front.AM_Enemy3P_Hit_Front"));
	MontageHitBack     = LoadRequiredMontage(TEXT("/Game/Art/Animations/Enemy3P/Montages/AM_Enemy3P_Hit_Back.AM_Enemy3P_Hit_Back"));
	MontageHitLeft     = LoadRequiredMontage(TEXT("/Game/Art/Animations/Enemy3P/Montages/AM_Enemy3P_Hit_Left.AM_Enemy3P_Hit_Left"));
	MontageHitRight    = LoadRequiredMontage(TEXT("/Game/Art/Animations/Enemy3P/Montages/AM_Enemy3P_Hit_Right.AM_Enemy3P_Hit_Right"));
	MontageParry       = LoadRequiredMontage(TEXT("/Game/Art/Animations/Enemy3P/Montages/AM_Enemy3P_Parry.AM_Enemy3P_Parry"));
	MontageGroggyStart = LoadRequiredMontage(TEXT("/Game/Art/Animations/Enemy3P/Montages/AM_Enemy3P_Groggy_Start.AM_Enemy3P_Groggy_Start"));
	MontageShout       = LoadRequiredMontage(TEXT("/Game/Art/Animations/Enemy3P/Montages/AM_Enemy3P_Shout.AM_Enemy3P_Shout"));
	MontageCastEmber   = LoadRequiredMontage(TEXT("/Game/Art/Animations/Enemy3P/Montages/AM_Enemy3P_Cast_Ember.AM_Enemy3P_Cast_Ember"));

	auto CacheAttackTimings = [&](EAshenAttackVector Vec, UAnimMontage* Montage)
	{
		FAshenMontagePhaseTimings Timings;
		if (UAshenANS_AttackPhaseWindow::ExtractMontagePhaseTimings(Montage, Timings))
		{
			AttackMontageTimings.Add(Vec, Timings);
		}
		else
		{
			UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter: Montage '%s' missing valid UAshenANS_AttackPhaseWindow notifies."), *GetNameSafe(Montage));
		}
	};
	// Map SlashLeft -> HeavySlash (0.338s windup -> ~0.73x natural speed; avoids 0.18s combo-hit slow-mo) and Thrust -> AM_Enemy3P_Thrust
	// (horizontal chest-height forward sword thrust with baked 130 cm Windup-only root-motion lunge, warped up to 220 cm via MotionWarping).
	// AM_Enemy3P_SlashLeft (combo follow-up) and AM_Enemy3P_DashAttack (3.2m gap-closer) stay loaded for Branch 2 StateTree variety.
	CacheAttackTimings(EAshenAttackVector::SlashRight, MontageSlashRight);
	CacheAttackTimings(EAshenAttackVector::SlashLeft,  MontageHeavySlash);
	CacheAttackTimings(EAshenAttackVector::Overhead,   MontageOverhead);
	CacheAttackTimings(EAshenAttackVector::Thrust,     MontageThrust);

	UClass* EnemyABPClass = LoadClass<UAnimInstance>(nullptr, TEXT("/Game/Art/Animations/Enemy3P/ABP_Ashen_Enemy3P.ABP_Ashen_Enemy3P_C"));
	if (!EnemyABPClass)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter: Missing required AnimBlueprint '/Game/Art/Animations/Enemy3P/ABP_Ashen_Enemy3P.ABP_Ashen_Enemy3P_C' (no silent fallback)."));
		return;
	}

	if (GetMesh())
	{
		if (GetMesh()->GetAnimClass() != EnemyABPClass)
		{
			GetMesh()->SetAnimInstanceClass(EnemyABPClass);
		}
		GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		if (UAshenEnemyAnimInstance* EnemyAnim = Cast<UAshenEnemyAnimInstance>(GetMesh()->GetAnimInstance()))
		{
			EnemyAnim->SetRootMotionMode(IsTrainingDummy() ? ERootMotionMode::IgnoreRootMotion : ERootMotionMode::RootMotionFromMontagesOnly);
		}
		bUseEnemyAnimBP = true;
		if (CombatComponent)
		{
			CombatComponent->SetUseMontageRootMotion(true);
		}
	}
}

void AAshenEnemyCharacter::LoadEnemyAssets()
{
	// Canonical MetaHuman Base Body + synchronized Head (SK_Ashen_MetaHuman). Fail loudly if missing (AGENTS Rule 6).
	USkeletalMesh* JohnBodySKM = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Body.MHC_JohnAshenSpire_Body"));
	if (!GetMesh() || !JohnBodySKM)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::LoadEnemyAssets: Missing required canonical body mesh '/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Body' (no silent fallback)."));
		return;
	}

	GetMesh()->SetSkeletalMeshAsset(JohnBodySKM);
	GetMesh()->SetRenderInMainPass(true);
	GetMesh()->SetCastShadow(true);

	LoadEnemy3PMontagesAndAnimBP();

	// Synchronize MetaHuman Head mesh onto Rival Climbers
	if (RivalHeadMeshComp)
	{
		USkeletalMesh* HeadSKM = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Head.MHC_JohnAshenSpire_Head"));
		if (!HeadSKM)
		{
			UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::LoadEnemyAssets: Missing required MetaHuman Head '/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Head'."));
		}
		else
		{
			RivalHeadMeshComp->SetSkeletalMeshAsset(HeadSKM);
			RivalHeadMeshComp->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
			RivalHeadMeshComp->SetRelativeLocation(FVector::ZeroVector);
			RivalHeadMeshComp->SetRelativeRotation(FRotator::ZeroRotator);
			RivalHeadMeshComp->SetLeaderPoseComponent(nullptr);
			RivalHeadMeshComp->SetAnimationMode(EAnimationMode::AnimationBlueprint);
			RivalHeadMeshComp->SetAnimInstanceClass(UAshenMetaHumanHeadAnimInstance::StaticClass());
			RivalHeadMeshComp->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			RivalHeadMeshComp->SetVisibility(true);

			// Shared UE 5.9 Mutable + Hip Scabbard starter gear on Rival Climbers (Shared Gear Rule)
			if (EquipmentComponent && bIsRivalClimber)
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
				EquipmentComponent->InitializeForBodyMesh(GetMesh(), RivalLoadout);
			}
		}
	}

	if (CombatComponent)
	{
		CombatComponent->bHasMetalHelm = !IsTrainingDummy() && ActiveWaveConfig.bShowHelm;
		CombatComponent->bHasMetalArmor = !IsTrainingDummy() && ActiveWaveConfig.bShowHelm;
	}

	if (WeaponMeshComp)
	{
		UStaticMesh* SwordMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Art/Meshes/Weapons/SM_Weapon_KnightLongsword_01.SM_Weapon_KnightLongsword_01"));
		if (!SwordMesh)
		{
			UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::LoadEnemyAssets: Missing required weapon mesh '/Game/Art/Meshes/Weapons/SM_Weapon_KnightLongsword_01'."));
			WeaponMeshComp->SetStaticMesh(nullptr);
			WeaponMeshComp->SetVisibility(false);
		}
		else if (!GetMesh()->DoesSocketExist(TEXT("weapon_r_socket")))
		{
			UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::LoadEnemyAssets: Missing required socket 'weapon_r_socket' on %s."), *GetNameSafe(GetMesh()->GetSkeletalMeshAsset()));
			WeaponMeshComp->SetStaticMesh(nullptr);
			WeaponMeshComp->SetVisibility(false);
		}
		else
		{
			WeaponMeshComp->SetStaticMesh(SwordMesh);
			WeaponMeshComp->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("weapon_r_socket"));
			WeaponMeshComp->SetRelativeLocation(FVector::ZeroVector);
			WeaponMeshComp->SetRelativeRotation(FRotator::ZeroRotator);
			WeaponMeshComp->SetRelativeScale3D(FVector(1.0f));
			WeaponMeshComp->SetVisibility(true);
		}
	}
}

void AAshenEnemyCharacter::LoadRoleVisualAssets()
{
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
		if (!GetMesh() || !FPackageName::DoesPackageExist(SkmPkg))
		{
			return false;
		}
		USkeletalMesh* MonsterSKM = LoadObject<USkeletalMesh>(nullptr, SkmObj);
		if (!MonsterSKM)
		{
			return false;
		}

		// Hide MetaHuman Head — native Floor 1 monsters are cohesive single meshes (stay on legacy UAshenAnimInstance until A3/A4)
		bUseEnemyAnimBP = false;
		if (CombatComponent)
		{
			CombatComponent->SetUseMontageRootMotion(false);
		}
		if (RivalHeadMeshComp)
		{
			RivalHeadMeshComp->SetLeaderPoseComponent(nullptr);
			RivalHeadMeshComp->SetSkeletalMeshAsset(nullptr);
			RivalHeadMeshComp->SetVisibility(false);
		}
		if (HeadAccessoryMeshComp) { HeadAccessoryMeshComp->SetVisibility(false); }

		if (GetCapsuleComponent())
		{
			GetCapsuleComponent()->SetCapsuleSize(CapsuleRadius, CapsuleHalfH);
		}
		RoleMeshBaseZ = -CapsuleHalfH;
		RoleMeshBaseYaw = MeshYawDeg;
		GetMesh()->SetSkeletalMeshAsset(MonsterSKM);
		GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, RoleMeshBaseZ));
		GetMesh()->SetRelativeRotation(FRotator(0.f, RoleMeshBaseYaw, 0.f));
		GetMesh()->SetRenderInMainPass(true);
		GetMesh()->SetCastShadow(true);
		GetMesh()->SetAnimInstanceClass(UAshenAnimInstance::StaticClass());

		auto LoadMAnim = [&](const TCHAR* Suffix) -> UAnimSequence*
		{
			const FString Pkg = FString::Printf(TEXT("%s/%s_%s"), AnimDir, AnimPrefix, Suffix);
			const FString Obj = FString::Printf(TEXT("%s.%s_%s"), *Pkg, AnimPrefix, Suffix);
			return SafeLoadAnim(*Pkg, *Obj);
		};
		AnimIdleGuard      = LoadMAnim(TEXT("Idle"));
		AnimWalkCombat     = LoadMAnim(TEXT("Walk"));
		AnimSlashRight     = LoadMAnim(TEXT("SlashRight"));
		AnimSlashLeft      = LoadMAnim(TEXT("SlashLeft"));
		AnimOverhead       = LoadMAnim(TEXT("Overhead"));
		AnimThrust         = LoadMAnim(TEXT("Thrust"));
		AnimBlock          = AnimIdleGuard;
		AnimHitFlinchLeft  = LoadMAnim(TEXT("HitFlinch"));
		AnimHitFlinchRight = AnimHitFlinchLeft;
		AnimPostureBreak   = LoadMAnim(TEXT("PostureBreak"));

		if (WeaponMeshComp)
		{
			if (WeaponPkg && FPackageName::DoesPackageExist(WeaponPkg))
			{
				if (UStaticMesh* WMesh = LoadObject<UStaticMesh>(nullptr, WeaponObj))
				{
					const FName Sock = GetMesh()->DoesSocketExist(TEXT("weapon_r_socket"))
						? FName(TEXT("weapon_r_socket"))
						: (GetMesh()->DoesSocketExist(TEXT("hand_r")) ? FName(TEXT("hand_r")) : FName(NAME_None));
					if (Sock.IsNone())
					{
						UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::ConfigureNativeMonster: Neither 'weapon_r_socket' nor 'hand_r' exists on %s."), *GetNameSafe(GetMesh()->GetSkeletalMeshAsset()));
						WeaponMeshComp->SetStaticMesh(nullptr);
						WeaponMeshComp->SetVisibility(false);
					}
					else
					{
						WeaponMeshComp->SetStaticMesh(WMesh);
						WeaponMeshComp->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, Sock);
						WeaponMeshComp->SetRelativeLocation(WeaponRelLoc);
						WeaponMeshComp->SetRelativeRotation(WeaponRelRot);
						WeaponMeshComp->SetRelativeScale3D(FVector(1.0f));
						WeaponMeshComp->SetVisibility(true);
					}
				}
			}
			else
			{
				WeaponMeshComp->SetStaticMesh(nullptr);
				WeaponMeshComp->SetVisibility(false);
			}
		}

		if (UAshenAnimInstance* AnimInst = EnsureLegacyMonsterAnimInstance())
		{
			AnimInst->ResetAnimState();
			AnimInst->SetLocomotionState(AnimIdleGuard, AnimWalkCombat, 0.f);
		}
		return true;
	};

	RoleWindupSFX = nullptr;
	RoleImpactSFX = nullptr;
	if (PyroCastLight) { PyroCastLight->SetVisibility(false); PyroCastLight->SetIntensity(0.f); }

	if (EnemyRole == EAshenEnemyRole::PackSwarmer)
	{
		RoleWindupSFX = SafeLoadSound(TEXT("/Game/Audio/MetaSounds/MS_Ashen_HoundSnarl"), TEXT("/Game/Audio/MetaSounds/MS_Ashen_HoundSnarl.MS_Ashen_HoundSnarl"),
			TEXT("/Game/Audio/Combat/SFX_Monster_Hound_Snarl"), TEXT("/Game/Audio/Combat/SFX_Monster_Hound_Snarl.SFX_Monster_Hound_Snarl"));
		RoleImpactSFX = SafeLoadSound(TEXT("/Game/Audio/MetaSounds/MS_Ashen_HoundBite"), TEXT("/Game/Audio/MetaSounds/MS_Ashen_HoundBite.MS_Ashen_HoundBite"),
			TEXT("/Game/Audio/Combat/SFX_Monster_Hound_Bite"), TEXT("/Game/Audio/Combat/SFX_Monster_Hound_Bite.SFX_Monster_Hound_Bite"));
		ConfigureNativeMonster(
			TEXT("/Game/Art/Characters/Monsters/SKM_Monster_AshHound/SKM_Monster_AshHound"),
			TEXT("/Game/Art/Characters/Monsters/SKM_Monster_AshHound/SKM_Monster_AshHound.SKM_Monster_AshHound"),
			TEXT("/Game/Art/Animations/Monsters/SKM_Monster_AshHound"), TEXT("A_AshHound"),
			46.f, 52.f, nullptr, nullptr, FRotator::ZeroRotator, FVector::ZeroVector, -90.f);
		return;
	}

	if (EnemyRole == EAshenEnemyRole::HeavyBrute)
	{
		RoleWindupSFX = SafeLoadSound(TEXT("/Game/Audio/MetaSounds/MS_Ashen_TrollRoar"), TEXT("/Game/Audio/MetaSounds/MS_Ashen_TrollRoar.MS_Ashen_TrollRoar"),
			TEXT("/Game/Audio/Combat/SFX_Monster_Troll_Roar"), TEXT("/Game/Audio/Combat/SFX_Monster_Troll_Roar.SFX_Monster_Troll_Roar"));
		RoleImpactSFX = SafeLoadSound(TEXT("/Game/Audio/MetaSounds/MS_Ashen_TrollSlam"), TEXT("/Game/Audio/MetaSounds/MS_Ashen_TrollSlam.MS_Ashen_TrollSlam"),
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

	if (EnemyRole == EAshenEnemyRole::DungeonMiniBoss)
	{
		RoleWindupSFX = SafeLoadSound(TEXT("/Game/Audio/MetaSounds/MS_Ashen_GuardianToll"), TEXT("/Game/Audio/MetaSounds/MS_Ashen_GuardianToll.MS_Ashen_GuardianToll"),
			TEXT("/Game/Audio/Combat/SFX_Monster_Guardian_Toll"), TEXT("/Game/Audio/Combat/SFX_Monster_Guardian_Toll.SFX_Monster_Guardian_Toll"));
		RoleImpactSFX = SafeLoadSound(TEXT("/Game/Audio/MetaSounds/MS_Ashen_TrollSlam"), TEXT("/Game/Audio/MetaSounds/MS_Ashen_TrollSlam.MS_Ashen_TrollSlam"),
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
	RoleMeshBaseZ = -96.f;
	RoleMeshBaseYaw = -90.f;
	if (GetCapsuleComponent()) { GetCapsuleComponent()->SetCapsuleSize(40.f, 96.f); }
	if (GetMesh())
	{
		GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, RoleMeshBaseZ));
		GetMesh()->SetRelativeRotation(FRotator(0.f, RoleMeshBaseYaw, 0.f));
	}
	LoadEnemyAssets();

	if (HeadAccessoryMeshComp && GetMesh())
	{
		if (EnemyRole == EAshenEnemyRole::RivalPyromancer)
		{
			// Rival Pyromancer shares canonical Knight armor/helm (no unapproved enemy-only conehead buckets!)
			// differentiated via charred-iron crimson finish, PyroFocusBlade, and left-hand ember cast glow.
			HeadAccessoryMeshComp->SetVisibility(false);

			if (FPackageName::DoesPackageExist(TEXT("/Game/Art/Materials/MI_Ashen_RivalPyroArmor")))
			{
				if (UMaterialInterface* PyroArmorMI = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Art/Materials/MI_Ashen_RivalPyroArmor.MI_Ashen_RivalPyroArmor")))
				{
					if (GetMesh())
					{
						for (int32 MatIdx = 0; MatIdx < GetMesh()->GetNumMaterials(); ++MatIdx)
						{
							GetMesh()->SetMaterial(MatIdx, PyroArmorMI);
						}
					}
				}
			}

			if (WeaponMeshComp && FPackageName::DoesPackageExist(TEXT("/Game/Art/Meshes/Weapons/SM_Weapon_PyroFocusBlade_01")))
			{
				if (UStaticMesh* PyroBlade = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Art/Meshes/Weapons/SM_Weapon_PyroFocusBlade_01.SM_Weapon_PyroFocusBlade_01")))
				{
					if (!GetMesh()->DoesSocketExist(TEXT("weapon_r_socket")))
					{
						UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter (RivalPyromancer): Missing required socket 'weapon_r_socket' on %s."), *GetNameSafe(GetMesh()->GetSkeletalMeshAsset()));
						WeaponMeshComp->SetStaticMesh(nullptr);
						WeaponMeshComp->SetVisibility(false);
					}
					else
					{
						WeaponMeshComp->SetStaticMesh(PyroBlade);
						WeaponMeshComp->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("weapon_r_socket"));
						WeaponMeshComp->SetRelativeLocation(FVector::ZeroVector);
						WeaponMeshComp->SetRelativeRotation(FRotator::ZeroRotator);
						WeaponMeshComp->SetRelativeScale3D(FVector(1.15f));
						WeaponMeshComp->SetVisibility(true);
					}
				}
			}
			if (PyroCastLight)
			{
				PyroCastLight->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("hand_l"));
				PyroCastLight->SetRelativeLocation(FVector(0.f, 12.f, 4.f));
			}
		}
		else if (EnemyRole == EAshenEnemyRole::RivalSwordsman)
		{
			if (WeaponMeshComp) { WeaponMeshComp->SetVisibility(WeaponMeshComp->GetStaticMesh() != nullptr); }
			HeadAccessoryMeshComp->SetVisibility(false);
		}
		else
		{
			HeadAccessoryMeshComp->SetVisibility(false);
		}
	}
}

UAshenAnimInstance* AAshenEnemyCharacter::EnsureLegacyMonsterAnimInstance()
{
	if (!GetMesh() || bUseEnemyAnimBP)
	{
		return nullptr;
	}
	if (GetMesh()->GetSkeletalMeshAsset() && GetMesh()->GetAnimClass() != UAshenAnimInstance::StaticClass())
	{
		GetMesh()->SetAnimInstanceClass(UAshenAnimInstance::StaticClass());
	}
	return Cast<UAshenAnimInstance>(GetMesh()->GetAnimInstance());
}

UAshenEnemyAnimInstance* AAshenEnemyCharacter::GetEnemy3PAnimInstance() const
{
	if (!bUseEnemyAnimBP || !GetMesh())
	{
		return nullptr;
	}
	return Cast<UAshenEnemyAnimInstance>(GetMesh()->GetAnimInstance());
}

UAnimMontage* AAshenEnemyCharacter::GetAttackMontageForVector(EAshenAttackVector Vector) const
{
	switch (Vector)
	{
	case EAshenAttackVector::SlashRight: return MontageSlashRight;
	case EAshenAttackVector::SlashLeft:  return MontageHeavySlash;
	case EAshenAttackVector::Overhead:   return MontageOverhead;
	case EAshenAttackVector::Thrust:     return MontageThrust;
	default:                             return nullptr;
	}
}

const FAshenMontagePhaseTimings* AAshenEnemyCharacter::GetAttackMontageTimings(EAshenAttackVector Vector) const
{
	return AttackMontageTimings.Find(Vector);
}

bool AAshenEnemyCharacter::PlayBarkShoutMontage()
{
	if (UAshenEnemyAnimInstance* EnemyAnim = GetEnemy3PAnimInstance())
	{
		return EnemyAnim->PlayEnemyMontage(MontageShout, 1.0f, 0.f);
	}
	return false;
}

void AAshenEnemyCharacter::UpdateAttackMotionWarpTarget()
{
	if (!bUseEnemyAnimBP || IsTrainingDummy() || !MotionWarpingComponent || !CombatComponent)
	{
		return;
	}
	const AActor* Target = CombatComponent->CombatTargetActor.Get();
	if (!Target)
	{
		ClearAttackMotionWarpTarget();
		return;
	}

	const FVector MyLoc = GetActorLocation();
	FVector ToTarget = Target->GetActorLocation() - MyLoc;
	ToTarget.Z = 0.f;
	const float Dist = ToTarget.Size();
	if (Dist <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	const FVector Dir = ToTarget / Dist;
	const float IdealStopDistCm = 130.f;
	const FVector RawStopLoc = Target->GetActorLocation() - Dir * IdealStopDistCm;
	// Clamp total displacement across the ENTIRE Windup (relative to WindupStartLocation, not per-tick) to <= 220 cm!
	FVector TotalDelta = RawStopLoc - WindupStartLocation;
	TotalDelta.Z = 0.f;
	const float MaxTotalWarpCm = 220.f;
	if (TotalDelta.SizeSquared() > FMath::Square(MaxTotalWarpCm))
	{
		TotalDelta = TotalDelta.GetSafeNormal() * MaxTotalWarpCm;
	}
	const FVector WarpLoc(WindupStartLocation.X + TotalDelta.X, WindupStartLocation.Y + TotalDelta.Y, MyLoc.Z);
	const FRotator WarpRot(0.f, Dir.Rotation().Yaw, 0.f);

	MotionWarpingComponent->AddOrUpdateWarpTargetFromLocationAndRotation(FName(TEXT("AttackTarget")), WarpLoc, WarpRot);
}

void AAshenEnemyCharacter::ClearAttackMotionWarpTarget()
{
	if (MotionWarpingComponent)
	{
		MotionWarpingComponent->RemoveWarpTarget(FName(TEXT("AttackTarget")));
	}
}

void AAshenEnemyCharacter::ApplyWaveConfig(const FAshenDuelWaveConfig& Config, int32 WaveNumber)
{
	ActiveWaveConfig = Config;
	ActiveWaveConfig.WaveNumber = WaveNumber;
	ActiveWaveNumber = WaveNumber;
	bHasWaveConfig = true;

	if (!HasActorBegunPlay())
	{
		return;
	}

	ApplyStoredWaveConfig();
}

void AAshenEnemyCharacter::ApplyMaterialTintToMesh(UMeshComponent* MeshComp, const FLinearColor& ArmorTint, const FLinearColor& TrimTint, bool bEnableTint)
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
				CachedWaveMIDs.AddUnique(MID);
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

void AAshenEnemyCharacter::ApplyStoredWaveConfig()
{
	EnemyDisplayName = ActiveWaveConfig.EnemyDisplayName;

	// Apply wave scale with foot-grounded Z adjustment relative to unscaled BaseSpawnTransform
	const float Scale = FMath::Clamp(ActiveWaveConfig.MeshScale, 0.75f, 1.35f);
	SetActorScale3D(FVector(Scale));
	if (!BaseSpawnTransform.GetLocation().IsZero() || BaseSpawnTransform.GetRotation() != FQuat::Identity)
	{
		const float HalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() : 92.f;
		const FVector GroundedLoc = BaseSpawnTransform.GetLocation() + FVector(0.f, 0.f, HalfHeight * (Scale - 1.f));
		InitialSpawnTransform = FTransform(BaseSpawnTransform.GetRotation(), GroundedLoc, FVector(Scale));
		if (!bIsDefeated)
		{
			SetActorLocation(GroundedLoc, false, nullptr, ETeleportType::TeleportPhysics);
		}
	}

	if (AttributeSet)
	{
		AttributeSet->SetMaxHealth(ActiveWaveConfig.MaxHealth);
		AttributeSet->SetHealth(ActiveWaveConfig.MaxHealth);
		AttributeSet->SetHealthRegen(0.f);
		AttributeSet->SetMaxPosture(ActiveWaveConfig.MaxPosture);
		AttributeSet->SetPosture(ActiveWaveConfig.MaxPosture);
		AttributeSet->SetPostureRegen(ActiveWaveConfig.PostureRegen);
		AttributeSet->SetStrength(ActiveWaveConfig.Strength);
		AttributeSet->SetDexterity(ActiveWaveConfig.Dexterity);
	}

	// Switch visual assets/rigs FIRST so bUseEnemyAnimBP reflects monster vs humanoid before SetupEnemyWeaponProfiles() runs!
	LoadRoleVisualAssets();
	SetupEnemyWeaponProfiles();
	if (CombatComponent)
	{
		CombatComponent->PostureBreakDurationOverride = ActiveWaveConfig.PostureBreakDuration;
		CombatComponent->ConfigureTimingAndPoise(ActiveWaveConfig.TellLeadSeconds, ActiveWaveConfig.bLightHitsFlinch,
			ActiveWaveConfig.FlinchBudget, ActiveWaveConfig.FlinchWindowSeconds, ActiveWaveConfig.PoiseSeconds);
		if (UWeaponDataAsset* Weapon = Cast<UWeaponDataAsset>(CombatComponent->EquippedWeapon))
		{
			// AttackSpeedScale shortens Active/Recovery only. Windup is scaled once (Dexterity) inside
			// UAshenCombatComponent::ComputeWindupDuration and floored by TellLeadSeconds, so the tell stays readable.
			const float SpeedScale = FMath::Clamp(ActiveWaveConfig.AttackSpeedScale, 0.5f, 2.0f);
			auto ScaleProfile = [&](FAshenAttackProfile& Prof)
			{
				Prof.ActiveTime = FMath::Max(0.08f, Prof.ActiveTime / SpeedScale);
				Prof.RecoveryTime = FMath::Max(0.12f, Prof.RecoveryTime / SpeedScale);
				Prof.BaseDamage *= ActiveWaveConfig.DamageMultiplier;
				Prof.PostureDamage *= ActiveWaveConfig.PostureDamageMultiplier;
			};
			ScaleProfile(Weapon->SlashLeftProfile);
			ScaleProfile(Weapon->SlashRightProfile);
			ScaleProfile(Weapon->ThrustProfile);
			ScaleProfile(Weapon->OverheadProfile);
		}
	}

	if (ActiveWaveConfig.bUseArmorTint)
	{
		ApplyMaterialTintToMesh(GetMesh(), ActiveWaveConfig.ArmorTint, ActiveWaveConfig.TrimTint, true);
	}

	if (AAshenAIController* AI = Cast<AAshenAIController>(GetController()))
	{
		AI->ApplyWaveConfig(ActiveWaveConfig);
		AI->SetRequireLineOfSightToAggro(bUseDungeonLOSAggro);
	}
}

void AAshenEnemyCharacter::ApplyEnemyRole(EAshenEnemyRole InRole, int32 DifficultyTier, bool bDungeonLOSAggro)
{
	EnemyRole = InRole;
	bUseDungeonLOSAggro = bDungeonLOSAggro;

	const float TierScale = 1.0f + FMath::Clamp(DifficultyTier, 0, 5) * 0.14f;
	FAshenDuelWaveConfig Cfg;
	Cfg.WaveNumber = FMath::Max(1, DifficultyTier + 1);
	Cfg.bUseArmorTint = false; // Native monsters use dedicated 2K Meshy PBR MIs; Rival Climbers opt into armor tints below

	switch (InRole)
	{
	case EAshenEnemyRole::PackSwarmer:
		Cfg.WaveTitle = TEXT("FLOOR 1 BEAST");
		Cfg.EnemyDisplayName = TEXT("ASH HOUND");
		Cfg.TacticalHint = TEXT("Feral highland pack stalker — fast flanker; parry its lunge bite or kick it off-balance!");
		Cfg.MaxHealth = 52.f * TierScale;
		Cfg.MaxPosture = 38.f * TierScale;
		Cfg.PostureRegen = 6.f;
		Cfg.Strength = 9.f;
		Cfg.Dexterity = 15.f;
		Cfg.DamageMultiplier = 0.90f * TierScale;
		Cfg.PostureDamageMultiplier = 0.85f;
		Cfg.AttackSpeedScale = 1.08f; // Readable lunge windup hold!
		Cfg.PostureBreakDuration = 2.1f;
		Cfg.MeshScale = 1.0f;         // Native 94 cm quadruped rig!
		Cfg.bShowHelm = false;
		Cfg.ApproachSpeed = 475.f;
		Cfg.CircleSpeed = 350.f;
		Cfg.IdealDuelRangeCm = 135.f;
		Cfg.MaxAttackRangeCm = 178.f;
		Cfg.AttackCooldownMin = 0.24f;
		Cfg.AttackCooldownMax = 0.50f;
		Cfg.ReactiveBlockChance = 0.0f;
		Cfg.PostAttackBlockChance = 0.0f;
		Cfg.ComboChainChance = 0.55f;
		Cfg.MaxComboLength = 2;
		Cfg.FeintChance = 0.0f;
		Cfg.AggressiveCloseChance = 0.88f;

		BaseMoveSpeed = 475.f;
		KnockdownResistanceThreshold = 230.f;
		bHyperArmorAttacks = false;
		bIsRivalClimber = false;
		RivalClassShardId = NAME_None;
		RivalClassDisplayName = TEXT("");
		AshShardReward = 15 + DifficultyTier * 5;
		break;

	case EAshenEnemyRole::HeavyBrute:
		Cfg.WaveTitle = TEXT("FLOOR 1 BRUTE");
		Cfg.EnemyDisplayName = TEXT("HIGHLAND TROLL");
		Cfg.TacticalHint = TEXT("Massive horned brute — heavy telegraphed stone-maul slams; dodge, parry the glint, or shatter posture!");
		Cfg.MaxHealth = 185.f * TierScale;
		Cfg.MaxPosture = 145.f * TierScale;
		Cfg.PostureRegen = 9.f;
		Cfg.Strength = 17.f;
		Cfg.Dexterity = 9.f;
		Cfg.DamageMultiplier = 1.65f * TierScale;
		Cfg.PostureDamageMultiplier = 1.75f;
		Cfg.AttackSpeedScale = 0.88f;
		Cfg.PostureBreakDuration = 2.4f;
		Cfg.MeshScale = 1.0f;         // Native 232 cm Highland Troll rig!
		Cfg.bShowHelm = false;
		Cfg.ApproachSpeed = 265.f;
		Cfg.CircleSpeed = 165.f;
		Cfg.IdealDuelRangeCm = 195.f;
		Cfg.MaxAttackRangeCm = 245.f;
		Cfg.AttackCooldownMin = 0.65f;
		Cfg.AttackCooldownMax = 1.05f;
		Cfg.ReactiveBlockChance = 0.0f;
		Cfg.PostAttackBlockChance = 0.0f;
		Cfg.ComboChainChance = 0.40f;
		Cfg.MaxComboLength = 2;
		Cfg.FeintChance = 0.0f;
		Cfg.AggressiveCloseChance = 0.78f;

		BaseMoveSpeed = 265.f;
		KnockdownResistanceThreshold = 820.f;
		bHyperArmorAttacks = true;
		bIsRivalClimber = false;
		RivalClassShardId = NAME_None;
		RivalClassDisplayName = TEXT("");
		AshShardReward = 45 + DifficultyTier * 10;
		break;

	case EAshenEnemyRole::DungeonMiniBoss:
		Cfg.WaveTitle = TEXT("CRYPT VAULT BOSS");
		Cfg.EnemyDisplayName = TEXT("CAIRN VAULT GUARDIAN");
		Cfg.TacticalHint = TEXT("Ancient horned crypt colossus — read its halberd windup glint, parry heavy cleaves, and punish recovery!");
		Cfg.MaxHealth = 275.f * TierScale;
		Cfg.MaxPosture = 180.f * TierScale;
		Cfg.PostureRegen = 11.f;
		Cfg.Strength = 19.f;
		Cfg.Dexterity = 13.f;
		Cfg.DamageMultiplier = 1.72f * TierScale;
		Cfg.PostureDamageMultiplier = 1.68f;
		Cfg.AttackSpeedScale = 0.96f;
		Cfg.PostureBreakDuration = 2.3f;
		Cfg.MeshScale = 1.0f;         // Native 268 cm Vault Guardian rig!
		Cfg.bShowHelm = false;
		Cfg.ApproachSpeed = 285.f;
		Cfg.CircleSpeed = 205.f;
		Cfg.IdealDuelRangeCm = 215.f;
		Cfg.MaxAttackRangeCm = 270.f;
		Cfg.AttackCooldownMin = 0.48f;
		Cfg.AttackCooldownMax = 0.80f;
		Cfg.ReactiveBlockChance = 0.0f;
		Cfg.PostAttackBlockChance = 0.0f;
		Cfg.ComboChainChance = 0.72f;
		Cfg.MaxComboLength = 3;
		Cfg.FeintChance = 0.20f;
		Cfg.AggressiveCloseChance = 0.82f;

		BaseMoveSpeed = 285.f;
		KnockdownResistanceThreshold = 940.f;
		bHyperArmorAttacks = true;
		bIsRivalClimber = false;
		RivalClassShardId = NAME_None;
		RivalClassDisplayName = TEXT("");
		AshShardReward = 130 + DifficultyTier * 25;
		break;

	case EAshenEnemyRole::RivalPyromancer:
		Cfg.WaveTitle = TEXT("RIVAL CLIMBER");
		Cfg.EnemyDisplayName = TEXT("RIVAL PYROMANCER");
		Cfg.TacticalHint = TEXT("Hostile Climber — weaves ember bolts at mid-range; kill to claim their Pyromancer Class Soul-Shard!");
		Cfg.MaxHealth = 92.f * TierScale;
		Cfg.MaxPosture = 68.f * TierScale;
		Cfg.PostureRegen = 8.f;
		Cfg.Strength = 10.f;
		Cfg.Dexterity = 14.f;
		Cfg.DamageMultiplier = 1.15f * TierScale;
		Cfg.PostureDamageMultiplier = 1.05f;
		Cfg.AttackSpeedScale = 1.05f;
		Cfg.PostureBreakDuration = 2.1f;
		Cfg.MeshScale = 1.0f;
		Cfg.bShowHelm = true; // Shares canonical Knight helm until approved shared mage gear is built
		Cfg.bUseArmorTint = false; // Uses dedicated calibrated MI_Ashen_RivalPyroArmor on all slots!
		Cfg.ArmorTint = FLinearColor(0.28f, 0.11f, 0.10f, 1.f);
		Cfg.TrimTint = FLinearColor(0.86f, 0.42f, 0.14f, 1.f);
		Cfg.ApproachSpeed = 355.f;
		Cfg.CircleSpeed = 285.f;
		Cfg.IdealDuelRangeCm = 155.f;
		Cfg.MaxAttackRangeCm = 195.f;
		Cfg.AttackCooldownMin = 0.34f;
		Cfg.AttackCooldownMax = 0.64f;
		Cfg.ReactiveBlockChance = 0.18f;
		Cfg.PostAttackBlockChance = 0.12f;
		Cfg.ComboChainChance = 0.45f;
		Cfg.MaxComboLength = 2;
		Cfg.FeintChance = 0.18f;
		Cfg.AggressiveCloseChance = 0.55f;

		BaseMoveSpeed = 355.f;
		KnockdownResistanceThreshold = 380.f;
		bHyperArmorAttacks = false;
		bIsRivalClimber = true;
		RivalClassShardId = TEXT("Pyromancer");
		RivalClassDisplayName = TEXT("PYROMANCER");
		AshShardReward = 35 + DifficultyTier * 8;
		break;

	case EAshenEnemyRole::RivalSwordsman:
	default:
		Cfg.WaveTitle = TEXT("RIVAL CLIMBER");
		Cfg.EnemyDisplayName = TEXT("RIVAL KNIGHT");
		Cfg.TacticalHint = TEXT("Hostile Climber — blocks, feints & counter-slashes; kill to claim their Knight Class Soul-Shard!");
		Cfg.MaxHealth = 108.f * TierScale;
		Cfg.MaxPosture = 85.f * TierScale;
		Cfg.PostureRegen = 9.f;
		Cfg.Strength = 12.f;
		Cfg.Dexterity = 13.f;
		Cfg.DamageMultiplier = 1.25f * TierScale;
		Cfg.PostureDamageMultiplier = 1.18f;
		Cfg.AttackSpeedScale = 1.00f;
		Cfg.PostureBreakDuration = 2.0f;
		Cfg.MeshScale = 1.0f;
		Cfg.bShowHelm = true;
		Cfg.bUseArmorTint = true;
		Cfg.ArmorTint = FLinearColor(0.56f, 0.58f, 0.62f, 1.f);
		Cfg.TrimTint = FLinearColor(0.76f, 0.60f, 0.30f, 1.f);
		Cfg.ApproachSpeed = 220.f;
		Cfg.CircleSpeed = 155.f;
		Cfg.IdealDuelRangeCm = 152.f;
		Cfg.MaxAttackRangeCm = 190.f;
		Cfg.AttackCooldownMin = 0.36f;
		Cfg.AttackCooldownMax = 0.68f;
		Cfg.ReactiveBlockChance = 0.52f;
		Cfg.PostAttackBlockChance = 0.38f;
		Cfg.ComboChainChance = 0.50f;
		Cfg.MaxComboLength = 3;
		Cfg.FeintChance = 0.22f;
		Cfg.AggressiveCloseChance = 0.72f;

		BaseMoveSpeed = 220.f;
		NaturalWalkSpeedCmS = 148.f;
		KnockdownResistanceThreshold = 460.f;
		bHyperArmorAttacks = false;
		bIsRivalClimber = true;
		RivalClassShardId = TEXT("Knight");
		RivalClassDisplayName = TEXT("KNIGHT");
		AshShardReward = 32 + DifficultyTier * 8;
		break;
	}

	// A1 honest timing & poise per archetype (struct defaults = rival duellist: lights flinch, budget 2, 0.42 s tell).
	switch (InRole)
	{
	case EAshenEnemyRole::PackSwarmer:
		Cfg.TellLeadSeconds = 0.38f;
		Cfg.bLightHitsFlinch = true;
		Cfg.FlinchBudget = 3;
		break;
	case EAshenEnemyRole::HeavyBrute:
		Cfg.TellLeadSeconds = 0.55f;
		Cfg.bLightHitsFlinch = false; // Only heavies, guard-breaks and posture breaks stagger a troll
		Cfg.FlinchBudget = 0;
		break;
	case EAshenEnemyRole::DungeonMiniBoss:
		Cfg.TellLeadSeconds = 0.50f;
		Cfg.bLightHitsFlinch = false;
		Cfg.FlinchBudget = 0;
		break;
	default:
		break;
	}

	ApplyWaveConfig(Cfg, Cfg.WaveNumber);
	if (!HasActorBegunPlay())
	{
		LoadRoleVisualAssets();
	}
}

void AAshenEnemyCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (bIsDefeated || !CombatComponent || !GetMesh())
	{
		return;
	}

	if (KnockdownState != EAshenKnockdownState::Standing)
	{
		TickKnockdownRagdoll(DeltaTime);
		return;
	}

	// Freeze skeletal animation frames during Hitstop impact!
	GetMesh()->bPauseAnims = CombatComponent->IsInHitstop();
	if (CombatComponent->IsInHitstop())
	{
		return;
	}

	if (FlinchTimer > 0.f)
	{
		FlinchTimer = FMath::Max(0.f, FlinchTimer - DeltaTime);
	}

	// Windup-only MotionWarping tracking (cleared at Active so sidesteps stay honest; never warps training dummies)
	// and mid-phase Chill rate synchronization so montage stays locked to CombatComponent's phase clock.
	if (bUseEnemyAnimBP)
	{
		if (CombatComponent->GetPhase() == EAshenCombatPhase::Windup)
		{
			UpdateAttackMotionWarpTarget();
		}
		else
		{
			ClearAttackMotionWarpTarget();
		}

		const bool bChilledNow = CombatComponent->IsChilled();
		if (bChilledNow != bWasChilledDuringMontage && ActiveAttackMontage.IsValid())
		{
			bWasChilledDuringMontage = bChilledNow;
			if (UAshenEnemyAnimInstance* EnemyAnim = GetEnemy3PAnimInstance())
			{
				const float EffectiveRate = bChilledNow ? (BasePhaseMontageRate * 0.75f) : BasePhaseMontageRate;
				EnemyAnim->SetEnemyMontagePlayRate(ActiveAttackMontage.Get(), EffectiveRate);
			}
		}
	}

	if (EmberCastRemaining > 0.f)
	{
		TickEmberCast(DeltaTime);
	}

	if (GetCharacterMovement())
	{
		const float TargetSpeed = CombatComponent->IsChilled() ? (BaseMoveSpeed * 0.60f) : BaseMoveSpeed;
		GetCharacterMovement()->MaxWalkSpeed = FMath::FInterpTo(GetCharacterMovement()->MaxWalkSpeed, TargetSpeed, DeltaTime, 10.f);
	}

	if (!bUseEnemyAnimBP)
	{
		if (UAshenAnimInstance* AnimInst = EnsureLegacyMonsterAnimInstance())
		{
			// Legacy monster locomotion (manual AddActorWorldOffset root motion deleted in A2)
			AnimInst->ConsumeRootMotionDelta();

			const float Speed2D = GetVelocity().Size2D();
			const float MaxSpd = GetCharacterMovement() ? FMath::Max(100.f, GetCharacterMovement()->MaxWalkSpeed) : BaseMoveSpeed;
			const float MoveNorm = (CombatComponent->GetPhase() == EAshenCombatPhase::Idle && FlinchTimer <= 0.f && EmberCastRemaining <= 0.f)
				? FMath::Clamp(Speed2D / MaxSpd, 0.f, 1.f)
				: 0.f;
			const float StrideRate = (NaturalWalkSpeedCmS > 40.f && Speed2D > 10.f)
				? FMath::Clamp(Speed2D / NaturalWalkSpeedCmS, 0.70f, 1.95f)
				: 1.0f;
			bPlayingLocomotionWalk = (MoveNorm > 0.1f);
			AnimInst->SetLocomotionState(AnimIdleGuard, AnimWalkCombat, MoveNorm, StrideRate);
		}
	}
	else
	{
		bPlayingLocomotionWalk = (CombatComponent->GetPhase() == EAshenCombatPhase::Idle && GetVelocity().Size2D() > 12.f);
	}
}

bool AAshenEnemyCharacter::TriggerRivalEmberCast(AActor* TargetActor)
{
	if (bIsDefeated || IsKnockedDown() || EmberCastRemaining > 0.f || !TargetActor || EnemyRole != EAshenEnemyRole::RivalPyromancer)
	{
		return false;
	}
	if (!CombatComponent || CombatComponent->GetPhase() != EAshenCombatPhase::Idle)
	{
		return false;
	}

	EmberCastTarget = TargetActor;
	EmberCastRemaining = 1.18f;
	bEmberProjectileLaunched = false;

	if (PyroCastLight)
	{
		PyroCastLight->SetVisibility(true);
		PyroCastLight->SetIntensity(140.f);
	}
	if (UAshenEnemyAnimInstance* EnemyAnim = GetEnemy3PAnimInstance())
	{
		EnemyAnim->PlayEnemyMontage(MontageCastEmber, 1.0f, 0.f);
	}
	return true;
}

void AAshenEnemyCharacter::TickEmberCast(float DeltaTime)
{
	EmberCastRemaining = FMath::Max(0.f, EmberCastRemaining - DeltaTime);
	if (PyroCastLight)
	{
		const float Pulse = bEmberProjectileLaunched ? 0.f : (110.f + 50.f * FMath::Sin(EmberCastRemaining * 22.f));
		PyroCastLight->SetIntensity(Pulse);
	}

	// Launch Ember Bolt right at frame 38 (after 0.62s unmistakable glowing gather!)
	if (!bEmberProjectileLaunched && EmberCastRemaining <= 0.56f)
	{
		bEmberProjectileLaunched = true;
		if (UWorld* World = GetWorld())
		{
			const FVector MuzzleLoc = (GetMesh() && GetMesh()->GetBoneIndex(TEXT("hand_l")) != INDEX_NONE)
				? GetMesh()->GetBoneLocation(TEXT("hand_l")) + GetActorForwardVector() * 48.f
				: GetActorLocation() + GetActorForwardVector() * 80.f + FVector(0.f, 0.f, 35.f);

			FVector AimDir = GetActorForwardVector();
			if (const AActor* Tgt = EmberCastTarget.Get())
			{
				const FVector TargetChest = Tgt->GetActorLocation() + FVector(0.f, 0.f, 22.f);
				AimDir = (TargetChest - MuzzleLoc).GetSafeNormal();
			}

			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			if (AAshenFireballProjectile* Bolt = World->SpawnActor<AAshenFireballProjectile>(AAshenFireballProjectile::StaticClass(), MuzzleLoc, AimDir.Rotation(), Params))
			{
				Bolt->SetActorScale3D(FVector(0.68f));
				Bolt->InitializeFireball(this, AimDir, 18.f, 20.f, 165.f, 210.f, TSoftObjectPtr<USoundBase>());
			}
		}
	}

	if (EmberCastRemaining <= 0.f && PyroCastLight)
	{
		PyroCastLight->SetIntensity(0.f);
		PyroCastLight->SetVisibility(false);
	}
}

void AAshenEnemyCharacter::HandleCombatPhaseChanged(EAshenCombatPhase NewPhase, EAshenAttackVector AttackVector)
{
	if (bIsDefeated || !CombatComponent)
	{
		return;
	}

	// A2 Native AnimBP + DefaultSlot Montage + MotionWarping path (humanoid Rival Climbers & Training Dummies)
	if (bUseEnemyAnimBP)
	{
		UAshenEnemyAnimInstance* EnemyAnim = GetEnemy3PAnimInstance();
		if (!EnemyAnim)
		{
			return;
		}
		EnemyAnim->SetRootMotionMode(IsTrainingDummy() ? ERootMotionMode::IgnoreRootMotion : ERootMotionMode::RootMotionFromMontagesOnly);

		if (NewPhase == EAshenCombatPhase::Windup)
		{
			WindupStartLocation = GetActorLocation();
			UpdateAttackMotionWarpTarget();
			UAnimMontage* Montage = GetAttackMontageForVector(AttackVector);
			const FAshenMontagePhaseTimings* Timings = GetAttackMontageTimings(AttackVector);
			if (Montage && Timings && Timings->bValid)
			{
				const float TargetWindupDur = FMath::Max(0.05f, CombatComponent->GetPhaseDuration());
				BasePhaseMontageRate = UAshenANS_AttackPhaseWindow::ComputeSyncedPlayRate(Timings->GetWindupDuration(), TargetWindupDur);
				bWasChilledDuringMontage = CombatComponent->IsChilled();
				const float EffectiveRate = bWasChilledDuringMontage ? (BasePhaseMontageRate * 0.75f) : BasePhaseMontageRate;
				const float StartPos = Timings->WindupStartSec + CombatComponent->GetPhaseElapsed() * BasePhaseMontageRate;
				EnemyAnim->PlayEnemyMontage(Montage, EffectiveRate, StartPos);
				ActiveAttackMontage = Montage;
				ActiveMontageVector = AttackVector;
			}
			else
			{
				UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter: No valid attack montage/timings for AttackVector %d."), static_cast<int32>(AttackVector));
			}
		}
		else if (NewPhase == EAshenCombatPhase::Active)
		{
			// Lock target: zero MotionWarping or tracking during Active so sidesteps stay honest!
			ClearAttackMotionWarpTarget();
			UAnimMontage* Montage = ActiveAttackMontage.Get();
			const FAshenMontagePhaseTimings* Timings = GetAttackMontageTimings(ActiveMontageVector);
			if (Montage && Timings && Timings->bValid)
			{
				const float TargetActiveDur = FMath::Max(0.04f, CombatComponent->GetPhaseDuration());
				BasePhaseMontageRate = UAshenANS_AttackPhaseWindow::ComputeSyncedPlayRate(Timings->GetActiveDuration(), TargetActiveDur);
				bWasChilledDuringMontage = CombatComponent->IsChilled();
				const float EffectiveRate = bWasChilledDuringMontage ? (BasePhaseMontageRate * 0.75f) : BasePhaseMontageRate;
				const float DesiredPos = Timings->ActiveStartSec + CombatComponent->GetPhaseElapsed() * BasePhaseMontageRate;
				if (EnemyAnim->Montage_IsPlaying(Montage))
				{
					EnemyAnim->SetEnemyMontagePlayRate(Montage, EffectiveRate);
					// Resync cursor only if Chill/hitstop/net lag introduced >20ms drift
					if (FMath::Abs(EnemyAnim->GetEnemyMontagePosition(Montage) - DesiredPos) > 0.020f)
					{
						EnemyAnim->SetEnemyMontagePosition(Montage, DesiredPos);
					}
				}
				else
				{
					EnemyAnim->PlayEnemyMontage(Montage, EffectiveRate, DesiredPos);
				}
			}
		}
		else if (NewPhase == EAshenCombatPhase::Recovery)
		{
			ClearAttackMotionWarpTarget();
			UAnimMontage* Montage = ActiveAttackMontage.Get();
			const FAshenMontagePhaseTimings* Timings = GetAttackMontageTimings(ActiveMontageVector);
			if (Montage && Timings && Timings->bValid && EnemyAnim->Montage_IsPlaying(Montage))
			{
				const float TargetRecoveryDur = FMath::Max(0.08f, CombatComponent->GetPhaseDuration());
				BasePhaseMontageRate = UAshenANS_AttackPhaseWindow::ComputeSyncedPlayRate(Timings->GetRecoveryDuration(), TargetRecoveryDur);
				bWasChilledDuringMontage = CombatComponent->IsChilled();
				const float EffectiveRate = bWasChilledDuringMontage ? (BasePhaseMontageRate * 0.75f) : BasePhaseMontageRate;
				EnemyAnim->SetEnemyMontagePlayRate(Montage, EffectiveRate);
				const float DesiredPos = Timings->RecoveryStartSec + CombatComponent->GetPhaseElapsed() * BasePhaseMontageRate;
				if (FMath::Abs(EnemyAnim->GetEnemyMontagePosition(Montage) - DesiredPos) > 0.020f)
				{
					EnemyAnim->SetEnemyMontagePosition(Montage, DesiredPos);
				}
			}
		}
		else if (NewPhase == EAshenCombatPhase::Blocking)
		{
			ClearAttackMotionWarpTarget();
			ActiveAttackMontage.Reset();
			ActiveMontageVector = EAshenAttackVector::None;
			EnemyAnim->StopEnemyMontages(0.10f);
		}
		else if (NewPhase == EAshenCombatPhase::Staggered)
		{
			ClearAttackMotionWarpTarget();
			ActiveAttackMontage.Reset();
			ActiveMontageVector = EAshenAttackVector::None;
			EmberCastRemaining = 0.f;
			if (PyroCastLight) { PyroCastLight->SetIntensity(0.f); PyroCastLight->SetVisibility(false); }
			if (CombatComponent->IsParriedStagger())
			{
				// Timed Parry deflects the sword arm wide open while keeping the enemy standing upright for a Riposte.
				EnemyAnim->PlayEnemyMontage(MontageHitRight ? MontageHitRight : MontageHitFront, 0.72f, 0.f);
			}
			else if (CombatComponent->IsKneelingPostureBreak())
			{
				// True posture / guard break drops the enemy to one knee into Groggy_Loop.
				EnemyAnim->PlayEnemyMontage(MontageGroggyStart, 1.0f, 0.f);
			}
		}
		else if (NewPhase == EAshenCombatPhase::Idle)
		{
			ClearAttackMotionWarpTarget();
			if (ActiveAttackMontage.IsValid())
			{
				// Smooth Hermite-cubic return to guard/idle (0.42s) so attacks don't snap back; chained attacks cross-fade cleanly in 0.14s.
				EnemyAnim->StopEnemyMontages(0.42f);
				ActiveAttackMontage.Reset();
				ActiveMontageVector = EAshenAttackVector::None;
			}
		}
		return;
	}

	// Legacy monster animation path (Ash Hound / Highland Troll / Vault Guardian until A3/A4)
	UAshenAnimInstance* AnimInst = EnsureLegacyMonsterAnimInstance();
	if (!AnimInst)
	{
		return;
	}

	if (NewPhase == EAshenCombatPhase::Windup)
	{
		UAnimSequence* Anim = nullptr;
		switch (AttackVector)
		{
		case EAshenAttackVector::SlashRight: Anim = AnimSlashRight; break;
		case EAshenAttackVector::SlashLeft:  Anim = AnimSlashLeft; break;
		case EAshenAttackVector::Thrust:     Anim = AnimThrust; break;
		case EAshenAttackVector::Overhead:   Anim = AnimOverhead; break;
		default: break;
		}
		if (Anim && CombatComponent->GetEquippedWeapon())
		{
			const FAshenAttackProfile& Prof = CombatComponent->GetEquippedWeapon()->GetAttackProfile(AttackVector);
			const float SpeedMult = AttributeSet ? AttributeSet->GetAttackSpeedMultiplier() : 1.0f;
			const float WindupDur = CombatComponent->ComputeWindupDuration(Prof.WindupTime);
			const float TargetDur = FMath::Max(0.25f, WindupDur + (Prof.ActiveTime + Prof.RecoveryTime) / FMath::Max(0.25f, SpeedMult));
			const float Rate = FMath::Clamp(FMath::Max(0.05f, Anim->GetPlayLength()) / TargetDur, 0.55f, 1.45f);
			AnimInst->PlayCombatAction(Anim, 0.14f, 0.20f, false, Rate, false);
		}
		if (RoleWindupSFX)
		{
			UGameplayStatics::PlaySoundAtLocation(this, RoleWindupSFX, GetActorLocation() + FVector(0.f, 0.f, 40.f), 0.92f);
		}
	}
	else if (NewPhase == EAshenCombatPhase::Active)
	{
		if (RoleImpactSFX && (EnemyRole == EAshenEnemyRole::PackSwarmer || AttackVector == EAshenAttackVector::Overhead))
		{
			UGameplayStatics::PlaySoundAtLocation(this, RoleImpactSFX, GetActorLocation() + GetActorForwardVector() * 80.f, 0.85f);
		}
	}
	else if (NewPhase == EAshenCombatPhase::Blocking)
	{
		AnimInst->PlayCombatAction(AnimBlock, 0.12f, 0.18f, true, 1.0f, false);
	}
	else if (NewPhase == EAshenCombatPhase::Staggered)
	{
		EmberCastRemaining = 0.f;
		if (PyroCastLight) { PyroCastLight->SetIntensity(0.f); PyroCastLight->SetVisibility(false); }
		if (CombatComponent->IsPostureBroken())
		{
			AnimInst->PlayCombatAction(AnimPostureBreak, 0.10f, 0.20f, false, 1.0f, false);
		}
	}
	else if (NewPhase == EAshenCombatPhase::Idle)
	{
		AnimInst->ReturnToLocomotion(0.20f);
	}
}

bool AAshenEnemyCharacter::CanBeKnockedDownBy(const FAshenMeleeHitInfo& HitInfo, float* OutEffectiveThreshold, bool bTreatAsPostureBroken) const
{
	float EffectiveThreshold = KnockdownResistanceThreshold;
	if (AttributeSet)
	{
		EffectiveThreshold += FMath::Max(0.f, AttributeSet->GetStrength() - 10.f) * 18.f;
	}
	if (bTreatAsPostureBroken || (CombatComponent && CombatComponent->IsPostureBroken()))
	{
		EffectiveThreshold *= 0.45f;
	}
	if (OutEffectiveThreshold)
	{
		*OutEffectiveThreshold = EffectiveThreshold;
	}
	return HitInfo.bCanKnockdownRagdoll && (HitInfo.KnockdownForce >= EffectiveThreshold);
}

FVector AAshenEnemyCharacter::GetRagdollPelvisLocation() const
{
	if (GetMesh())
	{
		if (GetMesh()->GetBoneIndex(TEXT("pelvis")) != INDEX_NONE)
		{
			return GetMesh()->GetBoneLocation(TEXT("pelvis"));
		}
		if (GetMesh()->GetBoneIndex(TEXT("spine_01")) != INDEX_NONE)
		{
			return GetMesh()->GetBoneLocation(TEXT("spine_01"));
		}
		return GetMesh()->GetComponentLocation();
	}
	return GetActorLocation();
}

void AAshenEnemyCharacter::TriggerKnockdownRagdoll(const FAshenMeleeHitInfo& HitInfo)
{
	if (bIsDefeated)
	{
		return;
	}

	float EffectiveThreshold = KnockdownResistanceThreshold;
	CanBeKnockedDownBy(HitInfo, &EffectiveThreshold);

	KnockdownState = EAshenKnockdownState::Ragdolling;
	KnockdownElapsed = 0.f;
	KnockdownDuration = FMath::Clamp(1.30f + FMath::Max(0.f, HitInfo.KnockdownForce - EffectiveThreshold) * 0.0014f, 1.25f, 2.15f);
	RecoveryElapsed = 0.f;
	FlinchTimer = 0.f;

	if (AController* Ctrl = GetController())
	{
		Ctrl->StopMovement();
	}
	if (GetCharacterMovement())
	{
		GetCharacterMovement()->StopMovementImmediately();
		GetCharacterMovement()->DisableMovement();
	}
	if (GetCapsuleComponent())
	{
		// Keep QueryOnly so player sword swings & skills can still execute a ragdolled foe on the ground!
		GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	}

	if (CombatComponent)
	{
		CombatComponent->TriggerStagger(KnockdownDuration + RecoveryDuration, true, TEXT("KNOCKED DOWN!"));
	}
	if (HitInfo.AttackerCombat)
	{
		HitInfo.AttackerCombat->RecordCombatEvent(TEXT("KNOCKDOWN RAGDOLL!"));
	}

	if (GetMesh())
	{
		GetMesh()->bPauseAnims = false;
		GetMesh()->SetCollisionProfileName(TEXT("Ragdoll"));
		GetMesh()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		GetMesh()->SetAllBodiesSimulatePhysics(true);
		GetMesh()->SetSimulatePhysics(true);
		GetMesh()->WakeAllRigidBodies();

		FVector LaunchDir = HitInfo.SwingDirection;
		LaunchDir.Z = 0.f;
		if (LaunchDir.IsNearlyZero())
		{
			LaunchDir = -GetActorForwardVector();
			LaunchDir.Z = 0.f;
		}
		LaunchDir = (LaunchDir.GetSafeNormal() + FVector(0.f, 0.f, 0.42f)).GetSafeNormal();
		const float ImpulseMag = FMath::Clamp(HitInfo.KnockdownForce * 1.15f, 360.f, 980.f);
		const FName TargetBone = (GetMesh()->GetBoneIndex(TEXT("spine_02")) != INDEX_NONE)
			? FName(TEXT("spine_02"))
			: ((GetMesh()->GetBoneIndex(TEXT("pelvis")) != INDEX_NONE) ? FName(TEXT("pelvis")) : NAME_None);
		GetMesh()->AddImpulse(LaunchDir * ImpulseMag, TargetBone, true);
	}
}

void AAshenEnemyCharacter::TickKnockdownRagdoll(float DeltaTime)
{
	if (KnockdownState == EAshenKnockdownState::Ragdolling)
	{
		KnockdownElapsed += DeltaTime;

		// Keep the capsule centered smoothly over the tumbled pelvis bone so ground hits & recovery land cleanly
		const FVector PelvisLoc = GetRagdollPelvisLocation();
		const float HalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 92.f;
		float TargetZ = PelvisLoc.Z + HalfHeight * 0.45f;

		if (UWorld* World = GetWorld())
		{
			FHitResult GroundHit;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(AshenRagdollGround), false, this);
			const FVector TraceStart = PelvisLoc + FVector(0.f, 0.f, 65.f);
			const FVector TraceEnd = PelvisLoc - FVector(0.f, 0.f, 220.f);
			if (World->LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, ECC_WorldStatic, Params))
			{
				TargetZ = GroundHit.ImpactPoint.Z + HalfHeight + 2.f;
			}
		}

		const FVector CurrentLoc = GetActorLocation();
		const FVector DesiredLoc(PelvisLoc.X, PelvisLoc.Y, TargetZ);
		SetActorLocation(FMath::VInterpTo(CurrentLoc, DesiredLoc, DeltaTime, 12.f), false, nullptr, ETeleportType::None);

		float PelvisSpeed = 0.f;
		if (GetMesh() && GetMesh()->IsSimulatingPhysics())
		{
			const FName PelvisBone = (GetMesh()->GetBoneIndex(TEXT("pelvis")) != INDEX_NONE) ? FName(TEXT("pelvis")) : NAME_None;
			PelvisSpeed = GetMesh()->GetPhysicsLinearVelocity(PelvisBone).Size();
		}

		const bool bSettled = (PelvisSpeed < 95.f) || (KnockdownElapsed >= KnockdownDuration + 1.15f);
		if (KnockdownElapsed >= KnockdownDuration && bSettled)
		{
			BeginKnockdownRecovery();
		}
		return;
	}

	if (KnockdownState == EAshenKnockdownState::Recovering)
	{
		RecoveryElapsed += DeltaTime;
		if (RecoveryElapsed >= RecoveryDuration)
		{
			FinishKnockdownRecovery();
		}
	}
}

void AAshenEnemyCharacter::BeginKnockdownRecovery()
{
	if (bIsDefeated || KnockdownState != EAshenKnockdownState::Ragdolling)
	{
		return;
	}

	KnockdownState = EAshenKnockdownState::Recovering;
	RecoveryElapsed = 0.f;

	// Snap capsule cleanly onto settled pelvis ground location BEFORE re-attaching mesh
	const FVector PelvisLoc = GetRagdollPelvisLocation();
	const float HalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 92.f;
	FVector GroundLoc(PelvisLoc.X, PelvisLoc.Y, GetActorLocation().Z);
	if (UWorld* World = GetWorld())
	{
		FHitResult GroundHit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(AshenRagdollStand), false, this);
		if (World->LineTraceSingleByChannel(GroundHit, PelvisLoc + FVector(0.f, 0.f, 75.f), PelvisLoc - FVector(0.f, 0.f, 240.f), ECC_WorldStatic, Params))
		{
			GroundLoc.Z = GroundHit.ImpactPoint.Z + HalfHeight + 2.f;
		}
	}

	// Capture settled ragdoll bone transforms right before disabling physics on legacy monsters
	if (!bUseEnemyAnimBP)
	{
		if (UAshenAnimInstance* AnimInst = EnsureLegacyMonsterAnimInstance())
		{
			AnimInst->CaptureRagdollRecoveryPose(RecoveryDuration);
			AnimInst->SetLocomotionState(AnimIdleGuard, AnimWalkCombat, 0.f);
		}
	}

	if (GetMesh())
	{
		GetMesh()->SetSimulatePhysics(false);
		GetMesh()->SetAllBodiesSimulatePhysics(false);
		GetMesh()->ResetAllBodiesSimulatePhysics();
		GetMesh()->SetCollisionProfileName(TEXT("CharacterMesh"));
		GetMesh()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		GetMesh()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		GetMesh()->AttachToComponent(GetCapsuleComponent(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		GetMesh()->SetRelativeLocationAndRotation(FVector(0.f, 0.f, RoleMeshBaseZ), FRotator(0.f, RoleMeshBaseYaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
		GetMesh()->ResetAnimInstanceDynamics(ETeleportType::ResetPhysics);
	}

	if (GetCapsuleComponent())
	{
		GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	}
	SetActorLocation(GroundLoc, false, nullptr, ETeleportType::TeleportPhysics);
	if (GetCharacterMovement())
	{
		GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	}
}

void AAshenEnemyCharacter::FinishKnockdownRecovery()
{
	KnockdownState = EAshenKnockdownState::Standing;
	KnockdownElapsed = 0.f;
	RecoveryElapsed = 0.f;
}

void AAshenEnemyCharacter::HandleReceivedHit(const FAshenMeleeHitInfo& HitInfo, EAshenHitOutcome Outcome)
{
	if (bIsDefeated)
	{
		return;
	}

	// Taking any hit alerts this enemy and nearby dungeon pack allies immediately
	if (AAshenAIController* AI = Cast<AAshenAIController>(GetController()))
	{
		AI->AlertAggro(true);
		if (Outcome == EAshenHitOutcome::Blocked)
		{
			AI->NotifyBlockedPlayerHit();
		}
	}

	if (Outcome == EAshenHitOutcome::LethalHit)
	{
		TriggerLethalRagdoll(HitInfo);
		return;
	}

	// Live Knockdown Ragdoll check (size/strength/poise-gated — e.g. Fireball!)
	if (Outcome != EAshenHitOutcome::Blocked && Outcome != EAshenHitOutcome::Parried)
	{
		const bool bVulnerablePosture = (Outcome == EAshenHitOutcome::RiposteHit || Outcome == EAshenHitOutcome::GuardBroken);
		float EffectiveThreshold = KnockdownResistanceThreshold;
		if (CanBeKnockedDownBy(HitInfo, &EffectiveThreshold, bVulnerablePosture))
		{
			TriggerKnockdownRagdoll(HitInfo);
			return;
		}
		else if (HitInfo.bCanKnockdownRagdoll && HitInfo.KnockdownForce >= EffectiveThreshold * 0.55f && HitInfo.AttackerCombat)
		{
			HitInfo.AttackerCombat->RecordCombatEvent(TEXT("BRUTE RESISTED KNOCKDOWN!"));
		}
	}

	if (KnockdownState != EAshenKnockdownState::Standing)
	{
		return;
	}

	if (bUseEnemyAnimBP)
	{
		if (Outcome == EAshenHitOutcome::GuardBroken || Outcome == EAshenHitOutcome::Parried)
		{
			MulticastPlayHitReaction(Outcome, FVector::ForwardVector);
			return;
		}
		if (Outcome == EAshenHitOutcome::CleanHit || Outcome == EAshenHitOutcome::RiposteHit || Outcome == EAshenHitOutcome::Clashed)
		{
			if (bHyperArmorAttacks && !HitInfo.bIsHeavy && CombatComponent
				&& (CombatComponent->GetPhase() == EAshenCombatPhase::Windup || CombatComponent->GetPhase() == EAshenCombatPhase::Active))
			{
				return;
			}
			if (CombatComponent && (CombatComponent->WasLastHitAbsorbedByPoise() || !CombatComponent->IsStaggered()))
			{
				return;
			}

			FVector FromDir = FVector::ZeroVector;
			if (HitInfo.Attacker)
			{
				FromDir = (HitInfo.Attacker->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
			}
			if (FromDir.IsNearlyZero())
			{
				FromDir = (-HitInfo.SwingDirection).GetSafeNormal2D();
			}
			if (FromDir.IsNearlyZero())
			{
				FromDir = GetActorForwardVector().GetSafeNormal2D();
			}
			FlinchTimer = 0.36f;
			MulticastPlayHitReaction(Outcome, FromDir);
		}
		return;
	}

	UAshenAnimInstance* AnimInst = EnsureLegacyMonsterAnimInstance();
	if (!AnimInst)
	{
		return;
	}

	if (Outcome == EAshenHitOutcome::GuardBroken)
	{
		AnimInst->PlayCombatAction(AnimPostureBreak, 0.08f, 0.16f, false, 1.0f, false);
		return;
	}

	if (Outcome == EAshenHitOutcome::CleanHit || Outcome == EAshenHitOutcome::RiposteHit || Outcome == EAshenHitOutcome::Clashed)
	{
		// Heavy Brutes / Mini-Bosses shrug off light flinch animations while mid-swing unless posture broken
		if (bHyperArmorAttacks && !HitInfo.bIsHeavy && CombatComponent
			&& (CombatComponent->GetPhase() == EAshenCombatPhase::Windup || CombatComponent->GetPhase() == EAshenCombatPhase::Active))
		{
			return;
		}

		// A1: only show a flinch when the combat logic actually flinched us. Hits shrugged off by poise (or by
		// late-windup swing poise) must not visibly interrupt the enemy, or the visuals contradict the logic.
		if (CombatComponent && (CombatComponent->WasLastHitAbsorbedByPoise() || !CombatComponent->IsStaggered()))
		{
			return;
		}

		const bool bFromLeft = (HitInfo.AttackVector == EAshenAttackVector::SlashRight);
		UAnimSequence* Flinch = bFromLeft ? AnimHitFlinchLeft : AnimHitFlinchRight;
		if (!Flinch)
		{
			Flinch = AnimHitFlinchLeft;
		}
		FlinchTimer = 0.36f;
		AnimInst->PlayCombatAction(Flinch, 0.06f, 0.12f, false, 1.15f, true);
	}
}

void AAshenEnemyCharacter::MulticastPlayHitReaction_Implementation(EAshenHitOutcome Outcome, FVector_NetQuantizeNormal FromDir)
{
	if (bIsDefeated || KnockdownState != EAshenKnockdownState::Standing || !bUseEnemyAnimBP)
	{
		return;
	}
	UAshenEnemyAnimInstance* EnemyAnim = GetEnemy3PAnimInstance();
	if (!EnemyAnim)
	{
		return;
	}

	ClearAttackMotionWarpTarget();
	ActiveAttackMontage.Reset();

	if (Outcome == EAshenHitOutcome::GuardBroken)
	{
		EnemyAnim->PlayEnemyMontage(MontageGroggyStart, 1.0f, 0.f);
		return;
	}
	if (Outcome == EAshenHitOutcome::Parried)
	{
		EnemyAnim->PlayEnemyMontage(MontageParry, 1.0f, 0.f);
		return;
	}

	const FVector LocalFrom = GetActorTransform().InverseTransformVectorNoScale(FVector(FromDir));
	UAnimMontage* HitMontage = MontageHitFront;
	if (FMath::Abs(LocalFrom.X) >= FMath::Abs(LocalFrom.Y))
	{
		HitMontage = (LocalFrom.X >= 0.f) ? MontageHitFront : MontageHitBack;
	}
	else
	{
		HitMontage = (LocalFrom.Y >= 0.f) ? MontageHitRight : MontageHitLeft;
	}
	EnemyAnim->PlayEnemyMontage(HitMontage, 1.15f, 0.f);
}

void AAshenEnemyCharacter::TriggerLethalRagdoll(const FAshenMeleeHitInfo& HitInfo)
{
	if (bIsDefeated)
	{
		return;
	}
	bIsDefeated = true;
	KnockdownState = EAshenKnockdownState::Standing;
	KnockdownElapsed = 0.f;
	RecoveryElapsed = 0.f;

	if (AController* Ctrl = GetController())
	{
		Ctrl->StopMovement();
	}
	GetCharacterMovement()->DisableMovement();
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	const FVector KillImpulseDir = (HitInfo.SwingDirection.GetSafeNormal() + FVector(0.f, 0.f, 0.32f)).GetSafeNormal();

	if (GetMesh())
	{
		GetMesh()->bPauseAnims = false;
		GetMesh()->SetCollisionProfileName(TEXT("Ragdoll"));
		GetMesh()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		GetMesh()->SetAllBodiesSimulatePhysics(true);
		GetMesh()->SetSimulatePhysics(true);
		GetMesh()->WakeAllRigidBodies();

		const FName TargetBone = (GetMesh()->GetBoneIndex(TEXT("spine_02")) != INDEX_NONE) ? FName(TEXT("spine_02")) : NAME_None;
		GetMesh()->AddImpulse(KillImpulseDir * 520.f, TargetBone, true);
	}

	OnEnemyDefeated.Broadcast(this);
}

void AAshenEnemyCharacter::RespawnForNewDuel()
{
	bIsDefeated = false;
	bPlayingLocomotionWalk = false;
	KnockdownState = EAshenKnockdownState::Standing;
	KnockdownElapsed = 0.f;
	RecoveryElapsed = 0.f;
	FlinchTimer = 0.f;

	if (GetMesh())
	{
		GetMesh()->bPauseAnims = false;
		GetMesh()->SetSimulatePhysics(false);
		GetMesh()->SetAllBodiesSimulatePhysics(false);
		GetMesh()->ResetAllBodiesSimulatePhysics();
		GetMesh()->SetCollisionProfileName(TEXT("CharacterMesh"));
		GetMesh()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		GetMesh()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		GetMesh()->AttachToComponent(GetCapsuleComponent(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		GetMesh()->SetRelativeLocationAndRotation(FVector(0.f, 0.f, RoleMeshBaseZ), FRotator(0.f, RoleMeshBaseYaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
		GetMesh()->RecreatePhysicsState();
		GetMesh()->ResetAnimInstanceDynamics(ETeleportType::ResetPhysics);
	}

	if (WeaponMeshComp) { WeaponMeshComp->SetVisibility(true); }

	ClearAttackMotionWarpTarget();
	ActiveAttackMontage.Reset();
	ActiveMontageVector = EAshenAttackVector::None;

	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	SetActorTransform(InitialSpawnTransform, false, nullptr, ETeleportType::TeleportPhysics);
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->StopMovementImmediately();
		MoveComp->SetMovementMode(MOVE_Walking);
	}

	if (bHasWaveConfig)
	{
		ApplyStoredWaveConfig();
	}

	if (CombatComponent)
	{
		CombatComponent->ResetCombatState();
	}

	if (AAshenAIController* AI = Cast<AAshenAIController>(GetController()))
	{
		AI->OnDuelRespawned();
	}

	if (bUseEnemyAnimBP)
	{
		if (UAshenEnemyAnimInstance* EnemyAnim = GetEnemy3PAnimInstance())
		{
			EnemyAnim->StopEnemyMontages(0.f);
			EnemyAnim->SetRootMotionMode(IsTrainingDummy() ? ERootMotionMode::IgnoreRootMotion : ERootMotionMode::RootMotionFromMontagesOnly);
		}
	}
	else if (UAshenAnimInstance* AnimInst = EnsureLegacyMonsterAnimInstance())
	{
		AnimInst->ResetAnimState();
		AnimInst->SetLocomotionState(AnimIdleGuard, AnimWalkCombat, 0.f);
	}

	if (GetMesh())
	{
		GetMesh()->RefreshBoneTransforms(nullptr);
		GetMesh()->MarkRenderDynamicDataDirty();
	}
}
