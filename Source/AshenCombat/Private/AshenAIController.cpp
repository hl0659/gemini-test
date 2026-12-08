// Copyright Ashen Spire. All Rights Reserved.

#include "AshenAIController.h"
#include "AshenAttributeSet.h"
#include "AshenCharacter.h"
#include "AshenCombatComponent.h"
#include "AshenEnemyCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Components/StateTreeAIComponent.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationSystem.h"

AAshenAIController::AAshenAIController()
{
	PrimaryActorTick.bCanEverTick = true;
	StateTreeAIComponent = CreateDefaultSubobject<UStateTreeAIComponent>(TEXT("StateTreeAIComponent"));
	if (StateTreeAIComponent)
	{
		StateTreeAIComponent->SetStartLogicAutomatically(false);
	}
}

void AAshenAIController::BeginPlay()
{
	Super::BeginPlay();
	if (RespawnCount < 0)
	{
		RespawnCount = 0;
		ReinitializeAIRng();
	}
}

void AAshenAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	if (const AAshenEnemyCharacter* Enemy = Cast<AAshenEnemyCharacter>(InPawn))
	{
		if (Enemy->HasWaveConfig())
		{
			ApplyWaveConfig(Enemy->GetWaveConfig());
		}

		if (UAshenCombatComponent* PrevCombat = PoiseBoundCombat.Get())
		{
			PrevCombat->OnPoiseTriggered.Remove(PoiseTriggeredHandle);
		}
		PoiseBoundCombat.Reset();
		PoiseTriggeredHandle.Reset();
		if (UAshenCombatComponent* Combat = Enemy->GetCombatComponent())
		{
			PoiseTriggeredHandle = Combat->OnPoiseTriggered.AddUObject(this, &AAshenAIController::HandlePoiseTriggered);
			PoiseBoundCombat = Combat;
		}
	}
	OnDuelRespawned();
}

void AAshenAIController::HandlePoiseTriggered(AActor* /*LastAttacker*/)
{
	bPendingComboBreaker = true;
}

void AAshenAIController::ApplyWaveConfig(const FAshenDuelWaveConfig& Config)
{
	ActiveWaveConfig = Config;
	bHasWaveConfig = true;
	IdealDuelRangeCm = Config.IdealDuelRangeCm;
	MaxAttackRangeCm = Config.MaxAttackRangeCm;
}

void AAshenAIController::SetAISeed(int32 InSeed)
{
	AISeed = InSeed;
	RespawnCount = 0;
	ReinitializeAIRng();
}

void AAshenAIController::ReinitializeAIRng()
{
	const uint32 Mixed = (static_cast<uint32>(AISeed) * 2654435761u) ^ (static_cast<uint32>(FMath::Max(0, RespawnCount)) * 2246822519u);
	AIRng.Initialize(static_cast<int32>(Mixed));
}

void AAshenAIController::OnDuelRespawned()
{
	RemainingComboHits = 0;
	AttackPatternIndex = 0;
	StrafeSign = 1.f;
	CircleCloseBiasCm = -8.f;
	RespawnCount++;
	ReinitializeAIRng();
	bFeintPlannedThisSwing = false;
	bFeintedLastSwing = false;
	PendingFeintFollowupTimer = 0.f;
	LastAttackVector = EAshenAttackVector::None;
	bEvaluatedPlayerWindup = false;
	bHasAggroedPlayer = false;
	bPendingBlockCounter = false;
	PendingReactiveBlockTimer = 0.f;
	bPendingComboBreaker = false;
	bNavMeshUnavailable = false;
	bUsingNavMeshPathing = false;
	bBossEnragedPhase = false;
	NavRepathCooldown = 0.f;
	RangedCastCooldown = 1.0f;
	AttackCooldown = bHasWaveConfig ? FMath::Max(0.05f, ActiveWaveConfig.AttackCooldownMin * 0.6f) : 0.5f;
	EnterState(EAshenDuelAIState::Idle, 0.25f);
}

bool AAshenAIController::HasLowObstacleBetween(const AAshenEnemyCharacter* SelfEnemy, const AActor* Target) const
{
	if (!SelfEnemy || !Target || !GetWorld())
	{
		return false;
	}

	// Stage 2 Pillar 3 fix:
	// Trace at BOTH shin height (+24 cm above floor) AND waist height (+54 cm above floor) so 56 cm Atrium
	// balustrades & waist-high cover parapets are ALWAYS detected and routed cleanly via UE 5.8 Recast NavMesh!
	const float HalfH = SelfEnemy->GetCapsuleComponent() ? SelfEnemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 92.f;
	const float FloorZ = SelfEnemy->GetActorLocation().Z - HalfH;
	const float TargetFloorZ = Target->GetActorLocation().Z - 92.f;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(AshenAILowObstacle), false, SelfEnemy);
	Params.AddIgnoredActor(Target);

	const float Heights[] = { 24.f, 54.f };
	for (float H : Heights)
	{
		FHitResult Hit;
		const FVector A(SelfEnemy->GetActorLocation().X, SelfEnemy->GetActorLocation().Y, FloorZ + H);
		const FVector B(Target->GetActorLocation().X, Target->GetActorLocation().Y, TargetFloorZ + H);
		if (GetWorld()->LineTraceSingleByChannel(Hit, A, B, ECC_WorldStatic, Params))
		{
			return true;
		}
	}
	return false;
}

