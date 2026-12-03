// Copyright Ashen Spire. All Rights Reserved.

#include "AshenAIController.h"
#include "AshenCharacter.h"
#include "AshenCombatComponent.h"
#include "AshenEnemyCharacter.h"
#include "Components/StateTreeAIComponent.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Navigation/PathFollowingComponent.h"

AAshenAIController::AAshenAIController()
{
	PrimaryActorTick.bCanEverTick = true;
	StateTreeAIComponent = CreateDefaultSubobject<UStateTreeAIComponent>(TEXT("StateTreeAIComponent"));
	if (StateTreeAIComponent)
	{
		StateTreeAIComponent->SetStartLogicAutomatically(false);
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
	}
	OnDuelRespawned();
}

void AAshenAIController::ApplyWaveConfig(const FAshenDuelWaveConfig& Config)
{
	ActiveWaveConfig = Config;
	bHasWaveConfig = true;
	IdealDuelRangeCm = Config.IdealDuelRangeCm;
	MaxAttackRangeCm = Config.MaxAttackRangeCm;
}

void AAshenAIController::OnDuelRespawned()
{
	RemainingComboHits = 0;
	bFeintPlannedThisSwing = false;
	bFeintedLastSwing = false;
	PendingFeintFollowupTimer = 0.f;
	LastAttackVector = EAshenAttackVector::None;
	bEvaluatedPlayerWindup = false;
	AttackCooldown = bHasWaveConfig ? FMath::Max(0.05f, ActiveWaveConfig.AttackCooldownMin * 0.6f) : 0.5f;
	EnterState(EAshenDuelAIState::Idle, 0.25f);
}

