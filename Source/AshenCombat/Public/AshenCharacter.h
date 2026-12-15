// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "AshenAnimInstance.h"
#include "AshenCombatComponent.h"
#include "AshenFirstPersonRigComponent.h"
#include "AshenInteractionComponent.h"
#include "AshenLootTypes.h"
#include "GameFramework/Character.h"
#include "InputActionValue.h"
#include "AshenCharacter.generated.h"

class AAshenEnemyCharacter;
class SAshenLootMenuWidget;
class UAbilitySystemComponent;
class UAnimSequence;
class UAshenAttributeSet;
class UAshenBladeTrailComponent;
class UAshenCombatComponent;
class UAshenEquipmentComponent;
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
enum class EAshenDungeonInputAction : uint8
{
	ShrineInteract,
	ShrineSwapLoadout,
	ShrineRerollSeed,
	QuickReset,
	GoblinPreview
};

DECLARE_MULTICAST_DELEGATE_OneParam(FAshenDungeonInputEvent, EAshenDungeonInputAction /*Action*/);

/** Client-local directional off-screen incoming-attack indicator (VT2-style screen-edge dimming pulse). */
struct ASHENCOMBAT_API FAshenOffScreenThreatIndicator
{
	FVector AttackerLocation = FVector::ZeroVector;
	double StartWorldTime = 0.0;
	float DurationSeconds = 0.70f;
};

/**
 * First-Person Knight character using a Split-Rig backed by John AshenSpire's
 * three-component UE 5.9 Mutable CO_Ashen_Hero_Base:
 *   - FirstPersonArmsMesh ("Arms1P"): owner-only camera-attached arms/sleeves/gauntlets/weapon
 *     rendered with UE 5.9 native EFirstPersonPrimitiveType::FirstPerson (dedicated 1P FOV & scale).
 *   - FirstPersonBodyMesh ("Body1P"): owner-only LeaderPose follower of GetMesh() cleanly clipped
 *     below collar/neck/shoulders/arms via SM_ClipHull_1PUpperBodyMask for look-down & 3P Kick.
 *   - GetMesh() ("Body"): canonical intact full 3P MetaHuman body (OwnerNoSee with bCastHiddenShadow
 *     for local 1P -> full armed shadow, zero HideBoneByName artifacts; fully visible to co-op
 *     teammates and external inspection cameras).
 */
UCLASS()
class ASHENCOMBAT_API AAshenCharacter : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

	friend class UAshenInteractionComponent;
	friend class UAshenFirstPersonRigComponent;

