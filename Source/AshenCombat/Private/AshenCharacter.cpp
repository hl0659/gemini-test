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
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Misc/PackageName.h"
#include "WeaponDataAsset.h"

AAshenCharacter::AAshenCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	// Human scale capsule: 180cm tall, 168cm eye height (90 half-height + 78 camera Z)
	GetCapsuleComponent()->InitCapsuleSize(38.f, 90.f);
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = true;
	bUseControllerRotationRoll = false;

	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
	GetCharacterMovement()->JumpZVelocity = 430.f;
	GetCharacterMovement()->AirControl = 0.25f;
	GetCharacterMovement()->BrakingDecelerationWalking = 2200.f;

	// First-Person Camera (168cm above floor)
	FirstPersonCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
	FirstPersonCamera->SetupAttachment(GetCapsuleComponent());
	FirstPersonCamera->SetRelativeLocation(FVector(0.f, 0.f, 78.f));
	FirstPersonCamera->bUsePawnControlRotation = true;
	FirstPersonCamera->FieldOfView = 92.f;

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

	// Right-Hand Knight Longsword Viewmodel (attaches to weapon_r bone when skeletal arms are loaded)
	WeaponMeshComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WeaponMeshComp"));
	WeaponMeshComp->SetupAttachment(ViewmodelRoot);
	WeaponMeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WeaponMeshComp->SetCastShadow(false);
	WeaponMeshComp->SetRelativeScale3D(FVector(0.42f));

	// Left-Hand Knight Heater Shield Viewmodel (attaches to shield_l bone when skeletal arms are loaded)
	ShieldMeshComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ShieldMeshComp"));
	ShieldMeshComp->SetupAttachment(ViewmodelRoot);
	ShieldMeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ShieldMeshComp->SetCastShadow(false);
	ShieldMeshComp->SetRelativeScale3D(FVector(0.42f));

	// GAS AbilitySystemComponent + 10-Stat AttributeSet
	AbilitySystemComponent = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AttributeSet = CreateDefaultSubobject<UAshenAttributeSet>(TEXT("AttributeSet"));

	// 4-Vector Melee Combat Component
	CombatComponent = CreateDefaultSubobject<UAshenCombatComponent>(TEXT("CombatComponent"));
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

