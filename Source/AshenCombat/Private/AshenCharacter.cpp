// Copyright Ashen Spire. All Rights Reserved.

#include "AshenCharacter.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimSequence.h"
#include "AshenAnimInstance.h"
#include "AshenHeadAnimInstance.h"
#include "AshenAttributeSet.h"
#include "AshenAudioSubsystem.h"
#include "AshenBladeTrailComponent.h"
#include "AshenCombatAudioConfig.h"
#include "AshenCombatComponent.h"
#include "AshenCombatModule.h"
#include "AshenEnemyCharacter.h"
#include "AshenEquipmentComponent.h"
#include "AshenSkillComponent.h"
#include "SAshenLootMenuWidget.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Framework/Application/SlateApplication.h"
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
	// UE 5.9 native Split-Rig First-Person rendering: dedicated 1P FOV & capsule-safe depth scale prevent blade wall clipping.
	FirstPersonCamera->bEnableFirstPersonFieldOfView = true;
	FirstPersonCamera->FirstPersonFieldOfView = FirstPersonArmsFOV;
	FirstPersonCamera->bEnableFirstPersonScale = true;
	FirstPersonCamera->FirstPersonScale = FirstPersonArmsDepthScale;

	// Camera-attached Split-Rig pivot (procedural mouse sway, stride bob, landing dip, guard height override)
	Arms1PRigPivot = CreateDefaultSubobject<USceneComponent>(TEXT("Arms1PRigPivot"));
	Arms1PRigPivot->SetupAttachment(FirstPersonCamera);
	Arms1PRigPivot->SetRelativeLocation(FVector::ZeroVector);
	Arms1PRigPivot->SetRelativeRotation(FRotator::ZeroRotator);

	// Owner-only Split-Rig 1P arms + Mutable sleeves/gauntlets/hands ("Arms1P" component on CO_Ashen_Hero_Base)
	FirstPersonArmsMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("FirstPersonArmsMesh"));
	FirstPersonArmsMesh->SetupAttachment(Arms1PRigPivot);
	FirstPersonArmsMesh->SetRelativeLocation(FirstPersonArmsBaseOffsetCm);
	FirstPersonArmsMesh->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
	FirstPersonArmsMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FirstPersonArmsMesh->SetCastShadow(false);
	FirstPersonArmsMesh->SetOnlyOwnerSee(true);
	FirstPersonArmsMesh->SetOwnerNoSee(false);
	FirstPersonArmsMesh->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
	FirstPersonArmsMesh->bReceivesDecals = false;
	// Default to OnlyTickPoseWhenRendered so remote co-op proxies / server copies pay zero 1P anim cost;
	// upgraded to AlwaysTickPoseAndRefreshBones only while locally viewed in 1P (UpdateFirstPersonBodyState).
	FirstPersonArmsMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;

	// Owner-only Split-Rig 1P weapon attached to FirstPersonArmsMesh's weapon_r_socket
	FirstPersonWeaponMeshComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FirstPersonWeaponMeshComp"));
	FirstPersonWeaponMeshComp->SetupAttachment(FirstPersonArmsMesh);
	FirstPersonWeaponMeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FirstPersonWeaponMeshComp->SetCastShadow(false);
	FirstPersonWeaponMeshComp->SetOnlyOwnerSee(true);
	FirstPersonWeaponMeshComp->SetOwnerNoSee(false);
	FirstPersonWeaponMeshComp->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
	FirstPersonWeaponMeshComp->bReceivesDecals = false;
	FirstPersonWeaponMeshComp->SetVisibility(false);

	// Owner-only 1P blade trail (same FirstPerson LocalVertexFactory path as FirstPersonWeaponMeshComp)
	FirstPersonBladeTrail = CreateDefaultSubobject<UAshenBladeTrailComponent>(TEXT("FirstPersonBladeTrail"));
	FirstPersonBladeTrail->SetupAttachment(Arms1PRigPivot);

	// Canonical 3P Full-Body Mesh (John AshenSpire MetaHuman Body + live Mutable "Body" gear; intact for shadows/co-op/external, OwnerNoSee in local 1P)
	if (GetMesh())
	{
		GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, -96.f));
		GetMesh()->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
		GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		GetMesh()->SetCastShadow(true);
		GetMesh()->bCastHiddenShadow = true;
		GetMesh()->bReceivesDecals = false;
		GetMesh()->SetOwnerNoSee(false);
	}

	// Owner-only Split-Rig 1P lower body + clipped torso ("Body1P" component on CO_Ashen_Hero_Base; LeaderPose follower of GetMesh())
	FirstPersonBodyMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("FirstPersonBodyMesh"));
	FirstPersonBodyMesh->SetupAttachment(GetMesh() ? static_cast<USceneComponent*>(GetMesh()) : static_cast<USceneComponent*>(GetCapsuleComponent()));
	FirstPersonBodyMesh->SetRelativeLocation(FVector::ZeroVector);
	FirstPersonBodyMesh->SetRelativeRotation(FRotator::ZeroRotator);
	FirstPersonBodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FirstPersonBodyMesh->SetCastShadow(false);
	FirstPersonBodyMesh->SetOnlyOwnerSee(true);
	FirstPersonBodyMesh->SetOwnerNoSee(false);
	FirstPersonBodyMesh->bReceivesDecals = false;
	FirstPersonBodyMesh->SetDisablePostProcessBlueprint(true);
	FirstPersonBodyMesh->SetVisibility(false);
	FirstPersonBodyMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;

	FullBodyHeadMeshComp = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("FullBodyHeadMeshComp"));
	FullBodyHeadMeshComp->SetupAttachment(GetMesh() ? static_cast<USceneComponent*>(GetMesh()) : static_cast<USceneComponent*>(GetCapsuleComponent()));
	FullBodyHeadMeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FullBodyHeadMeshComp->SetCastShadow(true);
	FullBodyHeadMeshComp->bCastHiddenShadow = true;
	FullBodyHeadMeshComp->bReceivesDecals = false;
	FullBodyHeadMeshComp->SetOwnerNoSee(false);
	FullBodyHeadMeshComp->SetVisibility(false);

	// 3P / world weapon attached to GetMesh() canonical weapon_r_socket (OwnerNoSee in local 1P, visible to co-op/external/shadows)
	WeaponMeshComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WeaponMeshComp"));
	WeaponMeshComp->SetupAttachment(GetMesh() ? static_cast<USceneComponent*>(GetMesh()) : static_cast<USceneComponent*>(GetCapsuleComponent()));
	WeaponMeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WeaponMeshComp->SetCastShadow(true);
	WeaponMeshComp->bCastHiddenShadow = true;
	WeaponMeshComp->bReceivesDecals = false;
	WeaponMeshComp->SetVisibility(false);

	ThirdPersonBladeTrail = CreateDefaultSubobject<UAshenBladeTrailComponent>(TEXT("ThirdPersonBladeTrail"));
	ThirdPersonBladeTrail->SetupAttachment(GetMesh() ? static_cast<USceneComponent*>(GetMesh()) : static_cast<USceneComponent*>(GetCapsuleComponent()));

	// GAS AbilitySystemComponent + 10-Stat AttributeSet
	AbilitySystemComponent = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AttributeSet = CreateDefaultSubobject<UAshenAttributeSet>(TEXT("AttributeSet"));

	// Branching Combo Flow Combat Component + 4-Slot GAS Active Skill Component
	CombatComponent = CreateDefaultSubobject<UAshenCombatComponent>(TEXT("CombatComponent"));
	SkillComponent = CreateDefaultSubobject<UAshenSkillComponent>(TEXT("SkillComponent"));
	EquipmentComponent = CreateDefaultSubobject<UAshenEquipmentComponent>(TEXT("EquipmentComponent"));
	InventoryComponent = CreateDefaultSubobject<UAshenInventoryComponent>(TEXT("InventoryComponent"));

	// Stage 1 Greybox Sword-Tip Flame Gather Visuals (visible only during R Blade Fireball windup)
	FireballGatherMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FireballGatherMesh"));
	FireballGatherMesh->SetupAttachment(FirstPersonCamera);
	FireballGatherMesh->SetRelativeLocation(FVector(74.f, 10.f, -7.f));
	FireballGatherMesh->SetRelativeScale3D(FVector(0.05f));
	FireballGatherMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FireballGatherMesh->SetCastShadow(false);
	FireballGatherMesh->SetOnlyOwnerSee(true);
	FireballGatherMesh->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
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

	// Stage 2 MetaSound Movement Foley SFX (dodge routed via UAshenAudioSubsystem)
	SFX_FootstepStone = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/MetaSounds/MS_Ashen_FootstepStone.MS_Ashen_FootstepStone")));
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
		// Ensure CombatComponent advances Phase/PhaseAlpha BEFORE AAshenCharacter::Tick locks 1P Arms1P action time,
		// and ensure FirstPersonArmsMesh ticks AFTER AAshenCharacter so the visible blade and T2 hit sweep match per frame.
		AddTickPrerequisiteComponent(CombatComponent);
		if (FirstPersonArmsMesh)
		{
			FirstPersonArmsMesh->AddTickPrerequisiteActor(this);
		}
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

void AAshenCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CloseCorpseLootMenu();
	Super::EndPlay(EndPlayReason);
}

void AAshenCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	SyncArms1PEquipmentBinding();
	UpdateFirstPersonBodyState(0.f, true);
}

void AAshenCharacter::UnPossessed()
{
	if (bAppliedLocal1PViewPitchMin)
	{
		if (APlayerController* PrevPC = Cast<APlayerController>(GetController()))
		{
			if (PrevPC->PlayerCameraManager)
			{
				PrevPC->PlayerCameraManager->ViewPitchMin = SavedNon1PViewPitchMin;
			}
		}
		bAppliedLocal1PViewPitchMin = false;
	}
	CloseCorpseLootMenu();
	Super::UnPossessed();
	SyncArms1PEquipmentBinding();
	UpdateFirstPersonBodyState(0.f, true);
}

void AAshenCharacter::OnRep_Controller()
{
	Super::OnRep_Controller();
	SyncArms1PEquipmentBinding();
	UpdateFirstPersonBodyState(0.f, true);
}

void AAshenCharacter::SyncArms1PEquipmentBinding()
{
	if (!EquipmentComponent || !bHasFullBodyMesh)
	{
		return;
	}
	const bool bLocalOwner = IsLocallyOwnedCharacter();
	EquipmentComponent->RegisterFirstPersonArmsMesh(bLocalOwner ? FirstPersonArmsMesh.Get() : nullptr);
	EquipmentComponent->RegisterFirstPersonBodyMesh(bLocalOwner ? FirstPersonBodyMesh.Get() : nullptr);
}

