// Copyright Ashen Spire. All Rights Reserved.

#include "AshenFireballProjectile.h"
#include "AshenAudioSubsystem.h"
#include "AshenCombatComponent.h"
#include "AshenDestructibleProp.h"
#include "Components/DecalComponent.h"
#include "Components/PointLightComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "Sound/SoundBase.h"

AAshenFireballProjectile::AAshenFireballProjectile()
{
	PrimaryActorTick.bCanEverTick = true;

	CollisionSphere = CreateDefaultSubobject<USphereComponent>(TEXT("CollisionSphere"));
	CollisionSphere->InitSphereRadius(18.f);
	CollisionSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	CollisionSphere->SetCollisionObjectType(ECC_WorldDynamic);
	CollisionSphere->SetCollisionResponseToAllChannels(ECR_Block);
	CollisionSphere->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	CollisionSphere->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	CollisionSphere->SetGenerateOverlapEvents(true);
	RootComponent = CollisionSphere;

	CoreMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CoreMesh"));
	CoreMesh->SetupAttachment(CollisionSphere);
	CoreMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CoreMesh->SetCastShadow(false);
	CoreMesh->SetRelativeScale3D(FVector(0.34f));

	if (UStaticMesh* SphereMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")))
	{
		CoreMesh->SetStaticMesh(SphereMesh);
	}
	if (FPackageName::DoesPackageExist(TEXT("/Game/Art/Materials/M_Ashen_EmberGlow")))
	{
		if (UMaterialInterface* EmberMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Art/Materials/M_Ashen_EmberGlow.M_Ashen_EmberGlow")))
		{
			CoreMesh->SetMaterial(0, EmberMat);
		}
	}

	// The one bounded light (candela; phases, colour and radius come from UAshenProjectileVfxSettings).
	FireLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("FireLight"));
	FireLight->SetupAttachment(CollisionSphere);
	FireLight->SetIntensityUnits(ELightUnits::Candelas);
	FireLight->SetLightColor(FLinearColor(1.0f, 0.45f, 0.14f));
	FireLight->SetIntensity(0.f);
	FireLight->SetAttenuationRadius(420.f);
	FireLight->SetCastShadows(false);

	ProjectileMovement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("ProjectileMovement"));
	ProjectileMovement->UpdatedComponent = CollisionSphere;
	ProjectileMovement->InitialSpeed = 1650.f;
	ProjectileMovement->MaxSpeed = 1650.f;
	ProjectileMovement->bRotationFollowsVelocity = true;
	ProjectileMovement->bShouldBounce = false;
	ProjectileMovement->ProjectileGravityScale = 0.12f;

	CollisionSphere->OnComponentHit.AddDynamic(this, &AAshenFireballProjectile::HandleSphereHit);
	CollisionSphere->OnComponentBeginOverlap.AddDynamic(this, &AAshenFireballProjectile::HandleSphereBeginOverlap);

	InitialLifeSpan = 4.5f;
}

void AAshenFireballProjectile::InitializeFireball(
	AActor* InInstigator,
	const FVector& LaunchDirection,
	float InBaseDamage,
	float InPostureDamage,
	float InExplosionRadius,
	float InImpulseStrength,
	const TSoftObjectPtr<USoundBase>& InImpactSFX,
	EAshenProjectileType InType)
{
	FireInstigator = InInstigator;
	BaseDamage = InBaseDamage;
	PostureDamage = InPostureDamage;
	ExplosionRadius = FMath::Max(60.f, InExplosionRadius);
	ImpulseStrength = InImpulseStrength;
	ImpactSFX = InImpactSFX;
	ProjectileType = InType;
	ApplyVfxEntry();

	if (InInstigator && CollisionSphere)
	{
		CollisionSphere->IgnoreActorWhenMoving(InInstigator, true);
	}

	const FVector Dir = LaunchDirection.IsNearlyZero() ? FVector::ForwardVector : LaunchDirection.GetSafeNormal();
	SetActorRotation(Dir.Rotation());
	if (ProjectileMovement)
	{
		ProjectileMovement->Velocity = Dir * ProjectileMovement->InitialSpeed;
	}
}

