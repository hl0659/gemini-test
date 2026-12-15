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

	/** In-flight light (candela). Hard-clamped to MaxLightIntensityCd on the settings object. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light", meta = (ClampMin = "0.0"))
	float LightIntensityCd = 1800.f;

	/** Peak light during the detonation flash (candela, clamped like the in-flight light). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light", meta = (ClampMin = "0.0"))
	float ImpactLightIntensityCd = 2400.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light")
	FLinearColor LightColor = FLinearColor(1.0f, 0.50f, 0.20f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light", meta = (ClampMin = "0.0"))
	float LightRadius = 420.f;
};

/**
 * Data-driven projectile and cast-light art hooks (Config/DefaultGame.ini, section
 * [/Script/AshenCombat.AshenProjectileVfxSettings]). Placeholders are the clearly temporary NS_TEMP_* systems.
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

	/** Clamps a projectile light value to the hard ceiling (no 48,000 cd flashbangs). */
	float ClampProjectileLightCd(float Cd) const { return FMath::Clamp(Cd, 0.f, MaxProjectileLightCd); }

	/** Clamps a Shaman/Pyromancer cast-light value to ShamanCastMaxIntensityCd. */
	float ClampCastLightCd(float Cd) const { return FMath::Clamp(Cd, 0.f, ShamanCastMaxIntensityCd); }

	UPROPERTY(Config, EditAnywhere, Category = "Projectiles")
	FAshenProjectileVfxEntry Fireball;

	UPROPERTY(Config, EditAnywhere, Category = "Projectiles")
	FAshenProjectileVfxEntry Cinderball;

	/** Hard ceiling for any projectile light (cd). */
	UPROPERTY(Config, EditAnywhere, Category = "Projectiles", meta = (ClampMin = "0.0"))
	float MaxProjectileLightCd = 2500.f;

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
