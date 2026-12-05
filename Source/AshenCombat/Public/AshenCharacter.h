// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "AshenCombatComponent.h"
#include "GameFramework/Character.h"
#include "InputActionValue.h"
#include "AshenCharacter.generated.h"

class UAbilitySystemComponent;
class UAnimSequence;
class UAshenAttributeSet;
class UAshenCombatComponent;
class UAshenSkillComponent;
class UCameraComponent;
class UInputAction;
class UInputMappingContext;
class UPointLightComponent;
class USceneComponent;
class USkeletalMeshComponent;
class USoundBase;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EAshenFPSleeveStyle : uint8
{
	KnightPlate    UMETA(DisplayName = "Knight Plate"),
	RecruitLeather UMETA(DisplayName = "Recruit Leather"),
	MageWraps      UMETA(DisplayName = "Mage Wraps"),
	VillageCloth   UMETA(DisplayName = "Village Cloth")
};

UENUM(BlueprintType)
enum class EAshenDungeonInputAction : uint8
{
	ShrineInteract,
	ShrineSwapLoadout,
	ShrineRerollSeed,
	QuickReset
};

DECLARE_MULTICAST_DELEGATE_OneParam(FAshenDungeonInputEvent, EAshenDungeonInputAction /*Action*/);

/**
 * First-Person Knight character with GAS AbilitySystemComponent, 10-Stat AttributeSet,
 * anti-clipping FP weapon/shield viewmodel, C++ Procedural FP Kinesthetics Rig,
 * and Vermintide-style Branching Combo Flow controls.
 */
UCLASS()
class ASHENCOMBAT_API AAshenCharacter : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	AAshenCharacter();

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override { return AbilitySystemComponent; }
	UAshenAttributeSet* GetAttributeSet() const { return AttributeSet; }
	UAshenCombatComponent* GetCombatComponent() const { return CombatComponent; }
	UAshenSkillComponent* GetSkillComponent() const { return SkillComponent; }
	UCameraComponent* GetFirstPersonCamera() const { return FirstPersonCamera; }
	void PlaySkillAnim(UAnimSequence* AnimSeq, float TargetDuration);
	void RestoreVitalsForShrineRest();
	bool IsUsingFormaSword() const { return bUseFormaTestSword; }
	bool IsSprinting() const { return bIsSprinting; }

	// --- Stage 2 Pillar 2: Modular FP Sleeves, [H] Weapon Inspect & Living Idle Fidgets ---
	UFUNCTION(BlueprintCallable, Category = "Viewmodel|Sleeves")
	bool SetFPSleeveStyle(EAshenFPSleeveStyle NewStyle);

	UFUNCTION(BlueprintCallable, Category = "Viewmodel|Sleeves")
	EAshenFPSleeveStyle CycleFPSleeveStyle();

	EAshenFPSleeveStyle GetFPSleeveStyle() const { return CurrentSleeveStyle; }
	FString GetFPSleeveStyleDisplayName() const;
	static FString GetSleeveAssetPathForStyle(EAshenFPSleeveStyle Style);

	UFUNCTION(BlueprintCallable, Category = "Viewmodel|LifeInHands")
	bool TriggerWeaponInspect();

	void CancelInspectOrFidget(float BlendOutTime = 0.10f);
	bool IsInspectingWeapon() const { return bIsInspectingWeapon; }
	bool IsPlayingIdleFidget() const { return bIsPlayingIdleFidget; }

	/** Broadcast when player triggers Shrine/Dungeon actions (X Interact/Bank, V Swap Loadout, N Reroll Seed, G Reset). */
	FAshenDungeonInputEvent OnDungeonInputAction;

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