void AAshenFireballProjectile::SetAllySplash(float InAllyDamageMultiplier, bool bInAllyKnockdown)
{
	AllyDamageMultiplier = FMath::Clamp(InAllyDamageMultiplier, 0.f, 1.f);
	bAllyKnockdown = bInAllyKnockdown;
}

void AAshenFireballProjectile::ApplyVfxEntry()
{
	const UAshenProjectileVfxSettings* Settings = UAshenProjectileVfxSettings::Get();
	const FAshenProjectileVfxEntry& E = Settings->GetEntry(ProjectileType);
	CoreBaseScale = E.CoreScale;
	if (CoreMesh)
	{
		CoreMesh->SetVisibility(E.bUseCoreSphere);
		CoreMesh->SetRelativeScale3D(FVector(CoreBaseScale));
	}
	if (FireLight)
	{
		FireLight->SetSourceRadius(E.LightSourceRadiusCm);
		FireLight->SetSoftSourceRadius(E.LightSourceRadiusCm);
	}
	EnterLightPhase(E.CastLight.IsActive() ? ELightPhase::Cast : ELightPhase::Travel);
	UpdateLight(0.f);
	if (!E.TrailNiagara.IsNull() && !IsRunningCommandlet())
	{
		if (UNiagaraSystem* Trail = E.TrailNiagara.LoadSynchronous())
		{
			UNiagaraFunctionLibrary::SpawnSystemAttached(Trail, CollisionSphere, NAME_None, FVector::ZeroVector, FRotator::ZeroRotator, EAttachLocation::KeepRelativeOffset, /*bAutoDestroy=*/true);
		}
		else
		{
			UE_LOG(LogTemp, Error, TEXT("AAshenFireballProjectile: TrailNiagara '%s' failed to load (no silent fallback)."), *E.TrailNiagara.ToString());
		}
	}
}

void AAshenFireballProjectile::EnterLightPhase(ELightPhase Phase)
{
	LightPhase = Phase;
	LightPhaseAge = 0.f;
	if (!FireLight)
	{
		return;
	}
	if (Phase == ELightPhase::Travel)
	{
		FireLight->AttachToComponent(CollisionSphere, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	}
	else if (FireLight->GetAttachParent())
	{
		FireLight->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);  // cast/impact light stays put
	}
}

static const FAshenProjectileLightPhase* PhaseData(const FAshenProjectileVfxEntry& E, AAshenFireballProjectile::ELightPhase Phase)
{
	switch (Phase)
	{
	case AAshenFireballProjectile::ELightPhase::Cast: return &E.CastLight;
	case AAshenFireballProjectile::ELightPhase::Travel: return &E.TravelLight;
	case AAshenFireballProjectile::ELightPhase::Impact: return &E.ImpactLight;
	default: return nullptr;
	}
}

float AAshenFireballProjectile::GetLightIntensityCd() const
{
	return FireLight ? FireLight->Intensity : 0.f;
}

float AAshenFireballProjectile::GetLightRadiusCm() const
{
	return FireLight ? FireLight->AttenuationRadius : 0.f;
}

FLinearColor AAshenFireballProjectile::GetLightColor() const
{
	return FireLight ? FireLight->GetLightColor() : FLinearColor::Black;
}

void AAshenFireballProjectile::UpdateLight(float DeltaTime)
{
	const UAshenProjectileVfxSettings* Settings = UAshenProjectileVfxSettings::Get();
	const FAshenProjectileVfxEntry& E = Settings->GetEntry(ProjectileType);
	LightPhaseAge += DeltaTime;
	if (LightPhase == ELightPhase::Cast && LightPhaseAge >= E.CastLight.EndSeconds)
	{
		EnterLightPhase(ELightPhase::Travel);
	}
	const FAshenProjectileLightPhase* P = PhaseData(E, LightPhase);
	if (!FireLight)
	{
		return;
	}
	if (!P || !P->IsActive())
	{
		FireLight->SetIntensity(0.f);
		FireLight->SetVisibility(false);
		return;
	}
	const float Env = P->Envelope(LightPhaseAge);
	// Deterministic flicker (game time), +/- FlickerFraction: two incommensurate waves.
	const float T = FlightAge + BlastVisualElapsed;
	const float Wave = 0.62f * FMath::Sin(T * 37.f) + 0.38f * FMath::Sin(T * 61.f + 1.3f);
	const float Cd = Settings->ClampProjectileLightCd(P->PeakCd * Env * (1.f + P->FlickerFraction * Wave));
	FireLight->SetVisibility(Cd > 0.f);
	FireLight->SetIntensity(Cd);
	FireLight->SetAttenuationRadius(P->RadiusCm);
	FireLight->SetLightColor(FMath::Lerp(E.LightDecayColor, E.LightColor, FMath::Clamp(Env, 0.f, 1.f)));
}

