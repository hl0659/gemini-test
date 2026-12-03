// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "AshenCombatComponent.h"
#include "GameFramework/Character.h"
#include "InputActionValue.h"
#include "AshenCharacter.generated.h"

class UAbilitySystemComponent;
class UAshenAttributeSet;
class UAshenCombatComponent;
class UCameraComponent;
class UInputAction;
class UInputMappingContext;
class USceneComponent;
class USkeletalMeshComponent;
class UStaticMeshComponent;

/**
 * First-Person Knight character with GAS AbilitySystemComponent, 10-Stat AttributeSet,
 * anti-clipping FP weapon/shield viewmodel, and EnhancedInput 4-Vector Melee Combat.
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
	bool IsUsingFormaSword() const { return bUseFormaTestSword; }

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

protected:
	void BuildDefaultInputBindings();
	void RefreshWeaponVisuals();
	void UpdateViewmodelPose(float DeltaTime);
	void HandleHitImpact(AActor* HitActor, const FHitResult& HitResult, bool bHeavy);
	void HandleReceivedHit(const FAshenMeleeHitInfo& HitInfo, EAshenHitOutcome Outcome);
	void HandleCombatPhaseChanged(EAshenCombatPhase NewPhase, EAshenAttackVector AttackVector);

	// --- EnhancedInput Callbacks ---
	void OnMove(const FInputActionValue& Value);
	void OnLook(const FInputActionValue& Value);
	void OnSprintStarted();
	void OnSprintCompleted();
	void OnSlashPressed();
	void OnSlashReleased();
	void OnThrustPressed();
	void OnOverheadPressed();
	void OnBlockPressed();
	void OnBlockReleased();
	void OnFeintPressed();
	void OnKickPressed();
	void OnDodgePressed();
	void OnRespawnDuelPressed();
	void OnToggleSwordABPressed();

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

	// --- Movement Settings ---
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
	float WalkSpeed = 420.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
	float SprintSpeed = 640.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
	float BlockingWalkSpeed = 240.f;

	// --- Programmatic EnhancedInput Assets (overrideable in Blueprint if desired) ---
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
	TObjectPtr<UInputAction> IA_Slash;
	UPROPERTY()
	TObjectPtr<UInputAction> IA_Thrust;
	UPROPERTY()
	TObjectPtr<UInputAction> IA_Overhead;
	UPROPERTY()
	TObjectPtr<UInputAction> IA_Block;
	UPROPERTY()
	TObjectPtr<UInputAction> IA_Feint;
	UPROPERTY()
	TObjectPtr<UInputAction> IA_Kick;
	UPROPERTY()
	TObjectPtr<UInputAction> IA_Dodge;
	UPROPERTY()
	TObjectPtr<UInputAction> IA_RespawnDuel;
	UPROPERTY()
	TObjectPtr<UInputAction> IA_ToggleSwordAB;

	// --- Viewmodel Procedural Feel State ---
	bool bUseFormaTestSword = false;
	FVector2D LastMoveInput = FVector2D::ZeroVector;
	FVector2D SmoothedLookSway = FVector2D::ZeroVector;
	float RecentMouseDeltaX = 0.f;
	float WalkBobPhase = 0.f;
	float CameraPunchPitch = 0.f;
	float CameraPunchRoll = 0.f;
	float BlockBlendAlpha = 0.f;
	bool bIsSprinting = false;
};
