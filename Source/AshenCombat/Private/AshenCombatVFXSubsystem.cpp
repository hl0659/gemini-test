// Copyright Ashen Spire. All Rights Reserved.

#include "AshenCombatVFXSubsystem.h"
#include "AshenCombatModule.h"
#include "Components/DecalComponent.h"
#include "Components/PointLightComponent.h"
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
const TCHAR* UAshenCombatVFXSubsystem::BloodDecalPoolPath     = TEXT("/Game/BloodDecals/Materials/MI_Blood_PoolFootprints.MI_Blood_PoolFootprints");
const TCHAR* UAshenCombatVFXSubsystem::BloodDecalTrailPath     = TEXT("/Game/BloodDecals/Materials/MI_Blood_Trail.MI_Blood_Trail");
const TCHAR* UAshenCombatVFXSubsystem::PushAirWavePath         = TEXT("/Game/Art/VFX/NS_Ashen_Push_AirWave.NS_Ashen_Push_AirWave");
const TCHAR* UAshenCombatVFXSubsystem::GroundSlamShockwavePath = TEXT("/Game/Art/VFX/NS_Ashen_GroundSlam_Shockwave.NS_Ashen_GroundSlam_Shockwave");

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
	for (TWeakObjectPtr<UPointLightComponent>& WeakFlash : ActiveImpactFlashes)
	{
		if (UPointLightComponent* Flash = WeakFlash.Get())
		{
			Flash->DestroyComponent();
		}
	}
	ActiveImpactFlashes.Empty();
	TelemetryEvents.Empty();
	CachedNiagaraSystems.Empty();
	BloodDecalSplatterMat = nullptr;
	BloodDecalPoolMat = nullptr;
	BloodDecalTrailMat = nullptr;
	PushAirWaveSystem = nullptr;
	GroundSlamShockwaveSystem = nullptr;
	bDefaultsLoaded = false;
	bSuppressVFXForTest = false;
	bRecordTelemetry = false;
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
	BloodDecalPoolMat = LoadObject<UMaterialInterface>(nullptr, BloodDecalPoolPath);
	if (!BloodDecalPoolMat)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("UAshenCombatVFXSubsystem: Missing BloodDecal pool material '%s'."), BloodDecalPoolPath);
	}
	BloodDecalTrailMat = LoadObject<UMaterialInterface>(nullptr, BloodDecalTrailPath);
	if (!BloodDecalTrailMat)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("UAshenCombatVFXSubsystem: Missing BloodDecal trail material '%s'."), BloodDecalTrailPath);
	}
	PushAirWaveSystem = LoadObject<UNiagaraSystem>(nullptr, PushAirWavePath);
	if (!PushAirWaveSystem)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("UAshenCombatVFXSubsystem: Missing PushAirWave system '%s'."), PushAirWavePath);
	}
	GroundSlamShockwaveSystem = LoadObject<UNiagaraSystem>(nullptr, GroundSlamShockwavePath);
	if (!GroundSlamShockwaveSystem)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("UAshenCombatVFXSubsystem: Missing GroundSlamShockwave system '%s'."), GroundSlamShockwavePath);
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
	if (!BloodDecalPoolMat)
	{
		OutErrors.Add(FString::Printf(TEXT("UAshenCombatVFXSubsystem missing '%s'"), BloodDecalPoolPath));
		bOk = false;
	}
	if (!BloodDecalTrailMat)
	{
		OutErrors.Add(FString::Printf(TEXT("UAshenCombatVFXSubsystem missing '%s'"), BloodDecalTrailPath));
		bOk = false;
	}
	if (!PushAirWaveSystem)
	{
		OutErrors.Add(FString::Printf(TEXT("UAshenCombatVFXSubsystem missing '%s'"), PushAirWavePath));
		bOk = false;
	}
	if (!GroundSlamShockwaveSystem)
	{
		OutErrors.Add(FString::Printf(TEXT("UAshenCombatVFXSubsystem missing '%s'"), GroundSlamShockwavePath));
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

float UAshenCombatVFXSubsystem::ComputeBloodDecalSizeScale(float DamageAmount, bool bIsHeavy, bool bIsLethal)
{
	const float DmgNorm = FMath::Clamp(DamageAmount, 5.f, 80.f) / 30.f;
	const float Scale = 0.72f + DmgNorm * 0.58f + (bIsHeavy ? 0.28f : 0.f) + (bIsLethal ? 0.42f : 0.f);
	return FMath::Clamp(Scale, 0.80f, 2.20f);
}

int32 UAshenCombatVFXSubsystem::ComputeBloodDecalClusterCount(float DamageAmount, bool bIsHeavy, bool bIsLethal)
{
	if (bIsLethal || DamageAmount >= 34.f)
	{
		return 3;
	}
	if (bIsHeavy || DamageAmount >= 26.f)
	{
		return 3;
	}
	return 2;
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

bool UAshenCombatVFXSubsystem::SpawnGroundSlamShockwave(const FVector& ImpactLocation, float RadiusCm)
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return false;
	}
	LoadDefaultDecalMaterials();
	if (!GroundSlamShockwaveSystem)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("UAshenCombatVFXSubsystem::SpawnGroundSlamShockwave: missing '%s' (fail-closed Rule 6)."), GroundSlamShockwavePath);
		return false;
	}
	if (bRecordTelemetry)
	{
		RecordExternalVFXEvent(TEXT("GroundSlamShockwave"), GroundSlamShockwavePath, ImpactLocation, FVector::UpVector, bSuppressVFXForTest);
	}
	if (bSuppressVFXForTest)
	{
		return true;
	}
	const float UniformScale = FMath::Clamp(RadiusCm / 240.f, 0.5f, 2.5f);
	UNiagaraComponent* Comp = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
		World,
		GroundSlamShockwaveSystem,
		ImpactLocation + FVector(0.f, 0.f, 6.f),
		FRotator::ZeroRotator,
		FVector(UniformScale),
		/*bAutoDestroy=*/true,
		/*bAutoActivate=*/true,
		ENCPoolMethod::None,
		/*bPreCullCheck=*/false);
	return Comp != nullptr;
}

