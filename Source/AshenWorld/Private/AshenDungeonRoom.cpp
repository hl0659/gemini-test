// Copyright Ashen Spire. All Rights Reserved.

#include "AshenDungeonRoom.h"
#include "AshenDungeonLayoutGenerator.h"
#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "Misc/PackageName.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"

namespace
{
	template <typename T>
	T* SafeLoadAshenAsset(const TCHAR* PkgPath, const TCHAR* ObjPath)
	{
		if (FPackageName::DoesPackageExist(PkgPath))
		{
			return LoadObject<T>(nullptr, ObjPath);
		}
		return nullptr;
	}

	UMaterialInterface* SafeLoadAshenMat(const TCHAR* PkgPath, const TCHAR* ObjPath)
	{
		return SafeLoadAshenAsset<UMaterialInterface>(PkgPath, ObjPath);
	}

	UStaticMesh* SafeLoadAshenMesh(const TCHAR* PkgPath, const TCHAR* ObjPath)
	{
		return SafeLoadAshenAsset<UStaticMesh>(PkgPath, ObjPath);
	}
}

AAshenDungeonRoom::AAshenDungeonRoom()
{
	PrimaryActorTick.bCanEverTick = false;

	RoomRoot = CreateDefaultSubobject<USceneComponent>(TEXT("RoomRoot"));
	RoomRoot->SetMobility(EComponentMobility::Movable);
	RootComponent = RoomRoot;

	CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));

	// Load Stage 2 Modular Gothic & Crypt Nanite Kit
	GothicWallBayMesh      = SafeLoadAshenMesh(TEXT("/Game/Art/Meshes/Architecture/SM_Gothic_WallBay_01"),    TEXT("/Game/Art/Meshes/Architecture/SM_Gothic_WallBay_01.SM_Gothic_WallBay_01"));
	GothicPillarMesh       = SafeLoadAshenMesh(TEXT("/Game/Art/Meshes/Architecture/SM_Gothic_Pillar_01"),     TEXT("/Game/Art/Meshes/Architecture/SM_Gothic_Pillar_01.SM_Gothic_Pillar_01"));
	GothicGateArchMesh     = SafeLoadAshenMesh(TEXT("/Game/Art/Meshes/Architecture/SM_Gothic_GateArch_01"),   TEXT("/Game/Art/Meshes/Architecture/SM_Gothic_GateArch_01.SM_Gothic_GateArch_01"));
	GothicBrazierMesh      = SafeLoadAshenMesh(TEXT("/Game/Art/Meshes/Props/SM_Gothic_Brazier_01"),           TEXT("/Game/Art/Meshes/Props/SM_Gothic_Brazier_01.SM_Gothic_Brazier_01"));
	GothicPewMesh          = SafeLoadAshenMesh(TEXT("/Game/Art/Meshes/Props/SM_Prop_GothicPew_01"),           TEXT("/Game/Art/Meshes/Props/SM_Prop_GothicPew_01.SM_Prop_GothicPew_01"));
	CryptDoorArchMesh      = SafeLoadAshenMesh(TEXT("/Game/Art/Meshes/Architecture/SM_Crypt_DoorArch_01"),    TEXT("/Game/Art/Meshes/Architecture/SM_Crypt_DoorArch_01.SM_Crypt_DoorArch_01"));
	CryptVaultRibMesh      = SafeLoadAshenMesh(TEXT("/Game/Art/Meshes/Architecture/SM_Crypt_VaultRib_01"),    TEXT("/Game/Art/Meshes/Architecture/SM_Crypt_VaultRib_01.SM_Crypt_VaultRib_01"));
	CryptBalustradeMesh    = SafeLoadAshenMesh(TEXT("/Game/Art/Meshes/Architecture/SM_Crypt_Balustrade_01"),  TEXT("/Game/Art/Meshes/Architecture/SM_Crypt_Balustrade_01.SM_Crypt_Balustrade_01"));
	CryptWallSconceMesh    = SafeLoadAshenMesh(TEXT("/Game/Art/Meshes/Props/SM_Crypt_WallSconce_01"),         TEXT("/Game/Art/Meshes/Props/SM_Crypt_WallSconce_01.SM_Crypt_WallSconce_01"));
	CryptCampBedrollMesh   = SafeLoadAshenMesh(TEXT("/Game/Art/Meshes/Props/SM_Crypt_CampBedroll_01"),        TEXT("/Game/Art/Meshes/Props/SM_Crypt_CampBedroll_01.SM_Crypt_CampBedroll_01"));
	CryptMonolithShardMesh = SafeLoadAshenMesh(TEXT("/Game/Art/Meshes/Props/SM_Crypt_MonolithShard_01"),      TEXT("/Game/Art/Meshes/Props/SM_Crypt_MonolithShard_01.SM_Crypt_MonolithShard_01"));

	// Stage 2 Pillar 2: Live Niagara Fire VFX & Spatialized MetaSound Brazier Ambience
	BrazierFireVFX     = SafeLoadAshenAsset<UNiagaraSystem>(TEXT("/Game/Art/VFX/NS_Ashen_Brazier_Fire"),          TEXT("/Game/Art/VFX/NS_Ashen_Brazier_Fire.NS_Ashen_Brazier_Fire"));
	TorchFlameVFX      = SafeLoadAshenAsset<UNiagaraSystem>(TEXT("/Game/Art/VFX/NS_Ashen_Torch_Flame"),           TEXT("/Game/Art/VFX/NS_Ashen_Torch_Flame.NS_Ashen_Torch_Flame"));
	BrazierFireLoopSFX = SafeLoadAshenAsset<USoundBase>(TEXT("/Game/Audio/MetaSounds/MS_Ashen_BrazierLoop"),      TEXT("/Game/Audio/MetaSounds/MS_Ashen_BrazierLoop.MS_Ashen_BrazierLoop"));
}

UStaticMeshComponent* AAshenDungeonRoom::AddBoxBlock(
	const FName& Name,
	const FVector& LocalCenter,
	const FVector& SizeCm,
	UMaterialInterface* Material,
	const FRotator& LocalRot,
	bool bEnableCollision)
{
	if (SizeCm.X <= 1.f || SizeCm.Y <= 1.f || SizeCm.Z <= 1.f)
	{
		return nullptr;
	}

	UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(this, Name);
	if (!Comp)
	{
		return nullptr;
	}

	Comp->SetMobility(EComponentMobility::Movable);
	Comp->SetupAttachment(RoomRoot);
	if (CubeMesh)
	{
		Comp->SetStaticMesh(CubeMesh);
	}
	if (Material)
	{
		Comp->SetMaterial(0, Material);
	}

	Comp->SetRelativeLocation(LocalCenter);
	Comp->SetRelativeRotation(LocalRot);
	Comp->SetRelativeScale3D(SizeCm / 100.f);

	if (bEnableCollision)
	{
		Comp->SetCollisionProfileName(TEXT("BlockAll"));
		Comp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Comp->SetCanEverAffectNavigation(true);
	}
	else
	{
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCanEverAffectNavigation(false);
	}

	Comp->RegisterComponent();
	BuiltMeshComponents.Add(Comp);
	return Comp;
}

