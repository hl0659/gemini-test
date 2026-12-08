// Copyright Ashen Spire. All Rights Reserved.

#include "AshenTrainingDummy.h"
#include "AshenAttributeSet.h"
#include "AshenCharacter.h"
#include "AshenCombatComponent.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "WeaponDataAsset.h"

AAshenTrainingDummy::AAshenTrainingDummy()
{
	// Training dummies never run chase/duel AI; they stay rooted on their station pad.
	AIControllerClass = nullptr;
	AutoPossessAI = EAutoPossessAI::Disabled;

	EnemyDisplayName = TEXT("STRIKE DUMMY");
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->MaxWalkSpeed = 0.f;
		Move->bOrientRotationToMovement = false;
	}
}

void AAshenTrainingDummy::BeginPlay()
{
	Super::BeginPlay();

	StationHomeTransform = GetActorTransform();
	bHomeCaptured = true;

	ConfigureDummyStatsAndProfile();

	if (CombatComponent)
	{
		CombatComponent->OnReceivedHit.AddUObject(this, &AAshenTrainingDummy::HandleDummyReceivedHit);
	}
}

void AAshenTrainingDummy::ConfigureDummyStatsAndProfile()
{
	if (DummyMode == EAshenDummyMode::ParrySparring)
	{
		if (EnemyDisplayName == TEXT("STRIKE DUMMY") || EnemyDisplayName == TEXT("IRON GAUNTLET SWORDSMAN"))
		{
			EnemyDisplayName = TEXT("PARRY SPARRING DUMMY");
		}
	}
	else if (EnemyDisplayName == TEXT("IRON GAUNTLET SWORDSMAN"))
	{
		EnemyDisplayName = TEXT("STRIKE DUMMY");
	}

	if (AttributeSet)
	{
		AttributeSet->SetMaxHealth(180.f);
		AttributeSet->SetHealth(180.f);
		AttributeSet->SetMaxPosture(100.f);
		AttributeSet->SetPosture(100.f);
		AttributeSet->SetMaxStamina(120.f);
		AttributeSet->SetStamina(120.f);
	}

	if (CombatComponent)
	{
		// Passive dummy flinches on light hits for immediate visual feedback; sparring dummy keeps clean swings for parry practice.
		if (DummyMode == EAshenDummyMode::PassiveStrike)
		{
			CombatComponent->ConfigureTimingAndPoise(0.28f, true, 0, 2.0f, 0.f);
		}
		else
		{
			CombatComponent->ConfigureTimingAndPoise(0.32f, false, 0, 2.0f, 0.f);
		}
		CombatComponent->PostureBreakDurationOverride = 2.40f;

		// Duplicate the weapon asset before tuning gentler sparring damage so a shared DataAsset can never be mutated.
		// Phase timings (Windup/Active/Recovery) remain owned solely by the authored AM_Enemy3P_* montage notifies (Rule 7).
		if (const UWeaponDataAsset* SrcWeapon = CombatComponent->GetEquippedWeapon())
		{
			if (UWeaponDataAsset* W = DuplicateObject<UWeaponDataAsset>(SrcWeapon, this))
			{
				W->SlashLeftProfile.BaseDamage = 14.f;
				W->SlashLeftProfile.PostureDamage = 18.f;
				W->SlashRightProfile.BaseDamage = 14.f;
				W->SlashRightProfile.PostureDamage = 18.f;
				W->ThrustProfile.BaseDamage = 14.f;
				W->ThrustProfile.PostureDamage = 18.f;
				W->OverheadProfile.BaseDamage = 20.f;
				W->OverheadProfile.PostureDamage = 26.f;
				CombatComponent->EquippedWeapon = W;
			}
		}
	}
}

void AAshenTrainingDummy::HandleDummyReceivedHit(const FAshenMeleeHitInfo& HitInfo, EAshenHitOutcome Outcome)
{
	TimeSinceLastHit = 0.f;
	HitsAbsorbedCount++;
}

void AAshenTrainingDummy::ResetToStation()
{
	DefeatedRespawnElapsed = 0.f;
	TimeSinceLastHit = 0.f;
	bPlayerInSparRing = false;
	SparSwingCooldown = 0.70f;
	SparPatternIndex = 0;

	if (bHomeCaptured)
	{
		InitialSpawnTransform = StationHomeTransform;
	}
	RespawnForNewDuel();
	ConfigureDummyStatsAndProfile();
}