bool UAshenCombatVFXSubsystem::SpawnNiagaraBurst(
	const TSoftObjectPtr<UNiagaraSystem>& SystemPtr,
	const FVector& WorldLocation,
	const FVector& OutwardDirection,
	float AutoDeactivateSeconds,
	float LocalYawOffsetDeg,
	float Scale)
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
	if (bSuppressVFXForTest)
	{
		RecordExternalVFXEvent(TEXT("Niagara"), System->GetPathName(), SafeLoc, OutwardDirection, true);
		return false;
	}
	const float SafeScale = FMath::Clamp(Scale, 0.35f, 2.5f);
	if (UNiagaraComponent* Comp = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
		World, System, SafeLoc, Rot, FVector(SafeScale), true, true, ENCPoolMethod::AutoRelease))
	{
		RecordExternalVFXEvent(TEXT("Niagara"), System->GetPathName(), SafeLoc, OutwardDirection, false);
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
	const AActor* IgnoredActor,
	float DamageAmount,
	bool bIsLethal)
{
	UWorld* World = GetWorld();
	if (!World || IsRunningCommandlet())
	{
		return nullptr;
	}
	if (bSuppressVFXForTest)
	{
		RecordExternalVFXEvent(TEXT("BloodDecal"), BloodDecalSplatterPath, ImpactLocation, SprayDirection, true);
		return nullptr;
	}
	if (!bDefaultsLoaded)
	{
		LoadDefaultDecalMaterials();
	}
	if (!BloodDecalSplatterMat && !BloodDecalPoolMat && !BloodDecalTrailMat)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("UAshenCombatVFXSubsystem::SpawnPersistentBloodDecal: No BloodDecal material loaded."));
		return nullptr;
	}

	FRandomStream Rng(RandomSeed != 0 ? RandomSeed : 1337);
	const FVector SafeSpray = SprayDirection.IsNearlyZero() ? FVector::ForwardVector : SprayDirection.GetSafeNormal();
	FCollisionQueryParams QP(SCENE_QUERY_STAT(AshenBloodDecalTrace), false, IgnoredActor);

	const float BaseScale = ComputeBloodDecalSizeScale(DamageAmount, bIsHeavy, bIsLethal);
	const int32 ClusterCount = ComputeBloodDecalClusterCount(DamageAmount, bIsHeavy, bIsLethal);

	auto SpawnOneDecal = [&](const FHitResult& Hit, UMaterialInterface* Mat, const FVector& DecalSize, const FVector& TangentDir, float JitterDeg) -> UDecalComponent*
	{
		if (!Mat)
		{
			return nullptr;
		}
		ActiveBloodDecals.RemoveAll([](const TWeakObjectPtr<UDecalComponent>& W) { return !W.IsValid(); });
		while (ActiveBloodDecals.Num() >= MaxActiveBloodDecals)
		{
			if (UDecalComponent* Oldest = ActiveBloodDecals[0].Get())
			{
				Oldest->DestroyComponent();
			}
			ActiveBloodDecals.RemoveAt(0);
		}
		const FRotator DecalRot = ComputeFloorDecalRotation(Hit.ImpactNormal, TangentDir, JitterDeg);
		if (UDecalComponent* Decal = UGameplayStatics::SpawnDecalAtLocation(
			World,
			Mat,
			DecalSize,
			Hit.ImpactPoint,
			DecalRot,
			BloodDecalLifetimeSeconds))
		{
			Decal->SetFadeScreenSize(0.0015f);
			Decal->SetFadeOut(BloodDecalFadeStartSeconds, BloodDecalFadeDurationSeconds, false);
			ActiveBloodDecals.Add(Decal);
			return Decal;
		}
		return nullptr;
	};

	UDecalComponent* FirstDecal = nullptr;

	// 1. Check nearby vertical wall behind struck target along SprayDirection:
	//    MI_Blood_Trail is a vertical gravity-drip texture — use it ONLY on vertical walls oriented downward!
	FHitResult WallHit;
	if (World->LineTraceSingleByChannel(WallHit, ImpactLocation, ImpactLocation + SafeSpray * 145.f, ECC_WorldStatic, QP) &&
		FMath::Abs(WallHit.ImpactNormal.Z) < 0.55f)
	{
		const bool bUseWallDrip = (BloodDecalTrailMat != nullptr) && (Rng.FRand() < 0.60f);
		UMaterialInterface* WallMat = bUseWallDrip ? BloodDecalTrailMat.Get() : BloodDecalSplatterMat.Get();
		const float WallScale = BaseScale * Rng.FRandRange(0.85f, 1.15f);
		const FVector WallSize(22.f, 54.f * WallScale, 54.f * WallScale);
		// Gravity drips point straight downward (-UpVector) on vertical walls!
		const FVector WallTangent = bUseWallDrip ? -FVector::UpVector : SafeSpray;
		FirstDecal = SpawnOneDecal(WallHit, WallMat, WallSize, WallTangent, bUseWallDrip ? Rng.FRandRange(-8.f, 8.f) : Rng.FRandRange(0.f, 360.f));
	}

	// 2. Floor splatter cluster (NEVER use vertical-drip MI_Blood_Trail on horizontal floors!):
	//    Layer 1 core splatter/pool + 1-2 smaller staggered radial splashes fanned along the exit spray cone!
	FVector FlatSpray = SafeSpray;
	FlatSpray.Z = 0.f;
	if (FlatSpray.IsNearlyZero())
	{
		FlatSpray = FVector::ForwardVector;
	}
	else
	{
		FlatSpray.Normalize();
	}
	const FVector Lateral(-FlatSpray.Y, FlatSpray.X, 0.f);

	for (int32 i = 0; i < ClusterCount; ++i)
	{
		const bool bIsCore = (i == 0);
		// Keep non-lethal splatters tight behind the struck body (22..54 cm); lethal pools settle directly under/beside the fallen body!
		const float ForwardOffsetCm = (bIsCore && bIsLethal)
			? Rng.FRandRange(12.f, 28.f)
			: (bIsCore
				? Rng.FRandRange(24.f, 44.f)
				: Rng.FRandRange(38.f, 70.f) * (0.85f + 0.12f * i));
		const float SideScatterCm = bIsCore
			? Rng.FRandRange(-12.f, 12.f)
			: ((i % 2 == 1 ? 1.f : -1.f) * Rng.FRandRange(12.f, 30.f));

		const FVector DropStart = ComputeFloorDecalDropPoint(ImpactLocation, FlatSpray, ForwardOffsetCm) + Lateral * SideScatterCm;
		const FVector DropEnd = DropStart - FVector(0.f, 0.f, 280.f);
		FHitResult FloorHit;
		if (!World->LineTraceSingleByChannel(FloorHit, DropStart, DropEnd, ECC_WorldStatic, QP))
		{
			continue;
		}

		// Reserve large arterial pool (MI_Blood_PoolFootprints) strictly for LETHAL kills; living hits use clean MI_Blood_Splatter!
		UMaterialInterface* FloorMat = (bIsCore && bIsLethal && BloodDecalPoolMat)
			? BloodDecalPoolMat.Get()
			: BloodDecalSplatterMat.Get();
		const float SubScale = bIsCore
			? BaseScale * Rng.FRandRange(0.86f, 1.08f)
			: BaseScale * Rng.FRandRange(0.38f, 0.62f);
		const float RadiusY = 44.f * SubScale * Rng.FRandRange(0.88f, 1.14f);
		const float RadiusZ = 44.f * SubScale * Rng.FRandRange(0.88f, 1.14f);
		const FVector FloorSize(24.f, RadiusY, RadiusZ);
		if (UDecalComponent* Spawned = SpawnOneDecal(FloorHit, FloorMat, FloorSize, FlatSpray, Rng.FRandRange(0.f, 360.f)))
		{
			if (!FirstDecal)
			{
				FirstDecal = Spawned;
			}
		}
	}

	return FirstDecal;
}

