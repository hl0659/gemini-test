// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AshenCombatAudioConfig.h"
#include "Subsystems/WorldSubsystem.h"
#include "AshenCombatVFXSubsystem.generated.h"

class UDecalComponent;
class UMaterialInterface;
class UNiagaraSystem;
class UWeaponDataAsset;

/** Lightweight telemetry record emitted when Harness v2 VFX recording is enabled. */
struct ASHENCOMBAT_API FAshenVFXTelemetryEvent
{
	double TimeSec = 0.0;
	FString Kind;
	FString AssetPath;
	FVector Location = FVector::ZeroVector;
	FVector Direction = FVector::ForwardVector;
	bool bSuppressed = false;
};

/**
 * World-scoped combat VFX & persistent Blood Decal manager.
 * - Preloads weapon Niagara assets & Fab BloodDecals materials on init/equip (zero runtime LoadSynchronous during combat).
 * - Explicit SprayDirection (outward along swing) vs SparkNormal (deflected back off steel) math with unit-testable helpers.
 * - Bounded ring buffer of timed fading floor/wall blood decals (MaxActiveBloodDecals = 24, 18 s hold + 4 s fade = 22 s) with seeded variation (co-op rule 11).
 * - Local-viewer-safe camera near-plane push (no GetFirstPlayerController assumptions).
 * - Fails loudly (UE_LOG Error) on missing VFX/decal assets (Honesty rule 6).
 */
UCLASS()
class ASHENCOMBAT_API UAshenCombatVFXSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static const TCHAR* BloodDecalSplatterPath;
	static const TCHAR* BloodDecalPoolPath;
	static const TCHAR* BloodDecalTrailPath;
	static const TCHAR* PushAirWavePath;
	static const TCHAR* GroundSlamShockwavePath;
	static constexpr int32 MaxActiveBloodDecals = 48;
	static constexpr int32 MaxActiveImpactFlashes = 3;
	static constexpr float BloodDecalLifetimeSeconds = 60.0f;
	static constexpr float BloodDecalFadeStartSeconds = 54.0f;
	static constexpr float BloodDecalFadeDurationSeconds = 6.0f;

	/**
	 * Local-axis yaw correction (degrees) applied when aligning NS_Ashen_Blood_Hit's emit axis to SprayDirection.
	 * Verified empirically from Niagara emitter inspection so mid-air blood sprays OUTWARD along the slash.
	 */
	static constexpr float BloodHitEmitAxisYawOffsetDeg = 0.0f;

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Preloads a weapon's VFX_* soft references into the strong cache. */
	void PreloadWeaponVFX(const UWeaponDataAsset* Weapon);

	/** Spawns a Niagara combat effect oriented along OutwardDirection (with optional auto-deactivate burst cap & scale). */
	bool SpawnNiagaraBurst(
		const TSoftObjectPtr<UNiagaraSystem>& SystemPtr,
		const FVector& WorldLocation,
		const FVector& OutwardDirection,
		float AutoDeactivateSeconds = 0.f,
		float LocalYawOffsetDeg = 0.f,
		float Scale = 1.0f);

	/** Spawns a brief 2-frame (~35 ms) zero-shadow amber impact flash light for Parry/Block/Armor sparks. */
	void SpawnImpactFlashLight(const FVector& WorldLocation, float Intensity, float RadiusCm, float DurationSeconds = 0.042f);

	/** Spawns an expanding ground-slam dust & debris shockwave ring at ImpactLocation (dedicated-server safe). */
	bool SpawnGroundSlamShockwave(const FVector& ImpactLocation, float RadiusCm = 245.f);

	/** Spawns full cosmetic impact VFX + persistent blood decal for a replicable FAshenImpactCue. */
	void PlayImpactVFX(const UWeaponDataAsset* Weapon, const FAshenImpactCue& Cue, const AActor* IgnoredActor = nullptr);

	/** Projects damage-scaled blood decal cluster onto floor (splatter/pool ONLY) or wall (splatter/vertical drip) along SprayDirection. */
	UDecalComponent* SpawnPersistentBloodDecal(
		const FVector& ImpactLocation,
		const FVector& SprayDirection,
		int32 RandomSeed,
		bool bIsHeavy,
		const AActor* IgnoredActor = nullptr,
		float DamageAmount = 20.f,
		bool bIsLethal = false);

	/** Pure unit-testable orientation, placement, and damage-scale helpers. */
	static float ComputeBloodDecalSizeScale(float DamageAmount, bool bIsHeavy, bool bIsLethal);
	static int32 ComputeBloodDecalClusterCount(float DamageAmount, bool bIsHeavy, bool bIsLethal);
	static FVector ComputeOutwardBloodSprayDirection(const FVector& SwingDirection, const FVector& AttackerLocation, const FVector& ImpactLocation);
	static FVector ComputeFloorDecalDropPoint(const FVector& ImpactLocation, const FVector& SprayDirection, float ForwardOffsetCm);
	static FRotator ComputeSprayRotation(const FVector& SprayDirection, float LocalYawOffsetDeg = 0.f);
	static FRotator ComputeSparkRotation(const FVector& SparkNormal);
	static FRotator ComputeFloorDecalRotation(const FVector& SurfaceNormal, const FVector& SprayDirection, float JitterDeg = 0.f);

	/** Fail-closed validation of default decal materials for automation tests. */
	bool ValidateDefaultAssets(TArray<FString>& OutErrors) const;

	int32 GetActiveBloodDecalCount() const;

	// --- Optional Harness Telemetry & VFX-Off Diff Toggle ---
	void SetSuppressVFXForTest(bool bSuppress) { bSuppressVFXForTest = bSuppress; }
	bool IsVFXSuppressedForTest() const { return bSuppressVFXForTest; }
	void SetTelemetryRecordingEnabled(bool bEnable) { bRecordTelemetry = bEnable; }
	void ResetTelemetryLog() { TelemetryEvents.Reset(); }
	const TArray<FAshenVFXTelemetryEvent>& GetTelemetryLog() const { return TelemetryEvents; }
	void RecordExternalVFXEvent(const FString& Kind, const FString& AssetPath, const FVector& Location, const FVector& Direction, bool bSuppressed);

private:
	UNiagaraSystem* CacheSoftNiagara(const TSoftObjectPtr<UNiagaraSystem>& VfxPtr, const TCHAR* ContextLabel);
	UNiagaraSystem* ResolveNiagara(const TSoftObjectPtr<UNiagaraSystem>& VfxPtr) const;
	FVector ClampClearOfLocalCamera(const FVector& WorldLocation) const;
	void LoadDefaultDecalMaterials();

	UPROPERTY(Transient)
	TMap<FSoftObjectPath, TObjectPtr<UNiagaraSystem>> CachedNiagaraSystems;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> BloodDecalSplatterMat = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> BloodDecalPoolMat = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> BloodDecalTrailMat = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraSystem> PushAirWaveSystem = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraSystem> GroundSlamShockwaveSystem = nullptr;

	TArray<TWeakObjectPtr<UDecalComponent>> ActiveBloodDecals;
	TArray<TWeakObjectPtr<class UPointLightComponent>> ActiveImpactFlashes;
	TArray<FAshenVFXTelemetryEvent> TelemetryEvents;
	bool bDefaultsLoaded = false;
	bool bSuppressVFXForTest = false;
	bool bRecordTelemetry = false;
};
