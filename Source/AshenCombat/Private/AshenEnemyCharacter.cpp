// Copyright Ashen Spire. All Rights Reserved.

#include "AshenEnemyCharacter.h"
#include "AshenHeadAnimInstance.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "AshenAIController.h"
#include "AshenAnimInstance.h"
#include "AshenAttributeSet.h"
#include "AshenAudioSubsystem.h"
#include "AshenCharacter.h"
#include "AshenCombatAudioConfig.h"
#include "AshenCombatDirectorSubsystem.h"
#include "AshenCombatModule.h"
#include "AshenCombatVFXSubsystem.h"
#include "AshenEnemyAnimInstance.h"
#include "AshenEnemyVisualProfile.h"
#include "AshenEquipmentComponent.h"
#include "AshenFireballProjectile.h"
#include "AshenGameplayTags.h"
#include "AshenHUD.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "NiagaraSystem.h"
#include "GameFramework/PlayerController.h"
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
#include "Perception/AISense_Damage.h"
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
	GetCharacterMovement()->bUseControllerDesiredRotation = false; // AAshenAIController::FaceActorSmoothly keeps the enemy squared to its target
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
	LootComponent = CreateDefaultSubobject<UAshenLootComponent>(TEXT("LootComponent"));
	MotionWarpingComponent = CreateDefaultSubobject<UMotionWarpingComponent>(TEXT("MotionWarpingComponent"));

	AbilitySystemComponent = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AttributeSet = CreateDefaultSubobject<UAshenAttributeSet>(TEXT("AttributeSet"));
	CombatComponent = CreateDefaultSubobject<UAshenCombatComponent>(TEXT("CombatComponent"));

	AIControllerClass = AAshenAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
}

void AAshenEnemyCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AAshenEnemyCharacter, bIsDefeated);
	DOREPLIFETIME(AAshenEnemyCharacter, bAshDissolveStarted);
	DOREPLIFETIME(AAshenEnemyCharacter, SeveredZoneMask);
	DOREPLIFETIME(AAshenEnemyCharacter, bWeaponDropped);
	DOREPLIFETIME(AAshenEnemyCharacter, LastSeverEvent);
	DOREPLIFETIME(AAshenEnemyCharacter, WeaponVariantIndex);
	DOREPLIFETIME(AAshenEnemyCharacter, bIsFrenzied);
	DOREPLIFETIME(AAshenEnemyCharacter, FrenzyMoveSpeedMult);
	DOREPLIFETIME(AAshenEnemyCharacter, FrenzyAttackSpeedMult);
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
	SeverSeedCounter = 1337 + static_cast<int32>(GetUniqueID() * 2654435761u & 0x7FFFFFFFu);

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
		// Unconfigured baseline pool (overridden when ApplyArchetype / ApplyEnemyRole runs)
		AttributeSet->SetMaxHealth(150.f);
		AttributeSet->SetHealth(150.f);
		AttributeSet->SetHealthRegen(0.f);
		AttributeSet->SetMaxPosture(85.f);
		AttributeSet->SetPosture(85.f);
		AttributeSet->SetPostureRegen(10.f);
		AttributeSet->SetStrength(11.f);
		AttributeSet->SetDexterity(10.f);
	}

	const bool bHasVisualProfile = (ActiveArchetype && !ActiveArchetype->VisualProfile.IsNull()) || EnemyRole == EAshenEnemyRole::Goblin;
	if (!bHasVisualProfile)
	{
		LoadEnemyAssets();
	}
	SetupEnemyWeaponProfiles();

	if (CombatComponent)
	{
		CombatComponent->InitializeCombat(AbilitySystemComponent, AttributeSet);
		CombatComponent->OnCombatPhaseChanged.AddUObject(this, &AAshenEnemyCharacter::HandleCombatPhaseChanged);
		CombatComponent->OnReceivedHit.AddUObject(this, &AAshenEnemyCharacter::HandleReceivedHit);
	}

	if (ActiveArchetype)
	{
		ApplyStoredArchetype();
	}
	else
	{
		PopulateCorpseLoot();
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

	// Modern AnimBP enemies (humanoid Rival Climbers, Training Dummies, and any VisualProfile creature like Goblin)
	// derive phase timings from authored montage notifies and use CMC montage root motion + MotionWarping.
	// Legacy Floor-1 monsters (Ash Hound / Troll / Vault Guardian) keep their legacy lunge impulses until A4.
	const bool bUseModernMontageTimings = bUseEnemyAnimBP && (ActiveVisualProfile != nullptr || IsTrainingDummy() || EnemyRole == EAshenEnemyRole::RivalSwordsman || EnemyRole == EAshenEnemyRole::RivalPyromancer);
	auto ApplyMontageTimingsOrLegacy = [&](EAshenAttackVector Vec, FAshenAttackProfile& Prof, float MinReadableWindup, float LegacyWindup, float LegacyActive, float LegacyRecovery, float LegacyLunge)
	{
		if (bUseModernMontageTimings)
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

	const float WindupFloorBase = ActiveVisualProfile ? ActiveVisualProfile->MinReadableWindupSec : 0.46f;
	const float LightDmgBase    = ActiveVisualProfile ? ActiveVisualProfile->BaseLightDamage : 24.f;
	const float HeavyDmgBase    = ActiveVisualProfile ? ActiveVisualProfile->BaseHeavyDamage : 36.f;
	const float PostureDmgBase  = ActiveVisualProfile ? ActiveVisualProfile->BasePostureDamage : 26.f;
	const float ReachBase       = ActiveVisualProfile ? ActiveVisualProfile->WeaponReachCm : 175.f;
	const float SweepBase       = ActiveVisualProfile ? ActiveVisualProfile->WeaponSweepRadiusCm : 28.f;
	if (ActiveVisualProfile)
	{
		EnemyWeapon->WeaponDisplayName = FText::FromString(EnemyDisplayName + TEXT(" Weapon"));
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

	CombatComponent->SetUseMontageRootMotion(bUseModernMontageTimings && (!ActiveVisualProfile || ActiveVisualProfile->bUsesRootMotionMontages));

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
	if (!bIsRivalClimber && EquipmentComponent)
	{
		EquipmentComponent->TeardownEquipment();
	}

	ActiveVisualProfile = nullptr;
	ActiveGoreProfile = nullptr;
	ProfileAttackMontages.Reset();
	ProfileAttackMontageVariants.Reset();
	MontagePhaseTimingsByAsset.Reset();
	AttackMontageTimings.Reset();
	CachedFeralRoarSFX = nullptr;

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
	CacheAttackTimings(EAshenAttackVector::DashAttack, MontageDashAttack);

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
		const bool bArchetypeHelm = ActiveArchetype && ActiveArchetype->bShowHelm;
		CombatComponent->bHasMetalHelm = !IsTrainingDummy() && bArchetypeHelm;
		CombatComponent->bHasMetalArmor = !IsTrainingDummy() && bArchetypeHelm;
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

void AAshenEnemyCharacter::SetWeaponVariantIndex(int32 InVariantIndex)
{
	WeaponVariantIndex = FMath::Max(0, InVariantIndex);
	if (ActiveVisualProfile)
	{
		ApplyVisualProfileWeaponMesh();
	}
}

void AAshenEnemyCharacter::OnRep_WeaponVariantIndex()
{
	if (ActiveVisualProfile && !bWeaponDropped)
	{
		ApplyVisualProfileWeaponMesh();
	}
}

void AAshenEnemyCharacter::ApplyVisualProfileWeaponMesh()
{
	if (!WeaponMeshComp || !ActiveVisualProfile || !GetMesh())
	{
		return;
	}
	TSoftObjectPtr<UStaticMesh> ChosenWeaponPtr = ActiveVisualProfile->PrimaryWeaponMesh;
	if (WeaponVariantIndex > 0 && ActiveVisualProfile->AlternateWeaponMeshes.Num() > 0)
	{
		const int32 TotalSlots = 1 + ActiveVisualProfile->AlternateWeaponMeshes.Num();
		const int32 ModIdx = WeaponVariantIndex % TotalSlots;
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
			WeaponMeshComp->SetStaticMesh(nullptr);
			WeaponMeshComp->SetVisibility(false);
		}
		else if (!GetMesh()->DoesSocketExist(ActiveVisualProfile->WeaponSocketName))
		{
			UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::ApplyVisualProfileWeaponMesh: missing required socket '%s' on '%s'."),
				*ActiveVisualProfile->WeaponSocketName.ToString(), *GetNameSafe(GetMesh()->GetSkeletalMeshAsset()));
			WeaponMeshComp->SetStaticMesh(nullptr);
			WeaponMeshComp->SetVisibility(false);
		}
		else
		{
			WeaponMeshComp->SetStaticMesh(WMesh);
			WeaponMeshComp->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, ActiveVisualProfile->WeaponSocketName);
			WeaponMeshComp->SetRelativeLocation(FVector::ZeroVector);
			WeaponMeshComp->SetRelativeRotation(FRotator::ZeroRotator);
			WeaponMeshComp->SetRelativeScale3D(FVector(1.0f));
			WeaponMeshComp->SetVisibility(!bWeaponDropped);
		}
	}
	else
	{
		WeaponMeshComp->SetStaticMesh(nullptr);
		WeaponMeshComp->SetVisibility(false);
	}
}