void AAshenFireballProjectile::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!bDetonated)
	{
		FlightAge += DeltaTime;
		if (CoreMesh && CoreMesh->IsVisible())
		{
			CoreMesh->SetRelativeScale3D(FVector(CoreBaseScale * (1.0f + FMath::Sin(FlightAge * 32.f) * 0.12f)));
		}
		UpdateLight(DeltaTime);
		return;
	}

	BlastVisualElapsed += DeltaTime;
	if (CoreMesh && CoreMesh->IsVisible())
	{
		// Legacy greybox core (bUseCoreSphere=True only): grows to the blast radius, then hides.
		const float Alpha = FMath::Clamp(BlastVisualElapsed / FMath::Max(0.05f, BlastVisualDuration), 0.f, 1.f);
		CoreMesh->SetRelativeScale3D(FVector(FMath::Lerp(0.45f, (FMath::Max(ExplosionRadius, 40.f) / 50.f) * 0.65f, FMath::Sqrt(Alpha))));
		CoreMesh->SetVisibility(Alpha < 0.85f);
	}
	UpdateLight(DeltaTime);

	if (BlastVisualElapsed >= BlastVisualDuration)
	{
		Destroy();
	}
}

void AAshenFireballProjectile::SpawnScorch(UWorld* World, const FAshenProjectileVfxEntry& E, const FVector& ImpactLocation)
{
	UMaterialInterface* DecalMat = E.ImpactDecal.LoadSynchronous();
	if (!DecalMat)
	{
		UE_LOG(LogTemp, Error, TEXT("AAshenFireballProjectile: ImpactDecal '%s' failed to load (no silent fallback)."), *E.ImpactDecal.ToString());
		return;
	}
	// On the floor under the blast (static world only, so no creature wears it), facing the surface; else at the blast.
	FVector Loc = ImpactLocation;
	FRotator Rot(-90.f, 0.f, 0.f);
	FHitResult Floor;
	FCollisionObjectQueryParams Statics(ECC_WorldStatic);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AshenScorchFloor), false, this);
	if (World->LineTraceSingleByObjectType(Floor, ImpactLocation + FVector(0.f, 0.f, 20.f), ImpactLocation - FVector(0.f, 0.f, E.ScorchMaxDropCm), Statics, Params))
	{
		Loc = Floor.ImpactPoint;
		Rot = (-Floor.ImpactNormal).Rotation();
	}
	UMaterialInterface* Mat = DecalMat;
	if (UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(DecalMat, GetTransientPackage()))  // outlives this actor
	{
		Mid->SetScalarParameterValue(TEXT("SpawnTime"), World->GetTimeSeconds());
		Mid->SetScalarParameterValue(TEXT("EmberFadeSeconds"), E.ScorchEmberFadeSeconds);
		Mat = Mid;
	}
	const float Half = E.ScorchSizeCm * 0.5f;
	if (UDecalComponent* Decal = UGameplayStatics::SpawnDecalAtLocation(World, Mat, FVector(E.ScorchDepthCm, Half, Half), Loc, Rot, 0.f))
	{
		Decal->SetFadeOut(E.ScorchHoldSeconds, E.ScorchFadeSeconds, /*DestroyOwnerAfterFade=*/false);
	}
}