void UAshenCombatVFXSubsystem::SpawnImpactFlashLight(const FVector& WorldLocation, float Intensity, float RadiusCm, float DurationSeconds)
{
	UWorld* World = GetWorld();
	if (!World || IsRunningCommandlet() || World->GetNetMode() == NM_DedicatedServer || Intensity <= 0.f)
	{
		return;
	}
	const FVector SafeLoc = ClampClearOfLocalCamera(WorldLocation);
	if (bSuppressVFXForTest)
	{
		RecordExternalVFXEvent(TEXT("ImpactFlash"), TEXT("TransientPointLight"), SafeLoc, FVector::UpVector, true);
		return;
	}
	ActiveImpactFlashes.RemoveAll([](const TWeakObjectPtr<UPointLightComponent>& W) { return !W.IsValid(); });
	while (ActiveImpactFlashes.Num() >= MaxActiveImpactFlashes)
	{
		if (UPointLightComponent* Oldest = ActiveImpactFlashes[0].Get())
		{
			Oldest->DestroyComponent();
		}
		ActiveImpactFlashes.RemoveAt(0);
	}
	AActor* HostActor = World->GetWorldSettings();
	if (!HostActor) { return; }
	UPointLightComponent* Flash = NewObject<UPointLightComponent>(HostActor);
	if (!Flash) { return; }
	Flash->SetWorldLocation(SafeLoc);
	Flash->SetLightColor(FLinearColor(1.0f, 0.78f, 0.38f));
	Flash->SetIntensity(Intensity);
	Flash->SetAttenuationRadius(RadiusCm);
	Flash->SetCastShadows(false);
	Flash->bUseInverseSquaredFalloff = false;
	Flash->RegisterComponentWithWorld(World);
	ActiveImpactFlashes.Add(Flash);
	RecordExternalVFXEvent(TEXT("ImpactFlash"), TEXT("TransientPointLight"), SafeLoc, FVector::UpVector, false);

	TWeakObjectPtr<UPointLightComponent> WeakFlash(Flash);
	FTimerHandle Handle;
	World->GetTimerManager().SetTimer(
		Handle,
		[WeakFlash]()
		{
			if (UPointLightComponent* Live = WeakFlash.Get())
			{
				Live->DestroyComponent();
			}
		},
		FMath::Clamp(DurationSeconds, 0.02f, 0.12f),
		false);
}

