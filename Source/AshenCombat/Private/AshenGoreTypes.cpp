// Copyright Ashen Spire. All Rights Reserved.

#include "AshenGoreTypes.h"
#include "AshenCombatModule.h"
#include "AshenCombatVFXSubsystem.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"

namespace AshenGoreInternal
{
	/** Deterministic SplitMix32 hash so sequential integer seeds produce uniform [0, 1) rolls (no linear LCG ramp). */
	static float HashSeedToUnitFloat(int32 Seed)
	{
		uint32 Z = static_cast<uint32>(Seed) + 0x9E3779B9u;
		Z = (Z ^ (Z >> 16)) * 0x85EBCA6Bu;
		Z = (Z ^ (Z >> 13)) * 0xC2B2AE35u;
		Z = Z ^ (Z >> 16);
		return static_cast<float>(Z & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
	}
}

int32 UAshenGoreProfile::FindZoneIndexForHitBone(FName HitBone, bool bIsOverheadAttack, bool& bOutUsedFallback) const
{
	bOutUsedFallback = false;
	if (!HitBone.IsNone())
	{
		for (int32 i = 0; i < Zones.Num(); ++i)
		{
			if (Zones[i].HideBone == HitBone || Zones[i].HitBones.Contains(HitBone))
			{
				return i;
			}
		}
		return INDEX_NONE;
	}

	if (bIsOverheadAttack)
	{
		for (int32 i = 0; i < Zones.Num(); ++i)
		{
			if (Zones[i].ZoneId == FName(TEXT("Head")) || Zones[i].HideBone == FName(TEXT("head")))
			{
				bOutUsedFallback = true;
				return i;
			}
		}
	}
	return INDEX_NONE;
}

bool UAshenGoreProfile::EvaluateSeverTrigger(
	bool bIsLethal,
	bool bIsHeavy,
	bool bTargetGuardBrokenOrRiposte,
	float AttackerStrength,
	int32 RandomSeed) const
{
	const float Roll = AshenGoreInternal::HashSeedToUnitFloat(RandomSeed);

	if (bTargetGuardBrokenOrRiposte)
	{
		return GuardBrokenOrRiposteSeverChance > 0.0f && Roll <= GuardBrokenOrRiposteSeverChance;
	}

	if (bIsLethal)
	{
		const float LethalChance = bIsHeavy ? HeavyLethalSeverChance : LightLethalSeverChance;
		if (LethalChance <= 0.0f)
		{
			return false;
		}
		const float StrBonus = (AttackerStrength >= MinStrengthForLiveSever) ? 0.12f : 0.0f;
		return Roll <= FMath::Clamp(LethalChance + StrBonus, 0.0f, 0.95f);
	}

	// Non-lethal live dismemberment (without guard-break/riposte) is earned via heavy strike + sufficient Strength
	if (bIsHeavy && AttackerStrength >= MinStrengthForLiveSever && HeavyLiveSeverChance > 0.0f)
	{
		const float StrBonus = FMath::Clamp((AttackerStrength - MinStrengthForLiveSever) * 0.02f, 0.0f, 0.25f);
		return Roll <= FMath::Clamp(HeavyLiveSeverChance + StrBonus, 0.0f, 0.85f);
	}

	return false;
}

bool UAshenGoreProfile::Validate(FString& OutError) const
{
	if (Zones.Num() == 0)
	{
		OutError = TEXT("Zones array is empty");
		return false;
	}
	TSet<FName> SeenZones;
	for (const FAshenGoreZoneConfig& Z : Zones)
	{
		if (Z.ZoneId.IsNone() || Z.HideBone.IsNone() || Z.ParentBone.IsNone())
		{
			OutError = FString::Printf(TEXT("Zone '%s' missing ZoneId/HideBone/ParentBone"), *Z.ZoneId.ToString());
			return false;
		}
		if (SeenZones.Contains(Z.ZoneId))
		{
			OutError = FString::Printf(TEXT("Duplicate ZoneId '%s'"), *Z.ZoneId.ToString());
			return false;
		}
		SeenZones.Add(Z.ZoneId);
		if (Z.StumpMesh.IsNull())
		{
			OutError = FString::Printf(TEXT("Zone '%s' missing StumpMesh"), *Z.ZoneId.ToString());
			return false;
		}
		if (Z.RigidGibMesh.IsNull() && Z.SkinnedGibMesh.IsNull())
		{
			OutError = FString::Printf(TEXT("Zone '%s' missing both RigidGibMesh and SkinnedGibMesh"), *Z.ZoneId.ToString());
			return false;
		}
	}
	return true;
}

void UAshenGoreProfile::PreloadGoreAssets() const
{
	for (const FAshenGoreZoneConfig& Z : Zones)
	{
		if (!Z.StumpMesh.IsNull()) { Z.StumpMesh.LoadSynchronous(); }
		if (!Z.RigidGibMesh.IsNull()) { Z.RigidGibMesh.LoadSynchronous(); }
		if (!Z.SkinnedGibMesh.IsNull()) { Z.SkinnedGibMesh.LoadSynchronous(); }
	}
}

AAshenSeveredGibActor::AAshenSeveredGibActor()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = false; // Cosmetic per-client actor spawned from replicated sever mask + seed (Rule 11)

	RigidMeshComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RigidGibMesh"));
	SetRootComponent(RigidMeshComp);
	RigidMeshComp->SetMobility(EComponentMobility::Movable);
	RigidMeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RigidMeshComp->SetVisibility(false);

	SkinnedMeshComp = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("SkinnedGibMesh"));
	SkinnedMeshComp->SetupAttachment(RigidMeshComp);
	SkinnedMeshComp->SetMobility(EComponentMobility::Movable);
	SkinnedMeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SkinnedMeshComp->SetVisibility(false);
}

void AAshenSeveredGibActor::EnforceWorldGibCap(UWorld* World, int32 MaxWorldGibs)
{
	if (!World || MaxWorldGibs < 1)
	{
		return;
	}
	TArray<AAshenSeveredGibActor*> Existing;
	for (TActorIterator<AAshenSeveredGibActor> It(World); It; ++It)
	{
		if (*It && !(*It)->IsActorBeingDestroyed())
		{
			Existing.Add(*It);
		}
	}
	Existing.Sort([](const AAshenSeveredGibActor& A, const AAshenSeveredGibActor& B)
	{
		return A.GetGameTimeSinceCreation() > B.GetGameTimeSinceCreation();
	});
	while (Existing.Num() >= MaxWorldGibs)
	{
		AAshenSeveredGibActor* Oldest = Existing[0];
		Existing.RemoveAt(0);
		if (Oldest)
		{
			Oldest->Destroy();
		}
	}
}

AAshenSeveredGibActor* AAshenSeveredGibActor::SpawnRigidGib(
	UWorld* World,
	UStaticMesh* GibMesh,
	const FTransform& WorldTransform,
	const FVector& Impulse,
	int32 RandomSeed,
	int32 MaxWorldGibs,
	float LifetimeSec)
{
	if (!World || !GibMesh)
	{
		return nullptr;
	}
	EnforceWorldGibCap(World, MaxWorldGibs);

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAshenSeveredGibActor* Gib = World->SpawnActor<AAshenSeveredGibActor>(AAshenSeveredGibActor::StaticClass(), WorldTransform, Params);
	if (!Gib || !Gib->RigidMeshComp)
	{
		return nullptr;
	}

	Gib->DripSeed = RandomSeed;
	Gib->SetLifeSpan(FMath::Max(5.0f, LifetimeSec));
	if (Gib->SkinnedMeshComp)
	{
		Gib->SkinnedMeshComp->DestroyComponent();
		Gib->SkinnedMeshComp = nullptr;
	}
	Gib->RigidMeshComp->SetStaticMesh(GibMesh);
	Gib->RigidMeshComp->SetVisibility(true);
	Gib->RigidMeshComp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Gib->RigidMeshComp->SetCollisionObjectType(ECC_PhysicsBody);
	Gib->RigidMeshComp->SetCollisionResponseToAllChannels(ECR_Block);
	Gib->RigidMeshComp->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	Gib->RigidMeshComp->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Gib->RigidMeshComp->SetSimulatePhysics(true);
	Gib->RigidMeshComp->SetEnableGravity(true);

	FRandomStream Rng(RandomSeed);
	const FVector LaunchVel = Impulse + FVector(Rng.FRandRange(-45.f, 45.f), Rng.FRandRange(-45.f, 45.f), Rng.FRandRange(90.f, 175.f));
	Gib->RigidMeshComp->AddImpulse(LaunchVel, NAME_None, true);
	Gib->RigidMeshComp->SetPhysicsAngularVelocityInDegrees(FVector(
		Rng.FRandRange(-360.f, 360.f), Rng.FRandRange(-360.f, 360.f), Rng.FRandRange(-360.f, 360.f)));
	return Gib;
}

