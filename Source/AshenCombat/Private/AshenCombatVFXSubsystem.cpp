// Copyright Ashen Spire. All Rights Reserved.

#include "AshenCombatVFXSubsystem.h"
#include "AshenCombatModule.h"
#include "Components/DecalComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "TimerManager.h"
#include "WeaponDataAsset.h"

const TCHAR* UAshenCombatVFXSubsystem::BloodDecalSplatterPath = TEXT("/Game/BloodDecals/Materials/MI_Blood_Splatter.MI_Blood_Splatter");
const TCHAR* UAshenCombatVFXSubsystem::BloodDecalTrailPath    = TEXT("/Game/BloodDecals/Materials/MI_Blood_Trail.MI_Blood_Trail");

void UAshenCombatVFXSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	LoadDefaultDecalMaterials();
}

void UAshenCombatVFXSubsystem::Deinitialize()
{
	for (TWeakObjectPtr<UDecalComponent>& WeakDecal : ActiveBloodDecals)
	{
		if (UDecalComponent* Decal = WeakDecal.Get())
		{
			Decal->DestroyComponent();
		}
	}
	ActiveBloodDecals.Empty();
	CachedNiagaraSystems.Empty();
	BloodDecalSplatterMat = nullptr;
	BloodDecalTrailMat = nullptr;
	bDefaultsLoaded = false;
	Super::Deinitialize();
}

void UAshenCombatVFXSubsystem::LoadDefaultDecalMaterials()
{
	if (bDefaultsLoaded)
	{
		return;
	}
	bDefaultsLoaded = true;
	BloodDecalSplatterMat = LoadObject<UMaterialInterface>(nullptr, BloodDecalSplatterPath);
	if (!BloodDecalSplatterMat)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("UAshenCombatVFXSubsystem: Missing BloodDecal splatter material '%s'."), BloodDecalSplatterPath);
	}
	BloodDecalTrailMat = LoadObject<UMaterialInterface>(nullptr, BloodDecalTrailPath);
	if (!BloodDecalTrailMat)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("UAshenCombatVFXSubsystem: Missing BloodDecal trail material '%s'."), BloodDecalTrailPath);
	}
}

bool UAshenCombatVFXSubsystem::ValidateDefaultAssets(TArray<FString>& OutErrors) const
{
	bool bOk = true;
	if (!BloodDecalSplatterMat)
	{
		OutErrors.Add(FString::Printf(TEXT("UAshenCombatVFXSubsystem missing '%s'"), BloodDecalSplatterPath));
		bOk = false;
	}
	if (!BloodDecalTrailMat)
	{
		OutErrors.Add(FString::Printf(TEXT("UAshenCombatVFXSubsystem missing '%s'"), BloodDecalTrailPath));
		bOk = false;
	}
	return bOk;
}

UNiagaraSystem* UAshenCombatVFXSubsystem::CacheSoftNiagara(const TSoftObjectPtr<UNiagaraSystem>& VfxPtr, const TCHAR* ContextLabel)
{
	if (VfxPtr.IsNull())
	{
		return nullptr;
	}
	const FSoftObjectPath Key = VfxPtr.ToSoftObjectPath();
	if (const TObjectPtr<UNiagaraSystem>* Existing = CachedNiagaraSystems.Find(Key))
	{
		return Existing->Get();
	}
	UNiagaraSystem* Loaded = VfxPtr.LoadSynchronous();
	if (!Loaded)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("UAshenCombatVFXSubsystem: Failed to preload Niagara '%s' (%s)."), *Key.ToString(), ContextLabel);
		return nullptr;
	}
	CachedNiagaraSystems.Add(Key, Loaded);
	return Loaded;
}

void UAshenCombatVFXSubsystem::PreloadWeaponVFX(const UWeaponDataAsset* Weapon)
{
	if (!Weapon)
	{
		return;
	}
	const FString Label = GetNameSafe(Weapon);
	CacheSoftNiagara(Weapon->VFX_SparksMetal, *Label);
	CacheSoftNiagara(Weapon->VFX_SparksParry, *Label);
	CacheSoftNiagara(Weapon->VFX_BloodHit, *Label);
	CacheSoftNiagara(Weapon->VFX_GuardBreak, *Label);
}

