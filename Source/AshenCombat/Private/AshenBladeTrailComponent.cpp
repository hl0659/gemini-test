// Copyright Ashen Spire. All Rights Reserved.

#include "AshenBladeTrailComponent.h"
#include "AshenCombatModule.h"
#include "AshenCombatVFXSubsystem.h"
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
	SetBoundsScale(4.0f);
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

float UAshenBladeTrailComponent::ComputeCurrentTipSpanCm() const
{
	if (Samples.Num() < 2)
	{
		return 0.f;
	}
	return FVector::Dist(Samples[0].TipWorld, Samples.Last().TipWorld);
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
	if (const UAshenCombatVFXSubsystem* VfxSub = World->GetSubsystem<UAshenCombatVFXSubsystem>())
	{
		if (VfxSub->IsVFXSuppressedForTest())
		{
			SetVisibility(false);
			return;
		}
	}

	const double NowSec = World->GetTimeSeconds();

	if (bEmitting)
	{
		FVector HiltW, TipW;
		if (SampleCurrentBladeSegment(HiltW, TipW))
		{
			if (Samples.Num() == 0 || FVector::DistSquared(Samples.Last().TipWorld, TipW) > 1.5f * 1.5f)
			{
				if (Samples.Num() >= MaxTrailSamples)
				{
					Samples.RemoveAt(0);
				}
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
		else
		{
			SetVisibility(false);
		}
		return;
	}

	RebuildRibbonGeometry(NowSec);
}

void UAshenBladeTrailComponent::RebuildRibbonGeometry(double NowSec)
{
	const FTransform InvCompXf = GetComponentTransform().Inverse();
	const int32 NumRaw = FMath::Min(Samples.Num(), MaxTrailSamples);
	const int32 ActiveRows = (NumRaw - 1) * SubDivisionsPerSegment + 1;
	// Two crossed fixed-capacity ribbons in one mesh section:
	//   Strip 0 (rows 0..FixedRibbonRows-1): Blade-plane ribbon (Hilt -> Tip)
	//   Strip 1 (rows FixedRibbonRows..2*FixedRibbonRows-1): Crossed perpendicular air-wake ribbon along outer blade
	//     so horizontal eye-level sweeps (H1/H2) NEVER collapse to a 1-px edge-on sliver!
	const int32 VertsPerStrip = FixedRibbonRows * 2;
	const int32 FixedVertCount = VertsPerStrip * 2;

	VerticesBuffer.Reset(FixedVertCount);
	NormalsBuffer.Reset(FixedVertCount);
	UV0Buffer.Reset(FixedVertCount);
	ColorsBuffer.Reset(FixedVertCount);

	// Dual-band VT2 steel-and-air-wake palette:
	// Translucent charcoal-slate inner wake + crisp muted silver edge — reads cleanly in both bright studio AND dark torchlit dungeon without white lightsaber glow!
	const FLinearColor TipColor = bHeavyStyle
		? FLinearColor(0.72f, 0.75f, 0.80f, 0.54f)
		: FLinearColor(0.68f, 0.72f, 0.78f, 0.40f);
	const FLinearColor InnerColor = bHeavyStyle
		? FLinearColor(0.04f, 0.05f, 0.07f, 0.46f)
		: FLinearColor(0.05f, 0.07f, 0.09f, 0.34f);

	struct FEvalRow
	{
		FVector HiltL = FVector::ZeroVector;
		FVector TipL = FVector::ZeroVector;
		FVector CrossLowL = FVector::ZeroVector;
		FVector CrossHighL = FVector::ZeroVector;
		float ArcFrac = 1.f;
		float Envelope = 0.f;
	};
	TArray<FEvalRow> EvalRows;
	EvalRows.Reserve(ActiveRows);

	for (int32 i = 0; i < NumRaw - 1; ++i)
	{
		const FTrailSample& S0 = Samples[FMath::Max(0, i - 1)];
		const FTrailSample& S1 = Samples[i];
		const FTrailSample& S2 = Samples[i + 1];
		const FTrailSample& S3 = Samples[FMath::Min(NumRaw - 1, i + 2)];

		const int32 EndStep = (i == NumRaw - 2) ? SubDivisionsPerSegment : (SubDivisionsPerSegment - 1);
		for (int32 Step = 0; Step <= EndStep; ++Step)
		{
			const float U = static_cast<float>(Step) / static_cast<float>(SubDivisionsPerSegment);
			const FVector HiltW = EvalCatmullRom(S0.HiltWorld, S1.HiltWorld, S2.HiltWorld, S3.HiltWorld, U);
			const FVector TipW  = EvalCatmullRom(S0.TipWorld,  S1.TipWorld,  S2.TipWorld,  S3.TipWorld,  U);
			const double SampleTime = FMath::Lerp(S1.TimeSec, S2.TimeSec, static_cast<double>(U));

			const float AgeFrac = FMath::Clamp(static_cast<float>(NowSec - SampleTime) / FMath::Max(0.01f, TrailLifetimeSeconds), 0.f, 1.f);
			const float ArcFrac = static_cast<float>(EvalRows.Num()) / static_cast<float>(FMath::Max(1, ActiveRows - 1));
			const float LifeFade = FMath::Pow(1.0f - AgeFrac, 0.85f);
			const float Envelope = LifeFade * (0.45f + 0.55f * ArcFrac);

			FEvalRow Row;
			Row.HiltL = InvCompXf.TransformPosition(HiltW);
			Row.TipL  = InvCompXf.TransformPosition(TipW);
			Row.ArcFrac = ArcFrac;
			Row.Envelope = Envelope;
			EvalRows.Add(Row);
		}
	}

	// Compute perpendicular air-wake cross-strip lofted around the outer 78% of the blade (ensures full screen visibility even dead edge-on!)
	const float CrossHalfThicknessCm = (bHeavyStyle ? 6.2f : 4.4f) * FMath::Clamp(WidthScale, 0.5f, 1.5f);
	for (int32 R = 0; R < EvalRows.Num(); ++R)
	{
		const FVector BladeDir = (EvalRows[R].TipL - EvalRows[R].HiltL).GetSafeNormal(SMALL_NUMBER, FVector::UpVector);
		const FVector PrevTip = EvalRows[FMath::Max(0, R - 1)].TipL;
		const FVector NextTip = EvalRows[FMath::Min(EvalRows.Num() - 1, R + 1)].TipL;
		const FVector SweepDir = (NextTip - PrevTip).GetSafeNormal(SMALL_NUMBER, FVector::RightVector);
		FVector CrossAxis = FVector::CrossProduct(BladeDir, SweepDir).GetSafeNormal();
		if (CrossAxis.IsNearlyZero())
		{
			CrossAxis = FVector::UpVector;
		}
		const FVector OuterMid = FMath::Lerp(EvalRows[R].HiltL, EvalRows[R].TipL, 0.76f);
		const float EdgeTaper = FMath::Sin(FMath::Clamp(EvalRows[R].ArcFrac, 0.f, 1.f) * PI * 0.85f + 0.15f * PI);
		const FVector HalfOff = CrossAxis * (CrossHalfThicknessCm * EdgeTaper);
		EvalRows[R].CrossLowL  = OuterMid - HalfOff;
		EvalRows[R].CrossHighL = OuterMid + HalfOff;
	}

	const FEvalRow LastRow = EvalRows.Last();
	auto AppendStrip = [&](bool bCrossStrip)
	{
		for (int32 R = 0; R < FixedRibbonRows; ++R)
		{
			if (R < EvalRows.Num())
			{
				const FEvalRow& Row = EvalRows[R];
				VerticesBuffer.Add(bCrossStrip ? Row.CrossLowL : Row.HiltL);
				VerticesBuffer.Add(bCrossStrip ? Row.CrossHighL : Row.TipL);
				NormalsBuffer.Add(FVector::UpVector);
				NormalsBuffer.Add(FVector::UpVector);
				UV0Buffer.Add(FVector2D(Row.ArcFrac, bCrossStrip ? 0.12f : 0.0f));
				UV0Buffer.Add(FVector2D(Row.ArcFrac, bCrossStrip ? 0.92f : 1.0f));
				ColorsBuffer.Add(FLinearColor(InnerColor.R, InnerColor.G, InnerColor.B, InnerColor.A * Row.Envelope));
				ColorsBuffer.Add(FLinearColor(TipColor.R, TipColor.G, TipColor.B, TipColor.A * Row.Envelope));
			}
			else
			{
				VerticesBuffer.Add(bCrossStrip ? LastRow.CrossLowL : LastRow.HiltL);
				VerticesBuffer.Add(bCrossStrip ? LastRow.CrossHighL : LastRow.TipL);
				NormalsBuffer.Add(FVector::UpVector);
				NormalsBuffer.Add(FVector::UpVector);
				UV0Buffer.Add(FVector2D(1.0f, 0.0f));
				UV0Buffer.Add(FVector2D(1.0f, 1.0f));
				ColorsBuffer.Add(FLinearColor(0.f, 0.f, 0.f, 0.f));
				ColorsBuffer.Add(FLinearColor(0.f, 0.f, 0.f, 0.f));
			}
		}
	};

	AppendStrip(false);
	AppendStrip(true);

	if (!bHasSection)
	{
		TArray<int32> Triangles;
		Triangles.Reserve((FixedRibbonRows - 1) * 6 * 2);
		for (int32 Strip = 0; Strip < 2; ++Strip)
		{
			const int32 StripVertOffset = Strip * VertsPerStrip;
			for (int32 R = 1; R < FixedRibbonRows; ++R)
			{
				const int32 PrevBase = StripVertOffset + (R - 1) * 2;
				const int32 CurBase  = StripVertOffset + R * 2;
				Triangles.Add(PrevBase);
				Triangles.Add(CurBase);
				Triangles.Add(PrevBase + 1);
				Triangles.Add(PrevBase + 1);
				Triangles.Add(CurBase);
				Triangles.Add(CurBase + 1);
			}
		}
		CreateMeshSection_LinearColor(0, VerticesBuffer, Triangles, NormalsBuffer, UV0Buffer, ColorsBuffer, TangentsBuffer, false);
		if (TrailMaterial)
		{
			SetMaterial(0, TrailMaterial);
		}
		bHasSection = true;
		++SectionCreateCount;
	}
	else
	{
		UpdateMeshSection_LinearColor(0, VerticesBuffer, NormalsBuffer, UV0Buffer, ColorsBuffer, TangentsBuffer);
	}
	SetVisibility(true);
}
