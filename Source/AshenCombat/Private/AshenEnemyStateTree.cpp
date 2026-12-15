// Copyright Ashen Spire. All Rights Reserved.

#include "AshenEnemyStateTree.h"
#include "AshenAIController.h"
#include "AshenAttributeSet.h"
#include "AshenCharacter.h"
#include "AshenCombatComponent.h"
#include "AshenCombatDirectorSubsystem.h"
#include "AshenEnemyArchetype.h"
#include "AshenEnemyCharacter.h"
#include "AshenGameplayTags.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NavigationData.h"
#include "Navigation/CrowdFollowingComponent.h"
#include "NavigationSystem.h"
#include "StateTreeExecutionContext.h"

namespace
{
	/** UStateTreeAIComponent's execution-context owner is the AIController itself. */
	AAshenAIController* GetAI(const FStateTreeExecutionContext& Context)
	{
		UObject* Owner = Context.GetOwner();
		return Cast<AAshenAIController>(Owner);
	}

	float MeleeReachCm(const UAshenEnemyArchetype* Arch)
	{
		return Arch ? FMath::Max(150.f, Arch->GetMeleeReachCm()) : 190.f;
	}

	bool IsTargetOpen(const FAshenAICombatContext& Ctx)
	{
		const AAshenCharacter* Target = Ctx.Target.Get();
		const UAshenCombatComponent* TC = Target ? Target->GetCombatComponent() : nullptr;
		return Ctx.bSquadTargetOpened || (TC && (TC->IsStaggered() || TC->GetPhase() == EAshenCombatPhase::Recovery));
	}

	/** True if Atk can be used right now (distance, gap-closer wish/cooldown/flank angle, opening requirement, facing cone). No RNG. */
	bool IsAttackUsable(const FAshenArchetypeAttack& Atk, const FAshenAICombatContext& Ctx, const AAshenAIController* AI = nullptr)
	{
		if (AshenAIBrain::AttackTagToVector(Atk.AttackTag) == EAshenAttackVector::None || Atk.SelectionWeight <= 0.f)
		{
			return false;
		}
		if (Atk.bIsGapCloser)
		{
			if (!Ctx.bWantsGapCloser || Ctx.GapCloserCooldownRemaining > 0.f)
			{
				return false;
			}
			// Prevent two squadmates from spamming gap-closers back-to-back
			if (AI && Ctx.LivingOtherAllies > 0)
			{
				if (const UAshenCombatDirectorSubsystem* Director = AI->GetDirector())
				{
					if (!Director->CanSquadUseGapCloser(AI->GetSquadId(), 2.8f))
					{
						return false;
					}
				}
			}
			// In a live squad, Skirmisher flanks off the player's centerline before launching DashAttack (no straight-ahead spam!)
			if (Atk.AttackTag == AshenGameplayTags::Combat_Attack_DashAttack && Ctx.LivingOtherAllies > 0
				&& Ctx.AngleOffTargetViewDeg < 40.f && !IsTargetOpen(Ctx))
			{
				return false;
			}
		}
		if (Atk.bRequiresOpening && !IsTargetOpen(Ctx))
		{
			return false;
		}
		if (Ctx.DistanceCm < Atk.RangeMinCm || Ctx.DistanceCm > Atk.RangeMaxCm)
		{
			return false;
		}
		return Ctx.SelfFacingErrorDeg <= Atk.ConeHalfAngleDeg + 20.f;
	}

	const FAshenArchetypeAttack* PickAttack(AAshenAIController* AI, bool bFollowupOnly, EAshenAttackVector Exclude, bool bRequireHeldTokenKind = false)
	{
		const UAshenEnemyArchetype* Arch = AI->GetArchetype();
		if (!Arch)
		{
			return nullptr;
		}
		FAshenAICombatContext& Ctx = AI->GetCombatContext();
		TArray<const FAshenArchetypeAttack*, TInlineAllocator<8>> Usable;
		float TotalWeight = 0.f;
		for (const FAshenArchetypeAttack& Atk : Arch->Attacks)
		{
			if (bFollowupOnly)
			{
				const EAshenAttackVector Vec = AshenAIBrain::AttackTagToVector(Atk.AttackTag);
				if (Atk.bIsGapCloser || Vec == EAshenAttackVector::None || Vec == Exclude || Atk.SelectionWeight <= 0.f)
				{
					continue;
				}
				if (bRequireHeldTokenKind && Atk.TokenKind != Ctx.HeldTokenKind)
				{
					continue;
				}
			}
			else if (!IsAttackUsable(Atk, Ctx, AI))
			{
				continue;
			}
			// Gap-closers win outright when wanted and we are beyond normal reach.
			if (!bFollowupOnly && Atk.bIsGapCloser)
			{
				return &Atk;
			}
			// Mild anti-repeat: halve the weight of the last vector so fighters vary their swings.
			const float W = Atk.SelectionWeight * ((static_cast<uint8>(AshenAIBrain::AttackTagToVector(Atk.AttackTag)) == Ctx.LastAttackVector) ? 0.5f : 1.f);
			Usable.Add(&Atk);
			TotalWeight += W;
		}
		if (Usable.Num() == 0 || TotalWeight <= 0.f)
		{
			return nullptr;
		}
		float Roll = AI->GetAIRng().FRandRange(0.f, TotalWeight);
		for (const FAshenArchetypeAttack* Atk : Usable)
		{
			const float W = Atk->SelectionWeight * ((static_cast<uint8>(AshenAIBrain::AttackTagToVector(Atk->AttackTag)) == Ctx.LastAttackVector) ? 0.5f : 1.f);
			if (Roll <= W)
			{
				return Atk;
			}
			Roll -= W;
		}
		return Usable.Last();
	}

	bool RollChance(AAshenAIController* AI, float Chance)
	{
		return Chance > 0.f && (Chance >= 1.f || AI->GetAIRng().FRand() < Chance);
	}

	void ApplyOffScreenTellIfNeeded(AAshenAIController* AI, float WarningDurationSec = 0.70f)
	{
		FAshenAICombatContext& Ctx = AI->GetCombatContext();
		AAshenEnemyCharacter* Enemy = AI->GetEnemyPawn();
		UAshenCombatComponent* Combat = AI->GetEnemyCombat();
		const UAshenCombatDirectorSubsystem* Director = AI->GetDirector();
		if (!Ctx.bOffScreen || !Enemy || !Combat || !Director)
		{
			return;
		}
		const float Extra = Director->GetTuning().OffScreenExtraWindupSec;
		Combat->SetNextAttackExtraWindupSeconds(Extra);
		if (AAshenCharacter* Target = Ctx.Target.Get())
		{
			Target->ClientNotifyOffScreenThreat(Enemy->GetActorLocation(), WarningDurationSec + Extra);
		}
		AI->GetBrainTelemetry().OffScreenAttacksStarted++;
		AI->GetBrainTelemetry().LastOffScreenExtraWindupSec = Extra;
	}

	void TryEmitSquadBark(AAshenAIController* AI, EAshenSquadEventKind Kind)
	{
		if (!AI)
		{
			return;
		}
		AAshenEnemyCharacter* Enemy = AI->GetEnemyPawn();
		const UAshenEnemyArchetype* Arch = AI->GetArchetype();
		UAshenCombatDirectorSubsystem* Director = AI->GetDirector();
		if (!Enemy || !Arch || !Director || AI->GetSquadId().IsNone())
		{
			return;
		}
		// Species/faction gate (server-side): non-human monsters/goblins never emit English Rival Climber squad barks.
		if (!Arch->bUsesHumanSquadBarks)
		{
			return;
		}
		const FAshenAICombatContext& Ctx = AI->GetCombatContext();
		EAshenSquadEventKind EffectiveKind = Kind;
		// Never shout tactical squad commands to dead teammates!
		if (Ctx.LivingOtherAllies == 0)
		{
			if (!Ctx.bSquadHadAllies)
			{
				return;
			}
			if (Kind == EAshenSquadEventKind::RushedBackliner || Kind == EAshenSquadEventKind::GapCloser)
			{
				EffectiveKind = EAshenSquadEventKind::LastSurvivor;
			}
			else if (Kind != EAshenSquadEventKind::LastSurvivor)
			{
				return;
			}
		}
		FName RowName;
		if (Director->TrySelectSquadBarkRow(AI->GetSquadId(), EffectiveKind, Arch->RoleTag, RowName))
		{
			Enemy->MulticastPlaySquadBark(RowName);
		}
	}

	AAshenEnemyCharacter* FindNearestFrontliner(AAshenAIController* AI)
	{
		AAshenEnemyCharacter* Self = AI->GetEnemyPawn();
		UWorld* World = AI->GetWorld();
		if (!Self || !World)
		{
			return nullptr;
		}
		AAshenEnemyCharacter* Best = nullptr;
		float BestDistSq = FMath::Square(2000.f);
		for (TActorIterator<AAshenEnemyCharacter> It(World); It; ++It)
		{
			AAshenEnemyCharacter* Ally = *It;
			if (!Ally || Ally == Self || Ally->IsDefeated() || Ally->IsTrainingDummy())
			{
				continue;
			}
			const UAshenEnemyArchetype* AllyArch = Ally->ResolveBrainArchetype();
			if (!AllyArch || AllyArch->RoleTag != AshenGameplayTags::AI_Role_Frontliner)
			{
				continue;
			}
			const float DistSq = FVector::DistSquared2D(Ally->GetActorLocation(), Self->GetActorLocation());
			if (DistSq < BestDistSq)
			{
				BestDistSq = DistSq;
				Best = Ally;
			}
		}
		return Best;
	}

	/** Gathers living enemy allies (excluding Self and training dummies) within tactical range for friendly-fire & sightline checks. */
	void GatherLivingAllyLocations(const AAshenAIController* AI, TArray<FVector>& OutAllies)
	{
		OutAllies.Reset();
		const AAshenEnemyCharacter* Self = AI ? AI->GetEnemyPawn() : nullptr;
		UWorld* World = AI ? AI->GetWorld() : nullptr;
		if (!Self || !World)
		{
			return;
		}
		const FVector SelfLoc = Self->GetActorLocation();
		const float MaxCheckSq = FMath::Square(2600.f);
		for (TActorIterator<AAshenEnemyCharacter> It(World); It; ++It)
		{
			const AAshenEnemyCharacter* Ally = *It;
			if (!Ally || Ally == Self || Ally->IsDefeated() || Ally->IsTrainingDummy())
			{
				continue;
			}
			if (const UAshenCombatComponent* AllyCombat = Ally->GetCombatComponent())
			{
				if (AllyCombat->IsDead())
				{
					continue;
				}
			}
			const FVector AllyLoc = Ally->GetActorLocation();
			if (FVector::DistSquared2D(SelfLoc, AllyLoc) <= MaxCheckSq)
			{
				OutAllies.Add(AllyLoc);
			}
		}
	}

	/**
	 * Actively searches lateral vantage points around Target for an open world sightline and clean spell corridor.
	 * Rewards full spell clearance (+1000) first, then clear projectile corridor off the frontliner's back (+400),
	 * minus travel distance so disciplined casters flank smoothly rather than sitting behind allies.
	 */
	bool FindBestSightlineVantage(
		const AAshenAIController* AI,
		const FVector& MyLoc,
		const FVector& TargetLoc,
		const TArray<FVector>& LivingAllies,
		float DesiredRangeCm,
		float CorridorRadiusCm,
		float SplashRadiusCm,
		FVector& OutVantage)
	{
		const AAshenEnemyCharacter* Self = AI ? AI->GetEnemyPawn() : nullptr;
		const AAshenCharacter* Target = AI ? AI->GetCombatContext().Target.Get() : nullptr;
		UWorld* World = AI ? AI->GetWorld() : nullptr;
		if (!Self || !Target || !World)
		{
			return false;
		}

		FVector BaseRadial = (MyLoc - TargetLoc).GetSafeNormal2D();
		if (BaseRadial.IsNearlyZero())
		{
			BaseRadial = FVector::ForwardVector;
		}

		const float StrafeSign = AI->GetCombatContext().StrafeSign >= 0.f ? 1.f : -1.f;
		const float CandidateAnglesDeg[] = {
			StrafeSign * 35.f, -StrafeSign * 35.f,
			StrafeSign * 65.f, -StrafeSign * 65.f,
			StrafeSign * 95.f, -StrafeSign * 95.f,
			StrafeSign * 125.f, -StrafeSign * 125.f
		};

		UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
		const bool bHasNav = (NavSys && NavSys->GetDefaultNavDataInstance() != nullptr);

		FCollisionQueryParams TraceParams(SCENE_QUERY_STAT(AshenSightlineVantage), false, Self);
		TraceParams.AddIgnoredActor(Target);

		bool bFound = false;
		float BestScore = -TNumericLimits<float>::Max();
		FVector BestPoint = MyLoc;

		for (const float AngleDeg : CandidateAnglesDeg)
		{
			const FVector Dir = BaseRadial.RotateAngleAxis(AngleDeg, FVector::UpVector);
			FVector Cand = TargetLoc + Dir * DesiredRangeCm;
			Cand.Z = MyLoc.Z;

			if (bHasNav)
			{
				FNavLocation NavLoc;
				if (!NavSys->ProjectPointToNavigation(Cand, NavLoc, FVector(120.f, 120.f, 220.f)))
				{
					continue;
				}
				Cand = NavLoc.Location;
			}

			// World geometry LOS check from candidate eye height to target chest
			FHitResult Hit;
			const FVector Start = Cand + FVector(0.f, 0.f, 70.f);
			const FVector End = TargetLoc + FVector(0.f, 0.f, 55.f);
			if (World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, TraceParams))
			{
				continue;
			}

			float Score = 0.f;
			if (AshenAIBrain::IsSpellLaneClearOfAllies(Cand, TargetLoc, LivingAllies, CorridorRadiusCm, SplashRadiusCm))
			{
				Score += 1000.f;
			}
			else if (AshenAIBrain::IsSpellLaneClearOfAllies(Cand, TargetLoc, LivingAllies, CorridorRadiusCm, 0.f))
			{
				// Even while a Frontliner hugs the target's splash radius, move off the Frontliner's back to a clean angle.
				Score += 400.f;
			}

			// Measure minimum lateral clearance from living allies to the Cand -> Target ray
			float MinCorridorClearCm = 400.f;
			const FVector2D SegA(Cand.X, Cand.Y);
			const FVector2D SegB(TargetLoc.X, TargetLoc.Y);
			for (const FVector& AllyLoc : LivingAllies)
			{
				const FVector2D Ally2D(AllyLoc.X, AllyLoc.Y);
				const FVector2D Closest = FMath::ClosestPointOnSegment2D(Ally2D, SegA, SegB);
				MinCorridorClearCm = FMath::Min(MinCorridorClearCm, FVector2D::Distance(Ally2D, Closest));
			}
			Score += FMath::Min(MinCorridorClearCm, 350.f) * 0.6f;
			Score -= FVector::Dist2D(MyLoc, Cand) * 0.30f;

			if (Score > BestScore)
			{
				BestScore = Score;
				BestPoint = Cand;
				bFound = true;
			}
		}