UStaticMeshComponent* AAshenDungeonRoom::AddMeshProp(
	const FName& Name,
	UStaticMesh* Mesh,
	const FVector& LocalPos,
	const FRotator& LocalRot,
	const FVector& LocalScale,
	bool bEnableCollision,
	UMaterialInterface* OverrideMat0,
	int32 OverrideSlot)
{
	if (!Mesh)
	{
		return nullptr;
	}

	UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(this, Name);
	if (!Comp)
	{
		return nullptr;
	}

	Comp->SetMobility(EComponentMobility::Movable);
	Comp->SetupAttachment(RoomRoot);
	Comp->SetStaticMesh(Mesh);
	if (OverrideMat0)
	{
		Comp->SetMaterial(OverrideSlot, OverrideMat0);
	}

	Comp->SetRelativeLocation(LocalPos);
	Comp->SetRelativeRotation(LocalRot);
	Comp->SetRelativeScale3D(LocalScale);

	if (bEnableCollision)
	{
		Comp->SetCollisionProfileName(TEXT("BlockAll"));
		Comp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Comp->SetCanEverAffectNavigation(true);
	}
	else
	{
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCanEverAffectNavigation(false);
	}

	Comp->RegisterComponent();
	BuiltMeshComponents.Add(Comp);

	// Stage 2 Pillar 2: Mount live Niagara flame VFX whenever rendering is active (PIE + DX12 -RenderOffScreen QA!),
	// and spatialized crackling MetaSound during real gameplay.
	if (FApp::CanEverRender())
	{
		if (Mesh == GothicBrazierMesh)
		{
			const FVector FirePos = LocalPos + FVector(0.f, 0.f, 118.f * LocalScale.Z);
			if (BrazierFireVFX)
			{
				if (UNiagaraComponent* FireComp = NewObject<UNiagaraComponent>(this, FName(*FString::Printf(TEXT("%s_FireVFX"), *Name.ToString()))))
				{
					FireComp->SetMobility(EComponentMobility::Movable);
					FireComp->SetupAttachment(RoomRoot);
					FireComp->SetRelativeLocation(FirePos);
					FireComp->SetAsset(BrazierFireVFX);
					FireComp->bAutoActivate = true;
					FireComp->RegisterComponent();
					BuiltNiagaraComponents.Add(FireComp);
				}
			}
			if (!IsRunningCommandlet() && BrazierFireLoopSFX)
			{
				if (UAudioComponent* AudioComp = NewObject<UAudioComponent>(this, FName(*FString::Printf(TEXT("%s_FireSFX"), *Name.ToString()))))
				{
					AudioComp->SetupAttachment(RoomRoot);
					AudioComp->SetRelativeLocation(FirePos);
					AudioComp->SetSound(BrazierFireLoopSFX);
					AudioComp->bAutoActivate = true;
					AudioComp->bAllowSpatialization = true;
					AudioComp->SetVolumeMultiplier(0.55f);
					AudioComp->RegisterComponent();
					BuiltAudioComponents.Add(AudioComp);
				}
			}
		}
		else if (Mesh == CryptWallSconceMesh && TorchFlameVFX)
		{
			const FVector FlamePos = LocalPos + LocalRot.RotateVector(FVector(22.f, 0.f, 24.f));
			if (UNiagaraComponent* FlameComp = NewObject<UNiagaraComponent>(this, FName(*FString::Printf(TEXT("%s_FlameVFX"), *Name.ToString()))))
			{
				FlameComp->SetMobility(EComponentMobility::Movable);
				FlameComp->SetupAttachment(RoomRoot);
				FlameComp->SetRelativeLocation(FlamePos);
				FlameComp->SetAsset(TorchFlameVFX);
				FlameComp->bAutoActivate = true;
				FlameComp->RegisterComponent();
				BuiltNiagaraComponents.Add(FlameComp);
			}
		}
	}

	return Comp;
}

void AAshenDungeonRoom::AddRoomLight(
	const FName& Name,
	const FVector& LocalPos,
	const FLinearColor& Color,
	float Intensity,
	float Radius,
	bool bCastShadows)
{
	UPointLightComponent* Light = NewObject<UPointLightComponent>(this, Name);
	if (!Light)
	{
		return;
	}
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetupAttachment(RoomRoot);
	Light->SetRelativeLocation(LocalPos);
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetLightColor(Color);
	Light->SetIntensity(Intensity);
	Light->SetAttenuationRadius(Radius);
	Light->SetSourceRadius(16.f);
	Light->SetSoftSourceRadius(24.f);
	Light->SetCastShadows(bCastShadows);
	Light->RegisterComponent();
	BuiltLights.Add(Light);
}

