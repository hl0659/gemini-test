// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "AshenProjectileVfxSettings.generated.h"

class UMaterialInterface;
class UNiagaraSystem;

/** Which projectile look a fireball actor uses. Player Fireball/Fire Bolt = Fireball; enemy caster bolts = Cinderball. */
UENUM(BlueprintType)
enum class EAshenProjectileType : uint8
{
	Fireball,
	Cinderball
};

/**
 * One phase of a projectile's single point light (candela, cm, seconds from the phase start).
 * Envelope: 0 -> Peak by PeakSeconds (0 = starts at peak), Peak -> MidFraction*Peak by MidSeconds (0 = no mid knot),
 * -> 0 by EndSeconds (0 = holds; the travel phase). FlickerFraction is a +/- fraction on top.
 */
USTRUCT(BlueprintType)
struct ASHENCOMBAT_API FAshenProjectileLightPhase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light", meta = (ClampMin = "0.0"))
	float PeakCd = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light", meta = (ClampMin = "0.0"))
	float RadiusCm = 400.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FlickerFraction = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light", meta = (ClampMin = "0.0"))
	float PeakSeconds = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light", meta = (ClampMin = "0.0"))
	float MidSeconds = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MidFraction = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light", meta = (ClampMin = "0.0"))
	float EndSeconds = 0.f;

	bool IsActive() const { return PeakCd > 0.f; }

	/** 0..1 envelope at T seconds into the phase (no flicker). */
	float Envelope(float T) const;
};

/** Art slots + light for one projectile type. Point the Niagara/decal slots at final assets; no code change needed. */
USTRUCT(BlueprintType)
struct ASHENCOMBAT_API FAshenProjectileVfxEntry
{
	GENERATED_BODY()

	/** Looping system attached to the projectile in flight. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VFX", meta = (AllowedClasses = "/Script/Niagara.NiagaraSystem"))
	TSoftObjectPtr<UNiagaraSystem> TrailNiagara;

	/** One-shot system spawned at detonation. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VFX", meta = (AllowedClasses = "/Script/Niagara.NiagaraSystem"))
	TSoftObjectPtr<UNiagaraSystem> ImpactNiagara;

	/** Optional scorch decal material spawned on detonation (empty = none). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VFX")
	TSoftObjectPtr<UMaterialInterface> ImpactDecal;

	/** Show the BasicShapes sphere core. Turn off once the trail system draws the whole ball. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VFX")
	bool bUseCoreSphere = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VFX", meta = (ClampMin = "0.01"))
	float CoreScale = 0.34f;

	/** Optional 1P cast flash (player casts only), attached to the first-person camera at CastFlashCameraOffset. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VFX", meta = (AllowedClasses = "/Script/Niagara.NiagaraSystem"))
	TSoftObjectPtr<UNiagaraSystem> CastFlashNiagara;

	/** The cast flash starts this long before release (its inward spark gather), then flares on release. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VFX", meta = (ClampMin = "0.0"))
	float CastFlashGatherSeconds = 0.12f;

	/** Camera-relative offset (X forward, Y right, Z up, cm): lower-right of screen, clear of the crosshair. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VFX")
	FVector CastFlashCameraOffset = FVector(55.f, 18.f, -14.f);

	/** Scorch decal box width (cm); the painted mark covers ~0.85 of it. Depth is the projection half-depth. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VFX", meta = (ClampMin = "1.0"))
	float ScorchSizeCm = 230.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VFX", meta = (ClampMin = "1.0"))
	float ScorchDepthCm = 40.f;

	/** Scorch is fully visible for ScorchHoldSeconds, then fades out over ScorchFadeSeconds. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VFX", meta = (ClampMin = "0.0"))
	float ScorchHoldSeconds = 17.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VFX", meta = (ClampMin = "0.0"))
	float ScorchFadeSeconds = 5.f;

	/** The scorch's inner ember glow cools to nothing over this many seconds (material "EmberFadeSeconds"). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VFX", meta = (ClampMin = "0.01"))
	float ScorchEmberFadeSeconds = 2.5f;

	/** The scorch is placed on the floor under the blast when one is within this drop (cm); else at the blast. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VFX", meta = (ClampMin = "0.0"))
	float ScorchMaxDropCm = 250.f;

	/** The one point light: colour at full intensity, decaying toward LightDecayColor as the envelope falls. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light")
	FLinearColor LightColor = FLinearColor(1.0f, 0.45f, 0.14f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light")
	FLinearColor LightDecayColor = FLinearColor(0.77f, 0.22f, 0.04f);

	/** Soft source so a creature 30 cm away is not blown out (the pale-shaman problem). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light", meta = (ClampMin = "0.0"))
	float LightSourceRadiusCm = 25.f;

	/** Cast phase: at the release point, from release (inactive = skipped). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light")
	FAshenProjectileLightPhase CastLight;

	/** Travel phase: follows the projectile after the cast phase. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light")
	FAshenProjectileLightPhase TravelLight;

	/** Impact phase: at the blast; the actor lives until it ends. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light")
	FAshenProjectileLightPhase ImpactLight;
};

/**
 * Data-driven projectile and cast-light art hooks (Config/DefaultGame.ini, section
 * [/Script/AshenCombat.AshenProjectileVfxSettings]): Notch B systems from tools/ue5_build_wave1_vfx.py.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Ashen Projectile VFX"))
class ASHENCOMBAT_API UAshenProjectileVfxSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UAshenProjectileVfxSettings();

	virtual FName GetCategoryName() const override { return TEXT("Ashen"); }

	static const UAshenProjectileVfxSettings* Get() { return GetDefault<UAshenProjectileVfxSettings>(); }

	const FAshenProjectileVfxEntry& GetEntry(EAshenProjectileType Type) const { return Type == EAshenProjectileType::Cinderball ? Cinderball : Fireball; }

	/** Clamps a projectile light value (cd) to the hard ceiling. */
	float ClampProjectileLightCd(float Cd) const { return FMath::Clamp(Cd, 0.f, MaxProjectileLightCd); }

	/** Clamps a Shaman/Pyromancer cast-light value to ShamanCastMaxIntensityCd. */
	float ClampCastLightCd(float Cd) const { return FMath::Clamp(Cd, 0.f, ShamanCastMaxIntensityCd); }

	UPROPERTY(Config, EditAnywhere, Category = "Projectiles")
	FAshenProjectileVfxEntry Fireball;

	UPROPERTY(Config, EditAnywhere, Category = "Projectiles")
	FAshenProjectileVfxEntry Cinderball;

	/** Hard ceiling for any projectile light (candela). */
	UPROPERTY(Config, EditAnywhere, Category = "Projectiles", meta = (ClampMin = "0.0"))
	float MaxProjectileLightCd = 300.f;

	/** Ceiling for PyroCastLight (cd). */
	UPROPERTY(Config, EditAnywhere, Category = "ShamanCastLight", meta = (ClampMin = "0.0"))
	float ShamanCastMaxIntensityCd = 200.f;

	/** Low-saturation smoked ember-amber (fire casts). */
	UPROPERTY(Config, EditAnywhere, Category = "ShamanCastLight")
	FLinearColor ShamanCastColor = FLinearColor(1.0f, 0.62f, 0.36f);

	/** Muted ember-crimson (Pack Frenzy Rally); replaces the neon violet. */
	UPROPERTY(Config, EditAnywhere, Category = "ShamanCastLight")
	FLinearColor ShamanRallyColor = FLinearColor(0.78f, 0.34f, 0.30f);
};
