// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AshenProjectileVfxSettings.h"
#include "AshenFireballProjectile.generated.h"

class UPointLightComponent;
class UProjectileMovementComponent;
class USoundBase;
class USphereComponent;
class UStaticMeshComponent;

/**
 * Stage 1 functional Elementalist Fireball projectile launched from the tip of the Knight's
 * extended sword after gathering flame along the blade. Explodes on contact into an AoE blast.
 */
UCLASS()
class ASHENCOMBAT_API AAshenFireballProjectile : public AActor
{
	GENERATED_BODY()

public:
	AAshenFireballProjectile();

	void InitializeFireball(
		AActor* InInstigator,
		const FVector& LaunchDirection,
		float InBaseDamage,
		float InPostureDamage,
		float InExplosionRadius,
		float InImpulseStrength,
		const TSoftObjectPtr<USoundBase>& InImpactSFX,
		EAshenProjectileType InType = EAshenProjectileType::Fireball);

	virtual void Tick(float DeltaTime) override;

	/** Splash on pack allies of the instigator (UAshenCombatComponent::IsPackAlly): damage/posture scale and whether it
	 *  can knock them down. Defaults (1, true) leave every target on the full blast. */
	void SetAllySplash(float InAllyDamageMultiplier, bool bInAllyKnockdown);

	/** Detonates immediately at the given location (also callable deterministically in tests). */
	void Detonate(const FVector& ImpactLocation, AActor* DirectHitActor = nullptr);

	bool HasDetonated() const { return bDetonated; }
	int32 GetLastDetonationHitCount() const { return LastDetonationHitCount; }
	/** Combatants the last detonation hit with knockdown allowed (pack allies under bAllyKnockdown=false are not counted). */
	int32 GetLastDetonationKnockdownCount() const { return LastDetonationKnockdownCount; }

	/** The one point light's phase: cast (at the release point), travel (follows the ball), impact (at the blast). */
	enum class ELightPhase : uint8 { Cast, Travel, Impact, Off };
	ELightPhase GetLightPhase() const { return LightPhase; }
	float GetLightIntensityCd() const;
	float GetLightRadiusCm() const;
	FLinearColor GetLightColor() const;

protected:
	UFUNCTION()
	void HandleSphereHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);

	UFUNCTION()
	void HandleSphereBeginOverlap(UPrimitiveComponent* OverlappedComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Fireball")
	TObjectPtr<USphereComponent> CollisionSphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Fireball")
	TObjectPtr<UStaticMeshComponent> CoreMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Fireball")
	TObjectPtr<UPointLightComponent> FireLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Fireball")
	TObjectPtr<UProjectileMovementComponent> ProjectileMovement;

	UPROPERTY()
	TWeakObjectPtr<AActor> FireInstigator;

	float BaseDamage = 48.f;
	float PostureDamage = 36.f;
	float ExplosionRadius = 280.f;
	float ImpulseStrength = 400.f;
	TSoftObjectPtr<USoundBase> ImpactSFX;
	float AllyDamageMultiplier = 1.f;
	bool bAllyKnockdown = true;

	/** Applies the data-driven art entry (Config/DefaultGame.ini) for ProjectileType: core sphere, trail system, light. */
	void ApplyVfxEntry();

	/** Moves the light into a phase (cast/impact stay put in the world, travel rides on the ball). */
	void EnterLightPhase(ELightPhase Phase);
	/** Sets intensity/radius/colour from the current phase envelope; advances cast -> travel. */
	void UpdateLight(float DeltaTime);
	/** Spawns the scorch decal on the floor under the blast (or at it), with its hold/fade and ember timing. */
	void SpawnScorch(UWorld* World, const FAshenProjectileVfxEntry& E, const FVector& ImpactLocation);

	EAshenProjectileType ProjectileType = EAshenProjectileType::Fireball;
	float CoreBaseScale = 0.34f;
	ELightPhase LightPhase = ELightPhase::Off;
	float LightPhaseAge = 0.f;

	bool bDetonated = false;
	float FlightAge = 0.f;
	float BlastVisualElapsed = 0.f;
	float BlastVisualDuration = 0.35f;
	int32 LastDetonationHitCount = 0;
	int32 LastDetonationKnockdownCount = 0;
};