void AAshenAIController::EnterState(EAshenDuelAIState NewState, float Duration)
{
	DuelState = NewState;
	StateTimer = Duration;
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
	const FRotator NewRot = FMath::RInterpTo(MyPawn->GetActorRotation(), FRotator(0.f, DesiredRot.Yaw, 0.f), DeltaTime, 8.5f);
	MyPawn->SetActorRotation(NewRot);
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

EAshenAttackVector AAshenAIController::ChooseNextAttackVector(EAshenAttackVector ExcludeVector) const
{
	static const EAshenAttackVector Candidates[] = {
		EAshenAttackVector::SlashRight,
		EAshenAttackVector::SlashLeft,
		EAshenAttackVector::Thrust,
		EAshenAttackVector::Overhead
	};

	// Deterministic cycling offset avoiding immediate repeats for readable multi-hit combos & feint mixups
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
	if (!Enemy || Enemy->IsDefeated())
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
		StopMovement();
		return;
	}

	const float Dist = FVector::Dist2D(Enemy->GetActorLocation(), PlayerKnight->GetActorLocation());
	AttackCooldown = FMath::Max(0.f, AttackCooldown - DeltaTime);
	StateTimer -= DeltaTime;

	// Track the Knight smoothly except during Active follow-through (so Dodge-Steps work!)
	if (EnemyCombat->GetPhase() != EAshenCombatPhase::Active)
	{
		FaceTargetSmoothly(PlayerKnight, DeltaTime);
	}

	// Deterministic per-windup Reactive Shield Guard roll
	const UAshenCombatComponent* PlayerCombat = PlayerKnight->GetCombatComponent();
	if (PlayerCombat && PlayerCombat->GetPhase() == EAshenCombatPhase::Windup && Dist <= MaxAttackRangeCm + 50.f)
	{
		if (!bEvaluatedPlayerWindup)
		{
			bEvaluatedPlayerWindup = true;
			if ((DuelState == EAshenDuelAIState::CircleAndSpace || DuelState == EAshenDuelAIState::Approach)
				&& EnemyCombat->GetPhase() == EAshenCombatPhase::Idle)
			{
				const float BlockChance = bHasWaveConfig ? ActiveWaveConfig.ReactiveBlockChance : 0.42f;
				if (BlockChance > 0.f && (BlockChance >= 1.f || FMath::FRand() < BlockChance))
				{
					StopMovement();
					EnemyCombat->StartBlock();
					const float MinDur = bHasWaveConfig ? ActiveWaveConfig.BlockDurationMin : 0.70f;
					const float MaxDur = bHasWaveConfig ? ActiveWaveConfig.BlockDurationMax : 1.10f;
					EnterState(EAshenDuelAIState::GuardBlock, FMath::RandRange(MinDur, MaxDur));
					return;
				}
			}
		}
	}
	else
	{
		bEvaluatedPlayerWindup = false;
	}

	const float ApproachSpeed = bHasWaveConfig ? ActiveWaveConfig.ApproachSpeed : 320.f;
	const float CircleSpeed = bHasWaveConfig ? ActiveWaveConfig.CircleSpeed : 215.f;
	const float CooldownMin = bHasWaveConfig ? ActiveWaveConfig.AttackCooldownMin : 0.65f;
	const float CooldownMax = bHasWaveConfig ? ActiveWaveConfig.AttackCooldownMax : 1.15f;
	const float PostBlockChance = bHasWaveConfig ? ActiveWaveConfig.PostAttackBlockChance : 0.35f;
	const float BlockMin = bHasWaveConfig ? ActiveWaveConfig.BlockDurationMin : 0.65f;
	const float BlockMax = bHasWaveConfig ? ActiveWaveConfig.BlockDurationMax : 1.05f;

	switch (DuelState)
	{
	case EAshenDuelAIState::Idle:
		if (Dist < AggroRadiusCm)
		{
			if (Dist <= IdealDuelRangeCm)
			{
				EnterState(EAshenDuelAIState::CircleAndSpace, 0.25f);
			}
			else
			{
				EnterState(EAshenDuelAIState::Approach, 1.5f);
			}
		}
		break;

	case EAshenDuelAIState::Approach:
		if (Dist <= IdealDuelRangeCm)
		{
			StopMovement();
			StrafeSign = FMath::RandBool() ? 1.f : -1.f;
			EnterState(EAshenDuelAIState::CircleAndSpace, FMath::RandRange(0.25f, 0.65f));
		}
		else
		{
			Enemy->GetCharacterMovement()->MaxWalkSpeed = ApproachSpeed;
			const EPathFollowingRequestResult::Type Res = MoveToActor(PlayerKnight, IdealDuelRangeCm * 0.80f, true, true, false);
			if (Res == EPathFollowingRequestResult::Failed)
			{
				const FVector DirToPlayer = (PlayerKnight->GetActorLocation() - Enemy->GetActorLocation()).GetSafeNormal2D();
				Enemy->AddMovementInput(DirToPlayer, 1.0f);
			}
		}
		break;

	case EAshenDuelAIState::CircleAndSpace:
	{
		if (Dist > MaxAttackRangeCm + 65.f)
		{
			EnterState(EAshenDuelAIState::Approach, 1.5f);
			break;
		}

		// Grounded combat circling footwork around the player
		Enemy->GetCharacterMovement()->MaxWalkSpeed = CircleSpeed;
		const FVector ToEnemy = (Enemy->GetActorLocation() - PlayerKnight->GetActorLocation()).GetSafeNormal2D();
		const FVector RightDir = FVector::CrossProduct(FVector::UpVector, ToEnemy).GetSafeNormal2D();
		const float CloseBias = (bHasWaveConfig && FMath::FRand() < ActiveWaveConfig.AggressiveCloseChance) ? -18.f : 0.f;
		const FVector DesiredPos = PlayerKnight->GetActorLocation() + ToEnemy * FMath::Max(110.f, IdealDuelRangeCm + CloseBias) + RightDir * (StrafeSign * 110.f);
		const EPathFollowingRequestResult::Type Res = MoveToLocation(DesiredPos, 24.f, false, true, false, false);
		if (Res == EPathFollowingRequestResult::Failed)
		{
			const FVector SteerDir = (DesiredPos - Enemy->GetActorLocation()).GetSafeNormal2D();
			Enemy->AddMovementInput(SteerDir, 0.9f);
		}

		// Commit to a directional attack (with optional combo chain & feint plan) when in range & cooldown ready!
		if (StateTimer <= 0.f && AttackCooldown <= 0.f && Dist <= MaxAttackRangeCm)
		{
			StopMovement();
			const EAshenAttackVector Chosen = ChooseNextAttackVector(LastAttackVector);
			AttackPatternIndex++;
			LastAttackVector = Chosen;

			// Plan multi-hit combo length from wave config
			RemainingComboHits = 0;
			const int32 MaxLen = bHasWaveConfig ? FMath::Max(1, ActiveWaveConfig.MaxComboLength) : 1;
			const float ComboChance = bHasWaveConfig ? ActiveWaveConfig.ComboChainChance : 0.f;
			for (int32 Link = 1; Link < MaxLen; ++Link)
			{
				if (ComboChance > 0.f && (ComboChance >= 1.f || FMath::FRand() < ComboChance))
				{
					RemainingComboHits++;
				}
				else
				{
					break;
				}
			}

			// Plan readable feint (never twice in a row)
			const float FeintProb = bHasWaveConfig ? ActiveWaveConfig.FeintChance : 0.f;
			bFeintPlannedThisSwing = !bFeintedLastSwing && FeintProb > 0.f && (FeintProb >= 1.f || FMath::FRand() < FeintProb);
			PendingFeintFollowupTimer = 0.f;

			EnemyCombat->RequestAttackVector(Chosen);
			EnterState(EAshenDuelAIState::Attacking, 2.5f);
		}
		break;
	}

	case EAshenDuelAIState::Attacking:
	{
		if (PendingFeintFollowupTimer > 0.f)
		{
			PendingFeintFollowupTimer -= DeltaTime;
			if (PendingFeintFollowupTimer <= 0.f)
			{
				const EAshenAttackVector Followup = ChooseNextAttackVector(LastAttackVector);
				AttackPatternIndex++;
				LastAttackVector = Followup;
				EnemyCombat->RequestAttackVector(Followup);
				StateTimer = 2.0f;
			}
			break;
		}

		const float FeintFrac = bHasWaveConfig ? ActiveWaveConfig.FeintWindupFraction : 0.45f;
		if (bFeintPlannedThisSwing
			&& EnemyCombat->GetPhase() == EAshenCombatPhase::Windup
			&& EnemyCombat->GetPhaseAlpha() >= FeintFrac)
		{
			bFeintPlannedThisSwing = false;
			bFeintedLastSwing = true;
			if (EnemyCombat->RequestFeint())
			{
				PendingFeintFollowupTimer = 0.14f;
				StateTimer = 2.0f;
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
			const EAshenAttackVector NextCombo = ChooseNextAttackVector(LastAttackVector);
			AttackPatternIndex++;
			LastAttackVector = NextCombo;
			EnemyCombat->RequestAttackVector(NextCombo);
			StateTimer = 2.0f;
			break;
		}

		if ((EnemyCombat->GetPhase() == EAshenCombatPhase::Idle && PendingFeintFollowupTimer <= 0.f) || StateTimer <= 0.f)
		{
			RemainingComboHits = 0;
			bFeintPlannedThisSwing = false;
			bFeintedLastSwing = false;
			AttackCooldown = FMath::RandRange(CooldownMin, CooldownMax);
			if (PostBlockChance > 0.f && (PostBlockChance >= 1.f || FMath::FRand() < PostBlockChance))
			{
				EnemyCombat->StartBlock();
				EnterState(EAshenDuelAIState::GuardBlock, FMath::RandRange(BlockMin, BlockMax));
			}
			else
			{
				StrafeSign = -StrafeSign;
				EnterState(EAshenDuelAIState::CircleAndSpace, FMath::RandRange(CooldownMin * 0.55f, CooldownMax * 0.75f));
			}
		}
		break;
	}

	case EAshenDuelAIState::GuardBlock:
		StopMovement();
		if (StateTimer <= 0.f)
		{
			EnemyCombat->StopBlock();
			StrafeSign = FMath::RandBool() ? 1.f : -1.f;
			EnterState(EAshenDuelAIState::CircleAndSpace, FMath::RandRange(0.25f, 0.55f));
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