UNiagaraSystem* UAshenCombatVFXSubsystem::ResolveNiagara(const TSoftObjectPtr<UNiagaraSystem>& VfxPtr) const
{
	if (VfxPtr.IsNull())
	{
		return nullptr;
	}
	const FSoftObjectPath Key = VfxPtr.ToSoftObjectPath();
	if (const TObjectPtr<UNiagaraSystem>* Found = CachedNiagaraSystems.Find(Key))
	{
		if (Found->Get())
		{
			return Found->Get();
		}
	}
	if (UNiagaraSystem* AlreadyLoaded = VfxPtr.Get())
	{
		return AlreadyLoaded;
	}
	UE_LOG(LogAshenCombat, Error, TEXT("UAshenCombatVFXSubsystem::ResolveNiagara: Niagara '%s' was not preloaded (call PreloadWeaponVFX on equip)."), *Key.ToString());
	return nullptr;
}

FVector UAshenCombatVFXSubsystem::ComputeOutwardBloodSprayDirection(const FVector& SwingDirection, const FVector& AttackerLocation, const FVector& ImpactLocation)
{
	const FVector SafeSwing = SwingDirection.IsNearlyZero() ? FVector::ForwardVector : SwingDirection.GetSafeNormal();
	FVector Away2D = ImpactLocation - AttackerLocation;
	Away2D.Z = 0.f;
	if (Away2D.IsNearlyZero())
	{
		return SafeSwing;
	}
	Away2D.Normalize();

	// Keep lateral slash momentum while guaranteeing blood always projects OUTWARD past the struck target (never back onto the attacker side)!
	FVector Blended = SafeSwing * 0.65f + Away2D * 0.90f;
	if (FVector::DotProduct(Blended.GetSafeNormal(), Away2D) < 0.45f)
	{
		Blended = Away2D + FVector(0.f, 0.f, SafeSwing.Z * 0.35f);
	}
	return Blended.GetSafeNormal(SMALL_NUMBER, Away2D);
}

FVector UAshenCombatVFXSubsystem::ComputeFloorDecalDropPoint(const FVector& ImpactLocation, const FVector& SprayDirection, float ForwardOffsetCm)
{
	FVector FlatSpray = SprayDirection;
	FlatSpray.Z = 0.f;
	if (!FlatSpray.IsNearlyZero())
	{
		FlatSpray.Normalize();
	}
	return ImpactLocation + FlatSpray * FMath::Max(1.f, ForwardOffsetCm) + FVector(0.f, 0.f, 24.f);
}

FRotator UAshenCombatVFXSubsystem::ComputeSprayRotation(const FVector& SprayDirection, float LocalYawOffsetDeg)
{
	const FVector SafeDir = SprayDirection.IsNearlyZero() ? FVector::ForwardVector : SprayDirection.GetSafeNormal();
	FRotator Rot = SafeDir.Rotation();
	if (!FMath::IsNearlyZero(LocalYawOffsetDeg))
	{
		Rot.Yaw = FRotator::NormalizeAxis(Rot.Yaw + LocalYawOffsetDeg);
	}
	return Rot;
}

FRotator UAshenCombatVFXSubsystem::ComputeSparkRotation(const FVector& SparkNormal)
{
	const FVector SafeDir = SparkNormal.IsNearlyZero() ? FVector::UpVector : SparkNormal.GetSafeNormal();
	return SafeDir.Rotation();
}

FRotator UAshenCombatVFXSubsystem::ComputeFloorDecalRotation(const FVector& SurfaceNormal, const FVector& SprayDirection, float JitterDeg)
{
	// UE decals project along local -X into the surface. MakeFromXZ(-SurfaceNormal, ForwardAlongSurface) aligns decal X into surface and Z/Y along spray!
	const FVector SafeNorm = SurfaceNormal.IsNearlyZero() ? FVector::UpVector : SurfaceNormal.GetSafeNormal();
	const FVector ProjAxis = -SafeNorm;
	FVector Tangent = FVector::VectorPlaneProject(SprayDirection, SafeNorm);
	if (Tangent.IsNearlyZero())
	{
		Tangent = (FMath::Abs(SafeNorm.Z) < 0.9f) ? FVector::UpVector : FVector::ForwardVector;
		Tangent = FVector::VectorPlaneProject(Tangent, SafeNorm);
	}
	Tangent.Normalize();
	if (!FMath::IsNearlyZero(JitterDeg))
	{
		Tangent = Tangent.RotateAngleAxis(JitterDeg, SafeNorm).GetSafeNormal();
	}
	// Align decal projection (-X = -SafeNorm -> +X = ProjAxis) and tangent (+Y along spray direction so directional trails point OUTWARD along swing!)
	const FMatrix Mat = FRotationMatrix::MakeFromXY(ProjAxis, Tangent);
	return Mat.Rotator();
}