namespace AshenCharacterInternal
{
	// Continuous phase-locked animation time for Split-Rig FirstPersonArmsMesh combo clips.
	// When a heavy windup holds at HoldSec < (Windup/Total)*AnimLen, Active remaps smoothly from HoldSec -> ActiveEnd
	// so transitioning Windup -> Active produces zero 1-frame animation pop.
	static float ComputePhaseLockedComboAnimTime(
		const FAshenComboNode& Node,
		EAshenCombatPhase Phase,
		float PhaseAlpha,
		float AnimLen,
		bool bIsHeavy,
		float HoldSec)
	{
		const float SafeLen = FMath::Max(0.01f, AnimLen);
		const float TotalNodeDur = FMath::Max(0.05f, Node.WindupTime + Node.ActiveTime + Node.RecoveryTime);
		const float Alpha = FMath::Clamp(PhaseAlpha, 0.f, 1.f);
		const float RawWindupEnd = (Node.WindupTime / TotalNodeDur) * SafeLen;
		const float WindupEnd = bIsHeavy ? FMath::Min(RawWindupEnd, FMath::Clamp(HoldSec, 0.f, SafeLen)) : RawWindupEnd;
		const float ActiveEnd = FMath::Max(WindupEnd, ((Node.WindupTime + Node.ActiveTime) / TotalNodeDur) * SafeLen);

		if (Phase == EAshenCombatPhase::Windup)
		{
			const float RawTime = Alpha * RawWindupEnd;
			return bIsHeavy ? FMath::Min(RawTime, WindupEnd) : RawTime;
		}
		if (Phase == EAshenCombatPhase::Active)
		{
			return FMath::Lerp(WindupEnd, ActiveEnd, Alpha);
		}
		return FMath::Lerp(ActiveEnd, SafeLen, Alpha);
	}
}

bool AAshenCharacter::PlayCompatibleAnimOnMesh(USkeletalMeshComponent* TargetMesh, UAnimSequence* AnimSeq, float BlendIn, float BlendOut, bool bLoop, float PlayRate) const
{
	if (!TargetMesh || !AnimSeq || !TargetMesh->GetSkeletalMeshAsset())
	{
		return false;
	}
	USkeleton* MeshSkel = TargetMesh->GetSkeletalMeshAsset()->GetSkeleton();
	USkeleton* AnimSkel = AnimSeq->GetSkeleton();
	if (!MeshSkel || !AnimSkel)
	{
		return false;
	}
#if WITH_EDITOR
	if (!MeshSkel->IsCompatibleForEditor(AnimSkel))
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenCharacter::PlayCompatibleAnimOnMesh: Incompatible skeleton for '%s' (%s vs mesh %s)."),
			*GetNameSafe(AnimSeq), *GetNameSafe(AnimSkel), *GetNameSafe(MeshSkel));
		return false;
	}
#else
	if (MeshSkel != AnimSkel)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenCharacter::PlayCompatibleAnimOnMesh: Mismatched skeleton for '%s' (%s vs mesh %s)."),
			*GetNameSafe(AnimSeq), *GetNameSafe(AnimSkel), *GetNameSafe(MeshSkel));
		return false;
	}
#endif
	if (UAshenAnimInstance* AnimInst = Cast<UAshenAnimInstance>(TargetMesh->GetAnimInstance()))
	{
		TargetMesh->bPauseAnims = false;
		AnimInst->SetHoldAtApex(false);
		AnimInst->PlayCombatAction(AnimSeq, BlendIn, BlendOut, bLoop, PlayRate, false);
		return true;
	}
	return false;
}

bool AAshenCharacter::PlayCompatibleBodyAnim(UAnimSequence* AnimSeq, float BlendIn, float BlendOut, bool bLoop, float PlayRate) const
{
	return PlayCompatibleAnimOnMesh(GetMesh(), AnimSeq, BlendIn, BlendOut, bLoop, PlayRate);
}

bool AAshenCharacter::PlayCompatibleFirstPersonArmsAnim(UAnimSequence* AnimSeq, float BlendIn, float BlendOut, bool bLoop, float PlayRate) const
{
	return PlayCompatibleAnimOnMesh(FirstPersonArmsMesh, AnimSeq, BlendIn, BlendOut, bLoop, PlayRate);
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
		PlayCompatibleFirstPersonArmsAnim(InspectAnim, 0.10f, 0.16f, false, 1.0f);
	}

	bIsInspectingWeapon = true;
	InspectRemainingSeconds = InspectLen;
	if (UAshenAudioSubsystem* AudioSub = GetWorld() ? GetWorld()->GetSubsystem<UAshenAudioSubsystem>() : nullptr)
	{
		AudioSub->PlayAttachedCombatSound(Weapon, EAshenCombatSoundEvent::WeaponInspect, FirstPersonWeaponMeshComp ? FirstPersonWeaponMeshComp.Get() : GetRootComponent(), 0.85f, 0.96f, 1.04f, 0, true);
	}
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

	if (bWasPlaying)
	{
		if (GetMesh())
		{
			if (UAshenAnimInstance* AnimInst = Cast<UAshenAnimInstance>(GetMesh()->GetAnimInstance()))
			{
				AnimInst->ReturnToLocomotion(BlendOutTime);
			}
		}
		if (FirstPersonArmsMesh)
		{
			if (UAshenAnimInstance* ArmsAnim = Cast<UAshenAnimInstance>(FirstPersonArmsMesh->GetAnimInstance()))
			{
				ArmsAnim->ReturnToLocomotion(BlendOutTime);
			}
		}
	}
}