void UAshenCombatVFXSubsystem::PlayImpactVFX(const UWeaponDataAsset* Weapon, const FAshenImpactCue& Cue, const AActor* IgnoredActor)
{
	if (!Weapon)
	{
		return;
	}
	if (Cue.bIsParry)
	{
		SpawnNiagaraBurst(Weapon->VFX_SparksParry, Cue.Location, Cue.SparkNormal, 0.f, 0.f, 1.0f);
		SpawnImpactFlashLight(Cue.Location, 14.f, 210.f, 0.042f);
		return;
	}
	if (Cue.bIsBlocked)
	{
		SpawnNiagaraBurst(Weapon->VFX_SparksMetal, Cue.Location, Cue.SparkNormal, 0.f, 0.f, 1.0f);
		SpawnImpactFlashLight(Cue.Location, 8.f, 165.f, 0.035f);
		return;
	}
	if (Cue.bIsGuardBreak)
	{
		SpawnNiagaraBurst(Weapon->VFX_GuardBreak, Cue.Location, Cue.SparkNormal, 0.f, 0.f, 1.05f);
		SpawnImpactFlashLight(Cue.Location, 12.f, 195.f, 0.040f);
		return;
	}
	if (Cue.bIsPostureBreak)
	{
		SpawnNiagaraBurst(Weapon->VFX_GuardBreak, Cue.Location, Cue.SparkNormal, 0.f, 0.f, 1.05f);
		SpawnImpactFlashLight(Cue.Location, 12.f, 195.f, 0.040f);
	}
	if (Cue.SoundEvent == EAshenCombatSoundEvent::GuardPush)
	{
		// Grounded VT2 shove air-wave cue: subtle radial dust/air ripple along push cone (NO steel sparks or blood!)
		if (PushAirWaveSystem)
		{
			const FVector SafeLoc = ClampClearOfLocalCamera(Cue.Location);
			if (bSuppressVFXForTest)
			{
				RecordExternalVFXEvent(TEXT("PushAirWave"), PushAirWaveSystem->GetPathName(), SafeLoc, Cue.SprayDirection, true);
			}
			else if (UWorld* World = GetWorld())
			{
				UNiagaraFunctionLibrary::SpawnSystemAtLocation(
					World, PushAirWaveSystem, SafeLoc, ComputeSprayRotation(Cue.SprayDirection), FVector(1.0f), true, true, ENCPoolMethod::AutoRelease);
				RecordExternalVFXEvent(TEXT("PushAirWave"), PushAirWaveSystem->GetPathName(), SafeLoc, Cue.SprayDirection, false);
			}
		}
		return;
	}
	if (Cue.SoundEvent == EAshenCombatSoundEvent::HitArmor)
	{
		SpawnNiagaraBurst(Weapon->VFX_SparksMetal, Cue.Location, Cue.SparkNormal, 0.f, 0.f, 1.0f);
		SpawnImpactFlashLight(Cue.Location, 7.f, 160.f, 0.034f);
	}

	// Blood sprays OUTWARD along Cue.SprayDirection (+SwingDirection, away from the struck body!), scaled by heavy/lethal power!
	const float BloodScale = Cue.bIsLethal ? 1.40f : (Cue.bIsHeavy ? 1.25f : 1.0f);
	SpawnNiagaraBurst(Weapon->VFX_BloodHit, Cue.Location, Cue.SprayDirection, 0.f, BloodHitEmitAxisYawOffsetDeg, BloodScale);
	SpawnPersistentBloodDecal(Cue.Location, Cue.SprayDirection, Cue.RandomSeed, Cue.bIsHeavy, IgnoredActor, Cue.DamageAmount, Cue.bIsLethal);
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

void UAshenCombatVFXSubsystem::RecordExternalVFXEvent(const FString& Kind, const FString& AssetPath, const FVector& Location, const FVector& Direction, bool bSuppressed)
{
	if (!bRecordTelemetry)
	{
		return;
	}
	FAshenVFXTelemetryEvent Ev;
	Ev.TimeSec = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	Ev.Kind = Kind;
	Ev.AssetPath = AssetPath;
	Ev.Location = Location;
	Ev.Direction = Direction;
	Ev.bSuppressed = bSuppressed;
	TelemetryEvents.Add(MoveTemp(Ev));
}