bool AAshenEnemyCharacter::LoadVisualProfileAssets(const UAshenEnemyVisualProfile* Profile)
{
	bUseEnemyAnimBP = false;
	if (!bIsRivalClimber && EquipmentComponent)
	{
		EquipmentComponent->TeardownEquipment();
	}

	ActiveVisualProfile = nullptr;
	ActiveGoreProfile = nullptr;
	ProfileAttackMontages.Reset();
	LoadedVisualProfileMontages.Reset();
	ProfileAttackMontageVariants.Reset();
	MontagePhaseTimingsByAsset.Reset();
	AttackMontageTimings.Reset();
	CachedFeralRoarSFX = nullptr;

	if (!Profile || !GetMesh())
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::LoadVisualProfileAssets: null Profile or Mesh on '%s'."), *GetName());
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
	if (EquipmentComponent)
	{
		EquipmentComponent->TeardownEquipment();
	}

	// Hide MetaHuman-specific child visuals (non-MetaHuman single-mesh creatures)
	if (RivalHeadMeshComp)
	{
		RivalHeadMeshComp->SetLeaderPoseComponent(nullptr);
		RivalHeadMeshComp->SetSkeletalMeshAsset(nullptr);
		RivalHeadMeshComp->SetVisibility(false);
	}
	if (HeadAccessoryMeshComp)
	{
		HeadAccessoryMeshComp->SetVisibility(false);
	}

	if (GetCapsuleComponent())
	{
		GetCapsuleComponent()->SetCapsuleSize(Profile->CapsuleRadiusCm, Profile->CapsuleHalfHeightCm);
	}
	RoleMeshBaseZ = Profile->MeshZOffsetCm;
	RoleMeshBaseYaw = Profile->MeshYawDeg;
	GetMesh()->SetSkeletalMeshAsset(SkelMesh);
	GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, RoleMeshBaseZ));
	GetMesh()->SetRelativeRotation(FRotator(0.f, RoleMeshBaseYaw, 0.f));
	GetMesh()->SetRenderInMainPass(true);
	GetMesh()->SetCastShadow(true);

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
		const int32 NumMats = FMath::Max(1, GetMesh()->GetNumMaterials());
		for (int32 MatIdx = 0; MatIdx < NumMats; ++MatIdx)
		{
			GetMesh()->SetMaterial(MatIdx, OverrideMat);
		}
	}
	else
	{
		GetMesh()->EmptyOverrideMaterials();
	}

	if (GetMesh()->GetAnimClass() != AnimClass)
	{
		GetMesh()->SetAnimInstanceClass(AnimClass);
	}
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	if (UAshenEnemyAnimInstance* EnemyAnim = Cast<UAshenEnemyAnimInstance>(GetMesh()->GetAnimInstance()))
	{
		EnemyAnim->SetRootMotionMode((IsTrainingDummy() || !Profile->bUsesRootMotionMontages)
			? ERootMotionMode::IgnoreRootMotion
			: ERootMotionMode::RootMotionFromMontagesOnly);
	}

	// Clear legacy MetaHuman attack montages so a missing Goblin/creature montage can never fall back to a wrong skeleton (Rule 6)
	MontageSlashRight = nullptr;
	MontageHeavySlash = nullptr;
	MontageOverhead = nullptr;
	MontageThrust = nullptr;
	MontageDashAttack = nullptr;
	ProfileAttackMontages.Reset();
	LoadedVisualProfileMontages.Reset();
	ProfileAttackMontageVariants.Reset();
	MontagePhaseTimingsByAsset.Reset();
	AttackMontageTimings.Reset();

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
		ProfileAttackMontages.Add(Pair.Key, M);
		LoadedVisualProfileMontages.AddUnique(M);
		ProfileAttackMontageVariants.FindOrAdd(Pair.Key).Add(M);
		FAshenMontagePhaseTimings Timings;
		if (UAshenANS_AttackPhaseWindow::ExtractMontagePhaseTimings(M, Timings))
		{
			AttackMontageTimings.Add(Pair.Key, Timings);
			MontagePhaseTimingsByAsset.Add(M, Timings);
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
			LoadedVisualProfileMontages.AddUnique(VM);
			ProfileAttackMontageVariants.FindOrAdd(Pair.Key).AddUnique(VM);
			MontagePhaseTimingsByAsset.Add(VM, VarTimings);
		}
	}
	if (!bAllMontagesLoaded || ProfileAttackMontages.Num() == 0)
	{
		if (!bIsRivalClimber && EquipmentComponent)
	{
		EquipmentComponent->TeardownEquipment();
	}

	ActiveVisualProfile = nullptr;
		bUseEnemyAnimBP = false;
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
	MontageHitFront    = LoadOptionalReact(Profile->MontageHitFront,    TEXT("HitFront"));
	MontageHitBack     = LoadOptionalReact(Profile->MontageHitBack,     TEXT("HitBack"));
	MontageHitLeft     = LoadOptionalReact(Profile->MontageHitLeft,     TEXT("HitLeft"));
	MontageHitRight    = LoadOptionalReact(Profile->MontageHitRight,    TEXT("HitRight"));
	MontageParry       = LoadOptionalReact(Profile->MontageParry,       TEXT("Parry"));
	MontageGroggyStart = LoadOptionalReact(Profile->MontageGroggyStart, TEXT("GroggyStart"));
	MontageShout       = LoadOptionalReact(Profile->MontageShout,       TEXT("Shout"));
	MontageCastEmber   = LoadOptionalReact(Profile->MontageCastSpell,   TEXT("CastSpell"));
	MontageRally       = LoadOptionalReact(Profile->MontageRally,       TEXT("Rally"));
	CachedFeralRoarSFX = !Profile->FeralRoarSFX.IsNull() ? Profile->FeralRoarSFX.LoadSynchronous() : nullptr;

	if (CombatComponent)
	{
		CombatComponent->bHasMetalArmor = Profile->bHasMetalArmor;
		CombatComponent->bHasMetalHelm = Profile->bHasMetalHelm;
		CombatComponent->SetUseMontageRootMotion(Profile->bUsesRootMotionMontages);
	}

	ActiveVisualProfile = const_cast<UAshenEnemyVisualProfile*>(Profile);
	ApplyVisualProfileWeaponMesh();
	RefreshStaffEmberLight();
	if (!Profile->GoreProfile.IsNull())
	{
		UAshenGoreProfile* Gore = Profile->GoreProfile.LoadSynchronous();
		FString GoreErr;
		if (!Gore || !Gore->Validate(GoreErr))
		{
			UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::LoadVisualProfileAssets: GoreProfile '%s' failed to load/validate on '%s': %s"),
				*Profile->GoreProfile.ToString(), *GetNameSafe(Profile), *GoreErr);
			ActiveGoreProfile = nullptr;
		}
		else
		{
			ActiveGoreProfile = Gore;
			ActiveGoreProfile->PreloadGoreAssets();
		}
	}
	else
	{
		ActiveGoreProfile = nullptr;
	}
	bUseEnemyAnimBP = true;
	return true;
}

void AAshenEnemyCharacter::LoadRoleVisualAssets()
{
	RoleWindupSFX = nullptr;
	RoleImpactSFX = nullptr;
	if (PyroCastLight) { PyroCastLight->SetVisibility(false); PyroCastLight->SetIntensity(0.f); }

	// Data-driven VisualProfile path (Goblin and future A4 creatures — Rule 6: fail loud & never fall back to MetaHuman/John)
	auto HandleProfileLoadFailure = [&](const TCHAR* Reason)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::LoadRoleVisualAssets: %s — clearing mesh/anim instead of falling back to MetaHuman."), Reason);
		if (!bIsRivalClimber && EquipmentComponent)
	{
		EquipmentComponent->TeardownEquipment();
	}

	ActiveVisualProfile = nullptr;
		ProfileAttackMontages.Reset();
		AttackMontageTimings.Reset();
		bUseEnemyAnimBP = false;
		if (GetMesh())
		{
			GetMesh()->SetSkeletalMeshAsset(nullptr);
			GetMesh()->SetAnimInstanceClass(nullptr);
		}
		if (RivalHeadMeshComp)
		{
			RivalHeadMeshComp->SetVisibility(false);
		}
		if (WeaponMeshComp)
		{
			WeaponMeshComp->SetStaticMesh(nullptr);
			WeaponMeshComp->SetVisibility(false);
		}
	};
	if (ActiveArchetype && !ActiveArchetype->VisualProfile.IsNull())
	{
		UAshenEnemyVisualProfile* Profile = ActiveArchetype->VisualProfile.LoadSynchronous();
		if (!LoadVisualProfileAssets(Profile))
		{
			HandleProfileLoadFailure(TEXT("archetype VisualProfile failed to load"));
		}
		return;
	}
	if (EnemyRole == EAshenEnemyRole::Goblin)
	{
		UAshenEnemyVisualProfile* DefaultGoblinProfile = LoadObject<UAshenEnemyVisualProfile>(nullptr, UAshenEnemyVisualProfile::GoblinFloor1Path);
		if (!LoadVisualProfileAssets(DefaultGoblinProfile))
		{
			HandleProfileLoadFailure(TEXT("default Goblin VisualProfile failed to load"));
		}
		return;
	}

	if (!bIsRivalClimber && EquipmentComponent)
	{
		EquipmentComponent->TeardownEquipment();
	}

	ActiveVisualProfile = nullptr;
	ProfileAttackMontages.Reset();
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
	if (ActiveVisualProfile)
	{
		const TObjectPtr<UAnimMontage>* Found = ProfileAttackMontages.Find(Vector);
		return Found ? Found->Get() : nullptr;
	}
	switch (Vector)
	{
	case EAshenAttackVector::SlashRight: return MontageSlashRight;
	case EAshenAttackVector::SlashLeft:  return MontageHeavySlash;
	case EAshenAttackVector::Overhead:   return MontageOverhead;
	case EAshenAttackVector::Thrust:     return MontageThrust;
	case EAshenAttackVector::DashAttack: return MontageDashAttack;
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

void AAshenEnemyCharacter::StopFeralRoarMontage(float BlendOutSec)
{
	if (MontageShout)
	{
		if (UAshenEnemyAnimInstance* EnemyAnim = GetEnemy3PAnimInstance())
		{
			if (EnemyAnim->Montage_IsPlaying(MontageShout))
			{
				EnemyAnim->Montage_Stop(FMath::Max(0.f, BlendOutSec), MontageShout);
			}
		}
	}
}

void AAshenEnemyCharacter::ApplyPreAggroAmbientPose(int32 PoseSeed, int32 RoomSlotIndex)
{
	if (!bUseEnemyAnimBP || bIsDefeated || EnemyRole != EAshenEnemyRole::Goblin)
	{
		return;
	}
	// Never start an ambient idle/crouch loop if this goblin already aggroed during FinishSpawning/BeginPlay!
	if (const AAshenAIController* AI = Cast<AAshenAIController>(GetController()))
	{
		if (AI->HasAggroed())
		{
			return;
		}
	}
	UAshenEnemyAnimInstance* EnemyAnim = GetEnemy3PAnimInstance();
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

void AAshenEnemyCharacter::EnterAmbushCrouchPose(bool bDoorwayFlanker, int32 PoseSeed)
{
	if (!bUseEnemyAnimBP || bIsDefeated || EnemyRole != EAshenEnemyRole::Goblin || ActiveAmbientLoopMontage != nullptr)
	{
		return;
	}
	UAshenEnemyAnimInstance* EnemyAnim = GetEnemy3PAnimInstance();
	if (!EnemyAnim || EnemyAnim->IsAnyMontagePlaying())
	{
		return;
	}
	FRandomStream Rng(PoseSeed != 0 ? PoseSeed : static_cast<int32>(GetTypeHash(GetFName())));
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

void AAshenEnemyCharacter::ClearPreAggroAmbientPose(float BlendOutSec)
{
	if (UAnimMontage* Dyn = ActiveAmbientLoopMontage.Get())
	{
		if (UAshenEnemyAnimInstance* EnemyAnim = GetEnemy3PAnimInstance())
		{
			if (EnemyAnim->Montage_IsPlaying(Dyn))
			{
				EnemyAnim->Montage_Stop(FMath::Max(0.f, BlendOutSec), Dyn);
			}
		}
	}
	ActiveAmbientLoopMontage = nullptr;
}

int32 AAshenEnemyCharacter::GetLoadedAttackMontageVariantCount(EAshenAttackVector Vector) const
{
	if (const TArray<TObjectPtr<UAnimMontage>>* List = ProfileAttackMontageVariants.Find(Vector))
	{
		return List->Num();
	}
	return GetAttackMontageForVector(Vector) ? 1 : 0;
}

void AAshenEnemyCharacter::MulticastPlayFeralRoar_Implementation(bool bPlayMontage, int32 SoundSeed)
{
	if (bIsDefeated)
	{
		return;
	}
	if (bPlayMontage && !IsKnockedDown() && !IsCastingEmber() && CombatComponent && CombatComponent->GetPhase() == EAshenCombatPhase::Idle)
	{
		if (UAshenEnemyAnimInstance* EnemyAnim = GetEnemy3PAnimInstance())
		{
			if (MontageShout)
			{
				EnemyAnim->PlayEnemyMontage(MontageShout, 1.80f, 0.f);
			}
		}
	}
	if (CachedFeralRoarSFX)
	{
		if (UWorld* World = GetWorld())
		{
			if (UAshenAudioSubsystem* Audio = World->GetSubsystem<UAshenAudioSubsystem>())
			{
				const float PMin = ActiveVisualProfile ? ActiveVisualProfile->FeralRoarPitchMin : 1.28f;
				const float PMax = ActiveVisualProfile ? ActiveVisualProfile->FeralRoarPitchMax : 1.48f;
				Audio->PlaySpatialSoundDirect(CachedFeralRoarSFX, GetActorLocation() + FVector(0.f, 0.f, 65.f), 0.92f, PMin, PMax, SoundSeed);
			}
		}
	}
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
	const bool bIsDashAttack = (CombatComponent->GetCurrentAttack() == EAshenAttackVector::DashAttack);
	const bool bIsGoblin = (EnemyRole == EAshenEnemyRole::Goblin);
	// Humanoid DashAttack has 259cm Windup root motion; Goblins use grounded forward BeastPounce/Thrust lunges
	// capped to 155cm so opening gap-closers never teleport across the room.
	const float IdealStopDistCm = bIsDashAttack ? (bIsGoblin ? 120.f : 195.f) : 130.f;
	const FVector RawStopLoc = Target->GetActorLocation() - Dir * IdealStopDistCm;
	// Clamp total displacement across the ENTIRE Windup (relative to WindupStartLocation, not per-tick)
	FVector TotalDelta = RawStopLoc - WindupStartLocation;
	TotalDelta.Z = 0.f;
	const float MaxTotalWarpCm = bIsDashAttack ? (bIsGoblin ? 155.f : 360.f) : (bIsGoblin ? 155.f : 220.f);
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

void AAshenEnemyCharacter::ApplyArchetype(const UAshenEnemyArchetype* Archetype, int32 DifficultyTier)
{
	if (!Archetype)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::ApplyArchetype: null archetype on '%s' (no silent fallback)."), *GetName());
		return;
	}
	FString Err;
	if (!Archetype->Validate(Err))
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::ApplyArchetype: archetype '%s' on '%s' failed Validate(): %s"),
			*GetNameSafe(Archetype), *GetName(), *Err);
		return;
	}

	ActiveArchetype = const_cast<UAshenEnemyArchetype*>(Archetype);
	ActiveDifficultyTier = FMath::Clamp(DifficultyTier, 0, 5);
	EnemyRole = Archetype->EnemyRole;
	ApplyRoleIdentity(EnemyRole, ActiveDifficultyTier);

	if (!HasActorBegunPlay())
	{
		LoadRoleVisualAssets();
		return;
	}

	ApplyStoredArchetype();
	if (AAshenAIController* AI = Cast<AAshenAIController>(GetController()))
	{
		AI->ResetBrain();
	}
}

const UAshenEnemyArchetype* AAshenEnemyCharacter::ResolveBrainArchetype()
{
	if (ActiveArchetype)
	{
		return ActiveArchetype;
	}
	if (!BrainDefaultArchetype)
	{
		BrainDefaultArchetype = UAshenEnemyArchetype::LoadDefaultForRole(EnemyRole);
	}
	return BrainDefaultArchetype;
}

void AAshenEnemyCharacter::MulticastPlaySquadBark_Implementation(FName BarkRowName)
{
	if (BarkRowName.IsNone())
	{
		return;
	}
	const UDataTable* Table = UAshenCombatDirectorSubsystem::LoadSquadBarksTable();
	if (!Table)
	{
		return;
	}
	const FAshenSquadBarkRow* Row = Table->FindRow<FAshenSquadBarkRow>(BarkRowName, TEXT("MulticastPlaySquadBark"), false);
	if (!Row || Row->SubtitleText.IsEmpty())
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::MulticastPlaySquadBark: unknown or empty bark row '%s'."), *BarkRowName.ToString());
		return;
	}

	// Only play the shout gesture if idle so barks never interrupt live swings or Fireball casts.
	if (!bIsDefeated && !IsKnockedDown() && !IsCastingEmber() && CombatComponent && CombatComponent->GetPhase() == EAshenCombatPhase::Idle)
	{
		PlayBarkShoutMontage();
	}

	if (UWorld* World = GetWorld())
	{
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			if (AAshenHUD* HUD = Cast<AAshenHUD>(PC->GetHUD()))
			{
				HUD->PushSquadBarkSubtitle(EnemyDisplayName, Row->SubtitleText, Row->DisplayDurationSec);
			}
		}
	}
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