		if (bFound)
		{
			OutVantage = BestPoint;
		}
		return bFound;
	}

	/** Skirmish movement and loose facing need a pack: a lone skirmisher (no living squadmates) charges straight in. */
	bool IsPackSkirmishing(const AAshenAIController* AI, const UAshenEnemyArchetype* Arch)
	{
		return Arch && Arch->PackSkirmish.bEnabled && AI->GetCombatContext().LivingOtherAllies > 0;
	}

	/** Pack skirmish timers (ring radius, orbit direction, feint cadence, own facing offset); seeded per agent on first use. */
	void TickSkirmishState(AAshenAIController* AI, const FAshenPackSkirmishTuning& K, float DeltaTime)
	{
		FAshenAICombatContext& Ctx = AI->GetCombatContext();
		FRandomStream& Rng = AI->GetAIRng();
		auto RollOffset = [&]() { return (Rng.FRand() < 0.5f ? -1.f : 1.f) * Rng.FRandRange(K.FacingOffsetDegMin, K.FacingOffsetDegMax); };
		if (!Ctx.bSkirmishInitialized)
		{
			Ctx.bSkirmishInitialized = true;
			Ctx.SkirmishRingCm = Rng.FRandRange(K.RingRadiusMinCm, K.RingRadiusMaxCm);
			Ctx.SkirmishRingTimer = Rng.FRandRange(K.RingRerollSecMin, K.RingRerollSecMax);
			Ctx.OrbitSign = Rng.FRand() < 0.5f ? -1.f : 1.f;
			Ctx.OrbitFlipTimer = Rng.FRandRange(K.OrbitFlipSecMin, K.OrbitFlipSecMax);
			Ctx.FeintTimer = Rng.FRandRange(K.FeintIntervalSecMin, K.FeintIntervalSecMax);
			Ctx.FacingOffsetDeg = RollOffset();
			Ctx.FacingOffsetTimer = Rng.FRandRange(K.FacingRerollSecMin, K.FacingRerollSecMax);
			if (UCrowdFollowingComponent* Crowd = Cast<UCrowdFollowingComponent>(AI->GetPathFollowingComponent()))
			{
				Crowd->SetCrowdSeparation(K.CrowdSeparationWeight > 0.f);
				Crowd->SetCrowdSeparationWeight(K.CrowdSeparationWeight);
			}
		}
		if ((Ctx.SkirmishRingTimer -= DeltaTime) <= 0.f)
		{
			Ctx.SkirmishRingCm = Rng.FRandRange(K.RingRadiusMinCm, K.RingRadiusMaxCm);
			Ctx.SkirmishRingTimer = Rng.FRandRange(K.RingRerollSecMin, K.RingRerollSecMax);
		}
		if ((Ctx.OrbitFlipTimer -= DeltaTime) <= 0.f)
		{
			Ctx.OrbitSign = -Ctx.OrbitSign;
			Ctx.OrbitFlipTimer = Rng.FRandRange(K.OrbitFlipSecMin, K.OrbitFlipSecMax);
			AI->GetBrainTelemetry().SkirmishOrbitFlips++;
		}
		if ((Ctx.FacingOffsetTimer -= DeltaTime) <= 0.f)
		{
			Ctx.FacingOffsetDeg = RollOffset();
			Ctx.FacingOffsetTimer = Rng.FRandRange(K.FacingRerollSecMin, K.FacingRerollSecMax);
		}
		Ctx.FeintTimer -= DeltaTime;
		Ctx.FeintRemainingSec = FMath::Max(0.f, Ctx.FeintRemainingSec - DeltaTime);
		Ctx.OrbitFlipCooldown = FMath::Max(0.f, Ctx.OrbitFlipCooldown - DeltaTime);
	}

	void FlipOrbit(AAshenAIController* AI, const FAshenPackSkirmishTuning& K)
	{
		FAshenAICombatContext& Ctx = AI->GetCombatContext();
		Ctx.OrbitSign = -Ctx.OrbitSign;
		Ctx.OrbitFlipTimer = AI->GetAIRng().FRandRange(K.OrbitFlipSecMin, K.OrbitFlipSecMax);
		Ctx.OrbitFlipCooldown = 0.8f;
		AI->GetBrainTelemetry().SkirmishOrbitFlips++;
	}

	/** This circler's ring: its sector's inner or outer band (alternating with its neighbours), jittered by its own re-roll. */
	float SkirmishRingRadius(const FAshenAICombatContext& Ctx, const FAshenPackSkirmishTuning& K)
	{
		const float Mid = 0.5f * (K.RingRadiusMinCm + K.RingRadiusMaxCm);
		const float Band = FMath::Lerp(K.RingRadiusMinCm, K.RingRadiusMaxCm, Ctx.OrbitRadiusAlpha);
		return FMath::Clamp(Band + 0.25f * (Ctx.SkirmishRingCm - Mid), K.RingRadiusMinCm, K.RingRadiusMaxCm);
	}

	/**
	 * Next goal for a circler: toward its own sector (Director RequestOrbitSector, plus its sway) along its ring, at most
	 * OrbitStepDeg round per goal so it walks round the target rather than through it; mid-feint, in toward the target.
	 * Pushed off packmates and projected onto the navmesh; a wall in the way (nav raycast from the feet) tries the sector
	 * point directly, then FindBestSightlineVantage. False when nothing usable was found.
	 */
	bool ComputeSkirmishGoal(AAshenAIController* AI, const UAshenEnemyArchetype* Arch, const FVector& MyLoc, const FVector& TargetLoc, FVector& OutGoal, bool& bOutFeint)
	{
		FAshenAICombatContext& Ctx = AI->GetCombatContext();
		const FAshenPackSkirmishTuning& K = Arch->PackSkirmish;
		FVector ToSelf = (MyLoc - TargetLoc).GetSafeNormal2D();
		if (ToSelf.IsNearlyZero())
		{
			ToSelf = FVector::ForwardVector;
		}
		const float Ring = SkirmishRingRadius(Ctx, K);
		TArray<FVector> Allies;
		GatherLivingAllyLocations(AI, Allies);
		UWorld* World = AI->GetWorld();
		UNavigationSystemV1* NavSys = World ? FNavigationSystem::GetCurrent<UNavigationSystemV1>(World) : nullptr;
		const ANavigationData* NavData = NavSys ? NavSys->GetDefaultNavDataInstance(FNavigationSystem::DontCreate) : nullptr;
		const FVector Feet = AI->GetNavAgentLocation();

		auto Settle = [&](FVector Goal, bool bCheckPath) -> bool
		{
			// Step away from any packmate already at my shoulder, so two goblins on the same arc do not trail nose-to-tail.
			for (const FVector& Ally : Allies)
			{
				const float D = FVector::Dist2D(MyLoc, Ally);
				if (D < K.AllySpacingCm)
				{
					Goal += (MyLoc - Ally).GetSafeNormal2D() * (K.AllySpacingCm - D);
				}
			}
			for (int32 Pass = 0; Pass < 2; ++Pass)  // second pass: a push off one packmate can land on another
			{
				for (const FVector& Ally : Allies)
				{
					const float D = FVector::Dist2D(Goal, Ally);
					if (D < K.AllySpacingCm)
					{
						Goal += (Goal - Ally).GetSafeNormal2D() * (K.AllySpacingCm - D);
					}
				}
			}
			Goal.Z = MyLoc.Z;
			if (!NavData)
			{
				OutGoal = Goal;
				return true;
			}
			FNavLocation Proj;
			if (!NavSys->ProjectPointToNavigation(Goal, Proj, FVector(120.f, 120.f, 250.f)))
			{
				return false;
			}
			FVector Hit;
			if (bCheckPath && NavData->Raycast(Feet, Proj.Location, Hit, NavData->GetDefaultQueryFilter()) && FVector::Dist2D(Hit, Proj.Location) > 80.f)
			{
				return false;
			}
			OutGoal = Proj.Location;
			return true;
		};

		bOutFeint = Ctx.FeintRemainingSec > 0.f;
		if (bOutFeint)
		{
			const float InRadius = FMath::Max(MeleeReachCm(Arch) + 40.f, Ring - K.FeintInCm);
			if (Settle(TargetLoc + ToSelf * InRadius, false))
			{
				return true;
			}
			bOutFeint = false;
			Ctx.FeintRemainingSec = 0.f;
		}
		const float CurYaw = ToSelf.Rotation().Yaw;
		const float Delta = FMath::FindDeltaAngleDegrees(CurYaw, Ctx.OrbitSectorYawDeg + Ctx.OrbitSwayDeg);
		const float Step = FMath::Clamp(Delta, -K.OrbitStepDeg, K.OrbitStepDeg);
		if (Settle(TargetLoc + FRotator(0.f, CurYaw + Step, 0.f).Vector() * Ring, true))
		{
			return true;
		}
		FlipOrbit(AI, K);  // a wall this way: sway back the other way
		if (Settle(TargetLoc + FRotator(0.f, CurYaw + Delta, 0.f).Vector() * Ring, true))
		{
			return true;
		}
		return FindBestSightlineVantage(AI, MyLoc, TargetLoc, Allies, Ring, 60.f, 0.f, OutGoal);
	}

	void FinishAttackCycle(AAshenAIController* AI)
	{
		FAshenAICombatContext& Ctx = AI->GetCombatContext();
		const FAshenEffectiveTemperament& T = Ctx.Temperament;
		Ctx.AttackCooldownRemaining = AI->GetAIRng().FRandRange(T.AttackCooldownMinSec, FMath::Max(T.AttackCooldownMinSec, T.AttackCooldownMaxSec));
		Ctx.bWantsGapCloser = RollChance(AI, T.GapCloserEagerness);
		Ctx.bPendingPostAttackGuard = RollChance(AI, T.PostAttackBlockChance);
		Ctx.StrafeSign = -Ctx.StrafeSign;
	}
}

// --- Shared predicates --------------------------------------------------------------------------------------------

EAshenAttackVector AshenAIBrain::AttackTagToVector(const FGameplayTag& Tag)
{
	if (Tag == AshenGameplayTags::Combat_Attack_SlashRight) { return EAshenAttackVector::SlashRight; }
	if (Tag == AshenGameplayTags::Combat_Attack_SlashLeft)  { return EAshenAttackVector::SlashLeft; }
	if (Tag == AshenGameplayTags::Combat_Attack_Thrust)     { return EAshenAttackVector::Thrust; }
	if (Tag == AshenGameplayTags::Combat_Attack_Overhead)   { return EAshenAttackVector::Overhead; }
	if (Tag == AshenGameplayTags::Combat_Attack_DashAttack) { return EAshenAttackVector::DashAttack; }
	return EAshenAttackVector::None;
}

bool AshenAIBrain::IsSpellLaneClearOfAllies(
	const FVector& CasterLoc,
	const FVector& TargetLoc,
	const TArray<FVector>& AllyLocations,
	float CorridorRadiusCm,
	float SplashRadiusCm)
{
	const float SplashSq = (SplashRadiusCm > 0.f) ? FMath::Square(SplashRadiusCm) : 0.f;
	const float CorridorSq = (CorridorRadiusCm > 0.f) ? FMath::Square(CorridorRadiusCm) : 0.f;
	const FVector2D SegA(CasterLoc.X, CasterLoc.Y);
	const FVector2D SegB(TargetLoc.X, TargetLoc.Y);

	for (const FVector& AllyLoc : AllyLocations)
	{
		if (SplashSq > 0.f && FVector::DistSquared2D(AllyLoc, TargetLoc) < SplashSq)
		{
			return false;
		}
		if (CorridorSq > 0.f)
		{
			const FVector2D Ally2D(AllyLoc.X, AllyLoc.Y);
			const FVector2D Closest = FMath::ClosestPointOnSegment2D(Ally2D, SegA, SegB);
			if (FVector2D::DistSquared(Ally2D, Closest) < CorridorSq)
			{
				return false;
			}
		}
	}
	return true;
}

const FAshenArchetypeAttack* AshenAIBrain::PickClearRangedSpell(
	const UAshenEnemyArchetype* Arch,
	float DistanceCm,
	bool bHasLineOfSight,
	const FVector& CasterLoc,
	const FVector& TargetLoc,
	const TArray<FVector>& LivingAllyLocations,
	bool& OutBlockedByAlly)
{
	OutBlockedByAlly = false;
	if (!Arch)
	{
		return nullptr;
	}

	const FAshenArchetypeAttack* BestSpell = nullptr;
	float BestWeight = -1.f;
	for (const FAshenArchetypeAttack& Atk : Arch->Attacks)
	{
		// Skip melee attack vectors and disabled entries
		if (AttackTagToVector(Atk.AttackTag) != EAshenAttackVector::None || Atk.SelectionWeight <= 0.f)
		{
			continue;
		}
		if (DistanceCm < Atk.RangeMinCm || DistanceCm > Atk.RangeMaxCm)
		{
			continue;
		}
		// Check friendly-fire corridor/splash BEFORE sightline LOS so an ally standing directly on the ray still reports OutBlockedByAlly.
		if (Arch->bRespectsFriendlyFire
			&& (Atk.FriendlyFireSplashRadiusCm > 0.f || Atk.ProjectileCorridorRadiusCm > 0.f)
			&& !IsSpellLaneClearOfAllies(CasterLoc, TargetLoc, LivingAllyLocations, Atk.ProjectileCorridorRadiusCm, Atk.FriendlyFireSplashRadiusCm))
		{
			OutBlockedByAlly = true;
			continue;
		}
		if (Atk.bRequiresClearSightline && !bHasLineOfSight)
		{
			continue;
		}
		if (Atk.SelectionWeight > BestWeight)
		{
			BestWeight = Atk.SelectionWeight;
			BestSpell = &Atk;
		}
	}
	return BestSpell;
}

