// Copyright Ashen Spire. All Rights Reserved.

#include "AshenFireballProjectile.h"
#include "AshenAudioSubsystem.h"
#include "AshenCombatComponent.h"
#include "AshenDestructibleProp.h"
#include "Components/PointLightComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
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

	FireLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("FireLight"));
	FireLight->SetupAttachment(CollisionSphere);
	FireLight->SetLightColor(FLinearColor(1.0f, 0.36f, 0.06f));
	FireLight->SetIntensity(14000.f);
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
	const TSoftObjectPtr<USoundBase>& InImpactSFX)
{
	FireInstigator = InInstigator;
	BaseDamage = InBaseDamage;
	PostureDamage = InPostureDamage;
	ExplosionRadius = FMath::Max(60.f, InExplosionRadius);
	ImpulseStrength = InImpulseStrength;
	ImpactSFX = InImpactSFX;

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

void AAshenFireballProjectile::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!bDetonated)
	{
		FlightAge += DeltaTime;
		// Subtle pulsing fireball flicker in flight
		const float Pulse = 1.0f + FMath::Sin(FlightAge * 32.f) * 0.12f;
		if (CoreMesh)
		{
			CoreMesh->SetRelativeScale3D(FVector(0.34f * Pulse));
		}
		if (FireLight)
		{
			FireLight->SetIntensity(14000.f * Pulse);
		}
		return;
	}

	BlastVisualElapsed += DeltaTime;
	const float Alpha = FMath::Clamp(BlastVisualElapsed / FMath::Max(0.05f, BlastVisualDuration), 0.f, 1.f);
	const float VisualRadius = FMath::Max(ExplosionRadius, 40.f);
	if (CoreMesh)
	{
		const float BlastScale = FMath::Lerp(0.45f, (VisualRadius / 50.f) * 0.65f, FMath::Sqrt(Alpha));
		CoreMesh->SetRelativeScale3D(FVector(BlastScale));
		if (Alpha >= 0.85f)
		{
			CoreMesh->SetVisibility(false);
		}
	}
	if (FireLight)
	{
		FireLight->SetIntensity(FMath::Lerp(ExplosionRadius > 0.f ? 48000.f : 18000.f, 0.f, Alpha));
		FireLight->SetAttenuationRadius(FMath::Lerp(VisualRadius * 2.2f, VisualRadius * 0.8f, Alpha));
	}

	if (BlastVisualElapsed >= BlastVisualDuration)
	{
		Destroy();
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
			BlastInfo.BaseDamage = BaseDamage * Falloff;
			BlastInfo.PostureDamage = PostureDamage * Falloff;
			BlastInfo.ArmorPierceRatio = 0.85f;
			BlastInfo.StaggerImpulse = ImpulseStrength * Falloff;
			BlastInfo.KnockdownForce = 560.f * Falloff;
			BlastInfo.HitstopSeconds = 0.045f;
			BlastInfo.bIsHeavy = true;
			BlastInfo.bBreaksGuard = false;
			BlastInfo.bUnblockable = true; // Fireball splash wraps around a raised guard!
			BlastInfo.bIsMagical = true;
			BlastInfo.bCanKnockdownRagdoll = true;
			BlastInfo.HitLocation = ImpactLocation;
			BlastInfo.SwingDirection = OutwardDir;

			TargetCombat->ReceiveMeleeHit(BlastInfo);
			++LastDetonationHitCount;
		}
	}

	if (InstigatorCombat && LastDetonationHitCount > 0)
	{
		InstigatorCombat->RecordCombatEvent(FString::Printf(TEXT("FIREBALL BLAST! (%d HIT)"), LastDetonationHitCount));
	}
}