void AAshenEnemyCharacter::ApplyStoredArchetype()
{
	const UAshenEnemyArchetype* Arch = ActiveArchetype;
	if (!Arch)
	{
		return;
	}
	const float TierScale = 1.0f + static_cast<float>(ActiveDifficultyTier) * 0.14f;
	EnemyDisplayName = Arch->DisplayName;

	// Apply archetype scale with foot-grounded Z adjustment relative to unscaled BaseSpawnTransform
	const float Scale = FMath::Clamp(Arch->MeshScale, 0.75f, 1.35f);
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
		AttributeSet->SetMaxHealth(Arch->MaxHealth * TierScale);
		AttributeSet->SetHealth(Arch->MaxHealth * TierScale);
		AttributeSet->SetHealthRegen(0.f);
		AttributeSet->SetMaxPosture(Arch->MaxPosture * TierScale);
		AttributeSet->SetPosture(Arch->MaxPosture * TierScale);
		AttributeSet->SetPostureRegen(Arch->PostureRegen);
		AttributeSet->SetMaxStamina(Arch->MaxStamina);
		AttributeSet->SetStamina(Arch->MaxStamina);
		AttributeSet->SetStrength(Arch->Strength);
		AttributeSet->SetDexterity(Arch->Dexterity);
	}
	DesiredMoveSpeed = Arch->ChaseSpeed;

	// Switch visual assets/rigs FIRST so bUseEnemyAnimBP reflects monster vs humanoid before SetupEnemyWeaponProfiles() runs!
	LoadRoleVisualAssets();
	SetupEnemyWeaponProfiles();
	if (CombatComponent)
	{
		CombatComponent->PostureBreakDurationOverride = Arch->PostureBreakDuration;
		CombatComponent->ConfigureTimingAndPoise(Arch->TellLeadSec, Arch->PoisePolicy.bFlinchesOnLight,
			Arch->PoisePolicy.MaxConsecutiveFlinches, Arch->PoisePolicy.FlinchWindowSec, Arch->PoisePolicy.PoiseSec);
		if (UWeaponDataAsset* Weapon = Cast<UWeaponDataAsset>(CombatComponent->EquippedWeapon))
		{
			// AttackSpeedScale shortens Active/Recovery only. Windup is scaled once (Dexterity) inside
			// UAshenCombatComponent::ComputeWindupDuration and floored by TellLeadSec, so the tell stays readable.
			const float SpeedScale = FMath::Clamp(Arch->AttackSpeedScale, 0.5f, 2.0f);
			const float DamageScale = Arch->DamageMultiplier * TierScale;
			auto ScaleProfile = [&](FAshenAttackProfile& Prof)
			{
				Prof.ActiveTime = FMath::Max(0.08f, Prof.ActiveTime / SpeedScale);
				Prof.RecoveryTime = FMath::Max(0.12f, Prof.RecoveryTime / SpeedScale);
				Prof.BaseDamage *= DamageScale;
				Prof.PostureDamage *= Arch->PostureDamageMultiplier;
			};
			ScaleProfile(Weapon->SlashLeftProfile);
			ScaleProfile(Weapon->SlashRightProfile);
			ScaleProfile(Weapon->ThrustProfile);
			ScaleProfile(Weapon->OverheadProfile);
			ScaleProfile(Weapon->DashAttackProfile);
		}
	}

	if (Arch->bUseArmorTint)
	{
		ApplyMaterialTintToMesh(GetMesh(), Arch->ArmorTint, Arch->TrimTint, true);
	}

	if (AAshenAIController* AI = Cast<AAshenAIController>(GetController()))
	{
		AI->SetRequireLineOfSightToAggro(bUseDungeonLOSAggro);
	}

	PopulateCorpseLoot();
}

void AAshenEnemyCharacter::ApplyEnemyRole(EAshenEnemyRole InRole, int32 DifficultyTier, bool bDungeonLOSAggro)
{
	bUseDungeonLOSAggro = bDungeonLOSAggro;
	EnemyRole = InRole;
	UAshenEnemyArchetype* Arch = UAshenEnemyArchetype::LoadDefaultForRole(InRole);
	if (!Arch)
	{
		return; // LoadDefaultForRole already logged the missing/invalid DataAsset (Rule 6).
	}
	ApplyArchetype(Arch, DifficultyTier);
}

void AAshenEnemyCharacter::ApplyRoleIdentity(EAshenEnemyRole InRole, int32 DifficultyTier)
{
	// Rig-family identity constants that are not AI/stat config (knockdown physics, soul-shard rewards, rival class).
	switch (InRole)
	{
	case EAshenEnemyRole::PackSwarmer:
		KnockdownResistanceThreshold = 230.f;
		bHyperArmorAttacks = false;
		bIsRivalClimber = false;
		RivalClassShardId = NAME_None;
		RivalClassDisplayName = TEXT("");
		AshShardReward = 15 + DifficultyTier * 5;
		break;

	case EAshenEnemyRole::HeavyBrute:
		KnockdownResistanceThreshold = 820.f;
		bHyperArmorAttacks = true;
		bIsRivalClimber = false;
		RivalClassShardId = NAME_None;
		RivalClassDisplayName = TEXT("");
		AshShardReward = 45 + DifficultyTier * 10;
		break;

	case EAshenEnemyRole::DungeonMiniBoss:
		KnockdownResistanceThreshold = 940.f;
		bHyperArmorAttacks = true;
		bIsRivalClimber = false;
		RivalClassShardId = NAME_None;
		RivalClassDisplayName = TEXT("");
		AshShardReward = 130 + DifficultyTier * 25;
		break;

	case EAshenEnemyRole::RivalPyromancer:
		KnockdownResistanceThreshold = 380.f;
		bHyperArmorAttacks = false;
		bIsRivalClimber = true;
		RivalClassShardId = TEXT("Pyromancer");
		RivalClassDisplayName = TEXT("PYROMANCER");
		AshShardReward = 35 + DifficultyTier * 8;
		break;

	case EAshenEnemyRole::Goblin:
		NaturalWalkSpeedCmS = 185.f;
		KnockdownResistanceThreshold = 220.f;
		bHyperArmorAttacks = false;
		bIsRivalClimber = false;
		RivalClassShardId = NAME_None;
		RivalClassDisplayName = TEXT("");
		AshShardReward = 14 + DifficultyTier * 4;
		break;

	case EAshenEnemyRole::RivalSwordsman:
		NaturalWalkSpeedCmS = 148.f;
		KnockdownResistanceThreshold = 460.f;
		bHyperArmorAttacks = false;
		bIsRivalClimber = true;
		RivalClassShardId = TEXT("Knight");
		RivalClassDisplayName = TEXT("KNIGHT");
		AshShardReward = 32 + DifficultyTier * 8;
		break;

	default:
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::ApplyRoleIdentity: unhandled EAshenEnemyRole %d on '%s' (no silent Rival fallback)."),
			static_cast<int32>(InRole), *GetName());
		bIsRivalClimber = false;
		RivalClassShardId = NAME_None;
		RivalClassDisplayName = TEXT("");
		break;
	}
}

void AAshenEnemyCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (bIsDefeated)
	{
		TickDefeatedCorpse(DeltaTime);
		return;
	}
	if (!CombatComponent || !GetMesh())
	{
		return;
	}

	TickBleedOut(DeltaTime);
	if (bIsDefeated)
	{
		return;
	}

	if (KnockdownState != EAshenKnockdownState::Standing)
	{
		TickKnockdownRagdoll(DeltaTime);
		return;
	}

	// Self-healing guard: never let a pre-aggro/ambush ambient loop override live combat locomotion!
	if (ActiveAmbientLoopMontage != nullptr)
	{
		const AAshenAIController* AI = Cast<AAshenAIController>(GetController());
		const bool bHoldingAmbush = AI && AI->GetCombatContext().bInChokeAmbush;
		const bool bMoving = GetVelocity().Size2D() > 15.f;
		const bool bAggroedNotAmbushing = AI && AI->HasAggroed() && !bHoldingAmbush;
		if (bMoving || bAggroedNotAmbushing)
		{
			ClearPreAggroAmbientPose(0.16f);
		}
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

	if (HasAuthority() && bIsFrenzied)
	{
		FrenzyRemainingSec = FMath::Max(0.f, FrenzyRemainingSec - DeltaTime);
		if (FrenzyRemainingSec <= 0.f)
		{
			bIsFrenzied = false;
			FrenzyMoveSpeedMult = 1.f;
			FrenzyAttackSpeedMult = 1.f;
			OnRep_IsFrenzied();
		}
	}

	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		if (EmberCastRemaining > 0.f)
		{
			// Planted casting stance: zero locomotion speed and planar slide while channeling a spell.
			Move->MaxWalkSpeed = 0.f;
			if (Move->Velocity.SizeSquared2D() > 1.f)
			{
				Move->Velocity.X = 0.f;
				Move->Velocity.Y = 0.f;
			}
		}
		else
		{
			const float BaseSpeed = CombatComponent->IsChilled() ? (DesiredMoveSpeed * 0.60f) : DesiredMoveSpeed;
			const float TargetSpeed = BaseSpeed * GetFrenzyMoveSpeedMultiplier();
			Move->MaxWalkSpeed = FMath::FInterpTo(Move->MaxWalkSpeed, TargetSpeed, DeltaTime, 10.f);
		}
	}

	if (!bUseEnemyAnimBP)
	{
		if (UAshenAnimInstance* AnimInst = EnsureLegacyMonsterAnimInstance())
		{
			// Legacy monster locomotion (manual AddActorWorldOffset root motion deleted in A2)
			AnimInst->ConsumeRootMotionDelta();

			const float Speed2D = GetVelocity().Size2D();
			const float MaxSpd = GetCharacterMovement() ? FMath::Max(100.f, GetCharacterMovement()->MaxWalkSpeed) : DesiredMoveSpeed;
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

void AAshenEnemyCharacter::RefreshStaffEmberLight()
{
	if (!PyroCastLight)
	{
		return;
	}
	if (ActiveVisualProfile && ActiveVisualProfile->bHasStaffTipEmberLight && WeaponMeshComp)
	{
		PyroCastLight->AttachToComponent(WeaponMeshComp, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		PyroCastLight->SetRelativeLocation(FVector(0.f, 0.f, ActiveVisualProfile->StaffTipOffsetCm));
		PyroCastLight->SetLightColor(FLinearColor(0.70f, 0.34f, 1.0f));
		PyroCastLight->SetAttenuationRadius(240.f);
		const bool bStaffLit = !bIsDefeated && !bWeaponDropped && !bWeaponArmSevered && WeaponMeshComp->IsVisible();
		PyroCastLight->SetVisibility(bStaffLit);
		PyroCastLight->SetIntensity(bStaffLit ? 14.f : 0.f);
	}
	else if (GetMesh() && GetMesh()->DoesSocketExist(TEXT("hand_l")))
	{
		PyroCastLight->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("hand_l"));
		PyroCastLight->SetRelativeLocation(FVector::ZeroVector);
		PyroCastLight->SetVisibility(false);
		PyroCastLight->SetIntensity(0.f);
	}
	else
	{
		PyroCastLight->SetVisibility(false);
		PyroCastLight->SetIntensity(0.f);
	}
}

void AAshenEnemyCharacter::OnRep_IsFrenzied()
{
	// Subtle warm ember sheen pulse on frenzied Goblin allies; restores archetype tint cleanly on expiry.
	if (GetMesh() && EnemyRole == EAshenEnemyRole::Goblin && !bIsDefeated)
	{
		if (bIsFrenzied)
		{
			ApplyMaterialTintToMesh(GetMesh(), FLinearColor(1.18f, 0.72f, 0.56f, 1.f), FLinearColor(1.15f, 0.65f, 0.45f, 1.f), true);
		}
		else if (ActiveArchetype && ActiveArchetype->bUseArmorTint)
		{
			ApplyMaterialTintToMesh(GetMesh(), ActiveArchetype->ArmorTint, ActiveArchetype->TrimTint, true);
		}
		else
		{
			ApplyMaterialTintToMesh(GetMesh(), FLinearColor::White, FLinearColor::White, false);
		}
	}
}

bool AAshenEnemyCharacter::HasRallyableAlliesInRadius(float RadiusCm, int32 MinCount) const
{
	UWorld* World = GetWorld();
	if (!World || MinCount <= 0)
	{
		return false;
	}
	int32 Found = 0;
	const float RadiusSq = FMath::Square(FMath::Max(100.f, RadiusCm));
	const FVector MyLoc = GetActorLocation();
	for (TActorIterator<AAshenEnemyCharacter> It(World); It; ++It)
	{
		const AAshenEnemyCharacter* Ally = *It;
		if (!Ally || Ally == this || Ally->IsDefeated() || Ally->IsTrainingDummy() || Ally->IsFrenzied())
		{
			continue;
		}
		if (Ally->GetEnemyRole() == EnemyRole && FVector::DistSquared(MyLoc, Ally->GetActorLocation()) <= RadiusSq)
		{
			if (++Found >= MinCount)
			{
				return true;
			}
		}
	}
	return false;
}

void AAshenEnemyCharacter::ApplyPackFrenzyBuff(float DurationSec, float MoveSpeedMult, float AttackSpeedMult)
{
	if (!HasAuthority() || bIsDefeated || DurationSec <= 0.f)
	{
		return;
	}
	bIsFrenzied = true;
	FrenzyRemainingSec = FMath::Max(FrenzyRemainingSec, DurationSec);
	FrenzyMoveSpeedMult = FMath::Clamp(MoveSpeedMult, 1.f, 2.f);
	FrenzyAttackSpeedMult = FMath::Clamp(AttackSpeedMult, 1.f, 2.f);
	OnRep_IsFrenzied();
}

int32 AAshenEnemyCharacter::TriggerPackRallyBuff(float RadiusCm, float DurationSec, float MoveSpeedMult, float AttackSpeedMult)
{
	if (!HasAuthority() || bIsDefeated)
	{
		return 0;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return 0;
	}
	int32 BuffedCount = 0;
	const float RadiusSq = FMath::Square(FMath::Max(100.f, RadiusCm));
	const FVector MyLoc = GetActorLocation();
	for (TActorIterator<AAshenEnemyCharacter> It(World); It; ++It)
	{
		AAshenEnemyCharacter* Ally = *It;
		if (!Ally || Ally == this || Ally->IsDefeated() || Ally->IsTrainingDummy())
		{
			continue;
		}
		if (Ally->GetEnemyRole() != EnemyRole)
		{
			continue;
		}
		if (FVector::DistSquared(MyLoc, Ally->GetActorLocation()) <= RadiusSq)
		{
			Ally->ApplyPackFrenzyBuff(DurationSec, MoveSpeedMult, AttackSpeedMult);
			BuffedCount++;
		}
	}
	return BuffedCount;
}

bool AAshenEnemyCharacter::TriggerRivalEmberCast(AActor* TargetActor, float ExtraWindupSec, FGameplayTag SpellTag)
{
	const bool bAllowedCaster = (EnemyRole == EAshenEnemyRole::RivalPyromancer)
		|| (ActiveArchetype && ActiveArchetype->bIsRangedCaster);
	if (bIsDefeated || IsKnockedDown() || EmberCastRemaining > 0.f || !TargetActor || !bAllowedCaster)
	{
		return false;
	}
	if (bWeaponArmSevered || bWeaponDropped || !CombatComponent || CombatComponent->IsDisarmed() || CombatComponent->GetPhase() != EAshenCombatPhase::Idle)
	{
		return false;
	}

	const FGameplayTag ResolvedSpell = SpellTag.IsValid() ? SpellTag : AshenGameplayTags::Skill_Elementalist_Fireball;
	const bool bIsRally = (ResolvedSpell == AshenGameplayTags::Skill_Goblin_ShamanRally);
	UAnimMontage* ChosenMontage = bIsRally ? MontageRally.Get() : MontageCastEmber.Get();
	if (ActiveVisualProfile && !ChosenMontage)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::TriggerRivalEmberCast: missing required %s montage on VisualProfile '%s' (fail-closed Rule 6)."),
			bIsRally ? TEXT("MontageRally") : TEXT("MontageCastSpell"), *GetNameSafe(ActiveVisualProfile));
		return false;
	}

	ClearPreAggroAmbientPose(0.12f);
	EmberCastTarget = TargetActor;
	const float BaseDur = bIsRally
		? 1.35f
		: (ActiveVisualProfile ? ActiveVisualProfile->CastDurationSec : 1.18f);
	const float BaseRelease = bIsRally
		? 0.58f
		: (ActiveVisualProfile ? ActiveVisualProfile->CastReleaseTimeSec : 0.62f);
	ActiveCastDurationSec = BaseDur + FMath::Max(0.f, ExtraWindupSec);
	ActiveCastReleaseRemainingSec = FMath::Max(0.15f, ActiveCastDurationSec - (BaseRelease + FMath::Max(0.f, ExtraWindupSec)));
	EmberCastRemaining = ActiveCastDurationSec;
	bEmberProjectileLaunched = false;
	ActiveEmberSpellTag = ResolvedSpell;
	ActiveCastMontage = ChosenMontage;

	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->StopMovementImmediately();
		Move->MaxWalkSpeed = 0.f;
	}

	if (PyroCastLight)
	{
		const bool bStaffCaster = (ActiveVisualProfile && ActiveVisualProfile->bHasStaffTipEmberLight);
		if (bStaffCaster)
		{
			PyroCastLight->SetLightColor(bIsRally ? FLinearColor(0.76f, 0.36f, 1.0f) : FLinearColor(1.0f, 0.38f, 0.12f));
		}
		PyroCastLight->SetVisibility(true);
		PyroCastLight->SetIntensity(bStaffCaster ? (bIsRally ? 65.f : 52.f) : (bIsRally ? 190.f : 140.f));
	}
	if (UAshenEnemyAnimInstance* EnemyAnim = GetEnemy3PAnimInstance())
	{
		if (ChosenMontage)
		{
			// Preserve Rival Pyromancer's exact 1.0x AM_Enemy3P_Cast_Ember timing; only VisualProfile casters use brisker play-rates.
			const float CastPlayRate = ActiveVisualProfile ? (bIsRally ? 1.35f : 1.25f) : 1.0f;
			EnemyAnim->PlayEnemyMontage(ChosenMontage, CastPlayRate, 0.f);
		}
	}
	if (bIsRally && HasAuthority())
	{
		int32 SoundSeed = 1337;
		if (AAshenAIController* AI = Cast<AAshenAIController>(GetController()))
		{
			SoundSeed = AI->GetAIRng().RandRange(1, 999999);
		}
		MulticastPlayFeralRoar(/*bPlayMontage=*/false, SoundSeed);
	}
	return true;
}