bool AshenAIBrain::IsIncapacitated(const AAshenAIController* AI)
{
	const AAshenEnemyCharacter* Enemy = AI ? AI->GetEnemyPawn() : nullptr;
	const UAshenCombatComponent* Combat = Enemy ? Enemy->GetCombatComponent() : nullptr;
	if (!Enemy || !Combat)
	{
		return true;
	}
	return Enemy->IsDefeated() || Enemy->IsKnockedDown() || Combat->IsDead() || Combat->IsStaggered();
}

bool AshenAIBrain::ShouldFleeOrRegroup(const AAshenAIController* AI)
{
	if (!AI || IsIncapacitated(AI))
	{
		return false;
	}
	const AAshenEnemyCharacter* Enemy = AI->GetEnemyPawn();
	const UAshenCombatComponent* Combat = AI->GetEnemyCombat();
	const UAshenEnemyArchetype* Arch = AI->GetArchetype();
	if (!Enemy || !Combat || !Arch)
	{
		return false;
	}
	// Any disarmed or weapon-arm-severed enemy (melee OR staff caster like Goblin Shaman) flees instead of stalling!
	if (Combat->IsDisarmed() || Enemy->IsWeaponArmSevered())
	{
		return true;
	}
	if (!Arch->bChecksPackMorale)
	{
		return false;
	}
	const EAshenSquadMoraleState Morale = AI->GetCombatContext().SquadMoraleState;
	return Morale == EAshenSquadMoraleState::FleePermanently || Morale == EAshenSquadMoraleState::Regrouping;
}

bool AshenAIBrain::ShouldFeralRoar(const AAshenAIController* AI)
{
	if (!AI || IsIncapacitated(AI) || ShouldFleeOrRegroup(AI))
	{
		return false;
	}
	const FAshenAICombatContext& Ctx = AI->GetCombatContext();
	const UAshenCombatComponent* Combat = AI->GetEnemyCombat();
	const AAshenEnemyCharacter* Enemy = AI->GetEnemyPawn();
	return !Ctx.bInChokeAmbush && Ctx.bPendingFeralRoar && Ctx.Target.IsValid() && Combat && Enemy
		&& Combat->GetPhase() == EAshenCombatPhase::Idle && !Enemy->IsCastingEmber();
}

bool AshenAIBrain::ShouldGuard(const AAshenAIController* AI)
{
	if (!AI || IsIncapacitated(AI) || ShouldFleeOrRegroup(AI))
	{
		return false;
	}
	const FAshenAICombatContext& Ctx = AI->GetCombatContext();
	const AAshenEnemyCharacter* Enemy = AI->GetEnemyPawn();
	const UAshenCombatComponent* Combat = AI->GetEnemyCombat();
	if (Ctx.bInChokeAmbush || !Ctx.Target.IsValid() || Combat->GetPhase() != EAshenCombatPhase::Idle || Enemy->IsCastingEmber())
	{
		return false;
	}
	const bool bReactive = Ctx.bPerceivedTargetWindup && Ctx.bReactiveGuardRolled;
	const bool bPostAttack = Ctx.bPendingPostAttackGuard && Ctx.DistanceCm <= MeleeReachCm(AI->GetArchetype()) + 80.f;
	return bReactive || bPostAttack;
}

bool AshenAIBrain::IsRangedCasterWithTarget(const AAshenAIController* AI)
{
	if (!AI || IsIncapacitated(AI) || ShouldFleeOrRegroup(AI))
	{
		return false;
	}
	const UAshenEnemyArchetype* Arch = AI->GetArchetype();
	const AAshenEnemyCharacter* Enemy = AI->GetEnemyPawn();
	const UAshenCombatComponent* Combat = AI->GetEnemyCombat();
	return Arch && Arch->bIsRangedCaster && Enemy && Combat
		&& !Combat->IsDisarmed() && !Enemy->IsWeaponArmSevered()
		&& !AI->GetCombatContext().bInChokeAmbush && AI->GetCombatContext().Target.IsValid();
}

bool AshenAIBrain::CanMeleeAttack(const AAshenAIController* AI)
{
	if (!AI || IsIncapacitated(AI) || ShouldFleeOrRegroup(AI) || ShouldFeralRoar(AI))
	{
		return false;
	}
	const FAshenAICombatContext& Ctx = AI->GetCombatContext();
	const UAshenEnemyArchetype* Arch = AI->GetArchetype();
	const AAshenEnemyCharacter* Enemy = AI->GetEnemyPawn();
	const UAshenCombatComponent* Combat = AI->GetEnemyCombat();
	if (Ctx.bInChokeAmbush || !Arch || Arch->bIsRangedCaster || !Ctx.Target.IsValid() || !Ctx.bSameElevation
		|| Combat->GetPhase() != EAshenCombatPhase::Idle || Combat->IsDisarmed() || Enemy->IsCastingEmber())
	{
		return false;
	}
	// Pack skirmishers only strike while they hold one of the target's few engage claims (the rest circle and wait).
	if (IsPackSkirmishing(AI, Arch) && !Ctx.bEngaged)
	{
		return false;
	}

	const float Reach = MeleeReachCm(Arch);
	const bool bCooldownReady = Ctx.AttackCooldownRemaining <= 0.f;
	const bool bComboBreaker = Ctx.bPendingComboBreaker && Combat->HasPoise() && Ctx.DistanceCm <= Reach + 40.f;
	const bool bBlockCounter = Ctx.bPendingBlockCounter && Ctx.DistanceCm <= Reach + 30.f;
	const bool bOpeningFollowup = Ctx.bSquadTargetOpened && Arch->RoleTag == AshenGameplayTags::AI_Role_Skirmisher;
	if (!bCooldownReady && !bComboBreaker && !bBlockCounter && !bOpeningFollowup)
	{
		return false;
	}

	for (const FAshenArchetypeAttack& Atk : Arch->Attacks)
	{
		if (IsAttackUsable(Atk, Ctx, AI))
		{
			return true;
		}
	}
	return false;
}

// --- Evaluator ----------------------------------------------------------------------------------------------------

void FAshenST_CombatContextEvaluator::TreeStart(FStateTreeExecutionContext& Context) const
{
	if (AAshenAIController* AI = GetAI(Context))
	{
		AI->EnsureDirectorRegistration();
		FAshenAICombatContext& Ctx = AI->GetCombatContext();
		if (const UAshenEnemyArchetype* Arch = AI->GetArchetype())
		{
			Ctx.Temperament = Arch->EvaluateTemperament();
			Ctx.bWantsGapCloser = RollChance(AI, Ctx.Temperament.GapCloserEagerness);
			Ctx.ApproachArcSign = (AI->GetAIRng().FRand() < 0.5f) ? -1.f : 1.f;
		}
	}
}

void FAshenST_CombatContextEvaluator::TreeStop(FStateTreeExecutionContext& Context) const
{
	if (AAshenAIController* AI = GetAI(Context))
	{
		AI->ReleaseHeldToken(true);
		AI->GetCombatContext().ActiveTask = EAshenAIBrainTask::None;
	}
}

