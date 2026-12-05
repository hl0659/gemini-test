// Copyright Ashen Spire. All Rights Reserved.

#include "AshenTorchActor.h"
#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Misc/PackageName.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"

AAshenTorchActor::AAshenTorchActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	SconceMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SconceMesh"));
	SetRootComponent(SconceMesh);
	SconceMesh->SetMobility(EComponentMobility::Static);
	SconceMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// Anchored cleanly inside the forged iron fire-cage coal bed (27.42, 0.0, 22.82)
	FlameMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FlameMesh"));
	FlameMesh->SetupAttachment(SconceMesh);
	FlameMesh->SetMobility(EComponentMobility::Movable);
	FlameMesh->SetRelativeLocation(FVector(27.4f, 0.f, 22.5f));
	FlameMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FlameMesh->SetCastShadow(false);

	SmokeMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SmokeMesh"));
	SmokeMesh->SetupAttachment(SconceMesh);
	SmokeMesh->SetMobility(EComponentMobility::Movable);
	SmokeMesh->SetRelativeLocation(FVector(27.4f, 0.f, 22.5f));
	SmokeMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SmokeMesh->SetCastShadow(false);

	HeatHazeMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HeatHazeMesh"));
	HeatHazeMesh->SetupAttachment(SconceMesh);
	HeatHazeMesh->SetMobility(EComponentMobility::Movable);
	HeatHazeMesh->SetRelativeLocation(FVector(27.4f, 0.f, 22.5f));
	HeatHazeMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HeatHazeMesh->SetCastShadow(false);

	// Soft large-source-radius light offset 56 cm out from wall plane so stone bricks NEVER blow out!
	TorchLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("TorchLight"));
	TorchLight->SetupAttachment(SconceMesh);
	TorchLight->SetMobility(EComponentMobility::Movable);
	TorchLight->SetRelativeLocation(BaseLightLocalOffset);
	TorchLight->SetIntensityUnits(ELightUnits::Candelas);
	TorchLight->SetLightColor(FLinearColor(1.f, 1.f, 1.f, 1.f));
	TorchLight->bUseTemperature = true;
	TorchLight->SetCastShadows(true);

	EmberVFX = CreateDefaultSubobject<UNiagaraComponent>(TEXT("EmberVFX"));
	EmberVFX->SetupAttachment(SconceMesh);
	EmberVFX->SetRelativeLocation(FVector(27.8f, 0.f, 34.0f));
	EmberVFX->bAutoActivate = true;

	FireAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("FireAudio"));
	FireAudio->SetupAttachment(SconceMesh);
	FireAudio->SetRelativeLocation(FVector(27.5f, 0.f, 28.0f));
	FireAudio->bAutoActivate = false;
	FireAudio->SetVolumeMultiplier(0.28f);
}

void AAshenTorchActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	EnsureDefaultAssets();
	ApplyTorchSettings();
}

void AAshenTorchActor::BeginPlay()
{
	Super::BeginPlay();
	EnsureDefaultAssets();
	ApplyTorchSettings();

	// Unique deterministic flicker phase per world location so neighboring torches never pulse identically
	const FVector L = GetActorLocation();
	FlickerPhase = FMath::Fmod(FMath::Abs(L.X * 0.013f + L.Y * 0.029f + L.Z * 0.017f), 62.83f);

	if (bLit && FireAudio && !IsRunningCommandlet() && FireAudio->GetSound())
	{
		FireAudio->Play();
	}
}

