// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AshenTorchActor.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;
class UNiagaraComponent;
class UAudioComponent;

/**
 * Reusable survival-dungeon wall torch combining:
 *  - Hammered forged-iron sconce & charred coal basket (SM_DungeonV5_IronTorchSconce_01)
 *  - 4K BC7 Optical-Flow 8x8 additive fluid flame (SM_TorchFlame_4KQuad + M_Ashen_TorchFire_OptFlow)
 *  - 2K layered curling dark soot smoke (SM_TorchSmoke_Quad + M_Ashen_TorchSmoke_Layered)
 *  - Upward-rippling heat-haze refraction shimmer (SM_TorchHeatHaze_Quad + M_Ashen_TorchHeatHaze)
 *  - Tiny crisp rising ember sparks (Niagara NS_Ashen_Torch_Embers)
 *  - Soft large-source-radius flickering firelight (zero brick hotspot blowout!)
 *  - Subtle localized crackling flame audio loop
 */
UCLASS(Blueprintable)
class ASHENWORLD_API AAshenTorchActor : public AActor
{
	GENERATED_BODY()

public:
	AAshenTorchActor();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	UFUNCTION(BlueprintCallable, Category = "Ashen|Torch")
	void ApplyTorchSettings();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ashen|Torch")
	TObjectPtr<UStaticMeshComponent> SconceMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ashen|Torch")
	TObjectPtr<UStaticMeshComponent> FlameMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ashen|Torch")
	TObjectPtr<UStaticMeshComponent> SmokeMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ashen|Torch")
	TObjectPtr<UStaticMeshComponent> HeatHazeMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ashen|Torch")
	TObjectPtr<UPointLightComponent> TorchLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ashen|Torch")
	TObjectPtr<UNiagaraComponent> EmberVFX;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ashen|Torch")
	TObjectPtr<UAudioComponent> FireAudio;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ashen|Torch")
	bool bLit = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ashen|Torch")
	float BaseIntensityCd = 16.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ashen|Torch")
	float LightRadiusCm = 680.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ashen|Torch")
	float BaseTemperatureK = 2080.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ashen|Torch")
	float VolumetricScatter = 1.45f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ashen|Torch")
	float LightSourceRadiusCm = 14.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ashen|Torch")
	float FlickerIntensityAmp = 0.14f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ashen|Torch")
	float FlameScale = 1.0f;

protected:
	void EnsureDefaultAssets();

	FVector BaseLightLocalOffset = FVector(56.f, 0.f, 34.f);
	float FlickerPhase = 0.f;
	float FlickerElapsed = 0.f;
};
