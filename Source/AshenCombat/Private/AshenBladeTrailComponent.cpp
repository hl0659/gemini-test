// Copyright Ashen Spire. All Rights Reserved.

#include "AshenBladeTrailComponent.h"
#include "AshenCombatModule.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"

const TCHAR* UAshenBladeTrailComponent::DefaultTrailMaterialPath = TEXT("/Game/Art/VFX/Materials/M_Ashen_BladeTrail.M_Ashen_BladeTrail");

UAshenBladeTrailComponent::UAshenBladeTrailComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;

	bUseAsyncCooking = false;
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetCastShadow(false);
	bReceivesDecals = false;
	SetGenerateOverlapEvents(false);
	SetVisibility(false);
}

void UAshenBladeTrailComponent::ConfigureForWeaponMesh(UStaticMeshComponent* InWeaponMesh, bool bInFirstPersonOwnerOnly, float InBladeLengthCm)
{
	TrackedWeaponMesh = InWeaponMesh;
	bFirstPersonMode = bInFirstPersonOwnerOnly;
	BladeLengthCm = FMath::Max(15.f, InBladeLengthCm);

	if (bFirstPersonMode)
	{
		SetOnlyOwnerSee(true);
		SetOwnerNoSee(false);
		SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
	}
	else
	{
		SetOnlyOwnerSee(false);
		SetOwnerNoSee(true);
		SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::None);
	}

	EnsureTrailMaterial();
}

void UAshenBladeTrailComponent::EnsureTrailMaterial()
{
	if (TrailMaterial)
	{
		return;
	}
	TrailMaterial = LoadObject<UMaterialInterface>(nullptr, DefaultTrailMaterialPath);
	if (!TrailMaterial)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("UAshenBladeTrailComponent: Missing blade trail material '%s'."), DefaultTrailMaterialPath);
		return;
	}
	SetMaterial(0, TrailMaterial);
}

void UAshenBladeTrailComponent::BeginSwingTrail(float InWidthScale, float InLifetimeSeconds, bool bInHeavy)
{
	if (InWidthScale <= KINDA_SMALL_NUMBER)
	{
		ClearTrailImmediate();
		return;
	}
	EnsureTrailMaterial();
	Samples.Reset();
	WidthScale = FMath::Clamp(InWidthScale, 0.2f, 2.0f);
	TrailLifetimeSeconds = FMath::Clamp(InLifetimeSeconds, 0.05f, 0.35f);
	bHeavyStyle = bInHeavy;
	bEmitting = true;

	FVector HiltW, TipW;
	if (GetWorld() && SampleCurrentBladeSegment(HiltW, TipW))
	{
		Samples.Add({ HiltW, TipW, GetWorld()->GetTimeSeconds() });
	}
	SetComponentTickEnabled(true);
	SetVisibility(true);
}

void UAshenBladeTrailComponent::StopSwingTrail()
{
	bEmitting = false;
}

void UAshenBladeTrailComponent::ClearTrailImmediate()
{
	bEmitting = false;
	Samples.Reset();
	if (bHasSection)
	{
		ClearAllMeshSections();
		bHasSection = false;
	}
	SetVisibility(false);
	SetComponentTickEnabled(false);
}

bool UAshenBladeTrailComponent::GetLatestHeadTipWorld(FVector& OutTipWorld) const
{
	if (Samples.Num() == 0)
	{
		return false;
	}
	OutTipWorld = Samples.Last().TipWorld;
	return true;
}

bool UAshenBladeTrailComponent::SampleCurrentBladeSegment(FVector& OutHiltWorld, FVector& OutTipWorld) const
{
	UStaticMeshComponent* Weap = TrackedWeaponMesh.Get();
	if (!Weap || !Weap->GetStaticMesh())
	{
		return false;
	}
	const FTransform WXf = Weap->GetComponentTransform();
	const FVector BladeAxis = WXf.GetUnitAxis(EAxis::Z);
	// Start trail cleanly above the crossguard (~24% up blade) to blade tip so the hilt/gauntlet never smears!
	const float BaseFrac = FMath::Clamp(1.0f - (0.76f * WidthScale), 0.14f, 0.55f);
	OutHiltWorld = WXf.GetLocation() + BladeAxis * (BladeLengthCm * BaseFrac);
	OutTipWorld  = WXf.GetLocation() + BladeAxis * BladeLengthCm;
	return true;
}

FVector UAshenBladeTrailComponent::EvalCatmullRom(const FVector& P0, const FVector& P1, const FVector& P2, const FVector& P3, float U)
{
	const float U2 = U * U;
	const float U3 = U2 * U;
	return 0.5f * (
		(2.f * P1) +
		(-P0 + P2) * U +
		(2.f * P0 - 5.f * P1 + 4.f * P2 - P3) * U2 +
		(-P0 + 3.f * P1 - 3.f * P2 + P3) * U3
	);
}

void UAshenBladeTrailComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	UWorld* World = GetWorld();
	if (!World)
	{
		ClearTrailImmediate();
		return;
	}

	const double NowSec = World->GetTimeSeconds();

	if (bEmitting)
	{
		FVector HiltW, TipW;
		if (SampleCurrentBladeSegment(HiltW, TipW))
		{
			if (Samples.Num() == 0 || FVector::DistSquared(Samples.Last().TipWorld, TipW) > 1.5f * 1.5f)
			{
				Samples.Add({ HiltW, TipW, NowSec });
			}
			else
			{
				// Keep head timestamp fresh even during brief hitstop
				Samples.Last().TipWorld = TipW;
				Samples.Last().HiltWorld = HiltW;
				Samples.Last().TimeSec = NowSec;
			}
		}
	}

	// Prune expired tail samples
	const double Cutoff = NowSec - static_cast<double>(TrailLifetimeSeconds);
	while (Samples.Num() > 0 && Samples[0].TimeSec < Cutoff)
	{
		Samples.RemoveAt(0);
	}

	if (Samples.Num() < 2)
	{
		if (!bEmitting)
		{
			ClearTrailImmediate();
		}
		else if (bHasSection)
		{
			ClearAllMeshSections();
			bHasSection = false;
		}
		return;
	}

	RebuildRibbonGeometry(NowSec);
}

void UAshenBladeTrailComponent::RebuildRibbonGeometry(double NowSec)
{
	const FTransform InvCompXf = GetComponentTransform().Inverse();
	const int32 NumRaw = Samples.Num();
	constexpr int32 SubDivs = 4;

	TArray<FVector> Vertices;
	TArray<int32> Triangles;
	TArray<FVector> Normals;
	TArray<FVector2D> UV0;
	TArray<FLinearColor> Colors;
	TArray<FProcMeshTangent> Tangents;

	const int32 TotalRows = (NumRaw - 1) * SubDivs + 1;
	Vertices.Reserve(TotalRows * 2);
	Normals.Reserve(TotalRows * 2);
	UV0.Reserve(TotalRows * 2);
	Colors.Reserve(TotalRows * 2);
	Triangles.Reserve((TotalRows - 1) * 6);

	// Grounded VT2 steel-air palette: subtle crisp cool silver-white for Lights, slightly warmer/denser steel arc for Heavies
	const FLinearColor BaseTint = bHeavyStyle
		? FLinearColor(0.92f, 0.90f, 0.86f, 0.52f)
		: FLinearColor(0.84f, 0.89f, 0.96f, 0.36f);

	int32 RowIdx = 0;
	for (int32 i = 0; i < NumRaw - 1; ++i)
	{
		const FTrailSample& S0 = Samples[FMath::Max(0, i - 1)];
		const FTrailSample& S1 = Samples[i];
		const FTrailSample& S2 = Samples[i + 1];
		const FTrailSample& S3 = Samples[FMath::Min(NumRaw - 1, i + 2)];

		const int32 EndStep = (i == NumRaw - 2) ? SubDivs : (SubDivs - 1);
		for (int32 Step = 0; Step <= EndStep; ++Step)
		{
			const float U = static_cast<float>(Step) / static_cast<float>(SubDivs);
			const FVector HiltW = EvalCatmullRom(S0.HiltWorld, S1.HiltWorld, S2.HiltWorld, S3.HiltWorld, U);
			const FVector TipW  = EvalCatmullRom(S0.TipWorld,  S1.TipWorld,  S2.TipWorld,  S3.TipWorld,  U);
			const double SampleTime = FMath::Lerp(S1.TimeSec, S2.TimeSec, static_cast<double>(U));

			const float AgeFrac = FMath::Clamp(static_cast<float>(NowSec - SampleTime) / FMath::Max(0.01f, TrailLifetimeSeconds), 0.f, 1.f);
			const float ArcFrac = static_cast<float>(RowIdx) / static_cast<float>(FMath::Max(1, TotalRows - 1));
			// Smooth quadratic tail fade + crisp leading-edge taper so head doesn't show a blunt quad edge
			const float LifeFade = FMath::Pow(1.0f - AgeFrac, 1.65f);
			const float HeadTaper = FMath::SmoothStep(1.0f, 0.92f, ArcFrac);
			const float Alpha = BaseTint.A * LifeFade * (0.25f + 0.75f * ArcFrac) * FMath::Lerp(0.85f, 1.0f, HeadTaper);

			const FVector HiltL = InvCompXf.TransformPosition(HiltW);
			const FVector TipL  = InvCompXf.TransformPosition(TipW);

			Vertices.Add(HiltL);
			Vertices.Add(TipL);

			Normals.Add(FVector::UpVector);
			Normals.Add(FVector::UpVector);

			UV0.Add(FVector2D(ArcFrac, 0.0f));
			UV0.Add(FVector2D(ArcFrac, 1.0f));

			// Inner blade edge fades softer (0.18x), outer cutting-tip edge stays crisp (1.0x)
			Colors.Add(FLinearColor(BaseTint.R, BaseTint.G, BaseTint.B, Alpha * 0.18f));
			Colors.Add(FLinearColor(BaseTint.R, BaseTint.G, BaseTint.B, Alpha));

			if (RowIdx > 0)
			{
				const int32 PrevBase = (RowIdx - 1) * 2;
				const int32 CurBase  = RowIdx * 2;
				Triangles.Add(PrevBase);
				Triangles.Add(CurBase);
				Triangles.Add(PrevBase + 1);

				Triangles.Add(PrevBase + 1);
				Triangles.Add(CurBase);
				Triangles.Add(CurBase + 1);
			}
			++RowIdx;
		}
	}

	if (!bHasSection)
	{
		CreateMeshSection_LinearColor(0, Vertices, Triangles, Normals, UV0, Colors, Tangents, false);
		if (TrailMaterial)
		{
			SetMaterial(0, TrailMaterial);
		}
		bHasSection = true;
	}
	else
	{
		UpdateMeshSection_LinearColor(0, Vertices, Normals, UV0, Colors, Tangents);
	}
	SetVisibility(true);
}
