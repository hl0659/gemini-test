// Copyright Ashen Spire. All Rights Reserved.

#include "AshenEnemyCharacter.h"
#include "AshenHeadAnimInstance.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimSequence.h"
#include "AshenAIController.h"
#include "AshenAnimInstance.h"
#include "AshenAttributeSet.h"
#include "AshenCombatModule.h"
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
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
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

	auto MakeModularSlot = [this](const TCHAR* SlotName) -> TObjectPtr<USkeletalMeshComponent>
	{
		USkeletalMeshComponent* Comp = CreateDefaultSubobject<USkeletalMeshComponent>(SlotName);
		Comp->SetupAttachment(GetMesh());
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(true);
		Comp->SetVisibility(false);
		return Comp;
	};

	HelmMeshComp      = MakeModularSlot(TEXT("HelmMeshComp"));
	CuirassMeshComp   = MakeModularSlot(TEXT("CuirassMeshComp"));
	ArmsMeshComp      = MakeModularSlot(TEXT("ArmsMeshComp"));
	GreavesMeshComp   = MakeModularSlot(TEXT("GreavesMeshComp"));
	RivalHeadMeshComp = MakeModularSlot(TEXT("RivalHeadMeshComp"));

	WeaponMeshComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WeaponMeshComp"));
	WeaponMeshComp->SetupAttachment(GetMesh());
	WeaponMeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WeaponMeshComp->SetCastShadow(true);

	ShieldMeshComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ShieldMeshComp"));
	ShieldMeshComp->SetupAttachment(GetMesh());
	ShieldMeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ShieldMeshComp->SetCastShadow(true);

	HeadAccessoryMeshComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HeadAccessoryMeshComp"));
	HeadAccessoryMeshComp->SetupAttachment(GetMesh());
	HeadAccessoryMeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HeadAccessoryMeshComp->SetCastShadow(true);
	HeadAccessoryMeshComp->SetVisibility(false);

	PyroCastLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("PyroCastLight"));
	PyroCastLight->SetupAttachment(GetMesh());
	PyroCastLight->SetIntensityUnits(ELightUnits::Candelas);
	PyroCastLight->SetIntensity(0.f);
	PyroCastLight->SetAttenuationRadius(320.f);
	PyroCastLight->SetLightColor(FLinearColor(1.0f, 0.34f, 0.08f));

	EquipmentComponent = CreateDefaultSubobject<UAshenEquipmentComponent>(TEXT("EquipmentComponent"));
	PyroCastLight->SetCastShadows(false);
	PyroCastLight->SetVisibility(false);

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

	SetupEnemyWeaponProfiles();
	LoadEnemyAssets();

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

	if (UAshenAnimInstance* AnimInst = EnsureEnemyAnimInstance())
	{
		AnimInst->SetLocomotionState(AnimIdleGuard, AnimWalkCombat, 0.f);
	}
}

void AAshenEnemyCharacter::SetupEnemyWeaponProfiles()
{
	if (!CombatComponent)
	{
		return;
	}

	UWeaponDataAsset* EnemyWeapon = Cast<UWeaponDataAsset>(CombatComponent->EquippedWeapon);
	if (!EnemyWeapon)
	{
		EnemyWeapon = NewObject<UWeaponDataAsset>(this, TEXT("EnemySwordsmanWeapon"));
	}

	EnemyWeapon->WeaponDisplayName = FText::FromString(TEXT("Swordsman Longsword & Heater Shield"));
	EnemyWeapon->BaseParryWindowSeconds = 0.0f; // Enemy uses Shield Block (player gets Timed Parry!)

	// Reset to canonical 60 FPS exact-length Pillar 3 baseline profiles (deliberate parry-readable windup holds!)
	// SlashRight / SlashLeft: 72f (1.20s): 0.58s Windup (w/ 10f anticipation hold), 0.20s Active, 0.42s Recovery
	EnemyWeapon->SlashRightProfile = FAshenAttackProfile();
	EnemyWeapon->SlashRightProfile.WindupTime = 0.58f;
	EnemyWeapon->SlashRightProfile.ActiveTime = 0.20f;
	EnemyWeapon->SlashRightProfile.RecoveryTime = 0.42f;
	EnemyWeapon->SlashRightProfile.BaseDamage = 24.f;
	EnemyWeapon->SlashRightProfile.PostureDamage = 26.f;
	EnemyWeapon->SlashRightProfile.ReachCm = 175.f;
	EnemyWeapon->SlashRightProfile.SweepRadiusCm = 28.f;
	EnemyWeapon->SlashRightProfile.ForwardLungeImpulse = 140.f;
	EnemyWeapon->SlashLeftProfile = EnemyWeapon->SlashRightProfile;

	// Thrust: 66f (1.10s): 0.52s Windup (w/ 9f hold), 0.20s Active, 0.38s Recovery
	EnemyWeapon->ThrustProfile = FAshenAttackProfile();
	EnemyWeapon->ThrustProfile.WindupTime = 0.52f;
	EnemyWeapon->ThrustProfile.ActiveTime = 0.20f;
	EnemyWeapon->ThrustProfile.RecoveryTime = 0.38f;
	EnemyWeapon->ThrustProfile.BaseDamage = 22.f;
	EnemyWeapon->ThrustProfile.PostureDamage = 22.f;
	EnemyWeapon->ThrustProfile.ReachCm = 195.f;
	EnemyWeapon->ThrustProfile.SweepRadiusCm = 22.f;
	EnemyWeapon->ThrustProfile.ForwardLungeImpulse = 210.f;

	// Overhead: 84f (1.40s): 0.72s Windup (w/ 12f towering hold), 0.22s Active, 0.46s Recovery
	EnemyWeapon->OverheadProfile = FAshenAttackProfile();
	EnemyWeapon->OverheadProfile.WindupTime = 0.72f;
	EnemyWeapon->OverheadProfile.ActiveTime = 0.22f;
	EnemyWeapon->OverheadProfile.RecoveryTime = 0.46f;
	EnemyWeapon->OverheadProfile.BaseDamage = 36.f;
	EnemyWeapon->OverheadProfile.PostureDamage = 44.f;
	EnemyWeapon->OverheadProfile.ReachCm = 185.f;
	EnemyWeapon->OverheadProfile.SweepRadiusCm = 28.f;
	EnemyWeapon->OverheadProfile.ForwardLungeImpulse = 170.f;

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

	CombatComponent->EquippedWeapon = EnemyWeapon;
}

