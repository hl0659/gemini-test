// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "WeaponDataAsset.generated.h"

class UAnimSequence;
class UNiagaraSystem;
class USoundBase;
class UStaticMesh;

UENUM(BlueprintType)
enum class EAshenAttackVector : uint8
{
	None       UMETA(DisplayName = "None"),
	SlashLeft  UMETA(DisplayName = "Slash Left"),
	SlashRight UMETA(DisplayName = "Slash Right"),
	Thrust     UMETA(DisplayName = "Thrust"),
	Overhead   UMETA(DisplayName = "Overhead"),
	Kick       UMETA(DisplayName = "Kick"),
	Push       UMETA(DisplayName = "Push"),
	DashAttack UMETA(DisplayName = "Dash Attack")
};

USTRUCT(BlueprintType)
struct ASHENCOMBAT_API FAshenAttackProfile
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing")
	float WindupTime = 0.28f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing")
	float ActiveTime = 0.16f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing")
	float RecoveryTime = 0.34f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cost")
	float StaminaCost = 18.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Damage")
	float BaseDamage = 32.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Damage")
	float PostureDamage = 24.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Feel")
	float HitstopSeconds = 0.055f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reach")
	float ReachCm = 155.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reach")
	float SweepRadiusCm = 24.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heavy")
	float HeavyDamageMultiplier = 1.55f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heavy")
	float HeavyPostureMultiplier = 1.75f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Feel")
	float ForwardLungeImpulse = 160.f;

	/** Optional knockback shove impulse (0 = legacy default 145 light / 260 heavy). Applied only to Kick (not Push). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Feel")
	float StaggerImpulse = 0.f;

	/** Additional shove impulse per point of attacker Strength above 10 (Kick only). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Feel")
	float StaggerImpulsePerStrength = 0.f;

	/** True when this legacy profile (e.g. Kick) can trigger STR-scaled knockdown ragdoll (docs/DECISIONS.md). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knockdown")
	bool bCanKnockdownRagdoll = false;

	/** Base knockdown force at Strength 10 (compared against target EffectiveThreshold in CanBeKnockedDownBy). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knockdown")
	float BaseKnockdownForce = 0.f;

	/** Additional knockdown force per point of attacker Strength above 10. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Knockdown")
	float KnockdownForcePerStrength = 0.f;
};

UENUM(BlueprintType)
enum class EAshenSwingPhase : uint8
{
	Windup   UMETA(DisplayName = "Windup"),
	Active   UMETA(DisplayName = "Active"),
	Recovery UMETA(DisplayName = "Recovery")
};

/**
 * One camera-space keyframe along a 1P weapon swing recipe (`FAshen1PSwingPath`).
 * Coordinates use UE camera space (+X forward, +Y right, +Z up) in cm, matching `FAshen1PGuardPose`.
 */
USTRUCT(BlueprintType)
struct ASHENCOMBAT_API FAshen1PSwingKey
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FirstPerson|SwingPath")
	EAshenSwingPhase Phase = EAshenSwingPhase::Windup;

	/** Normalized progress [0..1] within Phase so retiming Windup/Active/Recovery keeps keys aligned to impact. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FirstPerson|SwingPath", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Alpha = 0.f;

	/** Camera-space hand_r target (cm: +X forward, +Y right, +Z up). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FirstPerson|SwingPath")
	FVector HandCam = FVector(34.f, 24.f, -22.f);

	/** Camera-space right elbow pole hint (cm) to keep elbow bend natural across wide swings. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FirstPerson|SwingPath")
	FVector ElbowPoleCam = FVector(-6.f, 42.f, -34.f);

	/** Desired weapon_r_socket blade (+Z tip) direction in camera space. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FirstPerson|SwingPath")
	FVector BladeUpCam = FVector(-0.04f, 0.14f, 0.99f);

	/** Desired weapon_r_socket cutting-edge (+X) direction in camera space. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FirstPerson|SwingPath")
	FVector BladeEdgeCam = FVector(0.89f, -0.42f, 0.16f);
};

/** Evaluated sample from `FAshen1PSwingPath::Sample` in UE camera space. */
struct ASHENCOMBAT_API FAshen1PSwingSample
{
	FVector HandCam = FVector::ZeroVector;
	FVector ElbowPoleCam = FVector::ZeroVector;
	FQuat WeaponCamRot = FQuat::Identity;
	FVector BladeUpCam = FVector::UpVector;
	FVector BladeEdgeCam = FVector::ForwardVector;
};