FVector AAshenAIController::ApplyObstacleAvoidance(const AAshenEnemyCharacter* SelfEnemy, const FVector& DesiredDir) const
{
	if (!SelfEnemy || !GetWorld() || DesiredDir.IsNearlyZero())
	{
		return DesiredDir;
	}

	const FVector Forward = DesiredDir.GetSafeNormal2D();
	const FVector Start = SelfEnemy->GetActorLocation() + FVector(0.f, 0.f, 10.f);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AshenAIWhisker), false, SelfEnemy);

	// Only steer around solid architecture walls/pillars if directly blocked ahead
	FHitResult CenterHit;
	const bool bCenterBlocked = GetWorld()->LineTraceSingleByChannel(
		CenterHit, Start, Start + Forward * 105.f, ECC_WorldStatic, Params);
	if (!bCenterBlocked)
	{
		return Forward;
	}

	const FVector LeftDir  = Forward.RotateAngleAxis(-48.f, FVector::UpVector);
	const FVector RightDir = Forward.RotateAngleAxis( 48.f, FVector::UpVector);
	FHitResult LeftHit, RightHit;
	const bool bLeftBlocked  = GetWorld()->LineTraceSingleByChannel(LeftHit,  Start, Start + LeftDir  * 135.f, ECC_WorldStatic, Params);
	const bool bRightBlocked = GetWorld()->LineTraceSingleByChannel(RightHit, Start, Start + RightDir * 135.f, ECC_WorldStatic, Params);

	if (!bLeftBlocked && bRightBlocked)  { return LeftDir; }
	if (!bRightBlocked && bLeftBlocked)  { return RightDir; }
	if (!bLeftBlocked && !bRightBlocked) { return (StrafeSign >= 0.f) ? RightDir : LeftDir; }

	// Slide cleanly along the hit wall normal
	const FVector Slide = FVector::VectorPlaneProject(Forward, CenterHit.ImpactNormal).GetSafeNormal2D();
	return Slide.IsNearlyZero() ? Forward : Slide;
}

void AAshenAIController::NotifyBlockedPlayerHit()
{
	// Capable duelists counter-slash right off a successful block instead of standing passively!
	if (DuelState == EAshenDuelAIState::GuardBlock)
	{
		bPendingBlockCounter = true;
		StateTimer = FMath::Min(StateTimer, 0.14f);
	}
}

FVector AAshenAIController::ComputeAllyFlankSeparation(const AAshenEnemyCharacter* SelfEnemy, const AAshenCharacter* TargetKnight) const
{
	if (!SelfEnemy || !TargetKnight || !GetWorld())
	{
		return FVector::ZeroVector;
	}

	const FVector MyLoc = SelfEnemy->GetActorLocation();
	FVector PushOut = FVector::ZeroVector;

	for (TActorIterator<AAshenEnemyCharacter> It(GetWorld()); It; ++It)
	{
		const AAshenEnemyCharacter* Ally = *It;
		if (!Ally || Ally == SelfEnemy || Ally->IsDefeated() || Ally->IsKnockedDown() || Ally->IsTrainingDummy())
		{
			continue;
		}
		FVector Away = MyLoc - Ally->GetActorLocation();
		Away.Z = 0.f;
		const float DistSq = Away.SizeSquared();
		if (DistSq > 1.f && DistSq < FMath::Square(240.f))
		{
			const float Dist = FMath::Sqrt(DistSq);
			const float Weight = (240.f - Dist) / 240.f;
			PushOut += (Away / Dist) * Weight;
		}
	}

	return PushOut.GetSafeNormal2D();
}