void FAshenST_CombatContextEvaluator::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	AAshenAIController* AI = GetAI(Context);
	AAshenEnemyCharacter* Enemy = AI ? AI->GetEnemyPawn() : nullptr;
	UAshenCombatComponent* Combat = AI ? AI->GetEnemyCombat() : nullptr;
	const UAshenEnemyArchetype* Arch = AI ? AI->GetArchetype() : nullptr;
	if (!AI || !Enemy || !Combat || !Arch)
	{
		return;
	}
	UAshenCombatDirectorSubsystem* Director = AI->GetDirector();
	FAshenAICombatContext& Ctx = AI->GetCombatContext();
	FAshenAIBrainTelemetry& Telemetry = AI->GetBrainTelemetry();

	// Timers
	Ctx.AttackCooldownRemaining = FMath::Max(0.f, Ctx.AttackCooldownRemaining - DeltaTime);
	Ctx.RangedCastCooldownRemaining = FMath::Max(0.f, Ctx.RangedCastCooldownRemaining - DeltaTime);
	Ctx.RallyCooldownRemaining = FMath::Max(0.f, Ctx.RallyCooldownRemaining - DeltaTime);
	Ctx.RushEventCooldownRemaining = FMath::Max(0.f, Ctx.RushEventCooldownRemaining - DeltaTime);
	Ctx.GapCloserCooldownRemaining = FMath::Max(0.f, Ctx.GapCloserCooldownRemaining - DeltaTime);
	Ctx.StrafeFlipTimer -= DeltaTime;
	if (Ctx.StrafeFlipTimer <= 0.f)
	{
		Ctx.StrafeSign = -Ctx.StrafeSign;
		if (AI->GetAIRng().FRand() < 0.40f)
		{
			Ctx.ApproachArcSign = -Ctx.ApproachArcSign;
		}
		Ctx.StrafeFlipTimer = AI->GetAIRng().FRandRange(1.1f, 1.8f);
	}
	// Re-roll the gap-closer wish periodically so a fighter parked outside reach never stalls waiting for an attack cycle.
	Ctx.GapCloserRerollTimer -= DeltaTime;
	if (Ctx.GapCloserRerollTimer <= 0.f)
	{
		Ctx.GapCloserRerollTimer = 1.5f;
		if (!Ctx.bWantsGapCloser)
		{
			Ctx.bWantsGapCloser = RollChance(AI, Ctx.Temperament.GapCloserEagerness);
		}
	}

	// Dead: release everything the Director knows about us (no leaked tokens or slots).
	if (Enemy->IsDefeated() || Combat->IsDead())
	{
		AI->ReleaseHeldToken(true);
		if (Director && Director->IsAgentRegistered(Enemy))
		{
			Director->UnregisterAgent(Enemy);
		}
		Ctx.bRegisteredWithDirector = false;
		Ctx.SlotIndex = INDEX_NONE;
		Ctx.bPerceivedTargetWindup = false;
		Ctx.bWindupReactionPending = false;
		return;
	}
	AI->EnsureDirectorRegistration();

	// Track living squadmates & morale state (drives flanking commitment, feral pack morale, and Rival barks)
	const FName SquadId = AI->GetSquadId();
	if (Director && !SquadId.IsNone())
	{
		Ctx.LivingOtherAllies = Director->GetLivingSquadMemberCount(SquadId, Enemy);
		Ctx.bSquadHadAllies = Director->GetSquadPeakMemberCount(SquadId) >= 2;
		Ctx.SquadMoraleState = Director->GetSquadMoraleState(SquadId);
	}
	else
	{
		Ctx.LivingOtherAllies = 0;
		Ctx.bSquadHadAllies = false;
		Ctx.SquadMoraleState = EAshenSquadMoraleState::Steady;
	}

	// Target: best live player (any player; co-op), with Frontliner peel override toward a rushed backliner's attacker.
	AAshenCharacter* Previous = Ctx.Target.Get();
	AAshenCharacter* Target = AI->SelectBestTarget();
	Ctx.bSquadRushedBackliner = false;
	Ctx.bSquadTargetOpened = false;
	bool bPeelingNow = false;
	if (Director && !SquadId.IsNone())
	{
		AActor* Subject = nullptr;
		AActor* EventTarget = nullptr;
		if (Director->GetActiveSquadEvent(SquadId, EAshenSquadEventKind::RushedBackliner, Subject, EventTarget) && Subject != Enemy)
		{
			Ctx.bSquadRushedBackliner = true;
			Ctx.RushedBackliner = Subject;
			Ctx.Rusher = EventTarget;
			AAshenCharacter* Rusher = Cast<AAshenCharacter>(EventTarget);
			if (Arch->RoleTag == AshenGameplayTags::AI_Role_Frontliner && Rusher && Rusher->GetCombatComponent() && !Rusher->GetCombatComponent()->IsDead())
			{
				Target = Rusher;
				bPeelingNow = true;
			}
		}
		if (Director->GetActiveSquadEvent(SquadId, EAshenSquadEventKind::TargetOpened, Subject, EventTarget))
		{
			Ctx.bSquadTargetOpened = (EventTarget != nullptr && EventTarget == Target);
		}
	}
	if (bPeelingNow && !Ctx.bPeeling)
	{
		Telemetry.PeelResponses++;
		TryEmitSquadBark(AI, EAshenSquadEventKind::RushedBackliner);
	}
	Ctx.bPeeling = bPeelingNow;

	if (Target != Previous)
	{
		if (Previous)
		{
			Telemetry.TargetSwitches++;
			AI->ReleaseHeldToken(true);
			if (Director)
			{
				Director->ReleaseSlot(Enemy, Previous);
			}
		}
		Ctx.bPerceivedTargetWindup = false;
		Ctx.bWindupReactionPending = false;
		Ctx.bReactiveGuardRolled = false;
		Ctx.bTargetSwinging = false;
		Ctx.LosRecheckTimer = 0.f;
	}
	Ctx.Target = Target;
	Combat->CombatTargetActor = Target;
	if (!Target)
	{
		Ctx.SlotIndex = INDEX_NONE;
		Ctx.bOffScreen = false;
		Ctx.bPendingFeralRoar = false;
		return;
	}

	// Geometry
	const FVector MyLoc = Enemy->GetActorLocation();
	const FVector TargetLoc = Target->GetActorLocation();
	const FVector Delta = TargetLoc - MyLoc;
	Ctx.DistanceCm = Delta.Size2D();
	Ctx.HeightDeltaCm = Delta.Z;
	Ctx.bSameElevation = FMath::Abs(Delta.Z) <= 115.f;
	Ctx.LosRecheckTimer -= DeltaTime;
	if (Ctx.LosRecheckTimer <= 0.f)
	{
		Ctx.bHasLineOfSight = AI->HasLineOfSightTo(Target);
		Ctx.LosRecheckTimer = 0.5f; // LOS lane checks every 0.5 s, never per tick (RPG_PARTY_AI_DESIGN.md)
	}
	const FVector ToSelf2D = (-Delta).GetSafeNormal2D();
	const FVector TargetFwd2D = Target->GetActorForwardVector().GetSafeNormal2D();
	const FVector SelfFwd2D = Enemy->GetActorForwardVector().GetSafeNormal2D();
	const FVector ToTarget2D = Delta.GetSafeNormal2D();
	Ctx.AngleOffTargetViewDeg = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(TargetFwd2D, ToSelf2D), -1.f, 1.f)));
	Ctx.SelfFacingErrorDeg = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(SelfFwd2D, ToTarget2D), -1.f, 1.f)));
	const float ViewHalfAngle = Director ? Director->GetTuning().ViewHalfAngleDeg : 45.f;
	Ctx.bOffScreen = !ToSelf2D.IsNearlyZero() && Ctx.AngleOffTargetViewDeg > ViewHalfAngle;

	// Temperament (pure). Runtime stats fed in today: recent flinches (pressure-block) and the Vault Guardian's
	// <= 55% HP enrage; world stats / skill loadouts plug into the same FAshenArchetypeStatContext later.
	FAshenArchetypeStatContext StatCtx;
	StatCtx.RecentFlinches = Combat->GetRecentFlinchCount();
	StatCtx.AttackCadenceMultiplier *= Enemy->GetFrenzyAttackSpeedMultiplier();
	if (Enemy->GetEnemyRole() == EAshenEnemyRole::DungeonMiniBoss)
	{
		if (const UAshenAttributeSet* Attrs = Enemy->GetAttributeSet())
		{
			if (Attrs->GetMaxHealth() > 0.f && Attrs->GetHealth() / Attrs->GetMaxHealth() <= 0.55f)
			{
				StatCtx.AggressionBonus = 0.15f;
				StatCtx.AttackCadenceMultiplier = 1.14f;
			}
		}
	}
	Ctx.Temperament = Arch->EvaluateTemperament(StatCtx);

	// Human-like windup perception: a target windup in front starts a reaction timer of
	// [ReactionDelayMinSec..Max] (>= 0.15 s). Nothing is "seen" before that timer elapses (never frame-1 input reading).
	const UAshenCombatComponent* TargetCombat = Target->GetCombatComponent();
	const EAshenCombatPhase TargetPhase = TargetCombat ? TargetCombat->GetPhase() : EAshenCombatPhase::Idle;
	const bool bTargetWindup = TargetPhase == EAshenCombatPhase::Windup;
	const bool bTargetSwinging = bTargetWindup || TargetPhase == EAshenCombatPhase::Active;
	const bool bThreatInFront = Ctx.DistanceCm <= MeleeReachCm(Arch) + 50.f && Ctx.SelfFacingErrorDeg <= 70.f;
	if (Ctx.bWindupReactionPending)
	{
		Ctx.WindupReactionElapsedSec += DeltaTime;
		if (!bTargetSwinging)
		{
			Ctx.bWindupReactionPending = false; // swing ended before we could react
		}
		else if (Ctx.WindupReactionElapsedSec >= Ctx.WindupReactionDelaySec)
		{
			Ctx.bWindupReactionPending = false;
			Ctx.bPerceivedTargetWindup = true;
			Telemetry.MinObservedReactionDelaySec = FMath::Min(Telemetry.MinObservedReactionDelaySec, Ctx.WindupReactionElapsedSec);
			Ctx.bReactiveGuardRolled = RollChance(AI, Ctx.Temperament.ReactiveBlockChance);
		}
	}
	else if (bTargetWindup && !Ctx.bTargetSwinging && bThreatInFront)
	{
		const float MinDelay = FMath::Max(0.15f, Arch->ReactionDelayMinSec);
		const float MaxDelay = FMath::Max(MinDelay, Arch->ReactionDelayMaxSec);
		Ctx.WindupReactionDelaySec = AI->GetAIRng().FRandRange(MinDelay, MaxDelay);
		Ctx.WindupReactionElapsedSec = 0.f;
		Ctx.bWindupReactionPending = true;
	}
	const bool bTargetChaining = TargetPhase == EAshenCombatPhase::Recovery && StatCtx.RecentFlinches > 0;
	if (!bTargetSwinging && !bTargetChaining)
	{
		Ctx.bPerceivedTargetWindup = false;
		Ctx.bReactiveGuardRolled = false;
	}
	Ctx.bTargetSwinging = bTargetSwinging;

	// Pack skirmish: timers, and a periodic path check. An unreachable target (partial path) frees the slot so a creature
	// that can reach it takes it; this one circles instead of parking at the end of its partial path.
	if (Arch->PackSkirmish.bEnabled)
	{
		TickSkirmishState(AI, Arch->PackSkirmish, DeltaTime);
		AI->UpdateTargetReachability(DeltaTime, Arch->PackSkirmish);
		if (Ctx.bTargetUnreachable)
		{
			if (Director)
			{
				Director->ReleaseSlot(Enemy, Target);
			}
			Ctx.SlotIndex = INDEX_NONE;
			Ctx.SlotKind = EAshenSlotKind::Wait;
		}
	}

	// Pack skirmish engage cap: hold (renew) or claim one of the target's few strike positions; pull back after a few
	// strikes so a circling packmate swaps in. Everyone else takes an angular sector of the circling pack.
	if (IsPackSkirmishing(AI, Arch) && Director)
	{
		const FAshenPackSkirmishTuning& K = Arch->PackSkirmish;
		const float StrikeRadius = FMath::Max(105.f, MeleeReachCm(Arch) - 18.f);
		const UAshenCombatComponent* MyCombat = AI->GetEnemyCombat();
		const bool bMidAttack = Ctx.ActiveTask == EAshenAIBrainTask::MeleeAttack
			|| (MyCombat && MyCombat->GetPhase() != EAshenCombatPhase::Idle);
		Ctx.EngageCooldown = FMath::Max(0.f, Ctx.EngageCooldown - DeltaTime);
		if (Ctx.bEngaged)
		{
			Ctx.EngageHeldSec += DeltaTime;
			const bool bDone = Ctx.EngageStrikes >= Ctx.EngageStrikeBudget || Ctx.EngageHeldSec > K.EngageMaxSec
				|| Ctx.bTargetUnreachable || !Ctx.bSameElevation;
			if (bDone && !bMidAttack)
			{
				Director->ReleaseEngage(Enemy, Target);
				Ctx.bEngaged = false;
				Ctx.EngageCooldown = AI->GetAIRng().FRandRange(K.EngageCooldownSecMin, K.EngageCooldownSecMax);
				Telemetry.SkirmishEngageReleases++;
			}
			else if (!Director->RequestEngage(Enemy, Target, K.MaxEngagers, StrikeRadius, Ctx.StrikeLocation) && !bMidAttack)
			{
				Ctx.bEngaged = false;  // the strike position closed (target moved against a wall): circle and ask again
			}
		}
		else if (Ctx.EngageCooldown <= 0.f && !Ctx.bTargetUnreachable && Ctx.bSameElevation && Ctx.FeintRemainingSec <= 0.f
			&& Director->RequestEngage(Enemy, Target, K.MaxEngagers, StrikeRadius, Ctx.StrikeLocation))
		{
			Ctx.bEngaged = true;
			Ctx.EngageHeldSec = 0.f;
			Ctx.EngageStrikes = 0;
			Ctx.EngageStrikeBudget = AI->GetAIRng().RandRange(K.EngageStrikesMin, FMath::Max(K.EngageStrikesMin, K.EngageStrikesMax));
			Telemetry.SkirmishEngages++;
		}
		if (!Ctx.bEngaged)
		{
			Director->RequestOrbitSector(Enemy, Target, 0.5f * (K.RingRadiusMinCm + K.RingRadiusMaxCm), K.FrontConeDeg,
				Ctx.OrbitSectorYawDeg, Ctx.OrbitSectorHalfDeg, Ctx.OrbitRadiusAlpha);
		}
	}
	else if (Ctx.bEngaged)
	{
		if (Director) { Director->ReleaseEngage(Enemy, Target); }
		Ctx.bEngaged = false;
	}

	// Director ring slot (renews the slot lease every tick)
	if (Director && Ctx.bRegisteredWithDirector && !(Arch->PackSkirmish.bEnabled && Ctx.bTargetUnreachable))
	{
		Ctx.SlotIndex = Director->RequestSlot(Enemy, Target);
		if (Ctx.SlotIndex == INDEX_NONE || !Director->GetSlotWorldLocation(Target, Ctx.SlotIndex, Ctx.SlotLocation, &Ctx.SlotKind))
		{
			Ctx.SlotIndex = INDEX_NONE;
		}
	}

	// Opening Window: a Frontliner seeing its target staggered tells the squad (Skirmisher follow-up priority, still under K).
	const bool bTargetStaggered = TargetCombat && TargetCombat->IsStaggered();
	if (bTargetStaggered && !Ctx.bTargetWasStaggered && Director && !SquadId.IsNone()
		&& Arch->RoleTag == AshenGameplayTags::AI_Role_Frontliner)
	{
		if (Director->PublishSquadEvent(SquadId, EAshenSquadEventKind::TargetOpened, Enemy, Target, 1.2f))
		{
			Telemetry.TargetOpenedEventsPublished++;
			TryEmitSquadBark(AI, EAshenSquadEventKind::TargetOpened);
		}
	}
	Ctx.bTargetWasStaggered = bTargetStaggered;

	// Feral pack roar triggers (A3 Branch 3: initial player detection + player disengage chase-rally, 1 goblin per pack).
	if (Arch->bUsesFeralPackRoar && Director && !SquadId.IsNone() && Target
		&& Ctx.SquadMoraleState != EAshenSquadMoraleState::FleePermanently
		&& Ctx.SquadMoraleState != EAshenSquadMoraleState::Regrouping)
	{
		if (!Ctx.bHadEverAcquiredTarget)
		{
			Ctx.bHadEverAcquiredTarget = true;
			if (Director->TryClaimInitialDetectRoar(SquadId))
			{
				Ctx.bPendingFeralRoar = true;
			}
		}
		if (Ctx.DistanceCm <= 320.f)
		{
			Director->NotifySquadMeleeEngagement(SquadId);
		}
		else if (Ctx.DistanceCm > 620.f && AI->AreAllPlayersFartherThan(620.f)
			&& Director->IsFarthestLivingSquadMember(SquadId, Enemy, Target)
			&& Director->TryClaimChaseRallyRoar(SquadId, 12.f))
		{
			Ctx.bPendingFeralRoar = true;
		}
	}
}

// --- Conditions ---------------------------------------------------------------------------------------------------

bool FAshenSTC_IsIncapacitated::TestCondition(FStateTreeExecutionContext& Context) const
{
	return AshenAIBrain::IsIncapacitated(GetAI(Context));
}

bool FAshenSTC_ShouldFleeOrRegroup::TestCondition(FStateTreeExecutionContext& Context) const
{
	return AshenAIBrain::ShouldFleeOrRegroup(GetAI(Context));
}

bool FAshenSTC_ShouldFeralRoar::TestCondition(FStateTreeExecutionContext& Context) const
{
	return AshenAIBrain::ShouldFeralRoar(GetAI(Context));
}

bool FAshenSTC_ShouldGuard::TestCondition(FStateTreeExecutionContext& Context) const
{
	return AshenAIBrain::ShouldGuard(GetAI(Context));
}

bool FAshenSTC_IsRangedCaster::TestCondition(FStateTreeExecutionContext& Context) const
{
	return AshenAIBrain::IsRangedCasterWithTarget(GetAI(Context));
}

bool FAshenSTC_CanMeleeAttack::TestCondition(FStateTreeExecutionContext& Context) const
{
	return AshenAIBrain::CanMeleeAttack(GetAI(Context));
}

// --- StaggeredWait ------------------------------------------------------------------------------------------------

EStateTreeRunStatus FAshenST_StaggeredWait::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	AAshenAIController* AI = GetAI(Context);
	if (!AI)
	{
		return EStateTreeRunStatus::Failed;
	}
	AI->ReleaseHeldToken(true);
	AI->HaltMovement();
	FAshenAICombatContext& Ctx = AI->GetCombatContext();
	Ctx.ActiveTask = EAshenAIBrainTask::StaggeredWait;
	Ctx.bPendingPostAttackGuard = false;
	Ctx.bReactiveGuardRolled = false;
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FAshenST_StaggeredWait::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	AAshenAIController* AI = GetAI(Context);
	if (!AI)
	{
		return EStateTreeRunStatus::Failed;
	}
	AI->ReleaseHeldToken(true); // no-op unless something re-acquired one
	return AshenAIBrain::IsIncapacitated(AI) ? EStateTreeRunStatus::Running : EStateTreeRunStatus::Succeeded;
}

void FAshenST_StaggeredWait::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	if (AAshenAIController* AI = GetAI(Context))
	{
		FAshenAICombatContext& Ctx = AI->GetCombatContext();
		Ctx.AttackCooldownRemaining = FMath::Max(Ctx.AttackCooldownRemaining, 0.2f);
	}
}

// --- FeralRoar ----------------------------------------------------------------------------------------------------

EStateTreeRunStatus FAshenST_FeralRoar::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	AAshenAIController* AI = GetAI(Context);
	AAshenEnemyCharacter* Enemy = AI ? AI->GetEnemyPawn() : nullptr;
	if (!AI || !Enemy || !AshenAIBrain::ShouldFeralRoar(AI))
	{
		return EStateTreeRunStatus::Failed;
	}
	AI->ReleaseHeldToken(false);
	AI->HaltMovement();
	FAshenAICombatContext& Ctx = AI->GetCombatContext();
	Ctx.bPendingFeralRoar = false;
	Ctx.ActiveTask = EAshenAIBrainTask::FeralRoar;

	FInstanceDataType& Inst = Context.GetInstanceData(*this);
	Inst.RemainingSec = 0.80f;
	const UAshenAttributeSet* Attrs = Enemy->GetAttributeSet();
	Inst.StartHealth = Attrs ? Attrs->GetHealth() : 0.f;

	const int32 Seed = AI->GetAIRng().RandRange(1, 999999);
	Enemy->MulticastPlayFeralRoar(/*bPlayMontage=*/true, Seed);
	AI->GetBrainTelemetry().FeralRoarsPlayed++;
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FAshenST_FeralRoar::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	AAshenAIController* AI = GetAI(Context);
	AAshenEnemyCharacter* Enemy = AI ? AI->GetEnemyPawn() : nullptr;
	if (!AI || !Enemy || AshenAIBrain::IsIncapacitated(AI) || AshenAIBrain::ShouldFleeOrRegroup(AI))
	{
		return EStateTreeRunStatus::Failed;
	}
	FInstanceDataType& Inst = Context.GetInstanceData(*this);
	const UAshenAttributeSet* Attrs = Enemy->GetAttributeSet();
	if (Attrs && Attrs->GetHealth() + 0.5f < Inst.StartHealth)
	{
		return EStateTreeRunStatus::Failed; // Taking damage interrupts the roar immediately
	}
	if (AAshenCharacter* Target = AI->GetCombatContext().Target.Get())
	{
		AI->FaceActorSmoothly(Target, DeltaTime, 12.f);
	}
	Inst.RemainingSec -= DeltaTime;
	return (Inst.RemainingSec <= 0.f) ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}

void FAshenST_FeralRoar::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	if (AAshenAIController* AI = GetAI(Context))
	{
		if (AAshenEnemyCharacter* Enemy = AI->GetEnemyPawn())
		{
			Enemy->StopFeralRoarMontage(0.18f);
		}
	}
}