/**
 * Data-driven camera-space 1P sword swing recipe evaluated via centripetal Catmull-Rom + shortest-arc Slerp.
 * Drives both the local-viewer 1P arm IK (T1) and the server-safe Active hit sweep ray (T2).
 */
USTRUCT(BlueprintType)
struct ASHENCOMBAT_API FAshen1PSwingPath
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FirstPerson|SwingPath")
	bool bEnabled = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FirstPerson|SwingPath")
	TArray<FAshen1PSwingKey> Keys;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FirstPerson|SwingPath", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float PosWeight = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FirstPerson|SwingPath", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float RotWeight = 1.f;

	/** Per-phase power easing (>1 eases in slowly, <1 whips fast early). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FirstPerson|SwingPath", meta = (ClampMin = "0.1", ClampMax = "4.0"))
	float WindupEase = 1.35f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FirstPerson|SwingPath", meta = (ClampMin = "0.1", ClampMax = "4.0"))
	float ActiveEase = 0.80f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FirstPerson|SwingPath", meta = (ClampMin = "0.1", ClampMax = "4.0"))
	float RecoveryEase = 1.45f;

	/** Fraction of Windup over which right-arm IK ramps in from 0 -> 1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FirstPerson|SwingPath", meta = (ClampMin = "0.0", ClampMax = "0.5"))
	float EntryBlendAlpha = 0.14f;

	/** Fraction of Recovery after which right-arm IK ramps back out 1 -> 0. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FirstPerson|SwingPath", meta = (ClampMin = "0.5", ClampMax = "1.0"))
	float ExitBlendAlpha = 0.84f;

	/** Maps (Phase, PhaseAlpha) onto continuous timeline [0..3] with per-phase easing. */
	float EvalTimelineT(EAshenSwingPhase Phase, float PhaseAlpha) const;

	/** Smooth [0..1] entry/exit blend envelope so transitions to/from GuardIdle have zero pop. */
	float ComputeBlendFactor(EAshenSwingPhase Phase, float PhaseAlpha) const;

	/** Evaluates centripetal Catmull-Rom HandCam/ElbowPoleCam + shortest-arc Slerp weapon rotation. Returns false if Keys is empty. */
	bool Sample(EAshenSwingPhase Phase, float PhaseAlpha, FAshen1PSwingSample& OutSample) const;

	/**
	 * Finds the Active-phase normalized alpha [0..1] where blade-tip speed in camera space peaks.
	 * Returns 0.25f if the path is disabled or has fewer than 2 keys.
	 */
	float ComputePeakTipSpeedActiveAlpha(float BladeLengthCm = 76.f) const;
};

/**
 * Reusable per-attack 1P combat camera feel profile ("special sauce") authored per combo node on any UWeaponDataAsset.
 * Local-viewer-only additive motion in CalcCamera (windup anticipation -> active whip/lunge/FOV release -> hit-confirm kick).
 * Strictly zeroed at Idle and for remote co-op / external cameras.
 */
USTRUCT(BlueprintType)
struct ASHENCOMBAT_API FAshenComboCameraFeel
{
	GENERATED_BODY()