void AAshenFireballProjectile::HandleSphereHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	if (bDetonated || OtherActor == FireInstigator.Get())
	{
		return;
	}
	const FVector Loc = Hit.ImpactPoint.IsNearlyZero() ? GetActorLocation() : FVector(Hit.ImpactPoint);
	Detonate(Loc, OtherActor);
}

void AAshenFireballProjectile::HandleSphereBeginOverlap(UPrimitiveComponent* OverlappedComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (bDetonated || !OtherActor || OtherActor == FireInstigator.Get() || OtherActor == this)
	{
		return;
	}
	// Only detonate on overlap against live combatants (ignore trigger/post-process volumes!)
	UAshenCombatComponent* TargetCombat = OtherActor->FindComponentByClass<UAshenCombatComponent>();
	if (!TargetCombat || TargetCombat->IsDead())
	{
		return;
	}
	const FVector Loc = SweepResult.ImpactPoint.IsNearlyZero() ? GetActorLocation() : FVector(SweepResult.ImpactPoint);
	Detonate(Loc, OtherActor);
}

void AAshenFireballProjectile::Detonate(const FVector& ImpactLocation, AActor* DirectHitActor)
{
	if (bDetonated)
	{
		return;
	}
	bDetonated = true;
	LastDetonationHitCount = 0;
	LastDetonationKnockdownCount = 0;

	SetActorLocation(ImpactLocation);
	if (ProjectileMovement)
	{
		ProjectileMovement->StopMovementImmediately();
		ProjectileMovement->Deactivate();
	}
	if (CollisionSphere)
	{
		CollisionSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	{
		const FAshenProjectileVfxEntry& LightEntry = UAshenProjectileVfxSettings::Get()->GetEntry(ProjectileType);
		BlastVisualDuration = FMath::Max(0.05f, LightEntry.ImpactLight.EndSeconds);
		EnterLightPhase(ELightPhase::Impact);
		UpdateLight(0.f);
	}

	// Play booming impact SFX
	if (GetWorld() && !IsRunningCommandlet() && !ImpactSFX.IsNull())
	{
		const FString Pkg = ImpactSFX.ToSoftObjectPath().GetLongPackageName();
		if (!Pkg.IsEmpty() && FPackageName::DoesPackageExist(Pkg))
		{
			if (USoundBase* Sound = ImpactSFX.LoadSynchronous())
			{
				if (UWorld* World = GetWorld())
				{
					if (UAshenAudioSubsystem* AudioSub = World->GetSubsystem<UAshenAudioSubsystem>())
					{
						AudioSub->PlaySpatialSoundDirect(Sound, ImpactLocation, 1.0f, 0.64f, 0.74f);
					}
				}
			}
		}
	}

	// Data-driven impact art (Config/DefaultGame.ini): Niagara burst + optional scorch decal.
	if (UWorld* VfxWorld = GetWorld(); VfxWorld && !IsRunningCommandlet())
	{
		const FAshenProjectileVfxEntry& E = UAshenProjectileVfxSettings::Get()->GetEntry(ProjectileType);
		if (!E.ImpactNiagara.IsNull())
		{
			if (UNiagaraSystem* Impact = E.ImpactNiagara.LoadSynchronous())
			{
				UNiagaraFunctionLibrary::SpawnSystemAtLocation(VfxWorld, Impact, ImpactLocation);
			}
			else
			{
				UE_LOG(LogTemp, Error, TEXT("AAshenFireballProjectile: ImpactNiagara '%s' failed to load (no silent fallback)."), *E.ImpactNiagara.ToString());
			}
		}
		if (!E.ImpactDecal.IsNull())
		{
			SpawnScorch(VfxWorld, E, ImpactLocation);
		}
	}

	AActor* InstigatorActor = FireInstigator.Get();
	UAshenCombatComponent* InstigatorCombat = InstigatorActor ? InstigatorActor->FindComponentByClass<UAshenCombatComponent>() : nullptr;

	// Radial AoE blast against all live combatants within ExplosionRadius
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			AActor* Candidate = *It;
			if (!Candidate || Candidate == this || Candidate == InstigatorActor)
			{
				continue;
			}

			if (AAshenDestructibleProp* Destructible = Cast<AAshenDestructibleProp>(Candidate))
			{
				if (!Destructible->IsDestroyed())
				{
					const float Dist = FVector::Dist(Candidate->GetActorLocation(), ImpactLocation);
					if (Candidate == DirectHitActor || (ExplosionRadius > 0.f && Dist <= ExplosionRadius * 1.15f))
					{
						FVector OutDir = (Candidate->GetActorLocation() + FVector(0.f, 0.f, 32.f) - ImpactLocation).GetSafeNormal(SMALL_NUMBER, GetActorForwardVector());
						Destructible->ApplyMeleeImpact(ImpactLocation, OutDir, BaseDamage * 2.5f, FMath::Max(28000.f, ImpulseStrength * 75.f), true);
					}
				}
				continue;
			}

			UAshenCombatComponent* TargetCombat = Candidate->FindComponentByClass<UAshenCombatComponent>();
			if (!TargetCombat || TargetCombat->IsDead())
			{
				continue;
			}

			const float Dist = FVector::Dist(Candidate->GetActorLocation(), ImpactLocation);
			const bool bIsDirect = (Candidate == DirectHitActor);
			if (!bIsDirect && (ExplosionRadius <= 0.f || Dist > ExplosionRadius))
			{
				continue;
			}

			const float Falloff = bIsDirect
				? 1.0f
				: FMath::Lerp(1.0f, 0.55f, FMath::Clamp(Dist / FMath::Max(1.f, ExplosionRadius), 0.f, 1.f));
			// Pack allies of the caster (goblins under a Shaman's cinderball) take the data's ally share, maybe no knockdown.
			const bool bPackAlly = UAshenCombatComponent::IsPackAlly(InstigatorActor, Candidate);
			const float DamageScale = Falloff * (bPackAlly ? AllyDamageMultiplier : 1.f);
			const bool bKnockdown = !bPackAlly || bAllyKnockdown;

			FVector OutwardDir = Candidate->GetActorLocation() - ImpactLocation;
			OutwardDir.Z = 0.f;
			if (OutwardDir.IsNearlyZero() && InstigatorActor)
			{
				OutwardDir = Candidate->GetActorLocation() - InstigatorActor->GetActorLocation();
				OutwardDir.Z = 0.f;
			}
			OutwardDir = OutwardDir.IsNearlyZero() ? GetActorForwardVector() : OutwardDir.GetSafeNormal();

			FAshenMeleeHitInfo BlastInfo;
			BlastInfo.Attacker = InstigatorActor;
			BlastInfo.AttackerCombat = InstigatorCombat;
			BlastInfo.AttackVector = EAshenAttackVector::Thrust;
			BlastInfo.ComboNodeId = TEXT("Skill_Fireball");
			BlastInfo.BaseDamage = BaseDamage * DamageScale;
			BlastInfo.PostureDamage = PostureDamage * DamageScale;
			BlastInfo.ArmorPierceRatio = 0.85f;
			BlastInfo.StaggerImpulse = ImpulseStrength * Falloff;
			BlastInfo.KnockdownForce = bKnockdown ? 560.f * Falloff : 0.f;
			BlastInfo.HitstopSeconds = 0.045f;
			BlastInfo.bIsHeavy = true;
			BlastInfo.bBreaksGuard = false;
			BlastInfo.bUnblockable = true; // Fireball splash wraps around a raised guard!
			BlastInfo.bIsMagical = true;
			BlastInfo.bCanKnockdownRagdoll = bKnockdown;
			BlastInfo.HitLocation = ImpactLocation;
			BlastInfo.SwingDirection = OutwardDir;

			TargetCombat->ReceiveMeleeHit(BlastInfo);
			++LastDetonationHitCount;
			LastDetonationKnockdownCount += bKnockdown ? 1 : 0;
		}
	}

	if (InstigatorCombat && LastDetonationHitCount > 0)
	{
		InstigatorCombat->RecordCombatEvent(FString::Printf(TEXT("FIREBALL BLAST! (%d HIT)"), LastDetonationHitCount));
	}
}