// --- FleeOrRegroup ------------------------------------------------------------------------------------------------

EStateTreeRunStatus FAshenST_FleeOrRegroup::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	AAshenAIController* AI = GetAI(Context);
	if (!AI || !AshenAIBrain::ShouldFleeOrRegroup(AI))
	{
		return EStateTreeRunStatus::Failed;
	}
	AI->ReleaseHeldToken(true);
	FAshenAICombatContext& Ctx = AI->GetCombatContext();
	if (UAshenCombatDirectorSubsystem* Director = AI->GetDirector())
	{
		if (APawn* MyPawn = AI->GetPawn())
		{
			if (AActor* CurTarget = Ctx.Target.Get())
			{
				Director->ReleaseSlot(MyPawn, CurTarget);
			}
		}
	}
	Ctx.SlotIndex = INDEX_NONE;
	Ctx.SlotKind = EAshenSlotKind::Wait;
	Ctx.ActiveTask = EAshenAIBrainTask::FleeOrRegroup;
	Context.GetInstanceData(*this).YieldTimer = 0.20f;
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FAshenST_FleeOrRegroup::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	AAshenAIController* AI = GetAI(Context);
	AAshenEnemyCharacter* Enemy = AI ? AI->GetEnemyPawn() : nullptr;
	const UAshenEnemyArchetype* Arch = AI ? AI->GetArchetype() : nullptr;
	const UAshenCombatComponent* Combat = AI ? AI->GetEnemyCombat() : nullptr;
	if (!AI || !Enemy || !Arch || !Combat || AshenAIBrain::IsIncapacitated(AI))
	{
		return EStateTreeRunStatus::Failed;
	}
	if (!AshenAIBrain::ShouldFleeOrRegroup(AI))
	{
		return EStateTreeRunStatus::Succeeded;
	}

	FInstanceDataType& Inst = Context.GetInstanceData(*this);
	Inst.YieldTimer -= DeltaTime;
	const EStateTreeRunStatus YieldStatus = (Inst.YieldTimer <= 0.f) ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;

	FAshenAICombatContext& Ctx = AI->GetCombatContext();
	const FVector MyLoc = Enemy->GetActorLocation();
	AAshenCharacter* Target = Ctx.Target.Get();
	const bool bDisarmedOrFleeing = Combat->IsDisarmed() || Enemy->IsWeaponArmSevered()
		|| Ctx.SquadMoraleState == EAshenSquadMoraleState::FleePermanently;

	FVector RefugeDest = FVector::ZeroVector;
	FName JoinSquadId = NAME_None;
	FVector ChokePoint = FVector::ZeroVector;
	FVector ChokeInwardDir = FVector::ZeroVector;
	const UAshenCombatDirectorSubsystem* Director = AI->GetDirector();
	const bool bHasRefuge = Director && Director->GetSquadFleeDestination(
		AI->GetSquadId(), RefugeDest, JoinSquadId, &ChokePoint, &ChokeInwardDir);
	const bool bDungeonRefugeRegroup = (Ctx.SquadMoraleState == EAshenSquadMoraleState::Regrouping)
		&& bHasRefuge && !JoinSquadId.IsNone();

	if (bDisarmedOrFleeing || bDungeonRefugeRegroup)
	{
		if (bDisarmedOrFleeing)
		{
			AI->GetBrainTelemetry().FleeTicks++;
		}
		else
		{
			AI->GetBrainTelemetry().RegroupTicks++;
		}
		if (!Ctx.bPlayedPanicScreech && Arch->bUsesFeralPackRoar)
		{
			Ctx.bPlayedPanicScreech = true;
			Enemy->MulticastPlayFeralRoar(/*bPlayMontage=*/false, AI->GetAIRng().RandRange(1, 999999));
		}

		// Frantic full-speed sprint when bolting out of a broken room (~610 cm/s: real sprint anim, catchable by 660 cm/s player sprint).
		const float FleeSprintSpeed = FMath::Min(Arch->ChaseSpeed, 610.f);

		// Dungeon-wide refuge routing: sprint out of the room to alert another uncleared room & tuck into choke-point ambush (or bolt for exit).
		if (bHasRefuge)
		{
			const float DistToRefuge = FVector::Dist2D(MyLoc, RefugeDest);
			const bool bNearChokeOrRefuge = (!JoinSquadId.IsNone()) && (DistToRefuge <= 420.f
				|| (!ChokePoint.IsNearlyZero() && FVector::Dist2D(MyLoc, ChokePoint) <= 360.f));
			if (bNearChokeOrRefuge)
			{
				const bool bPlayerFarFromChoke = !Target
					|| (!ChokePoint.IsNearlyZero() && FVector::Dist2D(Target->GetActorLocation(), ChokePoint) > 540.f);

				// Alert living beasts/allies in the destination room ONCE per fleeing/regrouping goblin!
				if (!Ctx.bAlertedRefugeSquad)
				{
					Ctx.bAlertedRefugeSquad = true;
					if (UWorld* World = AI->GetWorld())
					{
						for (TActorIterator<AAshenEnemyCharacter> It(World); It; ++It)
						{
							AAshenEnemyCharacter* Ally = *It;
							if (!Ally || Ally == Enemy || Ally->IsDefeated() || Ally->IsTrainingDummy())
							{
								continue;
							}
							if (AAshenAIController* AllyAI = Cast<AAshenAIController>(Ally->GetController()))
							{
								if (AllyAI->GetSquadId() == JoinSquadId)
								{
									AllyAI->AlertAggro(false, Target);
									// If player hasn't arrived yet, alerted room allies stand up from rest/ambient idles into alert combat stances facing the choke point.
									if (bPlayerFarFromChoke && !ChokePoint.IsNearlyZero() && (!Target || !AllyAI->HasLineOfSightTo(Target)))
									{
										Ally->ClearPreAggroAmbientPose(0.14f);
										FAshenAICombatContext& AllyCtx = AllyAI->GetCombatContext();
										AllyCtx.bInChokeAmbush = true;
										AllyCtx.bIsDoorwayFlanker = false;
										AllyCtx.AmbushSpot = Ally->GetActorLocation();
										AllyCtx.AmbushFacingPoint = ChokePoint;
									}
								}
							}
						}
					}
				}
				// Armed goblins join the destination room's squad and tuck beside the doorway choke point in ambush stance (or surge immediately if player is right behind!).
				if (!Combat->IsDisarmed() && !Enemy->IsWeaponArmSevered())
				{
					AI->JoinExistingSquad(JoinSquadId);
					Ctx.SquadMoraleState = Director->GetSquadMoraleState(JoinSquadId);
					if (bPlayerFarFromChoke && !ChokePoint.IsNearlyZero() && !ChokeInwardDir.IsNearlyZero())
					{
						const FVector Lateral = FVector::CrossProduct(FVector::UpVector, ChokeInwardDir).GetSafeNormal2D();
						const float SideSign = (Ctx.StrafeSign >= 0.f) ? 1.f : -1.f;
						// DoorWidth is 280 cm (half-width 140 cm): tuck ambushers 220..285 cm laterally behind the solid stone
						// archway cheeks and 95..205 cm inside the room, verified against NavMesh so narrow corridors don't snap them into the doorway!
						const float InwardDepth = AI->GetAIRng().FRandRange(95.f, 205.f);
						const float LateralDist = AI->GetAIRng().FRandRange(220.f, 285.f);
						FVector CandidateSpot = ChokePoint + ChokeInwardDir * InwardDepth + Lateral * (SideSign * LateralDist);
						CandidateSpot.Z = MyLoc.Z;

						bool bValidDoorwayCheek = true;
						if (const UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(AI->GetWorld()))
						{
							FNavLocation NavLoc;
							if (NavSys->ProjectPointToNavigation(CandidateSpot, NavLoc, FVector(120.f, 120.f, 120.f)))
							{
								const FVector Delta = NavLoc.Location - ChokePoint;
								const float InwardProj = FVector::DotProduct(Delta, ChokeInwardDir);
								const float LateralProj = FMath::Abs(FVector::DotProduct(Delta, Lateral));
								if (InwardProj >= 55.f && LateralProj >= 150.f)
								{
									CandidateSpot = NavLoc.Location;
								}
								else
								{
									bValidDoorwayCheek = false;
								}
							}
							else
							{
								bValidDoorwayCheek = false;
							}
						}

						Ctx.bInChokeAmbush = true;
						if (bValidDoorwayCheek)
						{
							Ctx.bIsDoorwayFlanker = true;
							Ctx.AmbushSpot = CandidateSpot;
						}
						else
						{
							// Narrow room/corridor: pull deeper into the chamber instead of crouching in the middle of the doorway!
							Ctx.bIsDoorwayFlanker = false;
							const float FallbackLat = AI->GetAIRng().FRandRange(-90.f, 90.f);
							const float FallbackIn = AI->GetAIRng().FRandRange(280.f, 440.f);
							Ctx.AmbushSpot = RefugeDest.IsNearlyZero()
								? (ChokePoint + ChokeInwardDir * FallbackIn + Lateral * FallbackLat)
								: (RefugeDest + Lateral * FallbackLat);
							Ctx.AmbushSpot.Z = MyLoc.Z;
						}
						Ctx.AmbushFacingPoint = ChokePoint - ChokeInwardDir * 120.f;
						Ctx.AmbushFacingPoint.Z = MyLoc.Z;
					}
					return EStateTreeRunStatus::Succeeded;
				}
			}

			if (!Ctx.bReachedFleeRefuge)
			{
				if (DistToRefuge <= 160.f)
				{
					// Arrived at refuge (disarmed behind allies, or Room 0 entrance): clamp to a 260 cm refuge pocket
					// so the goblin cowers/backs away inside the refuge instead of oscillating back and forth!
					Ctx.bReachedFleeRefuge = true;
					AI->SetHomeArea(RefugeDest, 260.f);
				}
				else
				{
					AI->FaceDirectionSmoothly(RefugeDest - MyLoc, DeltaTime, 12.f);
					AI->MoveTowardLocation(RefugeDest, 85.f, FleeSprintSpeed);
					return YieldStatus;
				}
			}
		}

		// Arena / fallback flee: sprint directly away from threat (clamped to arena bounds when HomeArea is active).
		FVector AwayDir = Target ? (MyLoc - Target->GetActorLocation()).GetSafeNormal2D() : -Enemy->GetActorForwardVector().GetSafeNormal2D();
		if (AwayDir.IsNearlyZero())
		{
			AwayDir = FVector::ForwardVector;
		}
		FVector FleeGoal = AI->ClampPointToHomeArea(MyLoc + AwayDir * 520.f);
		FleeGoal.Z = MyLoc.Z;

		// If cornered near arena boundary, sidestep along tangent and face threat while cowering (stays killable).
		if (FVector::Dist2D(MyLoc, FleeGoal) < 85.f)
		{
			const FVector Tangent = FVector::CrossProduct(FVector::UpVector, AwayDir).GetSafeNormal2D();
			FleeGoal = AI->ClampPointToHomeArea(MyLoc + Tangent * (Ctx.StrafeSign * 220.f));
			FleeGoal.Z = MyLoc.Z;
			if (Target)
			{
				AI->FaceActorSmoothly(Target, DeltaTime, 10.f);
			}
		}
		else
		{
			AI->FaceDirectionSmoothly(FleeGoal - MyLoc, DeltaTime, 12.f);
		}
		AI->MoveTowardLocation(FleeGoal, 35.f, FleeSprintSpeed);
		return YieldStatus;
	}

	// Regrouping with reinforcements (arena fallback): pull back to rally point, emit one rally screech, then surge back when Director marks Regrouped.
	AI->GetBrainTelemetry().RegroupTicks++;
	FVector RallyGoal = MyLoc;
	if (Director)
	{
		RallyGoal = AI->ClampPointToHomeArea(Director->GetSquadRallyLocation(AI->GetSquadId()));
		RallyGoal.Z = MyLoc.Z;
	}
	if (!Ctx.bPlayedRegroupRallyScreech && Arch->bUsesFeralPackRoar && FVector::Dist2D(MyLoc, RallyGoal) < 220.f)
	{
		Ctx.bPlayedRegroupRallyScreech = true;
		Enemy->MulticastPlayFeralRoar(/*bPlayMontage=*/false, AI->GetAIRng().RandRange(1, 999999));
	}
	if (FVector::Dist2D(MyLoc, RallyGoal) > 90.f)
	{
		AI->FaceDirectionSmoothly(RallyGoal - MyLoc, DeltaTime, 12.f);
		AI->MoveTowardLocation(RallyGoal, 45.f, Arch->WalkSpeed);
	}
	else if (Target)
	{
		AI->FaceActorSmoothly(Target, DeltaTime, 14.f);
	}
	return YieldStatus;
}

// --- MoveToSlot ---------------------------------------------------------------------------------------------------

