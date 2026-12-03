// Copyright Ashen Spire. All Rights Reserved.

#include "AshenEnemyCharacter.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimSequence.h"
#include "AshenAIController.h"
#include "AshenAnimInstance.h"
#include "AshenAttributeSet.h"
#include "AshenCombatModule.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "WeaponDataAsset.h"

AAshenEnemyCharacter::AAshenEnemyCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	// 184cm Gothic Plate Swordsman capsule
	GetCapsuleComponent()->InitCapsuleSize(40.f, 92.f);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	GetCharacterMovement()->bOrientRotationToMovement = false;
	GetCharacterMovement()->bUseControllerDesiredRotation = true;
	GetCharacterMovement()->RotationRate = FRotator(0.f, 480.f, 0.f);
	GetCharacterMovement()->MaxWalkSpeed = 300.f;
	GetCharacterMovement()->BrakingDecelerationWalking = 1800.f;

	// Blender +Y forward -> UE5 -Y, so Yaw = +90 faces Actor +X! Feet grounded at capsule bottom (-92cm).
	GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, -92.f));
	GetMesh()->SetRelativeRotation(FRotator(0.f, 90.f, 0.f));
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

	HelmMeshComp    = MakeModularSlot(TEXT("HelmMeshComp"));
	CuirassMeshComp = MakeModularSlot(TEXT("CuirassMeshComp"));
	ArmsMeshComp    = MakeModularSlot(TEXT("ArmsMeshComp"));
	GreavesMeshComp = MakeModularSlot(TEXT("GreavesMeshComp"));

	WeaponMeshComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WeaponMeshComp"));
	WeaponMeshComp->SetupAttachment(GetMesh());
	WeaponMeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WeaponMeshComp->SetCastShadow(true);

	ShieldMeshComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ShieldMeshComp"));
	ShieldMeshComp->SetupAttachment(GetMesh());
	ShieldMeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ShieldMeshComp->SetCastShadow(true);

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

	// Reset to canonical 60 FPS baseline profiles before any wave multiplier is applied
	// A_Enemy_SlashRight / SlashLeft: 60f (1.00s): 28f Windup (0.47s), 12f Active (0.20s), 20f Recovery (0.33s)
	EnemyWeapon->SlashRightProfile = FAshenAttackProfile();
	EnemyWeapon->SlashRightProfile.WindupTime = 0.47f;
	EnemyWeapon->SlashRightProfile.ActiveTime = 0.20f;
	EnemyWeapon->SlashRightProfile.RecoveryTime = 0.33f;
	EnemyWeapon->SlashRightProfile.BaseDamage = 24.f;
	EnemyWeapon->SlashRightProfile.PostureDamage = 26.f;
	EnemyWeapon->SlashRightProfile.ReachCm = 175.f;
	EnemyWeapon->SlashRightProfile.SweepRadiusCm = 28.f;
	EnemyWeapon->SlashRightProfile.ForwardLungeImpulse = 140.f;
	EnemyWeapon->SlashLeftProfile = EnemyWeapon->SlashRightProfile;

	// A_Enemy_Thrust: 54f (0.90s): 24f Windup (0.40s), 12f Active (0.20s), 18f Recovery (0.30s)
	EnemyWeapon->ThrustProfile = FAshenAttackProfile();
	EnemyWeapon->ThrustProfile.WindupTime = 0.40f;
	EnemyWeapon->ThrustProfile.ActiveTime = 0.20f;
	EnemyWeapon->ThrustProfile.RecoveryTime = 0.30f;
	EnemyWeapon->ThrustProfile.BaseDamage = 22.f;
	EnemyWeapon->ThrustProfile.PostureDamage = 22.f;
	EnemyWeapon->ThrustProfile.ReachCm = 195.f;
	EnemyWeapon->ThrustProfile.SweepRadiusCm = 22.f;
	EnemyWeapon->ThrustProfile.ForwardLungeImpulse = 210.f;

	// A_Enemy_Overhead: 72f (1.20s): 36f Windup (0.60s), 14f Active (0.23s), 22f Recovery (0.37s)
	EnemyWeapon->OverheadProfile = FAshenAttackProfile();
	EnemyWeapon->OverheadProfile.WindupTime = 0.60f;
	EnemyWeapon->OverheadProfile.ActiveTime = 0.23f;
	EnemyWeapon->OverheadProfile.RecoveryTime = 0.37f;
	EnemyWeapon->OverheadProfile.BaseDamage = 36.f;
	EnemyWeapon->OverheadProfile.PostureDamage = 44.f;
	EnemyWeapon->OverheadProfile.ReachCm = 180.f;
	EnemyWeapon->OverheadProfile.SweepRadiusCm = 26.f;
	EnemyWeapon->OverheadProfile.ForwardLungeImpulse = 170.f;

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
	if (GetMesh() && FPackageName::DoesPackageExist(TEXT("/Game/Art/Characters/Enemy_Swordsman/SKM_Enemy_Swordsman")))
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

	const bool bHasHelm = SetupModularSlot(
		HelmMeshComp,
		TEXT("/Game/Art/Characters/Enemy_Swordsman/SKM_Rival_Helm"),
		TEXT("/Game/Art/Characters/Enemy_Swordsman/SKM_Rival_Helm.SKM_Rival_Helm"));
	const bool bHasCuirass = SetupModularSlot(
		CuirassMeshComp,
		TEXT("/Game/Art/Characters/Enemy_Swordsman/SKM_Rival_Cuirass"),
		TEXT("/Game/Art/Characters/Enemy_Swordsman/SKM_Rival_Cuirass.SKM_Rival_Cuirass"));
	const bool bHasArms = SetupModularSlot(
		ArmsMeshComp,
		TEXT("/Game/Art/Characters/Enemy_Swordsman/SKM_Rival_Arms"),
		TEXT("/Game/Art/Characters/Enemy_Swordsman/SKM_Rival_Arms.SKM_Rival_Arms"));
	const bool bHasGreaves = SetupModularSlot(
		GreavesMeshComp,
		TEXT("/Game/Art/Characters/Enemy_Swordsman/SKM_Rival_Greaves"),
		TEXT("/Game/Art/Characters/Enemy_Swordsman/SKM_Rival_Greaves.SKM_Rival_Greaves"));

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
			WeaponMeshComp->SetStaticMesh(SwordMesh);
			const FName Sock = GetMesh()->DoesSocketExist(TEXT("weapon_r_socket")) ? TEXT("weapon_r_socket") : TEXT("weapon_r");
			WeaponMeshComp->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, Sock);
			WeaponMeshComp->SetRelativeLocation(FVector::ZeroVector);
			WeaponMeshComp->SetRelativeRotation(FRotator::ZeroRotator);
			WeaponMeshComp->SetRelativeScale3D(FVector(1.0f));
		}
	}

	if (ShieldMeshComp && FPackageName::DoesPackageExist(TEXT("/Game/Art/Meshes/Weapons/SM_Shield_KnightHeater_01")))
	{
		if (UStaticMesh* ShieldMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Art/Meshes/Weapons/SM_Shield_KnightHeater_01.SM_Shield_KnightHeater_01")))
		{
			ShieldMeshComp->SetStaticMesh(ShieldMesh);
			const FName Sock = GetMesh()->DoesSocketExist(TEXT("shield_l_socket")) ? TEXT("shield_l_socket") : TEXT("shield_l");
			ShieldMeshComp->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, Sock);
			ShieldMeshComp->SetRelativeLocation(FVector::ZeroVector);
			ShieldMeshComp->SetRelativeRotation(FRotator::ZeroRotator);
			ShieldMeshComp->SetRelativeScale3D(FVector(1.0f));
		}
	}

	auto SafeLoadAnim = [](const TCHAR* PkgPath, const TCHAR* ObjPath) -> UAnimSequence*
	{
		return FPackageName::DoesPackageExist(PkgPath) ? LoadObject<UAnimSequence>(nullptr, ObjPath) : nullptr;
	};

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

	if (FPackageName::DoesPackageExist(TEXT("/Game/Art/Meshes/Dismemberment/SM_Enemy_SeveredHelm_01")))
	{
		SeveredHelmMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Art/Meshes/Dismemberment/SM_Enemy_SeveredHelm_01.SM_Enemy_SeveredHelm_01"));
	}
	if (FPackageName::DoesPackageExist(TEXT("/Game/Art/Meshes/Dismemberment/SM_Enemy_SeveredArmR_01")))
	{
		SeveredArmRMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Art/Meshes/Dismemberment/SM_Enemy_SeveredArmR_01.SM_Enemy_SeveredArmR_01"));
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
		if (UWeaponDataAsset* Weapon = Cast<UWeaponDataAsset>(CombatComponent->EquippedWeapon))
		{
			const float SpeedScale = FMath::Clamp(ActiveWaveConfig.AttackSpeedScale, 0.5f, 2.0f);
			auto ScaleProfile = [&](FAshenAttackProfile& Prof)
			{
				Prof.WindupTime = FMath::Max(0.10f, Prof.WindupTime / SpeedScale);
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

	// Only hide HelmMeshComp when modular SKM is loaded — never hide 'head' bone on monolithic SKM_Enemy_Swordsman!
	if (HelmMeshComp && HelmMeshComp->GetSkeletalMeshAsset())
	{
		HelmMeshComp->SetVisibility(!bIsDefeated && ActiveWaveConfig.bShowHelm);
	}

	ApplyMaterialTintToMesh(GetMesh(), ActiveWaveConfig.ArmorTint, ActiveWaveConfig.TrimTint, ActiveWaveConfig.bUseArmorTint);
	ApplyMaterialTintToMesh(HelmMeshComp, ActiveWaveConfig.ArmorTint, ActiveWaveConfig.TrimTint, ActiveWaveConfig.bUseArmorTint);
	ApplyMaterialTintToMesh(CuirassMeshComp, ActiveWaveConfig.ArmorTint, ActiveWaveConfig.TrimTint, ActiveWaveConfig.bUseArmorTint);
	ApplyMaterialTintToMesh(ArmsMeshComp, ActiveWaveConfig.ArmorTint, ActiveWaveConfig.TrimTint, ActiveWaveConfig.bUseArmorTint);
	ApplyMaterialTintToMesh(GreavesMeshComp, ActiveWaveConfig.ArmorTint, ActiveWaveConfig.TrimTint, ActiveWaveConfig.bUseArmorTint);
	ApplyMaterialTintToMesh(ShieldMeshComp, ActiveWaveConfig.ArmorTint, ActiveWaveConfig.TrimTint, ActiveWaveConfig.bUseArmorTint);

	if (AAshenAIController* AI = Cast<AAshenAIController>(GetController()))
	{
		AI->ApplyWaveConfig(ActiveWaveConfig);
	}
}

void AAshenEnemyCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (bIsDefeated || !CombatComponent || !GetMesh())
	{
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

	if (UAshenAnimInstance* AnimInst = EnsureEnemyAnimInstance())
	{
		const float MaxSpd = GetCharacterMovement() ? FMath::Max(100.f, GetCharacterMovement()->MaxWalkSpeed) : 300.f;
		const float MoveNorm = (CombatComponent->GetPhase() == EAshenCombatPhase::Idle && FlinchTimer <= 0.f)
			? FMath::Clamp(GetVelocity().Size2D() / MaxSpd, 0.f, 1.f)
			: 0.f;
		bPlayingLocomotionWalk = (MoveNorm > 0.1f);
		AnimInst->SetLocomotionState(AnimIdleGuard, AnimWalkCombat, MoveNorm);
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
			const float TargetDur = FMath::Max(0.2f, (Prof.WindupTime + Prof.ActiveTime + Prof.RecoveryTime) / FMath::Max(0.25f, SpeedMult));
			const float Rate = FMath::Max(0.05f, Anim->GetPlayLength()) / TargetDur;
			AnimInst->PlayCombatAction(Anim, 0.09f, 0.14f, false, Rate, false);
		}
	}
	else if (NewPhase == EAshenCombatPhase::Blocking)
	{
		AnimInst->PlayCombatAction(AnimBlock, 0.09f, 0.14f, true, 1.0f, false);
	}
	else if (NewPhase == EAshenCombatPhase::Staggered)
	{
		if (CombatComponent->IsPostureBroken())
		{
			AnimInst->PlayCombatAction(AnimPostureBreak, 0.08f, 0.16f, false, 1.0f, false);
		}
	}
	else if (NewPhase == EAshenCombatPhase::Idle)
	{
		AnimInst->ReturnToLocomotion(0.16f);
	}
}

void AAshenEnemyCharacter::HandleReceivedHit(const FAshenMeleeHitInfo& HitInfo, EAshenHitOutcome Outcome)
{
	if (bIsDefeated)
	{
		return;
	}

	if (Outcome == EAshenHitOutcome::LethalHit)
	{
		TriggerLethalRagdollAndDismember(HitInfo);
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
			|| (HitInfo.HitLocation.Z >= GetActorLocation().Z + 38.f)
			|| (HitInfo.HitBoneName != TEXT("lowerarm_r") && FMath::RandBool());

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
		GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, -92.f));
		GetMesh()->SetRelativeRotation(FRotator(0.f, 90.f, 0.f));
		GetMesh()->UnHideBoneByName(TEXT("head"));
		GetMesh()->UnHideBoneByName(TEXT("lowerarm_r"));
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
	if (ShieldMeshComp) { ShieldMeshComp->SetVisibility(true); }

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
