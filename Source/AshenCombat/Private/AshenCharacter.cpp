// Copyright Ashen Spire. All Rights Reserved.

#include "AshenCharacter.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimSequence.h"
#include "AshenAnimInstance.h"
#include "AshenAttributeSet.h"
#include "AshenCombatComponent.h"
#include "AshenCombatModule.h"
#include "AshenEnemyCharacter.h"
#include "AshenGameMode.h"
#include "AshenSkillComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "Sound/SoundBase.h"
#include "WeaponDataAsset.h"

AAshenCharacter::AAshenCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	// Human scale capsule: 180cm tall, 168cm eye height (90 half-height + 78 camera Z)
	GetCapsuleComponent()->InitCapsuleSize(38.f, 90.f);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = true;
	bUseControllerRotationRoll = false;

	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
	GetCharacterMovement()->JumpZVelocity = 435.f;
	GetCharacterMovement()->AirControl = 0.28f;
	GetCharacterMovement()->BrakingDecelerationWalking = 2300.f;

	// First-Person Camera (168cm above floor)
	FirstPersonCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
	FirstPersonCamera->SetupAttachment(GetCapsuleComponent());
	FirstPersonCamera->SetRelativeLocation(FVector(0.f, 0.f, 78.f));
	FirstPersonCamera->bUsePawnControlRotation = true;
	FirstPersonCamera->FieldOfView = BaseFOV;

	// Anti-Clipping Viewmodel Root attached to First-Person Camera
	ViewmodelRoot = CreateDefaultSubobject<USceneComponent>(TEXT("ViewmodelRoot"));
	ViewmodelRoot->SetupAttachment(FirstPersonCamera);
	ViewmodelRoot->SetRelativeLocation(FVector::ZeroVector);

	// Rigged First-Person Armored Knight Arms (Blender +Y -> UE5 -Y, so Yaw=+90 points straight forward along Camera +X!)
	FirstPersonArmsMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("FirstPersonArmsMesh"));
	FirstPersonArmsMesh->SetupAttachment(ViewmodelRoot);
	FirstPersonArmsMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FirstPersonArmsMesh->SetCastShadow(false);
	FirstPersonArmsMesh->SetOnlyOwnerSee(true);
	FirstPersonArmsMesh->SetRelativeLocation(FVector(5.f, 0.f, -22.f));
	FirstPersonArmsMesh->SetRelativeRotation(FRotator(0.f, 90.f, 0.f));
	FirstPersonArmsMesh->SetRelativeScale3D(FVector(0.48f));

	// Right-Hand Knight Longsword Viewmodel (attaches to weapon_r socket when skeletal arms are loaded)
	WeaponMeshComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WeaponMeshComp"));
	WeaponMeshComp->SetupAttachment(ViewmodelRoot);
	WeaponMeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WeaponMeshComp->SetCastShadow(false);
	WeaponMeshComp->SetRelativeScale3D(FVector(0.42f));

	// Left-Hand Knight Heater Shield Viewmodel (attaches to shield_l socket when skeletal arms are loaded)
	ShieldMeshComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ShieldMeshComp"));
	ShieldMeshComp->SetupAttachment(ViewmodelRoot);
	ShieldMeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ShieldMeshComp->SetCastShadow(false);
	ShieldMeshComp->SetRelativeScale3D(FVector(0.42f));

	// GAS AbilitySystemComponent + 10-Stat AttributeSet
	AbilitySystemComponent = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AttributeSet = CreateDefaultSubobject<UAshenAttributeSet>(TEXT("AttributeSet"));

	// Branching Combo Flow Combat Component + 4-Slot GAS Active Skill Component
	CombatComponent = CreateDefaultSubobject<UAshenCombatComponent>(TEXT("CombatComponent"));
	SkillComponent = CreateDefaultSubobject<UAshenSkillComponent>(TEXT("SkillComponent"));

	// Stage 1 Greybox Sword-Tip Flame Gather Visuals (visible only during R Blade Fireball windup)
	FireballGatherMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FireballGatherMesh"));
	FireballGatherMesh->SetupAttachment(FirstPersonCamera);
	FireballGatherMesh->SetRelativeLocation(FVector(74.f, 10.f, -7.f));
	FireballGatherMesh->SetRelativeScale3D(FVector(0.05f));
	FireballGatherMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FireballGatherMesh->SetCastShadow(false);
	FireballGatherMesh->SetVisibility(false);
	if (UStaticMesh* SphereMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")))
	{
		FireballGatherMesh->SetStaticMesh(SphereMesh);
	}
	if (FPackageName::DoesPackageExist(TEXT("/Game/Art/Materials/M_Ashen_EmberGlow")))
	{
		if (UMaterialInterface* EmberMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Art/Materials/M_Ashen_EmberGlow.M_Ashen_EmberGlow")))
		{
			FireballGatherMesh->SetMaterial(0, EmberMat);
		}
	}

	FireballGatherLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("FireballGatherLight"));
	FireballGatherLight->SetupAttachment(FireballGatherMesh);
	FireballGatherLight->SetLightColor(FLinearColor(1.0f, 0.40f, 0.08f));
	FireballGatherLight->SetIntensity(0.f);
	FireballGatherLight->SetAttenuationRadius(260.f);
	FireballGatherLight->SetCastShadows(false);
	FireballGatherLight->SetVisibility(false);

	// Stage 1 Greybox Frost Aura Glow (visible while F Frost Aura is pulsing)
	FrostAuraLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("FrostAuraLight"));
	FrostAuraLight->SetupAttachment(GetCapsuleComponent());
	FrostAuraLight->SetRelativeLocation(FVector(0.f, 0.f, -35.f));
	FrostAuraLight->SetLightColor(FLinearColor(0.28f, 0.82f, 1.0f));
	FrostAuraLight->SetIntensity(0.f);
	FrostAuraLight->SetAttenuationRadius(540.f);
	FrostAuraLight->SetCastShadows(false);
	FrostAuraLight->SetVisibility(false);

	// Stage 2 MetaSound Movement Foley SFX
	SFX_FootstepStone = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/MetaSounds/MS_Ashen_FootstepStone.MS_Ashen_FootstepStone")));
	SFX_DodgeWhoosh   = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/MetaSounds/MS_Ashen_DodgeWhoosh.MS_Ashen_DodgeWhoosh")));
}

void AAshenCharacter::BeginPlay()
{
	Super::BeginPlay();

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
	}
	if (CombatComponent)
	{
		CombatComponent->InitializeCombat(AbilitySystemComponent, AttributeSet);
		CombatComponent->OnHitImpact.AddUObject(this, &AAshenCharacter::HandleHitImpact);
		CombatComponent->OnReceivedHit.AddUObject(this, &AAshenCharacter::HandleReceivedHit);
		CombatComponent->OnCombatPhaseChanged.AddUObject(this, &AAshenCharacter::HandleCombatPhaseChanged);
	}
	if (SkillComponent)
	{
		SkillComponent->InitializeSkills(AbilitySystemComponent, AttributeSet, CombatComponent);
		SkillComponent->OnSkillCameraImpulse.AddUObject(this, &AAshenCharacter::HandleSkillCameraImpulse);
	}

	RefreshWeaponVisuals();

	if (APlayerController* PC = Cast<APlayerController>(Controller))
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
		{
			BuildDefaultInputBindings();
			if (DefaultMappingContext)
			{
				Subsystem->AddMappingContext(DefaultMappingContext, 0);
			}
		}
	}
}

FString AAshenCharacter::GetSleeveAssetPathForStyle(EAshenFPSleeveStyle Style)
{
	// Stage 2 uses our hero sculpted SKM_FP_KnightArms; non-plate gear sleeve meshes
	// will plug straight into these enum slots during Stage 3 equipment production.
	switch (Style)
	{
	case EAshenFPSleeveStyle::RecruitLeather:
	case EAshenFPSleeveStyle::MageWraps:
	case EAshenFPSleeveStyle::VillageCloth:
	case EAshenFPSleeveStyle::KnightPlate:
	default:
		return TEXT("/Game/Art/Characters/FP_Knight/SKM_FP_KnightArms");
	}
}

