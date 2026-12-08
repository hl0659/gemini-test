// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "AshenBladeTrailComponent.generated.h"

class UMaterialInterface;
class UStaticMeshComponent;

/**
 * VT2-style melee blade swing ribbon built on UProceduralMeshComponent (LocalVertexFactory).
 * Why ProceduralMeshComponent instead of a world-space Niagara ribbon for 1P:
 *   UE 5.9 applies FirstPersonFieldOfView (84 deg) + FirstPersonScale (0.45) in the vertex shader
 *   to EFirstPersonPrimitiveType::FirstPerson primitives. Using the exact same LocalVertexFactory path
 *   as FirstPersonWeaponMeshComp keeps the ribbon head locked to the rendered 1P blade tip with zero FOV/scale drift.
 *
 * Rebuilt per-frame ONLY while emitting or fading out (zero tick cost at Idle), Catmull-Rom x4 subdivided
 * for smooth high-velocity arcs at 60 FPS.
 */
UCLASS(ClassGroup = (AshenCombat), meta = (BlueprintSpawnableComponent))
class ASHENCOMBAT_API UAshenBladeTrailComponent : public UProceduralMeshComponent
{
	GENERATED_BODY()

public:
	static const TCHAR* DefaultTrailMaterialPath;

	UAshenBladeTrailComponent(const FObjectInitializer& ObjectInitializer);

	/** Configures this trail as owner-only 1P (FirstPerson primitive type) or remote/3P world-space (OwnerNoSee). */
	void ConfigureForWeaponMesh(UStaticMeshComponent* InWeaponMesh, bool bInFirstPersonOwnerOnly, float InBladeLengthCm = 76.f);

	/** Begins recording blade hilt/tip samples along the active swing arc. */
	void BeginSwingTrail(float InWidthScale = 1.0f, float InLifetimeSeconds = 0.14f, bool bInHeavy = false);

	/** Stops recording new samples while allowing existing trail segments to fade out cleanly into Recovery. */
	void StopSwingTrail();

	/** Immediately clears all trail geometry and stops ticking. */
	void ClearTrailImmediate();

	/** Returns the latest sampled world-space blade tip. */
	bool GetLatestHeadTipWorld(FVector& OutTipWorld) const;

	/** Returns the chord distance (cm) from oldest to newest active blade tip sample (0 if <2 samples). */
	float ComputeCurrentTipSpanCm() const;

	bool IsTrailActiveOrFading() const { return bEmitting || Samples.Num() >= 2; }
	int32 GetSampleCount() const { return Samples.Num(); }
	int32 GetSectionCreateCount() const { return SectionCreateCount; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	struct FTrailSample
	{
		FVector HiltWorld = FVector::ZeroVector;
		FVector TipWorld = FVector::ZeroVector;
		double TimeSec = 0.0;
	};

	void EnsureTrailMaterial();
	bool SampleCurrentBladeSegment(FVector& OutHiltWorld, FVector& OutTipWorld) const;
	void RebuildRibbonGeometry(double NowSec);
	static FVector EvalCatmullRom(const FVector& P0, const FVector& P1, const FVector& P2, const FVector& P3, float U);

	TWeakObjectPtr<UStaticMeshComponent> TrackedWeaponMesh;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> TrailMaterial = nullptr;

	static constexpr int32 MaxTrailSamples = 24;
	static constexpr int32 SubDivisionsPerSegment = 4;
	static constexpr int32 FixedRibbonRows = (MaxTrailSamples - 1) * SubDivisionsPerSegment + 1;

	TArray<FTrailSample> Samples;
	TArray<FVector> VerticesBuffer;
	TArray<FVector> NormalsBuffer;
	TArray<FVector2D> UV0Buffer;
	TArray<FLinearColor> ColorsBuffer;
	TArray<FProcMeshTangent> TangentsBuffer;
	float BladeLengthCm = 76.f;
	float TrailLifetimeSeconds = 0.14f;
	float WidthScale = 1.0f;
	bool bHeavyStyle = false;
	bool bEmitting = false;
	bool bFirstPersonMode = false;
	bool bHasSection = false;
	int32 SectionCreateCount = 0;
};