void AAshenEnemyCharacter::TickEmberCast(float DeltaTime)
{
	if (bWeaponArmSevered || bWeaponDropped || (CombatComponent && CombatComponent->IsDisarmed()))
	{
		EmberCastRemaining = 0.f;
		bEmberProjectileLaunched = true;
		RefreshStaffEmberLight();
		if (UAshenEnemyAnimInstance* EnemyAnim = GetEnemy3PAnimInstance())
		{
			if (UAnimMontage* PlayingCast = ActiveCastMontage.Get())
			{
				if (EnemyAnim->Montage_IsPlaying(PlayingCast))
				{
					EnemyAnim->StopEnemyMontages(0.15f);
				}
			}
		}
		ActiveCastMontage.Reset();
		return;
	}

	EmberCastRemaining = FMath::Max(0.f, EmberCastRemaining - DeltaTime);
	const bool bIsRally = (ActiveEmberSpellTag == AshenGameplayTags::Skill_Goblin_ShamanRally);
	const bool bStaffIdleGlow = (ActiveVisualProfile && ActiveVisualProfile->bHasStaffTipEmberLight && !bWeaponDropped && !bWeaponArmSevered);
	if (PyroCastLight)
	{
		const float PulseBase = bStaffIdleGlow ? (bIsRally ? 58.f : 46.f) : (bIsRally ? 175.f : 110.f);
		const float PulseAmp  = bStaffIdleGlow ? 16.f : 55.f;
		const float Pulse = bEmberProjectileLaunched
			? (bStaffIdleGlow ? 14.f : 0.f)
			: (PulseBase + PulseAmp * FMath::Sin(EmberCastRemaining * 22.f));
		PyroCastLight->SetIntensity(Pulse);
	}

	if (!bEmberProjectileLaunched && EmberCastRemaining <= ActiveCastReleaseRemainingSec)
	{
		bEmberProjectileLaunched = true;
		if (bIsRally)
		{
			const float Radius = ActiveArchetype ? ActiveArchetype->RallyRadiusCm : 900.f;
			const float Dur    = ActiveArchetype ? ActiveArchetype->RallyDurationSec : 6.0f;
			const float MoveM  = ActiveArchetype ? ActiveArchetype->RallyMoveSpeedMultiplier : 1.22f;
			const float AtkM   = ActiveArchetype ? ActiveArchetype->RallyAttackSpeedMultiplier : 1.18f;
			TriggerPackRallyBuff(Radius, Dur, MoveM, AtkM);
		}
		else if (UWorld* World = GetWorld())
		{
			FVector MuzzleLoc = FVector::ZeroVector;
			bool bHaveValidMuzzle = false;
			if (ActiveVisualProfile && ActiveVisualProfile->bHasStaffTipEmberLight)
			{
				if (WeaponMeshComp && WeaponMeshComp->IsVisible())
				{
					MuzzleLoc = WeaponMeshComp->GetComponentTransform().TransformPosition(FVector(0.f, 0.f, ActiveVisualProfile->StaffTipOffsetCm));
					bHaveValidMuzzle = true;
				}
				else
				{
					UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::TickEmberCast: staff caster '%s' missing visible WeaponMeshComp for muzzle (Rule 6)."), *GetName());
				}
			}
			else if (GetMesh() && GetMesh()->GetBoneIndex(TEXT("hand_l")) != INDEX_NONE)
			{
				MuzzleLoc = GetMesh()->GetBoneLocation(TEXT("hand_l")) + GetActorForwardVector() * 48.f;
				bHaveValidMuzzle = true;
			}
			else
			{
				UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::TickEmberCast: caster '%s' missing required 'hand_l' bone for muzzle (Rule 6)."), *GetName());
			}

			if (bHaveValidMuzzle)
			{
				FVector AimDir = GetActorForwardVector();
				if (const AActor* Tgt = EmberCastTarget.Get())
				{
					const FVector TargetChest = Tgt->GetActorLocation() + FVector(0.f, 0.f, 22.f);
					AimDir = (TargetChest - MuzzleLoc).GetSafeNormal();
				}

				// Deterministic server-seeded reckless spread (Rule 11 — never FMath::Rand)
				const float SpreadDeg = ActiveArchetype ? ActiveArchetype->RangedSpreadDeg : 0.f;
				if (SpreadDeg > KINDA_SMALL_NUMBER)
				{
					float YawJitter = 0.f;
					float PitchJitter = 0.f;
					if (AAshenAIController* AI = Cast<AAshenAIController>(GetController()))
					{
						YawJitter   = AI->GetAIRng().FRandRange(-SpreadDeg, SpreadDeg);
						PitchJitter = AI->GetAIRng().FRandRange(-SpreadDeg * 0.45f, SpreadDeg * 0.45f);
					}
					AimDir = (AimDir.Rotation() + FRotator(PitchJitter, YawJitter, 0.f)).Vector().GetSafeNormal();
				}

				FActorSpawnParameters Params;
				Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				if (AAshenFireballProjectile* Bolt = World->SpawnActor<AAshenFireballProjectile>(AAshenFireballProjectile::StaticClass(), MuzzleLoc, AimDir.Rotation(), Params))
				{
					const bool bSingleTargetBolt = (ActiveEmberSpellTag == AshenGameplayTags::Skill_Elementalist_FireBolt);
					if (bSingleTargetBolt)
					{
						// Precision single-target Fire Bolt: zero AoE splash so allies engaged in melee are safe (friendly fire still applies on direct hit).
						Bolt->SetActorScale3D(FVector(0.36f));
						Bolt->InitializeFireball(this, AimDir, 13.f, 10.f, 0.f, 95.f, TSoftObjectPtr<USoundBase>());
					}
					else
					{
						const float SplashDmg     = ActiveArchetype ? ActiveArchetype->RangedSplashDamage : 18.f;
						const float SplashPosture = ActiveArchetype ? ActiveArchetype->RangedSplashPostureDamage : 20.f;
						const float SplashRadius  = ActiveArchetype ? ActiveArchetype->RangedSplashRadiusCm : 165.f;
						const float SplashForce   = ActiveArchetype ? ActiveArchetype->RangedSplashKnockdownForce : 210.f;
						Bolt->SetActorScale3D(FVector(0.68f));
						Bolt->InitializeFireball(this, AimDir, SplashDmg, SplashPosture, SplashRadius, SplashForce, TSoftObjectPtr<USoundBase>());
					}
				}
			}
		}
	}

	if (EmberCastRemaining <= 0.f)
	{
		RefreshStaffEmberLight();
		// Cleanly blend out the cast/rally montage tail so the caster never glides while finishing hand gestures.
		if (UAshenEnemyAnimInstance* EnemyAnim = GetEnemy3PAnimInstance())
		{
			UAnimMontage* PlayingCast = ActiveCastMontage.Get();
			if (!PlayingCast) { PlayingCast = MontageCastEmber; }
			if (PlayingCast && EnemyAnim->Montage_IsPlaying(PlayingCast))
			{
				EnemyAnim->StopEnemyMontages(0.28f);
			}
		}
		ActiveCastMontage.Reset();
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
		ClearPreAggroAmbientPose(0.14f);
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
			if (const TArray<TObjectPtr<UAnimMontage>>* Variants = ProfileAttackMontageVariants.Find(AttackVector))
			{
				if (Variants->Num() > 1)
				{
					// Deterministic across server & all co-op clients via replicated AttackSwingIndex + WeaponVariantIndex.
					const uint32 SwingSeed = static_cast<uint32>(CombatComponent->GetReplicatedAttackSwingIndex())
						+ static_cast<uint32>(FMath::Max(0, WeaponVariantIndex));
					const int32 PickIdx = static_cast<int32>(SwingSeed % static_cast<uint32>(Variants->Num()));
					if (UAnimMontage* Picked = (*Variants)[PickIdx].Get())
					{
						Montage = Picked;
						if (const FAshenMontagePhaseTimings* VarTimings = MontagePhaseTimingsByAsset.Find(Picked))
						{
							Timings = VarTimings;
						}
					}
				}
			}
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
			const FAshenMontagePhaseTimings* Timings = Montage ? MontagePhaseTimingsByAsset.Find(Montage) : nullptr;
			if (!Timings) { Timings = GetAttackMontageTimings(ActiveMontageVector); }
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
			const FAshenMontagePhaseTimings* Timings = Montage ? MontagePhaseTimingsByAsset.Find(Montage) : nullptr;
			if (!Timings) { Timings = GetAttackMontageTimings(ActiveMontageVector); }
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
			else
			{
				// Flinch / Block-Push / Kick stagger: let MulticastPlayHitReaction crossfade cleanly into directional recoil.
				// Only stop an active root-motion attack montage here if this enemy has NO hit-react montage configured
				// so a mid-pounce enemy without hit-react assets can never ignore a grounded push slide.
				if (!MontageHitFront && !MontageHitBack && !MontageHitLeft && !MontageHitRight)
				{
					UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter(%s): Entered Staggered with no hit-react montages configured; stopping attack montage."), *GetName());
					EnemyAnim->StopEnemyMontages(0.08f);
				}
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
		case EAshenAttackVector::DashAttack:
			UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter: DashAttack requested on legacy non-AnimBP monster '%s' (no DashAttack sequence; no silent fallback)."), *GetName());
			break;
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
			if (UAshenAudioSubsystem* AudioSub = GetWorld() ? GetWorld()->GetSubsystem<UAshenAudioSubsystem>() : nullptr)
			{
				AudioSub->PlaySpatialSoundDirect(RoleWindupSFX, GetActorLocation() + FVector(0.f, 0.f, 40.f), 0.92f, 0.95f, 1.05f);
			}
		}
	}
	else if (NewPhase == EAshenCombatPhase::Active)
	{
		if (RoleImpactSFX && (EnemyRole == EAshenEnemyRole::PackSwarmer || AttackVector == EAshenAttackVector::Overhead))
		{
			if (UAshenAudioSubsystem* AudioSub = GetWorld() ? GetWorld()->GetSubsystem<UAshenAudioSubsystem>() : nullptr)
			{
				AudioSub->PlaySpatialSoundDirect(RoleImpactSFX, GetActorLocation() + GetActorForwardVector() * 80.f, 0.85f, 0.95f, 1.05f);
			}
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
		GetMesh()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		GetMesh()->SetAllBodiesSimulatePhysics(true);
		GetMesh()->SetSimulatePhysics(true);
		GetMesh()->WakeAllRigidBodies();
		ReapplyHiddenSeveredBones();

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
	if (bIsDefeated || bLegSeveredDowned || KnockdownState != EAshenKnockdownState::Ragdolling)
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
	ClearPreAggroAmbientPose(0.10f);
	StopFeralRoarMontage(0.08f);

	// Taking any hit alerts this enemy (AI Damage sense + direct aggro) and nearby dungeon pack allies immediately
	if (AAshenAIController* AI = Cast<AAshenAIController>(GetController()))
	{
		AI->AlertAggro(true, HitInfo.Attacker, /*bFromDamage=*/true);
		if (Outcome == EAshenHitOutcome::Blocked)
		{
			AI->NotifyBlockedHit();
		}
	}
	if (HitInfo.Attacker && GetWorld())
	{
		UAISense_Damage::ReportDamageEvent(GetWorld(), this, HitInfo.Attacker, FMath::Max(0.f, HitInfo.BaseDamage),
			HitInfo.Attacker->GetActorLocation(), GetActorLocation());
	}

	if (Outcome == EAshenHitOutcome::LethalHit)
	{
		TryEvaluateAndApplyDismemberment(HitInfo, Outcome);
		TriggerLethalRagdoll(HitInfo);
		return;
	}

	// Live survivable dismemberment check (head = instant kill, right arm = weapon drop + disarm + bleed,
	// left arm = stagger + bleed, leg = downed bleed-out ragdoll).
	if (TryEvaluateAndApplyDismemberment(HitInfo, Outcome))
	{
		if (bIsDefeated || bLegSeveredDowned)
		{
			return;
		}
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
			const bool bIsShove = (HitInfo.AttackVector == EAshenAttackVector::Push || HitInfo.AttackVector == EAshenAttackVector::Kick);
			FlinchTimer = bIsShove ? 1.12f : 0.36f;
			// Slow directional hit-react montage on Push/Kick shove so the semi-stagger fills the full ~1.12s Push -> Heavy Attack window.
			MulticastPlayHitReaction(Outcome, FromDir, bIsShove ? 0.52f : 0.95f);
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

void AAshenEnemyCharacter::MulticastPlayHitReaction_Implementation(EAshenHitOutcome Outcome, FVector_NetQuantizeNormal FromDir, float PlayRate)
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
	const float SafeRate = FMath::Clamp(PlayRate, 0.35f, 1.5f);
	EnemyAnim->PlayEnemyMontageWithBlend(HitMontage, SafeRate, 0.f, 0.06f, /*bUseInertialization=*/true);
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

	if (HasAuthority() && !bWeaponDropped)
	{
		DropHeldWeaponPhysically(KillImpulseDir * 210.f + FVector(0.f, 0.f, 90.f));
	}

	ApplyLethalRagdollPhysics(KillImpulseDir);

	// Auto-collect Monster Cores on death (never cluttering the corpse menu!) and dissolve empty bodies into ash.
	if (HasAuthority() && !IsTrainingDummy() && LootComponent)
	{
		TArray<FAshenLootItem> AutoCores;
		if (LootComponent->TakeMonsterCoresOnly(AutoCores) > 0)
		{
			AAshenCharacter* Recipient = Cast<AAshenCharacter>(HitInfo.Attacker);
			if (!Recipient && GetWorld())
			{
				float BestDistSq = FLT_MAX;
				for (TActorIterator<AAshenCharacter> It(GetWorld()); It; ++It)
				{
					AAshenCharacter* P = *It;
					if (P && P->GetCombatComponent() && !P->GetCombatComponent()->IsDead())
					{
						const float DistSq = FVector::DistSquared(P->GetActorLocation(), GetActorLocation());
						if (DistSq < BestDistSq)
						{
							BestDistSq = DistSq;
							Recipient = P;
						}
					}
				}
			}
			if (Recipient && Recipient->GetInventoryComponent())
			{
				Recipient->GetInventoryComponent()->AddLootItems(AutoCores);
				Recipient->ClientNotifyLootToast(FString::Printf(TEXT("AUTO-COLLECTED: %s"),
					*Recipient->GetInventoryComponent()->FormatPickupSummary(AutoCores)));
			}
		}

		// Empty corpses dissolve into ash after a brief ragdoll settle (1.5s); corpses with physical loot stay until opened & closed!
		if (!LootComponent->HasAnyLoot())
		{
			BeginAshDissolve(1.50f);
		}
	}

	// Evaluate pack morale & synchronous reinforcements BEFORE broadcasting OnEnemyDefeated so room-clear
	// listeners always observe incremented reinforcement counts before testing RemainingEnemies == 0.
	if (HasAuthority() && !IsTrainingDummy())
	{
		if (UWorld* World = GetWorld())
		{
			const AAshenAIController* DeadAI = Cast<AAshenAIController>(GetController());
			const FName MySquadId = DeadAI ? DeadAI->GetSquadId() : NAME_None;
			UAshenCombatDirectorSubsystem* Director = World->GetSubsystem<UAshenCombatDirectorSubsystem>();
			if (Director && !MySquadId.IsNone())
			{
				TArray<AAshenEnemyCharacter*, TInlineAllocator<8>> LivingAllies;
				for (TActorIterator<AAshenEnemyCharacter> It(World); It; ++It)
				{
					AAshenEnemyCharacter* Ally = *It;
					if (!Ally || Ally == this || Ally->IsDefeated() || Ally->IsTrainingDummy())
					{
						continue;
					}
					const AAshenAIController* AllyAI = Cast<AAshenAIController>(Ally->GetController());
					if (AllyAI && AllyAI->GetSquadId() == MySquadId)
					{
						LivingAllies.Add(Ally);
					}
				}

				if (LivingAllies.Num() > 0)
				{
					AAshenEnemyCharacter* Speaker = LivingAllies[0];
					float BestDistSq = FVector::DistSquared(Speaker->GetActorLocation(), GetActorLocation());
					for (int32 i = 1; i < LivingAllies.Num(); ++i)
					{
						const float DistSq = FVector::DistSquared(LivingAllies[i]->GetActorLocation(), GetActorLocation());
						if (DistSq < BestDistSq)
						{
							BestDistSq = DistSq;
							Speaker = LivingAllies[i];
						}
					}
					if (const UAshenEnemyArchetype* AllyArch = Speaker->ResolveBrainArchetype())
					{
						// Species gate: only human Rival Climber squads speak English DT_AshenSquadBarks lines.
						if (AllyArch->bUsesHumanSquadBarks)
						{
							const EAshenSquadEventKind DeathEvent = (LivingAllies.Num() == 1)
								? EAshenSquadEventKind::LastSurvivor
								: EAshenSquadEventKind::AllyFell;
							FName BarkRow;
							if (Director->TrySelectSquadBarkRow(MySquadId, DeathEvent, AllyArch->RoleTag, BarkRow, /*bBypassCooldown=*/true))
							{
								Speaker->MulticastPlaySquadBark(BarkRow);
							}
						}
					}
					// Deterministic seeded 50/50 pack morale break (evaluated once at <=50% survivors for morale-checked packs).
					Director->EvaluateSquadMoraleOnCasualty(MySquadId, HitInfo.Attacker, GetActorLocation());
				}
			}
		}
	}

	OnEnemyDefeated.Broadcast(this);
}

void AAshenEnemyCharacter::BeginAshDissolve(float DelaySec)
{
	if (!HasAuthority() || !bIsDefeated || bAshDissolveStarted || bAshDissolved)
	{
		return;
	}
	if (bAshDissolvePending && AshDissolveDelayRemaining <= FMath::Max(0.f, DelaySec))
	{
		return;
	}
	bAshDissolvePending = true;
	AshDissolveDelayRemaining = FMath::Max(0.f, DelaySec);
	SetActorTickEnabled(true);
	if (AshDissolveDelayRemaining <= KINDA_SMALL_NUMBER)
	{
		bAshDissolvePending = false;
		bAshDissolveStarted = true;
		OnRep_AshDissolveStarted();
	}
}

void AAshenEnemyCharacter::NotifyLootMenuOpened()
{
	if (!HasAuthority() || !bIsDefeated)
	{
		return;
	}
	ActiveLootViewers++;
	bWasLootMenuInspected = true;
}

void AAshenEnemyCharacter::NotifyLootMenuClosed()
{
	if (!HasAuthority() || !bIsDefeated)
	{
		return;
	}
	ActiveLootViewers = FMath::Max(0, ActiveLootViewers - 1);
	// Hayden (2026-12-08): A lootable corpse counts as looted once opened and closed -> dissolve into ash!
	if (ActiveLootViewers == 0 && bWasLootMenuInspected)
	{
		BeginAshDissolve(0.15f);
	}
}

void AAshenEnemyCharacter::OnRep_AshDissolveStarted()
{
	if (!bAshDissolveStarted || bAshDissolved)
	{
		return;
	}
	AshDissolveElapsed = 0.f;
	SetActorTickEnabled(true);
	ClearAllDismembermentVisuals();

	if (GetMesh())
	{
		// Freeze ragdoll pose right where it landed and immediately turn off Chaos physics BEFORE disabling collision!
		GetMesh()->bPauseAnims = true;
		GetMesh()->SetAllBodiesSimulatePhysics(false);
		GetMesh()->SetSimulatePhysics(false);
		GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		DissolveStartMeshScale = GetMesh()->GetRelativeScale3D();
		DissolveStartMeshRelLoc = GetMesh()->GetRelativeLocation();
		// Darken body to charred ash with subtle dying ember trim as it dissolves
		ApplyMaterialTintToMesh(GetMesh(), FLinearColor(0.05f, 0.048f, 0.045f, 1.f), FLinearColor(0.85f, 0.28f, 0.05f, 1.f), true);
	}
	if (WeaponMeshComp)
	{
		WeaponMeshComp->SetVisibility(false);
	}
	if (HeadAccessoryMeshComp)
	{
		HeadAccessoryMeshComp->SetVisibility(false);
	}
}

void AAshenEnemyCharacter::TickDefeatedCorpse(float DeltaTime)
{
	if (bAshDissolved)
	{
		return;
	}

	DefeatedAgeSec += DeltaTime;

	// Put waiting lootable ragdolls to sleep after settling (2.6s) so idle bodies cost ~0 physics CPU.
	if (!bAshDissolveStarted && !bRagdollPutToSleep && DefeatedAgeSec >= 2.6f)
	{
		bRagdollPutToSleep = true;
		if (GetMesh())
		{
			GetMesh()->PutAllRigidBodiesToSleep();
		}
	}

	if (HasAuthority() && bAshDissolvePending && !bAshDissolveStarted)
	{
		AshDissolveDelayRemaining -= DeltaTime;
		if (AshDissolveDelayRemaining <= 0.f)
		{
			bAshDissolvePending = false;
			bAshDissolveStarted = true;
			OnRep_AshDissolveStarted();
		}
		return;
	}

	if (bAshDissolveStarted)
	{
		static constexpr float DissolveDurationSec = 1.10f;
		AshDissolveElapsed += DeltaTime;
		const float Alpha = FMath::Clamp(AshDissolveElapsed / DissolveDurationSec, 0.f, 1.f);
		if (GetMesh())
		{
			const float ScaleFactor = FMath::Lerp(1.0f, 0.04f, Alpha * Alpha);
			GetMesh()->SetRelativeScale3D(DissolveStartMeshScale * ScaleFactor);
			GetMesh()->AddWorldOffset(FVector(0.f, 0.f, -20.f * DeltaTime));
		}
		if (Alpha >= 1.0f)
		{
			bAshDissolved = true;
			SetActorHiddenInGame(true);
			SetActorTickEnabled(false);
			if (HasAuthority() && AssignedRoomIndex != INDEX_NONE && !IsTrainingDummy())
			{
				Destroy();
			}
		}
	}
}

void AAshenEnemyCharacter::RespawnForNewDuel()
{
	bIsDefeated = false;
	bAshDissolvePending = false;
	bAshDissolveStarted = false;
	bAshDissolved = false;
	bRagdollPutToSleep = false;
	bWasLootMenuInspected = false;
	ActiveLootViewers = 0;
	DefeatedAgeSec = 0.f;
	AshDissolveDelayRemaining = 0.f;
	AshDissolveElapsed = 0.f;
	SetActorHiddenInGame(false);
	SetActorTickEnabled(true);
	bPlayingLocomotionWalk = false;
	KnockdownState = EAshenKnockdownState::Standing;
	KnockdownElapsed = 0.f;
	RecoveryElapsed = 0.f;
	FlinchTimer = 0.f;

	// Clear severed limbs, stumps, bleed state, and dropped-weapon state BEFORE RecreatePhysicsState()!
	ClearAllDismembermentVisuals();
	if (AAshenDroppedWeaponPickup* OldPickup = LastDroppedWeaponPickup.Get())
	{
		if (HasAuthority() && !OldPickup->IsActorBeingDestroyed())
		{
			OldPickup->Destroy();
		}
	}
	SeveredZoneMask = 0;
	LastAppliedSeverSequence = 0;
	bWeaponDropped = false;
	bWeaponArmSevered = false;
	bLegSeveredDowned = false;
	ActiveBleedDps = 0.f;
	BleedDecalTimer = 0.f;
	LastDroppedWeaponPickup.Reset();
	LastSpawnedGibActor.Reset();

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
		GetMesh()->SetRelativeScale3D(FVector::OneVector);
		GetMesh()->SetRelativeLocationAndRotation(FVector(0.f, 0.f, RoleMeshBaseZ), FRotator(0.f, RoleMeshBaseYaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
		ApplyMaterialTintToMesh(GetMesh(), FLinearColor::White, FLinearColor::White, false);
		GetMesh()->RecreatePhysicsState();
		GetMesh()->ResetAnimInstanceDynamics(ETeleportType::ResetPhysics);
	}

	if (WeaponMeshComp) { WeaponMeshComp->SetVisibility(WeaponMeshComp->GetStaticMesh() != nullptr); }
	bIsFrenzied = false;
	FrenzyRemainingSec = 0.f;
	FrenzyMoveSpeedMult = 1.f;
	FrenzyAttackSpeedMult = 1.f;
	EmberCastRemaining = 0.f;
	ActiveCastMontage.Reset();
	RefreshStaffEmberLight();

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

	if (ActiveArchetype)
	{
		ApplyStoredArchetype();
	}
	else
	{
		PopulateCorpseLoot();
	}

	if (CombatComponent)
	{
		CombatComponent->ResetCombatState();
	}

	if (AAshenAIController* AI = Cast<AAshenAIController>(GetController()))
	{
		AI->ResetBrain();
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

void AAshenEnemyCharacter::PopulateCorpseLoot()
{
	if (!HasAuthority() || !LootComponent || IsTrainingDummy())
	{
		return;
	}
	const int32 Seed = 1337 + static_cast<int32>(EnemyRole) * 31 + static_cast<int32>(GetUniqueID() & 0x7FFF);
	if (ActiveArchetype && !ActiveArchetype->LootTable.IsNull())
	{
		if (const UAshenLootTableDataAsset* Table = ActiveArchetype->LootTable.LoadSynchronous())
		{
			LootComponent->PopulateFromLootTable(Table, Seed);
			return;
		}
	}
	LootComponent->PopulateForEnemyRole(EnemyRole, Seed);
}

void AAshenEnemyCharacter::ApplyLethalRagdollPhysics(const FVector& KillImpulseDir)
{
	if (!GetMesh())
	{
		return;
	}
	GetMesh()->bPauseAnims = false;
	GetMesh()->SetCollisionProfileName(TEXT("Ragdoll"));
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	GetMesh()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	GetMesh()->SetAllBodiesSimulatePhysics(true);
	GetMesh()->SetSimulatePhysics(true);
	GetMesh()->WakeAllRigidBodies();
	ReapplyHiddenSeveredBones();

	const FName TargetBone = (GetMesh()->GetBoneIndex(TEXT("spine_02")) != INDEX_NONE) ? FName(TEXT("spine_02")) : NAME_None;
	GetMesh()->AddImpulse(KillImpulseDir * 520.f, TargetBone, true);
}

void AAshenEnemyCharacter::OnRep_IsDefeated()
{
	if (bIsDefeated)
	{
		if (GetCharacterMovement()) { GetCharacterMovement()->DisableMovement(); }
		if (GetCapsuleComponent()) { GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision); }
		ApplyLethalRagdollPhysics(FVector(0.f, 0.f, 0.35f));
	}
	else
	{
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
		if (GetCapsuleComponent()) { GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics); }
		if (GetCharacterMovement()) { GetCharacterMovement()->SetMovementMode(MOVE_Walking); }
	}
}

void AAshenEnemyCharacter::OnRep_SeveredZoneMask()
{
	if (SeveredZoneMask == 0 && AppliedSeveredZoneMask != 0)
	{
		ClearAllDismembermentVisuals();
		LastAppliedSeverSequence = 0;
		return;
	}
	if (!ActiveGoreProfile)
	{
		return;
	}
	const bool bFreshSeverEvent = (LastSeverEvent.SequenceCounter != 0 && LastSeverEvent.SequenceCounter != LastAppliedSeverSequence);
	const int32 ZoneCount = FMath::Min(ActiveGoreProfile->Zones.Num(), 16);
	for (int32 i = 0; i < ZoneCount; ++i)
	{
		const uint16 Bit = static_cast<uint16>(1u << i);
		if ((SeveredZoneMask & Bit) != 0 && (AppliedSeveredZoneMask & Bit) == 0)
		{
			const bool bIsNewestEventZone = bFreshSeverEvent && (LastSeverEvent.ZoneIndex == i);
			FAshenSeveredImpulseEvent Evt = bIsNewestEventZone ? LastSeverEvent : FAshenSeveredImpulseEvent();
			if (!bIsNewestEventZone)
			{
				Evt.ZoneIndex = static_cast<int8>(i);
				Evt.ImpulseDir = GetActorForwardVector();
			}
			// Late-join / relevancy re-entry hides bone + attaches stump silently (no phantom flying gibs!).
			ApplySeveredZoneVisuals(i, Evt, bIsNewestEventZone);
		}
	}
	if (bFreshSeverEvent)
	{
		LastAppliedSeverSequence = LastSeverEvent.SequenceCounter;
	}
}

void AAshenEnemyCharacter::OnRep_WeaponDropped()
{
	if (WeaponMeshComp)
	{
		WeaponMeshComp->SetVisibility(!bWeaponDropped && WeaponMeshComp->GetStaticMesh() != nullptr);
	}
	RefreshStaffEmberLight();
}

bool AAshenEnemyCharacter::IsBoneOrAncestorSevered(FName BoneName) const
{
	if (!ActiveGoreProfile || !GetMesh() || BoneName.IsNone() || SeveredZoneMask == 0)
	{
		return false;
	}
	const int32 ZoneCount = FMath::Min(ActiveGoreProfile->Zones.Num(), 16);
	for (int32 i = 0; i < ZoneCount; ++i)
	{
		if ((SeveredZoneMask & static_cast<uint16>(1u << i)) == 0)
		{
			continue;
		}
		const FName Hidden = ActiveGoreProfile->Zones[i].HideBone;
		if (Hidden == BoneName || GetMesh()->BoneIsChildOf(BoneName, Hidden))
		{
			return true;
		}
	}
	return false;
}

void AAshenEnemyCharacter::ReapplyHiddenSeveredBones()
{
	if (!ActiveGoreProfile || !GetMesh() || SeveredZoneMask == 0)
	{
		return;
	}
	const int32 ZoneCount = FMath::Min(ActiveGoreProfile->Zones.Num(), 16);
	for (int32 i = 0; i < ZoneCount; ++i)
	{
		if ((SeveredZoneMask & static_cast<uint16>(1u << i)) != 0)
		{
			const FName HideBone = ActiveGoreProfile->Zones[i].HideBone;
			if (!HideBone.IsNone() && GetMesh()->GetBoneIndex(HideBone) != INDEX_NONE)
			{
				GetMesh()->HideBoneByName(HideBone, PBO_Term);
			}
		}
	}
}

void AAshenEnemyCharacter::ClearAllDismembermentVisuals()
{
	for (TObjectPtr<UStaticMeshComponent>& Comp : AttachedStumpComps)
	{
		if (Comp)
		{
			Comp->DestroyComponent();
		}
	}
	AttachedStumpComps.Reset();
	ZoneToStumpComp.Reset();

	if (ActiveGoreProfile && GetMesh())
	{
		const int32 ZoneCount = FMath::Min(ActiveGoreProfile->Zones.Num(), 16);
		for (int32 i = 0; i < ZoneCount; ++i)
		{
			const FName HideBone = ActiveGoreProfile->Zones[i].HideBone;
			if (!HideBone.IsNone() && GetMesh()->GetBoneIndex(HideBone) != INDEX_NONE)
			{
				GetMesh()->UnHideBoneByName(HideBone);
			}
		}
	}
	AppliedSeveredZoneMask = 0;
}

AAshenDroppedWeaponPickup* AAshenEnemyCharacter::DropHeldWeaponPhysically(const FVector& HitImpulse)
{
	if (!HasAuthority() || IsTrainingDummy() || bWeaponDropped || !WeaponMeshComp)
	{
		return nullptr;
	}
	UStaticMesh* HeldMesh = WeaponMeshComp->GetStaticMesh();
	if (!HeldMesh || !WeaponMeshComp->IsVisible())
	{
		return nullptr;
	}

	FName WeaponId = FName(*HeldMesh->GetName());
	FText DisplayName = FText::FromString(TEXT("Rusty Weapon"));
	int32 ValueCoin = 10;
	switch (EnemyRole)
	{
	case EAshenEnemyRole::Goblin:
		if (ActiveArchetype && ActiveArchetype->bIsRangedCaster)
		{
			WeaponId = FName(TEXT("GoblinShamanStaff"));
			DisplayName = FText::FromString(TEXT("Goblin Cinder Totem Staff"));
			ValueCoin = 26;
		}
		else
		{
			WeaponId = FName(TEXT("GoblinCleaver"));
			DisplayName = FText::FromString(TEXT("Rusty Goblin Cleaver"));
			ValueCoin = 10;
		}
		break;
	case EAshenEnemyRole::RivalSwordsman:
		WeaponId = FName(TEXT("IronLongsword"));
		DisplayName = FText::FromString(TEXT("Iron Longsword"));
		ValueCoin = 24;
		break;
	case EAshenEnemyRole::RivalPyromancer:
		WeaponId = FName(TEXT("PyroFocusBlade"));
		DisplayName = FText::FromString(TEXT("Pyro Focus Blade"));
		ValueCoin = 32;
		break;
	case EAshenEnemyRole::HeavyBrute:
		WeaponId = FName(TEXT("TrollMaul"));
		DisplayName = FText::FromString(TEXT("Troll Maul"));
		ValueCoin = 28;
		break;
	case EAshenEnemyRole::DungeonMiniBoss:
		WeaponId = FName(TEXT("VaultHalberd"));
		DisplayName = FText::FromString(TEXT("Vault Halberd"));
		ValueCoin = 45;
		break;
	default:
		if (CombatComponent && CombatComponent->GetEquippedWeapon())
		{
			DisplayName = CombatComponent->GetEquippedWeapon()->WeaponDisplayName;
		}
		break;
	}

	const FTransform SocketWorldXform = WeaponMeshComp->GetComponentTransform();
	const FVector LinearVel = GetVelocity();

	bWeaponDropped = true;
	WeaponMeshComp->SetVisibility(false);
	if (EmberCastRemaining > 0.f)
	{
		EmberCastRemaining = 0.f;
		bEmberProjectileLaunched = true;
		ActiveCastMontage.Reset();
	}
	RefreshStaffEmberLight();

	AAshenDroppedWeaponPickup* Pickup = AAshenDroppedWeaponPickup::SpawnDroppedWeapon(
		GetWorld(),
		HeldMesh,
		WeaponId,
		DisplayName,
		ValueCoin,
		SocketWorldXform,
		LinearVel,
		HitImpulse);
	LastDroppedWeaponPickup = Pickup;
	return Pickup;
}

bool AAshenEnemyCharacter::TryEvaluateAndApplyDismemberment(const FAshenMeleeHitInfo& HitInfo, EAshenHitOutcome Outcome)
{
	if (!HasAuthority() || IsTrainingDummy() || !ActiveGoreProfile)
	{
		return false;
	}
	if (Outcome == EAshenHitOutcome::Blocked || Outcome == EAshenHitOutcome::Parried || Outcome == EAshenHitOutcome::Clashed)
	{
		return false;
	}
	if (HitInfo.AttackVector == EAshenAttackVector::Push || HitInfo.AttackVector == EAshenAttackVector::Kick)
	{
		return false;
	}

	bool bUsedFallback = false;
	const bool bIsOverhead = (HitInfo.AttackVector == EAshenAttackVector::Overhead);
	const int32 ZoneIdx = ActiveGoreProfile->FindZoneIndexForHitBone(HitInfo.HitBoneName, bIsOverhead, bUsedFallback);
	if (ZoneIdx == INDEX_NONE || !ActiveGoreProfile->Zones.IsValidIndex(ZoneIdx))
	{
		return false;
	}
	if (bUsedFallback)
	{
		UE_LOG(LogAshenCombat, Warning, TEXT("AAshenEnemyCharacter::TryEvaluateAndApplyDismemberment: HitBoneName was NAME_None on Overhead strike against '%s'; using Head fallback."), *GetName());
	}

	const FAshenGoreZoneConfig& Zone = ActiveGoreProfile->Zones[ZoneIdx];
	if (IsBoneOrAncestorSevered(Zone.HideBone))
	{
		return false;
	}

	float AttackerStr = 12.f;
	if (HitInfo.Attacker)
	{
		if (const IAbilitySystemInterface* ASI = Cast<IAbilitySystemInterface>(HitInfo.Attacker))
		{
			if (const UAbilitySystemComponent* AttASC = ASI->GetAbilitySystemComponent())
			{
				if (const UAshenAttributeSet* AttAttrs = AttASC->GetSet<UAshenAttributeSet>())
				{
					AttackerStr = AttAttrs->GetStrength();
				}
			}
		}
	}

	const bool bIsLethal = (Outcome == EAshenHitOutcome::LethalHit);
	const bool bTargetVulnerable = (Outcome == EAshenHitOutcome::RiposteHit
		|| Outcome == EAshenHitOutcome::GuardBroken
		|| (CombatComponent && CombatComponent->IsPostureBroken()));
	const int32 Seed = ++SeverSeedCounter;

	if (!ActiveGoreProfile->EvaluateSeverTrigger(bIsLethal, HitInfo.bIsHeavy, bTargetVulnerable, AttackerStr, Seed))
	{
		return false;
	}

	return TrySeverZone(ZoneIdx, HitInfo.HitLocation, HitInfo.SwingDirection, Seed, &HitInfo);
}

bool AAshenEnemyCharacter::TrySeverZone(int32 ZoneIndex, const FVector& ImpactPoint, const FVector& ImpulseDir, int32 RandomSeed, const FAshenMeleeHitInfo* OptionalHitInfo)
{
	if (!HasAuthority() || IsTrainingDummy() || !ActiveGoreProfile || !GetMesh())
	{
		return false;
	}
	if (ZoneIndex < 0 || ZoneIndex >= ActiveGoreProfile->Zones.Num() || ZoneIndex >= 16)
	{
		return false;
	}
	const FAshenGoreZoneConfig& Zone = ActiveGoreProfile->Zones[ZoneIndex];
	if (IsBoneOrAncestorSevered(Zone.HideBone))
	{
		return false;
	}

	// Fail-closed asset & bone check BEFORE mutating replicated mask or hiding bones (Rule 6)
	if (GetMesh()->GetBoneIndex(Zone.HideBone) == INDEX_NONE || GetMesh()->GetBoneIndex(Zone.ParentBone) == INDEX_NONE)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::TrySeverZone: Missing bone '%s' or parent '%s' on '%s'."),
			*Zone.HideBone.ToString(), *Zone.ParentBone.ToString(), *GetName());
		return false;
	}
	if (!Zone.StumpMesh.LoadSynchronous() || (Zone.RigidGibMesh.LoadSynchronous() == nullptr && Zone.SkinnedGibMesh.LoadSynchronous() == nullptr))
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::TrySeverZone: Missing stump or gib mesh for zone '%s' on '%s' (refusing to hide bone)."),
			*Zone.ZoneId.ToString(), *GetName());
		return false;
	}

	const FVector SafeDir = ImpulseDir.IsNearlyZero() ? -GetActorForwardVector() : ImpulseDir.GetSafeNormal();

	// Drop in-hand weapon BEFORE hiding the weapon arm so socket world transform stays exact!
	if (Zone.GameplayEffect == EAshenGoreEffect::DropWeaponAndDisarm && !bWeaponDropped)
	{
		DropHeldWeaponPhysically(SafeDir * 240.f + FVector(0.f, 0.f, 120.f));
	}

	FAshenSeveredImpulseEvent Evt;
	Evt.ZoneIndex = static_cast<int8>(ZoneIndex);
	Evt.ImpactPoint = ImpactPoint.IsNearlyZero() ? GetMesh()->GetBoneLocation(Zone.HideBone) : ImpactPoint;
	Evt.ImpulseDir = SafeDir;
	Evt.RandomSeed = RandomSeed;
	Evt.SequenceCounter = ++SeverSequenceCounter;
	LastSeverEvent = Evt;
	LastAppliedSeverSequence = Evt.SequenceCounter;
	SeveredZoneMask |= static_cast<uint16>(1u << ZoneIndex);

	ApplySeveredZoneVisuals(ZoneIndex, Evt, /*bSpawnFlyingGibAndBurst=*/true);

	// Authoritative gameplay consequences of survivable & lethal limb loss
	FAshenMeleeHitInfo SynthHit;
	if (OptionalHitInfo)
	{
		SynthHit = *OptionalHitInfo;
	}
	else
	{
		SynthHit.SwingDirection = SafeDir;
		SynthHit.HitLocation = Evt.ImpactPoint;
		SynthHit.HitBoneName = Zone.HideBone;
		SynthHit.bCanKnockdownRagdoll = true;
		SynthHit.KnockdownForce = KnockdownResistanceThreshold + 180.f;
	}

	switch (Zone.GameplayEffect)
	{
	case EAshenGoreEffect::InstantKill:
		if (AttributeSet && AttributeSet->GetHealth() > 0.f)
		{
			AttributeSet->SetHealth(0.f);
			if (CombatComponent)
			{
				CombatComponent->SetDead(true);
				CombatComponent->RecordCombatEvent(TEXT("DECAPITATED!"));
			}
			AttributeSet->OnHealthDepleted.Broadcast(SynthHit.Attacker);
		}
		if (!bIsDefeated)
		{
			TriggerLethalRagdoll(SynthHit);
		}
		break;

	case EAshenGoreEffect::DropWeaponAndDisarm:
		bWeaponArmSevered = true;
		ActiveBleedDps += Zone.BleedDps;
		if (CombatComponent)
		{
			CombatComponent->SetDisarmed(true);
			if (!bIsDefeated && KnockdownState == EAshenKnockdownState::Standing)
			{
				CombatComponent->TriggerStagger(0.65f, false, TEXT("ARM SEVERED — DISARMED!"));
			}
		}
		break;

	case EAshenGoreEffect::BleedStagger:
		ActiveBleedDps += Zone.BleedDps;
		if (CombatComponent && !bIsDefeated && KnockdownState == EAshenKnockdownState::Standing)
		{
			CombatComponent->TriggerStagger(0.55f, false, TEXT("LIMB SEVERED — BLEEDING!"));
		}
		break;

	case EAshenGoreEffect::DownedBleedOut:
		bLegSeveredDowned = true;
		ActiveBleedDps += Zone.BleedDps;
		if (CombatComponent)
		{
			CombatComponent->RecordCombatEvent(TEXT("LEG SEVERED — DOWNED!"));
		}
		if (!bIsDefeated && AttributeSet && AttributeSet->GetHealth() > 0.f && KnockdownState == EAshenKnockdownState::Standing)
		{
			SynthHit.bCanKnockdownRagdoll = true;
			SynthHit.KnockdownForce = FMath::Max(SynthHit.KnockdownForce, KnockdownResistanceThreshold + 200.f);
			TriggerKnockdownRagdoll(SynthHit);
		}
		break;
	}

	return true;
}