void AAshenAIController::BeginPlannedAttack(AAshenEnemyCharacter* SelfEnemy, UAshenCombatComponent* EnemyCombat)
{
	if (!EnemyCombat)
	{
		return;
	}

	StopMovement();
	const EAshenAttackVector Chosen = ChooseNextAttackVector(SelfEnemy, LastAttackVector);
	AttackPatternIndex++;
	LastAttackVector = Chosen;

	RemainingComboHits = 0;
	const int32 BaseMaxLen = bHasWaveConfig ? FMath::Max(1, ActiveWaveConfig.MaxComboLength) : 1;
	const int32 MaxLen = bBossEnragedPhase ? FMath::Min(4, BaseMaxLen + 1) : BaseMaxLen;
	const float ComboChance = FMath::Clamp((bHasWaveConfig ? ActiveWaveConfig.ComboChainChance : 0.f) + (bBossEnragedPhase ? 0.18f : 0.f), 0.f, 1.f);
	for (int32 Link = 1; Link < MaxLen; ++Link)
	{
		if (ComboChance > 0.f && (ComboChance >= 1.f || AIRng.FRand() < ComboChance))
		{
			RemainingComboHits++;
		}
		else
		{
			break;
		}
	}

	const float FeintProb = bHasWaveConfig ? ActiveWaveConfig.FeintChance : 0.f;
	bFeintPlannedThisSwing = !bFeintedLastSwing && FeintProb > 0.f && (FeintProb >= 1.f || AIRng.FRand() < FeintProb);
	PendingFeintFollowupTimer = 0.f;
	bPendingBlockCounter = false;

	EnemyCombat->RequestAttackVector(Chosen);
	EnterState(EAshenDuelAIState::Attacking, 2.8f);
}

void AAshenAIController::AlertAggro(bool bAlertAllies)
{
	bHasAggroedPlayer = true;
	if (!bAlertAllies || !GetWorld() || !GetPawn())
	{
		return;
	}

	const FVector MyLoc = GetPawn()->GetActorLocation();
	for (TActorIterator<AAshenEnemyCharacter> It(GetWorld()); It; ++It)
	{
		AAshenEnemyCharacter* Ally = *It;
		if (!Ally || Ally == GetPawn() || Ally->IsDefeated() || Ally->IsTrainingDummy())
		{
			continue;
		}
		if (FVector::DistSquared(Ally->GetActorLocation(), MyLoc) <= FMath::Square(680.f))
		{
			if (AAshenAIController* AllyAI = Cast<AAshenAIController>(Ally->GetController()))
			{
				if (!AllyAI->HasAggroedPlayer())
				{
					AllyAI->AlertAggro(false);
				}
			}
		}
	}
}

void AAshenAIController::EnterState(EAshenDuelAIState NewState, float Duration)
{
	DuelState = NewState;
	StateTimer = Duration;
	if (NewState == EAshenDuelAIState::CircleAndSpace)
	{
		CircleCloseBiasCm = (bHasWaveConfig && AIRng.FRand() < ActiveWaveConfig.AggressiveCloseChance) ? -22.f : -8.f;
	}
}

void AAshenAIController::FaceTargetSmoothly(AActor* Target, float DeltaTime)
{
	APawn* MyPawn = GetPawn();
	if (!MyPawn || !Target)
	{
		return;
	}
	FVector ToTarget = Target->GetActorLocation() - MyPawn->GetActorLocation();
	ToTarget.Z = 0.f;
	if (ToTarget.IsNearlyZero())
	{
		return;
	}
	const FRotator DesiredRot = ToTarget.Rotation();
	const FRotator NewRot = FMath::RInterpTo(MyPawn->GetActorRotation(), FRotator(0.f, DesiredRot.Yaw, 0.f), DeltaTime, 14.0f);
	MyPawn->SetActorRotation(NewRot);
	SetControlRotation(NewRot);
}

AAshenCharacter* AAshenAIController::FindTargetKnight() const
{
	if (UWorld* World = GetWorld())
	{
		if (AAshenCharacter* PlayerKnight = Cast<AAshenCharacter>(UGameplayStatics::GetPlayerPawn(World, 0)))
		{
			return PlayerKnight;
		}
		for (TActorIterator<AAshenCharacter> It(World); It; ++It)
		{
			return *It;
		}
	}
	return nullptr;
}