void AAshenDungeonRoom::BuildFromLayoutNode(const FAshenPlacedRoomNode& InNode)
{
	LayoutNode = InNode;
	bIsCleared = (InNode.EncounterSpawns.Num() == 0);
	SetActorTransform(InNode.WorldTransform);

	const FAshenRoomArchetypeSpec Spec = FAshenDungeonLayoutGenerator::GetArchetypeSpec(InNode.Archetype);

	// Prefer Stage 2 World-Aligned Multi-Biome PBR Material Instances (zero UV stretch on structural slabs)
	UMaterialInterface* FloorMat = SafeLoadAshenMat(TEXT("/Game/Art/Materials/MI_Ashen_CryptFloor_Damp"), TEXT("/Game/Art/Materials/MI_Ashen_CryptFloor_Damp.MI_Ashen_CryptFloor_Damp"));
	if (!FloorMat) { FloorMat = SafeLoadAshenMat(TEXT("/Game/Art/Materials/MI_Ashen_CathedralFloor"), TEXT("/Game/Art/Materials/MI_Ashen_CathedralFloor.MI_Ashen_CathedralFloor")); }

	UMaterialInterface* WallMat = SafeLoadAshenMat(TEXT("/Game/Art/Materials/MI_Ashen_CryptWall"), TEXT("/Game/Art/Materials/MI_Ashen_CryptWall.MI_Ashen_CryptWall"));
	if (!WallMat) { WallMat = SafeLoadAshenMat(TEXT("/Game/Art/Materials/MI_Ashen_StoneAshlar"), TEXT("/Game/Art/Materials/MI_Ashen_StoneAshlar.MI_Ashen_StoneAshlar")); }

	UMaterialInterface* CeilingMat = SafeLoadAshenMat(TEXT("/Game/Art/Materials/MI_Ashen_CryptCeiling"), TEXT("/Game/Art/Materials/MI_Ashen_CryptCeiling.MI_Ashen_CryptCeiling"));
	if (!CeilingMat) { CeilingMat = WallMat; }

	UMaterialInterface* TrimMat = SafeLoadAshenMat(TEXT("/Game/Art/Materials/MI_Ashen_CryptTrim_World"), TEXT("/Game/Art/Materials/MI_Ashen_CryptTrim_World.MI_Ashen_CryptTrim_World"));
	if (!TrimMat) { TrimMat = SafeLoadAshenMat(TEXT("/Game/Art/Materials/MI_Ashen_StoneTrim"), TEXT("/Game/Art/Materials/MI_Ashen_StoneTrim.MI_Ashen_StoneTrim")); }

	UMaterialInterface* MossMat = SafeLoadAshenMat(TEXT("/Game/Art/Materials/MI_Ashen_CryptMossStone"), TEXT("/Game/Art/Materials/MI_Ashen_CryptMossStone.MI_Ashen_CryptMossStone"));
	UMaterialInterface* EmberMat = SafeLoadAshenMat(TEXT("/Game/Art/Materials/MI_Ashen_Ember_Warm"), TEXT("/Game/Art/Materials/MI_Ashen_Ember_Warm.MI_Ashen_Ember_Warm"));
	if (!EmberMat) { EmberMat = SafeLoadAshenMat(TEXT("/Game/Art/Materials/M_Ashen_EmberGlow"), TEXT("/Game/Art/Materials/M_Ashen_EmberGlow.M_Ashen_EmberGlow")); }

	const float LenX = Spec.Dimensions.X;
	const float LenY = Spec.Dimensions.Y;
	const float CeilZ = Spec.Dimensions.Z;
	const float SlabThickness = 40.f;

	// 1. Floor & Ceiling (World-aligned damp flagstone / highland mossy entrance threshold)
	if (InNode.Archetype == EAshenRoomArchetype::Stairwell)
	{
		BuildStairwellGeometry(Spec, FloorMat, TrimMat);
	}
	else if (InNode.Archetype == EAshenRoomArchetype::VerticalAtrium)
	{
		BuildVerticalAtriumGeometry(Spec, FloorMat, TrimMat);
	}
	else
	{
		AddBoxBlock(TEXT("Floor"), FVector(0.f, 0.f, -SlabThickness * 0.5f), FVector(LenX, LenY, SlabThickness), FloorMat);
	}

	AddBoxBlock(TEXT("Ceiling"), FVector(0.f, 0.f, CeilZ + SlabThickness * 0.5f), FVector(LenX, LenY, SlabThickness), CeilingMat);

	// 2. Four Cardinal Walls with Exact Connected Doorway Openings, Sealed Dead-Ends & Gothic Wall/Arch Dressing
	const EAshenCardinalWall AllWalls[4] = {
		EAshenCardinalWall::North,
		EAshenCardinalWall::East,
		EAshenCardinalWall::South,
		EAshenCardinalWall::West
	};

	for (EAshenCardinalWall Wall : AllWalls)
	{
		bool bHasDoor = false;
		float DoorFloorZ = 0.f;

		for (int32 SockIdx : InNode.ConnectedSocketIndices)
		{
			if (Spec.Sockets.IsValidIndex(SockIdx) && Spec.Sockets[SockIdx].Wall == Wall)
			{
				bHasDoor = true;
				DoorFloorZ = Spec.Sockets[SockIdx].LocalPosition.Z;
				break;
			}
		}

		// Physical Outer-Dungeon Entrance on CampEntrance South (-X) wall: recess & dress with highland moss stone + GateArch!
		UMaterialInterface* ThisWallMat = WallMat;
		if (InNode.Archetype == EAshenRoomArchetype::ShrineHub && Wall == EAshenCardinalWall::South && MossMat)
		{
			ThisWallMat = MossMat;
		}

		BuildCardinalWall(Wall, Spec, bHasDoor, DoorFloorZ, ThisWallMat, TrimMat);
		DressCardinalWallGothic(Wall, Spec, bHasDoor, DoorFloorZ);
	}

	// 3. Archetype Gothic Piers, Vault Ribs, Braziers, Sconces, Lighting & Injectable Vignettes
	BuildRoomFeatures(Spec, TrimMat, EmberMat);
	BuildInjectableVignette(Spec, TrimMat, EmberMat);
}

void AAshenDungeonRoom::BuildCardinalWall(
	EAshenCardinalWall Wall,
	const FAshenRoomArchetypeSpec& Spec,
	bool bHasDoorway,
	float DoorFloorZ,
	UMaterialInterface* WallMat,
	UMaterialInterface* TrimMat)
{
	const float HX = Spec.Dimensions.X * 0.5f;
	const float HY = Spec.Dimensions.Y * 0.5f;
	const float MinZ = Spec.MinFloorZ;
	const float MaxZ = Spec.Dimensions.Z;
	const float FullH = MaxZ - MinZ;
	const float WallThick = 36.f;

	const bool bRunsAlongY = (Wall == EAshenCardinalWall::North || Wall == EAshenCardinalWall::South);
	const float SpanLen = bRunsAlongY ? Spec.Dimensions.Y : Spec.Dimensions.X;

	auto MakePos = [&](float AlongOffset, float CenterZ) -> FVector
	{
		switch (Wall)
		{
		case EAshenCardinalWall::North: return FVector( HX - WallThick * 0.5f, AlongOffset, CenterZ);
		case EAshenCardinalWall::South: return FVector(-HX + WallThick * 0.5f, AlongOffset, CenterZ);
		case EAshenCardinalWall::East:  return FVector(AlongOffset,  HY - WallThick * 0.5f, CenterZ);
		case EAshenCardinalWall::West:  return FVector(AlongOffset, -HY + WallThick * 0.5f, CenterZ);
		}
		return FVector::ZeroVector;
	};

	auto MakeSize = [&](float AlongLen, float Height) -> FVector
	{
		return bRunsAlongY ? FVector(WallThick, AlongLen, Height) : FVector(AlongLen, WallThick, Height);
	};

	const FString Prefix = FString::Printf(TEXT("Wall_%d_"), static_cast<int32>(Wall));

	if (!bHasDoorway)
	{
		// For CampEntrance South wall, push the solid backing 65 cm outward so SM_Gothic_GateArch_01 forms a real sunlit recessed outer vestibule!
		if (LayoutNode.Archetype == EAshenRoomArchetype::ShrineHub && Wall == EAshenCardinalWall::South)
		{
			AddBoxBlock(FName(*(Prefix + TEXT("OuterVestibuleBack"))), FVector(-HX - 48.f, 0.f, MinZ + FullH * 0.5f), MakeSize(SpanLen, FullH), WallMat);
			// Flank walls framing the 408 cm GateArch opening cleanly
			const float FlankY = (SpanLen - 390.f) * 0.5f;
			const float FlankCenter = (390.f + FlankY) * 0.5f;
			AddBoxBlock(FName(*(Prefix + TEXT("GateFlankL"))), MakePos(-FlankCenter, MinZ + FullH * 0.5f), MakeSize(FlankY, FullH), WallMat);
			AddBoxBlock(FName(*(Prefix + TEXT("GateFlankR"))), MakePos( FlankCenter, MinZ + FullH * 0.5f), MakeSize(FlankY, FullH), WallMat);
			// Invisible collision seal right at the portcullis plane so the player cannot clip behind the barred outer gate
			if (UStaticMeshComponent* Seal = AddBoxBlock(FName(*(Prefix + TEXT("OuterGateSeal"))), MakePos(0.f, MinZ + FullH * 0.5f), MakeSize(390.f, FullH), nullptr, FRotator::ZeroRotator, true))
			{
				Seal->SetVisibility(false);
				Seal->SetHiddenInGame(true);
			}
			return;
		}

		AddBoxBlock(FName(*(Prefix + TEXT("Solid"))), MakePos(0.f, MinZ + FullH * 0.5f), MakeSize(SpanLen, FullH), WallMat);
		return;
	}

	const float DoorW = FMath::Min(Spec.DoorWidth, SpanLen - 80.f);
	const float SideLen = (SpanLen - DoorW) * 0.5f;
	const float SideCenterOffset = (DoorW + SideLen) * 0.5f;

	AddBoxBlock(FName(*(Prefix + TEXT("JambL"))), MakePos(-SideCenterOffset, MinZ + FullH * 0.5f), MakeSize(SideLen, FullH), WallMat);
	AddBoxBlock(FName(*(Prefix + TEXT("JambR"))), MakePos( SideCenterOffset, MinZ + FullH * 0.5f), MakeSize(SideLen, FullH), WallMat);

	const float BelowDoorH = DoorFloorZ - MinZ;
	if (BelowDoorH > 4.f)
	{
		AddBoxBlock(FName(*(Prefix + TEXT("Sill"))), MakePos(0.f, MinZ + BelowDoorH * 0.5f), MakeSize(DoorW, BelowDoorH), TrimMat ? TrimMat : WallMat);
	}

	const float DoorTopZ = DoorFloorZ + Spec.DoorHeight;
	const float LintelH = MaxZ - DoorTopZ;
	if (LintelH > 4.f)
	{
		AddBoxBlock(FName(*(Prefix + TEXT("Lintel"))), MakePos(0.f, DoorTopZ + LintelH * 0.5f), MakeSize(DoorW, LintelH), TrimMat ? TrimMat : WallMat);
	}
}