bool AAshenEnemyCharacter::ApplySeveredZoneVisuals(int32 ZoneIndex, const FAshenSeveredImpulseEvent& Evt, bool bSpawnFlyingGibAndBurst)
{
	if (!ActiveGoreProfile || !GetMesh() || !ActiveGoreProfile->Zones.IsValidIndex(ZoneIndex) || ZoneIndex >= 16)
	{
		return false;
	}
	const uint16 Bit = static_cast<uint16>(1u << ZoneIndex);
	if ((AppliedSeveredZoneMask & Bit) != 0)
	{
		return true;
	}

	const FAshenGoreZoneConfig& Zone = ActiveGoreProfile->Zones[ZoneIndex];
	UStaticMesh* StumpSM = Zone.StumpMesh.LoadSynchronous();
	UStaticMesh* RigidGibSM = Zone.RigidGibMesh.LoadSynchronous();
	USkeletalMesh* SkinnedGibSKM = Zone.SkinnedGibMesh.LoadSynchronous();
	if (!StumpSM || (!RigidGibSM && !SkinnedGibSKM))
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::ApplySeveredZoneVisuals: Missing stump/gib mesh for zone '%s' on '%s'."),
			*Zone.ZoneId.ToString(), *GetName());
		return false;
	}
	if (GetMesh()->GetBoneIndex(Zone.HideBone) == INDEX_NONE || GetMesh()->GetBoneIndex(Zone.ParentBone) == INDEX_NONE)
	{
		return false;
	}

	// Sample exact bone world transform & spawn skinned gib BEFORE hiding HideBone so bone pose is intact!
	const FTransform HideBoneWorldXform = GetMesh()->GetSocketTransform(Zone.HideBone, RTS_World);
	const FVector SafeDir = FVector(Evt.ImpulseDir).IsNearlyZero() ? -GetActorForwardVector() : FVector(Evt.ImpulseDir).GetSafeNormal();
	const FVector GibImpulse = (SafeDir + FVector(0.f, 0.f, 0.35f)).GetSafeNormal() * Zone.SeverImpulse;

	if (bSpawnFlyingGibAndBurst)
	{
		if (UWorld* World = GetWorld())
		{
			if (SkinnedGibSKM)
			{
				LastSpawnedGibActor = AAshenSeveredGibActor::SpawnSkinnedGib(
					World, SkinnedGibSKM, GetMesh(), Zone.HideBone, GibImpulse,
					Evt.RandomSeed, ActiveGoreProfile->MaxWorldGibs, ActiveGoreProfile->GibLifetimeSec);
			}
			else if (RigidGibSM)
			{
				const FTransform GibWorldXform = Zone.RigidGibLocalTransform * HideBoneWorldXform;
				LastSpawnedGibActor = AAshenSeveredGibActor::SpawnRigidGib(
					World, RigidGibSM, GibWorldXform, GibImpulse,
					Evt.RandomSeed, ActiveGoreProfile->MaxWorldGibs, ActiveGoreProfile->GibLifetimeSec);
			}
		}
	}

	// Remove any descendant stump caps attached under Zone.HideBone so severing UpperArm after LowerArm leaves zero floating stumps.
	TArray<int32> StaleChildZones;
	for (const TPair<int32, TObjectPtr<UStaticMeshComponent>>& Pair : ZoneToStumpComp)
	{
		if (ActiveGoreProfile->Zones.IsValidIndex(Pair.Key))
		{
			const FName ChildParent = ActiveGoreProfile->Zones[Pair.Key].ParentBone;
			if (ChildParent == Zone.HideBone || GetMesh()->BoneIsChildOf(ChildParent, Zone.HideBone))
			{
				StaleChildZones.Add(Pair.Key);
			}
		}
	}
	for (const int32 ChildIdx : StaleChildZones)
	{
		if (TObjectPtr<UStaticMeshComponent>* Found = ZoneToStumpComp.Find(ChildIdx))
		{
			if (*Found)
			{
				AttachedStumpComps.Remove(*Found);
				(*Found)->DestroyComponent();
			}
		}
		ZoneToStumpComp.Remove(ChildIdx);
	}

	// Hide severed limb and terminate its physics bodies
	GetMesh()->HideBoneByName(Zone.HideBone, PBO_Term);

	// Attach watertight bloody stump cap + protruding bone stub directly to the intact parent bone
	UStaticMeshComponent* StumpComp = NewObject<UStaticMeshComponent>(this, MakeUniqueObjectName(this, UStaticMeshComponent::StaticClass(), *FString::Printf(TEXT("Stump_%s"), *Zone.ZoneId.ToString())));
	if (StumpComp)
	{
		StumpComp->SetStaticMesh(StumpSM);
		StumpComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		StumpComp->SetCastShadow(true);
		StumpComp->bReceivesDecals = false;
		StumpComp->SetupAttachment(GetMesh(), Zone.ParentBone);
		StumpComp->SetRelativeTransform(Zone.StumpLocalTransform);
		StumpComp->RegisterComponent();
		AttachedStumpComps.Add(StumpComp);
		ZoneToStumpComp.Add(ZoneIndex, StumpComp);
	}

	// Arterial blood burst & floor pool decal at the stump (only on live sever, never on late-join catch-up)
	if (bSpawnFlyingGibAndBurst)
	{
		if (UWorld* World = GetWorld())
		{
			if (UAshenCombatVFXSubsystem* VfxSub = World->GetSubsystem<UAshenCombatVFXSubsystem>())
			{
				const FVector CutWorldLoc = StumpComp ? StumpComp->GetComponentLocation() : HideBoneWorldXform.GetLocation();
				const FVector SprayDir = (SafeDir + FVector(0.f, 0.f, 0.25f)).GetSafeNormal();
				VfxSub->SpawnNiagaraBurst(
					TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/Art/VFX/NS_Ashen_Blood_Hit.NS_Ashen_Blood_Hit"))),
					CutWorldLoc, SprayDir, 0.35f);
				VfxSub->SpawnPersistentBloodDecal(CutWorldLoc, SprayDir, Evt.RandomSeed, true, this, 48.f, true);
			}
		}
	}

	AppliedSeveredZoneMask |= Bit;
	return true;
}