void AAshenCharacter::ConfigurePlayerWeapon()
{
	// Single source of truth: player loadout comes directly from DA_Weapon_ArmingSword via CombatComponent->DefaultWeaponAsset.
	if (!CombatComponent)
	{
		return;
	}
	if (!CombatComponent->GetEquippedWeapon())
	{
		if (UWeaponDataAsset* DefaultSword = LoadObject<UWeaponDataAsset>(nullptr, UWeaponDataAsset::DefaultArmingSwordAssetPath))
		{
			CombatComponent->SetEquippedWeapon(DefaultSword);
		}
		else
		{
			UE_LOG(LogAshenCombat, Error, TEXT("AAshenCharacter::ConfigurePlayerWeapon: Missing required weapon DataAsset '%s'."),
				UWeaponDataAsset::DefaultArmingSwordAssetPath);
		}
	}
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
	auto AttachWeaponToMesh = [&](UStaticMeshComponent* TargetWeapComp, USkeletalMeshComponent* TargetSkelComp, const TCHAR* Label)
	{
		if (!TargetWeapComp)
		{
			return;
		}
		if (!SwordMesh)
		{
			TargetWeapComp->SetStaticMesh(nullptr);
			TargetWeapComp->SetVisibility(false);
			return;
		}
		if (!TargetSkelComp || !TargetSkelComp->GetSkeletalMeshAsset() || !TargetSkelComp->DoesSocketExist(TEXT("weapon_r_socket")))
		{
			UE_LOG(LogAshenCombat, Error, TEXT("AAshenCharacter::RefreshWeaponVisuals: Missing required socket 'weapon_r_socket' on %s (%s). Run tools/ue5_apply_socket_contract.py."),
				Label, TargetSkelComp ? *GetNameSafe(TargetSkelComp->GetSkeletalMeshAsset()) : TEXT("null"));
			TargetWeapComp->SetStaticMesh(nullptr);
			TargetWeapComp->SetVisibility(false);
			return;
		}
		TargetWeapComp->SetStaticMesh(SwordMesh);
		TargetWeapComp->AttachToComponent(TargetSkelComp, FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("weapon_r_socket"));
		TargetWeapComp->SetRelativeLocation(FVector::ZeroVector);
		TargetWeapComp->SetRelativeRotation(FRotator::ZeroRotator);
		TargetWeapComp->SetRelativeScale3D(FVector(1.0f));
	};

	if (!SwordMesh)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenCharacter::RefreshWeaponVisuals: weapon mesh '%s' failed to load."), *Weapon->WeaponMesh.ToString());
	}
	AttachWeaponToMesh(WeaponMeshComp, BodyMesh, TEXT("BodyMesh"));
	AttachWeaponToMesh(FirstPersonWeaponMeshComp, FirstPersonArmsMesh, TEXT("FirstPersonArmsMesh"));
	if (FirstPersonBladeTrail)
	{
		FirstPersonBladeTrail->ConfigureForWeaponMesh(FirstPersonWeaponMeshComp, true, Weapon->BladeLengthCm);
	}
	if (ThirdPersonBladeTrail)
	{
		ThirdPersonBladeTrail->ConfigureForWeaponMesh(WeaponMeshComp, false, Weapon->BladeLengthCm);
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

	// Data-driven per-node 1P combat camera torque, FOV snap, body lunge, and VT2 blade trails
	if (NewPhase == EAshenCombatPhase::Active)
	{
		if (AttackVector == EAshenAttackVector::Push)
		{
			BashPunchAlpha = 1.0f;
		}
		if (AttackVector == EAshenAttackVector::Kick)
		{
			// Local-only Kick pitch dip is applied deterministically in CalcCamera (ComputeKickCameraPitchDipDeg),
			// not via CameraPunchPitch, so Kick never double-dips.
			CameraPunchRoll = -0.85f;
			CombatCameraLungeImpulseCm = 2.0f;
		}
		else if (ActiveNode)
		{
			const FAshenComboCameraFeel& Feel = ActiveNode->CameraFeel;
			CameraPunchPitch = Feel.ActivePitchDeg;
			CameraPunchRoll  = Feel.ActiveRollDeg;
			CombatCameraFOVImpulse = Feel.ActiveFOVImpulse;
			CombatCameraLungeImpulseCm = Feel.ActiveLungeCm;
		}
		else
		{
			if (AttackVector == EAshenAttackVector::SlashRight)      { CameraPunchRoll = +1.35f * WeightScale; CameraPunchPitch = -0.55f * WeightScale; }
			else if (AttackVector == EAshenAttackVector::SlashLeft)  { CameraPunchRoll = -1.35f * WeightScale; CameraPunchPitch = -0.55f * WeightScale; }
			else if (AttackVector == EAshenAttackVector::Overhead)   { CameraPunchPitch = -3.40f * WeightScale; }
			else if (AttackVector == EAshenAttackVector::Thrust)     { CameraPunchPitch = -1.10f * WeightScale; CameraPunchRoll = +0.65f * WeightScale; }
			else if (AttackVector == EAshenAttackVector::Push)       { CameraPunchPitch = -1.50f * WeightScale; CameraPunchRoll = +1.10f * WeightScale; }
		}

		const bool bBladeSwing = (AttackVector != EAshenAttackVector::Kick && AttackVector != EAshenAttackVector::Push);
		const float TrailScale = ActiveNode ? ActiveNode->TrailWidthScale : (bBladeSwing ? 1.0f : 0.f);
		const bool bHeavyTrail = CombatComponent->IsHeavyAttack();
		const float TrailLife = bHeavyTrail ? 0.19f : 0.13f;
		if (bBladeSwing && TrailScale > KINDA_SMALL_NUMBER)
		{
			if (FirstPersonBladeTrail && IsLocalFirstPersonViewer())
			{
				FirstPersonBladeTrail->BeginSwingTrail(TrailScale, TrailLife, bHeavyTrail);
			}
			if (ThirdPersonBladeTrail)
			{
				ThirdPersonBladeTrail->BeginSwingTrail(TrailScale, TrailLife, bHeavyTrail);
			}
		}
	}
	else if (NewPhase == EAshenCombatPhase::Recovery)
	{
		if (FirstPersonBladeTrail) { FirstPersonBladeTrail->StopSwingTrail(); }
		if (ThirdPersonBladeTrail) { ThirdPersonBladeTrail->StopSwingTrail(); }
	}
	else if (NewPhase == EAshenCombatPhase::Idle || NewPhase == EAshenCombatPhase::Blocking || NewPhase == EAshenCombatPhase::Staggered)
	{
		if (FirstPersonBladeTrail) { FirstPersonBladeTrail->ClearTrailImmediate(); }
		if (ThirdPersonBladeTrail) { ThirdPersonBladeTrail->ClearTrailImmediate(); }
	}

	USkeletalMeshComponent* BodyMesh = GetMesh();
	UAshenAnimInstance* BodyAnim = BodyMesh ? Cast<UAshenAnimInstance>(BodyMesh->GetAnimInstance()) : nullptr;
	UAshenAnimInstance* ArmsAnim = FirstPersonArmsMesh ? Cast<UAshenAnimInstance>(FirstPersonArmsMesh->GetAnimInstance()) : nullptr;
	if (!BodyMesh || !BodyAnim)
	{
		return;
	}

	const float SpeedMult = CombatComponent
		? CombatComponent->GetEffectiveAttackSpeedMultiplier(AttackVector != EAshenAttackVector::Kick)
		: (AttributeSet ? AttributeSet->GetAttackSpeedMultiplier() : 1.0f);

	if (NewPhase == EAshenCombatPhase::Windup)
	{
		UAnimSequence* BodyAnimToPlay = nullptr;
		UAnimSequence* ArmsAnimToPlay = nullptr;
		float TotalDuration = 0.65f;
		const bool bLocal1P = IsLocalFirstPersonViewer();

		if (ActiveNode)
		{
			BodyAnimToPlay = Weapon->ResolveAnimForNode(*ActiveNode);
			ArmsAnimToPlay = Weapon->ResolveFirstPersonAnimForNode(*ActiveNode);
			TotalDuration = FMath::Max(0.15f, (ActiveNode->WindupTime + ActiveNode->ActiveTime + ActiveNode->RecoveryTime) / FMath::Max(0.25f, SpeedMult));
		}
		else
		{
			switch (AttackVector)
			{
			case EAshenAttackVector::SlashRight: BodyAnimToPlay = Weapon->AnimSlashRight.LoadSynchronous(); ArmsAnimToPlay = BodyAnimToPlay; break;
			case EAshenAttackVector::SlashLeft:  BodyAnimToPlay = Weapon->AnimSlashLeft.LoadSynchronous();  ArmsAnimToPlay = BodyAnimToPlay; break;
			case EAshenAttackVector::Thrust:     BodyAnimToPlay = Weapon->AnimThrust.LoadSynchronous();     ArmsAnimToPlay = BodyAnimToPlay; break;
			case EAshenAttackVector::Overhead:   BodyAnimToPlay = Weapon->AnimOverhead.LoadSynchronous();   ArmsAnimToPlay = BodyAnimToPlay; break;
			case EAshenAttackVector::Push:       BodyAnimToPlay = Weapon->AnimPush.LoadSynchronous() ? Weapon->AnimPush.LoadSynchronous() : Weapon->AnimParrySnap.LoadSynchronous(); ArmsAnimToPlay = BodyAnimToPlay; break;
			case EAshenAttackVector::Kick:
				// Kick stays on the 3P body legs (GetMesh()) so the real boot rises cleanly from the hips; Arms1P stays in guard!
				if (bLocal1P && !Weapon->Anim1P_Kick.IsNull())
				{
					BodyAnimToPlay = Weapon->Anim1P_Kick.LoadSynchronous();
					if (!BodyAnimToPlay)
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

		if (BodyAnimToPlay)
		{
			const float AnimDuration = FMath::Max(0.05f, BodyAnimToPlay->GetPlayLength());
			const float SyncedRate = AnimDuration / TotalDuration;
			const bool bIsAuthored1P = Weapon->IsFirstPersonAuthoredAnim(BodyAnimToPlay);
			PlayCompatibleBodyAnim(BodyAnimToPlay, bIsAuthored1P ? 0.03f : 0.07f, bIsAuthored1P ? 0.10f : 0.13f, false, SyncedRate);
		}
		if (ArmsAnimToPlay && FirstPersonArmsMesh)
		{
			const float AnimDuration = FMath::Max(0.05f, ArmsAnimToPlay->GetPlayLength());
			const float SyncedRate = AnimDuration / TotalDuration;
			const bool bIsAuthored1P = Weapon->IsFirstPersonAuthoredAnim(ArmsAnimToPlay);
			PlayCompatibleFirstPersonArmsAnim(ArmsAnimToPlay, bIsAuthored1P ? 0.03f : 0.07f, bIsAuthored1P ? 0.10f : 0.13f, false, SyncedRate);
		}
	}
	else if (NewPhase == EAshenCombatPhase::Active)
	{
		auto SyncActiveRate = [&](USkeletalMeshComponent* MeshComp, UAshenAnimInstance* Inst)
		{
			if (!MeshComp || !Inst) { return; }
			MeshComp->bPauseAnims = false;
			Inst->SetHoldAtApex(false);
			if (UAnimSequence* ActiveAnim = Inst->GetActiveActionSequence())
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
				Inst->SetActiveActionPlayRate(FMath::Max(0.05f, ActiveAnim->GetPlayLength()) / TotalDuration);
			}
			else
			{
				Inst->SetActiveActionPlayRate(SpeedMult);
			}
		};
		SyncActiveRate(BodyMesh, BodyAnim);
		SyncActiveRate(FirstPersonArmsMesh, ArmsAnim);
		if (ActiveNode && ArmsAnim && IsLocallyOwnedCharacter())
		{
			UAnimSequence* ActiveSeq = ArmsAnim->GetActiveActionSequence();
			if (ActiveSeq && ActiveSeq == Weapon->ResolveFirstPersonAnimForNode(*ActiveNode))
			{
				const float ActiveStartTime = AshenCharacterInternal::ComputePhaseLockedComboAnimTime(
					*ActiveNode, EAshenCombatPhase::Active, 0.f, ActiveSeq->GetPlayLength(),
					CombatComponent->IsHeavyAttack(), ActiveNode->HeavyApexHoldSeconds);
				ArmsAnim->SetPrimaryActionTimeLocked(ActiveStartTime);
			}
		}
	}
	else if (NewPhase == EAshenCombatPhase::Blocking)
	{
		const bool bParrySnap = CombatComponent->IsInParryWindow();
		UAnimSequence* BodyBlockAnim = bParrySnap
			? Weapon->AnimParrySnap.LoadSynchronous()
			: Weapon->AnimBlock.LoadSynchronous();
		if (BodyBlockAnim)
		{
			PlayCompatibleBodyAnim(BodyBlockAnim, 0.07f, 0.13f, !bParrySnap, 1.0f);
		}
		const TSoftObjectPtr<UAnimSequence>& ArmsBlockPtr = bParrySnap
			? Weapon->Anim1P_ParrySnap
			: Weapon->Anim1P_BlockLoop;
		UAnimSequence* ArmsBlockAnim = ArmsBlockPtr.LoadSynchronous();
		if (ArmsBlockAnim)
		{
			PlayCompatibleFirstPersonArmsAnim(ArmsBlockAnim, 0.05f, 0.10f, !bParrySnap, 1.0f);
		}
		else
		{
			UE_LOG(LogTemp, Error, TEXT("AAshenCharacter: Missing 1P %s animation on weapon '%s' (no silent 3P fallback)"),
				bParrySnap ? TEXT("ParrySnap") : TEXT("BlockLoop"), *GetNameSafe(Weapon));
		}
	}
	else if (NewPhase == EAshenCombatPhase::Idle)
	{
		BodyAnim->SetHoldAtApex(false);
		BodyAnim->ReturnToLocomotion(0.13f);
		if (ArmsAnim)
		{
			ArmsAnim->SetHoldAtApex(false);
			ArmsAnim->ReturnToLocomotion(0.13f);
		}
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
	IA_QuickLoot     = MakeAction(TEXT("IA_Ashen_QuickLoot"),     EInputActionValueType::Boolean);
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
	IA_GoblinPreview     = MakeAction(TEXT("IA_Ashen_GoblinPreview"),     EInputActionValueType::Boolean);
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
	DefaultMappingContext->MapKey(IA_QuickLoot, EKeys::Z); // Quick-loot currencies (Coin / Cores / Crystals) without opening menu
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
	DefaultMappingContext->MapKey(IA_GoblinPreview, EKeys::B);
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
		EIC->BindAction(IA_QuickLoot, ETriggerEvent::Started, this, &AAshenCharacter::OnQuickLootPressed);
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
		EIC->BindAction(IA_GoblinPreview, ETriggerEvent::Started, this, &AAshenCharacter::OnGoblinPreviewPressed);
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

	// Freeze skeletal animation frames cleanly during Hitstop micro-freeze, OR poise-hold at peak Heavy Windup on BOTH Split-Rig meshes
	if (CombatComponent)
	{
		const FAshenComboNode* HoldNode = CombatComponent->GetActiveComboNode();
		const float HoldSec = HoldNode ? HoldNode->HeavyApexHoldSeconds : 0.30f;
		const bool bHitstopNow = CombatComponent->IsInHitstop();
		auto SyncHoldAndHitstop = [&](USkeletalMeshComponent* MeshComp)
		{
			if (!MeshComp) { return; }
			if (UAshenAnimInstance* AnimInst = Cast<UAshenAnimInstance>(MeshComp->GetAnimInstance()))
			{
				const bool bHoldingHeavyApex = CombatComponent->IsHeavyAttack()
					&& CombatComponent->GetPhase() == EAshenCombatPhase::Windup
					&& AnimInst->GetActiveActionTime() >= HoldSec;
				AnimInst->SetHoldAtApex(bHoldingHeavyApex);
			}
			MeshComp->bPauseAnims = bHitstopNow;
		};
		SyncHoldAndHitstop(GetMesh());
		SyncHoldAndHitstop(FirstPersonArmsMesh);

		// Phase-lock Split-Rig FirstPersonArmsMesh combo clips directly to CombatComponent's authoritative
		// (Phase, PhaseAlpha) clock so variable-FPS transitions, Chill slow, Battle Surge haste, and heavy-apex
		// holds never drift or pop the visible 1P blade away from the server-authoritative T2 hit sweep.
		if (FirstPersonArmsMesh && IsLocallyOwnedCharacter())
		{
			if (UAshenAnimInstance* ArmsAnim = Cast<UAshenAnimInstance>(FirstPersonArmsMesh->GetAnimInstance()))
			{
				const EAshenCombatPhase Phase = CombatComponent->GetPhase();
				const UWeaponDataAsset* Weapon = CombatComponent->GetEquippedWeapon();
				UAnimSequence* ActiveSeq = ArmsAnim->GetActiveActionSequence();
				const bool bInComboPhase = (Phase == EAshenCombatPhase::Windup
					|| Phase == EAshenCombatPhase::Active
					|| Phase == EAshenCombatPhase::Recovery);
				if (bInComboPhase && HoldNode && Weapon && ActiveSeq
					&& ActiveSeq == Weapon->ResolveFirstPersonAnimForNode(*HoldNode))
				{
					const float TargetAnimTime = AshenCharacterInternal::ComputePhaseLockedComboAnimTime(
						*HoldNode, Phase, CombatComponent->GetPhaseAlpha(), ActiveSeq->GetPlayLength(),
						CombatComponent->IsHeavyAttack(), HoldSec);
					ArmsAnim->SetPrimaryActionTimeLocked(TargetAnimTime);
				}
				else
				{
					ArmsAnim->UnlockPrimaryActionTime();
					// Keep held RMB guard seamlessly on BlockLoop after ParrySnap or BlockHit react finishes
					if (Phase == EAshenCombatPhase::Blocking && Weapon)
					{
						UAnimSequence* BlockLoop1P = Weapon->Anim1P_BlockLoop.LoadSynchronous();
						const bool bReactFinished = !ActiveSeq
							|| (ActiveSeq != BlockLoop1P && ArmsAnim->GetActiveActionTime() >= FMath::Max(0.02f, ActiveSeq->GetPlayLength() - 0.02f));
						if (bReactFinished)
						{
							if (BlockLoop1P)
							{
								PlayCompatibleFirstPersonArmsAnim(BlockLoop1P, 0.08f, 0.12f, true, 1.0f);
							}
							else
							{
								UE_LOG(LogTemp, Error, TEXT("AAshenCharacter: Missing 1P BlockLoop animation on weapon '%s' while resuming held block"), *GetNameSafe(Weapon));
							}
						}
					}
				}
			}
		}
	}

	UpdateCameraAndFootsteps(DeltaTime);

	LastLootToastAge += DeltaTime;
	if (IsLocallyOwnedCharacter())
	{
		UpdateLootAndPickupFocus();
	}

	// Auto-close Skyrim loot menu if corpse becomes invalid or player walks out of reach (> 300 cm)
	if (bLootMenuOpen)
	{
		AAshenEnemyCharacter* Corpse = ActiveLootCorpse.Get();
		if (!Corpse || !Corpse->IsDefeated() || (CombatComponent && CombatComponent->IsDead()))
		{
			CloseCorpseLootMenu();
		}
		else
		{
			const FVector CorpsePos = (Corpse->GetMesh() && Corpse->GetMesh()->GetBoneIndex(TEXT("pelvis")) != INDEX_NONE)
				? Corpse->GetMesh()->GetBoneLocation(TEXT("pelvis"))
				: Corpse->GetActorLocation();
			if (FVector::Dist(GetActorLocation(), CorpsePos) > 300.f)
			{
				CloseCorpseLootMenu();
			}
		}
	}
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
	CombatCameraFOVImpulse = FMath::FInterpTo(CombatCameraFOVImpulse, 0.f, ClampedDt, 12.f);
	CombatCameraLungeImpulseCm = FMath::FInterpTo(CombatCameraLungeImpulseCm, 0.f, ClampedDt, 14.f);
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
		// Never play 3P body idle fidgets underneath the local 1P viewer (keeps look-down stable; co-op/3P still fidgets).
		const bool bCalmIdle = !IsLocalFirstPersonViewer() && bGrounded && !bInCombatAction && !bActuallySprinting && !bSkillBusy && MoveNorm < 0.35f;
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
							if (UAshenAudioSubsystem* AudioSub = GetWorld() ? GetWorld()->GetSubsystem<UAshenAudioSubsystem>() : nullptr)
							{
								AudioSub->PlayAttachedCombatSound(Weapon, EAshenCombatSoundEvent::IdleFidget, GetRootComponent(), 0.42f, 0.94f, 1.06f, 0, true);
							}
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

	// S2 (Hayden 2026-12-07): ease all passive 1P pivot motion (sway, bob, breath, dip, airborne lift, strafe/dodge bank, sprint tuck)
	// cleanly to 0 over ~40ms during Active sword swings for tight blade-to-trace alignment; keep impact rattle & push punch.
	const bool bIsActiveSwordSwing = CombatComponent
		&& (CombatComponent->GetPhase() == EAshenCombatPhase::Active)
		&& (CombatComponent->GetCurrentAttack() != EAshenAttackVector::Kick);
	ActivePivotMotionScale = FMath::FInterpTo(ActivePivotMotionScale, bIsActiveSwordSwing ? 0.f : 1.f, ClampedDt, 34.f);

	// Drive camera-attached Split-Rig Arms1PRigPivot with critically-damped sway, stride bob, landing dip & guard height override
	if (Arms1PRigPivot)
	{
		// Local-only phase-enveloped framing clearance for cross-body backhands (L2/PushAttack/H2 keep open Arms1P shoulder cuff below/behind lens)
		// and H1 heavy sweep (raises horizontal cleave into the VT2 lower-middle combat band). Strictly zero at Idle/Block/L1/L3/Push!
		FVector TargetSwingFrameCm = FVector::ZeroVector;
		if (CombatComponent)
		{
			const EAshenCombatPhase CPhase = CombatComponent->GetPhase();
			const float CAlpha = CombatComponent->GetPhaseAlpha();
			const FName NodeId = CombatComponent->GetCurrentComboNodeId();
			const bool bBackhandLight = (NodeId == FName(TEXT("L2")) || NodeId == FName(TEXT("PushAttack")));
			const bool bBackhandHeavy = (NodeId == FName(TEXT("H2")));
			const bool bSweepHeavyRL  = (NodeId == FName(TEXT("H1")));
			if (bBackhandLight || bBackhandHeavy || bSweepHeavyRL)
			{
				float Env = 0.f;
				if (CPhase == EAshenCombatPhase::Windup)
				{
					Env = FMath::InterpEaseOut(0.f, 1.f, FMath::Clamp(CAlpha * 1.25f, 0.f, 1.f), 1.8f);
				}
				else if (CPhase == EAshenCombatPhase::Active)
				{
					Env = bSweepHeavyRL
						? 1.0f
						: FMath::Clamp(1.0f - CAlpha * 1.35f, 0.f, 1.f);
				}
				else if (CPhase == EAshenCombatPhase::Recovery && bSweepHeavyRL)
				{
					Env = FMath::Clamp(1.0f - CAlpha * 2.2f, 0.f, 1.f);
				}
				if (bBackhandLight)      { TargetSwingFrameCm = FVector(-12.0f, 6.5f, -18.0f) * Env; }
				else if (bBackhandHeavy) { TargetSwingFrameCm = FVector(-7.5f, 1.0f, -6.5f) * Env; }
				else if (bSweepHeavyRL)  { TargetSwingFrameCm = FVector(-4.5f, -4.5f, 2.5f) * Env; }
			}
		}
		SmoothedSwingFramingOffsetCm = FMath::VInterpTo(SmoothedSwingFramingOffsetCm, TargetSwingFrameCm, ClampedDt, 24.f);
		if (SmoothedSwingFramingOffsetCm.SizeSquared() < 0.0004f && TargetSwingFrameCm.IsZero())
		{
			SmoothedSwingFramingOffsetCm = FVector::ZeroVector;
		}

		const float P = ActivePivotMotionScale;
		const float HeightOverrideCm = bHas1PGuardHeightOverride ? Override1PGuardHeightCm : 0.f;
		const float RattleZ = (HitConfirmRattleAlpha > KINDA_SMALL_NUMBER)
			? (FMath::Sin(GetWorld() ? GetWorld()->GetTimeSeconds() * 95.f : 0.f) * HitConfirmRattleAlpha * 0.9f)
			: 0.f;
		const FVector PivotLoc(
			BashPunchAlpha * 3.8f - (SprintTuckAlpha * 2.5f * P) + SmoothedSwingFramingOffsetCm.X,
			((-SwayPos.X * 1.15f) + BobY + BreathY) * P + SmoothedSwingFramingOffsetCm.Y,
			(((-SwayPos.Y * 0.90f) + BobZ + BreathZ + LandingDipZ * 0.85f + AirborneLiftZ * 0.65f - SprintTuckAlpha * 2.8f) * P) + RattleZ + HeightOverrideCm + SmoothedSwingFramingOffsetCm.Z
		);
		const FRotator PivotRot(
			(BreathPitch + (-SwayPos.Y * 1.10f) + (LandingDipZ * 0.55f) - (SprintTuckAlpha * 4.5f)) * P,
			((-SwayPos.X * 1.45f) + (SprintTuckAlpha * 5.0f)) * P,
			((-SmoothedStrafeBank * 2.2f) + (-SwayPos.X * 1.25f) + (DodgeBankRoll * 0.35f) - (SprintTuckAlpha * 6.0f)) * P
		);
		Arms1PRigPivot->SetRelativeLocationAndRotation(PivotLoc, PivotRot);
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
		if (UAshenAudioSubsystem* AudioSub = GetWorld()->GetSubsystem<UAshenAudioSubsystem>())
		{
			AudioSub->PlaySpatialSoundDirect(Sound, GetActorLocation(), Volume, PitchMin, PitchMax);
		}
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
	PlayCompatibleFirstPersonArmsAnim(AnimSeq, 0.06f, 0.14f, false, Rate);
}

void AAshenCharacter::HandleSkillCameraImpulse(float PitchDeg, float RollDeg, float FOVImpulse)
{
	CameraPunchPitch += PitchDeg;
	CameraPunchRoll += RollDeg;
	DodgeFOVImpulse += FOVImpulse;
}

void AAshenCharacter::HandleHitImpact(AActor* HitActor, const FHitResult& HitResult, bool bHeavy)
{
	const FAshenComboNode* ActiveNode = CombatComponent ? CombatComponent->GetActiveComboNode() : nullptr;
	const float HitPitch = ActiveNode ? ActiveNode->CameraFeel.HitConfirmPitchDeg : (bHeavy ? -2.6f : -1.5f);
	const float HitRollMag = ActiveNode ? FMath::Abs(ActiveNode->CameraFeel.HitConfirmRollDeg) : (bHeavy ? 1.7f : 1.1f);
	CameraPunchPitch = HitPitch;
	CameraPunchRoll = FMath::RandRange(-HitRollMag, HitRollMag);
	HitConfirmRattleAlpha = (bHeavy || (ActiveNode && ActiveNode->ArmorPierceRatio >= 1.1f)) ? 1.0f : 0.62f;
}

void AAshenCharacter::HandleReceivedHit(const FAshenMeleeHitInfo& HitInfo, EAshenHitOutcome Outcome)
{
	if (bLootMenuOpen)
	{
		CloseCorpseLootMenu();
	}
	UnsheatheWeaponForCombat();
	if (Outcome == EAshenHitOutcome::Parried)
	{
		CameraPunchPitch = +3.2f;
		CameraPunchRoll = -4.2f;
		HitConfirmRattleAlpha = 0.85f;
		if (IsLocalFirstPersonViewer() && CombatComponent && CombatComponent->GetEquippedWeapon())
		{
			const UWeaponDataAsset* W = CombatComponent->GetEquippedWeapon();
			if (UAnimSequence* ParryReact = W->Anim1P_ParrySnap.LoadSynchronous())
			{
				PlayCompatibleFirstPersonArmsAnim(ParryReact, 0.02f, 0.12f, false, 1.35f);
			}
			else
			{
				UE_LOG(LogTemp, Error, TEXT("AAshenCharacter: Missing 1P ParrySnap animation on weapon '%s'"), *GetNameSafe(W));
			}
		}
	}
	else if (Outcome == EAshenHitOutcome::Blocked || Outcome == EAshenHitOutcome::Clashed)
	{
		CameraPunchPitch = -2.4f;
		CameraPunchRoll = +2.8f;
		HitConfirmRattleAlpha = 0.72f;
		if (IsLocalFirstPersonViewer() && CombatComponent && CombatComponent->GetEquippedWeapon())
		{
			const UWeaponDataAsset* W = CombatComponent->GetEquippedWeapon();
			bAlternateBlockHitReact = !bAlternateBlockHitReact;
			const TSoftObjectPtr<UAnimSequence>& ReactPtr = bAlternateBlockHitReact ? W->Anim1P_BlockHit_01 : W->Anim1P_BlockHit_02;
			if (UAnimSequence* BlockReact = ReactPtr.LoadSynchronous())
			{
				PlayCompatibleFirstPersonArmsAnim(BlockReact, 0.02f, 0.10f, false, 1.25f);
			}
			else
			{
				UE_LOG(LogTemp, Error, TEXT("AAshenCharacter: Missing 1P BlockHit_%s animation on weapon '%s'"),
					bAlternateBlockHitReact ? TEXT("01") : TEXT("02"), *GetNameSafe(W));
			}
		}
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
			// Standalone quick-retry fallback (no dungeon lifecycle bound)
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
	// Unified [X] Interact: close open loot menu -> pick up physical dropped weapon -> open Skyrim corpse loot menu -> shrine/arena interact.
	if (bLootMenuOpen)
	{
		CloseCorpseLootMenu();
		return;
	}
	UpdateLootAndPickupFocus();
	if (AAshenDroppedWeaponPickup* WeaponPickup = FocusedWeaponPickup.Get())
	{
		ServerTryPickupDroppedWeapon(WeaponPickup);
		return;
	}
	if (AAshenEnemyCharacter* Corpse = FocusedLootCorpse.Get())
	{
		OpenCorpseLootMenu(Corpse);
		return;
	}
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

void AAshenCharacter::OnGoblinPreviewPressed()
{
	OnDungeonInputAction.Broadcast(EAshenDungeonInputAction::GoblinPreview);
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
	BodyMesh->SetRelativeLocation(FVector(0.f, 0.f, -96.f));
	BodyMesh->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
	BodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BodyMesh->SetOwnerNoSee(false);
	BodyMesh->SetCastShadow(true);
	BodyMesh->bCastHiddenShadow = true;
	BodyMesh->SetAnimInstanceClass(UAshenAnimInstance::StaticClass());
	bHasFullBodyMesh = true;

	// Owner-only clipped 1P look-down body follows GetMesh() via LeaderPose (zero extra AnimInstance cost;
	// leave SkeletalMeshAsset null until Mutable "Body1P" finishes so unclipped head/arms never flash on frame 0).
	if (FirstPersonBodyMesh)
	{
		FirstPersonBodyMesh->AttachToComponent(BodyMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		FirstPersonBodyMesh->SetRelativeLocation(FVector::ZeroVector);
		FirstPersonBodyMesh->SetRelativeRotation(FRotator::ZeroRotator);
		FirstPersonBodyMesh->SetDisablePostProcessBlueprint(true);
		FirstPersonBodyMesh->SetLeaderPoseComponent(BodyMesh, true);
		FirstPersonBodyMesh->SetVisibility(false);
	}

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

	// Initialize owner-only Split-Rig FirstPersonArmsMesh with canonical skeleton + UAshenAnimInstance
	if (FirstPersonArmsMesh)
	{
		FirstPersonArmsMesh->SetSkeletalMeshAsset(CanonicalMesh);
		FirstPersonArmsMesh->SetRelativeLocation(FirstPersonArmsBaseOffsetCm);
		FirstPersonArmsMesh->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
		FirstPersonArmsMesh->SetAnimInstanceClass(UAshenAnimInstance::StaticClass());
		if (UAshenAnimInstance* ArmsAnim = Cast<UAshenAnimInstance>(FirstPersonArmsMesh->GetAnimInstance()))
		{
			ArmsAnim->SetLocomotionState(FullBodyIdleAnim, FullBodyIdleAnim, 0.f, 1.0f);
			ArmsAnim->SetWeaponClearanceConfig(0.f, !bBareBodyTestMode);
			ArmsAnim->SetHandPoses(
				bBareBodyTestMode ? EAshenHandPose::RelaxedOpen : EAshenHandPose::OffhandReady,
				bBareBodyTestMode ? EAshenHandPose::RelaxedOpen : EAshenHandPose::SwordGrip,
				1.0f);
		}
	}

	// Weapon attachment happens in RefreshWeaponVisuals (from the equipped UWeaponDataAsset), called after this.

	// Initialize shared UE 5.9 Mutable ("Body" + "Arms1P") + Physical Forma Hip Scabbard Equipment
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
		// Only bind the local-owner Mutable "Arms1P" + "Body1P" components when locally owned (remote co-op proxies
		// and listen-server copies never render local 1P meshes; PossessedBy/OnRep_Controller re-sync on ownership change).
		const bool bLocalOwner = IsLocallyOwnedCharacter();
		EquipmentComponent->InitializeForBodyMesh(
			BodyMesh,
			StarterLoadout,
			bLocalOwner ? FirstPersonArmsMesh.Get() : nullptr,
			bLocalOwner ? FirstPersonBodyMesh.Get() : nullptr);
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

bool AAshenCharacter::IsLocallyOwnedCharacter() const
{
	const APlayerController* PC = Cast<APlayerController>(GetController());
	return (PC != nullptr && PC->IsLocalPlayerController());
}

bool AAshenCharacter::IsLocalFirstPersonViewer() const
{
	// Require a local PlayerController viewing this pawn so remote co-op proxies, listen-server copies of remote
	// clients, AI controllers, and external inspection cameras never hide 3P bones or enable 1P-only Arms1P.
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

		// Local-only data-driven per-node 1P combat camera feel (windup anticipation -> active whip/lunge/FOV -> hit micro-kick).
		// Strictly 0 at Idle & when not local 1P viewer so external cameras and level-pitch harness checks stay exact!
		float TargetPitchDeg = 0.f;
		float TargetRollDeg = 0.f;
		float TargetLungeCm = 0.f;
		float TargetFOVDeg = 0.f;
		if (IsLocalFirstPersonViewer() && CombatComponent)
		{
			const EAshenCombatPhase Phase = CombatComponent->GetPhase();
			const FAshenComboNode* ActiveNode = CombatComponent->GetActiveComboNode();
			const float Alpha = CombatComponent->GetPhaseAlpha();

			if (Phase == EAshenCombatPhase::Windup && ActiveNode)
			{
				const float Ease = FMath::InterpEaseInOut(0.f, 1.f, Alpha, 2.f);
				const FAshenComboCameraFeel& Feel = ActiveNode->CameraFeel;
				TargetPitchDeg += Feel.WindupPitchDeg * Ease;
				TargetRollDeg  += Feel.WindupRollDeg * Ease;
				TargetFOVDeg   += Feel.WindupFOVDelta * Ease;
			}

			TargetPitchDeg += FMath::Clamp(CameraPunchPitch, -11.5f, 9.0f);
			TargetRollDeg  += FMath::Clamp(CameraPunchRoll, -10.0f, 10.0f);
			TargetLungeCm   = FMath::Clamp(FMath::Max(CombatCameraLungeImpulseCm, BashPunchAlpha * 6.5f), 0.f, 9.5f);
			TargetFOVDeg   += FMath::Clamp(CombatCameraFOVImpulse, -6.5f, 7.5f);
		}

		const float ClampedDt = FMath::Clamp(DeltaTime, 0.001f, 0.05f);
		if (!IsLocalFirstPersonViewer())
		{
			SmoothedCombatCamPitchDeg = 0.f;
			SmoothedCombatCamRollDeg = 0.f;
			SmoothedCombatCamLungeCm = 0.f;
			SmoothedCombatCamFOVDeg = 0.f;
		}
		else
		{
			SmoothedCombatCamPitchDeg = FMath::FInterpTo(SmoothedCombatCamPitchDeg, TargetPitchDeg, ClampedDt, 18.f);
			SmoothedCombatCamRollDeg  = FMath::FInterpTo(SmoothedCombatCamRollDeg, TargetRollDeg, ClampedDt, 18.f);
			SmoothedCombatCamLungeCm  = FMath::FInterpTo(SmoothedCombatCamLungeCm, TargetLungeCm, ClampedDt, 22.f);
			SmoothedCombatCamFOVDeg   = FMath::FInterpTo(SmoothedCombatCamFOVDeg, TargetFOVDeg, ClampedDt, 16.f);
			if (FMath::Abs(SmoothedCombatCamPitchDeg) < 0.02f && FMath::Abs(TargetPitchDeg) < 0.02f) { SmoothedCombatCamPitchDeg = 0.f; }
			if (FMath::Abs(SmoothedCombatCamRollDeg)  < 0.02f && FMath::Abs(TargetRollDeg)  < 0.02f) { SmoothedCombatCamRollDeg  = 0.f; }
			if (FMath::Abs(SmoothedCombatCamLungeCm)  < 0.02f && FMath::Abs(TargetLungeCm)  < 0.02f) { SmoothedCombatCamLungeCm  = 0.f; }
			if (FMath::Abs(SmoothedCombatCamFOVDeg)   < 0.02f && FMath::Abs(TargetFOVDeg)   < 0.02f) { SmoothedCombatCamFOVDeg   = 0.f; }
		}

		if (FMath::Abs(SmoothedCombatCamPitchDeg) > KINDA_SMALL_NUMBER || FMath::Abs(SmoothedCombatCamRollDeg) > KINDA_SMALL_NUMBER)
		{
			OutResult.Rotation.Pitch = FMath::Clamp(OutResult.Rotation.Pitch + SmoothedCombatCamPitchDeg, -89.f, 89.f);
			OutResult.Rotation.Roll  = FMath::Clamp(OutResult.Rotation.Roll  + SmoothedCombatCamRollDeg, -12.f, 12.f);
		}
		if (SmoothedCombatCamLungeCm > KINDA_SMALL_NUMBER)
		{
			OutResult.Location += OutResult.Rotation.Vector() * SmoothedCombatCamLungeCm;
		}
		if (FMath::Abs(SmoothedCombatCamFOVDeg) > KINDA_SMALL_NUMBER)
		{
			OutResult.FOV = FMath::Clamp(OutResult.FOV + SmoothedCombatCamFOVDeg, 75.f, 115.f);
		}
	}
}

void AAshenCharacter::UpdateFirstPersonBodyState(float DeltaTime, bool bForceImmediate)
{
	if (FirstPersonCamera)
	{
		FirstPersonCamera->SetActive(true);
	}

	const bool bSheathed = EquipmentComponent && EquipmentComponent->IsWeaponSheathed();
	const bool bArmedNow = !bBareBodyTestMode && !bSheathed;
	const bool bLocal1PViewerNow = IsLocalFirstPersonViewer();
	const bool bLocalOwner = IsLocallyOwnedCharacter();
	if (WeaponMeshComp)
	{
		WeaponMeshComp->SetOwnerNoSee(bLocal1PViewerNow);
		WeaponMeshComp->SetVisibility(bArmedNow && WeaponMeshComp->GetStaticMesh() != nullptr, false);
	}
	if (FirstPersonArmsMesh)
	{
		FirstPersonArmsMesh->SetVisibility(bLocal1PViewerNow, false);
		FirstPersonArmsMesh->VisibilityBasedAnimTickOption = bLocal1PViewerNow
			? EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones
			: EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	}
	if (FirstPersonWeaponMeshComp)
	{
		FirstPersonWeaponMeshComp->SetVisibility(bLocal1PViewerNow && bArmedNow && FirstPersonWeaponMeshComp->GetStaticMesh() != nullptr, false);
	}

	if (USkeletalMeshComponent* BodyMesh = GetMesh())
	{
		if (bHasFullBodyMesh)
		{
			// Split-Rig 3-component Mutable local 1P owner ONLY:
			// Hide intact 3P BodyMesh + Split Head from local owner via OwnerNoSee (preserving bCastHiddenShadow=true
			// for a full armed world shadow, zero HideBoneByName shoulder spikes), and show the cleanly clipped
			// owner-only FirstPersonBodyMesh ("Body1P", LeaderPose follower of BodyMesh) for look-down & 3P Kick.
			// Remote co-op teammates, listen-server copies, and external inspection cameras see intact GetMesh().
			const bool bWantLocal1PBody = bLocal1PViewerNow;
			BodyMesh->SetOwnerNoSee(bWantLocal1PBody);
			if (bWantLocal1PBody)
			{
				if (!bSavedBodyAnimTickOption)
				{
					SavedBodyAnimTickOption = BodyMesh->VisibilityBasedAnimTickOption;
					bSavedBodyAnimTickOption = true;
				}
				BodyMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			}
			else if (bSavedBodyAnimTickOption)
			{
				BodyMesh->VisibilityBasedAnimTickOption = SavedBodyAnimTickOption;
				bSavedBodyAnimTickOption = false;
			}
			if (FullBodyHeadMeshComp && bUsingSplitBodyHead)
			{
				FullBodyHeadMeshComp->SetOwnerNoSee(bWantLocal1PBody);
			}
			if (FirstPersonBodyMesh)
			{
				FirstPersonBodyMesh->SetVisibility(bWantLocal1PBody, false);
				if (bWantLocal1PBody && FirstPersonBodyMesh->LeaderPoseComponent.Get() != BodyMesh)
				{
					FirstPersonBodyMesh->SetLeaderPoseComponent(BodyMesh, true);
				}
			}
			if (EquipmentComponent)
			{
				EquipmentComponent->SetBodyFallbackOwnerNoSee(bWantLocal1PBody);
			}
			if (APlayerController* LocalPC = Cast<APlayerController>(GetController()))
			{
				if (LocalPC->IsLocalPlayerController() && LocalPC->PlayerCameraManager)
				{
					if (bWantLocal1PBody)
					{
						if (!bAppliedLocal1PViewPitchMin)
						{
							SavedNon1PViewPitchMin = LocalPC->PlayerCameraManager->ViewPitchMin;
							bAppliedLocal1PViewPitchMin = true;
						}
						LocalPC->PlayerCameraManager->ViewPitchMin = LookDownMinPitchDeg;
					}
					else if (bAppliedLocal1PViewPitchMin)
					{
						LocalPC->PlayerCameraManager->ViewPitchMin = SavedNon1PViewPitchMin;
						bAppliedLocal1PViewPitchMin = false;
					}
				}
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

				// Split-Rig idle split:
				//   - GetMesh() (3P look-down body + co-op/external): always stays on clean 3P mocap idle/locomotion.
				//   - FirstPersonArmsMesh (owner-only camera-attached 1P arms): plays authored 1P GuardIdle when armed.
				const UWeaponDataAsset* Weapon = CombatComponent ? CombatComponent->GetEquippedWeapon() : nullptr;
				const bool bLocal1PViewer = IsLocalFirstPersonViewer();
				if (Weapon != Cached1PGuardWeapon.Get())
				{
					Cached1PGuardWeapon = Weapon;
					Cached1PGuardIdleAnim = nullptr;
					bLoggedMissing1PGuardIdle = false;
				}
				// Local 1P look-down stays on upright Neutral Stand Idle (removes crouched 3P combat idle from 1P view);
				// co-op peers and external cameras still see John in his armed 3P combat stance.
				UAnimSequence* DesiredBodyIdle = (bArmedNow && !bLocal1PViewer) ? FullBodyArmedIdleAnim.Get() : FullBodyIdleAnim.Get();
				if (!DesiredBodyIdle)
				{
					DesiredBodyIdle = FullBodyIdleAnim.Get();
				}
				if (DesiredBodyIdle && DesiredBodyIdle != FullBodyLocomotionSet.Idle)
				{
					FullBodyLocomotionSet.Idle = DesiredBodyIdle;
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
				BodyAnim->SetKeepIdleUpperBodyOnMove(false);

				const float ArmorBulk = EquipmentComponent ? EquipmentComponent->GetShoulderClearanceBulk() : 0.f;
				BodyAnim->SetWeaponClearanceConfig(ArmorBulk, bArmedNow);

				// Sync Split-Rig FirstPersonArmsMesh animation state (locally owned characters only)
				if (FirstPersonArmsMesh && bLocalOwner)
				{
					if (UAshenAnimInstance* ArmsAnim = Cast<UAshenAnimInstance>(FirstPersonArmsMesh->GetAnimInstance()))
					{
						UAnimSequence* DesiredArmsIdle = FullBodyIdleAnim.Get();
						if (bArmedNow)
						{
							if (Weapon && !Weapon->Anim1P_GuardIdle.IsNull())
							{
								if (!Cached1PGuardIdleAnim && !bLoggedMissing1PGuardIdle)
								{
									Cached1PGuardIdleAnim = Weapon->Anim1P_GuardIdle.LoadSynchronous();
									if (!Cached1PGuardIdleAnim)
									{
										bLoggedMissing1PGuardIdle = true;
										UE_LOG(LogAshenCombat, Error, TEXT("AAshenCharacter::UpdateFirstPersonBodyState: Failed to load Anim1P_GuardIdle (%s) (no silent fallback to 3P combat idle)."),
											*Weapon->Anim1P_GuardIdle.ToString());
									}
								}
								DesiredArmsIdle = Cached1PGuardIdleAnim ? Cached1PGuardIdleAnim.Get() : FullBodyIdleAnim.Get();
							}
							else if (!bLoggedMissing1PGuardIdle)
							{
								bLoggedMissing1PGuardIdle = true;
								UE_LOG(LogAshenCombat, Error, TEXT("AAshenCharacter::UpdateFirstPersonBodyState: Armed weapon '%s' has unset Anim1P_GuardIdle (no silent fallback to 3P combat idle)."),
									*GetNameSafe(Weapon));
							}
						}
						ArmsAnim->SetLocomotionState(DesiredArmsIdle, DesiredArmsIdle, 0.f, 1.0f);
						ArmsAnim->SetHandPoses(LeftPose, RightPose, 1.0f);
						ArmsAnim->SetWeaponClearanceConfig(0.f, bArmedNow);
						ArmsAnim->SetKeepIdleUpperBodyOnMove(false);
					}
				}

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

				if (bForceImmediate && Arms1PRigPivot)
				{
					const float HeightOverrideCm = bHas1PGuardHeightOverride ? Override1PGuardHeightCm : 0.f;
					Arms1PRigPivot->SetRelativeLocationAndRotation(FVector(0.f, 0.f, HeightOverrideCm), FRotator::ZeroRotator);
				}
			}
			PrevActorYawForTurn = CurActorYaw;
		}
	}
}

void AAshenCharacter::OnInspectWeaponPressed()
{
	TriggerWeaponInspect();
}

void AAshenCharacter::PruneExpiredOffScreenThreats(double NowSeconds)
{
	ActiveOffScreenThreats.RemoveAll([NowSeconds](const FAshenOffScreenThreatIndicator& Entry)
	{
		return (NowSeconds - Entry.StartWorldTime) >= static_cast<double>(Entry.DurationSeconds);
	});
}

void AAshenCharacter::ClientNotifyOffScreenThreat_Implementation(FVector_NetQuantize AttackerLocation, float WarningDurationSec)
{
	UWorld* World = GetWorld();
	const double Now = World ? World->GetTimeSeconds() : 0.0;
	PruneExpiredOffScreenThreats(Now);

	FAshenOffScreenThreatIndicator Ind;
	Ind.AttackerLocation = FVector(AttackerLocation);
	Ind.StartWorldTime = Now;
	Ind.DurationSeconds = FMath::Clamp(WarningDurationSec, 0.25f, 1.8f);

	// Update existing entry from nearly the same attacker position, else append (cap at 4 simultaneous threats).
	bool bUpdated = false;
	for (FAshenOffScreenThreatIndicator& Existing : ActiveOffScreenThreats)
	{
		if (FVector::DistSquared2D(Existing.AttackerLocation, Ind.AttackerLocation) <= FMath::Square(90.f))
		{
			Existing = Ind;
			bUpdated = true;
			break;
		}
	}
	if (!bUpdated)
	{
		if (ActiveOffScreenThreats.Num() >= 4)
		{
			ActiveOffScreenThreats.RemoveAt(0);
		}
		ActiveOffScreenThreats.Add(Ind);
	}

	// Targeted-player-only subtle directional audio cue (quiet VT2-style warning; teammates do not hear it).
	if (World && IsLocallyOwnedCharacter())
	{
		if (UAshenAudioSubsystem* Audio = World->GetSubsystem<UAshenAudioSubsystem>())
		{
			const UWeaponDataAsset* Weapon = CombatComponent ? CombatComponent->GetEquippedWeapon() : nullptr;
			Audio->PlayCombatSoundAtLocation(Weapon, EAshenCombatSoundEvent::SwingLight, Ind.AttackerLocation + FVector(0.f, 0.f, 40.f), 0.24f, 1.04f, 1.14f);
		}
	}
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
	if (bLootMenuOpen)
	{
		return;
	}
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
		if (UAshenAudioSubsystem* AudioSub = GetWorld() ? GetWorld()->GetSubsystem<UAshenAudioSubsystem>() : nullptr)
		{
			AudioSub->PlayAttachedCombatSound(nullptr, EAshenCombatSoundEvent::DodgeWhoosh, GetRootComponent(), 0.36f, 1.12f, 1.22f, 0, true);
		}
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
	if (bLootMenuOpen)
	{
		return;
	}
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
	if (bLootMenuOpen)
	{
		return;
	}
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
	if (bLootMenuOpen)
	{
		return;
	}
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

void AAshenCharacter::OnQuickLootPressed()
{
	// [Z] Quick-Loot currencies (Coin, Monster Cores, Crystals) when loot menu is open or aiming at a lootable corpse.
	if (bLootMenuOpen)
	{
		if (AAshenEnemyCharacter* Corpse = ActiveLootCorpse.Get())
		{
			ServerQuickLootCorpseCurrencies(Corpse);
		}
		return;
	}
	UpdateLootAndPickupFocus();
	if (AAshenEnemyCharacter* Corpse = FocusedLootCorpse.Get())
	{
		if (const UAshenLootComponent* LootComp = Corpse->GetLootComponent())
		{
			if (LootComp->HasQuickLootCurrencies())
			{
				ServerQuickLootCorpseCurrencies(Corpse);
			}
		}
	}
}

void AAshenCharacter::OnSkill1Pressed()  { if (bLootMenuOpen) { return; } UnsheatheWeaponForCombat(); CancelInspectOrFidget(0.05f); if (SkillComponent) { SkillComponent->HandleSkillPressed(EAshenSkillSlot::MainSkill1); } }
void AAshenCharacter::OnSkill1Released() { if (SkillComponent) { SkillComponent->HandleSkillReleased(EAshenSkillSlot::MainSkill1); } }
void AAshenCharacter::OnSkill2Pressed()  { if (bLootMenuOpen) { return; } UnsheatheWeaponForCombat(); CancelInspectOrFidget(0.05f); if (SkillComponent) { SkillComponent->HandleSkillPressed(EAshenSkillSlot::MainSkill2); } }
void AAshenCharacter::OnSkill2Released() { if (SkillComponent) { SkillComponent->HandleSkillReleased(EAshenSkillSlot::MainSkill2); } }
void AAshenCharacter::OnSkill3Pressed()  { if (bLootMenuOpen) { return; } UnsheatheWeaponForCombat(); CancelInspectOrFidget(0.05f); if (SkillComponent) { SkillComponent->HandleSkillPressed(EAshenSkillSlot::SubclassSkill); } }
void AAshenCharacter::OnSkill3Released() { if (SkillComponent) { SkillComponent->HandleSkillReleased(EAshenSkillSlot::SubclassSkill); } }
void AAshenCharacter::OnSkill4Pressed()  { if (bLootMenuOpen) { return; } UnsheatheWeaponForCombat(); CancelInspectOrFidget(0.05f); if (SkillComponent) { SkillComponent->HandleSkillPressed(EAshenSkillSlot::ComboSkill); } }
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
		if (UAshenAudioSubsystem* AudioSub = GetWorld() ? GetWorld()->GetSubsystem<UAshenAudioSubsystem>() : nullptr)
		{
			AudioSub->PlayAttachedCombatSound(nullptr, EAshenCombatSoundEvent::DodgeWhoosh, GetRootComponent(), 0.72f, 0.94f, 1.08f, 0, true);
		}
	}
}

// --- A3 Branch 2: Physical Weapon Pickups, Skyrim-Style Corpse Loot Menu ([X]), and [C] Quick-Loot ---

void AAshenCharacter::UpdateLootAndPickupFocus()
{
	FocusedWeaponPickup.Reset();
	FocusedLootCorpse.Reset();

	UWorld* World = GetWorld();
	if (!World || (CombatComponent && CombatComponent->IsDead()))
	{
		return;
	}

	FVector EyeLoc;
	FRotator EyeRot;
	GetActorEyesViewPoint(EyeLoc, EyeRot);
	const FVector ViewDir = EyeRot.Vector().GetSafeNormal();

	// 1. Direct crosshair visibility trace (255 cm reach) hits physical dropped weapons and ragdoll corpses first.
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AshenLootFocusTrace), false, this);
	if (World->LineTraceSingleByChannel(Hit, EyeLoc, EyeLoc + ViewDir * 255.f, ECC_Visibility, Params))
	{
		if (AAshenDroppedWeaponPickup* WeaponPickup = Cast<AAshenDroppedWeaponPickup>(Hit.GetActor()))
		{
			if (FVector::Dist(GetActorLocation(), WeaponPickup->GetActorLocation()) <= 260.f)
			{
				FocusedWeaponPickup = WeaponPickup;
				return;
			}
		}
		if (AAshenEnemyCharacter* Enemy = Cast<AAshenEnemyCharacter>(Hit.GetActor()))
		{
			if (Enemy->IsDefeated() && !Enemy->IsTrainingDummy() && Enemy->GetLootComponent())
			{
				FocusedLootCorpse = Enemy;
				return;
			}
		}
	}

	// 2. Generous cone fallback (dot >= 0.80, <= 245 cm) so thin weapons & slumped goblin ragdolls on the floor stay effortless to target.
	float BestWeaponScore = -1.f;
	for (TActorIterator<AAshenDroppedWeaponPickup> It(World); It; ++It)
	{
		AAshenDroppedWeaponPickup* Pickup = *It;
		if (!Pickup || Pickup->IsActorBeingDestroyed())
		{
			continue;
		}
		const FVector Loc = Pickup->GetActorLocation();
		const float Dist = FVector::Dist(GetActorLocation(), Loc);
		if (Dist > 245.f)
		{
			continue;
		}
		const float Dot = FVector::DotProduct(ViewDir, (Loc - EyeLoc).GetSafeNormal());
		if (Dot >= 0.80f)
		{
			const float Score = Dot - (Dist / 1000.f);
			if (Score > BestWeaponScore)
			{
				BestWeaponScore = Score;
				FocusedWeaponPickup = Pickup;
			}
		}
	}
	if (FocusedWeaponPickup.IsValid())
	{
		return;
	}

	float BestCorpseScore = -1.f;
	for (TActorIterator<AAshenEnemyCharacter> It(World); It; ++It)
	{
		AAshenEnemyCharacter* Enemy = *It;
		if (!Enemy || !Enemy->IsDefeated() || Enemy->IsTrainingDummy() || !Enemy->GetLootComponent()
			|| Enemy->IsDissolvingIntoAsh() || Enemy->HasDissolvedIntoAsh())
		{
			continue;
		}
		const FVector CorpsePos = (Enemy->GetMesh() && Enemy->GetMesh()->GetBoneIndex(TEXT("pelvis")) != INDEX_NONE)
			? Enemy->GetMesh()->GetBoneLocation(TEXT("pelvis"))
			: Enemy->GetActorLocation();
		const float Dist = FVector::Dist(GetActorLocation(), CorpsePos);
		if (Dist > 250.f)
		{
			continue;
		}
		const float Dot = FVector::DotProduct(ViewDir, (CorpsePos - EyeLoc).GetSafeNormal());
		if (Dot >= 0.78f)
		{
			const float Score = Dot - (Dist / 1000.f);
			if (Score > BestCorpseScore)
			{
				BestCorpseScore = Score;
				FocusedLootCorpse = Enemy;
			}
		}
	}
}

bool AAshenCharacter::OpenCorpseLootMenu(AAshenEnemyCharacter* Corpse)
{
	if (!Corpse || !Corpse->IsDefeated() || Corpse->IsTrainingDummy() || !Corpse->GetLootComponent()
		|| Corpse->IsDissolvingIntoAsh() || Corpse->HasDissolvedIntoAsh())
	{
		return false;
	}

	CloseCorpseLootMenu();

	ActiveLootCorpse = Corpse;
	bLootMenuOpen = true;
	ServerNotifyCorpseLootMenuState(Corpse, true);

	UAshenLootComponent* LootComp = Corpse->GetLootComponent();
	ActiveLootChangedHandle = LootComp->OnLootChanged.AddWeakLambda(this, [this]()
	{
		if (LootMenuWidget.IsValid())
		{
			LootMenuWidget->RefreshItems();
		}
	});

	if (GEngine && GEngine->GameViewport && IsLocallyOwnedCharacter())
	{
		TWeakObjectPtr<AAshenCharacter> WeakSelf(this);
		TWeakObjectPtr<AAshenEnemyCharacter> WeakCorpse(Corpse);

		LootMenuWidget = SNew(SAshenLootMenuWidget)
			.CorpseName(FText::FromString(Corpse->EnemyDisplayName))
			.LootComponent(LootComp)
			.OnTakeItem_Lambda([WeakSelf, WeakCorpse](int32 EntryId)
			{
				if (AAshenCharacter* Self = WeakSelf.Get())
				{
					if (AAshenEnemyCharacter* C = WeakCorpse.Get())
					{
						Self->ServerTakeCorpseLootItem(C, EntryId);
					}
				}
			})
			.OnTakeAll_Lambda([WeakSelf, WeakCorpse]()
			{
				if (AAshenCharacter* Self = WeakSelf.Get())
				{
					if (AAshenEnemyCharacter* C = WeakCorpse.Get())
					{
						Self->ServerTakeAllCorpseLoot(C);
						Self->CloseCorpseLootMenu();
					}
				}
			})
			.OnTakeCurrencies_Lambda([WeakSelf, WeakCorpse]()
			{
				if (AAshenCharacter* Self = WeakSelf.Get())
				{
					if (AAshenEnemyCharacter* C = WeakCorpse.Get())
					{
						Self->ServerQuickLootCorpseCurrencies(C);
					}
				}
			})
			.OnCloseRequested_Lambda([WeakSelf]()
			{
				if (AAshenCharacter* Self = WeakSelf.Get())
				{
					Self->CloseCorpseLootMenu();
				}
			});

		GEngine->GameViewport->AddViewportWidgetContent(LootMenuWidget.ToSharedRef(), 40);

		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			FInputModeGameAndUI Mode;
			Mode.SetWidgetToFocus(LootMenuWidget);
			Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			Mode.SetHideCursorDuringCapture(false);
			PC->SetInputMode(Mode);
			PC->SetShowMouseCursor(true);
		}
		if (FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().SetKeyboardFocus(LootMenuWidget, EFocusCause::SetDirectly);
		}
	}

	return true;
}

void AAshenCharacter::CloseCorpseLootMenu()
{
	AAshenEnemyCharacter* OldCorpse = ActiveLootCorpse.Get();
	if (OldCorpse)
	{
		if (UAshenLootComponent* LootComp = OldCorpse->GetLootComponent())
		{
			if (ActiveLootChangedHandle.IsValid())
			{
				LootComp->OnLootChanged.Remove(ActiveLootChangedHandle);
			}
		}
	}
	ActiveLootChangedHandle.Reset();
	ActiveLootCorpse.Reset();
	if (OldCorpse)
	{
		ServerNotifyCorpseLootMenuState(OldCorpse, false);
	}

	if (LootMenuWidget.IsValid())
	{
		if (GEngine && GEngine->GameViewport)
		{
			GEngine->GameViewport->RemoveViewportWidgetContent(LootMenuWidget.ToSharedRef());
		}
		LootMenuWidget.Reset();
	}

	if (bLootMenuOpen)
	{
		bLootMenuOpen = false;
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (PC->IsLocalPlayerController())
			{
				FInputModeGameOnly GameMode;
				PC->SetInputMode(GameMode);
				PC->SetShowMouseCursor(false);
			}
		}
	}
}

void AAshenCharacter::ServerTryPickupDroppedWeapon_Implementation(AAshenDroppedWeaponPickup* Pickup)
{
	if (!HasAuthority() || !Pickup || Pickup->IsActorBeingDestroyed() || !InventoryComponent)
	{
		return;
	}
	if (CombatComponent && CombatComponent->IsDead())
	{
		return;
	}
	if (FVector::Dist(GetActorLocation(), Pickup->GetActorLocation()) > 340.f)
	{
		ClientNotifyLootToast(TEXT("TOO FAR TO PICK UP"));
		return;
	}

	const FAshenLootItem WeaponItem = Pickup->MakeLootItem();
	InventoryComponent->AddLootItem(WeaponItem);
	const FString Toast = FString::Printf(TEXT("PICKED UP: %s"), *WeaponItem.DisplayName.ToString());
	Pickup->Destroy();
	ClientNotifyLootToast(Toast);
}

void AAshenCharacter::ServerTakeCorpseLootItem_Implementation(AAshenEnemyCharacter* Corpse, int32 EntryId)
{
	if (!HasAuthority() || !Corpse || !Corpse->IsDefeated() || !InventoryComponent)
	{
		return;
	}
	UAshenLootComponent* LootComp = Corpse->GetLootComponent();
	if (!LootComp)
	{
		return;
	}
	const FVector CorpsePos = (Corpse->GetMesh() && Corpse->GetMesh()->GetBoneIndex(TEXT("pelvis")) != INDEX_NONE)
		? Corpse->GetMesh()->GetBoneLocation(TEXT("pelvis"))
		: Corpse->GetActorLocation();
	const float DistToCorpse = FMath::Min(FVector::Dist(GetActorLocation(), CorpsePos), FVector::Dist(GetActorLocation(), Corpse->GetActorLocation()));
	if (DistToCorpse > 360.f)
	{
		ClientNotifyLootToast(TEXT("TOO FAR TO LOOT"));
		return;
	}

	FAshenLootItem Taken;
	if (LootComp->TakeItemByEntryId(EntryId, Taken))
	{
		InventoryComponent->AddLootItem(Taken);
		TArray<FAshenLootItem> Single;
		Single.Add(Taken);
		ClientNotifyLootToast(InventoryComponent->FormatPickupSummary(Single));
	}
}

void AAshenCharacter::ServerTakeAllCorpseLoot_Implementation(AAshenEnemyCharacter* Corpse)
{
	if (!HasAuthority() || !Corpse || !Corpse->IsDefeated() || !InventoryComponent)
	{
		return;
	}
	UAshenLootComponent* LootComp = Corpse->GetLootComponent();
	if (!LootComp)
	{
		return;
	}
	const FVector CorpsePos = (Corpse->GetMesh() && Corpse->GetMesh()->GetBoneIndex(TEXT("pelvis")) != INDEX_NONE)
		? Corpse->GetMesh()->GetBoneLocation(TEXT("pelvis"))
		: Corpse->GetActorLocation();
	const float DistToCorpse = FMath::Min(FVector::Dist(GetActorLocation(), CorpsePos), FVector::Dist(GetActorLocation(), Corpse->GetActorLocation()));
	if (DistToCorpse > 360.f)
	{
		ClientNotifyLootToast(TEXT("TOO FAR TO LOOT"));
		return;
	}

	TArray<FAshenLootItem> Taken;
	if (LootComp->TakeAll(Taken) > 0)
	{
		InventoryComponent->AddLootItems(Taken);
		ClientNotifyLootToast(InventoryComponent->FormatPickupSummary(Taken));
	}
}

void AAshenCharacter::ServerQuickLootCorpseCurrencies_Implementation(AAshenEnemyCharacter* Corpse)
{
	if (!HasAuthority() || !Corpse || !Corpse->IsDefeated() || !InventoryComponent)
	{
		return;
	}
	UAshenLootComponent* LootComp = Corpse->GetLootComponent();
	if (!LootComp)
	{
		return;
	}
	const FVector CorpsePos = (Corpse->GetMesh() && Corpse->GetMesh()->GetBoneIndex(TEXT("pelvis")) != INDEX_NONE)
		? Corpse->GetMesh()->GetBoneLocation(TEXT("pelvis"))
		: Corpse->GetActorLocation();
	const float DistToCorpse = FMath::Min(FVector::Dist(GetActorLocation(), CorpsePos), FVector::Dist(GetActorLocation(), Corpse->GetActorLocation()));
	if (DistToCorpse > 360.f)
	{
		ClientNotifyLootToast(TEXT("TOO FAR TO LOOT"));
		return;
	}

	TArray<FAshenLootItem> Taken;
	if (LootComp->TakeCurrenciesOnly(Taken) > 0)
	{
		InventoryComponent->AddLootItems(Taken);
		ClientNotifyLootToast(FString::Printf(TEXT("QUICK-LOOT: %s"), *InventoryComponent->FormatPickupSummary(Taken)));
		if (!LootComp->HasAnyLoot() && ActiveLootCorpse.Get() != Corpse)
		{
			Corpse->BeginAshDissolve(0.25f);
		}
	}
}

void AAshenCharacter::ServerNotifyCorpseLootMenuState_Implementation(AAshenEnemyCharacter* Corpse, bool bOpened)
{
	if (!HasAuthority() || !Corpse || !Corpse->IsDefeated())
	{
		return;
	}
	if (bOpened)
	{
		Corpse->NotifyLootMenuOpened();
	}
	else
	{
		Corpse->NotifyLootMenuClosed();
	}
}

void AAshenCharacter::ClientNotifyLootToast_Implementation(const FString& ToastText)
{
	if (ToastText.IsEmpty())
	{
		return;
	}
	LastLootToastText = ToastText;
	LastLootToastAge = 0.f;
	if (CombatComponent)
	{
		CombatComponent->RecordCombatEvent(ToastText);
	}
}
