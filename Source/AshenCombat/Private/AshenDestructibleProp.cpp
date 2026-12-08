// Copyright Ashen Spire. All Rights Reserved.

#include "AshenDestructibleProp.h"
#include "AshenAudioSubsystem.h"
#include "AshenCombatAudioConfig.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "PhysicsEngine/BodySetup.h"
#include "Sound/SoundBase.h"

AAshenDestructibleProp::AAshenDestructibleProp()
{
	PrimaryActorTick.bCanEverTick = false;

	PropMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PropMesh"));
	SetRootComponent(PropMesh);
	PropMesh->SetMobility(EComponentMobility::Movable);
	PropMesh->SetCollisionProfileName(TEXT("PhysicsActor"));
	PropMesh->SetCollisionObjectType(ECC_PhysicsBody);
	PropMesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	PropMesh->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	PropMesh->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	PropMesh->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
	PropMesh->SetSimulatePhysics(true);
	PropMesh->SetEnableGravity(true);
	PropMesh->SetLinearDamping(0.55f);
	PropMesh->SetAngularDamping(1.15f);
	PropMesh->SetNotifyRigidBodyCollision(true);
	PropMesh->BodyInstance.bOverrideMass = true;
	PropMesh->BodyInstance.SetMassOverride(MassKg);

	IntactMeshAsset = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Art/Meshes/DungeonV5/SM_DungeonV5_WoodenCrate_01.SM_DungeonV5_WoodenCrate_01")));
	DebrisMeshAssets = {
		TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Art/Meshes/DungeonV5/SM_DungeonV5_CrateDebris_01.SM_DungeonV5_CrateDebris_01"))),
		TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Art/Meshes/DungeonV5/SM_DungeonV5_CrateDebris_02.SM_DungeonV5_CrateDebris_02"))),
		TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Art/Meshes/DungeonV5/SM_DungeonV5_CrateDebris_03.SM_DungeonV5_CrateDebris_03"))),
		TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Art/Meshes/DungeonV5/SM_DungeonV5_CrateDebris_04.SM_DungeonV5_CrateDebris_04")))
	};
	HitSoundAsset = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/MetaSounds/MS_Ashen_BlockThud.MS_Ashen_BlockThud")));
	ShatterSoundAsset = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Audio/MetaSounds/MS_Ashen_PostureBreak.MS_Ashen_PostureBreak")));
	ShatterVfxAsset = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/Art/VFX/NS_Ashen_GuardBreak_Shock.NS_Ashen_GuardBreak_Shock")));
}

void AAshenDestructibleProp::BeginPlay()
{
	Super::BeginPlay();

	CurrentHealth = FMath::Max(1.f, MaxHealth);
	bIsDestroyed = false;
	EnsureDefaultAssets();

	if (PropMesh)
	{
		if (UStaticMesh* Mesh = PropMesh->GetStaticMesh())
		{
			if (UBodySetup* BS = Mesh->GetBodySetup())
			{
				if (BS->AggGeom.GetElementCount() == 0)
				{
					const FBoxSphereBounds Bounds = Mesh->GetBounds();
					FKBoxElem BoxElem(Bounds.BoxExtent.X * 2.f, Bounds.BoxExtent.Y * 2.f, Bounds.BoxExtent.Z * 2.f);
					BoxElem.Center = Bounds.Origin;
					BS->AggGeom.BoxElems.Add(BoxElem);
				}
				if (BS->CollisionTraceFlag == CTF_UseComplexAsSimple)
				{
					BS->CollisionTraceFlag = CTF_UseSimpleAndComplex;
				}
				BS->CreatePhysicsMeshes();
			}
		}
		PropMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		PropMesh->BodyInstance.bOverrideMass = true;
		PropMesh->BodyInstance.SetMassOverride(FMath::Max(2.f, MassKg));
		PropMesh->BodyInstance.bSimulatePhysics = true;
		PropMesh->RecreatePhysicsState();
		PropMesh->SetSimulatePhysics(true);
		PropMesh->SetEnableGravity(true);
		// Keep resting crates gently settled on spawn until bumped or struck
		PropMesh->PutRigidBodyToSleep();
	}
}