void AAshenDungeonRoom::DressCardinalWallGothic(
	EAshenCardinalWall Wall,
	const FAshenRoomArchetypeSpec& Spec,
	bool bHasDoorway,
	float DoorFloorZ)
{
	const float HX = Spec.Dimensions.X * 0.5f;
	const float HY = Spec.Dimensions.Y * 0.5f;
	const float MinZ = Spec.MinFloorZ;
	const float MaxZ = Spec.Dimensions.Z;
	const float FullH = MaxZ - MinZ;
	const FString Prefix = FString::Printf(TEXT("GothicW%d_"), static_cast<int32>(Wall));

	// 1. Frame EVERY open doorway with our 3-order pointed Gothic doorway archway (visual only -> 100% clear collision & NavMesh!)
	if (bHasDoorway && CryptDoorArchMesh)
	{
		FVector ArchPos = FVector::ZeroVector;
		FRotator ArchRot = FRotator::ZeroRotator;
		switch (Wall)
		{
		case EAshenCardinalWall::North: ArchPos = FVector( HX - 18.f, 0.f, DoorFloorZ); ArchRot = FRotator(0.f,   0.f, 0.f); break;
		case EAshenCardinalWall::South: ArchPos = FVector(-HX + 18.f, 0.f, DoorFloorZ); ArchRot = FRotator(0.f, 180.f, 0.f); break;
		case EAshenCardinalWall::East:  ArchPos = FVector(0.f,  HY - 18.f, DoorFloorZ); ArchRot = FRotator(0.f,  90.f, 0.f); break;
		case EAshenCardinalWall::West:  ArchPos = FVector(0.f, -HY + 18.f, DoorFloorZ); ArchRot = FRotator(0.f, -90.f, 0.f); break;
		}
		const float Headroom = FMath::Max(320.f, MaxZ - DoorFloorZ - 14.f);
		const float ScaleZ = FMath::Clamp(Headroom / 392.f, 0.85f, 0.96f);
		AddMeshProp(FName(*(Prefix + TEXT("DoorArch"))), CryptDoorArchMesh, ArchPos, ArchRot, FVector(0.62f, 1.0f, ScaleZ), false);
		return;
	}

	// 2. Physical Outer-Dungeon Highland Entrance Gatehouse on CampEntrance South (-X) wall!
	if (LayoutNode.Archetype == EAshenRoomArchetype::ShrineHub && Wall == EAshenCardinalWall::South && GothicGateArchMesh)
	{
		// In UE5 FBX import (left-handed Y flip), SM_Gothic_GateArch_01 front face is +Y and X runs [0..408].
		// At Yaw=-90, local +Y faces +X (STRAIGHT INTO ROOM!) and local +X runs along -Y (from +204 to -204)!
		const float GateScaleZ = FullH / 600.f;
		AddMeshProp(
			TEXT("CampEntrance_OuterGateFacade"),
			GothicGateArchMesh,
			FVector(-HX + 48.f, 204.f, MinZ),
			FRotator(0.f, -90.f, 0.f),
			FVector(1.0f, 0.62f, GateScaleZ),
			false);

		// Warm-cool Floor 1 Highland Daylight streaming softly through the barred outer portcullis (crisp iron silhouette!)
		AddRoomLight(TEXT("HighlandEntranceSunShaft"), FVector(-HX - 14.f, 0.f, 275.f), FLinearColor(0.92f, 0.90f, 0.80f), 72.f, 1150.f, true);
		AddRoomLight(TEXT("HighlandEntranceBounce"),   FVector(-HX + 115.f, 0.f, 155.f), FLinearColor(0.76f, 0.84f, 0.94f), 26.f, 700.f, false);
		return;
	}

	// 3. Dress solid walls of main halls with recessed Gothic lancet wall bays (SM_Gothic_WallBay_01)
	if (!GothicWallBayMesh ||
		LayoutNode.Archetype == EAshenRoomArchetype::Corridor ||
		LayoutNode.Archetype == EAshenRoomArchetype::ShortcutCorridor ||
		LayoutNode.Archetype == EAshenRoomArchetype::Stairwell)
	{
		return;
	}

	const bool bRunsAlongY = (Wall == EAshenCardinalWall::North || Wall == EAshenCardinalWall::South);
	const float InteriorSpan = (bRunsAlongY ? Spec.Dimensions.Y : Spec.Dimensions.X) - 96.f;
	const int32 BayCount = (InteriorSpan >= 1300.f) ? 3 : 2;
	const float TargetBayW = InteriorSpan / static_cast<float>(BayCount);
	const float ScaleX = TargetBayW / 408.f;
	const float ScaleY = 0.56f;
	const float ScaleZ = FullH / 600.f;

	for (int32 b = 0; b < BayCount; ++b)
	{
		const float StartAlong = -InteriorSpan * 0.5f + b * TargetBayW;
		FVector BayPos = FVector::ZeroVector;
		FRotator BayRot = FRotator::ZeroRotator;

		switch (Wall)
		{
		case EAshenCardinalWall::East:
			BayPos = FVector(StartAlong + TargetBayW, HY - 48.f, MinZ);
			BayRot = FRotator(0.f, 180.f, 0.f);
			break;
		case EAshenCardinalWall::West:
			BayPos = FVector(StartAlong, -HY + 48.f, MinZ);
			BayRot = FRotator(0.f, 0.f, 0.f);
			break;
		case EAshenCardinalWall::South:
			BayPos = FVector(-HX + 48.f, StartAlong + TargetBayW, MinZ);
			BayRot = FRotator(0.f, -90.f, 0.f);
			break;
		case EAshenCardinalWall::North:
			BayPos = FVector(HX - 48.f, StartAlong, MinZ);
			BayRot = FRotator(0.f, 90.f, 0.f);
			break;
		}

		AddMeshProp(
			FName(*FString::Printf(TEXT("%sBay_%d"), *Prefix, b)),
			GothicWallBayMesh,
			BayPos,
			BayRot,
			FVector(ScaleX, ScaleY, ScaleZ),
			false);
	}
}