FString AAshenCharacter::GetFPSleeveStyleDisplayName() const
{
	switch (CurrentSleeveStyle)
	{
	case EAshenFPSleeveStyle::RecruitLeather: return TEXT("Recruit Leather");
	case EAshenFPSleeveStyle::MageWraps:      return TEXT("Mage Wraps");
	case EAshenFPSleeveStyle::VillageCloth:   return TEXT("Village Cloth");
	case EAshenFPSleeveStyle::KnightPlate:
	default:                                  return TEXT("Knight Plate");
	}
}

bool AAshenCharacter::SetFPSleeveStyle(EAshenFPSleeveStyle NewStyle)
{
	CurrentSleeveStyle = NewStyle;
	RefreshWeaponVisuals();
	return bUsingSkeletalArms;
}

EAshenFPSleeveStyle AAshenCharacter::CycleFPSleeveStyle()
{
	const uint8 NextIdx = (static_cast<uint8>(CurrentSleeveStyle) + 1) % 4;
	SetFPSleeveStyle(static_cast<EAshenFPSleeveStyle>(NextIdx));
	if (CombatComponent)
	{
		CombatComponent->RecordCombatEvent(FString::Printf(TEXT("FP SLEEVES: %s"), *GetFPSleeveStyleDisplayName().ToUpper()));
	}
	return CurrentSleeveStyle;
}

bool AAshenCharacter::TriggerWeaponInspect()
{
	if (!CombatComponent || CombatComponent->IsDead() || CombatComponent->GetPhase() != EAshenCombatPhase::Idle)
	{
		return false;
	}
	if (bIsSprinting || (SkillComponent && SkillComponent->IsAnyBlockingSkillActive()))
	{
		return false;
	}
	const UWeaponDataAsset* Weapon = CombatComponent->GetEquippedWeapon();
	if (!Weapon)
	{
		return false;
	}

	bIsPlayingIdleFidget = false;
	IdleFidgetRemainingSeconds = 0.f;
	CalmIdleSeconds = 0.f;

	float InspectLen = 3.0f;
	if (bUsingSkeletalArms && FirstPersonArmsMesh)
	{
		if (UAnimSequence* InspectAnim = Weapon->AnimInspect.LoadSynchronous())
		{
			InspectLen = FMath::Max(0.25f, InspectAnim->GetPlayLength());
			if (UAshenAnimInstance* AnimInst = Cast<UAshenAnimInstance>(FirstPersonArmsMesh->GetAnimInstance()))
			{
				FirstPersonArmsMesh->bPauseAnims = false;
				AnimInst->SetHoldAtApex(false);
				AnimInst->PlayCombatAction(InspectAnim, 0.10f, 0.16f, false, 1.0f, false);
			}
		}
	}

	bIsInspectingWeapon = true;
	InspectRemainingSeconds = InspectLen;
	PlayMovementSFX(Weapon->SFX_WeaponInspect, 0.85f, 0.96f, 1.04f);
	CombatComponent->RecordCombatEvent(TEXT("WEAPON INSPECT"));
	return true;
}

void AAshenCharacter::CancelInspectOrFidget(float BlendOutTime)
{
	const bool bWasPlaying = bIsInspectingWeapon || bIsPlayingIdleFidget;
	bIsInspectingWeapon = false;
	InspectRemainingSeconds = 0.f;
	bIsPlayingIdleFidget = false;
	IdleFidgetRemainingSeconds = 0.f;
	CalmIdleSeconds = 0.f;

	if (bWasPlaying && bUsingSkeletalArms && FirstPersonArmsMesh)
	{
		if (UAshenAnimInstance* AnimInst = Cast<UAshenAnimInstance>(FirstPersonArmsMesh->GetAnimInstance()))
		{
			AnimInst->ReturnToLocomotion(BlendOutTime);
		}
	}
}

void AAshenCharacter::RefreshWeaponVisuals()
{
	const UWeaponDataAsset* Weapon = CombatComponent ? CombatComponent->GetEquippedWeapon() : nullptr;
	if (!Weapon)
	{
		return;
	}

	const FString DesiredPkg = GetSleeveAssetPathForStyle(CurrentSleeveStyle);
	const FString DesiredObj = DesiredPkg + TEXT(".") + FPackageName::GetShortName(DesiredPkg);
	USkeletalMesh* ArmsSKM = FPackageName::DoesPackageExist(DesiredPkg)
		? LoadObject<USkeletalMesh>(nullptr, *DesiredObj)
		: nullptr;
	if (!ArmsSKM && FPackageName::DoesPackageExist(TEXT("/Game/Art/Characters/FP_Knight/SKM_FP_KnightArms")))
	{
		ArmsSKM = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Art/Characters/FP_Knight/SKM_FP_KnightArms.SKM_FP_KnightArms"));
	}
	if (ArmsSKM && FirstPersonArmsMesh)
	{
		FirstPersonArmsMesh->SetSkeletalMeshAsset(ArmsSKM);
		if (FirstPersonArmsMesh->GetAnimClass() != UAshenAnimInstance::StaticClass())
		{
			FirstPersonArmsMesh->SetAnimInstanceClass(UAshenAnimInstance::StaticClass());
		}
		FirstPersonArmsMesh->SetVisibility(true);
		bUsingSkeletalArms = true;

		const FName WeaponSocket = FirstPersonArmsMesh->DoesSocketExist(TEXT("weapon_r_socket")) ? TEXT("weapon_r_socket") : TEXT("weapon_r");
		if (FirstPersonArmsMesh->DoesSocketExist(WeaponSocket))
		{
			WeaponMeshComp->AttachToComponent(FirstPersonArmsMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, WeaponSocket);
			WeaponMeshComp->SetRelativeLocation(FVector::ZeroVector);
			WeaponMeshComp->SetRelativeRotation(FRotator::ZeroRotator);
			WeaponMeshComp->SetRelativeScale3D(FVector(1.0f));
		}
		const FName ShieldSocket = FirstPersonArmsMesh->DoesSocketExist(TEXT("shield_l_socket")) ? TEXT("shield_l_socket") : TEXT("shield_l");
		if (FirstPersonArmsMesh->DoesSocketExist(ShieldSocket))
		{
			ShieldMeshComp->AttachToComponent(FirstPersonArmsMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, ShieldSocket);
			ShieldMeshComp->SetRelativeLocation(FVector::ZeroVector);
			ShieldMeshComp->SetRelativeRotation(FRotator::ZeroRotator);
			ShieldMeshComp->SetRelativeScale3D(FVector(1.0f));
		}

		if (UAshenAnimInstance* AnimInst = Cast<UAshenAnimInstance>(FirstPersonArmsMesh->GetAnimInstance()))
		{
			AnimInst->SetLocomotionState(Weapon->AnimIdle.LoadSynchronous(), nullptr, 0.f);
		}
	}
	else
	{
		bUsingSkeletalArms = false;
		if (FirstPersonArmsMesh)
		{
			FirstPersonArmsMesh->SetVisibility(false);
		}
	}

	UStaticMesh* SwordMesh = nullptr;
	if (bUseFormaTestSword)
	{
		SwordMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Art/Meshes/Weapons/SM_Weapon_KnightLongsword_FormaTest.SM_Weapon_KnightLongsword_FormaTest"));
	}
	if (!SwordMesh)
	{
		SwordMesh = Weapon->WeaponMesh.LoadSynchronous();
	}
	if (SwordMesh)
	{
		WeaponMeshComp->SetStaticMesh(SwordMesh);
	}
	if (Weapon->bHasOffhandShield)
	{
		if (UStaticMesh* ShieldMesh = Weapon->OffhandShieldMesh.LoadSynchronous())
		{
			ShieldMeshComp->SetStaticMesh(ShieldMesh);
			ShieldMeshComp->SetVisibility(true);
		}
	}
	else
	{
		ShieldMeshComp->SetVisibility(false);
	}
}