public:
	AAshenCharacter();

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override { return AbilitySystemComponent; }
	UAshenAttributeSet* GetAttributeSet() const { return AttributeSet; }
	UAshenCombatComponent* GetCombatComponent() const { return CombatComponent; }
	UAshenEquipmentComponent* GetEquipmentComponent() const { return EquipmentComponent; }
	UAshenInventoryComponent* GetInventoryComponent() const { return InventoryComponent; }
	UAshenSkillComponent* GetSkillComponent() const { return SkillComponent; }
	UCameraComponent* GetFirstPersonCamera() const { return FirstPersonCamera; }
	void PlaySkillAnim(UAnimSequence* AnimSeq, float TargetDuration);
	void RestoreVitalsForShrineRest();
	bool IsUsingFormaSword() const { return bUseFormaTestSword; }
	bool IsSprinting() const { return bIsSprinting; }

	/** Scripted input for the review hub's -ReviewDemo capture runs: the same handlers the bound input actions call. */
	void ApplyScriptedMoveInput(const FVector2D& Input);
	void SetScriptedSprintHeld(bool bHeld);
	void ScriptedDodge(const FVector2D& Input);

	UFUNCTION(BlueprintCallable, Category = "Viewmodel|LifeInHands")
	bool TriggerWeaponInspect();

	void CancelInspectOrFidget(float BlendOutTime = 0.10f);
	bool IsInspectingWeapon() const { return bIsInspectingWeapon; }
	bool IsPlayingIdleFidget() const { return bIsPlayingIdleFidget; }

	// --- Split-Rig First-Person Arms + Canonical 3P Full Body (John AshenSpire) ---
	void UnsheatheWeaponForCombat();

	USkeletalMeshComponent* GetFirstPersonArmsMesh() const { return FirstPersonArmsMesh; }
	USkeletalMeshComponent* GetFirstPersonBodyMesh() const { return FirstPersonBodyMesh; }
	USceneComponent* GetFirstPersonArmsPivot() const { return Arms1PRigPivot; }
	UStaticMeshComponent* GetFirstPersonWeaponMeshComp() const { return FirstPersonWeaponMeshComp; }
	USkeletalMeshComponent* GetFullBodyHeadMeshComp() const { return FullBodyHeadMeshComp; }
	UStaticMeshComponent* GetWeaponMeshComp() const { return WeaponMeshComp; }
	UAshenBladeTrailComponent* GetFirstPersonBladeTrail() const { return FirstPersonBladeTrail; }

	/** True when possessed by a local PlayerController (false for remote co-op proxies and unpossessed pawns). */
	bool IsLocallyOwnedCharacter() const;
	/** True when viewed through this character's own local 1P camera (false for remote co-op players or external cameras). */
	bool IsLocalFirstPersonViewer() const;

	/** Computes grounded body turn rate (deg/sec) scaled by GAS Agility (Level 1 AGI=10 -> ~200 deg/s). */
	UFUNCTION(BlueprintPure, Category = "Movement|TurnWeight")
	float ComputeAgilityTurnRateDegPerSec() const;

	float GetBodyRootYawOffset() const { return BodyRootYawOffset; }
	bool IsTurningInPlace() const { return bTurningInPlace; }

	/** Runtime override for 1P guard height offset (cm) used by preset inspection / QA without mutating WeaponDataAsset. */
	void Set1PGuardHeightOverrideCm(float InOffsetCm) { FirstPersonRig->Set1PGuardHeightOverrideCm(InOffsetCm); }
	void Clear1PGuardHeightOverride() { FirstPersonRig->Clear1PGuardHeightOverride(); }
	/** Local-viewer-only 1P camera pitch dip target (deg, positive = look down) synced to Anim1P_Kick progress. */
	float ComputeKickCameraPitchDipDeg() const { return FirstPersonRig->ComputeKickCameraPitchDipDeg(); }
	UAshenFirstPersonRigComponent* GetFirstPersonRigComponent() const { return FirstPersonRig; }
	/** Server-safe deterministic 1P camera base world location (CapsuleTransform * FirstPersonCameraBaseCm). */
	FVector GetFirstPersonCameraBaseWorldLocation() const;

	/** Broadcast when player triggers Shrine/Dungeon actions (X Interact/Bank, V Swap Loadout, N Reroll Seed, G Reset). */
	FAshenDungeonInputEvent OnDungeonInputAction;

	/** Server -> targeted-player-only unreliable RPC: triggers VT2-style directional edge vignette + subtle cue. */
	UFUNCTION(Client, Unreliable)
	void ClientNotifyOffScreenThreat(FVector_NetQuantize AttackerLocation, float WarningDurationSec = 0.70f);
	const TArray<FAshenOffScreenThreatIndicator>& GetActiveOffScreenThreats() const { return ActiveOffScreenThreats; }
	void PruneExpiredOffScreenThreats(double NowSeconds);

	/** A3 Branch 2: Physical weapon pickups, Skyrim-style corpse loot menu ([X]), and [C] currency quick-loot. */
	UAshenInteractionComponent* GetInteractionComponent() const { return InteractionComponent; }
	AAshenDroppedWeaponPickup* GetFocusedWeaponPickup() const { return InteractionComponent->GetFocusedWeaponPickup(); }
	AAshenEnemyCharacter* GetFocusedLootCorpse() const { return InteractionComponent->GetFocusedLootCorpse(); }
	AAshenEnemyCharacter* GetActiveLootCorpse() const { return InteractionComponent->GetActiveLootCorpse(); }
	bool IsLootMenuOpen() const { return InteractionComponent->IsLootMenuOpen(); }
	bool OpenCorpseLootMenu(AAshenEnemyCharacter* Corpse) { return InteractionComponent->OpenCorpseLootMenu(Corpse); }
	void CloseCorpseLootMenu() { InteractionComponent->CloseCorpseLootMenu(); }
	void UpdateLootAndPickupFocus() { InteractionComponent->UpdateLootAndPickupFocus(); }
	const FString& GetLastLootToastText() const { return InteractionComponent->GetLastLootToastText(); }
	float GetLastLootToastAge() const { return InteractionComponent->GetLastLootToastAge(); }

	UFUNCTION(Server, Reliable)
	void ServerTryPickupDroppedWeapon(AAshenDroppedWeaponPickup* Pickup);
	UFUNCTION(Server, Reliable)
	void ServerTakeCorpseLootItem(AAshenEnemyCharacter* Corpse, int32 EntryId);
	UFUNCTION(Server, Reliable)
	void ServerTakeAllCorpseLoot(AAshenEnemyCharacter* Corpse);
	UFUNCTION(Server, Reliable)
	void ServerQuickLootCorpseCurrencies(AAshenEnemyCharacter* Corpse);
	UFUNCTION(Server, Reliable)
	void ServerNotifyCorpseLootMenuState(AAshenEnemyCharacter* Corpse, bool bOpened);
	UFUNCTION(Client, Unreliable)
	void ClientNotifyLootToast(const FString& ToastText);

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaTime) override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void UnPossessed() override;
	virtual void OnRep_Controller() override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void CalcCamera(float DeltaTime, struct FMinimalViewInfo& OutResult) override;

