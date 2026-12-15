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
	// Co-op: explicit (not just inherited from ACharacter) so the contract test and the code agree.
	bReplicates = true;
	SetReplicateMovement(true);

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
	InteractionComponent = CreateDefaultSubobject<UAshenInteractionComponent>(TEXT("InteractionComponent"));
	FirstPersonRig = CreateDefaultSubobject<UAshenFirstPersonRigComponent>(TEXT("FirstPersonRig"));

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
	auto SoundList = [](const TCHAR* Stem, int32 Count)
	{
		TArray<TSoftObjectPtr<USoundBase>> Out;
		for (int32 i = 1; i <= Count; ++i)
		{
			const FString Name = FString::Printf(TEXT("SFX_Player_%s_%02d"), Stem, i);
			Out.Add(TSoftObjectPtr<USoundBase>(FSoftObjectPath(FString::Printf(TEXT("/Game/Audio/Combat/%s.%s"), *Name, *Name))));
		}
		return Out;
	};
	SFX_FootstepWalk = SoundList(TEXT("StepStone_Walk"), 4);
	SFX_FootstepRun = SoundList(TEXT("StepStone_Run"), 4);
	SFX_ArmorFoleyMove = SoundList(TEXT("ArmorFoley_Move"), 4);
	SFX_ArmorFoleyHeavy = SoundList(TEXT("ArmorFoley_Heavy"), 2);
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
				const float ActiveStartTime = UAshenFirstPersonRigComponent::ComputePhaseLockedComboAnimTime(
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

	// Hitstop freeze / heavy-apex hold / Arms1P phase-lock, then procedural camera & footsteps (UAshenFirstPersonRigComponent)
	FirstPersonRig->SyncCombatAnimationState();

	UpdateCameraAndFootsteps(DeltaTime);

	InteractionComponent->TickInteraction(DeltaTime);
}

void AAshenCharacter::PlayMovementSFX(const TArray<TSoftObjectPtr<USoundBase>>& Set, int32& LastIndex, float Volume, float PitchMin, float PitchMax, const TCHAR* Label)
{
	UWorld* World = GetWorld();
	if (!World || IsRunningCommandlet() || Set.Num() == 0)
	{
		return;
	}
	const int32 Pick = UAshenAudioSubsystem::PickNoRepeat(Set.Num(), LastIndex, MovementSfxStream);
	LastIndex = Pick;
	USoundBase* Sound = Set[Pick].LoadSynchronous();
	if (!Sound)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenCharacter::PlayMovementSFX: %s sound '%s' failed to load (Rule 6)."), Label, *Set[Pick].ToString());
		return;
	}
	if (UAshenAudioSubsystem* AudioSub = World->GetSubsystem<UAshenAudioSubsystem>())
	{
		AudioSub->PlayLabeledSound(Sound, GetActorLocation(), Label, Volume, PitchMin, PitchMax);
	}
}

