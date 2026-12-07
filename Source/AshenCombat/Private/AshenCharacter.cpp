// Copyright Ashen Spire. All Rights Reserved.

#include "AshenCharacter.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimSequence.h"
#include "AshenAnimInstance.h"
#include "AshenHeadAnimInstance.h"
#include "AshenAttributeSet.h"
#include "AshenCombatComponent.h"
#include "AshenCombatModule.h"
#include "AshenEnemyCharacter.h"
#include "AshenEquipmentComponent.h"
#include "AshenGameMode.h"
#include "AshenSkillComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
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

	// John AshenSpire canonical scale capsule: 6'4" (193 cm tall -> 96 half-height, 178 cm eye height)
	GetCapsuleComponent()->InitCapsuleSize(39.f, 96.f);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = true;
	bUseControllerRotationRoll = false;

	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
	GetCharacterMovement()->JumpZVelocity = 435.f;
	GetCharacterMovement()->AirControl = 0.28f;
	GetCharacterMovement()->BrakingDecelerationWalking = 2300.f;
	GetCharacterMovement()->bOrientRotationToMovement = false;
	// Grounded Level-1 warrior turn weight (~200 deg/s at AGI=10, scales up dynamically with Agility!)
	GetCharacterMovement()->RotationRate = FRotator(0.f, 200.f, 0.f);

	// First-Person Camera (178 cm above floor, +10 cm forward at true anatomical eye socket for 6'4" John AshenSpire)
	FirstPersonCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
	FirstPersonCamera->SetupAttachment(GetCapsuleComponent());
	FirstPersonCamera->SetRelativeLocation(FirstPersonCameraBaseCm);
	FirstPersonCamera->bUsePawnControlRotation = true;
	FirstPersonCamera->FieldOfView = BaseFOV;

	// Single Canonical Full-Body Mesh (John AshenSpire MetaHuman Body + live Mutable gear)
	if (GetMesh())
	{
		GetMesh()->SetRelativeLocation(FVector(-7.f, 0.f, -96.f));
		GetMesh()->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
		GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		GetMesh()->SetCastShadow(true);
		GetMesh()->bCastHiddenShadow = true;
		GetMesh()->SetOwnerNoSee(false);
	}

	FullBodyHeadMeshComp = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("FullBodyHeadMeshComp"));
	FullBodyHeadMeshComp->SetupAttachment(GetMesh() ? static_cast<USceneComponent*>(GetMesh()) : static_cast<USceneComponent*>(GetCapsuleComponent()));
	FullBodyHeadMeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FullBodyHeadMeshComp->SetCastShadow(true);
	FullBodyHeadMeshComp->bCastHiddenShadow = true;
	FullBodyHeadMeshComp->SetOwnerNoSee(false);
	FullBodyHeadMeshComp->SetVisibility(false);

	// Primary weapon attached directly to John's canonical sockets at 1:1 scale
	WeaponMeshComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WeaponMeshComp"));
	WeaponMeshComp->SetupAttachment(GetMesh() ? static_cast<USceneComponent*>(GetMesh()) : static_cast<USceneComponent*>(GetCapsuleComponent()));
	WeaponMeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WeaponMeshComp->SetCastShadow(true);
	WeaponMeshComp->SetVisibility(false);

	// GAS AbilitySystemComponent + 10-Stat AttributeSet
	AbilitySystemComponent = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AttributeSet = CreateDefaultSubobject<UAshenAttributeSet>(TEXT("AttributeSet"));

	// Branching Combo Flow Combat Component + 4-Slot GAS Active Skill Component
	CombatComponent = CreateDefaultSubobject<UAshenCombatComponent>(TEXT("CombatComponent"));
	SkillComponent = CreateDefaultSubobject<UAshenSkillComponent>(TEXT("SkillComponent"));
	EquipmentComponent = CreateDefaultSubobject<UAshenEquipmentComponent>(TEXT("EquipmentComponent"));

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
		// Ensure CombatComponent advances Phase/PhaseAlpha BEFORE AAshenCharacter::Tick updates 1P SwingPath IK
		// so the visible 1P sword and the Active hit sweep always evaluate on the exact same frame.
		AddTickPrerequisiteComponent(CombatComponent);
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

	ConfigurePlayerWeapon();
	SetupCanonicalFullBodyMesh();
	RefreshWeaponVisuals();
	UpdateFirstPersonBodyState(0.f, true);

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

bool AAshenCharacter::PlayCompatibleBodyAnim(UAnimSequence* AnimSeq, float BlendIn, float BlendOut, bool bLoop, float PlayRate) const
{
	USkeletalMeshComponent* BodyMesh = GetMesh();
	if (!BodyMesh || !AnimSeq || !BodyMesh->GetSkeletalMeshAsset())
	{
		return false;
	}
	USkeleton* BodySkel = BodyMesh->GetSkeletalMeshAsset()->GetSkeleton();
	USkeleton* AnimSkel = AnimSeq->GetSkeleton();
	if (!BodySkel || !AnimSkel)
	{
		return false;
	}
#if WITH_EDITOR
	if (!BodySkel->IsCompatibleForEditor(AnimSkel))
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenCharacter::PlayCompatibleBodyAnim: Incompatible skeleton for '%s' (%s vs body %s)."),
			*GetNameSafe(AnimSeq), *GetNameSafe(AnimSkel), *GetNameSafe(BodySkel));
		return false;
	}
#else
	if (BodySkel != AnimSkel)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenCharacter::PlayCompatibleBodyAnim: Mismatched skeleton for '%s' (%s vs body %s)."),
			*GetNameSafe(AnimSeq), *GetNameSafe(AnimSkel), *GetNameSafe(BodySkel));
		return false;
	}
#endif
	if (UAshenAnimInstance* BodyAnim = Cast<UAshenAnimInstance>(BodyMesh->GetAnimInstance()))
	{
		BodyMesh->bPauseAnims = false;
		BodyAnim->SetHoldAtApex(false);
		BodyAnim->PlayCombatAction(AnimSeq, BlendIn, BlendOut, bLoop, PlayRate, false);
		return true;
	}
	return false;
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
	if (UAnimSequence* InspectAnim = Weapon->AnimInspect.LoadSynchronous())
	{
		InspectLen = FMath::Max(0.25f, InspectAnim->GetPlayLength());
		PlayCompatibleBodyAnim(InspectAnim, 0.10f, 0.16f, false, 1.0f);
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

	if (bWasPlaying && GetMesh())
	{
		if (UAshenAnimInstance* AnimInst = Cast<UAshenAnimInstance>(GetMesh()->GetAnimInstance()))
		{
			AnimInst->ReturnToLocomotion(BlendOutTime);
		}
	}
}

void AAshenCharacter::ConfigurePlayerWeapon()
{
	// Milestone A player loadout: arming sword, free off-hand (docs/DECISIONS.md).
	// Enemies keep the UWeaponDataAsset defaults (longsword).
	UWeaponDataAsset* Weapon = CombatComponent ? const_cast<UWeaponDataAsset*>(CombatComponent->GetEquippedWeapon()) : nullptr;
	if (!Weapon)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenCharacter::ConfigurePlayerWeapon: no equipped weapon on the combat component."));
		return;
	}
	if (Weapon->GetOuter() != CombatComponent)
	{
		// A designer-assigned weapon asset: never mutate a shared asset at runtime.
		UE_LOG(LogAshenCombat, Warning, TEXT("AAshenCharacter::ConfigurePlayerWeapon: keeping assigned weapon %s."), *GetNameSafe(Weapon));
		return;
	}
	Weapon->WeaponDisplayName = FText::FromString(TEXT("Arming Sword"));
	Weapon->WeaponMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Art/Meshes/Weapons/SM_Weapon_ArmingSword_01.SM_Weapon_ArmingSword_01")));
}