void AAshenCharacter::HandleCombatPhaseChanged(EAshenCombatPhase NewPhase, EAshenAttackVector AttackVector)
{
	if (!CombatComponent)
	{
		return;
	}

	const UWeaponDataAsset* Weapon = CombatComponent->GetEquippedWeapon();
	if (!Weapon)
	{
		return;
	}

	const FAshenComboNode* ActiveNode = CombatComponent->GetActiveComboNode();
	const float WeightScale = ActiveNode ? ActiveNode->ProceduralWeightScale : 1.0f;

	// Directional camera torque & shield bash punch work even if skeletal arms aren't present
	if (NewPhase == EAshenCombatPhase::Active)
	{
		if (AttackVector == EAshenAttackVector::SlashRight)      { CameraPunchRoll = +2.8f * WeightScale; CameraPunchPitch = -0.8f * WeightScale; }
		else if (AttackVector == EAshenAttackVector::SlashLeft)  { CameraPunchRoll = -2.8f * WeightScale; CameraPunchPitch = -0.8f * WeightScale; }
		else if (AttackVector == EAshenAttackVector::Overhead)   { CameraPunchPitch = -3.8f * WeightScale; }
		else if (AttackVector == EAshenAttackVector::Thrust)     { CameraPunchPitch = -1.5f * WeightScale; CameraPunchRoll = +0.9f * WeightScale; }
		else if (AttackVector == EAshenAttackVector::ShieldBash)
		{
			BashPunchAlpha = 1.0f;
			CameraPunchPitch = -2.6f * WeightScale;
			CameraPunchRoll = +3.2f * WeightScale;
		}
	}

	if (!bUsingSkeletalArms || !FirstPersonArmsMesh)
	{
		return;
	}

	if (FirstPersonArmsMesh->GetAnimClass() != UAshenAnimInstance::StaticClass())
	{
		FirstPersonArmsMesh->SetAnimInstanceClass(UAshenAnimInstance::StaticClass());
	}
	UAshenAnimInstance* AnimInst = Cast<UAshenAnimInstance>(FirstPersonArmsMesh->GetAnimInstance());
	if (!AnimInst)
	{
		return;
	}

	const float SpeedMult = AttributeSet ? AttributeSet->GetAttackSpeedMultiplier() : 1.0f;

	if (NewPhase == EAshenCombatPhase::Windup)
	{
		UAnimSequence* AnimToPlay = nullptr;
		float TotalDuration = 0.65f;

		if (ActiveNode)
		{
			AnimToPlay = Weapon->ResolveAnimForNode(*ActiveNode);
			TotalDuration = FMath::Max(0.15f, (ActiveNode->WindupTime + ActiveNode->ActiveTime + ActiveNode->RecoveryTime) / FMath::Max(0.25f, SpeedMult));
		}
		else
		{
			switch (AttackVector)
			{
			case EAshenAttackVector::SlashRight: AnimToPlay = Weapon->AnimSlashLeft.LoadSynchronous(); break;
			case EAshenAttackVector::SlashLeft:  AnimToPlay = Weapon->AnimSlashRight.LoadSynchronous(); break;
			case EAshenAttackVector::Thrust:     AnimToPlay = Weapon->AnimThrust.LoadSynchronous(); break;
			case EAshenAttackVector::Overhead:   AnimToPlay = Weapon->AnimOverhead.LoadSynchronous(); break;
			case EAshenAttackVector::ShieldBash: AnimToPlay = Weapon->AnimShieldBash.LoadSynchronous() ? Weapon->AnimShieldBash.LoadSynchronous() : Weapon->AnimParrySnap.LoadSynchronous(); break;
			default: break;
			}
			const FAshenAttackProfile& Prof = Weapon->GetAttackProfile(AttackVector);
			TotalDuration = FMath::Max(0.15f, (Prof.WindupTime + Prof.ActiveTime + Prof.RecoveryTime) / FMath::Max(0.25f, SpeedMult));
		}

		if (AnimToPlay)
		{
			const float AnimDuration = FMath::Max(0.05f, AnimToPlay->GetPlayLength());
			const float SyncedRate = AnimDuration / TotalDuration;

			FirstPersonArmsMesh->bPauseAnims = false;
			AnimInst->SetHoldAtApex(false);
			AnimInst->PlayCombatAction(AnimToPlay, 0.07f, 0.13f, false, SyncedRate, false);
		}
	}
	else if (NewPhase == EAshenCombatPhase::Active)
	{
		FirstPersonArmsMesh->bPauseAnims = false;
		AnimInst->SetHoldAtApex(false);
		if (UAnimSequence* ActiveAnim = AnimInst->GetActiveActionSequence())
		{
			float TotalDuration = 0.65f;
			if (ActiveNode)
			{
				TotalDuration = FMath::Max(0.15f, (ActiveNode->WindupTime + ActiveNode->ActiveTime + ActiveNode->RecoveryTime) / FMath::Max(0.25f, SpeedMult));
			}
			else
			{
				const FAshenAttackProfile& Prof = Weapon->GetAttackProfile(AttackVector);
				TotalDuration = FMath::Max(0.15f, (Prof.WindupTime + Prof.ActiveTime + Prof.RecoveryTime) / FMath::Max(0.25f, SpeedMult));
			}
			AnimInst->SetActiveActionPlayRate(FMath::Max(0.05f, ActiveAnim->GetPlayLength()) / TotalDuration);
		}
		else
		{
			AnimInst->SetActiveActionPlayRate(SpeedMult);
		}
	}
	else if (NewPhase == EAshenCombatPhase::Blocking)
	{
		const bool bParrySnap = CombatComponent->IsInParryWindow();
		UAnimSequence* BlockAnim = bParrySnap
			? Weapon->AnimParrySnap.LoadSynchronous()
			: Weapon->AnimBlock.LoadSynchronous();
		if (BlockAnim)
		{
			AnimInst->SetHoldAtApex(false);
			AnimInst->PlayCombatAction(BlockAnim, 0.07f, 0.13f, !bParrySnap, 1.0f, false);
		}
	}
	else if (NewPhase == EAshenCombatPhase::Idle)
	{
		AnimInst->SetHoldAtApex(false);
		AnimInst->ReturnToLocomotion(0.13f);
	}
}