void AAshenCharacter::RefreshWeaponVisuals()
{
	const UWeaponDataAsset* Weapon = CombatComponent ? CombatComponent->GetEquippedWeapon() : nullptr;
	if (!Weapon)
	{
		return;
	}

	// Attempt to load rigged First-Person Armored Knight Arms SkeletalMesh
	USkeletalMesh* ArmsSKM = FPackageName::DoesPackageExist(TEXT("/Game/Art/Characters/FP_Knight/SKM_FP_KnightArms"))
		? LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Art/Characters/FP_Knight/SKM_FP_KnightArms.SKM_FP_KnightArms"))
		: nullptr;
	if (ArmsSKM && FirstPersonArmsMesh)
	{
		FirstPersonArmsMesh->SetSkeletalMeshAsset(ArmsSKM);
		if (FirstPersonArmsMesh->GetAnimClass() != UAshenAnimInstance::StaticClass())
		{
			FirstPersonArmsMesh->SetAnimInstanceClass(UAshenAnimInstance::StaticClass());
		}
		FirstPersonArmsMesh->SetVisibility(true);
		bUsingSkeletalArms = true;

		// Attach Longsword & Heater Shield directly to animated skeletal weapon/shield sockets!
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

		// Initialize smooth C++ AnimInstance locomotion stance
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
	if (!bUsingSkeletalArms || !FirstPersonArmsMesh || !CombatComponent)
	{
		return;
	}

	const UWeaponDataAsset* Weapon = CombatComponent->GetEquippedWeapon();
	if (!Weapon)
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
		switch (AttackVector)
		{
		// SlashRight (> chevron, mouse right): swings Left -> Right in direction of chevron!
		case EAshenAttackVector::SlashRight: AnimToPlay = Weapon->AnimSlashLeft.LoadSynchronous(); break;
		// SlashLeft (< chevron, mouse left): swings Right -> Left in direction of chevron!
		case EAshenAttackVector::SlashLeft:  AnimToPlay = Weapon->AnimSlashRight.LoadSynchronous(); break;
		case EAshenAttackVector::Thrust:     AnimToPlay = Weapon->AnimThrust.LoadSynchronous(); break;
		case EAshenAttackVector::Overhead:   AnimToPlay = Weapon->AnimOverhead.LoadSynchronous(); break;
		default: break;
		}
		if (AnimToPlay)
		{
			const FAshenAttackProfile& Prof = Weapon->GetAttackProfile(AttackVector);
			const float TargetDuration = FMath::Max(0.15f, (Prof.WindupTime + Prof.ActiveTime + Prof.RecoveryTime) / FMath::Max(0.25f, SpeedMult));
			const float AnimDuration = FMath::Max(0.05f, AnimToPlay->GetPlayLength());
			const float SyncedRate = AnimDuration / TargetDuration;

			FirstPersonArmsMesh->bPauseAnims = false;
			AnimInst->PlayCombatAction(AnimToPlay, 0.08f, 0.14f, false, SyncedRate, false);
		}
	}
	else if (NewPhase == EAshenCombatPhase::Active)
	{
		// Resume synced play rate cleanly on Heavy charge release + add crisp camera torque punch!
		FirstPersonArmsMesh->bPauseAnims = false;
		AnimInst->SetHoldAtApex(false);
		if (UAnimSequence* ActiveAnim = AnimInst->GetActiveActionSequence())
		{
			const FAshenAttackProfile& Prof = Weapon->GetAttackProfile(AttackVector);
			const float TargetDuration = FMath::Max(0.15f, (Prof.WindupTime + Prof.ActiveTime + Prof.RecoveryTime) / FMath::Max(0.25f, SpeedMult));
			AnimInst->SetActiveActionPlayRate(FMath::Max(0.05f, ActiveAnim->GetPlayLength()) / TargetDuration);
		}
		else
		{
			AnimInst->SetActiveActionPlayRate(SpeedMult);
		}

		if (AttackVector == EAshenAttackVector::SlashRight)      { CameraPunchRoll = +2.8f; CameraPunchPitch = -0.8f; }
		else if (AttackVector == EAshenAttackVector::SlashLeft)  { CameraPunchRoll = -2.8f; CameraPunchPitch = -0.8f; }
		else if (AttackVector == EAshenAttackVector::Overhead)   { CameraPunchPitch = -3.8f; }
		else if (AttackVector == EAshenAttackVector::Thrust)     { CameraPunchPitch = -1.2f; }
	}
	else if (NewPhase == EAshenCombatPhase::Blocking)
	{
		const bool bParrySnap = CombatComponent->IsInParryWindow();
		UAnimSequence* BlockAnim = bParrySnap
			? Weapon->AnimParrySnap.LoadSynchronous()
			: Weapon->AnimBlock.LoadSynchronous();
		if (BlockAnim)
		{
			AnimInst->PlayCombatAction(BlockAnim, 0.08f, 0.14f, !bParrySnap, 1.0f, false);
		}
	}
	else if (NewPhase == EAshenCombatPhase::Idle)
	{
		AnimInst->SetHoldAtApex(false);
		AnimInst->ReturnToLocomotion(0.14f);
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

	IA_Move     = MakeAction(TEXT("IA_Ashen_Move"),     EInputActionValueType::Axis2D);
	IA_Look     = MakeAction(TEXT("IA_Ashen_Look"),     EInputActionValueType::Axis2D);
	IA_Jump     = MakeAction(TEXT("IA_Ashen_Jump"),     EInputActionValueType::Boolean);
	IA_Sprint   = MakeAction(TEXT("IA_Ashen_Sprint"),   EInputActionValueType::Boolean);
	IA_Slash    = MakeAction(TEXT("IA_Ashen_Slash"),    EInputActionValueType::Boolean);
	IA_Thrust   = MakeAction(TEXT("IA_Ashen_Thrust"),   EInputActionValueType::Boolean);
	IA_Overhead = MakeAction(TEXT("IA_Ashen_Overhead"), EInputActionValueType::Boolean);
	IA_Block    = MakeAction(TEXT("IA_Ashen_Block"),    EInputActionValueType::Boolean);
	IA_Feint       = MakeAction(TEXT("IA_Ashen_Feint"),       EInputActionValueType::Boolean);
	IA_Kick        = MakeAction(TEXT("IA_Ashen_Kick"),        EInputActionValueType::Boolean);
	IA_Dodge         = MakeAction(TEXT("IA_Ashen_Dodge"),         EInputActionValueType::Boolean);
	IA_RespawnDuel   = MakeAction(TEXT("IA_Ashen_RespawnDuel"),   EInputActionValueType::Boolean);
	IA_ToggleSwordAB = MakeAction(TEXT("IA_Ashen_ToggleSwordAB"), EInputActionValueType::Boolean);

	DefaultMappingContext = NewObject<UInputMappingContext>(this, TEXT("IMC_AshenKnight"));

	// WASD Movement (keyboard Q/E/1-5 intentionally kept FREE for Class Skills & Senses!)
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
	DefaultMappingContext->MapKey(IA_Kick, EKeys::C);

	// PURE MOUSE 4-Vector Sword & Shield Controls
	DefaultMappingContext->MapKey(IA_Slash, EKeys::LeftMouseButton);

	DefaultMappingContext->MapKey(IA_Thrust, EKeys::MouseScrollUp);
	DefaultMappingContext->MapKey(IA_Thrust, EKeys::ThumbMouseButton);

	DefaultMappingContext->MapKey(IA_Overhead, EKeys::MouseScrollDown);
	DefaultMappingContext->MapKey(IA_Overhead, EKeys::ThumbMouseButton2);

	DefaultMappingContext->MapKey(IA_Block, EKeys::RightMouseButton);
	DefaultMappingContext->MapKey(IA_Feint, EKeys::MiddleMouseButton);
	DefaultMappingContext->MapKey(IA_RespawnDuel, EKeys::G);
	DefaultMappingContext->MapKey(IA_ToggleSwordAB, EKeys::T);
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

		EIC->BindAction(IA_Jump, ETriggerEvent::Started, this, &ACharacter::Jump);
		EIC->BindAction(IA_Jump, ETriggerEvent::Completed, this, &ACharacter::StopJumping);

		EIC->BindAction(IA_Sprint, ETriggerEvent::Started, this, &AAshenCharacter::OnSprintStarted);
		EIC->BindAction(IA_Sprint, ETriggerEvent::Completed, this, &AAshenCharacter::OnSprintCompleted);

		EIC->BindAction(IA_Slash, ETriggerEvent::Started, this, &AAshenCharacter::OnSlashPressed);
		EIC->BindAction(IA_Slash, ETriggerEvent::Completed, this, &AAshenCharacter::OnSlashReleased);

		// Bind Mouse Wheel Up/Down on Triggered so every wheel notch fires crisply
		EIC->BindAction(IA_Thrust, ETriggerEvent::Triggered, this, &AAshenCharacter::OnThrustPressed);
		EIC->BindAction(IA_Overhead, ETriggerEvent::Triggered, this, &AAshenCharacter::OnOverheadPressed);

		EIC->BindAction(IA_Block, ETriggerEvent::Started, this, &AAshenCharacter::OnBlockPressed);
		EIC->BindAction(IA_Block, ETriggerEvent::Completed, this, &AAshenCharacter::OnBlockReleased);

		EIC->BindAction(IA_Feint, ETriggerEvent::Started, this, &AAshenCharacter::OnFeintPressed);
		EIC->BindAction(IA_Kick, ETriggerEvent::Started, this, &AAshenCharacter::OnKickPressed);
		EIC->BindAction(IA_Dodge, ETriggerEvent::Started, this, &AAshenCharacter::OnDodgePressed);
		EIC->BindAction(IA_RespawnDuel, ETriggerEvent::Started, this, &AAshenCharacter::OnRespawnDuelPressed);
		EIC->BindAction(IA_ToggleSwordAB, ETriggerEvent::Started, this, &AAshenCharacter::OnToggleSwordABPressed);
	}
}

void AAshenCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (GetCharacterMovement())
	{
		float TargetSpeed = WalkSpeed;
		if (CombatComponent && CombatComponent->IsBlocking())
		{
			TargetSpeed = BlockingWalkSpeed;
		}
		else if (bIsSprinting && (!CombatComponent || CombatComponent->GetPhase() == EAshenCombatPhase::Idle))
		{
			TargetSpeed = SprintSpeed;
		}
		GetCharacterMovement()->MaxWalkSpeed = FMath::FInterpTo(GetCharacterMovement()->MaxWalkSpeed, TargetSpeed, DeltaTime, 10.f);
	}

	// Freeze skeletal animation frames cleanly during Hitstop micro-freeze, OR poise-hold at peak Heavy Windup!
	if (bUsingSkeletalArms && FirstPersonArmsMesh && CombatComponent)
	{
		if (UAshenAnimInstance* AnimInst = Cast<UAshenAnimInstance>(FirstPersonArmsMesh->GetAnimInstance()))
		{
			const bool bHoldingHeavyApex = CombatComponent->IsHeavyAttack()
				&& CombatComponent->GetPhase() == EAshenCombatPhase::Windup
				&& AnimInst->GetActiveActionTime() >= 0.34f;
			AnimInst->SetHoldAtApex(bHoldingHeavyApex);
		}
		FirstPersonArmsMesh->bPauseAnims = CombatComponent->IsInHitstop();
	}

	UpdateViewmodelPose(DeltaTime);
}