void AAshenEnemyCharacter::TickBleedOut(float DeltaTime)
{
	if (!HasAuthority() || bIsDefeated || ActiveBleedDps <= 0.f || !AttributeSet)
	{
		return;
	}

	const float NewHp = FMath::Max(0.f, AttributeSet->GetHealth() - ActiveBleedDps * DeltaTime);
	AttributeSet->SetHealth(NewHp);

	BleedDecalTimer -= DeltaTime;
	if (BleedDecalTimer <= 0.f)
	{
		BleedDecalTimer = 0.85f;
		if (UWorld* World = GetWorld())
		{
			if (UAshenCombatVFXSubsystem* VfxSub = World->GetSubsystem<UAshenCombatVFXSubsystem>())
			{
				const FVector BleedLoc = (KnockdownState != EAshenKnockdownState::Standing)
					? GetRagdollPelvisLocation()
					: (GetActorLocation() + FVector(0.f, 0.f, 20.f));
				VfxSub->SpawnPersistentBloodDecal(BleedLoc, FVector(0.f, 0.f, -1.f), ++SeverSeedCounter, false, this, 18.f, false);
			}
		}
	}

	if (NewHp <= 0.f)
	{
		if (CombatComponent)
		{
			CombatComponent->SetDead(true);
			CombatComponent->RecordCombatEvent(TEXT("BLED OUT!"));
		}
		AttributeSet->OnHealthDepleted.Broadcast(nullptr);

		FAshenMeleeHitInfo BleedKill;
		BleedKill.SwingDirection = FVector(0.f, 0.f, -1.f);
		TriggerLethalRagdoll(BleedKill);
	}
}