void AAshenDungeonRoom::BuildStairwellGeometry(const FAshenRoomArchetypeSpec& Spec, UMaterialInterface* FloorMat, UMaterialInterface* TrimMat)
{
	const float LenY = Spec.Dimensions.Y;
	const float SlabThick = 40.f;

	AddBoxBlock(TEXT("StairLandingUpper"), FVector(-370.f, 0.f, -SlabThick * 0.5f), FVector(260.f, LenY, SlabThick), FloorMat);
	AddBoxBlock(TEXT("StairLandingLower"), FVector( 370.f, 0.f, -200.f - SlabThick * 0.5f), FVector(260.f, LenY, SlabThick), FloorMat);

	const float RunX = 480.f;
	const float DropZ = 200.f;
	const float RampLen = FMath::Sqrt(RunX * RunX + DropZ * DropZ);
	const float PitchDeg = FMath::RadiansToDegrees(FMath::Atan2(-DropZ, RunX));
	const float CosP = FMath::Cos(FMath::DegreesToRadians(PitchDeg));
	const float SinP = FMath::Sin(FMath::DegreesToRadians(PitchDeg));
	const FVector RampCenter = FVector(0.f, 0.f, -100.f) + FVector(SinP * 18.f, 0.f, -CosP * 18.f);
	AddBoxBlock(TEXT("StairCollisionRamp"), RampCenter, FVector(RampLen + 24.f, LenY, 36.f), FloorMat, FRotator(PitchDeg, 0.f, 0.f), true);

	constexpr int32 NumSteps = 10;
	const float StepX = RunX / static_cast<float>(NumSteps);
	const float StepDrop = DropZ / static_cast<float>(NumSteps);
	for (int32 i = 0; i < NumSteps; ++i)
	{
		const float CX = -240.f + (i + 0.5f) * StepX;
		const float TopZ = -(i + 1) * StepDrop;
		const float BottomZ = -240.f;
		const float StepH = FMath::Max(16.f, TopZ - BottomZ);
		AddBoxBlock(
			FName(*FString::Printf(TEXT("StepVis_%02d"), i)),
			FVector(CX, 0.f, BottomZ + StepH * 0.5f),
			FVector(StepX + 6.f, LenY - 72.f, StepH),
			TrimMat ? TrimMat : FloorMat,
			FRotator::ZeroRotator,
			false);
	}
}

void AAshenDungeonRoom::BuildVerticalAtriumGeometry(const FAshenRoomArchetypeSpec& Spec, UMaterialInterface* FloorMat, UMaterialInterface* TrimMat)
{
	const float LenX = Spec.Dimensions.X;
	const float LenY = Spec.Dimensions.Y;
	const float SlabThick = 40.f;

	// 1. Full Lower Cistern Floor at Z = -200
	AddBoxBlock(TEXT("AtriumLowerFloor"), FVector(0.f, 0.f, -200.f - SlabThick * 0.5f), FVector(LenX, LenY, SlabThick), FloorMat);

	// 2. Elevated South Overlook Gallery Deck at Z = 0 (X in [-600, -240])
	AddBoxBlock(TEXT("AtriumUpperSouthDeck"), FVector(-420.f, 0.f, -SlabThick * 0.5f), FVector(360.f, LenY, SlabThick), FloorMat);

	// 3. Upper Side Wing Walkway leading cleanly to the connected East (Socket 2) or West (Socket 3) doorway!
	const bool bEastConnected = LayoutNode.ConnectedSocketIndices.Contains(2);
	const bool bWestConnected = LayoutNode.ConnectedSocketIndices.Contains(3);
	const float WingSign = bEastConnected ? 1.f : (bWestConnected ? -1.f : 1.f);
	const float RampSign = -WingSign;

	// Keep exact Stage 1 verified collision parapets (invisible when replaced by carved SM_Crypt_Balustrade_01!)
	if (CryptBalustradeMesh)
	{
		if (UStaticMeshComponent* ColW = AddBoxBlock(TEXT("AtriumParapet_Wing"), FVector(-252.f, WingSign * 210.f, 28.f), FVector(24.f, 160.f, 56.f), TrimMat))
		{
			ColW->SetVisibility(false);
		}
		if (UStaticMeshComponent* ColR = AddBoxBlock(TEXT("AtriumParapet_Ramp"), FVector(-252.f, RampSign * 220.f, 28.f), FVector(24.f, 180.f, 56.f), TrimMat))
		{
			ColR->SetVisibility(false);
		}
		AddMeshProp(TEXT("AtriumBalustrade_Wing"), CryptBalustradeMesh, FVector(-252.f, WingSign * 210.f, 0.f), FRotator::ZeroRotator, FVector(1.0f, 160.f / 166.f, 0.95f), false);
		AddMeshProp(TEXT("AtriumBalustrade_Ramp"), CryptBalustradeMesh, FVector(-252.f, RampSign * 220.f, 0.f), FRotator::ZeroRotator, FVector(1.0f, 180.f / 166.f, 0.95f), false);
	}
	else
	{
		AddBoxBlock(TEXT("AtriumParapet_Wing"), FVector(-252.f, WingSign * 210.f, 28.f), FVector(24.f, 160.f, 56.f), TrimMat ? TrimMat : FloorMat);
		AddBoxBlock(TEXT("AtriumParapet_Ramp"), FVector(-252.f, RampSign * 220.f, 28.f), FVector(24.f, 180.f, 56.f), TrimMat ? TrimMat : FloorMat);
	}

	AddBoxBlock(
		TEXT("AtriumUpperWingDeck"),
		FVector(0.f, WingSign * 440.f, -SlabThick * 0.5f),
		FVector(480.f, 320.f, SlabThick),
		FloorMat);

	if (CryptBalustradeMesh)
	{
		if (UStaticMeshComponent* ColSide = AddBoxBlock(TEXT("AtriumWingParapet"), FVector(20.f, WingSign * 292.f, 28.f), FVector(440.f, 24.f, 56.f), TrimMat))
		{
			ColSide->SetVisibility(false);
		}
		// 3 carved Gothic balustrade sections spanning the 440 cm upper wing gallery edge
		for (int32 i = 0; i < 3; ++i)
		{
			const float SegX = -126.f + i * 146.f;
			AddMeshProp(
				FName(*FString::Printf(TEXT("AtriumWingBalustrade_%d"), i)),
				CryptBalustradeMesh,
				FVector(SegX, WingSign * 292.f, 0.f),
				FRotator(0.f, 90.f, 0.f),
				FVector(1.0f, 146.f / 166.f, 0.95f),
				false);
		}
	}
	else
	{
		AddBoxBlock(
			TEXT("AtriumWingParapet"),
			FVector(20.f, WingSign * 292.f, 28.f),
			FVector(440.f, 24.f, 56.f),
			TrimMat ? TrimMat : FloorMat);
	}

	// 4. Zero-Softlock Climb-Out Stone Ramp along the OPPOSITE side wall (flush with Upper Deck at X=-240, ZERO lip!)
	const float RunX = 500.f;
	const float DropZ = 200.f;
	const float RampLen = FMath::Sqrt(RunX * RunX + DropZ * DropZ);
	const float PitchDeg = FMath::RadiansToDegrees(FMath::Atan2(-DropZ, RunX));
	const float CosP = FMath::Cos(FMath::DegreesToRadians(PitchDeg));
	const float SinP = FMath::Sin(FMath::DegreesToRadians(PitchDeg));
	const FVector RampCenter = FVector(10.f, RampSign * 445.f, -100.f) + FVector(SinP * 18.f, 0.f, -CosP * 18.f);
	AddBoxBlock(TEXT("AtriumReturnRamp"), RampCenter, FVector(RampLen + 24.f, 225.f, 36.f), TrimMat ? TrimMat : FloorMat, FRotator(PitchDeg, 0.f, 0.f), true);
}