	/** Windup pitch anticipation in degrees (e.g., +2.8 deg glance up on L3 Overhead). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CameraFeel")
	float WindupPitchDeg = 0.f;

	/** Windup counter-roll anticipation in degrees (+ leans right, - leans left before whipping across). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CameraFeel")
	float WindupRollDeg = 0.f;

	/** Subtle FOV pull during windup/charge (negative tightens focus before explosive release). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CameraFeel")
	float WindupFOVDelta = 0.f;

	/** Active swing pitch impulse in degrees (negative = crisp downward cleave punch). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CameraFeel")
	float ActivePitchDeg = -0.6f;

	/** Active swing roll impulse in degrees (whips camera subtly into slash direction). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CameraFeel")
	float ActiveRollDeg = 0.f;

	/** Brief additive FOV kick on Active release (positive = speed/weight snap). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CameraFeel")
	float ActiveFOVImpulse = 0.8f;

	/** Brief local-only forward camera body-commitment lunge (cm) during Active. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CameraFeel")
	float ActiveLungeCm = 1.0f;

	/** Clean melee hit-confirm downward pitch kick (degrees, negative = impact thump). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CameraFeel")
	float HitConfirmPitchDeg = -1.6f;

	/** Clean melee hit-confirm max roll rattle amplitude (degrees). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CameraFeel")
	float HitConfirmRollDeg = 1.2f;

	/** Optional local-viewer-only 1P Arms1PRigPivot camera-space framing clearance (cm: +X fwd, +Y right, +Z up) during Windup/Active. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CameraFeel")
	FVector Arms1PFramingOffsetCm = FVector::ZeroVector;

	/** When true, holds Arms1PFramingOffsetCm across Active and eases out in Recovery (e.g. wide horizontal sweeps); otherwise eases out across Active. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CameraFeel")
	bool bHoldArms1PFramingThroughActive = false;
};

/**
 * Single node in a weapon's Vermintide-style Branching Combo Graph.
 * NextLightNodeId / NextHeavyNodeId define order-independent transition edges by FName NodeId;
 * NAME_None intentionally resets back to the weapon's neutral Light/Heavy opener.
 */
USTRUCT(BlueprintType)
struct ASHENCOMBAT_API FAshenComboNode
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	FName NodeId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	FString DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	bool bIsHeavyNode = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Motion")
	EAshenAttackVector SwingVector = EAshenAttackVector::SlashRight;

	/** Optional AnimSequence override for this node (falls back to SwingVector weapon anim if unset). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation")
	TSoftObjectPtr<UAnimSequence> AnimOverride;

	/** Optional local-viewer-only 1P Arms1P AnimSequence override for this combo node (Exouch 1P sword set). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation|FirstPerson")
	TSoftObjectPtr<UAnimSequence> AnimOverride1P;

	/** Next node ID on LMB Tap (NAME_None resets to DefaultLightNodeId). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Graph")
	FName NextLightNodeId = NAME_None;

	/** Next node ID on LMB Hold (NAME_None resets to DefaultHeavyNodeId). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Graph")
	FName NextHeavyNodeId = NAME_None;

	// --- Timing & Cadence ---
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing")
	float WindupTime = 0.22f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing")
	float ActiveTime = 0.16f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing")
	float RecoveryTime = 0.26f;

	/** Fraction of Recovery after which a queued follow-up node chains smoothly. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing")
	float ChainCancelFraction = 0.42f;

	// --- Cost, Damage, Cleave & Stagger ---
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cost")
	float StaminaCost = 10.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Damage")
	float BaseDamage = 28.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Damage")
	float PostureDamage = 22.f;

	/** Multi-target cleave limit per swing (1 = single-target stab, 3-5 = cleave, 8+ = push). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Damage")
	int32 MaxCleaveTargets = 3;

	/** Armor-pierce effectiveness (0.5 = light slash, 1.35+ = heavy armor-piercing stab). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Damage")
	float ArmorPierceRatio = 0.65f;

	/** Directional knockback / stagger force applied on hit. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Damage")
	float StaggerImpulse = 160.f;

	/** True for Push moves that bash a held guard open. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Damage")
	bool bBreaksGuard = false;

	// --- Reach & Tactile Feel ---
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reach")
	float ReachCm = 165.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reach")
	float SweepRadiusCm = 28.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Feel")
	float HitstopSeconds = 0.048f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Feel")
	float ForwardLungeImpulse = 145.f;

	/** Scales procedural FP camera torque & sway weight for this attack node. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Feel")
	float ProceduralWeightScale = 1.0f;

	/** Clip time (seconds) at which a held heavy attack freezes at peak Windup apex. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing")
	float HeavyApexHoldSeconds = 0.30f;

	/** Lead time (seconds) before peak blade-tip speed when this node's swing whoosh SFX fires (0 = exact peak). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio")
	float SwingSfxLeadSeconds = 0.035f;

	/** Scale multiplier for the VT2-style blade swing trail ribbon during Active (0 = disabled, e.g. Push). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VFX")
	float TrailWidthScale = 1.0f;

	/** Per-node 1P combat camera anticipation, whip/roll, FOV kick, lunge, and hit-confirm feel (reusable across all weapons). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CameraFeel")
	FAshenComboCameraFeel CameraFeel;

	/** Optional data-driven 1P camera-space swing recipe (T1 visuals + T2 unified server-safe hit sweep). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FirstPerson|SwingPath")
	FAshen1PSwingPath SwingPath;
};

/**
 * Data-driven local-viewer-only 1P camera-space guard framing for full-body characters.
 * Keeps third-person / co-op observers on the untouched 3P mocap pose while positioning
 * the weapon and the free off-hand cleanly in the local player's first-person viewport.
 */
USTRUCT(BlueprintType)
struct ASHENCOMBAT_API FAshen1PGuardPose
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FirstPerson")
	bool bEnable1PViewLayer = true;