bool AAshenEnemyCharacter::SetupModularSlot(USkeletalMeshComponent* SlotComp, const TCHAR* PackagePath, const TCHAR* ObjectPath)
{
	if (!SlotComp)
	{
		return false;
	}

	if (FPackageName::DoesPackageExist(PackagePath))
	{
		if (USkeletalMesh* ModularSKM = LoadObject<USkeletalMesh>(nullptr, ObjectPath))
		{
			SlotComp->SetSkeletalMeshAsset(ModularSKM);
			SlotComp->SetLeaderPoseComponent(GetMesh());
			SlotComp->SetVisibility(true);
			return true;
		}
	}

	SlotComp->SetVisibility(false);
	return false;
}

void AAshenEnemyCharacter::LoadEnemyAssets()
{
	// Step 2 Canonical MetaHuman Base Body + synchronized Head (John AshenSpire: 6'4" / 193 cm muscular male
	// on SK_Ashen_MetaHuman with photorealistic skin & irises, driving natively retargeted A_John_Combat_* clips!)
	bool bUsingJohnMetaHuman = false;
	bool bUsingCanonicalManny = false;
	if (GetMesh() && FPackageName::DoesPackageExist(TEXT("/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Body")))
	{
		if (USkeletalMesh* JohnBodySKM = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Body.MHC_JohnAshenSpire_Body")))
		{
			GetMesh()->SetSkeletalMeshAsset(JohnBodySKM);
			bUsingJohnMetaHuman = true;
			bUsingCanonicalManny = true;
		}
	}
	else if (GetMesh() && FPackageName::DoesPackageExist(TEXT("/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_FullBody")))
	{
		if (USkeletalMesh* JohnSKM = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_FullBody.MHC_JohnAshenSpire_FullBody")))
		{
			GetMesh()->SetSkeletalMeshAsset(JohnSKM);
			bUsingJohnMetaHuman = true;
			bUsingCanonicalManny = true;
		}
	}
	else if (GetMesh() && FPackageName::DoesPackageExist(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple")))
	{
		if (USkeletalMesh* MannySKM = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple")))
		{
			GetMesh()->SetSkeletalMeshAsset(MannySKM);
			bUsingCanonicalManny = true;
		}
	}
	else if (GetMesh() && FPackageName::DoesPackageExist(TEXT("/Game/Art/Characters/Enemy_Swordsman/SKM_Enemy_Swordsman")))
	{
		if (USkeletalMesh* EnemySKM = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Art/Characters/Enemy_Swordsman/SKM_Enemy_Swordsman.SKM_Enemy_Swordsman")))
		{
			GetMesh()->SetSkeletalMeshAsset(EnemySKM);
		}
	}

	if (GetMesh() && GetMesh()->GetSkeletalMeshAsset() && GetMesh()->GetAnimClass() != UAshenAnimInstance::StaticClass())
	{
		GetMesh()->SetAnimInstanceClass(UAshenAnimInstance::StaticClass());
	}

	// Synchronize MetaHuman Head mesh onto Rival Climbers via SetLeaderPoseComponent
	if (RivalHeadMeshComp)
	{
		USkeletalMesh* HeadSKM = nullptr;
		if (bUsingJohnMetaHuman && FPackageName::DoesPackageExist(TEXT("/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Head")))
		{
			HeadSKM = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Head.MHC_JohnAshenSpire_Head"));
		}
		if (HeadSKM && GetMesh())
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

			// Step 3: Mount shared UE 5.9 Mutable + Hip Scabbard starter gear on Rival Climbers (Shared Gear Rule, zero ROG hacks).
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
				if (UAshenAnimInstance* RivalAnim = EnsureEnemyAnimInstance())
				{
					RivalAnim->SetWeaponClearanceConfig(EquipmentComponent->GetShoulderClearanceBulk(), true);
				}
			}
		}
		else
		{
			RivalHeadMeshComp->SetLeaderPoseComponent(nullptr);
			RivalHeadMeshComp->SetSkeletalMeshAsset(nullptr);
			RivalHeadMeshComp->SetVisibility(false);
		}
	}

	// Only attach legacy 22-bone modular armor slots when falling back to legacy SKM_Enemy_Swordsman
	const bool bHasHelm    = !bUsingCanonicalManny && SetupModularSlot(HelmMeshComp,    TEXT("/Game/Art/Characters/Enemy_Swordsman/SKM_Rival_Helm"),    TEXT("/Game/Art/Characters/Enemy_Swordsman/SKM_Rival_Helm.SKM_Rival_Helm"));
	const bool bHasCuirass = !bUsingCanonicalManny && SetupModularSlot(CuirassMeshComp, TEXT("/Game/Art/Characters/Enemy_Swordsman/SKM_Rival_Cuirass"), TEXT("/Game/Art/Characters/Enemy_Swordsman/SKM_Rival_Cuirass.SKM_Rival_Cuirass"));
	const bool bHasArms    = !bUsingCanonicalManny && SetupModularSlot(ArmsMeshComp,    TEXT("/Game/Art/Characters/Enemy_Swordsman/SKM_Rival_Arms"),    TEXT("/Game/Art/Characters/Enemy_Swordsman/SKM_Rival_Arms.SKM_Rival_Arms"));
	const bool bHasGreaves = !bUsingCanonicalManny && SetupModularSlot(GreavesMeshComp, TEXT("/Game/Art/Characters/Enemy_Swordsman/SKM_Rival_Greaves"), TEXT("/Game/Art/Characters/Enemy_Swordsman/SKM_Rival_Greaves.SKM_Rival_Greaves"));
	if (bUsingCanonicalManny)
	{
		for (USkeletalMeshComponent* Slot : { HelmMeshComp.Get(), CuirassMeshComp.Get(), ArmsMeshComp.Get(), GreavesMeshComp.Get() })
		{
			if (Slot) { Slot->SetVisibility(false); }
		}
	}

	bUsingModularArmor = bHasHelm && bHasCuirass && bHasArms && bHasGreaves;
	if (GetMesh())
	{
		// Keep GetMesh()->IsVisible() == true so TickPose() still drives LeaderPose follower slots!
		GetMesh()->SetRenderInMainPass(!bUsingModularArmor);
		GetMesh()->SetCastShadow(!bUsingModularArmor);
	}
	if (bHasHelm && HelmMeshComp && bHasWaveConfig)
	{
		HelmMeshComp->SetVisibility(ActiveWaveConfig.bShowHelm);
	}

	if (WeaponMeshComp && FPackageName::DoesPackageExist(TEXT("/Game/Art/Meshes/Weapons/SM_Weapon_KnightLongsword_01")))
	{
		if (UStaticMesh* SwordMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Art/Meshes/Weapons/SM_Weapon_KnightLongsword_01.SM_Weapon_KnightLongsword_01")))
		{
			if (!GetMesh()->DoesSocketExist(TEXT("weapon_r_socket")))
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

	if (ShieldMeshComp && FPackageName::DoesPackageExist(TEXT("/Game/Art/Meshes/Weapons/SM_Shield_KnightHeater_01")))
	{
		if (UStaticMesh* ShieldMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Art/Meshes/Weapons/SM_Shield_KnightHeater_01.SM_Shield_KnightHeater_01")))
		{
			const FName TargetShieldSocket = bUsingJohnMetaHuman ? FName(TEXT("shield_hand_l_socket")) : FName(TEXT("shield_l_socket"));
			if (!GetMesh()->DoesSocketExist(TargetShieldSocket))
			{
				UE_LOG(LogAshenCombat, Error, TEXT("AAshenEnemyCharacter::LoadEnemyAssets: Missing required socket '%s' on %s."), *TargetShieldSocket.ToString(), *GetNameSafe(GetMesh()->GetSkeletalMeshAsset()));
				ShieldMeshComp->SetStaticMesh(nullptr);
				ShieldMeshComp->SetVisibility(false);
			}
			else
			{
				ShieldMeshComp->SetStaticMesh(ShieldMesh);
				ShieldMeshComp->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, TargetShieldSocket);
				ShieldMeshComp->SetRelativeLocation(FVector::ZeroVector);
				ShieldMeshComp->SetRelativeRotation(FRotator::ZeroRotator);
				ShieldMeshComp->SetRelativeScale3D(FVector(1.0f));
				ShieldMeshComp->SetVisibility(true);
			}
		}
	}

	auto SafeLoadAnim = [](const TCHAR* PkgPath, const TCHAR* ObjPath) -> UAnimSequence*
	{
		return FPackageName::DoesPackageExist(PkgPath) ? LoadObject<UAnimSequence>(nullptr, ObjPath) : nullptr;
	};

	if (bUsingJohnMetaHuman && FPackageName::DoesPackageExist(TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Idle_04")))
	{
		// Step 2: 60 FPS 1H Sword & Shield optical mocap natively retargeted onto 6'4" SK_Ashen_MetaHuman!
		AnimIdleGuard      = SafeLoadAnim(TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Idle_04"),   TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Idle_04.A_John_Combat_Idle_04"));
		AnimWalkCombat     = SafeLoadAnim(TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Walk_01"),   TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Walk_01.A_John_Combat_Walk_01"));
		AnimSlashRight     = SafeLoadAnim(TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Slash_03"),  TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Slash_03.A_John_Combat_Slash_03"));
		AnimSlashLeft      = SafeLoadAnim(TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Slash_05"),  TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Slash_05.A_John_Combat_Slash_05"));
		AnimOverhead       = SafeLoadAnim(TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Slash_01"),  TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Slash_01.A_John_Combat_Slash_01"));
		AnimThrust         = SafeLoadAnim(TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Attack_04"), TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Attack_04.A_John_Combat_Attack_04"));
		AnimBlock          = SafeLoadAnim(TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_BlockIdle"), TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_BlockIdle.A_John_Combat_BlockIdle"));
		AnimHitFlinchLeft  = SafeLoadAnim(TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Impact_01"), TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Impact_01.A_John_Combat_Impact_01"));
		AnimHitFlinchRight = SafeLoadAnim(TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Impact_02"), TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Impact_02.A_John_Combat_Impact_02"));
		AnimPostureBreak   = SafeLoadAnim(TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Impact_03"), TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Impact_03.A_John_Combat_Impact_03"));
		AnimCastEmber      = SafeLoadAnim(TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Cast_01"),   TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Cast_01.A_John_Combat_Cast_01"));

		if (UAshenAnimInstance* AnimInst = EnsureEnemyAnimInstance())
		{
			AnimInst->SetHandPoses(EAshenHandPose::ShieldGrip, EAshenHandPose::SwordGrip, 1.0f);
		}
	}
	else if (bUsingCanonicalManny)
	{
		// Validated 60 FPS Mixamo 1H Sword & Shield optical mocap retargeted via UE 5.9 native IKRig -> SK_Mannequin
		AnimIdleGuard      = SafeLoadAnim(TEXT("/Game/Art/Animations/Manny_SwordShield/A_Manny_Idle_04"),   TEXT("/Game/Art/Animations/Manny_SwordShield/A_Manny_Idle_04.A_Manny_Idle_04"));
		AnimWalkCombat     = SafeLoadAnim(TEXT("/Game/Art/Animations/Manny_SwordShield/A_Manny_Walk_01"),   TEXT("/Game/Art/Animations/Manny_SwordShield/A_Manny_Walk_01.A_Manny_Walk_01"));
		AnimSlashRight     = SafeLoadAnim(TEXT("/Game/Art/Animations/Manny_SwordShield/A_Manny_Slash_03"),  TEXT("/Game/Art/Animations/Manny_SwordShield/A_Manny_Slash_03.A_Manny_Slash_03"));
		AnimSlashLeft      = SafeLoadAnim(TEXT("/Game/Art/Animations/Manny_SwordShield/A_Manny_Slash_05"),  TEXT("/Game/Art/Animations/Manny_SwordShield/A_Manny_Slash_05.A_Manny_Slash_05"));
		AnimOverhead       = SafeLoadAnim(TEXT("/Game/Art/Animations/Manny_SwordShield/A_Manny_Slash_01"),  TEXT("/Game/Art/Animations/Manny_SwordShield/A_Manny_Slash_01.A_Manny_Slash_01"));
		AnimThrust         = SafeLoadAnim(TEXT("/Game/Art/Animations/Manny_SwordShield/A_Manny_Attack_04"), TEXT("/Game/Art/Animations/Manny_SwordShield/A_Manny_Attack_04.A_Manny_Attack_04"));
		AnimBlock          = SafeLoadAnim(TEXT("/Game/Art/Animations/Manny_SwordShield/A_Manny_BlockIdle"), TEXT("/Game/Art/Animations/Manny_SwordShield/A_Manny_BlockIdle.A_Manny_BlockIdle"));
		AnimHitFlinchLeft  = SafeLoadAnim(TEXT("/Game/Art/Animations/Manny_SwordShield/A_Manny_Impact_01"), TEXT("/Game/Art/Animations/Manny_SwordShield/A_Manny_Impact_01.A_Manny_Impact_01"));
		AnimHitFlinchRight = SafeLoadAnim(TEXT("/Game/Art/Animations/Manny_SwordShield/A_Manny_Impact_02"), TEXT("/Game/Art/Animations/Manny_SwordShield/A_Manny_Impact_02.A_Manny_Impact_02"));
		AnimPostureBreak   = SafeLoadAnim(TEXT("/Game/Art/Animations/Manny_SwordShield/A_Manny_Impact_03"), TEXT("/Game/Art/Animations/Manny_SwordShield/A_Manny_Impact_03.A_Manny_Impact_03"));
		AnimCastEmber      = SafeLoadAnim(TEXT("/Game/Art/Animations/Manny_SwordShield/A_Manny_Cast_01"),   TEXT("/Game/Art/Animations/Manny_SwordShield/A_Manny_Cast_01.A_Manny_Cast_01"));
	}
	else
	{
		AnimIdleGuard      = SafeLoadAnim(TEXT("/Game/Art/Animations/Enemy_Swordsman/A_Enemy_IdleGuard"),      TEXT("/Game/Art/Animations/Enemy_Swordsman/A_Enemy_IdleGuard.A_Enemy_IdleGuard"));
		AnimWalkCombat     = SafeLoadAnim(TEXT("/Game/Art/Animations/Enemy_Swordsman/A_Enemy_WalkCombat"),     TEXT("/Game/Art/Animations/Enemy_Swordsman/A_Enemy_WalkCombat.A_Enemy_WalkCombat"));
		AnimSlashRight     = SafeLoadAnim(TEXT("/Game/Art/Animations/Enemy_Swordsman/A_Enemy_SlashRight"),     TEXT("/Game/Art/Animations/Enemy_Swordsman/A_Enemy_SlashRight.A_Enemy_SlashRight"));
		AnimSlashLeft      = SafeLoadAnim(TEXT("/Game/Art/Animations/Enemy_Swordsman/A_Enemy_SlashLeft"),      TEXT("/Game/Art/Animations/Enemy_Swordsman/A_Enemy_SlashLeft.A_Enemy_SlashLeft"));
		AnimOverhead       = SafeLoadAnim(TEXT("/Game/Art/Animations/Enemy_Swordsman/A_Enemy_Overhead"),       TEXT("/Game/Art/Animations/Enemy_Swordsman/A_Enemy_Overhead.A_Enemy_Overhead"));
		AnimThrust         = SafeLoadAnim(TEXT("/Game/Art/Animations/Enemy_Swordsman/A_Enemy_Thrust"),         TEXT("/Game/Art/Animations/Enemy_Swordsman/A_Enemy_Thrust.A_Enemy_Thrust"));
		AnimBlock          = SafeLoadAnim(TEXT("/Game/Art/Animations/Enemy_Swordsman/A_Enemy_Block"),          TEXT("/Game/Art/Animations/Enemy_Swordsman/A_Enemy_Block.A_Enemy_Block"));
		AnimHitFlinchLeft  = SafeLoadAnim(TEXT("/Game/Art/Animations/Enemy_Swordsman/A_Enemy_HitFlinchLeft"),  TEXT("/Game/Art/Animations/Enemy_Swordsman/A_Enemy_HitFlinchLeft.A_Enemy_HitFlinchLeft"));
		AnimHitFlinchRight = SafeLoadAnim(TEXT("/Game/Art/Animations/Enemy_Swordsman/A_Enemy_HitFlinchRight"), TEXT("/Game/Art/Animations/Enemy_Swordsman/A_Enemy_HitFlinchRight.A_Enemy_HitFlinchRight"));
		AnimPostureBreak   = SafeLoadAnim(TEXT("/Game/Art/Animations/Enemy_Swordsman/A_Enemy_PostureBreak"),   TEXT("/Game/Art/Animations/Enemy_Swordsman/A_Enemy_PostureBreak.A_Enemy_PostureBreak"));
		AnimCastEmber      = SafeLoadAnim(TEXT("/Game/Art/Animations/Enemy_Swordsman/A_Enemy_CastEmber"),      TEXT("/Game/Art/Animations/Enemy_Swordsman/A_Enemy_CastEmber.A_Enemy_CastEmber"));
	}

	if (FPackageName::DoesPackageExist(TEXT("/Game/Art/VFX/NS_Ashen_ParryTell_Glint")))
	{
		ParryTellNiagaraSystem = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/Art/VFX/NS_Ashen_ParryTell_Glint.NS_Ashen_ParryTell_Glint"));
	}
	if (FPackageName::DoesPackageExist(TEXT("/Game/Audio/MetaSounds/MS_Ashen_ParryGlint")))
	{
		ParryGlintSFX = LoadObject<USoundBase>(nullptr, TEXT("/Game/Audio/MetaSounds/MS_Ashen_ParryGlint.MS_Ashen_ParryGlint"));
	}
	else if (FPackageName::DoesPackageExist(TEXT("/Game/Audio/Combat/SFX_Combat_ParryGlint")))
	{
		ParryGlintSFX = LoadObject<USoundBase>(nullptr, TEXT("/Game/Audio/Combat/SFX_Combat_ParryGlint.SFX_Combat_ParryGlint"));
	}

	if (FPackageName::DoesPackageExist(TEXT("/Game/Art/Meshes/Dismemberment/SM_Enemy_SeveredHelm_01")))
	{
		SeveredHelmMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Art/Meshes/Dismemberment/SM_Enemy_SeveredHelm_01.SM_Enemy_SeveredHelm_01"));
	}
	if (FPackageName::DoesPackageExist(TEXT("/Game/Art/Meshes/Dismemberment/SM_Enemy_SeveredArmR_01")))
	{
		SeveredArmRMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Art/Meshes/Dismemberment/SM_Enemy_SeveredArmR_01.SM_Enemy_SeveredArmR_01"));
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

		// Hide modular humanoid armor slots & MetaHuman Head — native Floor 1 monsters are cohesive single meshes!
		bUsingModularArmor = false;
		for (USkeletalMeshComponent* Slot : { HelmMeshComp.Get(), CuirassMeshComp.Get(), ArmsMeshComp.Get(), GreavesMeshComp.Get(), RivalHeadMeshComp.Get() })
		{
			if (Slot)
			{
				Slot->SetLeaderPoseComponent(nullptr);
				Slot->SetSkeletalMeshAsset(nullptr);
				Slot->SetVisibility(false);
			}
		}
		if (HeadAccessoryMeshComp) { HeadAccessoryMeshComp->SetVisibility(false); }
		if (ShieldMeshComp) { ShieldMeshComp->SetVisibility(false); }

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

		if (UAshenAnimInstance* AnimInst = EnsureEnemyAnimInstance())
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
			// differentiated via charred-iron crimson finish on ALL slots, PyroFocusBlade, and left-hand ember cast glow.
			if (HelmMeshComp) { HelmMeshComp->SetVisibility(true); }
			if (ShieldMeshComp) { ShieldMeshComp->SetVisibility(false); }
			HeadAccessoryMeshComp->SetVisibility(false);

			if (FPackageName::DoesPackageExist(TEXT("/Game/Art/Materials/MI_Ashen_RivalPyroArmor")))
			{
				if (UMaterialInterface* PyroArmorMI = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Art/Materials/MI_Ashen_RivalPyroArmor.MI_Ashen_RivalPyroArmor")))
				{
					for (USkeletalMeshComponent* Slot : { GetMesh(), HelmMeshComp.Get(), CuirassMeshComp.Get(), ArmsMeshComp.Get(), GreavesMeshComp.Get() })
					{
						if (Slot)
						{
							for (int32 MatIdx = 0; MatIdx < Slot->GetNumMaterials(); ++MatIdx)
							{
								Slot->SetMaterial(MatIdx, PyroArmorMI);
							}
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
			if (HelmMeshComp) { HelmMeshComp->SetVisibility(false); }
			if (ShieldMeshComp) { ShieldMeshComp->SetVisibility(ShieldMeshComp->GetStaticMesh() != nullptr); }
			if (WeaponMeshComp) { WeaponMeshComp->SetVisibility(WeaponMeshComp->GetStaticMesh() != nullptr); }
			HeadAccessoryMeshComp->SetVisibility(false);
			if (UAshenAnimInstance* AnimInst = EnsureEnemyAnimInstance())
			{
				AnimInst->SetHandPoses(EAshenHandPose::ShieldGrip, EAshenHandPose::SwordGrip, 1.0f);
			}
		}
		else
		{
			HeadAccessoryMeshComp->SetVisibility(false);
		}
	}
}

UAshenAnimInstance* AAshenEnemyCharacter::EnsureEnemyAnimInstance()
{
	if (!GetMesh())
	{
		return nullptr;
	}
	if (GetMesh()->GetSkeletalMeshAsset() && GetMesh()->GetAnimClass() != UAshenAnimInstance::StaticClass())
	{
		GetMesh()->SetAnimInstanceClass(UAshenAnimInstance::StaticClass());
	}
	return Cast<UAshenAnimInstance>(GetMesh()->GetAnimInstance());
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

	// Switch visual assets/rigs to match active Floor 1 native monster or Rival Climber archetype
	LoadRoleVisualAssets();

	// Only hide HelmMeshComp when modular SKM is loaded — never hide 'head' bone on monolithic SKM_Enemy_Swordsman!
	if (HelmMeshComp && HelmMeshComp->GetSkeletalMeshAsset())
	{
		HelmMeshComp->SetVisibility(!bIsDefeated && ActiveWaveConfig.bShowHelm);
	}
	if (ShieldMeshComp)
	{
		ShieldMeshComp->SetVisibility(!bIsDefeated && bEquipShield);
	}

	if (ActiveWaveConfig.bUseArmorTint)
	{
		ApplyMaterialTintToMesh(GetMesh(), ActiveWaveConfig.ArmorTint, ActiveWaveConfig.TrimTint, true);
		ApplyMaterialTintToMesh(HelmMeshComp, ActiveWaveConfig.ArmorTint, ActiveWaveConfig.TrimTint, true);
		ApplyMaterialTintToMesh(CuirassMeshComp, ActiveWaveConfig.ArmorTint, ActiveWaveConfig.TrimTint, true);
		ApplyMaterialTintToMesh(ArmsMeshComp, ActiveWaveConfig.ArmorTint, ActiveWaveConfig.TrimTint, true);
		ApplyMaterialTintToMesh(GreavesMeshComp, ActiveWaveConfig.ArmorTint, ActiveWaveConfig.TrimTint, true);
		// Keep MI_Ashen_ShieldFace's calibrated dark brushed-iron finish intact (never wash out shield with ArmorTint!)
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
		Cfg.TacticalHint = TEXT("Feral highland pack stalker — fast flanker; parry its lunge bite or bowl it over with Shield Charge!");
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
		bEquipShield = false;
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
		bEquipShield = false;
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
		bEquipShield = false;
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
		bEquipShield = false;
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
		bEquipShield = true;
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

	// Stage 2 Pillar 3: Trigger crisp 3D Parry-Window Glint Tell right at peak windup hold!
	if (CombatComponent->GetPhase() == EAshenCombatPhase::Windup)
	{
		if (!bParryGlintTriggeredThisSwing && CombatComponent->IsInParryableTell())
		{
			bParryGlintTriggeredThisSwing = true;
			bParryTellActive = true;
			TriggerParryGlintTell();
		}
	}
	else if (CombatComponent->GetPhase() != EAshenCombatPhase::Active)
	{
		bParryTellActive = false;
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

	if (UAshenAnimInstance* AnimInst = EnsureEnemyAnimInstance())
	{
		// Apply grounded Root Motion lunge delta extracted from signature melee clips (Phase 2C)
		const FTransform RMDelta = AnimInst->ConsumeRootMotionDelta();
		if (!RMDelta.GetTranslation().IsNearlyZero(1e-3f) && GetMesh() && !bIsDefeated && !IsKnockedDown())
		{
			FVector WorldDelta = GetMesh()->GetComponentTransform().TransformVectorNoScale(RMDelta.GetTranslation());
			WorldDelta.Z = 0.f;
			if (!WorldDelta.IsNearlyZero(1e-3f))
			{
				AddActorWorldOffset(WorldDelta, /*bSweep=*/true);
			}
		}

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

void AAshenEnemyCharacter::TriggerParryGlintTell()
{
	if (!GetWorld())
	{
		return;
	}

	FVector GlintLoc = GetActorLocation() + GetActorForwardVector() * 75.f + FVector(0.f, 0.f, 40.f);
	if (WeaponMeshComp && WeaponMeshComp->IsVisible() && WeaponMeshComp->GetStaticMesh())
	{
		GlintLoc = WeaponMeshComp->GetComponentLocation() + WeaponMeshComp->GetUpVector() * 55.f;
	}
	else if (GetMesh() && GetMesh()->GetBoneIndex(TEXT("head")) != INDEX_NONE)
	{
		GlintLoc = GetMesh()->GetBoneLocation(TEXT("head")) + GetActorForwardVector() * 28.f;
	}

	if (ParryTellNiagaraSystem && FApp::CanEverRender())
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), ParryTellNiagaraSystem, GlintLoc, GetActorRotation());
	}
	if (ParryGlintSFX)
	{
		UGameplayStatics::PlaySoundAtLocation(this, ParryGlintSFX, GlintLoc, 0.85f);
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
	if (UAshenAnimInstance* AnimInst = EnsureEnemyAnimInstance())
	{
		if (AnimCastEmber)
		{
			AnimInst->PlayCombatAction(AnimCastEmber, 0.12f, 0.18f, false, 1.0f, true);
		}
	}
	if (ParryGlintSFX)
	{
		UGameplayStatics::PlaySoundAtLocation(this, ParryGlintSFX, GetActorLocation() + FVector(0.f, 0.f, 60.f), 0.75f, 0.78f);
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

	UAshenAnimInstance* AnimInst = EnsureEnemyAnimInstance();
	if (!AnimInst)
	{
		return;
	}

	if (NewPhase == EAshenCombatPhase::Windup)
	{
		bParryGlintTriggeredThisSwing = false;
		bParryTellActive = false;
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
		bParryTellActive = false;
		AnimInst->PlayCombatAction(AnimBlock, 0.12f, 0.18f, true, 1.0f, false);
	}
	else if (NewPhase == EAshenCombatPhase::Staggered)
	{
		bParryTellActive = false;
		EmberCastRemaining = 0.f;
		if (PyroCastLight) { PyroCastLight->SetIntensity(0.f); PyroCastLight->SetVisibility(false); }
		if (CombatComponent->IsPostureBroken())
		{
			AnimInst->PlayCombatAction(AnimPostureBreak, 0.10f, 0.20f, false, 1.0f, false);
		}
	}
	else if (NewPhase == EAshenCombatPhase::Idle)
	{
		bParryTellActive = false;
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

	// Capture settled ragdoll bone transforms right before disabling physics so recovery blends smoothly!
	if (UAshenAnimInstance* AnimInst = EnsureEnemyAnimInstance())
	{
		AnimInst->CaptureRagdollRecoveryPose(RecoveryDuration);
		AnimInst->SetLocomotionState(AnimIdleGuard, AnimWalkCombat, 0.f);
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
		TriggerLethalRagdollAndDismember(HitInfo);
		return;
	}

	// Live Knockdown Ragdoll check (size/strength/poise-gated — e.g. Shield Charge & Fireball!)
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

	UAshenAnimInstance* AnimInst = EnsureEnemyAnimInstance();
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

void AAshenEnemyCharacter::TriggerLethalRagdollAndDismember(const FAshenMeleeHitInfo& HitInfo)
{
	if (bIsDefeated)
	{
		return;
	}
	bIsDefeated = true;
	KnockdownState = EAshenKnockdownState::Standing;
	KnockdownElapsed = 0.f;
	RecoveryElapsed = 0.f;

	// Step 1: Stop AI movement, disable movement & capsule collision, and capture transforms BEFORE altering bones/physics
	if (AController* Ctrl = GetController())
	{
		Ctrl->StopMovement();
	}
	GetCharacterMovement()->DisableMovement();
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	const bool bEligibleDismember = HitInfo.bIsHeavy
		|| HitInfo.AttackVector == EAshenAttackVector::Overhead
		|| HitInfo.BaseDamage >= 36.f;

	const FVector KillImpulseDir = (HitInfo.SwingDirection.GetSafeNormal() + FVector(0.f, 0.f, 0.32f)).GetSafeNormal();

	FName SeveredBone = NAME_None;
	FTransform SeveredXform = GetActorTransform();
	UStaticMesh* ChunkMesh = nullptr;
	FVector ChunkImpulse = FVector::ZeroVector;
	bool bDidDecapitate = false;

	if (bEligibleDismember && GetMesh())
	{
		const bool bPreferHead = (HitInfo.AttackVector == EAshenAttackVector::Overhead)
			|| (HitInfo.HitBoneName == TEXT("head"))
			|| (HitInfo.HitBoneName == TEXT("mixamorig:Head"))
			|| (HitInfo.HitLocation.Z >= GetActorLocation().Z + 38.f)
			|| (HitInfo.HitBoneName != TEXT("lowerarm_r") && HitInfo.HitBoneName != TEXT("mixamorig:RightForeArm") && FMath::RandBool());

		auto LoadChunk = [](const TCHAR* Pkg, const TCHAR* Obj) -> UStaticMesh*
		{
			return FPackageName::DoesPackageExist(Pkg) ? LoadObject<UStaticMesh>(nullptr, Obj) : nullptr;
		};

		if (EnemyRole == EAshenEnemyRole::HeavyBrute)
		{
			if (bPreferHead && GetMesh()->GetBoneIndex(TEXT("mixamorig:Head")) != INDEX_NONE)
			{
				bDidDecapitate = true;
				SeveredBone = TEXT("mixamorig:Head");
				SeveredXform = GetMesh()->GetBoneTransform(SeveredBone);
				ChunkMesh = LoadChunk(TEXT("/Game/Art/Meshes/Dismemberment/SM_HighlandTroll_SeveredHead"),
					TEXT("/Game/Art/Meshes/Dismemberment/SM_HighlandTroll_SeveredHead.SM_HighlandTroll_SeveredHead"));
				ChunkImpulse = KillImpulseDir * 440.f + FVector(0.f, 0.f, 260.f);
			}
			else if (GetMesh()->GetBoneIndex(TEXT("mixamorig:RightForeArm")) != INDEX_NONE)
			{
				SeveredBone = TEXT("mixamorig:RightForeArm");
				SeveredXform = GetMesh()->GetBoneTransform(SeveredBone);
				ChunkMesh = LoadChunk(TEXT("/Game/Art/Meshes/Dismemberment/SM_HighlandTroll_SeveredArmR"),
					TEXT("/Game/Art/Meshes/Dismemberment/SM_HighlandTroll_SeveredArmR.SM_HighlandTroll_SeveredArmR"));
				ChunkImpulse = KillImpulseDir * 390.f + FVector(0.f, 0.f, 210.f);
			}
		}
		else if (EnemyRole == EAshenEnemyRole::PackSwarmer)
		{
			if (bPreferHead && GetMesh()->GetBoneIndex(TEXT("neck2")) != INDEX_NONE)
			{
				bDidDecapitate = true;
				SeveredBone = TEXT("neck2");
				SeveredXform = GetMesh()->GetBoneTransform(SeveredBone);
				ChunkMesh = LoadChunk(TEXT("/Game/Art/Meshes/Dismemberment/SM_AshHound_SeveredHead"),
					TEXT("/Game/Art/Meshes/Dismemberment/SM_AshHound_SeveredHead.SM_AshHound_SeveredHead"));
				ChunkImpulse = KillImpulseDir * 420.f + FVector(0.f, 0.f, 240.f);
			}
			else if (GetMesh()->GetBoneIndex(TEXT("tail2")) != INDEX_NONE)
			{
				SeveredBone = TEXT("tail2");
				SeveredXform = GetMesh()->GetBoneTransform(SeveredBone);
				ChunkMesh = LoadChunk(TEXT("/Game/Art/Meshes/Dismemberment/SM_AshHound_SeveredTail"),
					TEXT("/Game/Art/Meshes/Dismemberment/SM_AshHound_SeveredTail.SM_AshHound_SeveredTail"));
				ChunkImpulse = KillImpulseDir * 360.f + FVector(0.f, 0.f, 190.f);
			}
		}

		// Humanoid Rival / fallback bone severing
		if (SeveredBone == NAME_None)
		{
			if (bPreferHead && GetMesh()->GetBoneIndex(TEXT("head")) != INDEX_NONE)
			{
				bDidDecapitate = true;
				SeveredBone = TEXT("head");
				SeveredXform = GetMesh()->GetBoneTransform(SeveredBone);
				ChunkMesh = SeveredHelmMesh;
				ChunkImpulse = KillImpulseDir * 440.f + FVector(0.f, 0.f, 260.f);
			}
			else if (GetMesh()->GetBoneIndex(TEXT("lowerarm_r")) != INDEX_NONE)
			{
				SeveredBone = TEXT("lowerarm_r");
				SeveredXform = GetMesh()->GetBoneTransform(SeveredBone);
				ChunkMesh = SeveredArmRMesh;
				ChunkImpulse = KillImpulseDir * 390.f + FVector(0.f, 0.f, 210.f);
			}
		}
	}

	// Step 2: Drop Sword & Shield as physical clattering steel props
	if (WeaponMeshComp && WeaponMeshComp->GetStaticMesh())
	{
		const FTransform SwordXform = WeaponMeshComp->GetComponentTransform();
		WeaponMeshComp->SetVisibility(false);
		SpawnSeveredPhysicsChunk(WeaponMeshComp->GetStaticMesh(), SwordXform, KillImpulseDir * 240.f + FVector(0.f, 0.f, 160.f));
	}
	if (ShieldMeshComp && ShieldMeshComp->GetStaticMesh())
	{
		const FTransform ShieldXform = ShieldMeshComp->GetComponentTransform();
		ShieldMeshComp->SetVisibility(false);
		SpawnSeveredPhysicsChunk(ShieldMeshComp->GetStaticMesh(), ShieldXform, (-KillImpulseDir) * 180.f + FVector(0.f, 0.f, 120.f));
	}

	if (GetMesh())
	{
		// Step 3: Activate ragdoll physics FIRST before terminating/breaking severed bone physics
		GetMesh()->bPauseAnims = false;
		GetMesh()->SetCollisionProfileName(TEXT("Ragdoll"));
		GetMesh()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		GetMesh()->SetAllBodiesSimulatePhysics(true);
		GetMesh()->SetSimulatePhysics(true);
		GetMesh()->WakeAllRigidBodies();

		// Step 4: Sever constraint, terminate bodies below severed bone, hide bone (PBO_None), hide helm slot on decapitation, spawn single chunk
		if (SeveredBone != NAME_None)
		{
			LastSeveredBone = SeveredBone;
			GetMesh()->BreakConstraint(FVector::ZeroVector, SeveredXform.GetLocation(), SeveredBone);
			GetMesh()->TermBodiesBelow(SeveredBone);
			GetMesh()->UpdateMeshForBrokenConstraints();
			GetMesh()->HideBoneByName(SeveredBone, PBO_None);

			if (bDidDecapitate && HelmMeshComp && HelmMeshComp->GetSkeletalMeshAsset())
			{
				HelmMeshComp->SetVisibility(false);
			}
			if (ChunkMesh)
			{
				SpawnSeveredPhysicsChunk(ChunkMesh, SeveredXform, ChunkImpulse);
			}
		}

		// Step 5: Flush bone visibility immediately to render buffers & apply torso impulse
		GetMesh()->RefreshBoneTransforms(nullptr);
		GetMesh()->MarkRenderDynamicDataDirty();
		for (USkeletalMeshComponent* Slot : { HelmMeshComp.Get(), CuirassMeshComp.Get(), ArmsMeshComp.Get(), GreavesMeshComp.Get() })
		{
			if (Slot && Slot->GetSkeletalMeshAsset())
			{
				Slot->MarkRenderDynamicDataDirty();
			}
		}

		const FName TargetBone = (GetMesh()->GetBoneIndex(TEXT("spine_02")) != INDEX_NONE) ? FName(TEXT("spine_02")) : NAME_None;
		GetMesh()->AddImpulse(KillImpulseDir * 520.f, TargetBone, true);
	}

	OnEnemyDefeated.Broadcast(this);
}

void AAshenEnemyCharacter::SpawnSeveredPhysicsChunk(UStaticMesh* ChunkMesh, const FTransform& WorldXform, const FVector& Impulse)
{
	if (!ChunkMesh || !GetWorld())
	{
		return;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AStaticMeshActor* Chunk = GetWorld()->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), WorldXform, Params);
	if (!Chunk)
	{
		return;
	}

	Chunk->SetMobility(EComponentMobility::Movable);
	if (UStaticMeshComponent* SMC = Chunk->GetStaticMeshComponent())
	{
		SMC->SetStaticMesh(ChunkMesh);
		SMC->SetCollisionProfileName(TEXT("PhysicsActor"));
		SMC->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		SMC->SetSimulatePhysics(true);
		SMC->AddImpulse(Impulse, NAME_None, true);
		SMC->AddAngularImpulseInDegrees(FVector(FMath::RandRange(-420.f, 420.f), FMath::RandRange(-420.f, 420.f), FMath::RandRange(-360.f, 360.f)), NAME_None, true);
	}
	Chunk->SetLifeSpan(25.f);
	SpawnedDebrisActors.Add(Chunk);
}

int32 AAshenEnemyCharacter::GetSpawnedDebrisCount() const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<AActor>& Debris : SpawnedDebrisActors)
	{
		if (Debris.IsValid())
		{
			Count++;
		}
	}
	return Count;
}

void AAshenEnemyCharacter::RespawnForNewDuel()
{
	for (TWeakObjectPtr<AActor>& Debris : SpawnedDebrisActors)
	{
		if (Debris.IsValid())
		{
			Debris->Destroy();
		}
	}
	SpawnedDebrisActors.Reset();

	bIsDefeated = false;
	bPlayingLocomotionWalk = false;
	KnockdownState = EAshenKnockdownState::Standing;
	KnockdownElapsed = 0.f;
	RecoveryElapsed = 0.f;
	FlinchTimer = 0.f;
	LastSeveredBone = NAME_None;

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
		for (const TCHAR* BName : { TEXT("head"), TEXT("lowerarm_r"), TEXT("mixamorig:Head"), TEXT("mixamorig:RightForeArm"), TEXT("neck2"), TEXT("tail2") })
		{
			if (GetMesh()->GetBoneIndex(BName) != INDEX_NONE)
			{
				GetMesh()->UnHideBoneByName(BName);
			}
		}
		GetMesh()->RecreatePhysicsState();
		GetMesh()->ResetAnimInstanceDynamics(ETeleportType::ResetPhysics);
	}

	auto RestoreSlot = [](USkeletalMeshComponent* SlotComp, bool bVisible)
	{
		if (SlotComp && SlotComp->GetSkeletalMeshAsset())
		{
			SlotComp->SetVisibility(bVisible);
		}
	};
	RestoreSlot(HelmMeshComp, !bHasWaveConfig || ActiveWaveConfig.bShowHelm);
	RestoreSlot(CuirassMeshComp, true);
	RestoreSlot(ArmsMeshComp, true);
	RestoreSlot(GreavesMeshComp, true);

	if (WeaponMeshComp) { WeaponMeshComp->SetVisibility(true); }
	if (ShieldMeshComp) { ShieldMeshComp->SetVisibility(bEquipShield); }

	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	SetActorTransform(InitialSpawnTransform, false, nullptr, ETeleportType::TeleportPhysics);
	GetCharacterMovement()->SetMovementMode(MOVE_Walking);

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

	if (UAshenAnimInstance* AnimInst = EnsureEnemyAnimInstance())
	{
		AnimInst->ResetAnimState();
		AnimInst->SetLocomotionState(AnimIdleGuard, AnimWalkCombat, 0.f);
	}

	if (GetMesh())
	{
		GetMesh()->RefreshBoneTransforms(nullptr);
		GetMesh()->MarkRenderDynamicDataDirty();
		for (USkeletalMeshComponent* Slot : { HelmMeshComp.Get(), CuirassMeshComp.Get(), ArmsMeshComp.Get(), GreavesMeshComp.Get() })
		{
			if (Slot && Slot->GetSkeletalMeshAsset())
			{
				Slot->MarkRenderDynamicDataDirty();
			}
		}
	}
}