void AAshenTorchActor::EnsureDefaultAssets()
{
	auto LoadMeshIfMissing = [](UStaticMeshComponent* Comp, const TCHAR* AssetPath)
	{
		if (Comp && !Comp->GetStaticMesh())
		{
			const FSoftObjectPath Path(AssetPath);
			if (FPackageName::DoesPackageExist(Path.GetLongPackageName()))
			{
				if (UStaticMesh* M = Cast<UStaticMesh>(Path.TryLoad()))
				{
					Comp->SetStaticMesh(M);
				}
			}
		}
	};

	LoadMeshIfMissing(SconceMesh,   TEXT("/Game/Art/Meshes/DungeonV5/SM_DungeonV5_IronTorchSconce_01.SM_DungeonV5_IronTorchSconce_01"));
	LoadMeshIfMissing(FlameMesh,    TEXT("/Game/Art/Meshes/VFX/SM_TorchFlame_4KQuad.SM_TorchFlame_4KQuad"));
	LoadMeshIfMissing(SmokeMesh,    TEXT("/Game/Art/Meshes/VFX/SM_TorchSmoke_Quad.SM_TorchSmoke_Quad"));
	LoadMeshIfMissing(HeatHazeMesh, TEXT("/Game/Art/Meshes/VFX/SM_TorchHeatHaze_Quad.SM_TorchHeatHaze_Quad"));

	if (EmberVFX && FApp::CanEverRender() && !EmberVFX->GetAsset())
	{
		const FSoftObjectPath VfxPath(TEXT("/Game/Art/VFX/NS_Ashen_Torch_Embers.NS_Ashen_Torch_Embers"));
		if (FPackageName::DoesPackageExist(VfxPath.GetLongPackageName()))
		{
			if (UNiagaraSystem* Sys = Cast<UNiagaraSystem>(VfxPath.TryLoad()))
			{
				EmberVFX->SetAsset(Sys);
			}
		}
	}

	if (FireAudio && !IsRunningCommandlet() && !FireAudio->GetSound())
	{
		const FSoftObjectPath SfxPath(TEXT("/Game/Audio/MetaSounds/MS_Ashen_BrazierLoop.MS_Ashen_BrazierLoop"));
		if (FPackageName::DoesPackageExist(SfxPath.GetLongPackageName()))
		{
			if (USoundBase* Sfx = Cast<USoundBase>(SfxPath.TryLoad()))
			{
				FireAudio->SetSound(Sfx);
			}
		}
	}
}

void AAshenTorchActor::ApplyTorchSettings()
{
	auto ApplyVfxMesh = [this](UStaticMeshComponent* Comp)
	{
		if (Comp)
		{
			Comp->SetVisibility(bLit, true);
			Comp->SetRelativeScale3D(FVector(FlameScale));
		}
	};
	ApplyVfxMesh(FlameMesh);
	ApplyVfxMesh(SmokeMesh);
	ApplyVfxMesh(HeatHazeMesh);
	if (EmberVFX)
	{
		EmberVFX->SetVisibility(bLit);
		if (!bLit)
		{
			EmberVFX->Deactivate();
		}
		else if (FApp::CanEverRender())
		{
			EmberVFX->Activate(false);
		}
	}
	if (TorchLight)
	{
		TorchLight->SetVisibility(bLit);
		TorchLight->SetIntensityUnits(ELightUnits::Candelas);
		TorchLight->SetIntensity(bLit ? BaseIntensityCd : 0.f);
		TorchLight->SetAttenuationRadius(LightRadiusCm);
		TorchLight->SetSourceRadius(LightSourceRadiusCm);
		TorchLight->SetSoftSourceRadius(LightSourceRadiusCm * 1.6f);
		TorchLight->bUseTemperature = true;
		TorchLight->SetTemperature(BaseTemperatureK);
		TorchLight->SetLightColor(FLinearColor(1.f, 1.f, 1.f, 1.f));
		TorchLight->SetVolumetricScatteringIntensity(VolumetricScatter);
		TorchLight->SetRelativeLocation(BaseLightLocalOffset);
	}
}

void AAshenTorchActor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!bLit || !TorchLight)
	{
		return;
	}

	FlickerElapsed += DeltaTime;
	const float T = FlickerElapsed + FlickerPhase;

	// Multi-frequency organic pitch-flame flicker (never mechanical sine pulsing!)
	const float Wave =
		0.52f * FMath::Sin(T * 5.7f) +
		0.31f * FMath::Sin(T * 12.3f + 1.4f) +
		0.17f * FMath::Sin(T * 21.1f + 3.8f);

	const float SlowGust = 0.5f * FMath::Sin(T * 1.9f + 0.7f);
	const float Mult = 1.0f + (Wave * 0.72f + SlowGust * 0.28f) * FlickerIntensityAmp;

	TorchLight->SetIntensity(FMath::Max(1.0f, BaseIntensityCd * Mult));
	TorchLight->SetTemperature(FMath::Clamp(BaseTemperatureK + Wave * 75.f, 1750.f, 2400.f));

	// Subtle 1.5 cm dancing firelight sway makes megalith stone shadows breathe alive!
	const FVector Sway(
		FMath::Sin(T * 7.1f) * 1.2f,
		FMath::Cos(T * 8.9f) * 1.5f,
		FMath::Sin(T * 11.4f) * 1.1f);
	TorchLight->SetRelativeLocation(BaseLightLocalOffset + Sway);
}