FVector UAshenCombatVFXSubsystem::ClampClearOfLocalCamera(const FVector& WorldLocation) const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return WorldLocation;
	}
	FVector SafeLoc = WorldLocation;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		if (!PC || !PC->IsLocalController())
		{
			continue;
		}
		FVector CamLoc;
		FRotator CamRot;
		PC->GetPlayerViewPoint(CamLoc, CamRot);
		const FVector ToImpact = SafeLoc - CamLoc;
		if (ToImpact.SizeSquared() < 85.f * 85.f)
		{
			const FVector PushDir = ToImpact.IsNearlyZero() ? CamRot.Vector() : ToImpact.GetSafeNormal();
			SafeLoc = CamLoc + PushDir * 90.f + FVector(0.f, 0.f, -14.f);
		}
		break;
	}
	return SafeLoc;
}

bool UAshenCombatVFXSubsystem::SpawnNiagaraBurst(
	const TSoftObjectPtr<UNiagaraSystem>& SystemPtr,
	const FVector& WorldLocation,
	const FVector& OutwardDirection,
	float AutoDeactivateSeconds,
	float LocalYawOffsetDeg)
{
	UWorld* World = GetWorld();
	if (!World || IsRunningCommandlet())
	{
		return false;
	}
	if (SystemPtr.IsNull())
	{
		UE_LOG(LogAshenCombat, Error, TEXT("UAshenCombatVFXSubsystem::SpawnNiagaraBurst: Null NiagaraSystem reference."));
		return false;
	}
	UNiagaraSystem* System = ResolveNiagara(SystemPtr);
	if (!System)
	{
		return false;
	}

	const FVector SafeLoc = ClampClearOfLocalCamera(WorldLocation);
	const FRotator Rot = ComputeSprayRotation(OutwardDirection, LocalYawOffsetDeg);
	if (UNiagaraComponent* Comp = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
		World, System, SafeLoc, Rot, FVector::OneVector, true, true, ENCPoolMethod::AutoRelease))
	{
		if (AutoDeactivateSeconds > 0.f)
		{
			TWeakObjectPtr<UNiagaraComponent> WeakComp(Comp);
			TWeakObjectPtr<UNiagaraSystem> ExpectedAsset(System);
			FTimerHandle DeactivateHandle;
			World->GetTimerManager().SetTimer(
				DeactivateHandle,
				[WeakComp, ExpectedAsset]()
				{
					if (UNiagaraComponent* Live = WeakComp.Get())
					{
						if (Live->IsActive() && Live->GetAsset() == ExpectedAsset.Get())
						{
							Live->Deactivate();
						}
					}
				},
				AutoDeactivateSeconds,
				false);
		}
		return true;
	}
	return false;
}