EStateTreeRunStatus FAshenST_MoveToSlot::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	AAshenAIController* AI = GetAI(Context);
	if (!AI)
	{
		return EStateTreeRunStatus::Failed;
	}
	Context.GetInstanceData(*this).YieldTimer = 0.15f;
	AI->GetCombatContext().ActiveTask = EAshenAIBrainTask::MoveToSlot;
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FAshenST_MoveToSlot::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	AAshenAIController* AI = GetAI(Context);
	if (!AI || AshenAIBrain::IsIncapacitated(AI))
	{
		return EStateTreeRunStatus::Failed;
	}
	// Yield immediately when a higher-priority state is selectable (flee/roar/guard/attack/cast), so reactions are not delayed.
	if (AshenAIBrain::ShouldFleeOrRegroup(AI) || AshenAIBrain::ShouldFeralRoar(AI)
		|| AshenAIBrain::ShouldGuard(AI) || AshenAIBrain::CanMeleeAttack(AI) || AshenAIBrain::IsRangedCasterWithTarget(AI))
	{
		return EStateTreeRunStatus::Succeeded;
	}

	FInstanceDataType& Inst = Context.GetInstanceData(*this);
	Inst.YieldTimer -= DeltaTime;
	const EStateTreeRunStatus YieldStatus = (Inst.YieldTimer <= 0.f) ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;

	FAshenAICombatContext& Ctx = AI->GetCombatContext();
	AAshenCharacter* Target = Ctx.Target.Get();
	APawn* MyPawn = AI->GetPawn();
	const UAshenEnemyArchetype* Arch = AI->GetArchetype();
	if (!Target || !MyPawn || !Arch)
	{
		AI->HaltMovement();
		return YieldStatus;
	}

	const FVector MyLoc = MyPawn->GetActorLocation();

	// Choke-point ambush stance: escaping/regrouped goblins hide beside the destination room's doorway
	// until the player approaches or gains LOS, then spring the ambush across the entire room squad!
	if (Ctx.bInChokeAmbush)
	{
		const float PlayerDistToAmbush = FVector::Dist2D(Target->GetActorLocation(), Ctx.AmbushSpot);
		const bool bSpringAmbush = (PlayerDistToAmbush <= 500.f)
			|| (Ctx.DistanceCm <= 620.f && AI->HasLineOfSightTo(Target));
		if (bSpringAmbush)
		{
			AI->SpringChokeAmbush(true, Target);
			if (Arch->bUsesFeralPackRoar)
			{
				if (UAshenCombatDirectorSubsystem* Director = AI->GetDirector())
				{
					if (Director->TryClaimWaitTaunt(AI->GetSquadId(), 3.0f))
					{
						Ctx.bPendingFeralRoar = true;
					}
				}
			}
			return EStateTreeRunStatus::Succeeded;
		}
		if (FVector::Dist2D(MyLoc, Ctx.AmbushSpot) > 55.f)
		{
			if (AAshenEnemyCharacter* Enemy = AI->GetEnemyPawn())
			{
				Enemy->ClearPreAggroAmbientPose(0.14f);
			}
			AI->FaceDirectionSmoothly(Ctx.AmbushSpot - MyLoc, DeltaTime, 12.f);
			AI->MoveTowardLocation(Ctx.AmbushSpot, 45.f, Arch->ChaseSpeed);
		}
		else
		{
			AI->HaltMovement();
			AI->FaceDirectionSmoothly(Ctx.AmbushFacingPoint - MyLoc, DeltaTime, 10.f);
			if (AAshenEnemyCharacter* Enemy = AI->GetEnemyPawn())
			{
				const int32 AmbushPoseSeed = static_cast<int32>(GetTypeHash(Enemy->GetFName())) ^ 0x5A3C19;
				Enemy->EnterAmbushCrouchPose(Ctx.bIsDoorwayFlanker, AmbushPoseSeed);
			}
		}
		return YieldStatus;
	}

	const FVector TargetLoc = Target->GetActorLocation();
	const FVector ToSelf2D = (MyLoc - TargetLoc).GetSafeNormal2D();

	// Feral pack skirmish (goblins): an engager (Director engage claim, capped per target) runs in to its own strike
	// position and fights from there, swaying round it; everyone else circles in its own sector of the pack outside
	// attack range, clear of packmates, with feints in and out. Facing stays loose (own offset, lag, body toward the feet).
	if (IsPackSkirmishing(AI, Arch))
	{
		const FAshenPackSkirmishTuning& K = Arch->PackSkirmish;
		UAshenCombatDirectorSubsystem* Director = AI->GetDirector();
		AI->FaceTargetLoosely(Target, DeltaTime, K);
		if (Ctx.bEngaged)
		{
			Ctx.bOrbiting = false;
			Ctx.OrbitStillSec = 0.f;
			Ctx.OrbitEscapeSec = 0.f;
			const float Reach = MeleeReachCm(Arch);
			const float StrikeRadius = FMath::Max(105.f, Reach - 18.f);
			// Sway round the strike position (a waiting engager shuffles, it does not park in a queue).
			Ctx.OrbitSwayDeg += Ctx.OrbitSign * 45.f * DeltaTime;
			if (FMath::Abs(Ctx.OrbitSwayDeg) > 25.f)
			{
				Ctx.OrbitSwayDeg = FMath::Sign(Ctx.OrbitSwayDeg) * 25.f;
				Ctx.OrbitSign = -Ctx.OrbitSign;
			}
			const float StrikeYaw = (Ctx.StrikeLocation - TargetLoc).Rotation().Yaw;
			FVector Goal = TargetLoc + FRotator(0.f, StrikeYaw + Ctx.OrbitSwayDeg, 0.f).Vector() * StrikeRadius;
			if (Ctx.DistanceCm > Reach + 45.f && !ToSelf2D.IsNearlyZero())
			{
				const FVector Tangent = FVector::CrossProduct(FVector::UpVector, ToSelf2D).GetSafeNormal2D();
				Goal += Tangent * (Ctx.ApproachArcSign * FMath::Clamp((Ctx.DistanceCm - Reach) * 0.42f, 45.f, 145.f));
			}
			Goal.Z = MyLoc.Z;
			if (AI->HadRecentPartialPath(0.3))
			{
				// Can't get to this strike position: hand it back and circle for a moment.
				if (Director) { Director->ReleaseEngage(MyPawn, Target); }
				Ctx.bEngaged = false;
				Ctx.EngageCooldown = 1.0f;
				return YieldStatus;
			}
			AI->MoveTowardLocation(Goal, 10.f, Ctx.DistanceCm > Reach + 120.f ? Arch->ChaseSpeed : Arch->WalkSpeed);
			return YieldStatus;
		}

		Ctx.bOrbiting = true;
		// Stuck breaker: two packmates pinned on each other's goals (or a goal that settles on the spot) flip the orbit and
		// take a new ring, so a circling goblin never stands still.
		Ctx.OrbitStillSec = MyPawn->GetVelocity().Size2D() < 40.f ? Ctx.OrbitStillSec + DeltaTime : 0.f;
		if (Ctx.OrbitStillSec > 0.5f)
		{
			// Pinned (a pillar, a packmate, a corner where every ring goal settles on the spot): walk to a nearby reachable
			// point outside attack range, then come back round the other way; with no such point, dart in.
			Ctx.OrbitStillSec = 0.f;
			Ctx.OrbitEscapeSec = 0.f;  // a blocked escape picks a new point
			Ctx.SkirmishRingCm = AI->GetAIRng().FRandRange(K.RingRadiusMinCm, K.RingRadiusMaxCm);
			FlipOrbit(AI, K);
			const UNavigationSystemV1* EscapeNav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(AI->GetWorld());
			const float MinFromTarget = MeleeReachCm(Arch) + 80.f;
			for (int32 Try = 0; EscapeNav && Try < 6 && Ctx.OrbitEscapeSec <= 0.f; ++Try)
			{
				const float Yaw = AI->GetAIRng().FRandRange(0.f, 360.f);
				const FVector Candidate = MyLoc + FRotator(0.f, Yaw, 0.f).Vector() * AI->GetAIRng().FRandRange(120.f, 280.f);
				FNavLocation Proj;
				if (FVector::Dist2D(Candidate, TargetLoc) >= MinFromTarget && FVector::Dist2D(Candidate, TargetLoc) <= K.RingRadiusMaxCm + 100.f
					&& EscapeNav->ProjectPointToNavigation(Candidate, Proj, FVector(60.f, 60.f, 200.f)) && FVector::Dist2D(Proj.Location, MyLoc) > 100.f)
				{
					const ANavigationData* NavData = EscapeNav->GetDefaultNavDataInstance();
					FVector RayHit;
					if (!NavData || !NavData->Raycast(MyLoc, Proj.Location, RayHit, NavData->GetDefaultQueryFilter()))
					{
						Ctx.OrbitEscapeGoal = Proj.Location;
						Ctx.OrbitEscapeSec = 1.2f;
					}
				}
			}
			if (Ctx.OrbitEscapeSec <= 0.f && !Ctx.bTargetUnreachable && Ctx.bSameElevation && Ctx.FeintRemainingSec <= 0.f)
			{
				Ctx.FeintRemainingSec = K.FeintSec;
				AI->GetBrainTelemetry().SkirmishFeints++;
			}
		}
		if (Ctx.FeintTimer <= 0.f && Ctx.FeintRemainingSec <= 0.f && !Ctx.bTargetUnreachable && Ctx.bSameElevation)
		{
			Ctx.FeintRemainingSec = K.FeintSec;
			Ctx.FeintTimer = AI->GetAIRng().FRandRange(K.FeintIntervalSecMin, K.FeintIntervalSecMax);
			AI->GetBrainTelemetry().SkirmishFeints++;
		}
		if (AI->HadRecentPartialPath(0.3) && Ctx.OrbitFlipCooldown <= 0.f)
		{
			FlipOrbit(AI, K);  // the ring ahead is cut off (partial path): go round the other way, never park at the path end
		}
		if (Ctx.OrbitEscapeSec > 0.f)
		{
			Ctx.OrbitEscapeSec -= DeltaTime;
			if (FVector::Dist2D(MyLoc, Ctx.OrbitEscapeGoal) > 50.f)
			{
				AI->MoveTowardLocation(Ctx.OrbitEscapeGoal, 30.f, Arch->WalkSpeed);
				return YieldStatus;
			}
			Ctx.OrbitEscapeSec = 0.f;
		}
		// Sway round the own sector at prowl speed, turning back at its edges.
		const float SwayLimit = Ctx.OrbitSectorHalfDeg * K.OrbitSwayFraction;
		const float RingNow = SkirmishRingRadius(Ctx, K);
		Ctx.OrbitSwayDeg += Ctx.OrbitSign * FMath::RadiansToDegrees(Arch->WalkSpeed * K.OrbitSpeedScale / FMath::Max(RingNow, 100.f)) * DeltaTime;
		if (FMath::Abs(Ctx.OrbitSwayDeg) > SwayLimit)
		{
			Ctx.OrbitSwayDeg = FMath::Sign(Ctx.OrbitSwayDeg) * SwayLimit;
			FlipOrbit(AI, K);
		}
		FVector Goal = TargetLoc + ToSelf2D * RingNow;
		bool bFeint = false;
		ComputeSkirmishGoal(AI, Arch, MyLoc, TargetLoc, Goal, bFeint);
		if (!bFeint && Arch->bUsesFeralPackRoar && Ctx.DistanceCm >= 230.f && Ctx.DistanceCm <= K.RingRadiusMaxCm + 60.f)
		{
			if (Director && Director->TryClaimWaitTaunt(AI->GetSquadId(), 4.5f))
			{
				Ctx.bPendingFeralRoar = true;
			}
		}
		// Rush in to the ring at the archetype's own chase speed, then prowl round it (no speed above the archetype's).
		const bool bClosingIn = Ctx.DistanceCm > RingNow + 250.f;
		const float Speed = (bFeint || bClosingIn) ? Arch->ChaseSpeed
			: (FVector::Dist2D(MyLoc, Goal) > 320.f ? Arch->WalkSpeed : Arch->WalkSpeed * K.OrbitSpeedScale);
		AI->MoveTowardLocation(Goal, 30.f, Speed);
		return YieldStatus;
	}
	Ctx.bOrbiting = false;

	AI->FaceActorSmoothly(Target, DeltaTime);
	const FVector TargetFwd2D = Target->GetActorForwardVector().GetSafeNormal2D();
	const FVector TargetRight2D = FVector::CrossProduct(FVector::UpVector, TargetFwd2D).GetSafeNormal2D();

	FVector Goal;
	if (Ctx.SlotIndex != INDEX_NONE)
	{
		Goal = Ctx.SlotLocation;
	}
	else
	{
		Goal = TargetLoc + ToSelf2D * Arch->PreferredSpacingMinCm;
	}
	Goal.Z = MyLoc.Z;

	// True wide-arc flanking ONLY for archetypes opted into wide peripheral orbits (Rival Skirmisher — OFF for goblin packs
	// so 8 goblins don't orbit into walls/off-NavMesh and stall).
	const bool bSkirmisherFlankArc = Arch->bUseWideFlankOrbit
		&& Ctx.LivingOtherAllies > 0
		&& !IsTargetOpen(Ctx)
		&& Ctx.AngleOffTargetViewDeg < 68.f;

	if (bSkirmisherFlankArc && !ToSelf2D.IsNearlyZero())
	{
		const float CurSignedDeg = FMath::RadiansToDegrees(FMath::Atan2(
			FVector::DotProduct(TargetRight2D, ToSelf2D),
			FVector::DotProduct(TargetFwd2D, ToSelf2D)));
		float OrbitSign = Ctx.ApproachArcSign;
		if (Ctx.SlotIndex != INDEX_NONE)
		{
			const FVector SlotDir = (Ctx.SlotLocation - TargetLoc).GetSafeNormal2D();
			const float SlotRightDot = FVector::DotProduct(TargetRight2D, SlotDir);
			if (FMath::Abs(SlotRightDot) > 0.15f)
			{
				OrbitSign = (SlotRightDot >= 0.f) ? 1.f : -1.f;
			}
		}
		else if (FMath::Abs(CurSignedDeg) > 12.f)
		{
			OrbitSign = (CurSignedDeg >= 0.f) ? 1.f : -1.f;
		}
		const float NextAngleDeg = OrbitSign * FMath::Clamp(FMath::Abs(CurSignedDeg) + 58.f, 75.f, 138.f);
		const FVector OrbitDir = TargetFwd2D.RotateAngleAxis(NextAngleDeg, FVector::UpVector);
		const float OrbitRadiusCm = FMath::Clamp(Ctx.DistanceCm, 270.f, 360.f);
		Goal = TargetLoc + OrbitDir * OrbitRadiusCm;
		Goal.Z = MyLoc.Z;
		AI->MoveTowardLocation(Goal, 30.f, Arch->ChaseSpeed);
		return YieldStatus;
	}

	// Ready to strike from a Front/Flank slot: step in along the slot's bearing to just inside melee reach.
	// Once close enough (waiting on the Director's K=2 token cap) or prowling on the Wait ring, keep feet continuously
	// circling tangentially relative to MyLoc so waiting goblins NEVER stop and drop into static A_Goblin_Idle!
	const bool bStrikeSlot = Ctx.SlotIndex != INDEX_NONE && (Ctx.SlotKind == EAshenSlotKind::Front || Ctx.SlotKind == EAshenSlotKind::Flank);
	bool bActiveProwl = false;
	if (bStrikeSlot && Ctx.AttackCooldownRemaining <= 0.f && Ctx.bSameElevation)
	{
		const float StrikeRadius = FMath::Max(105.f, MeleeReachCm(Arch) - 18.f);
		const FVector Bearing = (Ctx.SlotLocation - TargetLoc).GetSafeNormal2D();
		if (Arch->bCanUseFrontSlotsAsFallback && !ToSelf2D.IsNearlyZero() && FMath::Abs(Ctx.DistanceCm - StrikeRadius) <= 95.f)
		{
			// Already in strike range waiting for a token: stalk tangentially around the player instead of freezing!
			const FVector Tangent = FVector::CrossProduct(FVector::UpVector, ToSelf2D).GetSafeNormal2D();
			Goal = TargetLoc + ToSelf2D * StrikeRadius + Tangent * (Ctx.StrafeSign * 140.f);
			Goal.Z = MyLoc.Z;
			bActiveProwl = true;
		}
		else
		{
			Goal = TargetLoc + Bearing * StrikeRadius;
			Goal.Z = MyLoc.Z;
		}
	}
	else if (Arch->bCanUseFrontSlotsAsFallback && Ctx.SlotKind == EAshenSlotKind::Wait && !ToSelf2D.IsNearlyZero())
	{
		// Wait-ring pack swarmers continuously circle around the player at ~245 cm (relative to MyLoc, never a static stop point!)
		// and occasionally trigger a brief non-attack feral snarl/taunt so the pack looks alive & threatening without adding damage.
		const FVector Tangent = FVector::CrossProduct(FVector::UpVector, ToSelf2D).GetSafeNormal2D();
		Goal = TargetLoc + ToSelf2D * 245.f + Tangent * (Ctx.StrafeSign * 150.f);
		Goal.Z = MyLoc.Z;
		bActiveProwl = true;

		if (Arch->bUsesFeralPackRoar && Ctx.DistanceCm >= 230.f && Ctx.DistanceCm <= 440.f)
		{
			if (UAshenCombatDirectorSubsystem* Director = AI->GetDirector())
			{
				if (Director->TryClaimWaitTaunt(AI->GetSquadId(), 4.5f))
				{
					Ctx.bPendingFeralRoar = true;
				}
			}
		}
	}
	// Readable footwork: once settled on the slot, continuously side-step tangentially around Target.
	else if (FVector::Dist2D(MyLoc, Goal) < 90.f && !ToSelf2D.IsNearlyZero())
	{
		const FVector Tangent = FVector::CrossProduct(FVector::UpVector, ToSelf2D).GetSafeNormal2D();
		Goal = TargetLoc + ToSelf2D * FMath::Clamp(Ctx.DistanceCm, Arch->PreferredSpacingMinCm, Arch->PreferredSpacingMaxCm)
			+ Tangent * (Ctx.StrafeSign * 135.f);
		Goal.Z = MyLoc.Z;
		bActiveProwl = true;
	}

	// Variable curved approach (prevents robotic straight-line marching toward the player from mid/long range)
	if (!bActiveProwl && Ctx.DistanceCm > MeleeReachCm(Arch) + 45.f && !ToSelf2D.IsNearlyZero())
	{
		const FVector Tangent = FVector::CrossProduct(FVector::UpVector, ToSelf2D).GetSafeNormal2D();
		const float CurveCm = FMath::Clamp((Ctx.DistanceCm - MeleeReachCm(Arch)) * 0.42f, 45.f, 145.f);
		Goal += Tangent * (Ctx.ApproachArcSign * CurveCm);
	}

	const float DistToGoal = FVector::Dist2D(MyLoc, Goal);
	const float ChaseThresh = Arch->bCanUseFrontSlotsAsFallback ? 150.f : 240.f;
	// Active tangential prowling explicitly uses WalkSpeed so waiting goblins stalk smoothly instead of flickering between walk & sprint!
	const float Speed = bActiveProwl
		? Arch->WalkSpeed
		: ((DistToGoal > ChaseThresh || Ctx.bPeeling) ? Arch->ChaseSpeed : Arch->WalkSpeed);
	AI->MoveTowardLocation(Goal, 35.f, Speed);
	return YieldStatus;
}