AAshenSeveredGibActor* AAshenSeveredGibActor::SpawnSkinnedGib(
	UWorld* World,
	USkeletalMesh* GibMesh,
	USkeletalMeshComponent* SourceBodyMesh,
	FName RootImpulseBone,
	const FVector& Impulse,
	int32 RandomSeed,
	int32 MaxWorldGibs,
	float LifetimeSec)
{
	if (!World || !GibMesh || !SourceBodyMesh)
	{
		return nullptr;
	}
	EnforceWorldGibCap(World, MaxWorldGibs);

	const FTransform BodyTM = SourceBodyMesh->GetComponentTransform();
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAshenSeveredGibActor* Gib = World->SpawnActor<AAshenSeveredGibActor>(AAshenSeveredGibActor::StaticClass(), BodyTM, Params);
	if (!Gib || !Gib->SkinnedMeshComp)
	{
		return nullptr;
	}

	Gib->DripSeed = RandomSeed;
	Gib->TrackedBoneName = RootImpulseBone;
	Gib->SetLifeSpan(FMath::Max(5.0f, LifetimeSec));

	// Detach SkinnedMeshComp cleanly BEFORE promoting it to RootComponent (never leave a cyclic AttachParent!)
	Gib->SkinnedMeshComp->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	if (Gib->RigidMeshComp)
	{
		Gib->RigidMeshComp->DestroyComponent();
		Gib->RigidMeshComp = nullptr;
	}
	Gib->SetRootComponent(Gib->SkinnedMeshComp);
	Gib->SkinnedMeshComp->SetWorldTransform(BodyTM);
	Gib->SkinnedMeshComp->SetSkeletalMeshAsset(GibMesh);
	Gib->SkinnedMeshComp->SetBoundsScale(4.0f);
	Gib->SkinnedMeshComp->SetVisibility(true);
	Gib->SkinnedMeshComp->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

	// Copy the exact live component-space bone transforms by BoneName from SourceBodyMesh (0.00 mm live pose match!)
	TArray<FTransform> CopiedCompBones;
	const TArray<FTransform>& SrcCompBones = SourceBodyMesh->GetComponentSpaceTransforms();
	if (SrcCompBones.Num() > 0)
	{
		if (Gib->SkinnedMeshComp->GetEditableComponentSpaceTransforms().Num() == 0)
		{
			Gib->SkinnedMeshComp->RefreshBoneTransforms();
		}
		TArray<FTransform>& DstEditable = Gib->SkinnedMeshComp->GetEditableComponentSpaceTransforms();
		const int32 DstNum = DstEditable.Num();
		for (int32 DstIdx = 0; DstIdx < DstNum; ++DstIdx)
		{
			const FName BoneName = Gib->SkinnedMeshComp->GetBoneName(DstIdx);
			const int32 SrcIdx = SourceBodyMesh->GetBoneIndex(BoneName);
			if (SrcIdx != INDEX_NONE && SrcCompBones.IsValidIndex(SrcIdx))
			{
				DstEditable[DstIdx] = SrcCompBones[SrcIdx];
			}
		}
		CopiedCompBones = DstEditable;
	}

	Gib->SkinnedMeshComp->SetCollisionProfileName(TEXT("Ragdoll"));
	Gib->SkinnedMeshComp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Gib->SkinnedMeshComp->SetCollisionObjectType(ECC_PhysicsBody);
	Gib->SkinnedMeshComp->SetCollisionResponseToAllChannels(ECR_Block);
	Gib->SkinnedMeshComp->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	Gib->SkinnedMeshComp->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);

	if (GibMesh->GetPhysicsAsset())
	{
		// Limb-only PhysicsAsset contains ONLY the severed limb's bones (zero phantom torso/head bodies!)
		if (CopiedCompBones.Num() > 0)
		{
			Gib->SkinnedMeshComp->UpdateKinematicBonesToAnim(
				CopiedCompBones,
				ETeleportType::TeleportPhysics,
				/*bNeedsSkinning=*/true);
		}
		Gib->SkinnedMeshComp->SetAllBodiesSimulatePhysics(true);
		Gib->SkinnedMeshComp->SetAllBodiesPhysicsBlendWeight(1.0f);
		Gib->SkinnedMeshComp->SetSimulatePhysics(true);
		Gib->SkinnedMeshComp->WakeAllRigidBodies();
		Gib->SkinnedMeshComp->UpdateBounds();

		FRandomStream Rng(RandomSeed);
		const FVector LaunchVel = Impulse + FVector(Rng.FRandRange(-40.f, 40.f), Rng.FRandRange(-40.f, 40.f), Rng.FRandRange(80.f, 160.f));
		const FName ImpulseBone = (Gib->SkinnedMeshComp->GetBoneIndex(RootImpulseBone) != INDEX_NONE) ? RootImpulseBone : NAME_None;
		Gib->SkinnedMeshComp->AddImpulse(LaunchVel, ImpulseBone, true);
	}
	return Gib;
}

void AAshenSeveredGibActor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (RemainingBloodDrips <= 0)
	{
		SetActorTickEnabled(false);
		return;
	}
	DripTimer -= DeltaTime;
	if (DripTimer <= 0.0f)
	{
		DripTimer = 0.35f;
		RemainingBloodDrips--;
		if (UWorld* World = GetWorld())
		{
			if (UAshenCombatVFXSubsystem* VFX = World->GetSubsystem<UAshenCombatVFXSubsystem>())
			{
				FVector Loc = GetActorLocation();
				if (SkinnedMeshComp && SkinnedMeshComp->IsVisible() && !TrackedBoneName.IsNone()
					&& SkinnedMeshComp->GetBoneIndex(TrackedBoneName) != INDEX_NONE)
				{
					Loc = SkinnedMeshComp->GetBoneLocation(TrackedBoneName);
				}
				VFX->SpawnPersistentBloodDecal(Loc, FVector::DownVector, DripSeed + RemainingBloodDrips * 37, false, this, 22.f, RemainingBloodDrips == 0);
			}
		}
	}
}