void AAshenDestructibleProp::EnsureDefaultAssets()
{
	if (PropMesh && !PropMesh->GetStaticMesh() && !IntactMeshAsset.IsNull())
	{
		const FString Pkg = IntactMeshAsset.ToSoftObjectPath().GetLongPackageName();
		if (!Pkg.IsEmpty() && FPackageName::DoesPackageExist(Pkg))
		{
			if (UStaticMesh* Mesh = IntactMeshAsset.LoadSynchronous())
			{
				PropMesh->SetStaticMesh(Mesh);
			}
		}
	}
}

bool AAshenDestructibleProp::ApplyMeleeImpact(
	const FVector& HitLocation,
	const FVector& ImpulseDirection,
	float Damage,
	float ImpulseStrength,
	bool bIsHeavy)
{
	if (bIsDestroyed)
	{
		return false;
	}

	const FVector SafeDir = ImpulseDirection.IsNearlyZero() ? FVector::ForwardVector : ImpulseDirection.GetSafeNormal();
	const FVector SafeHit = HitLocation.IsNearlyZero() ? GetActorLocation() + FVector(0.f, 0.f, 32.f) : HitLocation;
	const float EffDamage = FMath::Max(0.f, Damage);

	CurrentHealth = FMath::Max(0.f, CurrentHealth - EffDamage);

	if (CurrentHealth <= 0.f)
	{
		ShatterProp(SafeHit, SafeDir, ImpulseStrength * (bIsHeavy ? 1.35f : 1.0f));
		return true;
	}

	// Non-lethal physical knockback: wakes Chaos body and tips/slides the crate across the flagstones!
	if (PropMesh && PropMesh->IsSimulatingPhysics())
	{
		PropMesh->WakeRigidBody();
		const FVector PopDir = (SafeDir + FVector(0.f, 0.f, 0.22f)).GetSafeNormal();
		PropMesh->AddImpulseAtLocation(PopDir * ImpulseStrength, SafeHit);
	}

	if (UAshenAudioSubsystem* AudioSub = GetWorld() ? GetWorld()->GetSubsystem<UAshenAudioSubsystem>() : nullptr)
	{
		AudioSub->PlayCombatSoundAtLocation(nullptr, EAshenCombatSoundEvent::HitWood, SafeHit, bIsHeavy ? 0.96f : 0.80f, 0.86f, 1.02f, 0, false);
	}
	return false;
}