UDecalComponent* UAshenCombatVFXSubsystem::SpawnPersistentBloodDecal(
	const FVector& ImpactLocation,
	const FVector& SprayDirection,
	int32 RandomSeed,
	bool bIsHeavy,
	const AActor* IgnoredActor)
{
	UWorld* World = GetWorld();
	if (!World || IsRunningCommandlet())
	{
		return nullptr;
	}
	if (!bDefaultsLoaded)
	{
		LoadDefaultDecalMaterials();
	}

	FRandomStream Rng(RandomSeed != 0 ? RandomSeed : 1337);
	const bool bUseTrail = (Rng.FRand() < 0.65f);
	UMaterialInterface* DecalMat = bUseTrail ? BloodDecalTrailMat.Get() : BloodDecalSplatterMat.Get();
	if (!DecalMat)
	{
		DecalMat = BloodDecalSplatterMat.Get() ? BloodDecalSplatterMat.Get() : BloodDecalTrailMat.Get();
	}
	if (!DecalMat)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("UAshenCombatVFXSubsystem::SpawnPersistentBloodDecal: No BloodDecal material loaded."));
		return nullptr;
	}

	const FVector SafeSpray = SprayDirection.IsNearlyZero() ? FVector::ForwardVector : SprayDirection.GetSafeNormal();
	FCollisionQueryParams QP(SCENE_QUERY_STAT(AshenBloodDecalTrace), false, IgnoredActor);

	FHitResult SurfaceHit;
	bool bHasSurface = false;

	// 1. Check for nearby wall/pillar behind the struck target along SprayDirection (classic arterial wall splash!)
	const FVector WallStart = ImpactLocation;
	const FVector WallEnd = ImpactLocation + SafeSpray * 130.f;
	if (World->LineTraceSingleByChannel(SurfaceHit, WallStart, WallEnd, ECC_WorldStatic, QP) &&
		FMath::Abs(SurfaceHit.ImpactNormal.Z) < 0.55f)
	{
		bHasSurface = true;
	}

	// 2. Otherwise project downward forward along SprayDirection onto the floor so the splatter lands on the exit side AWAY from the attacker!
	if (!bHasSurface)
	{
		const float ForwardOffsetCm = bIsHeavy ? Rng.FRandRange(48.f, 78.f) : Rng.FRandRange(34.f, 58.f);
		const FVector DropStart = ComputeFloorDecalDropPoint(ImpactLocation, SafeSpray, ForwardOffsetCm);
		const FVector DropEnd = DropStart - FVector(0.f, 0.f, 280.f);
		bHasSurface = World->LineTraceSingleByChannel(SurfaceHit, DropStart, DropEnd, ECC_WorldStatic, QP);
	}

	if (!bHasSurface)
	{
		return nullptr;
	}

	// Prune dead decals and enforce bounded ring buffer (MaxActiveBloodDecals)
	ActiveBloodDecals.RemoveAll([](const TWeakObjectPtr<UDecalComponent>& W) { return !W.IsValid(); });
	while (ActiveBloodDecals.Num() >= MaxActiveBloodDecals)
	{
		if (UDecalComponent* Oldest = ActiveBloodDecals[0].Get())
		{
			Oldest->DestroyComponent();
		}
		ActiveBloodDecals.RemoveAt(0);
	}

	const float SizeScale = bIsHeavy ? Rng.FRandRange(1.05f, 1.35f) : Rng.FRandRange(0.75f, 1.05f);
	const FVector DecalSize(24.f, 52.f * SizeScale, 36.f * SizeScale);
	const float JitterDeg = Rng.FRandRange(-10.f, 10.f);
	const FRotator DecalRot = ComputeFloorDecalRotation(SurfaceHit.ImpactNormal, SafeSpray, JitterDeg);

	if (UDecalComponent* Decal = UGameplayStatics::SpawnDecalAtLocation(
		World,
		DecalMat,
		DecalSize,
		SurfaceHit.ImpactPoint,
		DecalRot,
		24.0f))
	{
		Decal->SetFadeScreenSize(0.002f);
		Decal->SetFadeOut(18.0f, 4.0f, false);
		ActiveBloodDecals.Add(Decal);
		return Decal;
	}
	return nullptr;
}

void UAshenCombatVFXSubsystem::PlayImpactVFX(const UWeaponDataAsset* Weapon, const FAshenImpactCue& Cue, const AActor* IgnoredActor)
{
	if (!Weapon)
	{
		return;
	}
	if (Cue.bIsParry)
	{
		SpawnNiagaraBurst(Weapon->VFX_SparksParry, Cue.Location, Cue.SparkNormal, 0.45f);
		return;
	}
	if (Cue.bIsBlocked)
	{
		SpawnNiagaraBurst(Weapon->VFX_SparksMetal, Cue.Location, Cue.SparkNormal, 0.35f);
		return;
	}
	if (Cue.bIsGuardBreak)
	{
		SpawnNiagaraBurst(Weapon->VFX_GuardBreak, Cue.Location, Cue.SparkNormal, 0.f);
		return;
	}
	if (Cue.bIsPostureBreak)
	{
		SpawnNiagaraBurst(Weapon->VFX_GuardBreak, Cue.Location, Cue.SparkNormal, 0.f);
	}
	if (Cue.SoundEvent == EAshenCombatSoundEvent::HitArmor || Cue.bIsHeavy)
	{
		SpawnNiagaraBurst(Weapon->VFX_SparksMetal, Cue.Location, Cue.SparkNormal, 0.35f);
	}

	// Blood sprays OUTWARD along Cue.SprayDirection (+SwingDirection, away from the struck body!), NEVER back into the victim!
	SpawnNiagaraBurst(Weapon->VFX_BloodHit, Cue.Location, Cue.SprayDirection, 0.f, BloodHitEmitAxisYawOffsetDeg);
	SpawnPersistentBloodDecal(Cue.Location, Cue.SprayDirection, Cue.RandomSeed, Cue.bIsHeavy, IgnoredActor);
}

int32 UAshenCombatVFXSubsystem::GetActiveBloodDecalCount() const
{
	int32 Alive = 0;
	for (const TWeakObjectPtr<UDecalComponent>& W : ActiveBloodDecals)
	{
		if (W.IsValid())
		{
			++Alive;
		}
	}
	return Alive;
}