void AAshenCharacter::BuildDefaultInputBindings()
{
	if (DefaultMappingContext)
	{
		return;
	}

	auto MakeAction = [this](const TCHAR* Name, EInputActionValueType ValueType) -> UInputAction*
	{
		UInputAction* Action = NewObject<UInputAction>(this, Name);
		Action->ValueType = ValueType;
		return Action;
	};

	IA_Move          = MakeAction(TEXT("IA_Ashen_Move"),          EInputActionValueType::Axis2D);
	IA_Look          = MakeAction(TEXT("IA_Ashen_Look"),          EInputActionValueType::Axis2D);
	IA_Jump          = MakeAction(TEXT("IA_Ashen_Jump"),          EInputActionValueType::Boolean);
	IA_Sprint        = MakeAction(TEXT("IA_Ashen_Sprint"),        EInputActionValueType::Boolean);
	IA_Attack        = MakeAction(TEXT("IA_Ashen_Attack"),        EInputActionValueType::Boolean);
	IA_Block         = MakeAction(TEXT("IA_Ashen_Block"),         EInputActionValueType::Boolean);
	IA_Push          = MakeAction(TEXT("IA_Ashen_Push"),          EInputActionValueType::Boolean);
	IA_Dodge         = MakeAction(TEXT("IA_Ashen_Dodge"),         EInputActionValueType::Boolean);
	IA_Skill1        = MakeAction(TEXT("IA_Ashen_Skill1"),        EInputActionValueType::Boolean);
	IA_Skill2        = MakeAction(TEXT("IA_Ashen_Skill2"),        EInputActionValueType::Boolean);
	IA_Skill3        = MakeAction(TEXT("IA_Ashen_Skill3"),        EInputActionValueType::Boolean);
	IA_Skill4        = MakeAction(TEXT("IA_Ashen_Skill4"),        EInputActionValueType::Boolean);
	IA_RespawnDuel       = MakeAction(TEXT("IA_Ashen_RespawnDuel"),       EInputActionValueType::Boolean);
	IA_ToggleSwordAB     = MakeAction(TEXT("IA_Ashen_ToggleSwordAB"),     EInputActionValueType::Boolean);
	IA_InspectWeapon     = MakeAction(TEXT("IA_Ashen_InspectWeapon"),     EInputActionValueType::Boolean);
	IA_CycleSleeves      = MakeAction(TEXT("IA_Ashen_CycleSleeves"),      EInputActionValueType::Boolean);
	IA_ShrineInteract    = MakeAction(TEXT("IA_Ashen_ShrineInteract"),    EInputActionValueType::Boolean);
	IA_ShrineSwapLoadout = MakeAction(TEXT("IA_Ashen_ShrineSwapLoadout"), EInputActionValueType::Boolean);
	IA_ShrineRerollSeed  = MakeAction(TEXT("IA_Ashen_ShrineRerollSeed"),  EInputActionValueType::Boolean);

	DefaultMappingContext = NewObject<UInputMappingContext>(this, TEXT("IMC_AshenKnight"));

	// WASD Movement (Q / E / R / F strictly kept FREE for 4-Slot GAS Active Skills!)
	{
		FEnhancedActionKeyMapping& MapW = DefaultMappingContext->MapKey(IA_Move, EKeys::W);
		MapW.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(this));

		FEnhancedActionKeyMapping& MapS = DefaultMappingContext->MapKey(IA_Move, EKeys::S);
		MapS.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(this));
		MapS.Modifiers.Add(NewObject<UInputModifierNegate>(this));

		DefaultMappingContext->MapKey(IA_Move, EKeys::D);

		FEnhancedActionKeyMapping& MapA = DefaultMappingContext->MapKey(IA_Move, EKeys::A);
		MapA.Modifiers.Add(NewObject<UInputModifierNegate>(this));
	}

	DefaultMappingContext->MapKey(IA_Look, EKeys::Mouse2D);

	// Footwork
	DefaultMappingContext->MapKey(IA_Jump, EKeys::SpaceBar);
	DefaultMappingContext->MapKey(IA_Sprint, EKeys::LeftShift);
	DefaultMappingContext->MapKey(IA_Dodge, EKeys::LeftAlt);

	// Vermintide 2 Flow Controls
	DefaultMappingContext->MapKey(IA_Attack, EKeys::LeftMouseButton);
	DefaultMappingContext->MapKey(IA_Block, EKeys::RightMouseButton);
	DefaultMappingContext->MapKey(IA_Push, EKeys::C); // Secondary quick-push shortcut (primary is RMB+LMB)
	// 4-Slot GAS Active Skill Loadout (Q/E Main, R Subclass, F Combo)
	DefaultMappingContext->MapKey(IA_Skill1, EKeys::Q);
	DefaultMappingContext->MapKey(IA_Skill2, EKeys::E);
	DefaultMappingContext->MapKey(IA_Skill3, EKeys::R);
	DefaultMappingContext->MapKey(IA_Skill4, EKeys::F);
	DefaultMappingContext->MapKey(IA_RespawnDuel, EKeys::G);
	DefaultMappingContext->MapKey(IA_ToggleSwordAB, EKeys::T);
	DefaultMappingContext->MapKey(IA_InspectWeapon, EKeys::H);
	DefaultMappingContext->MapKey(IA_ShrineInteract, EKeys::X);
	DefaultMappingContext->MapKey(IA_ShrineSwapLoadout, EKeys::V);
	DefaultMappingContext->MapKey(IA_ShrineRerollSeed, EKeys::N);
}

void AAshenCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	BuildDefaultInputBindings();

	if (UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		EIC->BindAction(IA_Move, ETriggerEvent::Triggered, this, &AAshenCharacter::OnMove);
		EIC->BindAction(IA_Move, ETriggerEvent::Completed, this, &AAshenCharacter::OnMove);
		EIC->BindAction(IA_Look, ETriggerEvent::Triggered, this, &AAshenCharacter::OnLook);

		EIC->BindAction(IA_Jump, ETriggerEvent::Started, this, &AAshenCharacter::OnJumpPressed);
		EIC->BindAction(IA_Jump, ETriggerEvent::Completed, this, &ACharacter::StopJumping);

		EIC->BindAction(IA_Sprint, ETriggerEvent::Started, this, &AAshenCharacter::OnSprintStarted);
		EIC->BindAction(IA_Sprint, ETriggerEvent::Completed, this, &AAshenCharacter::OnSprintCompleted);

		EIC->BindAction(IA_Attack, ETriggerEvent::Started, this, &AAshenCharacter::OnAttackPressed);
		EIC->BindAction(IA_Attack, ETriggerEvent::Completed, this, &AAshenCharacter::OnAttackReleased);

		EIC->BindAction(IA_Block, ETriggerEvent::Started, this, &AAshenCharacter::OnBlockPressed);
		EIC->BindAction(IA_Block, ETriggerEvent::Completed, this, &AAshenCharacter::OnBlockReleased);

		EIC->BindAction(IA_Push, ETriggerEvent::Started, this, &AAshenCharacter::OnPushPressed);
		EIC->BindAction(IA_Dodge, ETriggerEvent::Started, this, &AAshenCharacter::OnDodgePressed);

		EIC->BindAction(IA_Skill1, ETriggerEvent::Started,   this, &AAshenCharacter::OnSkill1Pressed);
		EIC->BindAction(IA_Skill1, ETriggerEvent::Completed, this, &AAshenCharacter::OnSkill1Released);
		EIC->BindAction(IA_Skill2, ETriggerEvent::Started,   this, &AAshenCharacter::OnSkill2Pressed);
		EIC->BindAction(IA_Skill2, ETriggerEvent::Completed, this, &AAshenCharacter::OnSkill2Released);
		EIC->BindAction(IA_Skill3, ETriggerEvent::Started,   this, &AAshenCharacter::OnSkill3Pressed);
		EIC->BindAction(IA_Skill3, ETriggerEvent::Completed, this, &AAshenCharacter::OnSkill3Released);
		EIC->BindAction(IA_Skill4, ETriggerEvent::Started,   this, &AAshenCharacter::OnSkill4Pressed);
		EIC->BindAction(IA_Skill4, ETriggerEvent::Completed, this, &AAshenCharacter::OnSkill4Released);

		EIC->BindAction(IA_RespawnDuel, ETriggerEvent::Started, this, &AAshenCharacter::OnRespawnDuelPressed);
		EIC->BindAction(IA_ToggleSwordAB, ETriggerEvent::Started, this, &AAshenCharacter::OnToggleSwordABPressed);
		EIC->BindAction(IA_InspectWeapon, ETriggerEvent::Started, this, &AAshenCharacter::OnInspectWeaponPressed);
		EIC->BindAction(IA_CycleSleeves, ETriggerEvent::Started, this, &AAshenCharacter::OnCycleSleevesPressed);
		EIC->BindAction(IA_ShrineInteract, ETriggerEvent::Started, this, &AAshenCharacter::OnShrineInteractPressed);
		EIC->BindAction(IA_ShrineSwapLoadout, ETriggerEvent::Started, this, &AAshenCharacter::OnShrineSwapLoadoutPressed);
		EIC->BindAction(IA_ShrineRerollSeed, ETriggerEvent::Started, this, &AAshenCharacter::OnShrineRerollSeedPressed);
	}
}

void AAshenCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	const FAshenSkillPresentationState SkillPres = SkillComponent ? SkillComponent->GetPresentationState() : FAshenSkillPresentationState();

	if (GetCharacterMovement())
	{
		const bool bBlockingSkill = SkillComponent && SkillComponent->IsAnyBlockingSkillActive();
		const bool bCanSprint = bIsSprinting && LastMoveInput.Y > 0.2f && !bBlockingSkill && (!CombatComponent || CombatComponent->GetPhase() == EAshenCombatPhase::Idle);
		float TargetSpeed = WalkSpeed;
		if (SkillPres.bShieldCharging)
		{
			TargetSpeed = 220.f;
		}
		else if (SkillPres.bOverheadWindingUp)
		{
			TargetSpeed = 235.f;
		}
		else if (SkillPres.bFireballGathering)
		{
			TargetSpeed = 285.f;
		}
		else if (CombatComponent && CombatComponent->IsBlocking())
		{
			TargetSpeed = BlockingWalkSpeed;
		}
		else if (bCanSprint)
		{
			TargetSpeed = SprintSpeed;
		}
		GetCharacterMovement()->MaxWalkSpeed = FMath::FInterpTo(GetCharacterMovement()->MaxWalkSpeed, TargetSpeed, DeltaTime, 11.f);
	}

	// Stage 1 Greybox Sword-Tip Flame Gather Presentation ([R] Blade Fireball windup)
	if (FireballGatherMesh && FireballGatherLight)
	{
		if (SkillPres.bFireballGathering)
		{
			const float A = SkillPres.FireballGatherAlpha;
			const float Flicker = 1.0f + FMath::Sin(GetWorld()->GetTimeSeconds() * 44.f) * 0.14f;
			FireballGatherMesh->SetVisibility(true);
			FireballGatherMesh->SetRelativeLocation(FVector(FMath::Lerp(48.f, 78.f, A), FMath::Lerp(16.f, 7.f, A), FMath::Lerp(-12.f, -5.f, A)));
			FireballGatherMesh->SetRelativeScale3D(FVector(FMath::Lerp(0.05f, 0.32f, A) * Flicker));
			FireballGatherLight->SetVisibility(true);
			FireballGatherLight->SetIntensity(FMath::Lerp(1600.f, 20000.f, A) * Flicker);
		}
		else
		{
			FireballGatherMesh->SetVisibility(false);
			FireballGatherLight->SetVisibility(false);
			FireballGatherLight->SetIntensity(0.f);
		}
	}

	// Stage 1 Greybox Frost Aura Presentation ([F] Knight + Elementalist Combo)
	if (FrostAuraLight)
	{
		if (SkillPres.bFrostAuraActive)
		{
			FrostVisualTime += DeltaTime;
			const float Pulse = 0.82f + 0.18f * FMath::Sin(FrostVisualTime * 7.5f);
			FrostAuraLight->SetVisibility(true);
			FrostAuraLight->SetIntensity(11500.f * Pulse);
			if (GetWorld() && !IsRunningCommandlet())
			{
				const FVector RingCenter = GetActorLocation() - FVector(0.f, 0.f, 82.f);
				DrawDebugCircle(GetWorld(), RingCenter, SkillPres.FrostAuraRadius, 36, FColor(85, 218, 255), false, -1.f, 0, 2.5f, FVector(1.f, 0.f, 0.f), FVector(0.f, 1.f, 0.f), false);
			}
		}
		else
		{
			FrostVisualTime = 0.f;
			FrostAuraLight->SetVisibility(false);
			FrostAuraLight->SetIntensity(0.f);
		}
	}

	// Freeze skeletal animation frames cleanly during Hitstop micro-freeze, OR poise-hold at peak Heavy Windup!
	if (bUsingSkeletalArms && FirstPersonArmsMesh && CombatComponent)
	{
		if (UAshenAnimInstance* AnimInst = Cast<UAshenAnimInstance>(FirstPersonArmsMesh->GetAnimInstance()))
		{
			const bool bHoldingHeavyApex = CombatComponent->IsHeavyAttack()
				&& CombatComponent->GetPhase() == EAshenCombatPhase::Windup
				&& AnimInst->GetActiveActionTime() >= 0.30f;
			AnimInst->SetHoldAtApex(bHoldingHeavyApex);
		}
		FirstPersonArmsMesh->bPauseAnims = CombatComponent->IsInHitstop();
	}

	UpdateViewmodelPose(DeltaTime);
}

