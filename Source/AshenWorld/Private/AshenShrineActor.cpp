// Copyright Ashen Spire. All Rights Reserved.

#include "AshenShrineActor.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"

namespace
{
	template <typename T>
	T* SafeLoadWorldPointAsset(const TCHAR* Pkg, const TCHAR* Obj)
	{
		return FPackageName::DoesPackageExist(Pkg) ? LoadObject<T>(nullptr, Obj) : nullptr;
	}
}

AAshenShrineActor::AAshenShrineActor()
{
	PrimaryActorTick.bCanEverTick = true;

	ShrineRoot = CreateDefaultSubobject<USceneComponent>(TEXT("ShrineRoot"));
	ShrineRoot->SetMobility(EComponentMobility::Movable);
	RootComponent = ShrineRoot;

	UStaticMesh* CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* SphereMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));

	PedestalMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PedestalMesh"));
	PedestalMesh->SetMobility(EComponentMobility::Movable);
	PedestalMesh->SetupAttachment(ShrineRoot);
	if (CubeMesh)
	{
		PedestalMesh->SetStaticMesh(CubeMesh);
	}

	FlameCrystalMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FlameCrystalMesh"));
	FlameCrystalMesh->SetMobility(EComponentMobility::Movable);
	FlameCrystalMesh->SetupAttachment(ShrineRoot);
	FlameCrystalMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (SphereMesh)
	{
		FlameCrystalMesh->SetStaticMesh(SphereMesh);
	}

	ShrineLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("ShrineLight"));
	ShrineLight->SetMobility(EComponentMobility::Movable);
	ShrineLight->SetupAttachment(ShrineRoot);
	ShrineLight->SetIntensityUnits(ELightUnits::Candelas);
	ShrineLight->SetSourceRadius(14.f);
	ShrineLight->SetSoftSourceRadius(24.f);
	ShrineLight->SetCastShadows(false);

	ConfigurePointMode(EAshenWorldPointMode::CampBedroll, true);
}