// --- MeleeAttack --------------------------------------------------------------------------------------------------

EStateTreeRunStatus FAshenST_MeleeAttack::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	AAshenAIController* AI = GetAI(Context);
	if (!AI || !AshenAIBrain::CanMeleeAttack(AI))
	{
		return EStateTreeRunStatus::Failed;
	}
	FInstanceDataType& Inst = Context.GetInstanceData(*this);
	Inst = FInstanceDataType();

	FAshenAICombatContext& Ctx = AI->GetCombatContext();
	FAshenAIBrainTelemetry& Telemetry = AI->GetBrainTelemetry();
	UAshenCombatComponent* Combat = AI->GetEnemyCombat();
	AAshenCharacter* Target = Ctx.Target.Get();

	const FAshenArchetypeAttack* Atk = PickAttack(AI, false, EAshenAttackVector::None);
	const EAshenAttackVector Vector = Atk ? AshenAIBrain::AttackTagToVector(Atk->AttackTag) : EAshenAttackVector::None;
	if (!Atk || Vector == EAshenAttackVector::None || !Combat || !Target)
	{
		return EStateTreeRunStatus::Failed;
	}

	// Director token (Windup -> Active). Denied: short retry delay; footwork continues meanwhile. Never bypasses K.
	EAshenTokenDenial Denial = EAshenTokenDenial::None;
	if (!AI->RequestAttackToken(Atk->TokenKind, Denial))
	{
		Ctx.AttackCooldownRemaining = FMath::Max(Ctx.AttackCooldownRemaining, AI->GetAIRng().FRandRange(0.15f, 0.30f));
		return EStateTreeRunStatus::Failed;
	}

	Ctx.ActiveTask = EAshenAIBrainTask::MeleeAttack;
	AI->HaltMovement();
	Combat->CombatTargetActor = Target;
	ApplyOffScreenTellIfNeeded(AI);

	const FAshenEffectiveTemperament& T = Ctx.Temperament;
	for (int32 Link = 1; Link < T.MaxComboLength && RollChance(AI, T.ComboContinueChance); ++Link)
	{
		Inst.RemainingComboHits++;
	}
	Inst.bFeintPlanned = !Ctx.bFeintedLastAttack && !Atk->bIsGapCloser && RollChance(AI, T.FeintChance);
	Ctx.bFeintedLastAttack = false;
	if (Ctx.bPendingBlockCounter)
	{
		Telemetry.BlockCounters++;
	}
	Ctx.bPendingBlockCounter = false;
	Ctx.bPendingComboBreaker = false;
	Ctx.bPendingPostAttackGuard = false;

	Combat->RequestAttackVector(Vector);
	if (Combat->GetPhase() != EAshenCombatPhase::Windup)
	{
		AI->ReleaseHeldToken(true);
		Ctx.AttackCooldownRemaining = FMath::Max(Ctx.AttackCooldownRemaining, 0.3f);
		return EStateTreeRunStatus::Failed;
	}

	Inst.CurrentVector = Vector;
	Inst.LastPhase = static_cast<uint8>(EAshenCombatPhase::Windup);
	Ctx.LastAttackVector = static_cast<uint8>(Vector);
	Ctx.bWantsGapCloser = false;
	Telemetry.MeleeAttacksStarted++;
	if (Ctx.bEngaged)
	{
		++Ctx.EngageStrikes;  // pack skirmish: pull back after the budget so a circler swaps in
	}
	if (Atk->bIsGapCloser)
	{
		Telemetry.GapCloserAttacksStarted++;
		Ctx.GapCloserCooldownRemaining = FMath::Max(4.2f, Atk->CooldownSec);
		if (UAshenCombatDirectorSubsystem* Director = AI->GetDirector())
		{
			Director->RecordSquadGapCloser(AI->GetSquadId());
		}
		if (Vector == EAshenAttackVector::DashAttack)
		{
			TryEmitSquadBark(AI, EAshenSquadEventKind::GapCloser);
		}
	}
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FAshenST_MeleeAttack::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	AAshenAIController* AI = GetAI(Context);
	if (!AI || AshenAIBrain::IsIncapacitated(AI))
	{
		return EStateTreeRunStatus::Failed; // ExitState releases the token (interrupt)
	}
	FInstanceDataType& Inst = Context.GetInstanceData(*this);
	FAshenAICombatContext& Ctx = AI->GetCombatContext();
	UAshenCombatComponent* Combat = AI->GetEnemyCombat();
	const UAshenEnemyArchetype* Arch = AI->GetArchetype();
	AAshenCharacter* Target = Ctx.Target.Get();
	if (!Combat || !Arch || !Target)
	{
		return EStateTreeRunStatus::Failed;
	}
	Inst.Elapsed += DeltaTime;
	const EAshenCombatPhase Phase = Combat->GetPhase();
	const EAshenCombatPhase LastPhase = static_cast<EAshenCombatPhase>(Inst.LastPhase);
	Inst.LastPhase = static_cast<uint8>(Phase);
	const bool bMustFleeOrRegroup = AshenAIBrain::ShouldFleeOrRegroup(AI);

	// Panic interrupt on morale break or arm-sever disarm: never throw feint follow-ups or linger in windup/recovery
	// when the pack just broke in terror (still respects already-flashed parry tells & Active frames!).
	if (bMustFleeOrRegroup)
	{
		if (Inst.FeintFollowupTimer > 0.f)
		{
			Inst.FeintFollowupTimer = 0.f;
			return EStateTreeRunStatus::Succeeded;
		}
		if (Phase == EAshenCombatPhase::Windup && !Combat->IsInParryableTell())
		{
			Combat->RequestFeint();
			return EStateTreeRunStatus::Succeeded;
		}
		if (Phase == EAshenCombatPhase::Recovery)
		{
			AI->ReleaseHeldToken(false);
			FinishAttackCycle(AI);
			return EStateTreeRunStatus::Succeeded;
		}
	}

	// Track the target except during Active follow-through, so sidesteps stay honest. Pack skirmishers snap on only in the
	// windup (the tell must point at the target) and drift loose again in recovery.
	if (IsPackSkirmishing(AI, Arch))
	{
		if (Phase == EAshenCombatPhase::Windup)
		{
			AI->FaceActorSmoothly(Target, DeltaTime, 16.f);
		}
		else if (Phase == EAshenCombatPhase::Recovery)
		{
			AI->FaceTargetLoosely(Target, DeltaTime, Arch->PackSkirmish);
		}
	}
	else if (Phase != EAshenCombatPhase::Active)
	{
		AI->FaceActorSmoothly(Target, DeltaTime);
	}

	// Feint follow-up strike after the readable cancel (token still held: the cancelled swing never reached Recovery).
	if (Inst.FeintFollowupTimer > 0.f)
	{
		Inst.FeintFollowupTimer -= DeltaTime;
		if (Inst.FeintFollowupTimer <= 0.f)
		{
			// Keep the follow-up within the already-granted token pool (never upgrade a Light token to Heavy without a Heavy token).
			const FAshenArchetypeAttack* Next = PickAttack(AI, true, Inst.CurrentVector, /*bRequireHeldTokenKind=*/true);
			const EAshenAttackVector NextVec = Next ? AshenAIBrain::AttackTagToVector(Next->AttackTag)
				: (Inst.CurrentVector == EAshenAttackVector::SlashRight ? EAshenAttackVector::SlashLeft : EAshenAttackVector::SlashRight);
			ApplyOffScreenTellIfNeeded(AI);
			Combat->RequestAttackVector(NextVec);
			Inst.CurrentVector = NextVec;
			Ctx.LastAttackVector = static_cast<uint8>(NextVec);
			Inst.LastPhase = static_cast<uint8>(Combat->GetPhase());
		}
		return EStateTreeRunStatus::Running;
	}

	// Readable feint: always BEFORE the parry tell, so the tell keeps meaning "committed".
	if (Inst.bFeintPlanned && Phase == EAshenCombatPhase::Windup)
	{
		const float TellLead = Combat->GetTellLeadSeconds();
		const bool bAtFeintPoint = (TellLead > 0.f)
			? (Combat->GetWindupRemaining() <= TellLead + 0.06f && !Combat->IsInParryableTell())
			: (Combat->GetPhaseAlpha() >= Arch->FeintWindupFraction);
		if (bAtFeintPoint)
		{
			Inst.bFeintPlanned = false;
			if (Combat->RequestFeint())
			{
				Ctx.bFeintedLastAttack = true;
				AI->GetBrainTelemetry().FeintsStarted++;
				Inst.FeintFollowupTimer = 0.14f;
				return EStateTreeRunStatus::Running;
			}
		}
	}

	// Tokens are held Windup -> Active only: release on entering Recovery so K is not wasted on finished swings.
	if (Phase == EAshenCombatPhase::Recovery && LastPhase != EAshenCombatPhase::Recovery)
	{
		AI->ReleaseHeldToken(false);
	}

	// Combo continuation needs a fresh token (never bypasses K/H/S); otherwise the chain ends.
	if (!bMustFleeOrRegroup && Inst.RemainingComboHits > 0 && Phase == EAshenCombatPhase::Recovery && Ctx.HeldTokenHandle == 0
		&& Combat->GetQueuedAttack() == EAshenAttackVector::None && Ctx.DistanceCm <= MeleeReachCm(Arch) + 45.f)
	{
		const FAshenArchetypeAttack* Next = PickAttack(AI, true, Inst.CurrentVector);
		EAshenTokenDenial Denial = EAshenTokenDenial::None;
		if (Next && AI->RequestAttackToken(Next->TokenKind, Denial))
		{
			const EAshenAttackVector NextVec = AshenAIBrain::AttackTagToVector(Next->AttackTag);
			Inst.RemainingComboHits--;
			ApplyOffScreenTellIfNeeded(AI);
			Combat->RequestAttackVector(NextVec);
			Inst.CurrentVector = NextVec;
			Ctx.LastAttackVector = static_cast<uint8>(NextVec);
			AI->GetBrainTelemetry().ComboFollowupsQueued++;
		}
		else
		{
			Inst.RemainingComboHits = 0;
		}
	}

	if (Phase == EAshenCombatPhase::Idle && Combat->GetQueuedAttack() == EAshenAttackVector::None && Inst.Elapsed > 0.05f)
	{
		AI->ReleaseHeldToken(false);
		FinishAttackCycle(AI);
		return EStateTreeRunStatus::Succeeded;
	}
	if (Inst.Elapsed > 6.0f)
	{
		return EStateTreeRunStatus::Failed; // safety net; ExitState releases
	}
	return EStateTreeRunStatus::Running;
}

void FAshenST_MeleeAttack::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	AAshenAIController* AI = GetAI(Context);
	if (!AI)
	{
		return;
	}
	FAshenAICombatContext& Ctx = AI->GetCombatContext();
	if (AI->ReleaseHeldToken(true))
	{
		// Interrupted mid-swing (stagger / death / cancel): do not immediately re-swing.
		Ctx.AttackCooldownRemaining = FMath::Max(Ctx.AttackCooldownRemaining, Ctx.Temperament.AttackCooldownMinSec);
	}
}

// --- ReactiveGuard ------------------------------------------------------------------------------------------------