protected:
	void BuildDefaultInputBindings();
	void ConfigurePlayerWeapon();
	void RefreshWeaponVisuals();
	// First-person rig logic lives in UAshenFirstPersonRigComponent; thin forwarders keep existing call sites unchanged.
	void SetupCanonicalFullBodyMesh() { FirstPersonRig->SetupCanonicalFullBodyMesh(); }
	void SyncArms1PEquipmentBinding() { FirstPersonRig->SyncArms1PEquipmentBinding(); }
	void UpdateFirstPersonBodyState(float DeltaTime, bool bForceImmediate = false) { FirstPersonRig->UpdateFirstPersonBodyState(DeltaTime, bForceImmediate); }
	void UpdateCameraAndFootsteps(float DeltaTime) { FirstPersonRig->UpdateCameraAndFootsteps(DeltaTime); }
	bool PlayCompatibleAnimOnMesh(USkeletalMeshComponent* TargetMesh, UAnimSequence* AnimSeq, float BlendIn, float BlendOut, bool bLoop, float PlayRate) const
	{
		return FirstPersonRig->PlayCompatibleAnimOnMesh(TargetMesh, AnimSeq, BlendIn, BlendOut, bLoop, PlayRate);
	}
	bool PlayCompatibleBodyAnim(UAnimSequence* AnimSeq, float BlendIn, float BlendOut, bool bLoop, float PlayRate) const
	{
		return FirstPersonRig->PlayCompatibleBodyAnim(AnimSeq, BlendIn, BlendOut, bLoop, PlayRate);
	}
	bool PlayCompatibleFirstPersonArmsAnim(UAnimSequence* AnimSeq, float BlendIn, float BlendOut, bool bLoop, float PlayRate) const
	{
		return FirstPersonRig->PlayCompatibleFirstPersonArmsAnim(AnimSeq, BlendIn, BlendOut, bLoop, PlayRate);
	}
	/** Plays one take from Set (random, no immediate repeat) at the capsule (inside the non-spatialized radius, so it stays centred on the
	 *  1P listener) through UAshenAudioSubsystem with telemetry Label. A missing asset logs an error (Rule 6). */
	void PlayMovementSFX(const TArray<TSoftObjectPtr<USoundBase>>& Set, int32& LastIndex, float Volume, float PitchMin, float PitchMax, const TCHAR* Label);
	/** Player.Foley.Heavy (dodge, hard landing): gain 0.55, at most one per 1.0 s. */
	void PlayHeavyFoley();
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
	void OnQuickLootPressed();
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
	void OnShrineInteractPressed();
	void OnShrineSwapLoadoutPressed();
	void OnShrineRerollSeedPressed();
	void OnGoblinPreviewPressed();
	void OnCycleChestABPressed();
	void OnToggleFullArmorPressed();
	void OnToggleSheatheWeaponPressed();

	// --- Core Components ---
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<UCameraComponent> FirstPersonCamera;

	/** Camera-attached procedural sway/bob/dip pivot carrying the Split-Rig FirstPersonArmsMesh. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Character|FirstPerson")
	TObjectPtr<USceneComponent> Arms1PRigPivot;

	TArray<FAshenOffScreenThreatIndicator> ActiveOffScreenThreats;

	/** Owner-only Split-Rig 1P arms + sleeves/gauntlets/hands driven by Mutable "Arms1P" & EFirstPersonPrimitiveType::FirstPerson. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Character|FirstPerson")
	TObjectPtr<USkeletalMeshComponent> FirstPersonArmsMesh;

	/** Owner-only Split-Rig 1P lower body + clipped torso driven by Mutable "Body1P" (LeaderPose follower of GetMesh(); zero collar/shoulder artifacts). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Character|FirstPerson")
	TObjectPtr<USkeletalMeshComponent> FirstPersonBodyMesh;

	/** Owner-only Split-Rig 1P weapon mesh attached to FirstPersonArmsMesh's weapon_r_socket (EFirstPersonPrimitiveType::FirstPerson). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Character|FirstPerson")
	TObjectPtr<UStaticMeshComponent> FirstPersonWeaponMeshComp;

	/** Owner-only 1P blade swing trail (UProceduralMeshComponent with FirstPerson primitive type for zero FOV/scale drift). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Character|FirstPerson")
	TObjectPtr<UAshenBladeTrailComponent> FirstPersonBladeTrail;

	/** Remote/3P world-space blade swing trail attached to GetMesh() (OwnerNoSee in local 1P). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Character|ThirdPerson")
	TObjectPtr<UAshenBladeTrailComponent> ThirdPersonBladeTrail;

	/** Synchronized MetaHuman Head mesh (head bone hidden when FirstPersonCamera is active; unhidden for external cameras). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Character")
	TObjectPtr<USkeletalMeshComponent> FullBodyHeadMeshComp;

	/** 3P/world weapon mesh attached to GetMesh() weapon_r_socket (OwnerNoSee in local 1P; visible to co-op, shadows, and external cameras). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Character")
	TObjectPtr<UStaticMeshComponent> WeaponMeshComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GAS")
	TObjectPtr<UAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY()
	TObjectPtr<UAshenAttributeSet> AttributeSet;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat")
	TObjectPtr<UAshenCombatComponent> CombatComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Skills")
	TObjectPtr<UAshenSkillComponent> SkillComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Equipment")
	TObjectPtr<UAshenEquipmentComponent> EquipmentComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Inventory")
	TObjectPtr<UAshenInventoryComponent> InventoryComponent;

	/** Split-Rig 1P / look-down / turn-in-place / procedural camera & pivot kinesthetics logic (subobjects above stay on this pawn). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Character|FirstPerson")
	TObjectPtr<UAshenFirstPersonRigComponent> FirstPersonRig;

	/** Pickup/corpse-loot focus, Skyrim-style Slate loot menu and server loot execution (RPCs stay declared on this pawn). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Interaction")
	TObjectPtr<UAshenInteractionComponent> InteractionComponent;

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

	/** UE 5.9 native 1P FOV (deg) applied to FirstPersonArmsMesh & FirstPersonWeaponMeshComp for crisp VT2 framing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|FirstPerson")
	float FirstPersonArmsFOV = 84.f;

	/** UE 5.9 native 1P depth scale keeping FirstPerson arms/sword inside the 39 cm capsule so blades never clip dungeon walls. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|FirstPerson")
	float FirstPersonArmsDepthScale = 0.45f;

	/** Canonical camera-to-floor local offset (cm) placing John's SK_Ashen_MetaHuman Arms1P rig at eye level on Arms1PRigPivot (calibrated for Exouch 1P set). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|FirstPerson")
	FVector FirstPersonArmsBaseOffsetCm = FVector(-9.f, 0.f, -163.f);

	/** Fixed 1P camera spot on the capsule (cm), used when looking level or up. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	FVector FirstPersonCameraBaseCm = FVector(10.f, 0.f, 82.f);

	/** Look-down eye blend: below this downward pitch (deg) the local 1P camera glides forward past the chest/collar
	 *  rim so looking down shows the gambeson, belt, scabbard, and boots rather than the hollow inside of the collar. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	float LookDownStartPitchDeg = 22.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	float LookDownFullPitchDeg = 58.f;

	/** Eye point = head bone + this offset in control-yaw space (forward, right, up), cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	FVector LookDownEyeOffsetCm = FVector(28.f, 0.f, 2.f);

	/** Minimum downward view pitch (deg) applied to local PlayerCameraManager so Body1P's open chest cut rim stays strictly off-screen. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	float LookDownMinPitchDeg = -80.f;

	// --- Movement Foley SFX ---
	// Armored boots on stone (walk / run by speed) and armor foley layered on move start/stop (Move) and landing/dodge (Heavy).
	// Tychus's ElevenLabs takes, Config/Audio/ElevenLabsCues.json. Steps fire at the 1P stride-bob foot-strike trough (UAshenFirstPersonRigComponent).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio")
	TArray<TSoftObjectPtr<USoundBase>> SFX_FootstepWalk;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio")
	TArray<TSoftObjectPtr<USoundBase>> SFX_FootstepRun;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio")
	TArray<TSoftObjectPtr<USoundBase>> SFX_ArmorFoleyMove;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio")
	TArray<TSoftObjectPtr<USoundBase>> SFX_ArmorFoleyHeavy;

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
	TObjectPtr<UInputAction> IA_QuickLoot;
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
	TObjectPtr<UInputAction> IA_ShrineInteract;
	UPROPERTY()
	TObjectPtr<UInputAction> IA_ShrineSwapLoadout;
	UPROPERTY()
	TObjectPtr<UInputAction> IA_ShrineRerollSeed;
	UPROPERTY()
	TObjectPtr<UInputAction> IA_GoblinPreview;
	UPROPERTY()
	TObjectPtr<UInputAction> IA_CycleChestAB;
	UPROPERTY()
	TObjectPtr<UInputAction> IA_ToggleFullArmor;
	UPROPERTY()
	TObjectPtr<UInputAction> IA_ToggleSheatheWeapon;

	// --- Unified First-Person Full-Body State ---
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character")
	bool bBareBodyTestMode = false;

	bool bHasFullBodyMesh = false;
	bool bUsingSplitBodyHead = false;
	bool bAppliedLocal1PViewPitchMin = false;
	float SavedNon1PViewPitchMin = -89.9f;
	EVisibilityBasedAnimTickOption SavedBodyAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPose;
	bool bSavedBodyAnimTickOption = false;
	FVector SmoothedFirstPersonCameraCm = FVector(10.f, 0.f, 82.f);
	UPROPERTY()
	TObjectPtr<UAnimSequence> FullBodyIdleAnim;
	UPROPERTY()
	TObjectPtr<UAnimSequence> FullBodyArmedIdleAnim;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> Cached1PGuardIdleAnim;
	TWeakObjectPtr<const UWeaponDataAsset> Cached1PGuardWeapon;
	bool bLoggedMissing1PGuardIdle = false;
	UPROPERTY()
	TObjectPtr<UAnimSequence> FullBodyWalkAnim;
	UPROPERTY()
	TObjectPtr<UAnimSequence> FullBodyTurnLeftAnim;
	UPROPERTY()
	TObjectPtr<UAnimSequence> FullBodyTurnRightAnim;
	UPROPERTY()
	FAshenDirectionalLocomotionSet FullBodyLocomotionSet;

	// --- Agility-Scaled Grounded Turning & 1P Turn-In-Place Footwork ---
	float BodyRootYawOffset = 0.f;
	bool bHas1PGuardHeightOverride = false;
	float Override1PGuardHeightCm = 0.f;
	float PrevActorYawForTurn = 0.f;
	bool bHasPrevActorYaw = false;
	bool bTurningInPlace = false;
	int32 ActiveTurnInPlaceDir = 0; // -1 = Left, +1 = Right, 0 = None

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
	int32 LastFootstepSfxIndex = INDEX_NONE;
	int32 LastArmorMoveSfxIndex = INDEX_NONE;
	int32 LastArmorHeavySfxIndex = INDEX_NONE;
	bool bFoleyWasMoving = false;
	float FoleyMoveCooldown = 0.f;
	float FoleyMovingTimeSec = 0.f;     // how long the current move input has been held (MoveStop needs >= 1.5 s)
	bool bFoleyStartPending = false;    // a move started; MoveStart fires once it is brisk (sprint or above walk speed)
	float FoleyHeavyCooldown = 0.f;     // Player.Foley.Heavy limiter (dodge + hard landing)
	FRandomStream MovementSfxStream;

	// Strafe banking, sprint tuck, landing dip, push punch & dodge feel
	float SmoothedStrafeBank = 0.f;
	float SprintTuckAlpha = 0.f;
	float LandingDipZ = 0.f;
	float LandingDipVelZ = 0.f;
	float AirborneLiftZ = 0.f;
	float BashPunchAlpha = 0.f;
	float DodgeBankRoll = 0.f;
	float DodgeFOVImpulse = 0.f;

	// --- Inspect, Living Fidget & Hit Rattle ---
	bool bIsInspectingWeapon = false;
	float InspectRemainingSeconds = 0.f;
	bool bIsPlayingIdleFidget = false;
	float IdleFidgetRemainingSeconds = 0.f;
	float CalmIdleSeconds = 0.f;
	float NextIdleFidgetThreshold = 8.5f;
	float HitConfirmRattleAlpha = 0.f;

	// Camera recoil / torque kick & data-driven per-node combat feel (local-viewer-only in CalcCamera)
	float CameraPunchPitch = 0.f;
	float CameraPunchRoll = 0.f;
	float CombatCameraFOVImpulse = 0.f;
	float CombatCameraLungeImpulseCm = 0.f;
	float SmoothedCombatCamPitchDeg = 0.f;
	float SmoothedCombatCamRollDeg = 0.f;
	float SmoothedCombatCamLungeCm = 0.f;
	float SmoothedCombatCamFOVDeg = 0.f;
	/** Local-only 1P camera pitch dip (degrees downward) during A_John_1P_Kick so the boot rises into lower-center view. */
	UPROPERTY(EditDefaultsOnly, Category = "Camera|Combat")
	float KickCameraPitchDipDeg = 7.5f;
	/** Smoothed active dip (deg) so an interrupted Kick eases back to 0 smoothly instead of snapping in one frame. */
	float SmoothedKickCameraPitchDipDeg = 0.f;

	float BlockBlendAlpha = 0.f;
	/** S2 (Hayden 2026-12-07): eases all passive 1P pivot offsets (sway/bob/breath/dip/bank) to 0 over ~40ms during Active swings. */
	float ActivePivotMotionScale = 1.f;
	/** Local-viewer-only 1P swing framing clearance (keeps Arms1P shoulder cuff out of camera lens on L2/H2 and raises H1 into VT2 sightline; 0 at Idle/Block/L1/L3). */
	FVector SmoothedSwingFramingOffsetCm = FVector::ZeroVector;
	bool bAlternateBlockHitReact = false;
	float SkillFirePointAlpha = 0.f;
	float FrostVisualTime = 0.f;

};