void AAshenCharacter::UpdateViewmodelPose(float DeltaTime)
{
	const float ClampedDt = FMath::Min(DeltaTime, 0.05f);
	const UWeaponDataAsset* Weapon = CombatComponent ? CombatComponent->GetEquippedWeapon() : nullptr;
	const FAshenComboNode* ActiveNode = CombatComponent ? CombatComponent->GetActiveComboNode() : nullptr;

	const float SwayWeight = (Weapon ? Weapon->ProceduralSwayWeight : 1.0f) * (ActiveNode ? ActiveNode->ProceduralWeightScale : 1.0f);
	const bool bInCombatAction = CombatComponent && (CombatComponent->GetPhase() != EAshenCombatPhase::Idle);
	const bool bIsBlocking = CombatComponent && CombatComponent->IsBlocking();

	// 1. Heavy, Smooth Critically-Damped Weapon-Weighted Mouse-Turn Sway & Inertia
	{
		const float InvDt = (ClampedDt > KINDA_SMALL_NUMBER) ? (1.f / ClampedDt) : 60.f;
		// Normalize mouse delta to a smooth angular rate and soft-clamp via Tanh so fast flicks feel weighty, never twitchy
		const FVector2D SoftLookRate(
			FMath::Tanh((PendingLookDelta.X * InvDt) / 90.f),
			FMath::Tanh((PendingLookDelta.Y * InvDt) / 90.f)
		);
		PendingLookDelta = FVector2D::ZeroVector;

		const float BlockDampen = bIsBlocking ? 0.45f : 1.0f;
		const FVector2D TargetSway = SoftLookRate * (2.35f * SwayWeight * BlockDampen);

		const float Stiffness = 38.f / FMath::Clamp(SwayWeight, 0.70f, 1.75f);
		const float Damping = 12.2f;
		const FVector2D Accel = Stiffness * (TargetSway - SwayPos) - Damping * SwayVel;
		SwayVel += Accel * ClampedDt;
		SwayPos += SwayVel * ClampedDt;
		SwayPos.X = FMath::Clamp(SwayPos.X, -3.2f, 3.2f);
		SwayPos.Y = FMath::Clamp(SwayPos.Y, -2.4f, 2.4f);
	}

	// 2. Grounded / Jump Lift / Heavy Landing Dip Spring
	const bool bGrounded = GetCharacterMovement() ? GetCharacterMovement()->IsMovingOnGround() : true;
	const float VelZ = GetVelocity().Z;
	if (!bGrounded)
	{
		LastAirborneVelZ = VelZ;
		const float TargetAirLift = FMath::Clamp(-VelZ * 0.0065f, -2.4f, 2.4f);
		AirborneLiftZ = FMath::FInterpTo(AirborneLiftZ, TargetAirLift, ClampedDt, 8.f);
	}
	else
	{
		if (!bWasGrounded && LastAirborneVelZ < -180.f)
		{
			const float ImpactNorm = FMath::Clamp((-LastAirborneVelZ - 180.f) / 520.f, 0.25f, 1.35f);
			LandingDipVelZ -= 46.f * ImpactNorm;
			CameraPunchPitch -= 2.6f * ImpactNorm;
			PlayMovementSFX(SFX_FootstepStone, 0.45f + 0.20f * ImpactNorm, 0.80f, 0.88f);
			// Prevent stride bob from firing a duplicate step on the landing frame
			LastFootstepHalfCycle = FMath::FloorToInt(WalkBobPhase / PI);
		}
		LastAirborneVelZ = 0.f;
		AirborneLiftZ = FMath::FInterpTo(AirborneLiftZ, 0.f, ClampedDt, 14.f);
	}
	bWasGrounded = bGrounded;

	// Spring-damper for LandingDipZ
	{
		const float LandAccel = -140.f * LandingDipZ - 15.5f * LandingDipVelZ;
		LandingDipVelZ += LandAccel * ClampedDt;
		LandingDipZ = FMath::Clamp(LandingDipZ + LandingDipVelZ * ClampedDt, -5.5f, 2.5f);
	}

	// 3. Organic Breathing Idle Drift + Grounded Walk/Sprint Stride Bob + Footstep Cadence
	BreathPhase += ClampedDt * 1.65f;
	const float BreathY = FMath::Sin(BreathPhase * 0.7f) * 0.18f;
	const float BreathZ = FMath::Sin(BreathPhase * 1.4f) * 0.28f;
	const float BreathPitch = FMath::Cos(BreathPhase * 1.4f) * 0.28f;

	const float Speed2D = bGrounded ? GetVelocity().Size2D() : 0.f;
	const float MoveNorm = FMath::Clamp(Speed2D / FMath::Max(100.f, WalkSpeed), 0.f, 1.55f);
	const bool bActuallySprinting = bGrounded && bIsSprinting && LastMoveInput.Y > 0.2f && !bInCombatAction && Speed2D > WalkSpeed * 0.85f;

	if (MoveNorm > 0.12f)
	{
		const float BobRate = bActuallySprinting ? 11.2f : (6.8f + MoveNorm * 2.4f);
		WalkBobPhase += ClampedDt * BobRate;

		// Trigger crisp stone footsteps at each foot-strike trough
		const int32 HalfCycle = FMath::FloorToInt(WalkBobPhase / PI);
		if (HalfCycle != LastFootstepHalfCycle)
		{
			LastFootstepHalfCycle = HalfCycle;
			const float StepVol = bActuallySprinting ? 0.56f : 0.36f;
			PlayMovementSFX(SFX_FootstepStone, StepVol, bActuallySprinting ? 1.02f : 0.90f, bActuallySprinting ? 1.14f : 1.04f);
		}
	}
	else
	{
		// Decay phase softly so idle hands rest without abrupt jump
		WalkBobPhase = FMath::FInterpTo(WalkBobPhase, FMath::RoundToFloat(WalkBobPhase / PI) * PI, ClampedDt, 6.f);
	}

	const float BobScale = bInCombatAction ? 0.38f : 1.0f;
	const float BobY = FMath::Cos(WalkBobPhase) * (MoveNorm * 0.92f) * BobScale;
	const float BobZ = -FMath::Abs(FMath::Sin(WalkBobPhase)) * (MoveNorm * 0.95f) * BobScale;

	// 4. Strafe Banking, Real Sprint Weapon Tuck, Dodge Bank & Shield Bash Forward Punch
	const float TargetStrafe = FMath::Clamp(LastMoveInput.X, -1.f, 1.f) * (bGrounded ? 1.f : 0.35f);
	SmoothedStrafeBank = FMath::FInterpTo(SmoothedStrafeBank, TargetStrafe, ClampedDt, 9.5f);

	SprintTuckAlpha = FMath::FInterpTo(SprintTuckAlpha, bActuallySprinting ? 1.f : 0.f, ClampedDt, bActuallySprinting ? 7.5f : 12.f);
	BashPunchAlpha = FMath::FInterpTo(BashPunchAlpha, 0.f, ClampedDt, 14.f);
	DodgeBankRoll = FMath::FInterpTo(DodgeBankRoll, 0.f, ClampedDt, 10.f);
	DodgeFOVImpulse = FMath::FInterpTo(DodgeFOVImpulse, 0.f, ClampedDt, 9.f);

	CameraPunchPitch = FMath::FInterpTo(CameraPunchPitch, 0.f, ClampedDt, 13.f);
	CameraPunchRoll = FMath::FInterpTo(CameraPunchRoll, 0.f, ClampedDt, 13.f);
	HitConfirmRattleAlpha = FMath::FInterpTo(HitConfirmRattleAlpha, 0.f, ClampedDt, 24.f);

	// 4b. Stage 2 Pillar 2 — Weapon Inspect & Organic Living Idle Fidget Scheduler
	if (bIsInspectingWeapon)
	{
		if (bActuallySprinting || bInCombatAction)
		{
			CancelInspectOrFidget(0.08f);
		}
		else
		{
			InspectRemainingSeconds -= ClampedDt;
			if (InspectRemainingSeconds <= 0.f)
			{
				bIsInspectingWeapon = false;
				InspectRemainingSeconds = 0.f;
			}
		}
	}
	else if (bIsPlayingIdleFidget)
	{
		if (bActuallySprinting || bInCombatAction)
		{
			CancelInspectOrFidget(0.08f);
		}
		else
		{
			IdleFidgetRemainingSeconds -= ClampedDt;
			if (IdleFidgetRemainingSeconds <= 0.f)
			{
				bIsPlayingIdleFidget = false;
				IdleFidgetRemainingSeconds = 0.f;
			}
		}
	}
	else
	{
		const bool bSkillBusy = SkillComponent && SkillComponent->IsAnyBlockingSkillActive();
		const bool bCalmIdle = bGrounded && !bInCombatAction && !bActuallySprinting && !bSkillBusy && MoveNorm < 0.35f;
		if (bCalmIdle)
		{
			CalmIdleSeconds += ClampedDt;
			if (CalmIdleSeconds >= NextIdleFidgetThreshold)
			{
				CalmIdleSeconds = 0.f;
				NextIdleFidgetThreshold = FMath::RandRange(8.5f, 13.5f);
				if (Weapon && bUsingSkeletalArms && FirstPersonArmsMesh)
				{
					if (UAnimSequence* FidgetAnim = Weapon->AnimIdleFidget.LoadSynchronous())
					{
						if (UAshenAnimInstance* AnimInst = Cast<UAshenAnimInstance>(FirstPersonArmsMesh->GetAnimInstance()))
						{
							FirstPersonArmsMesh->bPauseAnims = false;
							AnimInst->SetHoldAtApex(false);
							AnimInst->PlayCombatAction(FidgetAnim, 0.14f, 0.18f, false, 1.0f, false);
							bIsPlayingIdleFidget = true;
							IdleFidgetRemainingSeconds = FMath::Max(0.4f, FidgetAnim->GetPlayLength());
							PlayMovementSFX(Weapon->SFX_IdleFidget, 0.42f, 0.94f, 1.06f);
						}
					}
				}
			}
		}
		else
		{
			CalmIdleSeconds = 0.f;
		}
	}

	// Compose final ViewmodelRoot transform (layered cleanly under SKM_FP_KnightArms!)
	const FAshenSkillPresentationState SkillPres = SkillComponent ? SkillComponent->GetPresentationState() : FAshenSkillPresentationState();
	const float TargetShieldBrace = SkillPres.bShieldRamming ? 1.35f : (SkillPres.bShieldCharging ? (0.45f + 0.55f * SkillPres.ShieldChargeAlpha) : 0.f);
	SkillShieldBraceAlpha = FMath::FInterpTo(SkillShieldBraceAlpha, TargetShieldBrace, ClampedDt, 14.f);

	const float TargetFirePoint = SkillPres.bFireballGathering ? (0.35f + 0.65f * SkillPres.FireballGatherAlpha) : 0.f;
	SkillFirePointAlpha = FMath::FInterpTo(SkillFirePointAlpha, TargetFirePoint, ClampedDt, 14.f);

	const FVector SprintLoc = FVector(-2.0f, -1.8f, -4.4f) * SprintTuckAlpha;
	const FRotator SprintRot = FRotator(-9.5f, 10.5f, -11.5f) * SprintTuckAlpha;

	const FVector BashLoc = FVector(11.5f, -3.2f, 1.4f) * BashPunchAlpha;
	const FRotator BashRot = FRotator(-6.5f, 4.5f, 6.0f) * BashPunchAlpha;

	// Shield Charge brace/ram pose (brings shield solidly forward & slightly inward with rising charge tremor)
	const float ChargeShake = SkillPres.bShieldCharging ? (FMath::Sin(GetWorld()->GetTimeSeconds() * 52.f) * 0.45f * SkillPres.ShieldChargeAlpha) : 0.f;
	const FVector ChargeLoc = FVector(8.5f, -5.5f + ChargeShake, 2.2f + ChargeShake * 0.4f) * SkillShieldBraceAlpha;
	const FRotator ChargeRot = FRotator(-4.5f, 9.5f, 8.5f) * SkillShieldBraceAlpha;

	// Sword-Point Fireball gather pose (steers blade tip dead-center with subtle heat tremor)
	const float FireShake = SkillPres.bFireballGathering ? (FMath::Sin(GetWorld()->GetTimeSeconds() * 58.f) * 0.35f * SkillPres.FireballGatherAlpha) : 0.f;
	const FVector FireLoc = FVector(7.5f, -4.0f + FireShake, 2.6f) * SkillFirePointAlpha;
	const FRotator FireRot = FRotator(3.5f, -6.5f, -4.0f) * SkillFirePointAlpha;

	// Drastic Overhead Slam windup hoist (lifts blade high & pulls back before crashing down!)
	const float OverheadRaise = SkillPres.bOverheadWindingUp ? FMath::Clamp(SkillPres.OverheadAlpha * 2.1f, 0.f, 1.f) : 0.f;
	const FVector OverheadLoc = FVector(-4.5f, 2.2f, 8.2f) * OverheadRaise;
	const FRotator OverheadRot = FRotator(16.5f, -4.5f, -6.5f) * OverheadRaise;

	const float TimeSec = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	const float RattleY = (HitConfirmRattleAlpha > 0.01f) ? (FMath::Sin(TimeSec * 92.f) * 0.55f * HitConfirmRattleAlpha) : 0.f;
	const float RattleZ = (HitConfirmRattleAlpha > 0.01f) ? (FMath::Cos(TimeSec * 114.f) * 0.42f * HitConfirmRattleAlpha) : 0.f;

	const FVector FinalLoc(
		SprintLoc.X + BashLoc.X + ChargeLoc.X + FireLoc.X + OverheadLoc.X - HitConfirmRattleAlpha * 0.85f,
		BreathY + BobY - SwayPos.X * 0.65f - SmoothedStrafeBank * 1.15f + SprintLoc.Y + BashLoc.Y + ChargeLoc.Y + FireLoc.Y + OverheadLoc.Y + RattleY,
		BreathZ + BobZ - SwayPos.Y * 0.50f + LandingDipZ + AirborneLiftZ + SprintLoc.Z + BashLoc.Z + ChargeLoc.Z + FireLoc.Z + OverheadLoc.Z + RattleZ
	);

	const FRotator FinalRot(
		BreathPitch + CameraPunchPitch + LandingDipZ * 1.35f + SprintRot.Pitch + BashRot.Pitch + ChargeRot.Pitch + FireRot.Pitch + OverheadRot.Pitch,
		-SwayPos.X * 1.15f + SprintRot.Yaw + BashRot.Yaw + ChargeRot.Yaw + FireRot.Yaw + OverheadRot.Yaw,
		CameraPunchRoll - SwayPos.X * 1.45f - SmoothedStrafeBank * 3.6f + DodgeBankRoll + SprintRot.Roll + BashRot.Roll + ChargeRot.Roll + FireRot.Roll + OverheadRot.Roll
	);

	ViewmodelRoot->SetRelativeLocation(FinalLoc);
	ViewmodelRoot->SetRelativeRotation(FinalRot);

	// Subtle dynamic FOV (Sprint widen + Dodge pulse + Skill charge focus / ram surge)
	if (FirstPersonCamera)
	{
		float SkillFOV = 0.f;
		if (SkillPres.bShieldRamming)
		{
			SkillFOV = +7.5f;
		}
		else if (SkillPres.bShieldCharging)
		{
			SkillFOV = -4.5f * SkillPres.ShieldChargeAlpha;
		}
		else if (SkillPres.bOverheadWindingUp)
		{
			SkillFOV = -5.2f * OverheadRaise;
		}
		else if (SkillPres.bFireballGathering)
		{
			SkillFOV = -4.0f * SkillPres.FireballGatherAlpha;
		}
		const float TargetFOV = BaseFOV + (SprintTuckAlpha * 4.5f) + DodgeFOVImpulse + SkillFOV;
		FirstPersonCamera->FieldOfView = FMath::FInterpTo(FirstPersonCamera->FieldOfView, TargetFOV, ClampedDt, 10.f);
	}

	if (bUsingSkeletalArms)
	{
		return;
	}

	// Procedural fallback pose if skeletal arms asset hasn't been imported yet
	if (!WeaponMeshComp || !ShieldMeshComp)
	{
		return;
	}

	FVector SwordLoc(26.f, 15.f, -15.f);
	FRotator SwordRot(-16.f, -14.f, -10.f);
	FVector ShieldLoc(25.f, -19.f, -12.f);
	FRotator ShieldRot(6.f, 104.f, -8.f);

	BlockBlendAlpha = FMath::FInterpTo(BlockBlendAlpha, bIsBlocking ? 1.f : 0.f, ClampedDt, bIsBlocking ? 16.f : 10.f);

	if (BlockBlendAlpha > 0.001f)
	{
		const bool bParryFlash = CombatComponent && CombatComponent->IsInParryWindow();
		ShieldLoc = FMath::Lerp(ShieldLoc, bParryFlash ? FVector(28.f, -6.f, -3.f) : FVector(24.f, -9.f, -5.f), BlockBlendAlpha);
		ShieldRot = FMath::Lerp(ShieldRot, bParryFlash ? FRotator(-6.f, 82.f, 12.f) : FRotator(2.f, 88.f, 4.f), BlockBlendAlpha);
	}

	WeaponMeshComp->SetRelativeLocation(SwordLoc);
	WeaponMeshComp->SetRelativeRotation(SwordRot);
	ShieldMeshComp->SetRelativeLocation(ShieldLoc);
	ShieldMeshComp->SetRelativeRotation(ShieldRot);
}