EAshenAttackVector AAshenAIController::ChooseNextAttackVector(const AAshenEnemyCharacter* SelfEnemy, EAshenAttackVector ExcludeVector) const
{
	// Role-tailored attack palettes for distinct Floor 1 combat readability!
	if (SelfEnemy)
	{
		if (SelfEnemy->GetEnemyRole() == EAshenEnemyRole::HeavyBrute)
		{
			static const EAshenAttackVector TrollPattern[] = {
				EAshenAttackVector::Overhead,
				EAshenAttackVector::SlashRight,
				EAshenAttackVector::SlashLeft,
				EAshenAttackVector::Overhead
			};
			const EAshenAttackVector Cand = TrollPattern[AttackPatternIndex % UE_ARRAY_COUNT(TrollPattern)];
			return (Cand != ExcludeVector) ? Cand : EAshenAttackVector::SlashRight;
		}
		if (SelfEnemy->GetEnemyRole() == EAshenEnemyRole::PackSwarmer)
		{
			static const EAshenAttackVector HoundPattern[] = {
				EAshenAttackVector::SlashRight,
				EAshenAttackVector::Thrust,
				EAshenAttackVector::SlashLeft,
				EAshenAttackVector::Overhead
			};
			const EAshenAttackVector Cand = HoundPattern[AttackPatternIndex % UE_ARRAY_COUNT(HoundPattern)];
			return (Cand != ExcludeVector) ? Cand : EAshenAttackVector::Thrust;
		}
		if (SelfEnemy->GetEnemyRole() == EAshenEnemyRole::DungeonMiniBoss)
		{
			static const EAshenAttackVector BossPattern[] = {
				EAshenAttackVector::SlashRight,
				EAshenAttackVector::Overhead,
				EAshenAttackVector::Thrust,
				EAshenAttackVector::SlashLeft
			};
			const EAshenAttackVector Cand = BossPattern[AttackPatternIndex % UE_ARRAY_COUNT(BossPattern)];
			return (Cand != ExcludeVector) ? Cand : EAshenAttackVector::Overhead;
		}
	}

	static const EAshenAttackVector Candidates[] = {
		EAshenAttackVector::SlashRight,
		EAshenAttackVector::SlashLeft,
		EAshenAttackVector::Thrust,
		EAshenAttackVector::Overhead
	};

	const int32 BaseIdx = AttackPatternIndex % UE_ARRAY_COUNT(Candidates);
	for (int32 Offset = 0; Offset < UE_ARRAY_COUNT(Candidates); ++Offset)
	{
		const EAshenAttackVector Candidate = Candidates[(BaseIdx + Offset) % UE_ARRAY_COUNT(Candidates)];
		if (Candidate != ExcludeVector)
		{
			return Candidate;
		}
	}
	return EAshenAttackVector::SlashRight;
}