protected:
	void BuildDefaultInputBindings();
	void RefreshWeaponVisuals();
	void UpdateViewmodelPose(float DeltaTime);
	void PlayMovementSFX(const TSoftObjectPtr<USoundBase>& SoundPtr, float Volume = 0.7f, float PitchMin = 0.92f, float PitchMax = 1.08f) const;
	void HandleHitImpact(AActor* HitActor, const FHitResult& HitResult, bool bHeavy);
	void HandleReceivedHit(const FAshenMeleeHitInfo& HitInfo, EAshenHitOutcome Outcome);
	void HandleCombatPhaseChanged(EAshenCombatPhase NewPhase, EAshenAttackVector AttackVector);
	void HandleSkillCameraImpulse(float PitchDeg, float RollDeg, float FOVImpulse);

	// --- EnhancedInput Callbacks ---
	void OnMove(const FInputActionValue& Value);
	void OnLook(const FInputActionValue& Value);
	void OnJumpPressed();
	void OnSprintStarted();
	void OnSprintCompleted();
	void OnAttackPressed();
	void OnAttackReleased();
	void OnBlockPressed();
	void OnBlockReleased();
	void OnPushPressed();
	void OnDodgePressed();
	void OnSkill1Pressed();
	void OnSkill1Released();
	void OnSkill2Pressed();
	void OnSkill2Released();
	void OnSkill3Pressed();
	void OnSkill3Released();
	void OnSkill4Pressed();
	void OnSkill4Released();
	void OnRespawnDuelPressed();
	void OnToggleSwordABPressed();
	void OnInspectWeaponPressed();
	void OnCycleSleevesPressed();
	void OnShrineInteractPressed();
	void OnShrineSwapLoadoutPressed();
	void OnShrineRerollSeedPressed();

	// --- Core Components ---
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<UCameraComponent> FirstPersonCamera;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Viewmodel")
	TObjectPtr<USceneComponent> ViewmodelRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Viewmodel")
	TObjectPtr<USkeletalMeshComponent> FirstPersonArmsMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Viewmodel")
	TObjectPtr<UStaticMeshComponent> WeaponMeshComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Viewmodel")
	TObjectPtr<UStaticMeshComponent> ShieldMeshComp;

	bool bUsingSkeletalArms = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GAS")
	TObjectPtr<UAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY()
	TObjectPtr<UAshenAttributeSet> AttributeSet;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat")
	TObjectPtr<UAshenCombatComponent> CombatComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Skills")
	TObjectPtr<UAshenSkillComponent> SkillComponent;

	// Stage 1 Greybox Skill Presentation Components (Sword-Tip Gathering Flame & Frost Aura Glow)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Skills|Visuals")
	TObjectPtr<UStaticMeshComponent> FireballGatherMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Skills|Visuals")
	TObjectPtr<UPointLightComponent> FireballGatherLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Skills|Visuals")
	TObjectPtr<UPointLightComponent> FrostAuraLight;

	// --- Movement Settings ---
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
	float WalkSpeed = 430.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
	float SprintSpeed = 660.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
	float BlockingWalkSpeed = 250.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	float BaseFOV = 92.f;

	// --- Movement Foley SFX ---
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio")
	TSoftObjectPtr<USoundBase> SFX_FootstepStone;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio")
	TSoftObjectPtr<USoundBase> SFX_DodgeWhoosh;

	// --- Programmatic EnhancedInput Assets ---
	UPROPERTY()
	TObjectPtr<UInputMappingContext> DefaultMappingContext;

	UPROPERTY()
	TObjectPtr<UInputAction> IA_Move;
	UPROPERTY()
	TObjectPtr<UInputAction> IA_Look;
	UPROPERTY()
	TObjectPtr<UInputAction> IA_Jump;
	UPROPERTY()
	TObjectPtr<UInputAction> IA_Sprint;
	UPROPERTY()
	TObjectPtr<UInputAction> IA_Attack;
	UPROPERTY()
	TObjectPtr<UInputAction> IA_Block;
	UPROPERTY()
	TObjectPtr<UInputAction> IA_Push;
	UPROPERTY()
	TObjectPtr<UInputAction> IA_Dodge;
	UPROPERTY()
	TObjectPtr<UInputAction> IA_Skill1;
	UPROPERTY()
	TObjectPtr<UInputAction> IA_Skill2;
	UPROPERTY()
	TObjectPtr<UInputAction> IA_Skill3;
	UPROPERTY()
	TObjectPtr<UInputAction> IA_Skill4;
	UPROPERTY()
	TObjectPtr<UInputAction> IA_RespawnDuel;
	UPROPERTY()
	TObjectPtr<UInputAction> IA_ToggleSwordAB;
	UPROPERTY()
	TObjectPtr<UInputAction> IA_InspectWeapon;
	UPROPERTY()
	TObjectPtr<UInputAction> IA_CycleSleeves;
	UPROPERTY()
	TObjectPtr<UInputAction> IA_ShrineInteract;
	UPROPERTY()
	TObjectPtr<UInputAction> IA_ShrineSwapLoadout;
	UPROPERTY()
	TObjectPtr<UInputAction> IA_ShrineRerollSeed;

	// --- C++ FP Procedural Kinesthetics Rig State ---
	bool bUseFormaTestSword = false;
	bool bIsSprinting = false;
	bool bWasGrounded = true;
	float LastAirborneVelZ = 0.f;

	FVector2D LastMoveInput = FVector2D::ZeroVector;
	FVector2D PendingLookDelta = FVector2D::ZeroVector;

	// Second-order spring-damper for weapon-weighted mouse sway
	FVector2D SwayPos = FVector2D::ZeroVector;
	FVector2D SwayVel = FVector2D::ZeroVector;

	// Breathing, stride bob & footstep cadence
	float BreathPhase = 0.f;
	float WalkBobPhase = 0.f;
	int32 LastFootstepHalfCycle = 0;

	// Strafe banking, sprint tuck, landing dip, shield bash punch & dodge feel
	float SmoothedStrafeBank = 0.f;
	float SprintTuckAlpha = 0.f;
	float LandingDipZ = 0.f;
	float LandingDipVelZ = 0.f;
	float AirborneLiftZ = 0.f;
	float BashPunchAlpha = 0.f;
	float DodgeBankRoll = 0.f;
	float DodgeFOVImpulse = 0.f;

	// --- Stage 2 Pillar 2: Modular FP Sleeves, Inspect, Living Fidget & Hit Rattle ---
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Viewmodel|Sleeves")
	EAshenFPSleeveStyle CurrentSleeveStyle = EAshenFPSleeveStyle::KnightPlate;

	bool bIsInspectingWeapon = false;
	float InspectRemainingSeconds = 0.f;
	bool bIsPlayingIdleFidget = false;
	float IdleFidgetRemainingSeconds = 0.f;
	float CalmIdleSeconds = 0.f;
	float NextIdleFidgetThreshold = 8.5f;
	float HitConfirmRattleAlpha = 0.f;

	// Camera recoil / torque kick
	float CameraPunchPitch = 0.f;
	float CameraPunchRoll = 0.f;
	float BlockBlendAlpha = 0.f;
	float SkillShieldBraceAlpha = 0.f;
	float SkillFirePointAlpha = 0.f;
	float FrostVisualTime = 0.f;
};