void AAshenCharacter::UpdateViewmodelPose(float DeltaTime)
{
	CameraPunchPitch = FMath::FInterpTo(CameraPunchPitch, 0.f, DeltaTime, 13.f);
	CameraPunchRoll = FMath::FInterpTo(CameraPunchRoll, 0.f, DeltaTime, 13.f);
	SmoothedLookSway = FMath::Vector2DInterpTo(SmoothedLookSway, FVector2D::ZeroVector, DeltaTime, 8.f);

	const float Speed2D = GetVelocity().Size2D();
	const float MoveFactor = FMath::Clamp(Speed2D / WalkSpeed, 0.f, 1.3f);
	WalkBobPhase += DeltaTime * (2.2f + MoveFactor * 7.8f);

	const float BobX = FMath::Cos(WalkBobPhase * 0.5f) * (0.28f + MoveFactor * 0.72f);
	const float BobZ = FMath::Sin(WalkBobPhase) * (0.22f + MoveFactor * 0.62f);

	ViewmodelRoot->SetRelativeLocation(FVector(0.f, BobX - SmoothedLookSway.X * 0.9f, BobZ - SmoothedLookSway.Y * 0.7f));
	ViewmodelRoot->SetRelativeRotation(FRotator(CameraPunchPitch, -SmoothedLookSway.X * 1.8f, CameraPunchRoll - SmoothedLookSway.X * 2.2f));

	// When real rigged skeletal arms are loaded, the AnimSequence drives bone transforms cleanly!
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

	const bool bBlocking = CombatComponent && CombatComponent->IsBlocking();
	BlockBlendAlpha = FMath::FInterpTo(BlockBlendAlpha, bBlocking ? 1.f : 0.f, DeltaTime, bBlocking ? 16.f : 10.f);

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

void AAshenCharacter::HandleHitImpact(AActor* HitActor, const FHitResult& HitResult, bool bHeavy)
{
	CameraPunchPitch = bHeavy ? -5.8f : -3.4f;
	CameraPunchRoll = FMath::RandRange(-2.8f, 2.8f) * (bHeavy ? 1.5f : 1.0f);
}

void AAshenCharacter::HandleReceivedHit(const FAshenMeleeHitInfo& HitInfo, EAshenHitOutcome Outcome)
{
	if (Outcome == EAshenHitOutcome::Parried)
	{
		// Triumphant crisp parry snap recoil!
		CameraPunchPitch = +3.2f;
		CameraPunchRoll = -4.2f;
	}
	else if (Outcome == EAshenHitOutcome::Blocked || Outcome == EAshenHitOutcome::Clashed)
	{
		// Solid heavy shield-block thud
		CameraPunchPitch = -2.4f;
		CameraPunchRoll = +2.8f;
	}
	else if (Outcome == EAshenHitOutcome::LethalHit)
	{
		// In the Combat Gauntlet, reset HP cleanly after a heavy knockdown punch so player can keep practicing!
		CameraPunchPitch = -9.0f;
		CameraPunchRoll = +7.5f;
		if (CombatComponent)
		{
			CombatComponent->ResetCombatState();
		}
	}
	else
	{
		// Clean enemy blow landed — visceral directional flinch punch
		CameraPunchPitch = -5.5f;
		CameraPunchRoll = (HitInfo.AttackVector == EAshenAttackVector::SlashRight) ? -5.0f : +5.0f;
	}
}

void AAshenCharacter::OnRespawnDuelPressed()
{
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

void AAshenCharacter::OnToggleSwordABPressed()
{
	bUseFormaTestSword = !bUseFormaTestSword;
	RefreshWeaponVisuals();
	UE_LOG(LogAshenCombat, Log, TEXT("Sword A/B Swap -> %s"),
		bUseFormaTestSword ? TEXT("Forma 0.4.4 (SM_Weapon_KnightLongsword_FormaTest)") : TEXT("Blender 5.2 (SM_Weapon_KnightLongsword_01)"));
}

// --- Input Handlers ---

void AAshenCharacter::OnMove(const FInputActionValue& Value)
{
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

		if (CombatComponent)
		{
			CombatComponent->UpdateGuardStanceFromMouse(LookAxis.X);
		}
		SmoothedLookSway.X = FMath::Clamp(SmoothedLookSway.X + LookAxis.X * 0.22f, -3.f, 3.f);
		SmoothedLookSway.Y = FMath::Clamp(SmoothedLookSway.Y + LookAxis.Y * 0.22f, -2.5f, 2.5f);
	}
}

void AAshenCharacter::OnSprintStarted()   { bIsSprinting = true; }
void AAshenCharacter::OnSprintCompleted() { bIsSprinting = false; }

void AAshenCharacter::OnSlashPressed()
{
	if (CombatComponent)
	{
		CombatComponent->RequestSlashPressed();
	}
}

void AAshenCharacter::OnSlashReleased()
{
	if (CombatComponent)
	{
		CombatComponent->RequestSlashReleased();
	}
}

void AAshenCharacter::OnThrustPressed()
{
	if (CombatComponent)
	{
		CombatComponent->RequestAttackVector(EAshenAttackVector::Thrust);
	}
}

void AAshenCharacter::OnOverheadPressed()
{
	if (CombatComponent)
	{
		CombatComponent->RequestAttackVector(EAshenAttackVector::Overhead);
	}
}

void AAshenCharacter::OnBlockPressed()
{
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

void AAshenCharacter::OnFeintPressed()
{
	if (CombatComponent)
	{
		CombatComponent->RequestFeint();
	}
}

void AAshenCharacter::OnKickPressed()
{
	if (CombatComponent)
	{
		CombatComponent->RequestAttackVector(EAshenAttackVector::Kick);
		CameraPunchPitch = -3.8f;
	}
}

void AAshenCharacter::OnDodgePressed()
{
	if (!CombatComponent || !Controller)
	{
		return;
	}

	const FRotator YawRot(0.f, Controller->GetControlRotation().Yaw, 0.f);
	const FVector Forward = FRotationMatrix(YawRot).GetUnitAxis(EAxis::X);
	const FVector Right   = FRotationMatrix(YawRot).GetUnitAxis(EAxis::Y);

	const FVector DesiredDir = Forward * LastMoveInput.Y + Right * LastMoveInput.X;
	CombatComponent->RequestDodgeStep(DesiredDir);
}