void AAshenAIController::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	AAshenEnemyCharacter* Enemy = Cast<AAshenEnemyCharacter>(GetPawn());
	if (!Enemy || Enemy->IsDefeated() || Enemy->IsKnockedDown())
	{
		return;
	}

	UAshenCombatComponent* EnemyCombat = Enemy->GetCombatComponent();
	if (!EnemyCombat || EnemyCombat->IsDead())
	{
		return;
	}

	AAshenCharacter* PlayerKnight = FindTargetKnight();
	if (!PlayerKnight)
	{
		return;
	}

	EnemyCombat->CombatTargetActor = PlayerKnight;

	// If staggered / posture broken, halt movement & clear combo queue so Riposte opening is clean
	if (EnemyCombat->IsStaggered())
	{
		RemainingComboHits = 0;
		bFeintPlannedThisSwing = false;
		PendingFeintFollowupTimer = 0.f;
		PendingReactiveBlockTimer = 0.f; // A block rolled before the stagger must not fire the instant it ends
		StopMovement();
		return;
	}

	const float Dist = FVector::Dist2D(Enemy->GetActorLocation(), PlayerKnight->GetActorLocation());

	// A1 combo-breaker: the flinch budget was spent (light-spam). Answer as soon as we're free to act.
	if (bPendingComboBreaker)
	{
		if (!EnemyCombat->HasPoise())
		{
			bPendingComboBreaker = false; // Poise expired before we got a window; drop it
		}
		else if (EnemyCombat->GetPhase() == EAshenCombatPhase::Idle && Dist <= MaxAttackRangeCm + 40.f && !Enemy->IsCastingEmber())
		{
			bPendingComboBreaker = false;
			PendingReactiveBlockTimer = 0.f;
			// Swing back through the spam while poise holds. A normal planned attack: animated, telegraphed and
			// parryable. (A shove/kick combo-breaker needs a real anim first: A2.)
			BeginPlannedAttack(Enemy, EnemyCombat);
			return;
		}
	}
	const float DeltaZ = PlayerKnight->GetActorLocation().Z - Enemy->GetActorLocation().Z;
	const bool bSameElevation = (FMath::Abs(DeltaZ) <= 115.f);
	AttackCooldown = FMath::Max(0.f, AttackCooldown - DeltaTime);
	NavRepathCooldown = FMath::Max(0.f, NavRepathCooldown - DeltaTime);
	RangedCastCooldown = FMath::Max(0.f, RangedCastCooldown - DeltaTime);
	StateTimer -= DeltaTime;

	// Vault Guardian Phase 2 aggression surge below 55% HP!
	if (Enemy->GetEnemyRole() == EAshenEnemyRole::DungeonMiniBoss && Enemy->GetAttributeSet())
	{
		const float MaxHP = FMath::Max(1.f, Enemy->GetAttributeSet()->GetMaxHealth());
		if (!bBossEnragedPhase && (Enemy->GetAttributeSet()->GetHealth() / MaxHP) <= 0.55f)
		{
			bBossEnragedPhase = true;
		}
	}

	// Track the Knight smoothly except during Active follow-through (so Dodge-Steps work!)
	if (EnemyCombat->GetPhase() != EAshenCombatPhase::Active)
	{
		FaceTargetSmoothly(PlayerKnight, DeltaTime);
	}

	// Reactive Guard: rolled once per player windup, fires after a human-like delay (A1), only when facing the
	// player. Each recent flinch adds PressureBlockChancePerFlinch, so enemies learn to block a combo they're eating.
	const UAshenCombatComponent* PlayerCombat = PlayerKnight->GetCombatComponent();
	const bool bPlayerSwinging = PlayerCombat
		&& (PlayerCombat->GetPhase() == EAshenCombatPhase::Windup || PlayerCombat->GetPhase() == EAshenCombatPhase::Active);
	if (PlayerCombat && PlayerCombat->GetPhase() == EAshenCombatPhase::Windup && Dist <= MaxAttackRangeCm + 50.f)
	{
		if (!bEvaluatedPlayerWindup)
		{
			bEvaluatedPlayerWindup = true;
			const FVector ToPlayer = (PlayerKnight->GetActorLocation() - Enemy->GetActorLocation()).GetSafeNormal2D();
			const bool bFacingPlayer = FVector::DotProduct(Enemy->GetActorForwardVector().GetSafeNormal2D(), ToPlayer) >= 0.35f;
			const int32 RecentFlinches = EnemyCombat->GetRecentFlinchCount();
			const bool bFootworkState = (DuelState == EAshenDuelAIState::CircleAndSpace || DuelState == EAshenDuelAIState::Approach);
			if (bFacingPlayer && (bFootworkState || RecentFlinches > 0)
				&& EnemyCombat->GetPhase() == EAshenCombatPhase::Idle && !Enemy->IsCastingEmber())
			{
				const float BaseChance = bHasWaveConfig ? ActiveWaveConfig.ReactiveBlockChance : 0.42f;
				const float PressureChance = bHasWaveConfig ? ActiveWaveConfig.PressureBlockChancePerFlinch * RecentFlinches : 0.f;
				const float BlockChance = (BaseChance > 0.f) ? FMath::Clamp(BaseChance + PressureChance, 0.f, 1.f) : 0.f;
				if (BlockChance > 0.f && (BlockChance >= 1.f || AIRng.FRand() < BlockChance))
				{
					const float DelayMin = bHasWaveConfig ? ActiveWaveConfig.ReactionDelayMin : 0.20f;
					const float DelayMax = bHasWaveConfig ? FMath::Max(DelayMin, ActiveWaveConfig.ReactionDelayMax) : 0.34f;
					PendingReactiveBlockTimer = FMath::Max(KINDA_SMALL_NUMBER, AIRng.FRandRange(DelayMin, DelayMax));
				}
			}
		}
	}
	else if (!bPlayerSwinging)
	{
		bEvaluatedPlayerWindup = false;
	}

	if (PendingReactiveBlockTimer > 0.f)
	{
		PendingReactiveBlockTimer -= DeltaTime;
		if (PendingReactiveBlockTimer <= 0.f)
		{
			PendingReactiveBlockTimer = 0.f;
			// Under pressure (recently flinched) also raise the guard while the player is recovering mid-combo, so the
			// next light in the chain meets a raised guard instead of re-flinching us.
			const bool bPlayerChaining = PlayerCombat && PlayerCombat->GetPhase() == EAshenCombatPhase::Recovery
				&& EnemyCombat->GetRecentFlinchCount() > 0;
			if ((bPlayerSwinging || bPlayerChaining) && EnemyCombat->GetPhase() == EAshenCombatPhase::Idle && !Enemy->IsCastingEmber())
			{
				StopMovement();
				bUsingNavMeshPathing = false;
				EnemyCombat->StartBlock();
				const float MinDur = bHasWaveConfig ? ActiveWaveConfig.BlockDurationMin : 0.70f;
				const float MaxDur = bHasWaveConfig ? ActiveWaveConfig.BlockDurationMax : 1.10f;
				EnterState(EAshenDuelAIState::GuardBlock, AIRng.FRandRange(MinDur, MaxDur));
				return;
			}
		}
	}

	const float ChillMult = EnemyCombat->IsChilled() ? 0.60f : 1.0f;
	const float EnrageMult = bBossEnragedPhase ? 1.14f : 1.0f;
	const float ApproachSpeed = (bHasWaveConfig ? ActiveWaveConfig.ApproachSpeed : 320.f) * ChillMult * EnrageMult;
	const float CircleSpeed = (bHasWaveConfig ? ActiveWaveConfig.CircleSpeed : 215.f) * ChillMult * EnrageMult;
	const float CooldownMin = (bHasWaveConfig ? ActiveWaveConfig.AttackCooldownMin : 0.65f) / EnrageMult;
	const float CooldownMax = (bHasWaveConfig ? ActiveWaveConfig.AttackCooldownMax : 1.15f) / EnrageMult;
	const float PostBlockChance = bHasWaveConfig ? ActiveWaveConfig.PostAttackBlockChance : 0.35f;
	const float BlockMin = bHasWaveConfig ? ActiveWaveConfig.BlockDurationMin : 0.65f;
	const float BlockMax = bHasWaveConfig ? ActiveWaveConfig.BlockDurationMax : 1.05f;

	// Helper: Rival Pyromancer mid-range Ember Bolt cast check (280..820 cm with clear sightline)
	auto TryPyromancerRangedCast = [&]() -> bool
	{
		if (Enemy->GetEnemyRole() != EAshenEnemyRole::RivalPyromancer || RangedCastCooldown > 0.f || Enemy->IsCastingEmber())
		{
			return false;
		}
		if (Dist < 280.f || Dist > 840.f || FMath::Abs(DeltaZ) > 220.f)
		{
			return false;
		}
		if (GetWorld())
		{
			FHitResult SightHit;
			FCollisionQueryParams SightParams(SCENE_QUERY_STAT(AshenPyroCastLOS), false, Enemy);
			SightParams.AddIgnoredActor(PlayerKnight);
			if (GetWorld()->LineTraceSingleByChannel(SightHit, Enemy->GetActorLocation() + FVector(0.f, 0.f, 55.f), PlayerKnight->GetActorLocation() + FVector(0.f, 0.f, 55.f), ECC_Visibility, SightParams))
			{
				return false;
			}
		}
		StopMovement();
		bUsingNavMeshPathing = false;
		if (Enemy->TriggerRivalEmberCast(PlayerKnight))
		{
			RangedCastCooldown = AIRng.FRandRange(3.2f, 4.6f);
			EnterState(EAshenDuelAIState::RangedCast, 1.35f);
			return true;
		}
		return false;
	};

	switch (DuelState)
	{
	case EAshenDuelAIState::Idle:
		if (Dist < AggroRadiusCm)
		{
			bool bCanAggro = !bRequireLineOfSightToAggro || bHasAggroedPlayer || (bSameElevation && Dist <= 310.f);
			if (!bCanAggro && GetWorld())
			{
				FHitResult SightHit;
				FCollisionQueryParams SightParams(SCENE_QUERY_STAT(AshenAISight), false, Enemy);
				SightParams.AddIgnoredActor(PlayerKnight);
				const FVector EyeStart = Enemy->GetActorLocation() + FVector(0.f, 0.f, 62.f);
				const FVector EyeEnd = PlayerKnight->GetActorLocation() + FVector(0.f, 0.f, 62.f);
				if (!GetWorld()->LineTraceSingleByChannel(SightHit, EyeStart, EyeEnd, ECC_Visibility, SightParams))
				{
					bCanAggro = true;
				}
			}
			if (bCanAggro)
			{
				AlertAggro(true);
				if (bSameElevation && Dist <= IdealDuelRangeCm)
				{
					EnterState(EAshenDuelAIState::CircleAndSpace, 0.25f);
				}
				else
				{
					EnterState(EAshenDuelAIState::Approach, 1.5f);
				}
			}
		}
		break;

	case EAshenDuelAIState::Approach:
		if (TryPyromancerRangedCast())
		{
			break;
		}
		if (bSameElevation && Dist <= IdealDuelRangeCm)
		{
			StopMovement();
			bUsingNavMeshPathing = false;
			StrafeSign = (AIRng.FRand() < 0.5f) ? 1.f : -1.f;
			EnterState(EAshenDuelAIState::CircleAndSpace, AIRng.FRandRange(0.06f, 0.18f));
		}
		else
		{
			Enemy->GetCharacterMovement()->MaxWalkSpeed = ApproachSpeed;
			const bool bHasNavMesh = (UNavigationSystemV1::GetCurrent(GetWorld()) != nullptr && UNavigationSystemV1::GetCurrent(GetWorld())->GetDefaultNavDataInstance() != nullptr);
			const bool bLowBlocked = HasLowObstacleBetween(Enemy, PlayerKnight);
			const bool bPreferNavMesh = bHasNavMesh && (!bSameElevation || bLowBlocked || Dist > IdealDuelRangeCm * 1.35f);

			if (bPreferNavMesh && !bNavMeshUnavailable)
			{
				bUsingNavMeshPathing = true;
				if (NavRepathCooldown <= 0.f)
				{
					const EPathFollowingRequestResult::Type Res = MoveToActor(PlayerKnight, IdealDuelRangeCm * 0.82f, true, true, false);
					if (Res == EPathFollowingRequestResult::Failed)
					{
						bNavMeshUnavailable = true;
						bUsingNavMeshPathing = false;
						NavRepathCooldown = 1.0f;
					}
					else
					{
						bNavMeshUnavailable = false;
						NavRepathCooldown = 0.35f;
					}
				}
			}
			else if (!bSameElevation)
			{
				bUsingNavMeshPathing = false;
				if (Dist < 260.f)
				{
					const FVector AwayDir = (Enemy->GetActorLocation() - PlayerKnight->GetActorLocation()).GetSafeNormal2D();
					Enemy->AddMovementInput(ApplyObstacleAvoidance(Enemy, AwayDir), 0.75f);
				}
				else
				{
					StopMovement();
				}
			}
			else
			{
				bUsingNavMeshPathing = false;
				if (GetMoveStatus() == EPathFollowingStatus::Moving)
				{
					StopMovement();
				}
				const FVector DirToPlayer = (PlayerKnight->GetActorLocation() - Enemy->GetActorLocation()).GetSafeNormal2D();
				const FVector FlankSep = ComputeAllyFlankSeparation(Enemy, PlayerKnight);
				const float FlankWeight = (Enemy->GetEnemyRole() == EAshenEnemyRole::PackSwarmer) ? 1.05f : 0.60f;
				const FVector RawDir = (!FlankSep.IsNearlyZero() && Dist < 480.f)
					? (DirToPlayer + FlankSep * FlankWeight).GetSafeNormal2D()
					: DirToPlayer;
				Enemy->AddMovementInput(ApplyObstacleAvoidance(Enemy, RawDir), 1.0f);
			}
		}
		break;

	case EAshenDuelAIState::CircleAndSpace:
	{
		if (TryPyromancerRangedCast())
		{
			break;
		}
		if (!bSameElevation || Dist > MaxAttackRangeCm + 50.f)
		{
			EnterState(EAshenDuelAIState::Approach, 1.5f);
			break;
		}

		// Opportunistic recovery/stagger punish: if the player whiffs or is staggered, seize the opening!
		if (PlayerCombat && (PlayerCombat->GetPhase() == EAshenCombatPhase::Recovery || PlayerCombat->IsStaggered()) && Dist <= MaxAttackRangeCm + 25.f)
		{
			StateTimer = FMath::Min(StateTimer, 0.08f);
			AttackCooldown = FMath::Min(AttackCooldown, 0.08f);
		}

		Enemy->GetCharacterMovement()->MaxWalkSpeed = CircleSpeed;
		const FVector ToEnemy = (Enemy->GetActorLocation() - PlayerKnight->GetActorLocation()).GetSafeNormal2D();
		const FVector RightDir = FVector::CrossProduct(FVector::UpVector, ToEnemy).GetSafeNormal2D();
		const FVector FlankSep = ComputeAllyFlankSeparation(Enemy, PlayerKnight);
		const float FlankScale = (Enemy->GetEnemyRole() == EAshenEnemyRole::PackSwarmer) ? 140.f : 95.f;
		const float CloseBias = CircleCloseBiasCm;
		const FVector DesiredPos = PlayerKnight->GetActorLocation()
			+ ToEnemy * FMath::Max(105.f, IdealDuelRangeCm + CloseBias)
			+ RightDir * (StrafeSign * 115.f)
			+ FlankSep * FlankScale;
		const FVector SteerDir = ApplyObstacleAvoidance(Enemy, (DesiredPos - Enemy->GetActorLocation()).GetSafeNormal2D());
		Enemy->AddMovementInput(SteerDir, 1.0f);

		if (StateTimer <= 0.f && AttackCooldown <= 0.f && Dist <= MaxAttackRangeCm)
		{
			BeginPlannedAttack(Enemy, EnemyCombat);
		}
		break;
	}

	case EAshenDuelAIState::RangedCast:
		StopMovement();
		if (!Enemy->IsCastingEmber() || StateTimer <= 0.f)
		{
			StrafeSign = -StrafeSign;
			EnterState(Dist <= MaxAttackRangeCm ? EAshenDuelAIState::CircleAndSpace : EAshenDuelAIState::Approach, 0.45f);
		}
		break;

	case EAshenDuelAIState::Attacking:
	{
		// Forward combat step-in during Windup prevents passive backpedal cheese while keeping Active dodgeable/parryable!
		if (EnemyCombat->GetPhase() == EAshenCombatPhase::Windup
			&& EnemyCombat->GetPhaseAlpha() < 0.85f
			&& Dist > 118.f)
		{
			Enemy->GetCharacterMovement()->MaxWalkSpeed = ApproachSpeed * 0.72f;
			const FVector DirToPlayer = (PlayerKnight->GetActorLocation() - Enemy->GetActorLocation()).GetSafeNormal2D();
			Enemy->AddMovementInput(DirToPlayer, 1.0f);
		}

		if (PendingFeintFollowupTimer > 0.f)
		{
			PendingFeintFollowupTimer -= DeltaTime;
			if (PendingFeintFollowupTimer <= 0.f)
			{
				const EAshenAttackVector Followup = ChooseNextAttackVector(Enemy, LastAttackVector);
				AttackPatternIndex++;
				LastAttackVector = Followup;
				EnemyCombat->RequestAttackVector(Followup);
				StateTimer = 2.4f;
			}
			break;
		}

		// A1: a feint must happen before the parry tell, so the tell always means "committed". With a tell lead the
		// feint fires just before the tell would start; without one, the legacy windup fraction applies.
		const float FeintFrac = bHasWaveConfig ? ActiveWaveConfig.FeintWindupFraction : 0.45f;
		const float TellLead = EnemyCombat->GetTellLeadSeconds();
		const bool bAtFeintPoint = (TellLead > 0.f)
			? (EnemyCombat->GetWindupRemaining() <= TellLead + 0.06f && !EnemyCombat->IsInParryableTell())
			: (EnemyCombat->GetPhaseAlpha() >= FeintFrac);
		if (bFeintPlannedThisSwing
			&& EnemyCombat->GetPhase() == EAshenCombatPhase::Windup
			&& bAtFeintPoint)
		{
			bFeintPlannedThisSwing = false;
			bFeintedLastSwing = true;
			if (EnemyCombat->RequestFeint())
			{
				PendingFeintFollowupTimer = 0.14f;
				StateTimer = 2.4f;
				break;
			}
		}

		// Queue follow-up combo strikes seamlessly into UAshenCombatComponent::QueuedAttack!
		if (RemainingComboHits > 0
			&& (EnemyCombat->GetPhase() == EAshenCombatPhase::Active || EnemyCombat->GetPhase() == EAshenCombatPhase::Recovery)
			&& EnemyCombat->GetQueuedAttack() == EAshenAttackVector::None
			&& Dist <= MaxAttackRangeCm + 45.f)
		{
			RemainingComboHits--;
			const EAshenAttackVector NextCombo = ChooseNextAttackVector(Enemy, LastAttackVector);
			AttackPatternIndex++;
			LastAttackVector = NextCombo;
			EnemyCombat->RequestAttackVector(NextCombo);
			StateTimer = 2.4f;
			break;
		}

		if ((EnemyCombat->GetPhase() == EAshenCombatPhase::Idle && PendingFeintFollowupTimer <= 0.f) || StateTimer <= 0.f)
		{
			RemainingComboHits = 0;
			bFeintPlannedThisSwing = false;
			bFeintedLastSwing = false;
			AttackCooldown = AIRng.FRandRange(CooldownMin, CooldownMax);
			if (PostBlockChance > 0.f && (PostBlockChance >= 1.f || AIRng.FRand() < PostBlockChance))
			{
				EnemyCombat->StartBlock();
				EnterState(EAshenDuelAIState::GuardBlock, AIRng.FRandRange(BlockMin, BlockMax));
			}
			else
			{
				StrafeSign = -StrafeSign;
				EnterState(EAshenDuelAIState::CircleAndSpace, AIRng.FRandRange(CooldownMin * 0.45f, CooldownMax * 0.65f));
			}
		}
		break;
	}

	case EAshenDuelAIState::GuardBlock:
		StopMovement();
		if (StateTimer <= 0.f)
		{
			EnemyCombat->StopBlock();
			if (bPendingBlockCounter && Dist <= MaxAttackRangeCm + 30.f)
			{
				// Punish mindless attack-spam into the guard with an immediate counter-slash!
				AttackCooldown = 0.f;
				BeginPlannedAttack(Enemy, EnemyCombat);
			}
			else
			{
				bPendingBlockCounter = false;
				StrafeSign = (AIRng.FRand() < 0.5f) ? 1.f : -1.f;
				EnterState(EAshenDuelAIState::CircleAndSpace, AIRng.FRandRange(0.18f, 0.42f));
			}
		}
		break;

	case EAshenDuelAIState::RetreatRecover:
		if (StateTimer <= 0.f)
		{
			EnterState(EAshenDuelAIState::CircleAndSpace, 0.5f);
		}
		break;
	}
}