EStateTreeRunStatus FAshenST_ReactiveGuard::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	AAshenAIController* AI = GetAI(Context);
	if (!AI || !AshenAIBrain::ShouldGuard(AI))
	{
		return EStateTreeRunStatus::Failed;
	}
	FAshenAICombatContext& Ctx = AI->GetCombatContext();
	UAshenCombatComponent* Combat = AI->GetEnemyCombat();
	const bool bReactive = Ctx.bPerceivedTargetWindup && Ctx.bReactiveGuardRolled;
	Ctx.bReactiveGuardRolled = false;
	Ctx.bPendingPostAttackGuard = false;
	Ctx.bPendingBlockCounter = false;
	Ctx.ActiveTask = EAshenAIBrainTask::ReactiveGuard;

	AI->HaltMovement();
	Combat->StartBlock();
	if (!Combat->IsBlocking())
	{
		return EStateTreeRunStatus::Failed;
	}
	if (bReactive)
	{
		AI->GetBrainTelemetry().ReactiveBlocks++;
	}
	Context.GetInstanceData(*this).HoldRemaining = Ctx.Temperament.BlockHoldSec * AI->GetAIRng().FRandRange(0.85f, 1.15f);
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FAshenST_ReactiveGuard::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	AAshenAIController* AI = GetAI(Context);
	if (!AI || AshenAIBrain::IsIncapacitated(AI))
	{
		return EStateTreeRunStatus::Failed;
	}
	FAshenAICombatContext& Ctx = AI->GetCombatContext();
	UAshenCombatComponent* Combat = AI->GetEnemyCombat();
	if (AshenAIBrain::ShouldFleeOrRegroup(AI))
	{
		if (Combat && Combat->IsBlocking())
		{
			Combat->StopBlock();
		}
		return EStateTreeRunStatus::Failed;
	}
	if (!Combat->IsBlocking())
	{
		return EStateTreeRunStatus::Succeeded; // guard broken / parried out of block
	}
	AI->FaceActorSmoothly(Ctx.Target.Get(), DeltaTime);

	FInstanceDataType& Inst = Context.GetInstanceData(*this);
	if (Ctx.bPendingBlockCounter)
	{
		Inst.HoldRemaining = FMath::Min(Inst.HoldRemaining, 0.14f); // capable duelists counter right off a blocked hit
	}
	Inst.HoldRemaining -= DeltaTime;
	if (Inst.HoldRemaining > 0.f)
	{
		return EStateTreeRunStatus::Running;
	}

	Combat->StopBlock();
	if (Ctx.bPendingBlockCounter && Ctx.DistanceCm <= MeleeReachCm(AI->GetArchetype()) + 30.f)
	{
		Ctx.AttackCooldownRemaining = 0.f; // CanMeleeAttack also accepts bPendingBlockCounter; token still required
	}
	else
	{
		Ctx.bPendingBlockCounter = false;
	}
	return EStateTreeRunStatus::Succeeded;
}

void FAshenST_ReactiveGuard::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	if (AAshenAIController* AI = GetAI(Context))
	{
		if (UAshenCombatComponent* Combat = AI->GetEnemyCombat())
		{
			if (Combat->IsBlocking())
			{
				Combat->StopBlock();
			}
		}
	}
}

// --- RangedCast ---------------------------------------------------------------------------------------------------

EStateTreeRunStatus FAshenST_RangedCast::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	AAshenAIController* AI = GetAI(Context);
	if (!AI || !AshenAIBrain::IsRangedCasterWithTarget(AI))
	{
		return EStateTreeRunStatus::Failed;
	}
	FInstanceDataType& Inst = Context.GetInstanceData(*this);
	Inst = FInstanceDataType();
	Inst.YieldTimer = 0.3f;
	AI->GetCombatContext().ActiveTask = EAshenAIBrainTask::RangedCast;
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FAshenST_RangedCast::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	AAshenAIController* AI = GetAI(Context);
	if (!AI || AshenAIBrain::IsIncapacitated(AI))
	{
		return EStateTreeRunStatus::Failed;
	}
	FInstanceDataType& Inst = Context.GetInstanceData(*this);
	FAshenAICombatContext& Ctx = AI->GetCombatContext();
	FAshenAIBrainTelemetry& Telemetry = AI->GetBrainTelemetry();
	AAshenEnemyCharacter* Enemy = AI->GetEnemyPawn();
	UAshenCombatComponent* Combat = AI->GetEnemyCombat();
	const UAshenEnemyArchetype* Arch = AI->GetArchetype();
	AAshenCharacter* Target = Ctx.Target.Get();
	UAshenCombatDirectorSubsystem* Director = AI->GetDirector();
	if (!Enemy || !Combat || !Arch || !Target)
	{
		return EStateTreeRunStatus::Succeeded;
	}

	// Rushed check runs even while mid-cast so frontliners peel immediately when a player dives a casting mage.
	const bool bIsRushed = Ctx.DistanceCm < Arch->RushDistanceCm;
	if (bIsRushed && Ctx.RushEventCooldownRemaining <= 0.f && Director && !AI->GetSquadId().IsNone())
	{
		if (Director->PublishSquadEvent(AI->GetSquadId(), EAshenSquadEventKind::RushedBackliner, Enemy, Target, 1.6f))
		{
			Telemetry.RushedBacklinerEventsPublished++;
			TryEmitSquadBark(AI, EAshenSquadEventKind::RushedBackliner);
		}
		Ctx.RushEventCooldownRemaining = 1.0f;
	}

	if (Inst.bCasting)
	{
		AI->HaltMovement();
		if (UCharacterMovementComponent* Move = Enemy->GetCharacterMovement())
		{
			Move->StopMovementImmediately();
		}
		AI->FaceActorSmoothly(Target, DeltaTime, 10.f);
		Inst.CastElapsed += DeltaTime;
		if (!Enemy->IsCastingEmber() || Inst.CastElapsed > 3.2f)
		{
			AI->ReleaseHeldToken(false);
			Inst.bCasting = false;
			Ctx.RangedCastCooldownRemaining = AI->GetAIRng().FRandRange(Arch->RangedCastCooldownMinSec, Arch->RangedCastCooldownMaxSec);
			return EStateTreeRunStatus::Succeeded;
		}
		return EStateTreeRunStatus::Running;
	}

	if (AshenAIBrain::ShouldFleeOrRegroup(AI) || AshenAIBrain::ShouldGuard(AI))
	{
		return EStateTreeRunStatus::Succeeded;
	}
	Inst.YieldTimer -= DeltaTime;
	Inst.VantageRefreshTimer = FMath::Max(0.f, Inst.VantageRefreshTimer - DeltaTime);
	const EStateTreeRunStatus YieldStatus = (Inst.YieldTimer <= 0.f) ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;

	const FVector MyLoc = Enemy->GetActorLocation();
	const FVector TargetLoc = Target->GetActorLocation();
	AI->FaceActorSmoothly(Target, DeltaTime);

	// Rushed: kite toward the nearest Frontliner (RushedBackliner already published above).
	if (bIsRushed)
	{
		Inst.bHasVantageGoal = false;
		FVector RetreatDir = (MyLoc - TargetLoc).GetSafeNormal2D();
		if (const AAshenEnemyCharacter* Frontliner = FindNearestFrontliner(AI))
		{
			RetreatDir = (RetreatDir + (Frontliner->GetActorLocation() - MyLoc).GetSafeNormal2D() * 0.8f).GetSafeNormal2D();
		}
		AI->MoveTowardLocation(MyLoc + RetreatDir * 300.f, 20.f, Arch->ChaseSpeed);
		return YieldStatus;
	}

	// Periodic Pack Frenzy Rally (Goblin Shaman): buff >=2 nearby non-frenzied allies before lobbing cinderballs.
	if (Arch->bHasPackRallyBuff && Ctx.RallyCooldownRemaining <= 0.f && Ctx.RangedCastCooldownRemaining <= 0.f
		&& Combat->GetPhase() == EAshenCombatPhase::Idle && !bIsRushed
		&& Enemy->HasRallyableAlliesInRadius(Arch->RallyRadiusCm, 2))
	{
		// Support buff chant (does not attack the player): governed by RallyCooldownSec so Shamans can rally packs mid-brawl!
		AI->HaltMovement();
		if (UCharacterMovementComponent* Move = Enemy->GetCharacterMovement())
		{
			Move->StopMovementImmediately();
		}
		if (Enemy->TriggerRivalEmberCast(Target, 0.f, AshenGameplayTags::Skill_Goblin_ShamanRally))
		{
			Inst.bCasting = true;
			Inst.bHasVantageGoal = false;
			Inst.CastElapsed = 0.f;
			Ctx.RallyCooldownRemaining = Arch->RallyCooldownSec;
			Telemetry.PackRalliesCast++;
			return EStateTreeRunStatus::Running;
		}
	}

	// Evaluate spell kit clearance against living allies (systemic friendly-fire discipline + future multi-spell selection).
	TArray<FVector> LivingAllies;
	GatherLivingAllyLocations(AI, LivingAllies);

	bool bSpellBlockedByAlly = false;
	const FAshenArchetypeAttack* SelectedSpell = AshenAIBrain::PickClearRangedSpell(
		Arch, Ctx.DistanceCm, Ctx.bHasLineOfSight, MyLoc, TargetLoc, LivingAllies, bSpellBlockedByAlly);

	// Cast at Ranged distance when a clear spell is available (Special token, held for the cast).
	const bool bInBand = Ctx.DistanceCm >= Arch->RangedCastMinCm && Ctx.DistanceCm <= Arch->RangedCastMaxCm;
	if (Ctx.RangedCastCooldownRemaining <= 0.f && bInBand
		&& FMath::Abs(Ctx.HeightDeltaCm) <= 220.f && Combat->GetPhase() == EAshenCombatPhase::Idle)
	{
		if (SelectedSpell)
		{
			EAshenTokenDenial Denial = EAshenTokenDenial::None;
			if (AI->RequestAttackToken(SelectedSpell->TokenKind, Denial))
			{
				AI->HaltMovement();
				if (UCharacterMovementComponent* Move = Enemy->GetCharacterMovement())
				{
					Move->StopMovementImmediately();
				}
				const float ExtraWindup = (Ctx.bOffScreen && Director) ? Director->GetTuning().OffScreenExtraWindupSec : 0.f;
				if (Enemy->TriggerRivalEmberCast(Target, ExtraWindup, SelectedSpell->AttackTag))
				{
					if (Ctx.bOffScreen)
					{
						Target->ClientNotifyOffScreenThreat(Enemy->GetActorLocation(), 0.85f + ExtraWindup);
						Telemetry.OffScreenAttacksStarted++;
						Telemetry.LastOffScreenExtraWindupSec = ExtraWindup;
					}
					Inst.bCasting = true;
					Inst.bHasVantageGoal = false;
					Inst.CastElapsed = 0.f;
					Telemetry.RangedCastsStarted++;
					return EStateTreeRunStatus::Running;
				}
				AI->ReleaseHeldToken(true);
			}
			Ctx.RangedCastCooldownRemaining = 0.25f; // retry soon (token denied or cast refused)
		}
		else if (bSpellBlockedByAlly)
		{
			// Disciplined caster holds AoE fire instead of blowing up the Frontliner; briefly throttle re-check and seek sightline.
			Telemetry.RangedCastsHeldForFriendlyFire++;
			Ctx.RangedCastCooldownRemaining = 0.35f;
		}
	}

	// Active sightline-seeking: if geometry or an ally blocks our spell lane, reposition laterally for an open sightline.
	const bool bNeedsBetterSightline = !Ctx.bHasLineOfSight || (bSpellBlockedByAlly && !SelectedSpell);
	if (bNeedsBetterSightline)
	{
		if (!Inst.bHasVantageGoal || Inst.VantageRefreshTimer <= 0.f || FVector::Dist2D(MyLoc, Inst.VantageGoal) < 75.f)
		{
			// Seek a vantage that unlocks the most accessible in-range spell (e.g., FireBolt's corridor even when Fireball splash is blocked).
			float CorridorCm = TNumericLimits<float>::Max();
			float SplashCm = TNumericLimits<float>::Max();
			for (const FAshenArchetypeAttack& Atk : Arch->Attacks)
			{
				if (AshenAIBrain::AttackTagToVector(Atk.AttackTag) == EAshenAttackVector::None && Atk.SelectionWeight > 0.f)
				{
					CorridorCm = FMath::Min(CorridorCm, Atk.ProjectileCorridorRadiusCm);
					SplashCm = FMath::Min(SplashCm, Atk.FriendlyFireSplashRadiusCm);
				}
			}
			if (CorridorCm >= TNumericLimits<float>::Max() * 0.5f) { CorridorCm = 75.f; }
			if (SplashCm >= TNumericLimits<float>::Max() * 0.5f) { SplashCm = 0.f; }
			const float DesiredRange = FMath::Clamp(Ctx.DistanceCm, Arch->RangedCastMinCm + 120.f, Arch->RangedCastMaxCm - 150.f);
			FVector NewVantage = FVector::ZeroVector;
			if (FindBestSightlineVantage(AI, MyLoc, TargetLoc, LivingAllies, DesiredRange, CorridorCm, SplashCm, NewVantage))
			{
				Inst.VantageGoal = NewVantage;
				Inst.bHasVantageGoal = true;
				Inst.VantageRefreshTimer = 0.55f;
				Telemetry.RangedSightlineRepositions++;
			}
		}
		if (Inst.bHasVantageGoal)
		{
			const float Speed = FVector::Dist2D(MyLoc, Inst.VantageGoal) > 260.f ? Arch->ChaseSpeed : Arch->WalkSpeed;
			AI->MoveTowardLocation(Inst.VantageGoal, 45.f, Speed);
			return YieldStatus;
		}
	}
	else
	{
		Inst.bHasVantageGoal = false;
	}

	// Hold the Ranged ring slot with a clear lane.
	FVector Goal = (Ctx.SlotIndex != INDEX_NONE)
		? Ctx.SlotLocation
		: TargetLoc + (MyLoc - TargetLoc).GetSafeNormal2D() * (0.5f * (Arch->RangedCastMinCm + Arch->RangedCastMaxCm));
	Goal.Z = MyLoc.Z;
	const float Speed = FVector::Dist2D(MyLoc, Goal) > 300.f ? Arch->ChaseSpeed : Arch->WalkSpeed;
	AI->MoveTowardLocation(Goal, 50.f, Speed);
	return YieldStatus;
}

void FAshenST_RangedCast::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	if (AAshenAIController* AI = GetAI(Context))
	{
		AI->ReleaseHeldToken(true);
	}
}