void AAshenDungeonRoom::BuildRoomFeatures(const FAshenRoomArchetypeSpec& Spec, UMaterialInterface* TrimMat, UMaterialInterface* EmberMat)
{
	const float CeilZ = Spec.Dimensions.Z;
	const float HY = Spec.Dimensions.Y * 0.5f;

	auto AddGothicPillar = [&](const FName& Name, const FVector& BasePos, float WidthCm, float HeightCm)
	{
		if (GothicPillarMesh)
		{
			const float SXY = WidthCm / 116.f;
			const float SZ = HeightCm / 600.f;
			AddMeshProp(Name, GothicPillarMesh, BasePos, FRotator::ZeroRotator, FVector(SXY, SXY, SZ), true);
		}
		else
		{
			AddBoxBlock(Name, BasePos + FVector(0.f, 0.f, HeightCm * 0.5f), FVector(WidthCm, WidthCm, HeightCm), TrimMat);
		}
	};

	auto AddWallSconce = [&](const FName& Name, const FVector& Pos, float YawDeg)
	{
		if (CryptWallSconceMesh)
		{
			AddMeshProp(Name, CryptWallSconceMesh, Pos, FRotator(0.f, YawDeg, 0.f), FVector::OneVector, false);
		}
		else
		{
			AddBoxBlock(Name, Pos, FVector(24.f, 24.f, 34.f), EmberMat ? EmberMat : TrimMat, FRotator::ZeroRotator, false);
		}
	};

	auto AddVaultRib = [&](const FName& Name, float XPos, float YSpanCm, float TopZ, float YawDeg = 0.f, float ZScale = 0.85f)
	{
		if (CryptVaultRibMesh)
		{
			AddMeshProp(
				Name,
				CryptVaultRibMesh,
				FVector(XPos, 0.f, TopZ - 2.f),
				FRotator(0.f, YawDeg, 0.f),
				FVector(1.0f, YSpanCm / 448.f, ZScale),
				false);
		}
	};

	switch (LayoutNode.Archetype)
	{
	case EAshenRoomArchetype::ShrineHub:
		// 4 Clustered Gothic corner piers framing the Camp Entrance threshold
		AddGothicPillar(TEXT("ShrinePillar_NW"), FVector( 290.f, -290.f, 0.f), 88.f, CeilZ);
		AddGothicPillar(TEXT("ShrinePillar_NE"), FVector( 290.f,  290.f, 0.f), 88.f, CeilZ);
		AddGothicPillar(TEXT("ShrinePillar_SW"), FVector(-290.f, -290.f, 0.f), 88.f, CeilZ);
		AddGothicPillar(TEXT("ShrinePillar_SE"), FVector(-290.f,  290.f, 0.f), 88.f, CeilZ);

		// Twin Gothic wall sconces flanking the North dungeon descent doorway (flush on +X wall, facing -X)
		AddWallSconce(TEXT("EntryTorch_L"), FVector(414.f, -196.f, 224.f), 180.f);
		AddWallSconce(TEXT("EntryTorch_R"), FVector(414.f,  196.f, 224.f), 180.f);

		// Standing Gothic iron braziers + consecrated timber pew along the West threshold wall
		if (GothicBrazierMesh)
		{
			AddMeshProp(TEXT("EntryBrazier_L"), GothicBrazierMesh, FVector(310.f, -185.f, 0.f), FRotator::ZeroRotator, FVector(0.76f), true);
			AddMeshProp(TEXT("EntryBrazier_R"), GothicBrazierMesh, FVector(310.f,  185.f, 0.f), FRotator::ZeroRotator, FVector(0.76f), true);
		}
		if (GothicPewMesh)
		{
			AddMeshProp(TEXT("CampPew_W"), GothicPewMesh, FVector(-40.f, -345.f, 0.f), FRotator(0.f, 0.f, 0.f), FVector(0.88f), true);
		}

		// Physically calibrated dark-fantasy Candelas (rich warm torchlight without bleaching stone/characters!)
		AddRoomLight(TEXT("ShrineExitTorchLight"), FVector(320.f, 0.f, 225.f), FLinearColor(1.0f, 0.56f, 0.24f), 30.f, 1100.f, true);
		AddRoomLight(TEXT("ShrineAmbientLight"),   FVector(  0.f, 0.f, 320.f), FLinearColor(1.0f, 0.68f, 0.42f), 20.f, 1100.f, false);
		break;

	case EAshenRoomArchetype::Corridor:
	case EAshenRoomArchetype::ShortcutCorridor:
		// 3 Transverse pointed Gothic ceiling ribs (natural 1:1 span across 460 cm corridor!)
		AddVaultRib(TEXT("CorridorRib_0"), -260.f, Spec.Dimensions.Y - 72.f, CeilZ, 0.f, 0.72f);
		AddVaultRib(TEXT("CorridorRib_1"),    0.f, Spec.Dimensions.Y - 72.f, CeilZ, 0.f, 0.72f);
		AddVaultRib(TEXT("CorridorRib_2"),  260.f, Spec.Dimensions.Y - 72.f, CeilZ, 0.f, 0.72f);

		// Forged wall sconces mounted flush on West (-Y, facing +Y = Yaw 90) and East (+Y, facing -Y = Yaw -90)
		AddWallSconce(TEXT("Sconce_L"), FVector(0.f, -HY + 36.f, 224.f),  90.f);
		AddWallSconce(TEXT("Sconce_R"), FVector(0.f,  HY - 36.f, 224.f), -90.f);
		AddRoomLight(
			TEXT("CorridorTorch"),
			FVector(0.f, 0.f, 245.f),
			LayoutNode.Archetype == EAshenRoomArchetype::ShortcutCorridor
				? FLinearColor(0.48f, 0.78f, 1.0f)
				: FLinearColor(1.0f, 0.50f, 0.18f),
			34.f,
			980.f,
			true);
		break;

	case EAshenRoomArchetype::VerticalAtrium:
		// Soaring twin 760 cm clustered Gothic columns rising from the lower cistern (Z=-200) to the vaulted roof!
		AddGothicPillar(TEXT("AtriumCol_A"), FVector(260.f, -250.f, -200.f), 102.f, CeilZ + 200.f);
		AddGothicPillar(TEXT("AtriumCol_B"), FVector(260.f,  250.f, -200.f), 102.f, CeilZ + 200.f);

		// Lower cistern standing iron braziers casting dramatic upward shadows onto the gallery overlook!
		if (GothicBrazierMesh)
		{
			AddMeshProp(TEXT("AtriumLowerBrazier_L"), GothicBrazierMesh, FVector(410.f, -260.f, -200.f), FRotator::ZeroRotator, FVector(0.84f), true);
			AddMeshProp(TEXT("AtriumLowerBrazier_R"), GothicBrazierMesh, FVector(410.f,  260.f, -200.f), FRotator::ZeroRotator, FVector(0.84f), true);
		}
		AddWallSconce(TEXT("AtriumGallerySconce_L"), FVector(-564.f, -195.f, 225.f), 0.f);
		AddWallSconce(TEXT("AtriumGallerySconce_R"), FVector(-564.f,  195.f, 225.f), 0.f);

		// Dramatic cool-blue high clerestory moonlight vs. warm flickering lower cistern brazier glow
		AddRoomLight(TEXT("AtriumUpperMoonlight"), FVector(-200.f, 0.f, 455.f), FLinearColor(0.52f, 0.76f, 1.0f), 125.f, 1650.f, true);
		AddRoomLight(TEXT("AtriumLowerTorch"),     FVector( 290.f, 0.f,   5.f), FLinearColor(1.0f, 0.52f, 0.22f),  56.f, 1400.f, true);
		break;

	case EAshenRoomArchetype::Stairwell:
		// Stepped ceiling vault ribs following the descent (natural 1:1 span across 480 cm stairwell!)
		AddVaultRib(TEXT("StairRib_0"), -270.f, Spec.Dimensions.Y - 72.f, CeilZ, 0.f, 0.76f);
		AddVaultRib(TEXT("StairRib_1"),    0.f, Spec.Dimensions.Y - 72.f, CeilZ, 0.f, 0.76f);
		AddVaultRib(TEXT("StairRib_2"),  270.f, Spec.Dimensions.Y - 72.f, CeilZ, 0.f, 0.76f);

		AddWallSconce(TEXT("StairSconce_Up"),   FVector(-260.f, -HY + 36.f, 225.f),  90.f);
		AddWallSconce(TEXT("StairSconce_Mid"),  FVector(   0.f,  HY - 36.f, 125.f), -90.f);
		AddWallSconce(TEXT("StairSconce_Down"), FVector( 260.f, -HY + 36.f,  25.f),  90.f);

		AddRoomLight(TEXT("StairUpperTorch"), FVector(-260.f, 0.f, 250.f), FLinearColor(1.0f, 0.50f, 0.18f), 30.f, 920.f, false);
		AddRoomLight(TEXT("StairLowerTorch"), FVector( 260.f, 0.f,  85.f), FLinearColor(0.86f, 0.48f, 0.24f), 30.f, 920.f, false);
		break;

	case EAshenRoomArchetype::CombatChamber:
		// Clustered Gothic combat cover piers
		AddGothicPillar(TEXT("CoverPillar_A"), FVector(-170.f, -310.f, 0.f), 104.f, CeilZ);
		AddGothicPillar(TEXT("CoverPillar_B"), FVector( 170.f,  310.f, 0.f), 104.f, CeilZ);

		if (LayoutNode.bIsSideBranch)
		{
			if (GothicBrazierMesh)
			{
				AddMeshProp(TEXT("CacheBrazier_L"), GothicBrazierMesh, FVector(340.f, -210.f, 0.f), FRotator::ZeroRotator, FVector(0.82f), true);
				AddMeshProp(TEXT("CacheBrazier_R"), GothicBrazierMesh, FVector(340.f,  210.f, 0.f), FRotator::ZeroRotator, FVector(0.82f), true);
			}
			AddBoxBlock(TEXT("CachePedestal"), FVector(340.f, 0.f, 45.f), FVector(96.f, 96.f, 90.f), TrimMat);
			if (UStaticMesh* CrystalMesh = SafeLoadAshenMesh(TEXT("/Game/Art/Meshes/Props/SM_Crypt_CrystalCore_01"), TEXT("/Game/Art/Meshes/Props/SM_Crypt_CrystalCore_01.SM_Crypt_CrystalCore_01")))
			{
				AddMeshProp(TEXT("CacheCrystal"), CrystalMesh, FVector(340.f, 0.f, 134.f), FRotator(0.f, 35.f, 0.f), FVector(0.52f), false, EmberMat, 0);
			}
			else
			{
				AddBoxBlock(TEXT("CacheCrystal"), FVector(340.f, 0.f, 118.f), FVector(42.f, 42.f, 42.f), EmberMat ? EmberMat : TrimMat, FRotator(35.f, 45.f, 20.f), false);
			}
			AddRoomLight(TEXT("ChamberLightA"), FVector(0.f, 0.f, 320.f), FLinearColor(1.0f, 0.54f, 0.16f), 46.f, 1350.f, true);
		}
		else if (LayoutNode.bIsQuietBreathRoom)
		{
			if (GothicPewMesh)
			{
				AddMeshProp(TEXT("BreathPew_N"), GothicPewMesh, FVector(380.f, -350.f, 0.f), FRotator(0.f, 0.f, 0.f), FVector(0.92f), true);
			}
			AddRoomLight(TEXT("BreathLight"), FVector(0.f, 0.f, 370.f), FLinearColor(0.46f, 0.82f, 1.0f), 48.f, 1400.f, true);
		}
		else
		{
			if (GothicBrazierMesh)
			{
				AddMeshProp(TEXT("ChamberBrazier_A"), GothicBrazierMesh, FVector(-390.f, -390.f, 0.f), FRotator::ZeroRotator, FVector(0.80f), true);
				AddMeshProp(TEXT("ChamberBrazier_B"), GothicBrazierMesh, FVector( 390.f,  390.f, 0.f), FRotator::ZeroRotator, FVector(0.80f), true);
			}
			AddRoomLight(TEXT("ChamberLightA"), FVector(-240.f, -120.f, 330.f), FLinearColor(0.98f, 0.54f, 0.22f), 42.f, 1250.f, true);
			AddRoomLight(TEXT("ChamberLightB"), FVector( 240.f,  120.f, 330.f), FLinearColor(0.60f, 0.74f, 0.98f), 26.f, 1200.f, false);
		}
		break;

	case EAshenRoomArchetype::BossVault:
		// 4 Monumental Boss Vault clustered Gothic piers
		AddGothicPillar(TEXT("VaultPillar_1"), FVector(-340.f, -420.f, 0.f), 130.f, CeilZ);
		AddGothicPillar(TEXT("VaultPillar_2"), FVector(-340.f,  420.f, 0.f), 130.f, CeilZ);
		AddGothicPillar(TEXT("VaultPillar_3"), FVector( 340.f, -420.f, 0.f), 130.f, CeilZ);
		AddGothicPillar(TEXT("VaultPillar_4"), FVector( 340.f,  420.f, 0.f), 130.f, CeilZ);

		// Two-tier stepped Boss Dais cradling the Crystal Threshold (top surface at exact Z = 52!)
		AddBoxBlock(TEXT("BossDaisStep"), FVector(500.f, 0.f, 13.f), FVector(400.f, 740.f, 26.f), TrimMat);
		AddBoxBlock(TEXT("BossDais"),     FVector(520.f, 0.f, 39.f), FVector(320.f, 640.f, 26.f), TrimMat);

		// 4 Ceremonial standing Gothic braziers framing the arena & dais
		if (GothicBrazierMesh)
		{
			AddMeshProp(TEXT("BossBrazier_FL"), GothicBrazierMesh, FVector(390.f, -260.f, 52.f), FRotator::ZeroRotator, FVector(0.92f), true);
			AddMeshProp(TEXT("BossBrazier_FR"), GothicBrazierMesh, FVector(390.f,  260.f, 52.f), FRotator::ZeroRotator, FVector(0.92f), true);
			AddMeshProp(TEXT("BossBrazier_BL"), GothicBrazierMesh, FVector(-200.f, -420.f, 0.f), FRotator::ZeroRotator, FVector(0.86f), true);
			AddMeshProp(TEXT("BossBrazier_BR"), GothicBrazierMesh, FVector(-200.f,  420.f, 0.f), FRotator::ZeroRotator, FVector(0.86f), true);
		}

		// Dramatic fiery battle core + cool spectral dais halo (physically calibrated Candelas)
		AddRoomLight(TEXT("BossLightMain"),  FVector( -60.f, 0.f, 360.f), FLinearColor(1.0f, 0.44f, 0.18f), 96.f, 1750.f, true);
		AddRoomLight(TEXT("BossLightAltar"), FVector( 490.f, 0.f, 290.f), FLinearColor(0.38f, 0.76f, 1.0f), 62.f, 1300.f, false);
		break;
	}
}