void AAshenShrineActor::ConfigurePointMode(EAshenWorldPointMode InMode, bool bInitiallyActivated)
{
	PointMode = InMode;
	bThresholdActivated = bInitiallyActivated;

	UStaticMesh* CubeMesh        = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* SphereMesh      = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UStaticMesh* CampMesh        = SafeLoadWorldPointAsset<UStaticMesh>(TEXT("/Game/Art/Meshes/Props/SM_Crypt_CampBedroll_01"),        TEXT("/Game/Art/Meshes/Props/SM_Crypt_CampBedroll_01.SM_Crypt_CampBedroll_01"));
	UStaticMesh* ThresholdMesh   = SafeLoadWorldPointAsset<UStaticMesh>(TEXT("/Game/Art/Meshes/Props/SM_Crypt_CrystalThreshold_01"),   TEXT("/Game/Art/Meshes/Props/SM_Crypt_CrystalThreshold_01.SM_Crypt_CrystalThreshold_01"));
	UStaticMesh* CrystalCoreMesh = SafeLoadWorldPointAsset<UStaticMesh>(TEXT("/Game/Art/Meshes/Props/SM_Crypt_CrystalCore_01"),        TEXT("/Game/Art/Meshes/Props/SM_Crypt_CrystalCore_01.SM_Crypt_CrystalCore_01"));
	UStaticMesh* SoulShardMesh   = SafeLoadWorldPointAsset<UStaticMesh>(TEXT("/Game/Art/Meshes/Props/SM_Prop_ClassSoulShard_01"),      TEXT("/Game/Art/Meshes/Props/SM_Prop_ClassSoulShard_01.SM_Prop_ClassSoulShard_01"));
	UStaticMesh* PortcullisMesh  = SafeLoadWorldPointAsset<UStaticMesh>(TEXT("/Game/Art/Meshes/Architecture/SM_Crypt_Portcullis_01"),  TEXT("/Game/Art/Meshes/Architecture/SM_Crypt_Portcullis_01.SM_Crypt_Portcullis_01"));

	UMaterialInterface* LeatherMat    = SafeLoadWorldPointAsset<UMaterialInterface>(TEXT("/Game/Art/Materials/MI_Ashen_WornLeather"),    TEXT("/Game/Art/Materials/MI_Ashen_WornLeather.MI_Ashen_WornLeather"));
	UMaterialInterface* TrimMat       = SafeLoadWorldPointAsset<UMaterialInterface>(TEXT("/Game/Art/Materials/MI_Ashen_StoneTrim"),      TEXT("/Game/Art/Materials/MI_Ashen_StoneTrim.MI_Ashen_StoneTrim"));
	UMaterialInterface* EmberWarmMat  = SafeLoadWorldPointAsset<UMaterialInterface>(TEXT("/Game/Art/Materials/MI_Ashen_Ember_Warm"),     TEXT("/Game/Art/Materials/MI_Ashen_Ember_Warm.MI_Ashen_Ember_Warm"));
	UMaterialInterface* SoulWispMat   = SafeLoadWorldPointAsset<UMaterialInterface>(TEXT("/Game/Art/Materials/MI_Ashen_SoulWisp"),       TEXT("/Game/Art/Materials/MI_Ashen_SoulWisp.MI_Ashen_SoulWisp"));
	UMaterialInterface* LatchLockMat  = SafeLoadWorldPointAsset<UMaterialInterface>(TEXT("/Game/Art/Materials/MI_Ashen_Latch_Locked"),   TEXT("/Game/Art/Materials/MI_Ashen_Latch_Locked.MI_Ashen_Latch_Locked"));
	UMaterialInterface* LatchOpenMat  = SafeLoadWorldPointAsset<UMaterialInterface>(TEXT("/Game/Art/Materials/MI_Ashen_Latch_Unlocked"), TEXT("/Game/Art/Materials/MI_Ashen_Latch_Unlocked.MI_Ashen_Latch_Unlocked"));
	UMaterialInterface* FallbackEmber = SafeLoadWorldPointAsset<UMaterialInterface>(TEXT("/Game/Art/Materials/M_Ashen_EmberGlow"),       TEXT("/Game/Art/Materials/M_Ashen_EmberGlow.M_Ashen_EmberGlow"));

	// Clear any prior material overrides so native StaticMesh slots apply cleanly
	PedestalMesh->EmptyOverrideMaterials();
	FlameCrystalMesh->EmptyOverrideMaterials();

	switch (PointMode)
	{
	case EAshenWorldPointMode::CampBedroll:
		// Grounded Climber's leather bedroll + pack + stone-ringed hearth firepit (CampBedroll mesh has embers built in!)
		InteractRadiusCm = 360.f;
		BaseCrystalZ = 22.f;
		BaseLightIntensity = 36.f;

		PedestalMesh->SetVisibility(true);
		PedestalMesh->SetCollisionProfileName(TEXT("BlockAll"));
		PedestalMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		if (CampMesh)
		{
			PedestalMesh->SetStaticMesh(CampMesh);
			PedestalMesh->SetRelativeLocation(FVector::ZeroVector);
			PedestalMesh->SetRelativeRotation(FRotator::ZeroRotator);
			PedestalMesh->SetRelativeScale3D(FVector::OneVector);

			// Subtle flickering flame tongue rising cleanly from the hearth firepit at (+112, 0, 22)
			FlameCrystalMesh->SetVisibility(true);
			FlameCrystalMesh->SetStaticMesh(CrystalCoreMesh ? CrystalCoreMesh : SphereMesh);
			FlameCrystalMesh->SetRelativeLocation(FVector(112.f, 0.f, BaseCrystalZ));
			FlameCrystalMesh->SetRelativeScale3D(CrystalCoreMesh ? FVector(0.24f, 0.24f, 0.20f) : FVector(0.26f));
			if (UMaterialInterface* Mat = EmberWarmMat ? EmberWarmMat : FallbackEmber)
			{
				FlameCrystalMesh->SetMaterial(0, Mat);
			}
		}
		else
		{
			PedestalMesh->SetStaticMesh(CubeMesh);
			PedestalMesh->SetRelativeLocation(FVector(0.f, 0.f, 10.f));
			PedestalMesh->SetRelativeScale3D(FVector(1.85f, 1.05f, 0.18f));
			if (LeatherMat) { PedestalMesh->SetMaterial(0, LeatherMat); }

			FlameCrystalMesh->SetVisibility(true);
			FlameCrystalMesh->SetStaticMesh(SphereMesh);
			FlameCrystalMesh->SetRelativeLocation(FVector(110.f, 0.f, 48.f));
			FlameCrystalMesh->SetRelativeScale3D(FVector(0.32f));
			if (FallbackEmber) { FlameCrystalMesh->SetMaterial(0, FallbackEmber); }
		}

		ShrineLight->SetRelativeLocation(FVector(112.f, 0.f, 92.f));
		ShrineLight->SetLightColor(FLinearColor(1.0f, 0.56f, 0.20f));
		ShrineLight->SetAttenuationRadius(780.f);
		ShrineLight->SetCastShadows(true);
		ShrineLight->SetIntensity(BaseLightIntensity);
		break;

	case EAshenWorldPointMode::CrystalThreshold:
		// Monumental Boss Vault Underway Threshold: carved octagonal Gothic altar + iron cradle + hovering faceted crystal spire
		InteractRadiusCm = 360.f;
		BaseCrystalZ = 186.f;

		PedestalMesh->SetVisibility(true);
		PedestalMesh->SetCollisionProfileName(TEXT("BlockAll"));
		PedestalMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		if (ThresholdMesh)
		{
			PedestalMesh->SetStaticMesh(ThresholdMesh);
			PedestalMesh->SetRelativeLocation(FVector::ZeroVector);
			PedestalMesh->SetRelativeRotation(FRotator::ZeroRotator);
			PedestalMesh->SetRelativeScale3D(FVector::OneVector);
		}
		else
		{
			PedestalMesh->SetStaticMesh(CubeMesh);
			PedestalMesh->SetRelativeLocation(FVector(0.f, 0.f, 48.f));
			PedestalMesh->SetRelativeScale3D(FVector(1.10f, 1.10f, 0.96f));
			if (TrimMat) { PedestalMesh->SetMaterial(0, TrimMat); }
		}

		FlameCrystalMesh->SetVisibility(true);
		if (CrystalCoreMesh)
		{
			FlameCrystalMesh->SetStaticMesh(CrystalCoreMesh);
			FlameCrystalMesh->SetRelativeLocation(FVector(0.f, 0.f, BaseCrystalZ));
			FlameCrystalMesh->SetRelativeScale3D(FVector(1.0f, 1.0f, 1.0f));
		}
		else
		{
			FlameCrystalMesh->SetStaticMesh(SphereMesh);
			FlameCrystalMesh->SetRelativeLocation(FVector(0.f, 0.f, 165.f));
			FlameCrystalMesh->SetRelativeScale3D(FVector(0.46f, 0.46f, 0.92f));
		}

		ShrineLight->SetRelativeLocation(FVector(0.f, 0.f, 210.f));
		ShrineLight->SetAttenuationRadius(960.f);
		ShrineLight->SetCastShadows(true);
		SetThresholdActivated(bInitiallyActivated);
		break;

	case EAshenWorldPointMode::SoulFragment:
		// Ethereal faceted soul shard hovering at the player's death spot (walk right through it to reclaim!)
		InteractRadiusCm = 220.f;
		BaseCrystalZ = 98.f;
		BaseLightIntensity = 42.f;

		PedestalMesh->SetVisibility(false);
		PedestalMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

		FlameCrystalMesh->SetVisibility(true);
		if (CrystalCoreMesh)
		{
			FlameCrystalMesh->SetStaticMesh(CrystalCoreMesh);
			FlameCrystalMesh->SetRelativeLocation(FVector(0.f, 0.f, BaseCrystalZ));
			FlameCrystalMesh->SetRelativeScale3D(FVector(0.46f, 0.46f, 0.48f));
		}
		else
		{
			FlameCrystalMesh->SetStaticMesh(SphereMesh);
			FlameCrystalMesh->SetRelativeLocation(FVector(0.f, 0.f, BaseCrystalZ));
			FlameCrystalMesh->SetRelativeScale3D(FVector(0.38f, 0.38f, 0.56f));
		}
		if (UMaterialInterface* Mat = SoulWispMat ? SoulWispMat : FallbackEmber)
		{
			FlameCrystalMesh->SetMaterial(0, Mat);
		}

		ShrineLight->SetRelativeLocation(FVector(0.f, 0.f, 115.f));
		ShrineLight->SetLightColor(FLinearColor(0.36f, 0.88f, 1.0f));
		ShrineLight->SetAttenuationRadius(680.f);
		ShrineLight->SetCastShadows(false);
		ShrineLight->SetIntensity(BaseLightIntensity);
		break;

	case EAshenWorldPointMode::ClassSoulShard:
		// Glowing faceted Class Soul-Shard dropped by a slain Rival Climber for [X] Multi-Class Relic absorption!
		InteractRadiusCm = 275.f;
		BaseCrystalZ = 76.f;
		BaseLightIntensity = 64.f;

		PedestalMesh->SetVisibility(false);
		PedestalMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

		FlameCrystalMesh->SetVisibility(true);
		if (SoulShardMesh)
		{
			FlameCrystalMesh->SetStaticMesh(SoulShardMesh);
			FlameCrystalMesh->SetRelativeLocation(FVector(0.f, 0.f, BaseCrystalZ));
			FlameCrystalMesh->SetRelativeScale3D(FVector(1.0f));
		}
		else
		{
			FlameCrystalMesh->SetStaticMesh(CrystalCoreMesh ? CrystalCoreMesh : SphereMesh);
			FlameCrystalMesh->SetRelativeLocation(FVector(0.f, 0.f, BaseCrystalZ));
			FlameCrystalMesh->SetRelativeScale3D(FVector(0.55f));
		}
		if (UMaterialInterface* Mat = SoulWispMat ? SoulWispMat : FallbackEmber)
		{
			FlameCrystalMesh->SetMaterial(0, Mat);
		}

		ShrineLight->SetRelativeLocation(FVector(0.f, 0.f, 118.f));
		ShrineLight->SetLightColor(FLinearColor(0.96f, 0.56f, 0.22f));
		ShrineLight->SetAttenuationRadius(720.f);
		ShrineLight->SetCastShadows(false);
		ShrineLight->SetIntensity(BaseLightIntensity);
		break;

	case EAshenWorldPointMode::ShortcutGate:
		// Forged wrought-iron spiked portcullis blocking the Jaquays loop doorway until unbarred from the +X (deep) side
		InteractRadiusCm = 280.f;
		BaseCrystalZ = 155.f;
		BaseLightIntensity = bInitiallyActivated ? 28.f : 20.f;

		PedestalMesh->SetVisibility(true);
		if (PortcullisMesh)
		{
			PedestalMesh->SetStaticMesh(PortcullisMesh);
			// Bottom-center pivot Z=0 when closed; Z=332 lifts portcullis spikes completely clear above the 320 cm doorway lintel!
			PedestalMesh->SetRelativeLocation(FVector(0.f, 0.f, bInitiallyActivated ? 332.f : 0.f));
			PedestalMesh->SetRelativeRotation(FRotator::ZeroRotator);
			PedestalMesh->SetRelativeScale3D(FVector::OneVector);
		}
		else
		{
			PedestalMesh->SetStaticMesh(CubeMesh);
			PedestalMesh->SetRelativeLocation(FVector(0.f, 0.f, bInitiallyActivated ? 475.f : 155.f));
			PedestalMesh->SetRelativeScale3D(FVector(0.24f, 2.75f, 3.10f));
			if (TrimMat) { PedestalMesh->SetMaterial(0, TrimMat); }
		}

		if (bInitiallyActivated)
		{
			PedestalMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		else
		{
			PedestalMesh->SetCollisionProfileName(TEXT("BlockAll"));
			PedestalMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		}

		// Glowing faceted crystal latch seal mounted on the +X (deep unlock) jamb
		FlameCrystalMesh->SetVisibility(true);
		if (CrystalCoreMesh)
		{
			FlameCrystalMesh->SetStaticMesh(CrystalCoreMesh);
			FlameCrystalMesh->SetRelativeLocation(FVector(40.f, 128.f, 132.f));
			FlameCrystalMesh->SetRelativeScale3D(FVector(0.22f, 0.22f, 0.20f));
		}
		else
		{
			FlameCrystalMesh->SetStaticMesh(SphereMesh);
			FlameCrystalMesh->SetRelativeLocation(FVector(42.f, 118.f, 128.f));
			FlameCrystalMesh->SetRelativeScale3D(FVector(0.22f));
		}
		if (UMaterialInterface* LatchMat = bInitiallyActivated
			? (LatchOpenMat ? LatchOpenMat : FallbackEmber)
			: (LatchLockMat ? LatchLockMat : FallbackEmber))
		{
			FlameCrystalMesh->SetMaterial(0, LatchMat);
		}

		ShrineLight->SetRelativeLocation(FVector(55.f, 0.f, 175.f));
		ShrineLight->SetLightColor(bInitiallyActivated ? FLinearColor(0.35f, 0.96f, 0.52f) : FLinearColor(1.0f, 0.50f, 0.14f));
		ShrineLight->SetAttenuationRadius(540.f);
		ShrineLight->SetCastShadows(false);
		ShrineLight->SetIntensity(BaseLightIntensity);
		break;
	}
}

bool AAshenShrineActor::IsActorOnUnlockSide(const AActor* Actor) const
{
	if (!Actor)
	{
		return false;
	}
	const FVector ToActor = Actor->GetActorLocation() - GetActorLocation();
	return FVector::DotProduct(ToActor, GetActorForwardVector()) >= -15.f;
}

bool AAshenShrineActor::UnlockShortcutGate()
{
	if (PointMode != EAshenWorldPointMode::ShortcutGate || bThresholdActivated)
	{
		return false;
	}

	bThresholdActivated = true;
	if (PedestalMesh)
	{
		// Disable collision and lift the spiked portcullis completely clear above the 320 cm doorway opening
		PedestalMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		const bool bUsingPortcullis = PedestalMesh->GetStaticMesh() && PedestalMesh->GetStaticMesh()->GetName().Contains(TEXT("Portcullis"));
		PedestalMesh->SetRelativeLocation(FVector(0.f, 0.f, bUsingPortcullis ? 332.f : 475.f));
	}
	if (FlameCrystalMesh)
	{
		if (UMaterialInterface* OpenMat = SafeLoadWorldPointAsset<UMaterialInterface>(TEXT("/Game/Art/Materials/MI_Ashen_Latch_Unlocked"), TEXT("/Game/Art/Materials/MI_Ashen_Latch_Unlocked.MI_Ashen_Latch_Unlocked")))
		{
			FlameCrystalMesh->SetMaterial(0, OpenMat);
		}
	}
	if (ShrineLight)
	{
		BaseLightIntensity = 30.f;
		ShrineLight->SetLightColor(FLinearColor(0.35f, 0.96f, 0.52f));
		ShrineLight->SetIntensity(BaseLightIntensity);
	}
	return true;
}

void AAshenShrineActor::ConfigureClassSoulShard(FName InClassShardId, const FString& InClassDisplayName)
{
	ClassShardId = InClassShardId;
	ClassShardDisplayName = InClassDisplayName;
	ConfigurePointMode(EAshenWorldPointMode::ClassSoulShard, true);

	// Color-code Rival Class Shards: fiery amber-crimson for Pyromancer, luminous azure-gold for Knight!
	const bool bIsPyro = InClassShardId.ToString().Contains(TEXT("Pyro"));
	if (ShrineLight)
	{
		ShrineLight->SetLightColor(bIsPyro ? FLinearColor(1.0f, 0.34f, 0.10f) : FLinearColor(0.32f, 0.82f, 1.0f));
	}
	if (FlameCrystalMesh)
	{
		const TCHAR* MatPkg = bIsPyro ? TEXT("/Game/Art/Materials/MI_Ashen_Ember_Crimson") : TEXT("/Game/Art/Materials/MI_Ashen_SoulWisp");
		const TCHAR* MatObj = bIsPyro ? TEXT("/Game/Art/Materials/MI_Ashen_Ember_Crimson.MI_Ashen_Ember_Crimson") : TEXT("/Game/Art/Materials/MI_Ashen_SoulWisp.MI_Ashen_SoulWisp");
		if (UMaterialInterface* Mat = SafeLoadWorldPointAsset<UMaterialInterface>(MatPkg, MatObj))
		{
			FlameCrystalMesh->SetMaterial(0, Mat);
		}
	}
}

void AAshenShrineActor::SetThresholdActivated(bool bNewActivated)
{
	bThresholdActivated = bNewActivated;
	if (PointMode != EAshenWorldPointMode::CrystalThreshold || !ShrineLight)
	{
		return;
	}

	UMaterialInterface* ActiveMat  = SafeLoadWorldPointAsset<UMaterialInterface>(TEXT("/Game/Art/Materials/MI_Ashen_Crystal_Active"),  TEXT("/Game/Art/Materials/MI_Ashen_Crystal_Active.MI_Ashen_Crystal_Active"));
	UMaterialInterface* DormantMat = SafeLoadWorldPointAsset<UMaterialInterface>(TEXT("/Game/Art/Materials/MI_Ashen_Crystal_Dormant"), TEXT("/Game/Art/Materials/MI_Ashen_Crystal_Dormant.MI_Ashen_Crystal_Dormant"));
	UMaterialInterface* Fallback   = SafeLoadWorldPointAsset<UMaterialInterface>(TEXT("/Game/Art/Materials/M_Ashen_EmberGlow"),        TEXT("/Game/Art/Materials/M_Ashen_EmberGlow.M_Ashen_EmberGlow"));

	if (bThresholdActivated)
	{
		if (FlameCrystalMesh)
		{
			if (UMaterialInterface* M = ActiveMat ? ActiveMat : Fallback) { FlameCrystalMesh->SetMaterial(0, M); }
		}
		BaseLightIntensity = 55.f;
		ShrineLight->SetLightColor(FLinearColor(0.24f, 0.84f, 1.0f));
		ShrineLight->SetIntensity(BaseLightIntensity);
	}
	else
	{
		if (FlameCrystalMesh)
		{
			if (UMaterialInterface* M = DormantMat ? DormantMat : Fallback) { FlameCrystalMesh->SetMaterial(0, M); }
		}
		BaseLightIntensity = 14.f;
		ShrineLight->SetLightColor(FLinearColor(0.28f, 0.34f, 0.56f));
		ShrineLight->SetIntensity(BaseLightIntensity);
	}
}

void AAshenShrineActor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	HoverTime += DeltaTime;
	if (FlameCrystalMesh)
	{
		if (PointMode == EAshenWorldPointMode::CampBedroll)
		{
			const float Flicker = 0.22f + 0.04f * FMath::Sin(HoverTime * 7.8f);
			FlameCrystalMesh->SetRelativeScale3D(FVector(Flicker, Flicker, Flicker * 0.92f));
			FlameCrystalMesh->SetRelativeRotation(FRotator(0.f, HoverTime * 28.f, 0.f));
		}
		else if (PointMode == EAshenWorldPointMode::ShortcutGate)
		{
			const float LeverPulse = 0.21f + 0.025f * FMath::Sin(HoverTime * 4.4f);
			FlameCrystalMesh->SetRelativeScale3D(FVector(LeverPulse, LeverPulse, LeverPulse));
			FlameCrystalMesh->SetRelativeRotation(FRotator(0.f, HoverTime * 32.f, 0.f));
		}
		else
		{
			const float Amp = (PointMode == EAshenWorldPointMode::SoulFragment) ? 14.f : (bThresholdActivated ? 12.f : 3.5f);
			const float BobZ = BaseCrystalZ + FMath::Sin(HoverTime * 2.4f) * Amp;
			FlameCrystalMesh->SetRelativeLocation(FVector(0.f, 0.f, BobZ));
			FlameCrystalMesh->SetRelativeRotation(FRotator(0.f, HoverTime * (bThresholdActivated ? 52.f : 12.f), 0.f));
		}
	}
	if (ShrineLight)
	{
		const float Pulse = 0.88f + 0.12f * FMath::Sin(HoverTime * 5.2f);
		ShrineLight->SetIntensity(BaseLightIntensity * Pulse);
	}
}

bool AAshenShrineActor::IsActorInInteractRange(const AActor* Actor) const
{
	if (!Actor)
	{
		return false;
	}
	return FVector::DistSquared(GetActorLocation(), Actor->GetActorLocation()) <= FMath::Square(InteractRadiusCm);
}
