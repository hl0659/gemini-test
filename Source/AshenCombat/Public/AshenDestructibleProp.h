// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AshenDestructibleProp.generated.h"

class UStaticMesh;
class UStaticMeshComponent;
class USoundBase;
class UNiagaraSystem;

/**
 * Real Chaos-physics destructible dungeon prop (e.g., damp iron-bound wooden supply crate).
 * Simulates physical stacking, player bumps, melee sword/shield-bash impulses, and shatters
 * into sculpted physical splinter debris chunks along the strike direction when broken.
 */
UCLASS(Blueprintable)
class ASHENCOMBAT_API AAshenDestructibleProp : public AActor
{
	GENERATED_BODY()

public:
	AAshenDestructibleProp();

	virtual void BeginPlay() override;

	/** Applies melee, shield-bash, or spell-blast physical impulse and damage. Returns true if this hit shattered the prop. */
	UFUNCTION(BlueprintCallable, Category = "Ashen|Destructible")
	bool ApplyMeleeImpact(
		const FVector& HitLocation,
		const FVector& ImpulseDirection,
		float Damage,
		float ImpulseStrength = 14000.f,
		bool bIsHeavy = false);

	UFUNCTION(BlueprintPure, Category = "Ashen|Destructible")
	bool IsDestroyed() const { return bIsDestroyed; }

	UFUNCTION(BlueprintPure, Category = "Ashen|Destructible")
	float GetCurrentHealth() const { return CurrentHealth; }

	UFUNCTION(BlueprintPure, Category = "Ashen|Destructible")
	int32 GetSpawnedDebrisCount() const { return ActiveDebrisComponents.Num(); }

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ashen|Destructible")
	TObjectPtr<UStaticMeshComponent> PropMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ashen|Destructible")
	float MaxHealth = 42.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ashen|Destructible")
	float MassKg = 28.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ashen|Destructible")
	int32 DebrisSpawnCount = 7;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ashen|Destructible")
	TSoftObjectPtr<UStaticMesh> IntactMeshAsset;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ashen|Destructible")
	TArray<TSoftObjectPtr<UStaticMesh>> DebrisMeshAssets;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ashen|Destructible")
	TSoftObjectPtr<USoundBase> HitSoundAsset;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ashen|Destructible")
	TSoftObjectPtr<USoundBase> ShatterSoundAsset;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ashen|Destructible")
	TSoftObjectPtr<UNiagaraSystem> ShatterVfxAsset;

protected:
	void EnsureDefaultAssets();
	void ShatterProp(const FVector& HitLocation, const FVector& ImpulseDirection, float ImpulseStrength);
	void PlaySoftSound(const TSoftObjectPtr<USoundBase>& SoundRef, const FVector& Location, float Volume, float PitchMin, float PitchMax);

	float CurrentHealth = 42.f;
	bool bIsDestroyed = false;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> ActiveDebrisComponents;
};