void AAshenCharacter::PlayHeavyFoley()
{
	if (FoleyHeavyCooldown > 0.f)
	{
		return;
	}
	FoleyHeavyCooldown = 1.0f;
	PlayMovementSFX(SFX_ArmorFoleyHeavy, LastArmorHeavySfxIndex, 0.55f, 0.97f, 1.03f, TEXT("Player.Foley.Heavy"));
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
	if (IsLootMenuOpen())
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
	// Unified [X] Interact: loot menu / dropped weapon / corpse (UAshenInteractionComponent) -> shrine/arena interact.
	if (InteractionComponent->HandleInteractPressed())
	{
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

void AAshenCharacter::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	Super::CalcCamera(DeltaTime, OutResult);
	FirstPersonRig->ApplyCombatCameraFeel(DeltaTime, OutResult);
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
	if (IsLootMenuOpen())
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

void AAshenCharacter::ApplyScriptedMoveInput(const FVector2D& Input) { OnMove(FInputActionValue(Input)); }
void AAshenCharacter::SetScriptedSprintHeld(bool bHeld) { if (bHeld) { OnSprintStarted(); } else { OnSprintCompleted(); } }
void AAshenCharacter::ScriptedDodge(const FVector2D& Input) { LastMoveInput = Input; OnDodgePressed(); }

void AAshenCharacter::OnAttackPressed()
{
	if (IsLootMenuOpen())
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
	if (IsLootMenuOpen())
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
	if (IsLootMenuOpen())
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
	InteractionComponent->HandleQuickLootPressed();
}

void AAshenCharacter::OnSkill1Pressed()  { if (IsLootMenuOpen()) { return; } UnsheatheWeaponForCombat(); CancelInspectOrFidget(0.05f); if (SkillComponent) { SkillComponent->HandleSkillPressed(EAshenSkillSlot::MainSkill1); } }
void AAshenCharacter::OnSkill1Released() { if (SkillComponent) { SkillComponent->HandleSkillReleased(EAshenSkillSlot::MainSkill1); } }
void AAshenCharacter::OnSkill2Pressed()  { if (IsLootMenuOpen()) { return; } UnsheatheWeaponForCombat(); CancelInspectOrFidget(0.05f); if (SkillComponent) { SkillComponent->HandleSkillPressed(EAshenSkillSlot::MainSkill2); } }
void AAshenCharacter::OnSkill2Released() { if (SkillComponent) { SkillComponent->HandleSkillReleased(EAshenSkillSlot::MainSkill2); } }
void AAshenCharacter::OnSkill3Pressed()  { if (IsLootMenuOpen()) { return; } UnsheatheWeaponForCombat(); CancelInspectOrFidget(0.05f); if (SkillComponent) { SkillComponent->HandleSkillPressed(EAshenSkillSlot::SubclassSkill); } }
void AAshenCharacter::OnSkill3Released() { if (SkillComponent) { SkillComponent->HandleSkillReleased(EAshenSkillSlot::SubclassSkill); } }
void AAshenCharacter::OnSkill4Pressed()  { if (IsLootMenuOpen()) { return; } UnsheatheWeaponForCombat(); CancelInspectOrFidget(0.05f); if (SkillComponent) { SkillComponent->HandleSkillPressed(EAshenSkillSlot::ComboSkill); } }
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
		PlayHeavyFoley();
		if (UAshenAudioSubsystem* AudioSub = GetWorld() ? GetWorld()->GetSubsystem<UAshenAudioSubsystem>() : nullptr)
		{
			AudioSub->PlayAttachedCombatSound(nullptr, EAshenCombatSoundEvent::DodgeWhoosh, GetRootComponent(), 0.72f, 0.94f, 1.08f, 0, true);
		}
	}
}

// --- A3 Branch 2 loot RPCs: declared here (owning-connection pawn), executed by UAshenInteractionComponent ---

void AAshenCharacter::ServerTryPickupDroppedWeapon_Implementation(AAshenDroppedWeaponPickup* Pickup) { InteractionComponent->ExecuteTryPickupDroppedWeapon(Pickup); }
void AAshenCharacter::ServerTakeCorpseLootItem_Implementation(AAshenEnemyCharacter* Corpse, int32 EntryId) { InteractionComponent->ExecuteTakeCorpseLootItem(Corpse, EntryId); }
void AAshenCharacter::ServerTakeAllCorpseLoot_Implementation(AAshenEnemyCharacter* Corpse) { InteractionComponent->ExecuteTakeAllCorpseLoot(Corpse); }
void AAshenCharacter::ServerQuickLootCorpseCurrencies_Implementation(AAshenEnemyCharacter* Corpse) { InteractionComponent->ExecuteQuickLootCorpseCurrencies(Corpse); }
void AAshenCharacter::ServerNotifyCorpseLootMenuState_Implementation(AAshenEnemyCharacter* Corpse, bool bOpened) { InteractionComponent->ExecuteNotifyCorpseLootMenuState(Corpse, bOpened); }
void AAshenCharacter::ClientNotifyLootToast_Implementation(const FString& ToastText) { InteractionComponent->ReceiveLootToast(ToastText); }