	/** Camera-space (+X forward, +Y right, +Z up) hand_r guard target at Idle (VT2: gauntlet in bottom-right corner ~(0.88,0.88) screen, crossguard ~(0.9,0.65)). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FirstPerson|Targets")
	FVector RightHandIdleTargetCm = FVector(34.f, 24.f, -15.f);

	/** Camera-space hand_l guard target at Idle (free off-hand, loose fist near the chest). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FirstPerson|Targets")
	FVector LeftHandIdleTargetCm = FVector(32.f, -45.f, -23.f);

	/** Camera-space hand_r target while holding Block. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FirstPerson|Targets")
	FVector RightHandBlockTargetCm = FVector(38.f, 32.f, -16.f);

	/** Camera-space hand_l target while holding Block. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FirstPerson|Targets")
	FVector LeftHandBlockTargetCm = FVector(40.f, -16.f, -24.f);

	/** Camera-space elbow pole hints so IK bends naturally down & outward. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FirstPerson|Targets")
	FVector RightElbowPoleCamCm = FVector(5.f, 22.f, -60.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FirstPerson|Targets")
	FVector LeftElbowPoleCamCm = FVector(2.f, -60.f, -50.f);

	/** Desired weapon_r_socket blade (+Z) and cutting-edge (+X) directions in camera space (VT2: flat + crossguard face the camera, back of fist toward camera, forearm from lower-left, blade top leans OUT and exits the right edge). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FirstPerson|Orientation")
	FVector RightBladeUpCam = FVector(-0.05f, 0.20f, 0.98f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FirstPerson|Orientation")
	FVector RightBladeEdgeCam = FVector(0.45f, 0.88f, -0.16f);

	/** Clamped upper-spine pitch follow toward camera pitch (degrees). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FirstPerson|Weights")
	float MaxSpinePitchDeg = 16.f;

	/** Per-phase 1P view-layer position blend weights [0..1]. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FirstPerson|Weights")
	float IdleWeight = 0.96f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FirstPerson|Weights")
	float BlockWeight = 0.96f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FirstPerson|Weights")
	float WindupWeight = 0.55f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FirstPerson|Weights")
	float ActiveWeight = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FirstPerson|Weights")
	float RecoveryWeight = 0.72f;

	/** Single vertical offset (cm) to shift guard height up/down cleanly without editing each vector. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FirstPerson|Targets")
	float GuardHeightOffsetCm = 0.f;
};

/**
 * Per-weapon Branching Combo Graph, animations, functional foley SFX, and viewmodel meshes.
 * Defaults follow the Vermintide 2 one-handed Sword moveset (Hayden 2026-12-06):
 *   Light Chain : L1 (Diag Slash) -> L2 (Diag Slash) -> L3 (Horiz Sweep) -> L1
 *   Heavy Chain : H1 (Heavy Sweep) -> H2 (Armor-Pierce Stab) -> H3 (Heavy Sweep) -> -1 (Reset to H1)
 *   Mixups      : L1 -> H2 -> L3 | L2 -> H3 | Push (shove from the sword guard) -> Push-Attack (Stab) -> L3 or H3
 */
UCLASS(BlueprintType)
class ASHENCOMBAT_API UWeaponDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UWeaponDataAsset();