void AAshenTrainingDummy::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!HasAuthority())
	{
		return;
	}

	// 1. Auto-respawn cleanly after lethal death / dismemberment so Hayden never has to manually reload the room
	if (IsDefeated())
	{
		DefeatedRespawnElapsed += DeltaTime;
		if (DefeatedRespawnElapsed >= AutoRespawnSeconds)
		{
			ResetToStation();
		}
		return;
	}

	// 2. Auto-heal standing dummy after idle timeout
	TimeSinceLastHit += DeltaTime;
	if (TimeSinceLastHit >= AutoHealIdleSeconds && AttributeSet && CombatComponent && CombatComponent->GetPhase() == EAshenCombatPhase::Idle)
	{
		if (AttributeSet->GetHealth() < AttributeSet->GetMaxHealth())
		{
			AttributeSet->SetHealth(AttributeSet->GetMaxHealth());
		}
		if (AttributeSet->GetPosture() < AttributeSet->GetMaxPosture())
		{
			AttributeSet->SetPosture(AttributeSet->GetMaxPosture());
		}
	}

	// 3. Stationary proximity-gated sparring loop (ParrySparring mode ONLY; zero chasing, zero swinging at empty air)
	if (DummyMode != EAshenDummyMode::ParrySparring || !CombatComponent || IsKnockedDown() || CombatComponent->IsPostureBroken())
	{
		return;
	}

	AAshenCharacter* NearestPlayer = nullptr;
	float BestDistSq = FLT_MAX;
	const FVector MyLoc = GetActorLocation();
	for (TActorIterator<AAshenCharacter> It(GetWorld()); It; ++It)
	{
		AAshenCharacter* Candidate = *It;
		if (!Candidate || (Candidate->GetCombatComponent() && Candidate->GetCombatComponent()->IsDead()))
		{
			continue;
		}
		const float DSq = FVector::DistSquared2D(MyLoc, Candidate->GetActorLocation());
		if (DSq < BestDistSq)
		{
			BestDistSq = DSq;
			NearestPlayer = Candidate;
		}
	}

	const float DistCm = (NearestPlayer != nullptr) ? FMath::Sqrt(BestDistSq) : FLT_MAX;
	const float GateRadius = bPlayerInSparRing ? FMath::Max(SparEngageRadiusCm, SparDisengageRadiusCm) : SparEngageRadiusCm;
	const bool bInRingNow = (NearestPlayer != nullptr && DistCm <= GateRadius);

	if (!bInRingNow)
	{
		bPlayerInSparRing = false;
		SparSwingCooldown = 0.65f; // Polite beat before first swing when player steps back into the sparring ring
		if (bHomeCaptured && CombatComponent->GetPhase() == EAshenCombatPhase::Idle)
		{
			const FRotator NewRot = FMath::RInterpTo(GetActorRotation(), StationHomeTransform.Rotator(), DeltaTime, 5.f);
			SetActorRotation(FRotator(0.f, NewRot.Yaw, 0.f));
		}
		return;
	}

	bPlayerInSparRing = true;

	// Rotate strictly in place toward the sparring player while Idle (locked during Windup/Active per honest A1 timing!)
	if (CombatComponent->GetPhase() == EAshenCombatPhase::Idle)
	{
		const FVector ToPlayer = NearestPlayer->GetActorLocation() - MyLoc;
		if (!ToPlayer.IsNearlyZero())
		{
			const FRotator WantRot(0.f, ToPlayer.Rotation().Yaw, 0.f);
			const FRotator CurRot = GetActorRotation();
			SetActorRotation(FRotator(0.f, FMath::RInterpTo(CurRot, WantRot, DeltaTime, 10.f).Yaw, 0.f));
		}

		SparSwingCooldown -= DeltaTime;
		if (SparSwingCooldown <= 0.f)
		{
			static const EAshenAttackVector Pattern[4] = {
				EAshenAttackVector::SlashRight,
				EAshenAttackVector::Thrust,
				EAshenAttackVector::SlashLeft,
				EAshenAttackVector::Overhead
			};
			const EAshenAttackVector NextVec = Pattern[SparPatternIndex % 4];
			SparPatternIndex++;
			CombatComponent->RequestAttackVector(NextVec);
			SparSwingCooldown = SparSwingIntervalSeconds;
		}
	}
}