void AAshenCharacter::RefreshWeaponVisuals()
{
	const UWeaponDataAsset* Weapon = CombatComponent ? CombatComponent->GetEquippedWeapon() : nullptr;
	USkeletalMeshComponent* BodyMesh = GetMesh();
	if (!Weapon || !BodyMesh || !BodyMesh->GetSkeletalMeshAsset())
	{
		return;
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
	if (WeaponMeshComp && !SwordMesh)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenCharacter::RefreshWeaponVisuals: weapon mesh '%s' failed to load."), *Weapon->WeaponMesh.ToString());
		WeaponMeshComp->SetStaticMesh(nullptr);
		WeaponMeshComp->SetVisibility(false);
	}
	if (WeaponMeshComp && SwordMesh)
	{
		if (!BodyMesh->DoesSocketExist(TEXT("weapon_r_socket")))
		{
			UE_LOG(LogAshenCombat, Error, TEXT("AAshenCharacter::RefreshWeaponVisuals: Missing required socket 'weapon_r_socket' on %s. Run tools/ue5_apply_socket_contract.py."), *GetNameSafe(BodyMesh->GetSkeletalMeshAsset()));
			WeaponMeshComp->SetStaticMesh(nullptr);
			WeaponMeshComp->SetVisibility(false);
		}
		else
		{
			WeaponMeshComp->SetStaticMesh(SwordMesh);
			WeaponMeshComp->AttachToComponent(BodyMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("weapon_r_socket"));
			WeaponMeshComp->SetRelativeLocation(FVector::ZeroVector);
			WeaponMeshComp->SetRelativeRotation(FRotator::ZeroRotator);
			WeaponMeshComp->SetRelativeScale3D(FVector(1.0f));
		}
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

	// Directional camera torque & push punch work even if skeletal arms aren't present
	if (NewPhase == EAshenCombatPhase::Active)
	{
		if (AttackVector == EAshenAttackVector::SlashRight)      { CameraPunchRoll = +2.8f * WeightScale; CameraPunchPitch = -0.8f * WeightScale; }
		else if (AttackVector == EAshenAttackVector::SlashLeft)  { CameraPunchRoll = -2.8f * WeightScale; CameraPunchPitch = -0.8f * WeightScale; }
		else if (AttackVector == EAshenAttackVector::Overhead)   { CameraPunchPitch = -3.8f * WeightScale; }
		else if (AttackVector == EAshenAttackVector::Thrust)     { CameraPunchPitch = -1.5f * WeightScale; CameraPunchRoll = +0.9f * WeightScale; }
		else if (AttackVector == EAshenAttackVector::Push)
		{
			BashPunchAlpha = 1.0f;
			CameraPunchPitch = -2.6f * WeightScale;
			CameraPunchRoll = +3.2f * WeightScale;
		}
		else if (AttackVector == EAshenAttackVector::Kick)
		{
			// Local-only Kick pitch dip is applied deterministically in CalcCamera (ComputeKickCameraPitchDipDeg),
			// not via CameraPunchPitch, so wiring CameraPunchPitch later cannot double-apply the dip.
			CameraPunchRoll = -1.0f;
		}
	}

	USkeletalMeshComponent* BodyMesh = GetMesh();
	UAshenAnimInstance* AnimInst = BodyMesh ? Cast<UAshenAnimInstance>(BodyMesh->GetAnimInstance()) : nullptr;
	if (!BodyMesh || !AnimInst)
	{
		return;
	}

	const float SpeedMult = CombatComponent
		? CombatComponent->GetEffectiveAttackSpeedMultiplier(AttackVector != EAshenAttackVector::Kick)
		: (AttributeSet ? AttributeSet->GetAttackSpeedMultiplier() : 1.0f);

	if (NewPhase == EAshenCombatPhase::Windup)
	{
		UAnimSequence* AnimToPlay = nullptr;
		float TotalDuration = 0.65f;
		const bool bLocal1P = IsLocalFirstPersonViewer();

		if (ActiveNode)
		{
			AnimToPlay = bLocal1P ? Weapon->ResolveFirstPersonAnimForNode(*ActiveNode) : Weapon->ResolveAnimForNode(*ActiveNode);
			TotalDuration = FMath::Max(0.15f, (ActiveNode->WindupTime + ActiveNode->ActiveTime + ActiveNode->RecoveryTime) / FMath::Max(0.25f, SpeedMult));
		}
		else
		{
			switch (AttackVector)
			{
			case EAshenAttackVector::SlashRight: AnimToPlay = Weapon->AnimSlashRight.LoadSynchronous(); break;
			case EAshenAttackVector::SlashLeft:  AnimToPlay = Weapon->AnimSlashLeft.LoadSynchronous(); break;
			case EAshenAttackVector::Thrust:     AnimToPlay = Weapon->AnimThrust.LoadSynchronous(); break;
			case EAshenAttackVector::Overhead:   AnimToPlay = Weapon->AnimOverhead.LoadSynchronous(); break;
			case EAshenAttackVector::Push:       AnimToPlay = Weapon->AnimPush.LoadSynchronous() ? Weapon->AnimPush.LoadSynchronous() : Weapon->AnimParrySnap.LoadSynchronous(); break;
			case EAshenAttackVector::Kick:
				if (bLocal1P && !Weapon->Anim1P_Kick.IsNull())
				{
					AnimToPlay = Weapon->Anim1P_Kick.LoadSynchronous();
					if (!AnimToPlay)
					{
						UE_LOG(LogAshenCombat, Error, TEXT("AAshenCharacter::HandleCombatPhaseChanged: Failed to load Anim1P_Kick (%s)"),
							*Weapon->Anim1P_Kick.ToString());
					}
				}
				break;
			default: break;
			}
			const FAshenAttackProfile& Prof = Weapon->GetAttackProfile(AttackVector);
			TotalDuration = FMath::Max(0.15f, (Prof.WindupTime + Prof.ActiveTime + Prof.RecoveryTime) / FMath::Max(0.25f, SpeedMult));
		}

		if (AnimToPlay)
		{
			const float AnimDuration = FMath::Max(0.05f, AnimToPlay->GetPlayLength());
			const float SyncedRate = AnimDuration / TotalDuration;
			const bool bIsAuthored1P = bLocal1P && Weapon->IsFirstPersonAuthoredAnim(AnimToPlay);
			PlayCompatibleBodyAnim(AnimToPlay, bIsAuthored1P ? 0.03f : 0.07f, bIsAuthored1P ? 0.10f : 0.13f, false, SyncedRate);
		}
	}
	else if (NewPhase == EAshenCombatPhase::Active)
	{
		BodyMesh->bPauseAnims = false;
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
			PlayCompatibleBodyAnim(BlockAnim, 0.07f, 0.13f, !bParrySnap, 1.0f);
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
	IA_ShrineInteract    = MakeAction(TEXT("IA_Ashen_ShrineInteract"),    EInputActionValueType::Boolean);
	IA_ShrineSwapLoadout = MakeAction(TEXT("IA_Ashen_ShrineSwapLoadout"), EInputActionValueType::Boolean);
	IA_ShrineRerollSeed  = MakeAction(TEXT("IA_Ashen_ShrineRerollSeed"),  EInputActionValueType::Boolean);
	IA_CycleChestAB      = MakeAction(TEXT("IA_Ashen_CycleChestAB"),      EInputActionValueType::Boolean);
	IA_ToggleFullArmor   = MakeAction(TEXT("IA_Ashen_ToggleFullArmor"),   EInputActionValueType::Boolean);
	IA_ToggleSheatheWeapon = MakeAction(TEXT("IA_Ashen_ToggleSheatheWeapon"), EInputActionValueType::Boolean);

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
	// Live Mutable Armor A/B & Physical Hip Scabbard Controls
	DefaultMappingContext->MapKey(IA_CycleChestAB, EKeys::J);
	DefaultMappingContext->MapKey(IA_ToggleFullArmor, EKeys::K);
	DefaultMappingContext->MapKey(IA_ToggleSheatheWeapon, EKeys::U);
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
		EIC->BindAction(IA_ShrineInteract, ETriggerEvent::Started, this, &AAshenCharacter::OnShrineInteractPressed);
		EIC->BindAction(IA_ShrineSwapLoadout, ETriggerEvent::Started, this, &AAshenCharacter::OnShrineSwapLoadoutPressed);
		EIC->BindAction(IA_ShrineRerollSeed, ETriggerEvent::Started, this, &AAshenCharacter::OnShrineRerollSeedPressed);
		EIC->BindAction(IA_CycleChestAB, ETriggerEvent::Started, this, &AAshenCharacter::OnCycleChestABPressed);
		EIC->BindAction(IA_ToggleFullArmor, ETriggerEvent::Started, this, &AAshenCharacter::OnToggleFullArmorPressed);
		EIC->BindAction(IA_ToggleSheatheWeapon, ETriggerEvent::Started, this, &AAshenCharacter::OnToggleSheatheWeaponPressed);
	}
}

void AAshenCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	UpdateFirstPersonBodyState(DeltaTime, false);

	const FAshenSkillPresentationState SkillPres = SkillComponent ? SkillComponent->GetPresentationState() : FAshenSkillPresentationState();

	if (GetCharacterMovement())
	{
		const bool bBlockingSkill = SkillComponent && SkillComponent->IsAnyBlockingSkillActive();
		const bool bCanSprint = bIsSprinting && LastMoveInput.Y > 0.2f && !bBlockingSkill && (!CombatComponent || CombatComponent->GetPhase() == EAshenCombatPhase::Idle);
		float TargetSpeed = WalkSpeed;
		if (SkillPres.bOverheadWindingUp)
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

	// Freeze skeletal animation frames cleanly during Hitstop micro-freeze, OR poise-hold at peak Heavy Windup
	if (GetMesh() && CombatComponent)
	{
		if (UAshenAnimInstance* AnimInst = Cast<UAshenAnimInstance>(GetMesh()->GetAnimInstance()))
		{
			const FAshenComboNode* HoldNode = CombatComponent->GetActiveComboNode();
			const float HoldSec = HoldNode ? HoldNode->HeavyApexHoldSeconds : 0.30f;
			const bool bHoldingHeavyApex = CombatComponent->IsHeavyAttack()
				&& CombatComponent->GetPhase() == EAshenCombatPhase::Windup
				&& AnimInst->GetActiveActionTime() >= HoldSec;
			AnimInst->SetHoldAtApex(bHoldingHeavyApex);
		}
		GetMesh()->bPauseAnims = CombatComponent->IsInHitstop();
	}

	UpdateCameraAndFootsteps(DeltaTime);
}

void AAshenCharacter::UpdateCameraAndFootsteps(float DeltaTime)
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

	// 4. Strafe Banking, Real Sprint Weapon Tuck, Dodge Bank & Push Forward Punch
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
				if (Weapon)
				{
					if (UAnimSequence* FidgetAnim = Weapon->AnimIdleFidget.LoadSynchronous())
					{
						if (PlayCompatibleBodyAnim(FidgetAnim, 0.14f, 0.18f, false, 1.0f))
						{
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

	const FAshenSkillPresentationState SkillPres = SkillComponent ? SkillComponent->GetPresentationState() : FAshenSkillPresentationState();
	const float OverheadRaise = SkillPres.bOverheadWindingUp ? FMath::Clamp(SkillPres.OverheadAlpha * 2.1f, 0.f, 1.f) : 0.f;

	// Subtle dynamic FOV (Sprint widen + Dodge pulse + Skill charge focus / ram surge)
	if (FirstPersonCamera)
	{
		float SkillFOV = 0.f;
		if (SkillPres.bOverheadWindingUp)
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
	if (!AnimSeq)
	{
		return;
	}
	const float AnimLen = FMath::Max(0.05f, AnimSeq->GetPlayLength());
	const float Rate = AnimLen / FMath::Max(0.12f, TargetDuration);
	PlayCompatibleBodyAnim(AnimSeq, 0.06f, 0.14f, false, Rate);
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
	UnsheatheWeaponForCombat();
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

void AAshenCharacter::SetupCanonicalFullBodyMesh()
{
	USkeletalMeshComponent* BodyMesh = GetMesh();
	if (!BodyMesh)
	{
		return;
	}

	USkeletalMesh* CanonicalMesh = nullptr;
	bUsingSplitBodyHead = false;
	if (FPackageName::DoesPackageExist(TEXT("/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Body")))
	{
		CanonicalMesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Body.MHC_JohnAshenSpire_Body"));
		bUsingSplitBodyHead = (CanonicalMesh != nullptr);
	}

	if (!CanonicalMesh)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenCharacter::SetupCanonicalFullBodyMesh: Missing canonical body mesh /Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Body (no silent Manny fallback)."));
		bHasFullBodyMesh = false;
		return;
	}

	BodyMesh->SetSkeletalMeshAsset(CanonicalMesh);
	BodyMesh->SetRelativeLocation(FVector(-7.f, 0.f, -96.f));
	BodyMesh->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
	BodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BodyMesh->SetOwnerNoSee(false);
	BodyMesh->SetCastShadow(true);
	BodyMesh->bCastHiddenShadow = true;
	BodyMesh->SetAnimInstanceClass(UAshenAnimInstance::StaticClass());
	bHasFullBodyMesh = true;

	// Attach synchronized MetaHuman Head mesh via SetLeaderPoseComponent (seamless neck, real irises, hidden to owner in 1P!)
	if (FullBodyHeadMeshComp)
	{
		USkeletalMesh* HeadSKM = nullptr;
		if (bUsingSplitBodyHead && FPackageName::DoesPackageExist(TEXT("/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Head")))
		{
			HeadSKM = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Head.MHC_JohnAshenSpire_Head"));
		}
		if (HeadSKM)
		{
			FullBodyHeadMeshComp->SetSkeletalMeshAsset(HeadSKM);
			FullBodyHeadMeshComp->AttachToComponent(BodyMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
			FullBodyHeadMeshComp->SetRelativeLocation(FVector::ZeroVector);
			FullBodyHeadMeshComp->SetRelativeRotation(FRotator::ZeroRotator);
			// Use CopyPoseFromMesh (NOT SetLeaderPoseComponent!) so Face_Archetype_Skeleton's 700+ FACIAL_* child bones stay welded to head during slashes/crouches!
			FullBodyHeadMeshComp->SetLeaderPoseComponent(nullptr);
			FullBodyHeadMeshComp->SetAnimationMode(EAnimationMode::AnimationBlueprint);
			FullBodyHeadMeshComp->SetAnimInstanceClass(UAshenMetaHumanHeadAnimInstance::StaticClass());
			FullBodyHeadMeshComp->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			FullBodyHeadMeshComp->SetVisibility(true);
			FullBodyHeadMeshComp->SetCastShadow(true);
			FullBodyHeadMeshComp->bCastHiddenShadow = true;
		}
		else
		{
			FullBodyHeadMeshComp->SetVisibility(false);
			bUsingSplitBodyHead = false;
		}
	}

	// Step 2: Load upright athletic UE 5.9 Game Animation Sample M_Relaxed_* 8-direction locomotion retargeted onto SK_Ashen_MetaHuman!
	// (M_Neutral_Run/Sprint in GameAnimationSample hunch neck_01 52 deg forward over an upright pelvis; M_Relaxed_* stays natural & upright.)
	auto LoadJohnLoco = [](const TCHAR* Name) -> UAnimSequence*
	{
		const FString Pkg = FString::Printf(TEXT("/Game/Art/Animations/JohnAshenSpire/Locomotion/%s"), Name);
		if (!FPackageName::DoesPackageExist(Pkg))
		{
			return nullptr;
		}
		const FString Obj = FString::Printf(TEXT("%s.%s"), *Pkg, Name);
		return LoadObject<UAnimSequence>(nullptr, *Obj);
	};

	FullBodyLocomotionSet = FAshenDirectionalLocomotionSet();
	// Use upright heroic Neutral Stand Idle (Relaxed Stand Idle has slouched forward "computer-neck" posture!),
	// paired with upright athletic Relaxed 8-dir Walk/Run/Sprint loops!
	FullBodyLocomotionSet.Idle    = LoadJohnLoco(TEXT("A_John_Neutral_Stand_Idle_Loop"));
	FullBodyLocomotionSet.WalkF   = LoadJohnLoco(TEXT("A_John_Relaxed_Walk_Loop_F"));
	FullBodyLocomotionSet.WalkFL  = LoadJohnLoco(TEXT("A_John_Relaxed_Walk_Loop_FL"));
	FullBodyLocomotionSet.WalkFR  = LoadJohnLoco(TEXT("A_John_Relaxed_Walk_Loop_FR"));
	FullBodyLocomotionSet.WalkB   = LoadJohnLoco(TEXT("A_John_Relaxed_Walk_Loop_B"));
	FullBodyLocomotionSet.WalkBL  = LoadJohnLoco(TEXT("A_John_Relaxed_Walk_Loop_BL"));
	FullBodyLocomotionSet.WalkBR  = LoadJohnLoco(TEXT("A_John_Relaxed_Walk_Loop_BR"));
	FullBodyLocomotionSet.WalkL   = LoadJohnLoco(TEXT("A_John_Relaxed_Walk_Loop_LL"));
	FullBodyLocomotionSet.WalkR   = LoadJohnLoco(TEXT("A_John_Relaxed_Walk_Loop_RL"));
	FullBodyLocomotionSet.RunF    = LoadJohnLoco(TEXT("A_John_Relaxed_Run_Loop_F"));
	FullBodyLocomotionSet.RunFL   = LoadJohnLoco(TEXT("A_John_Relaxed_Run_Loop_FL"));
	FullBodyLocomotionSet.RunFR   = LoadJohnLoco(TEXT("A_John_Relaxed_Run_Loop_FR"));
	FullBodyLocomotionSet.RunB    = LoadJohnLoco(TEXT("A_John_Relaxed_Run_Loop_B"));
	FullBodyLocomotionSet.RunBL   = LoadJohnLoco(TEXT("A_John_Relaxed_Run_Loop_BL"));
	FullBodyLocomotionSet.RunBR   = LoadJohnLoco(TEXT("A_John_Relaxed_Run_Loop_BR"));
	FullBodyLocomotionSet.RunL    = LoadJohnLoco(TEXT("A_John_Relaxed_Run_Loop_LL"));
	FullBodyLocomotionSet.RunR    = LoadJohnLoco(TEXT("A_John_Relaxed_Run_Loop_RL"));
	FullBodyLocomotionSet.SprintF = LoadJohnLoco(TEXT("A_John_Relaxed_Sprint_Loop_F"));

	FullBodyIdleAnim = FullBodyLocomotionSet.Idle;
	if (FPackageName::DoesPackageExist(TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Idle_01")))
	{
		FullBodyArmedIdleAnim = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Idle_01.A_John_Combat_Idle_01"));
	}
	FullBodyWalkAnim = FullBodyLocomotionSet.WalkF;
	FullBodyTurnLeftAnim  = LoadJohnLoco(TEXT("A_John_Neutral_Stand_Turn_090_L"));
	FullBodyTurnRightAnim = LoadJohnLoco(TEXT("A_John_Neutral_Stand_Turn_090_R"));
	if (!FullBodyWalkAnim && FPackageName::DoesPackageExist(TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Walk_01")))
	{
		FullBodyWalkAnim = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Walk_01.A_John_Combat_Walk_01"));
	}

	if (UAshenAnimInstance* BodyAnim = Cast<UAshenAnimInstance>(BodyMesh->GetAnimInstance()))
	{
		if (FullBodyLocomotionSet.IsValid())
		{
			BodyAnim->SetDirectionalLocomotionSet(FullBodyLocomotionSet);
		}
		else
		{
			BodyAnim->SetLocomotionState(FullBodyIdleAnim, FullBodyWalkAnim, 0.f, 1.0f);
		}
		BodyAnim->SetHandPoses(
			bBareBodyTestMode ? EAshenHandPose::RelaxedOpen : EAshenHandPose::OffhandReady,
			bBareBodyTestMode ? EAshenHandPose::RelaxedOpen : EAshenHandPose::SwordGrip,
			1.0f);
	}

	// Weapon attachment happens in RefreshWeaponVisuals (from the equipped UWeaponDataAsset), called after this.

	// Initialize shared UE 5.9 Mutable + Physical Forma Hip Scabbard Equipment
	if (EquipmentComponent)
	{
		EquipmentComponent->OnEquipmentChanged.RemoveAll(this);
		EquipmentComponent->OnEquipmentChanged.AddWeakLambda(this, [this](const FAshenEquipmentLoadout&)
		{
			UpdateFirstPersonBodyState(0.f, /*bForceImmediate=*/true);
		});

		FAshenEquipmentLoadout StarterLoadout;
		StarterLoadout.Chest = EAshenChestGear::MeshyGambeson;
		StarterLoadout.bPants = true;
		StarterLoadout.bBoots = true;
		StarterLoadout.bGloves = true;
		StarterLoadout.bShoulders = false;
		StarterLoadout.bCloak = false;
		StarterLoadout.bHipScabbard = true;
		EquipmentComponent->InitializeForBodyMesh(BodyMesh, StarterLoadout);
	}
}

float AAshenCharacter::ComputeAgilityTurnRateDegPerSec() const
{
	const float Agi = AttributeSet ? AttributeSet->GetAgility() : 10.f;
	// Level 1 baseline (AGI 10) = 200 deg/s (weighty 6'4" warrior turn); high AGI (50+) reaches ~420+ deg/s!
	return FMath::Clamp(145.f + Agi * 5.5f, 160.f, 520.f);
}

void AAshenCharacter::OnCycleChestABPressed()
{
	if (!EquipmentComponent)
	{
		return;
	}
	EquipmentComponent->CycleChestAB();
	if (CombatComponent)
	{
		CombatComponent->RecordCombatEvent(FString::Printf(TEXT("CHEST A/B [J]: %s"), *EquipmentComponent->GetChestDisplayName().ToUpper()));
	}
}

void AAshenCharacter::OnToggleFullArmorPressed()
{
	if (!EquipmentComponent)
	{
		return;
	}
	const bool bEquipped = EquipmentComponent->ToggleFullStarterSet();
	if (CombatComponent)
	{
		CombatComponent->RecordCombatEvent(bEquipped ? TEXT("STARTER ARMOR [K]: EQUIPPED (MUTABLE)") : TEXT("STARTER ARMOR [K]: BARE BODY"));
	}
}

void AAshenCharacter::OnToggleSheatheWeaponPressed()
{
	if (!EquipmentComponent)
	{
		return;
	}
	const bool bSheathed = EquipmentComponent->ToggleWeaponSheathed();
	if (CombatComponent)
	{
		CombatComponent->RecordCombatEvent(bSheathed ? TEXT("SWORD SHEATHED IN HIP SCABBARD [U]") : TEXT("SWORD DRAWN [U]"));
	}
	UpdateFirstPersonBodyState(0.f, true);
}

void AAshenCharacter::UnsheatheWeaponForCombat()
{
	if (EquipmentComponent && EquipmentComponent->IsWeaponSheathed())
	{
		EquipmentComponent->SetWeaponSheathed(false);
	}
}

bool AAshenCharacter::IsLocalFirstPersonViewer() const
{
	// Require a local PlayerController so server-owned AI controllers (e.g. Rival Climbers) never receive 1P clips.
	const APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC || !PC->IsLocalPlayerController())
	{
		return false;
	}
	const AActor* ViewTarget = PC->GetViewTarget();
	return (ViewTarget == nullptr || ViewTarget == this);
}

FVector AAshenCharacter::GetFirstPersonCameraBaseWorldLocation() const
{
	if (const UCapsuleComponent* Cap = GetCapsuleComponent())
	{
		return Cap->GetComponentTransform().TransformPosition(FirstPersonCameraBaseCm);
	}
	return GetActorLocation() + FirstPersonCameraBaseCm;
}

float AAshenCharacter::ComputeKickCameraPitchDipDeg() const
{
	if (!IsLocalFirstPersonViewer() || KickCameraPitchDipDeg <= 0.f)
	{
		return 0.f;
	}
	const USkeletalMeshComponent* BodyMesh = GetMesh();
	const UAshenAnimInstance* AnimInst = BodyMesh ? Cast<UAshenAnimInstance>(BodyMesh->GetAnimInstance()) : nullptr;
	const UWeaponDataAsset* Weapon = CombatComponent ? CombatComponent->GetEquippedWeapon() : nullptr;
	if (!AnimInst || !Weapon)
	{
		return 0.f;
	}
	const UAnimSequence* ActiveSeq = AnimInst->GetActiveActionSequence();
	const UAnimSequence* KickSeq = Weapon->Anim1P_Kick.Get();
	if (!ActiveSeq || !KickSeq || ActiveSeq != KickSeq)
	{
		return 0.f;
	}
	const float Weight = FMath::Clamp(AnimInst->GetActiveActionWeight(), 0.f, 1.f);
	if (Weight <= KINDA_SMALL_NUMBER)
	{
		return 0.f;
	}
	const float PlayLen = FMath::Max(0.05f, ActiveSeq->GetPlayLength());
	const float U = FMath::Clamp(AnimInst->GetActiveActionTime() / PlayLen, 0.f, 1.f);
	if (U < 0.06f || U > 0.87f)
	{
		return 0.f;
	}
	float DipAlpha = 1.f;
	if (U < 0.24f)
	{
		DipAlpha = FMath::SmoothStep(0.06f, 0.24f, U);
	}
	else if (U > 0.54f)
	{
		DipAlpha = 1.f - FMath::SmoothStep(0.54f, 0.87f, U);
	}
	return KickCameraPitchDipDeg * DipAlpha * Weight;
}

void AAshenCharacter::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	Super::CalcCamera(DeltaTime, OutResult);
	if (FirstPersonCamera && FirstPersonCamera->IsActive())
	{
		const float TargetDip = ComputeKickCameraPitchDipDeg();
		if (TargetDip > KINDA_SMALL_NUMBER)
		{
			// Track the authored smoothstep curve directly while Anim1P_Kick is driving.
			SmoothedKickCameraPitchDipDeg = TargetDip;
		}
		else if (!IsLocalFirstPersonViewer())
		{
			SmoothedKickCameraPitchDipDeg = 0.f;
		}
		else if (SmoothedKickCameraPitchDipDeg > KINDA_SMALL_NUMBER)
		{
			// If Kick is interrupted mid-dip (e.g. hit reaction), ease smoothly back to 0 instead of snapping in 1 frame.
			const float ClampedDt = FMath::Clamp(DeltaTime, 0.001f, 0.05f);
			SmoothedKickCameraPitchDipDeg = FMath::FInterpTo(SmoothedKickCameraPitchDipDeg, 0.f, ClampedDt, 14.f);
			if (SmoothedKickCameraPitchDipDeg < 0.05f)
			{
				SmoothedKickCameraPitchDipDeg = 0.f;
			}
		}

		if (SmoothedKickCameraPitchDipDeg > KINDA_SMALL_NUMBER)
		{
			OutResult.Rotation.Pitch = FMath::Clamp(OutResult.Rotation.Pitch - SmoothedKickCameraPitchDipDeg, -89.f, 89.f);
		}
	}
}

void AAshenCharacter::UpdateFirstPersonBodyState(float DeltaTime, bool bForceImmediate)
{
	if (FirstPersonCamera)
	{
		FirstPersonCamera->SetActive(true);
	}

	// Hide head bone when viewed through our own 1P camera; unhide automatically when viewed by an external camera (camp/cutscene/audit)
	bool bExternalView = false;
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		const AActor* ViewTarget = PC->GetViewTarget();
		bExternalView = (ViewTarget != nullptr && ViewTarget != this);
	}

	const bool bSheathed = EquipmentComponent && EquipmentComponent->IsWeaponSheathed();
	const bool bArmedNow = !bBareBodyTestMode && !bSheathed;
	if (WeaponMeshComp)
	{
		WeaponMeshComp->SetVisibility(bArmedNow && WeaponMeshComp->GetStaticMesh() != nullptr, false);
	}

	if (USkeletalMeshComponent* BodyMesh = GetMesh())
	{
		if (bHasFullBodyMesh)
		{
			BodyMesh->SetRelativeLocation(FVector(bExternalView ? 0.f : -7.f, 0.f, -96.f));

			const bool bWantHeadHidden = !bExternalView;
			if (FullBodyHeadMeshComp && bUsingSplitBodyHead)
			{
				FullBodyHeadMeshComp->SetOwnerNoSee(false);
			}
			if (bForceImmediate || (bWantHeadHidden != bFirstPersonHeadHidden))
			{
				auto SetBoneHiddenSafe = [](USkeletalMeshComponent* Comp, const FName BoneName, bool bHide)
				{
					if (Comp && Comp->GetBoneIndex(BoneName) != INDEX_NONE)
					{
						if (bHide)
						{
							Comp->HideBoneByName(BoneName, PBO_None);
						}
						else
						{
							Comp->UnHideBoneByName(BoneName);
						}
					}
				};

				SetBoneHiddenSafe(BodyMesh, TEXT("head"), bWantHeadHidden);
				SetBoneHiddenSafe(FullBodyHeadMeshComp, TEXT("head"), bWantHeadHidden);
				SetBoneHiddenSafe(BodyMesh, TEXT("neck_01"), false);
				SetBoneHiddenSafe(BodyMesh, TEXT("clavicle_l"), false);
				SetBoneHiddenSafe(BodyMesh, TEXT("clavicle_r"), false);
				SetBoneHiddenSafe(BodyMesh, TEXT("upperarm_l"), false);
				SetBoneHiddenSafe(BodyMesh, TEXT("upperarm_r"), false);
				bFirstPersonHeadHidden = bWantHeadHidden;
			}

			// Agility-scaled grounded turn weight & 1P Turn-In-Place footwork
			const float AgiTurnRate = ComputeAgilityTurnRateDegPerSec();
			if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
			{
				MoveComp->RotationRate = FRotator(0.f, AgiTurnRate, 0.f);
			}

			const FVector Vel = GetVelocity();
			const float Speed2D = Vel.Size2D();
			const float CurActorYaw = GetActorRotation().Yaw;
			if (!bHasPrevActorYaw || bForceImmediate)
			{
				PrevActorYawForTurn = CurActorYaw;
				bHasPrevActorYaw = true;
			}

			if (UAshenAnimInstance* BodyAnim = Cast<UAshenAnimInstance>(BodyMesh->GetAnimInstance()))
			{
				if (DeltaTime > 0.f)
				{
					const float DeltaActorYaw = FMath::FindDeltaAngleDegrees(PrevActorYawForTurn, CurActorYaw);
					BodyRootYawOffset = FMath::Clamp(BodyRootYawOffset - DeltaActorYaw, -78.f, 78.f);

					if (Speed2D > 20.f)
					{
						BodyRootYawOffset = FMath::FInterpConstantTo(BodyRootYawOffset, 0.f, DeltaTime, AgiTurnRate * 1.35f);
						if (bTurningInPlace)
						{
							bTurningInPlace = false;
							ActiveTurnInPlaceDir = 0;
							BodyAnim->ReturnToLocomotion(0.14f);
						}
					}
					else
					{
						if (!bTurningInPlace && FMath::Abs(BodyRootYawOffset) > 36.f)
						{
							bTurningInPlace = true;
							const int32 TurnDir = (BodyRootYawOffset < 0.f) ? 1 : -1;
							ActiveTurnInPlaceDir = TurnDir;
							UAnimSequence* TurnAnim = (TurnDir > 0) ? FullBodyTurnRightAnim.Get() : FullBodyTurnLeftAnim.Get();
							if (TurnAnim)
							{
								const float TurnPlayRate = FMath::Clamp(AgiTurnRate / 200.f, 0.85f, 1.55f);
								BodyAnim->PlayCombatAction(TurnAnim, 0.12f, 0.18f, true, TurnPlayRate, false);
							}
						}

						if (bTurningInPlace)
						{
							const int32 DesiredDir = (BodyRootYawOffset < 0.f) ? 1 : -1;
							if (DesiredDir != ActiveTurnInPlaceDir && FMath::Abs(BodyRootYawOffset) > 22.f)
							{
								ActiveTurnInPlaceDir = DesiredDir;
								UAnimSequence* TurnAnim = (DesiredDir > 0) ? FullBodyTurnRightAnim.Get() : FullBodyTurnLeftAnim.Get();
								if (TurnAnim)
								{
									const float TurnPlayRate = FMath::Clamp(AgiTurnRate / 200.f, 0.85f, 1.55f);
									BodyAnim->PlayCombatAction(TurnAnim, 0.12f, 0.18f, true, TurnPlayRate, false);
								}
							}

							BodyRootYawOffset = FMath::FInterpConstantTo(BodyRootYawOffset, 0.f, DeltaTime, AgiTurnRate * 0.92f);
							if (FMath::Abs(BodyRootYawOffset) < 3.f)
							{
								BodyRootYawOffset = 0.f;
								bTurningInPlace = false;
								ActiveTurnInPlaceDir = 0;
								BodyAnim->ReturnToLocomotion(0.16f);
							}
						}
					}
				}

				BodyMesh->SetRelativeRotation(FRotator(0.f, -90.f + BodyRootYawOffset, 0.f));

				// Switch standing idle: local 1P armed uses authored A1.5 GuardIdle; remote co-op & external views stay on 3P mocap idle.
				const UWeaponDataAsset* Weapon = CombatComponent ? CombatComponent->GetEquippedWeapon() : nullptr;
				const bool bLocal1PViewer = IsLocalFirstPersonViewer();
				if (Weapon != Cached1PGuardWeapon.Get())
				{
					Cached1PGuardWeapon = Weapon;
					Cached1PGuardIdleAnim = nullptr;
					bLoggedMissing1PGuardIdle = false;
				}
				UAnimSequence* DesiredIdle = FullBodyIdleAnim;
				if (bArmedNow)
				{
					if (bLocal1PViewer && Weapon && !Weapon->Anim1P_GuardIdle.IsNull())
					{
						if (!Cached1PGuardIdleAnim && !bLoggedMissing1PGuardIdle)
						{
							Cached1PGuardIdleAnim = Weapon->Anim1P_GuardIdle.LoadSynchronous();
							if (!Cached1PGuardIdleAnim)
							{
								bLoggedMissing1PGuardIdle = true;
								UE_LOG(LogAshenCombat, Error, TEXT("AAshenCharacter::UpdateFirstPersonBodyState: Failed to load Anim1P_GuardIdle (%s)"),
									*Weapon->Anim1P_GuardIdle.ToString());
							}
						}
						DesiredIdle = Cached1PGuardIdleAnim ? Cached1PGuardIdleAnim.Get() : FullBodyArmedIdleAnim.Get();
					}
					else
					{
						DesiredIdle = FullBodyArmedIdleAnim.Get();
					}
				}
				if (DesiredIdle && DesiredIdle != FullBodyLocomotionSet.Idle)
				{
					FullBodyLocomotionSet.Idle = DesiredIdle;
					BodyAnim->SetDirectionalLocomotionSet(FullBodyLocomotionSet);
				}

				const float FwdSpeed   = FVector::DotProduct(Vel, GetActorForwardVector());
				const float RightSpeed = FVector::DotProduct(Vel, GetActorRightVector());
				if (FullBodyLocomotionSet.IsValid())
				{
					BodyAnim->UpdateDirectionalLocomotion(FwdSpeed, RightSpeed, 220.f, WalkSpeed, SprintSpeed);
				}
				else
				{
					const float SpeedNorm = FMath::Clamp(Speed2D / FMath::Max(1.f, WalkSpeed), 0.f, 1.f);
					const float WalkRate = FMath::Clamp(Speed2D / 190.f, 0.65f, 1.65f);
					BodyAnim->SetLocomotionState(FullBodyIdleAnim, FullBodyWalkAnim, SpeedNorm, WalkRate);
				}

				const EAshenCombatPhase Phase = CombatComponent ? CombatComponent->GetPhase() : EAshenCombatPhase::Idle;
				const bool bInActiveCombat = CombatComponent && (Phase != EAshenCombatPhase::Idle || CombatComponent->IsBlocking());
				const EAshenHandPose LeftPose  = (!bArmedNow) ? (bInActiveCombat ? EAshenHandPose::FistClosed : EAshenHandPose::RelaxedOpen)
					: EAshenHandPose::OffhandReady;
				const EAshenHandPose RightPose = (!bArmedNow) ? (bInActiveCombat ? EAshenHandPose::FistClosed : EAshenHandPose::RelaxedOpen) : EAshenHandPose::SwordGrip;
				BodyAnim->SetHandPoses(LeftPose, RightPose, 1.0f);

				const bool bIdleIs1PAuthored = bLocal1PViewer && bArmedNow && Weapon && Weapon->IsFirstPersonAuthoredAnim(FullBodyLocomotionSet.Idle);
				const bool bActionIs1PAuthored = bLocal1PViewer && Weapon && Weapon->IsFirstPersonAuthoredAnim(BodyAnim->GetActiveActionSequence());
				const bool bDriving1PAuthored = bActionIs1PAuthored
					|| (bIdleIs1PAuthored && Phase == EAshenCombatPhase::Idle && !bIsInspectingWeapon && !bIsPlayingIdleFidget && !bTurningInPlace);
				BodyAnim->SetKeepIdleUpperBodyOnMove(bIdleIs1PAuthored);

				const float ArmorBulk = EquipmentComponent ? EquipmentComponent->GetShoulderClearanceBulk() : 0.f;
				BodyAnim->SetWeaponClearanceConfig(bDriving1PAuthored ? 0.f : ArmorBulk, bArmedNow);

				// Look-down eye blend (local 1P only): the fixed capsule camera floats above and behind the crouched combat
				// stance, so looking down showed the inside of the collar. Blend toward the animated eye point as pitch drops.
				if (FirstPersonCamera)
				{
					FVector CamTargetCm = FirstPersonCameraBaseCm;
					if (bLocal1PViewer && BodyMesh->GetBoneIndex(TEXT("head")) != INDEX_NONE)
					{
						const FRotator CtrlRot = GetControlRotation();
						const float DownDeg = -FRotator::NormalizeAxis(CtrlRot.Pitch);
						const float EyeAlpha = FMath::SmoothStep(LookDownStartPitchDeg, LookDownFullPitchDeg, DownDeg);
						if (EyeAlpha > 0.f)
						{
							const FVector EyeW = BodyMesh->GetBoneLocation(TEXT("head"), EBoneSpaces::WorldSpace)
								+ FRotator(0.f, CtrlRot.Yaw, 0.f).RotateVector(LookDownEyeOffsetCm);
							const FVector EyeCm = GetCapsuleComponent()->GetComponentTransform().InverseTransformPosition(EyeW);
							CamTargetCm = FMath::Lerp(FirstPersonCameraBaseCm, EyeCm, EyeAlpha);
						}
					}
					SmoothedFirstPersonCameraCm = bForceImmediate ? CamTargetCm : FMath::VInterpTo(SmoothedFirstPersonCameraCm, CamTargetCm, DeltaTime, 12.f);
					FirstPersonCamera->SetRelativeLocation(SmoothedFirstPersonCameraCm);
				}

				// Local-viewer-only 1P camera-space view layer (Two-Bone IK + upper-spine pitch).
				// Priority:
				//   1. Active combo node with data-driven `FAshen1PSwingPath` (T1): drives right sword arm directly in camera
				//      space with 0.96 reach clamp and zero 14/s weight lag; left arm & torso stay driven by the underlying clip.
				//   2. Smooth 0.10 s fade-out from last sampled path pose if a path-driven swing is interrupted mid-flight
				//      (LMB-hold promotion to heavy, chain-cancel, stagger, block, dodge).
				//   3. Authored 1P clip without a SwingPath (GuardIdle, Kick): arm IK stays at 0 so the clip drives cleanly.
				//   4. Legacy 3P fallback clips: Guard/Block camera-space IK.
				// Remote co-op observers and external inspection cameras always see the untouched 3P pose.
				FAshen1PViewLayerState ViewLayer;
				const bool bLocalFirstPerson = bLocal1PViewer && bArmedNow && FirstPersonCamera != nullptr && Weapon != nullptr;
				const FAshenComboNode* ActiveComboNode = CombatComponent ? CombatComponent->GetActiveComboNode() : nullptr;
				const bool bInSwingPhase = (Phase == EAshenCombatPhase::Windup || Phase == EAshenCombatPhase::Active || Phase == EAshenCombatPhase::Recovery);
				const bool bSwingPathActive = bLocalFirstPerson && bInSwingPhase
					&& !bIsInspectingWeapon && !bIsPlayingIdleFidget
					&& !(CombatComponent && CombatComponent->IsDead())
					&& ActiveComboNode && ActiveComboNode->SwingPath.bEnabled && ActiveComboNode->SwingPath.Keys.Num() > 0;

				if (!bSwingPathActive && (!bLocalFirstPerson || bForceImmediate))
				{
					bWasPathDrivingRightArm = false;
					PathInterruptFadeAlpha = 0.f;
				}

				if (bLocalFirstPerson && (bSwingPathActive || bWasPathDrivingRightArm || bDriving1PAuthored || Weapon->FirstPersonGuardPose.bEnable1PViewLayer))
				{
					const FAshen1PGuardPose& Guard = Weapon->FirstPersonGuardPose;
					const float PhaseAlpha = CombatComponent ? CombatComponent->GetPhaseAlpha() : 0.f;

					const FVector CamWorldLoc = FirstPersonCamera->GetComponentLocation();
					const FRotator CamWorldRot = Controller ? Controller->GetControlRotation() : FirstPersonCamera->GetComponentRotation();
					const FTransform CamToWorld(CamWorldRot, CamWorldLoc);
					const FTransform WorldToMeshCS = BodyMesh->GetComponentTransform().Inverse();
					const FTransform CamToCS = CamToWorld * WorldToMeshCS;

					const float NormPitch = FRotator::NormalizeAxis(CamWorldRot.Pitch);
					const bool bKickingNow = CombatComponent && CombatComponent->IsKicking();
					const float PitchScale = (bDriving1PAuthored || bSwingPathActive) ? (bKickingNow ? 0.f : 0.55f) : 0.65f;

					ViewLayer.bActive = true;
					ViewLayer.CamToCSRot = CamToCS.GetRotation().GetNormalized();
					ViewLayer.SpinePitchDeg = FMath::Clamp(NormPitch, -Guard.MaxSpinePitchDeg, Guard.MaxSpinePitchDeg) * PitchScale;

					bool bHandledByPath = false;
					if (bSwingPathActive)
					{
						const EAshenSwingPhase SwingPhase = (Phase == EAshenCombatPhase::Active)
							? EAshenSwingPhase::Active
							: (Phase == EAshenCombatPhase::Recovery ? EAshenSwingPhase::Recovery : EAshenSwingPhase::Windup);
						FAshen1PSwingSample PathSample;
						if (ActiveComboNode->SwingPath.Sample(SwingPhase, PhaseAlpha, PathSample))
						{
							const float BlendEnv = ActiveComboNode->SwingPath.ComputeBlendFactor(SwingPhase, PhaseAlpha);
							const float PathPosW = FMath::Clamp(ActiveComboNode->SwingPath.PosWeight * BlendEnv, 0.f, 1.f);
							const float PathRotW = FMath::Clamp(ActiveComboNode->SwingPath.RotWeight * BlendEnv, 0.f, 1.f);
							const float HeightOffset = Guard.GuardHeightOffsetCm + (bHas1PGuardHeightOverride ? Override1PGuardHeightCm : 0.f);

							ViewLayer.PosWeight = PathPosW;
							ViewLayer.LeftPosWeight = 0.f; // Left off-hand stays clip-driven (windup brace -> clear)
							ViewLayer.RightRotWeight = PathRotW;
							ViewLayer.LeftRotWeight = 0.f;
							ViewLayer.bDirectWeights = true;
							ViewLayer.bClampRightArmReach = true;

							ViewLayer.RightTargetCS = CamToCS.TransformPosition(PathSample.HandCam + FVector(0.f, 0.f, HeightOffset));
							ViewLayer.RightPoleCS   = CamToCS.TransformPosition(PathSample.ElbowPoleCam + FVector(0.f, 0.f, HeightOffset));

							if (const USkeletalMeshSocket* WeapSock = BodyMesh->GetSocketByName(TEXT("weapon_r_socket")))
							{
								const FVector BladeUpCS   = CamToCS.TransformVectorNoScale(PathSample.BladeUpCam).GetSafeNormal();
								const FVector BladeEdgeCS = CamToCS.TransformVectorNoScale(PathSample.BladeEdgeCam).GetSafeNormal();
								if (!BladeUpCS.IsNearlyZero() && !BladeEdgeCS.IsNearlyZero())
								{
									const FQuat DesiredWeapCS = FRotationMatrix::MakeFromZX(BladeUpCS, BladeEdgeCS).ToQuat();
									const FQuat WeapLocalRot  = WeapSock->GetSocketLocalTransform().GetRotation();
									ViewLayer.DesiredRightHandCSRot = (DesiredWeapCS * WeapLocalRot.Inverse()).GetNormalized();
									ViewLayer.bApplyRightHandRot = true;
								}
							}

							bWasPathDrivingRightArm = true;
							PathInterruptFadeAlpha = 1.f;
							LastPathPosWeight = PathPosW;
							LastPathRotWeight = PathRotW;
							LastPathRightTargetCS = ViewLayer.RightTargetCS;
							LastPathRightPoleCS = ViewLayer.RightPoleCS;
							LastPathRightHandCSRot = ViewLayer.DesiredRightHandCSRot;
							bHandledByPath = true;
						}
					}
					else if (bWasPathDrivingRightArm)
					{
						// Interrupted mid-swing (promotion, chain-cancel, stagger, block, dodge): ease out from last sampled pose
						if (LastPathPosWeight <= 0.05f && LastPathRotWeight <= 0.05f)
						{
							bWasPathDrivingRightArm = false;
							PathInterruptFadeAlpha = 0.f;
						}
						else
						{
							PathInterruptFadeAlpha = FMath::Max(0.f, PathInterruptFadeAlpha - FMath::Clamp(DeltaTime, 0.001f, 0.05f) / 0.10f);
							if (PathInterruptFadeAlpha > KINDA_SMALL_NUMBER)
							{
								ViewLayer.PosWeight = LastPathPosWeight * PathInterruptFadeAlpha;
								ViewLayer.LeftPosWeight = 0.f;
								ViewLayer.RightRotWeight = LastPathRotWeight * PathInterruptFadeAlpha;
								ViewLayer.LeftRotWeight = 0.f;
								ViewLayer.bDirectWeights = true;
								ViewLayer.bClampRightArmReach = true;
								ViewLayer.RightTargetCS = LastPathRightTargetCS;
								ViewLayer.RightPoleCS = LastPathRightPoleCS;
								ViewLayer.DesiredRightHandCSRot = LastPathRightHandCSRot;
								ViewLayer.bApplyRightHandRot = true;
								bHandledByPath = true;
							}
							else
							{
								bWasPathDrivingRightArm = false;
							}
						}
					}

					if (!bHandledByPath)
					{
						float PosW = 0.f;
						float RRotW = 0.f;
						float LRotW = 0.f;
						const bool bUseBlockPose = (Phase == EAshenCombatPhase::Blocking);

						if (bDriving1PAuthored || bIsInspectingWeapon || bIsPlayingIdleFidget || Phase == EAshenCombatPhase::Staggered || (CombatComponent && CombatComponent->IsDead()))
						{
							PosW = 0.f; RRotW = 0.f; LRotW = 0.f;
						}
						else if (Phase == EAshenCombatPhase::Idle)
						{
							PosW = Guard.IdleWeight; RRotW = Guard.IdleWeight; LRotW = Guard.IdleWeight;
						}
						else if (Phase == EAshenCombatPhase::Blocking)
						{
							PosW = Guard.BlockWeight; RRotW = Guard.BlockWeight; LRotW = Guard.BlockWeight;
						}
						else if (Phase == EAshenCombatPhase::Windup)
						{
							PosW = FMath::Lerp(Guard.IdleWeight, Guard.WindupWeight, PhaseAlpha);
							RRotW = 0.25f * (1.f - PhaseAlpha);
							LRotW = Guard.WindupWeight;
						}
						else if (Phase == EAshenCombatPhase::Active)
						{
							PosW = Guard.ActiveWeight;
							RRotW = 0.f;
							LRotW = 0.45f;
						}
						else if (Phase == EAshenCombatPhase::Recovery)
						{
							PosW = FMath::Lerp(Guard.ActiveWeight, Guard.RecoveryWeight, PhaseAlpha);
							RRotW = 0.50f * PhaseAlpha;
							LRotW = Guard.RecoveryWeight;
						}

						const float HeightOffset = Guard.GuardHeightOffsetCm + (bHas1PGuardHeightOverride ? Override1PGuardHeightCm : 0.f);
						const FVector RightTargetCam = (bUseBlockPose ? Guard.RightHandBlockTargetCm : Guard.RightHandIdleTargetCm) + FVector(0.f, 0.f, HeightOffset);
						const FVector LeftTargetCam  = (bUseBlockPose ? Guard.LeftHandBlockTargetCm  : Guard.LeftHandIdleTargetCm)  + FVector(0.f, 0.f, HeightOffset);

						ViewLayer.PosWeight = PosW;
						ViewLayer.LeftPosWeight = -1.f;
						ViewLayer.RightRotWeight = RRotW;
						ViewLayer.LeftRotWeight = LRotW;

						ViewLayer.RightTargetCS = CamToCS.TransformPosition(RightTargetCam);
						ViewLayer.RightPoleCS   = CamToCS.TransformPosition(Guard.RightElbowPoleCamCm);
						ViewLayer.LeftTargetCS  = CamToCS.TransformPosition(LeftTargetCam);
						ViewLayer.LeftPoleCS    = CamToCS.TransformPosition(Guard.LeftElbowPoleCamCm);

						// Solve exact CS hand rotations from socket_contract.json local transforms so the blade faces camera targets with zero Euler guesswork
						if (const USkeletalMeshSocket* WeapSock = BodyMesh->GetSocketByName(TEXT("weapon_r_socket")))
						{
							const FVector BladeUpCS   = CamToCS.TransformVectorNoScale(Guard.RightBladeUpCam).GetSafeNormal();
							const FVector BladeEdgeCS = CamToCS.TransformVectorNoScale(Guard.RightBladeEdgeCam).GetSafeNormal();
							if (!BladeUpCS.IsNearlyZero() && !BladeEdgeCS.IsNearlyZero())
							{
								const FQuat DesiredWeapCS = FRotationMatrix::MakeFromZX(BladeUpCS, BladeEdgeCS).ToQuat();
								const FQuat WeapLocalRot  = WeapSock->GetSocketLocalTransform().GetRotation();
								ViewLayer.DesiredRightHandCSRot = (DesiredWeapCS * WeapLocalRot.Inverse()).GetNormalized();
								ViewLayer.bApplyRightHandRot = true;
							}
						}
					}
				}
				BodyAnim->SetFirstPersonViewLayer(ViewLayer, bForceImmediate);
			}
			PrevActorYawForTurn = CurActorYaw;
		}
	}
}

void AAshenCharacter::OnInspectWeaponPressed()
{
	TriggerWeaponInspect();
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
	UnsheatheWeaponForCombat();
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
	UnsheatheWeaponForCombat();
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
	UnsheatheWeaponForCombat();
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

void AAshenCharacter::OnSkill1Pressed()  { UnsheatheWeaponForCombat(); CancelInspectOrFidget(0.05f); if (SkillComponent) { SkillComponent->HandleSkillPressed(EAshenSkillSlot::MainSkill1); } }
void AAshenCharacter::OnSkill1Released() { if (SkillComponent) { SkillComponent->HandleSkillReleased(EAshenSkillSlot::MainSkill1); } }
void AAshenCharacter::OnSkill2Pressed()  { UnsheatheWeaponForCombat(); CancelInspectOrFidget(0.05f); if (SkillComponent) { SkillComponent->HandleSkillPressed(EAshenSkillSlot::MainSkill2); } }
void AAshenCharacter::OnSkill2Released() { if (SkillComponent) { SkillComponent->HandleSkillReleased(EAshenSkillSlot::MainSkill2); } }
void AAshenCharacter::OnSkill3Pressed()  { UnsheatheWeaponForCombat(); CancelInspectOrFidget(0.05f); if (SkillComponent) { SkillComponent->HandleSkillPressed(EAshenSkillSlot::SubclassSkill); } }
void AAshenCharacter::OnSkill3Released() { if (SkillComponent) { SkillComponent->HandleSkillReleased(EAshenSkillSlot::SubclassSkill); } }
void AAshenCharacter::OnSkill4Pressed()  { UnsheatheWeaponForCombat(); CancelInspectOrFidget(0.05f); if (SkillComponent) { SkillComponent->HandleSkillPressed(EAshenSkillSlot::ComboSkill); } }
void AAshenCharacter::OnSkill4Released() { if (SkillComponent) { SkillComponent->HandleSkillReleased(EAshenSkillSlot::ComboSkill); } }

void AAshenCharacter::OnDodgePressed()
{
	UnsheatheWeaponForCombat();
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