void AAshenCharacter::PlayMovementSFX(const TSoftObjectPtr<USoundBase>& SoundPtr, float Volume, float PitchMin, float PitchMax) const
{
	if (!GetWorld() || IsRunningCommandlet() || SoundPtr.IsNull())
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
		UGameplayStatics::PlaySoundAtLocation(this, Sound, GetActorLocation(), Volume, FMath::RandRange(PitchMin, PitchMax));
	}
}

void AAshenCharacter::PlaySkillAnim(UAnimSequence* AnimSeq, float TargetDuration)
{
	if (!bUsingSkeletalArms || !FirstPersonArmsMesh || !AnimSeq)
	{
		return;
	}
	if (FirstPersonArmsMesh->GetAnimClass() != UAshenAnimInstance::StaticClass())
	{
		FirstPersonArmsMesh->SetAnimInstanceClass(UAshenAnimInstance::StaticClass());
	}
	if (UAshenAnimInstance* AnimInst = Cast<UAshenAnimInstance>(FirstPersonArmsMesh->GetAnimInstance()))
	{
		const float AnimLen = FMath::Max(0.05f, AnimSeq->GetPlayLength());
		const float Rate = AnimLen / FMath::Max(0.12f, TargetDuration);
		FirstPersonArmsMesh->bPauseAnims = false;
		AnimInst->SetHoldAtApex(false);
		AnimInst->PlayCombatAction(AnimSeq, 0.06f, 0.14f, false, Rate, false);
	}
}

void AAshenCharacter::HandleSkillCameraImpulse(float PitchDeg, float RollDeg, float FOVImpulse)
{
	CameraPunchPitch += PitchDeg;
	CameraPunchRoll += RollDeg;
	DodgeFOVImpulse += FOVImpulse;
}

void AAshenCharacter::HandleHitImpact(AActor* HitActor, const FHitResult& HitResult, bool bHeavy)
{
	CameraPunchPitch = bHeavy ? -5.8f : -3.4f;
	CameraPunchRoll = FMath::RandRange(-2.8f, 2.8f) * (bHeavy ? 1.5f : 1.0f);
	HitConfirmRattleAlpha = bHeavy ? 1.0f : 0.62f;
}

void AAshenCharacter::HandleReceivedHit(const FAshenMeleeHitInfo& HitInfo, EAshenHitOutcome Outcome)
{
	if (Outcome == EAshenHitOutcome::Parried)
	{
		CameraPunchPitch = +3.2f;
		CameraPunchRoll = -4.2f;
	}
	else if (Outcome == EAshenHitOutcome::Blocked || Outcome == EAshenHitOutcome::Clashed)
	{
		CameraPunchPitch = -2.4f;
		CameraPunchRoll = +2.8f;
	}
	else if (Outcome == EAshenHitOutcome::LethalHit)
	{
		CameraPunchPitch = -9.0f;
		CameraPunchRoll = +7.5f;
		if (OnDungeonInputAction.IsBound())
		{
			// Dungeon GameMode owns the death rollback lifecycle (Stat Loss + Fragmented Soul + Wake at Bed/Camp)!
			if (GetCharacterMovement())
			{
				GetCharacterMovement()->StopMovementImmediately();
			}
		}
		else if (CombatComponent)
		{
			// Standalone Gauntlet quick-retry fallback
			CombatComponent->ResetCombatState();
		}
	}
	else
	{
		CameraPunchPitch = -5.5f;
		CameraPunchRoll = (HitInfo.AttackVector == EAshenAttackVector::SlashRight) ? -5.0f : +5.0f;
	}
}