void AAshenDungeonRoom::BuildInjectableVignette(const FAshenRoomArchetypeSpec& /*Spec*/, UMaterialInterface* TrimMat, UMaterialInterface* EmberMat)
{
	if (LayoutNode.InjectableVignette == EAshenRoomInjectable::None)
	{
		return;
	}

	UMaterialInterface* LeatherMat  = SafeLoadAshenMat(TEXT("/Game/Art/Materials/MI_Ashen_WornLeather"),   TEXT("/Game/Art/Materials/MI_Ashen_WornLeather.MI_Ashen_WornLeather"));
	UMaterialInterface* CrimsonMat  = SafeLoadAshenMat(TEXT("/Game/Art/Materials/MI_Ashen_Ember_Crimson"), TEXT("/Game/Art/Materials/MI_Ashen_Ember_Crimson.MI_Ashen_Ember_Crimson"));
	UMaterialInterface* WaterMat    = SafeLoadAshenMat(TEXT("/Game/Art/Materials/MI_Ashen_CisternWater"),  TEXT("/Game/Art/Materials/MI_Ashen_CisternWater.MI_Ashen_CisternWater"));

	switch (LayoutNode.InjectableVignette)
	{
	case EAshenRoomInjectable::FallenClimberCamp:
		// Abandoned climber camp tucked cleanly in a chamber corner
		if (CryptCampBedrollMesh)
		{
			AddMeshProp(TEXT("Vignette_FallenCamp"), CryptCampBedrollMesh, FVector(285.f, -350.f, 0.f), FRotator(0.f, 150.f, 0.f), FVector(0.92f), true);
		}
		else
		{
			AddBoxBlock(TEXT("Vignette_CampMat"),  FVector(310.f, -360.f,  8.f), FVector(150.f, 80.f, 16.f), LeatherMat ? LeatherMat : TrimMat);
			AddBoxBlock(TEXT("Vignette_CampPack"), FVector(370.f, -280.f, 24.f), FVector( 48.f, 44.f, 48.f), LeatherMat ? LeatherMat : TrimMat);
		}
		AddRoomLight(TEXT("Vignette_CampLight"), FVector(220.f, -350.f, 65.f), FLinearColor(1.0f, 0.44f, 0.14f), 20.f, 520.f, false);
		break;

	case EAshenRoomInjectable::RivalClimberAmbush:
		// Crimson challenger brazier signaling a Rival Climber encounter (lethal soul-absorption target)
		if (GothicBrazierMesh)
		{
			AddMeshProp(TEXT("Vignette_DuelBrazier"), GothicBrazierMesh, FVector(260.f, -260.f, 0.f), FRotator::ZeroRotator, FVector(0.88f), true, CrimsonMat, 2);
		}
		else
		{
			AddBoxBlock(TEXT("Vignette_DuelPlinth"), FVector(260.f, -260.f, 42.f), FVector(64.f, 64.f, 84.f), TrimMat);
		}
		AddRoomLight(TEXT("Vignette_DuelLight"), FVector(260.f, -260.f, 165.f), FLinearColor(1.0f, 0.16f, 0.10f), 38.f, 680.f, true);
		break;

	case EAshenRoomInjectable::AncientCrucibleRelic:
		// Immutable Spire obsidian monolith shard with glowing geometric Crucible seams
		if (CryptMonolithShardMesh)
		{
			AddMeshProp(TEXT("Vignette_MonolithShard"), CryptMonolithShardMesh, FVector(-320.f, 340.f, 0.f), FRotator(0.f, 22.5f, 0.f), FVector::OneVector, true);
		}
		else
		{
			AddBoxBlock(TEXT("Vignette_MonolithBase"), FVector(-320.f, 340.f, 26.f), FVector(120.f, 120.f, 52.f), TrimMat);
		}
		AddRoomLight(TEXT("Vignette_MonolithGlow"), FVector(-320.f, 340.f, 195.f), FLinearColor(0.28f, 0.78f, 1.0f), 28.f, 580.f, false);
		break;

	case EAshenRoomInjectable::QuietBreathPool:
		// Peaceful reflective cistern basin with dark mirror water in the zero-enemy Breath room
		AddBoxBlock(TEXT("Vignette_PoolRimN"), FVector( 165.f,    0.f, 16.f), FVector( 34.f, 360.f, 32.f), TrimMat);
		AddBoxBlock(TEXT("Vignette_PoolRimS"), FVector(-165.f,    0.f, 16.f), FVector( 34.f, 360.f, 32.f), TrimMat);
		AddBoxBlock(TEXT("Vignette_PoolRimE"), FVector(   0.f,  165.f, 16.f), FVector(300.f,  34.f, 32.f), TrimMat);
		AddBoxBlock(TEXT("Vignette_PoolRimW"), FVector(   0.f, -165.f, 16.f), FVector(300.f,  34.f, 32.f), TrimMat);
		AddBoxBlock(TEXT("Vignette_PoolWater"), FVector(0.f, 0.f, 21.f), FVector(298.f, 298.f, 4.f), WaterMat ? WaterMat : TrimMat, FRotator::ZeroRotator, false);
		AddRoomLight(TEXT("Vignette_PoolGlow"), FVector(0.f, 0.f, 105.f), FLinearColor(0.38f, 0.86f, 1.0f), 32.f, 780.f, false);
		break;

	default:
		break;
	}
}