	static const TCHAR* DefaultArmingSwordAssetPath;

	virtual FPrimaryAssetId GetPrimaryAssetId() const override;

	/** Fail-closed editor/test validator: verifies every configured mesh, 3P/1P anim, SFX, VFX, and ComboNode soft ref resolves. */
	bool ValidateAssetReferences(TArray<FString>& OutErrors) const;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	FText WeaponDisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visuals")
	TSoftObjectPtr<UStaticMesh> WeaponMesh;

	/** Canonical grip-origin to blade-tip length (cm) along weapon_r_socket +Z (SM_Weapon_ArmingSword_01 = 76 cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visuals")
	float BladeLengthCm = 76.f;

	// --- Unified First-Person Full-Body Skeletal Animations (SK_Ashen_MetaHuman) ---
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animations")
	TSoftObjectPtr<UAnimSequence> AnimIdle;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animations")
	TSoftObjectPtr<UAnimSequence> AnimSlashLeft;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animations")
	TSoftObjectPtr<UAnimSequence> AnimSlashRight;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animations")
	TSoftObjectPtr<UAnimSequence> AnimThrust;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animations")
	TSoftObjectPtr<UAnimSequence> AnimOverhead;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animations")
	TSoftObjectPtr<UAnimSequence> AnimBlock;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animations")
	TSoftObjectPtr<UAnimSequence> AnimParrySnap;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animations")
	TSoftObjectPtr<UAnimSequence> AnimPush;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animations")
	TSoftObjectPtr<UAnimSequence> AnimInspect;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animations")
	TSoftObjectPtr<UAnimSequence> AnimIdleFidget;

	// --- Local-Viewer-Only First-Person Authored Combat Animations (A1.5 / Fab Exouch) ---
	// Played only when AAshenCharacter::IsLocalFirstPersonViewer() is true; remote co-op observers and external cameras stay on 3P Anim*.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animations|FirstPerson")
	TSoftObjectPtr<UAnimSequence> Anim1P_GuardIdle;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animations|FirstPerson")
	TSoftObjectPtr<UAnimSequence> Anim1P_LightSlash_L1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animations|FirstPerson")
	TSoftObjectPtr<UAnimSequence> Anim1P_Kick;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animations|FirstPerson")
	TSoftObjectPtr<UAnimSequence> Anim1P_BlockStart;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animations|FirstPerson")
	TSoftObjectPtr<UAnimSequence> Anim1P_BlockLoop;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animations|FirstPerson")
	TSoftObjectPtr<UAnimSequence> Anim1P_ParrySnap;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animations|FirstPerson")
	TSoftObjectPtr<UAnimSequence> Anim1P_BlockHit_01;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animations|FirstPerson")
	TSoftObjectPtr<UAnimSequence> Anim1P_BlockHit_02;

	// --- Data-Driven Branching Combo State Graph (order-independent FName NodeIds) ---
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ComboGraph")
	TArray<FAshenComboNode> ComboNodes;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ComboGraph")
	FName DefaultLightNodeId = TEXT("L1");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ComboGraph")
	FName DefaultHeavyNodeId = TEXT("H1");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ComboGraph")
	FName PushNodeId = TEXT("Push");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ComboGraph")
	FName PushAttackNodeId = TEXT("PushAttack");

	/** Grace window after returning to Idle where follow-up clicks still chain cleanly (0 = instant reset). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ComboGraph")
	float ComboResetGraceSeconds = 0.28f;

	// --- Legacy / AI Vector Profiles (still used by Enemy AI wave scaling) ---
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attacks")
	FAshenAttackProfile SlashLeftProfile;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attacks")
	FAshenAttackProfile SlashRightProfile;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attacks")
	FAshenAttackProfile ThrustProfile;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attacks")
	FAshenAttackProfile OverheadProfile;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attacks")
	FAshenAttackProfile KickProfile;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attacks")
	FAshenAttackProfile DashAttackProfile;

	// --- Defense, Hold & Kinesthetics Tuning ---
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Defense")
	float BaseParryWindowSeconds = 0.22f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Defense")
	float BlockStaminaPerDamage = 0.55f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing")
	float HeavyHoldThresholdSeconds = 0.17f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing")
	float MaxHeavyChargeSeconds = 0.48f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing")
	float FeintStaminaRefundRatio = 0.5f;

	/** Weapon weight multiplier for procedural FP mouse sway & inertia (1.0 = baseline one-handed sword). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Feel")
	float ProceduralSwayWeight = 1.0f;

	/** Data-driven local-viewer-only 1P camera-space guard framing (Two-Bone IK + spine pitch). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FirstPerson")
	FAshen1PGuardPose FirstPersonGuardPose;

	// --- Functional Combat Foley SFX ---
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio")
	TSoftObjectPtr<USoundBase> SFX_SwingLight;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio")
	TSoftObjectPtr<USoundBase> SFX_SwingHeavy;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio")
	TSoftObjectPtr<USoundBase> SFX_HitFlesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio")
	TSoftObjectPtr<USoundBase> SFX_HitArmor;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio")
	TSoftObjectPtr<USoundBase> SFX_ParryRing;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio")
	TSoftObjectPtr<USoundBase> SFX_BlockThud;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio")
	TSoftObjectPtr<USoundBase> SFX_Push;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio")
	TSoftObjectPtr<USoundBase> SFX_PostureBreak;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio")
	TSoftObjectPtr<USoundBase> SFX_WeaponInspect;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio")
	TSoftObjectPtr<USoundBase> SFX_IdleFidget;

	// --- Stage 2 Niagara Combat Impact VFX ---
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VFX")
	TSoftObjectPtr<UNiagaraSystem> VFX_SparksMetal;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VFX")
	TSoftObjectPtr<UNiagaraSystem> VFX_SparksParry;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VFX")
	TSoftObjectPtr<UNiagaraSystem> VFX_BloodHit;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VFX")
	TSoftObjectPtr<UNiagaraSystem> VFX_GuardBreak;

	// --- Graph Helpers ---
	const FAshenAttackProfile& GetAttackProfile(EAshenAttackVector Vector) const;
	const FAshenComboNode* GetComboNode(int32 NodeIndex) const;
	int32 GetDefaultLightNodeIndex() const;
	int32 GetDefaultHeavyNodeIndex() const;
	int32 GetPushNodeIndex() const;
	int32 GetPushAttackNodeIndex() const;
	int32 ResolveNextNodeIndex(int32 FromNodeIndex, bool bHeavy) const;
	int32 FindNodeIndexById(FName NodeId) const;
	UAnimSequence* ResolveAnimForNode(const FAshenComboNode& Node) const;
	/** Local-viewer-only 1P resolver: returns the authored 1P clip if one exists for this node, else falls back to ResolveAnimForNode. */
	UAnimSequence* ResolveFirstPersonAnimForNode(const FAshenComboNode& Node) const;
	/** True when Sequence is one of this weapon's authored 1P clips (arms/hands are camera-authored, so 1P IK & clearance yield). */
	bool IsFirstPersonAuthoredAnim(const UAnimSequence* Sequence) const;

	/**
	 * Server-safe T2 sweep helper: evaluates Node.SwingPath at ActiveAlpha and returns camera-space hilt & blade-tip
	 * positions using BladeLengthCm. Returns false if Node.SwingPath is disabled or empty.
	 */
	bool ComputeBladeSweepSampleCam(const FAshenComboNode& Node, float ActiveAlpha, FVector& OutHiltCam, FVector& OutTipCam) const;
};