void AAshenCharacter::OnRespawnDuelPressed()
{
	if (SkillComponent)
	{
		SkillComponent->ResetAllSkillsAndCooldowns();
	}

	if (OnDungeonInputAction.IsBound())
	{
		OnDungeonInputAction.Broadcast(EAshenDungeonInputAction::QuickReset);
		return;
	}

	if (UWorld* World = GetWorld())
	{
		AAshenGameMode* GM = World->GetAuthGameMode<AAshenGameMode>();
		if (!GM)
		{
			for (TActorIterator<AAshenGameMode> It(World); It; ++It)
			{
				GM = *It;
				break;
			}
		}

		if (GM)
		{
			if (GM->GetGauntletState() == EAshenGauntletState::GauntletVictory)
			{
				GM->RestartGauntlet();
			}
			else
			{
				GM->RestartCurrentWave();
			}
			return;
		}
	}

	if (CombatComponent)
	{
		CombatComponent->ResetCombatState();
	}

	int32 ResetCount = 0;
	for (TActorIterator<AAshenEnemyCharacter> It(GetWorld()); It; ++It)
	{
		It->RespawnForNewDuel();
		ResetCount++;
	}

	if (ResetCount == 0 && GetWorld())
	{
		const FVector SpawnLoc = GetActorLocation() + GetActorForwardVector() * 480.f;
		const FRotator SpawnRot = (GetActorLocation() - SpawnLoc).Rotation();
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		GetWorld()->SpawnActor<AAshenEnemyCharacter>(AAshenEnemyCharacter::StaticClass(), SpawnLoc, FRotator(0.f, SpawnRot.Yaw, 0.f), Params);
	}
}

void AAshenCharacter::RestoreVitalsForShrineRest()
{
	if (CombatComponent)
	{
		CombatComponent->ResetCombatState();
	}
	if (SkillComponent)
	{
		SkillComponent->ResetAllSkillsAndCooldowns();
	}
	if (GetCharacterMovement())
	{
		GetCharacterMovement()->StopMovementImmediately();
		GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	}
}

void AAshenCharacter::OnShrineInteractPressed()
{
	OnDungeonInputAction.Broadcast(EAshenDungeonInputAction::ShrineInteract);
}

void AAshenCharacter::OnShrineSwapLoadoutPressed()
{
	OnDungeonInputAction.Broadcast(EAshenDungeonInputAction::ShrineSwapLoadout);
}

void AAshenCharacter::OnShrineRerollSeedPressed()
{
	OnDungeonInputAction.Broadcast(EAshenDungeonInputAction::ShrineRerollSeed);
}

void AAshenCharacter::OnToggleSwordABPressed()
{
	bUseFormaTestSword = !bUseFormaTestSword;
	RefreshWeaponVisuals();
	UE_LOG(LogAshenCombat, Log, TEXT("Sword A/B Swap -> %s"),
		bUseFormaTestSword ? TEXT("Forma 0.4.4 (SM_Weapon_KnightLongsword_FormaTest)") : TEXT("Blender 5.2 (SM_Weapon_KnightLongsword_01)"));
}

void AAshenCharacter::OnInspectWeaponPressed()
{
	TriggerWeaponInspect();
}

void AAshenCharacter::OnCycleSleevesPressed()
{
	CycleFPSleeveStyle();
}

// --- Input Handlers ---

void AAshenCharacter::OnMove(const FInputActionValue& Value)
{
	if (CombatComponent && CombatComponent->IsDead())
	{
		LastMoveInput = FVector2D::ZeroVector;
		return;
	}
	LastMoveInput = Value.Get<FVector2D>();
	if (Controller && !LastMoveInput.IsNearlyZero())
	{
		const FRotator YawRot(0.f, Controller->GetControlRotation().Yaw, 0.f);
		const FVector Forward = FRotationMatrix(YawRot).GetUnitAxis(EAxis::X);
		const FVector Right   = FRotationMatrix(YawRot).GetUnitAxis(EAxis::Y);

		AddMovementInput(Forward, LastMoveInput.Y);
		AddMovementInput(Right, LastMoveInput.X);
	}
}

void AAshenCharacter::OnLook(const FInputActionValue& Value)
{
	const FVector2D LookAxis = Value.Get<FVector2D>();
	if (Controller)
	{
		AddControllerYawInput(LookAxis.X);
		AddControllerPitchInput(-LookAxis.Y);
		PendingLookDelta += LookAxis;
	}
}

void AAshenCharacter::OnJumpPressed()
{
	if (GetCharacterMovement() && GetCharacterMovement()->IsMovingOnGround())
	{
		LandingDipVelZ -= 18.f;
		PlayMovementSFX(SFX_DodgeWhoosh, 0.36f, 1.12f, 1.22f);
	}
	Jump();
}

void AAshenCharacter::OnSprintStarted()
{
	bIsSprinting = true;
	CancelInspectOrFidget(0.08f);
}
void AAshenCharacter::OnSprintCompleted() { bIsSprinting = false; }

void AAshenCharacter::OnAttackPressed()
{
	CancelInspectOrFidget(0.05f);
	if (CombatComponent && CombatComponent->IsDead())
	{
		return;
	}
	if (SkillComponent && SkillComponent->IsAnyBlockingSkillActive())
	{
		return;
	}
	if (SkillComponent && SkillComponent->TryRouteChanneledCastInput(true, false))
	{
		return;
	}
	if (CombatComponent)
	{
		CombatComponent->RequestAttackPressed();
	}
}

void AAshenCharacter::OnAttackReleased()
{
	if (CombatComponent)
	{
		CombatComponent->RequestAttackReleased();
	}
}

void AAshenCharacter::OnBlockPressed()
{
	CancelInspectOrFidget(0.05f);
	if (SkillComponent && SkillComponent->IsAnyBlockingSkillActive())
	{
		return;
	}
	if (SkillComponent && SkillComponent->TryRouteChanneledCastInput(false, false))
	{
		return;
	}
	if (CombatComponent)
	{
		CombatComponent->StartBlock();
	}
}

void AAshenCharacter::OnBlockReleased()
{
	if (CombatComponent)
	{
		CombatComponent->StopBlock();
	}
}

void AAshenCharacter::OnPushPressed()
{
	CancelInspectOrFidget(0.05f);
	if (SkillComponent && SkillComponent->IsAnyBlockingSkillActive())
	{
		return;
	}
	if (CombatComponent)
	{
		CombatComponent->RequestPushOrBash();
	}
}

void AAshenCharacter::OnSkill1Pressed()  { CancelInspectOrFidget(0.05f); if (SkillComponent) { SkillComponent->HandleSkillPressed(EAshenSkillSlot::MainSkill1); } }
void AAshenCharacter::OnSkill1Released() { if (SkillComponent) { SkillComponent->HandleSkillReleased(EAshenSkillSlot::MainSkill1); } }
void AAshenCharacter::OnSkill2Pressed()  { CancelInspectOrFidget(0.05f); if (SkillComponent) { SkillComponent->HandleSkillPressed(EAshenSkillSlot::MainSkill2); } }
void AAshenCharacter::OnSkill2Released() { if (SkillComponent) { SkillComponent->HandleSkillReleased(EAshenSkillSlot::MainSkill2); } }
void AAshenCharacter::OnSkill3Pressed()  { CancelInspectOrFidget(0.05f); if (SkillComponent) { SkillComponent->HandleSkillPressed(EAshenSkillSlot::SubclassSkill); } }
void AAshenCharacter::OnSkill3Released() { if (SkillComponent) { SkillComponent->HandleSkillReleased(EAshenSkillSlot::SubclassSkill); } }
void AAshenCharacter::OnSkill4Pressed()  { CancelInspectOrFidget(0.05f); if (SkillComponent) { SkillComponent->HandleSkillPressed(EAshenSkillSlot::ComboSkill); } }
void AAshenCharacter::OnSkill4Released() { if (SkillComponent) { SkillComponent->HandleSkillReleased(EAshenSkillSlot::ComboSkill); } }

void AAshenCharacter::OnDodgePressed()
{
	CancelInspectOrFidget(0.05f);
	if (!CombatComponent || !Controller)
	{
		return;
	}

	const FRotator YawRot(0.f, Controller->GetControlRotation().Yaw, 0.f);
	const FVector Forward = FRotationMatrix(YawRot).GetUnitAxis(EAxis::X);
	const FVector Right   = FRotationMatrix(YawRot).GetUnitAxis(EAxis::Y);

	const FVector DesiredDir = Forward * LastMoveInput.Y + Right * LastMoveInput.X;
	if (CombatComponent->RequestDodgeStep(DesiredDir))
	{
		DodgeBankRoll = (FMath::Abs(LastMoveInput.X) > 0.1f) ? (-LastMoveInput.X * 6.5f) : 0.f;
		DodgeFOVImpulse = 3.5f;
		PlayMovementSFX(SFX_DodgeWhoosh, 0.72f, 0.94f, 1.08f);
	}
}