void AAshenDestructibleProp::ShatterProp(const FVector& HitLocation, const FVector& ImpulseDirection, float ImpulseStrength)
{
	if (bIsDestroyed)
	{
		return;
	}
	bIsDestroyed = true;

	const FTransform BaseXform = PropMesh ? PropMesh->GetComponentTransform() : GetActorTransform();
	const FVector PropScale = BaseXform.GetScale3D();
	const FVector PropCenter = BaseXform.TransformPosition(FVector(0.f, 0.f, 32.f));

	// Hide intact crate and disable its collision immediately
	if (PropMesh)
	{
		PropMesh->SetSimulatePhysics(false);
		PropMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		PropMesh->SetVisibility(false, true);
	}

	// Collect available sculpted debris meshes
	TArray<UStaticMesh*> LoadedDebris;
	for (const TSoftObjectPtr<UStaticMesh>& SoftMesh : DebrisMeshAssets)
	{
		if (!SoftMesh.IsNull())
		{
			const FString Pkg = SoftMesh.ToSoftObjectPath().GetLongPackageName();
			if (!Pkg.IsEmpty() && FPackageName::DoesPackageExist(Pkg))
			{
				if (UStaticMesh* M = SoftMesh.LoadSynchronous())
				{
					LoadedDebris.Add(M);
				}
			}
		}
	}

	// Spawn physical splintered wooden boards & torn iron corners tumbling outward!
	const int32 SpawnNum = FMath::Clamp(DebrisSpawnCount, 3, 12);
	for (int32 i = 0; i < SpawnNum; ++i)
	{
		UStaticMesh* ChunkMesh = LoadedDebris.Num() > 0 ? LoadedDebris[i % LoadedDebris.Num()] : nullptr;
		if (!ChunkMesh)
		{
			continue;
		}

		const float Angle = (static_cast<float>(i) / static_cast<float>(SpawnNum)) * UE_TWO_PI + FMath::FRandRange(-0.35f, 0.35f);
		const FVector LocalOff(
			FMath::Cos(Angle) * FMath::FRandRange(10.f, 24.f),
			FMath::Sin(Angle) * FMath::FRandRange(10.f, 22.f),
			FMath::FRandRange(-16.f, 24.f));
		const FVector SpawnLoc = PropCenter + BaseXform.TransformVectorNoScale(LocalOff * PropScale);
		const FRotator SpawnRot(
			FMath::FRandRange(-45.f, 45.f),
			FMath::FRandRange(0.f, 360.f),
			FMath::FRandRange(-45.f, 45.f));

		UStaticMeshComponent* ChunkComp = NewObject<UStaticMeshComponent>(this);
		if (!ChunkComp)
		{
			continue;
		}
		ChunkComp->SetStaticMesh(ChunkMesh);
		ChunkComp->SetMobility(EComponentMobility::Movable);
		ChunkComp->SetWorldLocationAndRotation(SpawnLoc, SpawnRot);
		ChunkComp->SetWorldScale3D(PropScale * FMath::FRandRange(0.88f, 1.08f));
		ChunkComp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		ChunkComp->SetCollisionObjectType(ECC_PhysicsBody);
		ChunkComp->SetCollisionResponseToAllChannels(ECR_Block);
		// Let player step smoothly over shattered splinters without snagging movement!
		ChunkComp->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		ChunkComp->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
		ChunkComp->SetLinearDamping(0.65f);
		ChunkComp->SetAngularDamping(1.10f);
		ChunkComp->BodyInstance.bOverrideMass = true;
		ChunkComp->BodyInstance.SetMassOverride(FMath::FRandRange(2.4f, 4.8f));
		ChunkComp->RegisterComponent();
		ChunkComp->SetSimulatePhysics(true);
		ChunkComp->SetEnableGravity(true);

		const FVector Outward = (SpawnLoc - PropCenter).GetSafeNormal();
		const FVector LaunchDir = (ImpulseDirection * 0.65f + Outward * 0.55f + FVector(0.f, 0.f, FMath::FRandRange(0.28f, 0.68f))).GetSafeNormal();
		const float LaunchSpeed = FMath::Clamp(ImpulseStrength * 0.022f, 180.f, 480.f) * FMath::FRandRange(0.75f, 1.25f);
		ChunkComp->SetPhysicsLinearVelocity(LaunchDir * LaunchSpeed);
		ChunkComp->SetPhysicsAngularVelocityInDegrees(FVector(
			FMath::FRandRange(-320.f, 320.f),
			FMath::FRandRange(-320.f, 320.f),
			FMath::FRandRange(-320.f, 320.f)));

		ActiveDebrisComponents.Add(ChunkComp);
	}

	if (UAshenAudioSubsystem* AudioSub = GetWorld() ? GetWorld()->GetSubsystem<UAshenAudioSubsystem>() : nullptr)
	{
		AudioSub->PlayCombatSoundAtLocation(nullptr, EAshenCombatSoundEvent::PropShatter, HitLocation, 0.96f, 0.84f, 0.98f, 0, false);
	}

	if (GetWorld() && FApp::CanEverRender() && !ShatterVfxAsset.IsNull())
	{
		const FString Pkg = ShatterVfxAsset.ToSoftObjectPath().GetLongPackageName();
		if (!Pkg.IsEmpty() && FPackageName::DoesPackageExist(Pkg))
		{
			if (UNiagaraSystem* Sys = ShatterVfxAsset.LoadSynchronous())
			{
				UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), Sys, PropCenter, FRotator::ZeroRotator, FVector(0.55f));
			}
		}
	}
}

void AAshenDestructibleProp::PlaySoftSound(const TSoftObjectPtr<USoundBase>& SoundRef, const FVector& Location, float Volume, float PitchMin, float PitchMax)
{
	if (!GetWorld() || IsRunningCommandlet() || SoundRef.IsNull())
	{
		return;
	}
	const FString Pkg = SoundRef.ToSoftObjectPath().GetLongPackageName();
	if (Pkg.IsEmpty() || !FPackageName::DoesPackageExist(Pkg))
	{
		return;
	}
	if (USoundBase* Sound = SoundRef.LoadSynchronous())
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, Location, Volume, FMath::FRandRange(PitchMin, PitchMax));
	}
}
