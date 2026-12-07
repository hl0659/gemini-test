// Copyright Ashen Spire. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Components/SceneComponent.h"
#include "UObject/StrongObjectPtr.h"
#include "AshenCombatDirectorSubsystem.h"
#include "AshenEnemyArchetype.h"
#include "AshenGameplayTags.h"

namespace
{
	AActor* SpawnPositionedTestActor(UWorld* World, const FVector& Location, const FRotator& Rotation)
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AActor* Actor = World->SpawnActor<AActor>(AActor::StaticClass(), Location, Rotation, SpawnParams);
		if (Actor && !Actor->GetRootComponent())
		{
			USceneComponent* Root = NewObject<USceneComponent>(Actor, TEXT("Root"));
			Actor->SetRootComponent(Root);
			Root->RegisterComponent();
			Actor->SetActorLocationAndRotation(Location, Rotation);
		}
		return Actor;
	}

	UAshenEnemyArchetype* MakeTestArchetype(
		UObject* Outer,
		const FName Name,
		const FGameplayTag& RoleTag,
		EAshenSlotKind PreferredSlot,
		EAshenTokenKind PrimaryToken,
		const FGameplayTag& AttackTag,
		float SpacingMin,
		float SpacingMax)
	{
		UAshenEnemyArchetype* Arch = NewObject<UAshenEnemyArchetype>(Outer, Name);
		Arch->RoleTag = RoleTag;
		Arch->PreferredSlot = PreferredSlot;
		Arch->PreferredSpacingMinCm = SpacingMin;
		Arch->PreferredSpacingMaxCm = SpacingMax;
		Arch->ReactionDelayMinSec = 0.20f;
		Arch->ReactionDelayMaxSec = 0.35f;
		Arch->Courage = 0.8f;

		FAshenArchetypeAttack Atk;
		Atk.AttackTag = AttackTag;
		Atk.TokenKind = PrimaryToken;
		Atk.RangeMinCm = 60.f;
		Atk.RangeMaxCm = SpacingMax + 40.f;
		Atk.ConeHalfAngleDeg = 45.f;
		Atk.CooldownSec = 1.0f;
		Arch->Attacks.Add(Atk);
		return Arch;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenDirectorArchetypeValidationTest,
	"AshenCombat.Director.ArchetypeValidation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAshenDirectorArchetypeValidationTest::RunTest(const FString& Parameters)
{
	FString Err;

	// 1. Valid Frontliner / Skirmisher / Ranged / Support archetypes must pass.
	UAshenEnemyArchetype* Front = MakeTestArchetype(GetTransientPackage(), TEXT("TestFrontliner"),
		AshenGameplayTags::AI_Role_Frontliner, EAshenSlotKind::Front, EAshenTokenKind::Heavy,
		AshenGameplayTags::Combat_Attack_Overhead, 120.f, 220.f);
	TestTrue(TEXT("Valid Frontliner archetype passes Validate()"), Front->Validate(Err));

	UAshenEnemyArchetype* Skirm = MakeTestArchetype(GetTransientPackage(), TEXT("TestSkirmisher"),
		AshenGameplayTags::AI_Role_Skirmisher, EAshenSlotKind::Flank, EAshenTokenKind::Light,
		AshenGameplayTags::Combat_Attack_SlashLeft, 150.f, 250.f);
	TestTrue(TEXT("Valid Skirmisher archetype passes Validate()"), Skirm->Validate(Err));

	UAshenEnemyArchetype* Ranged = MakeTestArchetype(GetTransientPackage(), TEXT("TestRanged"),
		AshenGameplayTags::AI_Role_Ranged, EAshenSlotKind::Ranged, EAshenTokenKind::Special,
		AshenGameplayTags::Skill_Elementalist_Fireball, 700.f, 1200.f);
	TestTrue(TEXT("Valid Ranged archetype passes Validate()"), Ranged->Validate(Err));

	UAshenEnemyArchetype* Support = MakeTestArchetype(GetTransientPackage(), TEXT("TestSupport"),
		AshenGameplayTags::AI_Role_Support, EAshenSlotKind::Ranged, EAshenTokenKind::Special,
		AshenGameplayTags::Skill_Combo_FrostAura, 700.f, 1200.f);
	TestTrue(TEXT("Valid Support archetype passes Validate()"), Support->Validate(Err));

	// 2. Fail-closed checks on bad data.
	Front->ReactionDelayMinSec = 0.05f;
	TestFalse(TEXT("ReactionDelayMinSec < 0.15 s fails Validate()"), Front->Validate(Err));
	Front->ReactionDelayMinSec = 0.20f;

	Front->RoleTag = AshenGameplayTags::Combat_Attack_SlashLeft;
	TestFalse(TEXT("Non-AI.Role tag fails Validate()"), Front->Validate(Err));
	Front->RoleTag = AshenGameplayTags::AI_Role_Frontliner;

	Front->PreferredSpacingMaxCm = 100.f;
	TestFalse(TEXT("Inverted spacing range fails Validate()"), Front->Validate(Err));
	Front->PreferredSpacingMaxCm = 220.f;

	Front->Attacks.Empty();
	TestFalse(TEXT("Empty Attacks array fails Validate()"), Front->Validate(Err));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenDirectorTwelveEnemySoak120sTest,
	"AshenCombat.Director.TwelveEnemySoak120s",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAshenDirectorTwelveEnemySoak120sTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	WorldWrapper.CreateTestWorld(EWorldType::Game);
	UWorld* World = WorldWrapper.GetTestWorld();
	TestNotNull(TEXT("Test world created"), World);
	if (!World)
	{
		return false;
	}
	WorldWrapper.BeginPlayInTestWorld();

	UAshenCombatDirectorSubsystem* Director = World->GetSubsystem<UAshenCombatDirectorSubsystem>();
	TestNotNull(TEXT("UAshenCombatDirectorSubsystem created for Game world"), Director);
	if (!Director)
	{
		return false;
	}

	FAshenDirectorTuning Tuning;
	Tuning.MaxConcurrentAttackers_K = 2;
	Tuning.MaxConcurrentHeavy_H = 1;
	Tuning.MaxConcurrentSpecial_S = 1;
	Tuning.MinAttackStartGapSec = 0.35f;
	Tuning.MaxTokenLeaseSec = 3.0f;
	Tuning.SlotLeaseTimeoutSec = 3.0f;
	Director->SetTuning(Tuning);

	// Register Goblin Pack (PerTargetPool) and Rival Climber Squad (SquadBudget)
	const FName GoblinSquadId(TEXT("GoblinPack_Alpha"));
	const FName RivalSquadId(TEXT("RivalParty_Iron"));

	FAshenSquadConfig GoblinCfg;
	GoblinCfg.Policy = EAshenTokenPolicy::PerTargetPool;
	TestTrue(TEXT("Register GoblinPack squad"), Director->RegisterSquad(GoblinSquadId, GoblinCfg));

	FAshenSquadConfig RivalCfg;
	RivalCfg.Policy = EAshenTokenPolicy::SquadBudget;
	RivalCfg.MaxConcurrentAttackers = 1; // Strictly tighter than per-target K=2 across PlayerA+PlayerB so SquadBudget binds independently!
	RivalCfg.MaxConcurrentHeavy = 1;
	RivalCfg.MaxConcurrentSpecial = 1;
	TestTrue(TEXT("Register RivalParty squad"), Director->RegisterSquad(RivalSquadId, RivalCfg));

	// Two co-op player targets (independent rings)
	AActor* PlayerA = SpawnPositionedTestActor(World, FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator);
	AActor* PlayerB = SpawnPositionedTestActor(World, FVector(1600.f, 0.f, 100.f), FRotator(0.f, 180.f, 0.f));
	TestNotNull(TEXT("Spawn PlayerA target"), PlayerA);
	TestNotNull(TEXT("Spawn PlayerB target"), PlayerB);
	if (!PlayerA || !PlayerB)
	{
		return false;
	}

	// Build 4 role archetypes (strong-rooted so UE periodic GC during 120s soak cannot collect transient test DataAssets)
	TStrongObjectPtr<UAshenEnemyArchetype> ArchFront(MakeTestArchetype(World, TEXT("SoakFront"),
		AshenGameplayTags::AI_Role_Frontliner, EAshenSlotKind::Front, EAshenTokenKind::Heavy,
		AshenGameplayTags::Combat_Attack_Overhead, 130.f, 210.f));
	TStrongObjectPtr<UAshenEnemyArchetype> ArchSkirm(MakeTestArchetype(World, TEXT("SoakSkirm"),
		AshenGameplayTags::AI_Role_Skirmisher, EAshenSlotKind::Flank, EAshenTokenKind::Light,
		AshenGameplayTags::Combat_Attack_SlashLeft, 160.f, 240.f));
	TStrongObjectPtr<UAshenEnemyArchetype> ArchRanged(MakeTestArchetype(World, TEXT("SoakRanged"),
		AshenGameplayTags::AI_Role_Ranged, EAshenSlotKind::Ranged, EAshenTokenKind::Special,
		AshenGameplayTags::Skill_Elementalist_Fireball, 700.f, 1100.f));
	TStrongObjectPtr<UAshenEnemyArchetype> ArchSupport(MakeTestArchetype(World, TEXT("SoakSupport"),
		AshenGameplayTags::AI_Role_Support, EAshenSlotKind::Ranged, EAshenTokenKind::Special,
		AshenGameplayTags::Skill_Combo_FrostAura, 700.f, 1100.f));

	struct FSimAgent
	{
		AActor* Actor = nullptr;
		AActor* Target = nullptr;
		FName SquadId = NAME_None;
		EAshenTokenKind WantedKind = EAshenTokenKind::Light;
		bool bLeaksToken = false;
		bool bDestroyedMidRun = false;
		uint32 ActiveHandle = 0;
		double ReleaseAtTime = -1.0;
		double NextRequestTime = 0.0;
		double LastSlotSuccessTime = 0.0;
		int32 GrantsReceived = 0;
	};

	FRandomStream Rng(1337);
	TArray<FSimAgent> Agents;
	Agents.Reserve(12);

	// 9 Goblins (indices 0..8) + 3 Rivals (indices 9..11, split across PlayerA & PlayerB so SquadBudget=1 binds independently of K=2)
	for (int32 i = 0; i < 12; ++i)
	{
		const bool bIsRival = (i >= 9);
		AActor* AssignedTarget = (i < 6 || i == 9) ? PlayerA : PlayerB;
		const FName Squad = bIsRival ? RivalSquadId : GoblinSquadId;

		UAshenEnemyArchetype* Arch = ArchSkirm.Get();
		EAshenTokenKind Kind = EAshenTokenKind::Light;
		if (i % 4 == 0)
		{
			Arch = ArchFront.Get();
			Kind = EAshenTokenKind::Heavy;
		}
		else if (i % 4 == 1)
		{
			Arch = ArchSkirm.Get();
			Kind = EAshenTokenKind::Light;
		}
		else if (i % 4 == 2)
		{
			Arch = ArchRanged.Get();
			Kind = EAshenTokenKind::Special;
		}
		else
		{
			Arch = ArchSupport.Get();
			Kind = EAshenTokenKind::Light;
		}

		const FVector SpawnLoc = AssignedTarget->GetActorLocation()
			+ FVector(Rng.FRandRange(120.f, 350.f), Rng.FRandRange(-200.f, 200.f), 0.f);
		AActor* Enemy = SpawnPositionedTestActor(World, SpawnLoc, FRotator::ZeroRotator);
		TestNotNull(*FString::Printf(TEXT("Spawn soak enemy %d"), i), Enemy);
		if (!Enemy)
		{
			return false;
		}

		TestTrue(*FString::Printf(TEXT("Register soak enemy %d"), i), Director->RegisterAgent(Enemy, Arch, Squad));

		FSimAgent Sim;
		Sim.Actor = Enemy;
		Sim.Target = AssignedTarget;
		Sim.SquadId = Squad;
		Sim.WantedKind = Kind;
		Sim.bLeaksToken = (i == 2 || i == 7); // 2 deliberate leakers -> must auto-expire <= 3.0 s
		Sim.bDestroyedMidRun = (i == 5);      // 1 agent destroyed mid-run
		Sim.NextRequestTime = Rng.FRandRange(0.05f, 0.50f);
		Agents.Add(Sim);
	}

	constexpr float Dt = 0.05f;
	constexpr int32 TotalTicks = 2400; // 120.0 seconds
	bool bAnyInvariantFailed = false;

	for (int32 Tick = 0; Tick < TotalTicks; ++Tick)
	{
		WorldWrapper.TickTestWorld(Dt);
		const double Now = World->GetTimeSeconds();

		// Move and rotate both co-op player targets smoothly
		const float AngleA = static_cast<float>(Now) * 0.4f;
		PlayerA->SetActorLocationAndRotation(
			FVector(FMath::Cos(AngleA) * 200.f, FMath::Sin(AngleA) * 200.f, 100.f),
			FRotator(0.f, FMath::Fmod(static_cast<float>(Now) * 35.f, 360.f), 0.f));

		const float AngleB = static_cast<float>(Now) * 0.3f;
		PlayerB->SetActorLocationAndRotation(
			FVector(1600.f + FMath::Sin(AngleB) * 180.f, FMath::Cos(AngleB) * 180.f, 100.f),
			FRotator(0.f, FMath::Fmod(180.f - static_cast<float>(Now) * 28.f, 360.f), 0.f));

		// Destroy agent 5 mid-run while holding a token (if active) or immediately verify weak-ptr cleanup on next tick
		if (Tick == 900 && Agents[5].Actor)
		{
			const bool bHeldBeforeDestroy = (Agents[5].ActiveHandle != 0);
			const int32 ActiveBeforeDestroy = Director->GetActiveTokenCountForTarget(Agents[5].Target);
			Agents[5].Actor->Destroy();
			Agents[5].Actor = nullptr;
			WorldWrapper.TickTestWorld(Dt);
			if (bHeldBeforeDestroy)
			{
				TestTrue(TEXT("Destroyed agent's token lease reclaimed immediately (not waiting 3s)"),
					Director->GetActiveTokenCountForTarget(Agents[5].Target) < ActiveBeforeDestroy);
			}
		}

		// Periodically publish Rival squad synergy events (Peel + OpeningWindow)
		if (Tick % 120 == 40 && Agents[11].Actor)
		{
			Director->PublishSquadEvent(RivalSquadId, EAshenSquadEventKind::RushedBackliner, Agents[11].Actor, PlayerB, 1.5f);
		}
		if (Tick % 160 == 80 && Agents[9].Actor)
		{
			Director->PublishSquadEvent(RivalSquadId, EAshenSquadEventKind::TargetOpened, Agents[9].Actor, PlayerB, 1.2f);
		}

		for (int32 i = 0; i < Agents.Num(); ++i)
		{
			FSimAgent& Sim = Agents[i];
			if (!Sim.Actor)
			{
				continue;
			}

			// Agent 3 deliberately pauses slot renewal during ticks 1200..1270 (3.5 s) to exercise SlotLeaseTimeoutSec reclaim
			const bool bPauseSlotRenew = (i == 3 && Tick >= 1200 && Tick < 1270);
			if (!bPauseSlotRenew)
			{
				const int32 SlotIdx = Director->RequestSlot(Sim.Actor, Sim.Target);
				if (SlotIdx != INDEX_NONE)
				{
					Sim.LastSlotSuccessTime = Now;
					FVector SlotWorldLoc = FVector::ZeroVector;
					if (Director->GetSlotWorldLocation(Sim.Target, SlotIdx, SlotWorldLoc))
					{
						const FVector CurLoc = Sim.Actor->GetActorLocation();
						const FVector NextLoc = FMath::VInterpConstantTo(CurLoc, SlotWorldLoc, Dt, 420.f);
						Sim.Actor->SetActorLocation(NextLoc);
					}
				}
			}
			else
			{
				Sim.LastSlotSuccessTime = Now;
			}

			if ((Now - Sim.LastSlotSuccessTime) > 3.0)
			{
				AddError(FString::Printf(TEXT("Tick %d: Agent %d had no slot for > 3.0 s"), Tick, i));
				bAnyInvariantFailed = true;
			}

			// Release non-leaker tokens when their simulated Windup+Active completes
			if (Sim.ActiveHandle != 0)
			{
				if (!Sim.bLeaksToken && Now >= Sim.ReleaseAtTime)
				{
					Director->ReleaseToken(Sim.ActiveHandle);
					Sim.ActiveHandle = 0;
					Sim.NextRequestTime = Now + Rng.FRandRange(0.45f, 1.10f);
				}
				else if (Sim.bLeaksToken && Now >= Sim.ReleaseAtTime + 3.2)
				{
					// Leaker forgot to release; after expiry window, allow it to request again later
					Sim.ActiveHandle = 0;
					Sim.NextRequestTime = Now + 2.0;
				}
				continue;
			}

			if (Now >= Sim.NextRequestTime)
			{
				// Mix in explicit off-screen requests without tell (15%) to verify OffScreenNoTell denial
				const bool bHasTell = (Rng.FRand() >= 0.15f);
				const EAshenTokenKind ReqKind = (Rng.FRand() < 0.25f) ? EAshenTokenKind::Light : Sim.WantedKind;
				EAshenTokenDenial Denial = EAshenTokenDenial::None;
				const uint32 Handle = Director->RequestToken(Sim.Actor, Sim.Target, ReqKind, bHasTell, Denial);
				if (Handle != 0)
				{
					Sim.ActiveHandle = Handle;
					Sim.ReleaseAtTime = Now + Rng.FRandRange(0.65f, 1.35f);
					Sim.GrantsReceived++;
				}
				else
				{
					Sim.NextRequestTime = Now + Dt;
				}
			}
		}

		// Per-tick strict invariants
		const int32 ActiveA = Director->GetActiveTokenCountForTarget(PlayerA);
		const int32 ActiveB = Director->GetActiveTokenCountForTarget(PlayerB);
		const int32 HeavyA  = Director->GetActiveTokenCountForTargetByKind(PlayerA, EAshenTokenKind::Heavy);
		const int32 HeavyB  = Director->GetActiveTokenCountForTargetByKind(PlayerB, EAshenTokenKind::Heavy);
		const int32 SpecA   = Director->GetActiveTokenCountForTargetByKind(PlayerA, EAshenTokenKind::Special);
		const int32 SpecB   = Director->GetActiveTokenCountForTargetByKind(PlayerB, EAshenTokenKind::Special);
		const int32 ActiveRival = Director->GetActiveTokenCountForSquad(RivalSquadId);
		const double OldestAge = Director->GetOldestActiveLeaseAgeSec();

		if (ActiveA > Tuning.MaxConcurrentAttackers_K || ActiveB > Tuning.MaxConcurrentAttackers_K)
		{
			AddError(FString::Printf(TEXT("Tick %d: Concurrent attackers exceeded K=%d (A=%d B=%d)"),
				Tick, Tuning.MaxConcurrentAttackers_K, ActiveA, ActiveB));
			bAnyInvariantFailed = true;
			break;
		}
		if (HeavyA > Tuning.MaxConcurrentHeavy_H || HeavyB > Tuning.MaxConcurrentHeavy_H)
		{
			AddError(FString::Printf(TEXT("Tick %d: Heavy attackers exceeded H=%d (A=%d B=%d)"),
				Tick, Tuning.MaxConcurrentHeavy_H, HeavyA, HeavyB));
			bAnyInvariantFailed = true;
			break;
		}
		if (SpecA > Tuning.MaxConcurrentSpecial_S || SpecB > Tuning.MaxConcurrentSpecial_S)
		{
			AddError(FString::Printf(TEXT("Tick %d: Special attackers exceeded S=%d (A=%d B=%d)"),
				Tick, Tuning.MaxConcurrentSpecial_S, SpecA, SpecB));
			bAnyInvariantFailed = true;
			break;
		}
		if (ActiveRival > RivalCfg.MaxConcurrentAttackers)
		{
			AddError(FString::Printf(TEXT("Tick %d: Rival squad exceeded SquadBudget=%d (got %d)"),
				Tick, RivalCfg.MaxConcurrentAttackers, ActiveRival));
			bAnyInvariantFailed = true;
			break;
		}
		if (OldestAge > static_cast<double>(Tuning.MaxTokenLeaseSec) + static_cast<double>(Dt) + 0.005)
		{
			AddError(FString::Printf(TEXT("Tick %d: Active token lease stuck past 3.0 s (age=%.3f s)"), Tick, OldestAge));
			bAnyInvariantFailed = true;
			break;
		}
		if (Director->HasDuplicateSlotOccupants(PlayerA) || Director->HasDuplicateSlotOccupants(PlayerB))
		{
			AddError(FString::Printf(TEXT("Tick %d: Duplicate slot occupant detected"), Tick));
			bAnyInvariantFailed = true;
			break;
		}
	}

	if (bAnyInvariantFailed)
	{
		return false;
	}

	const FAshenDirectorStats& Stats = Director->GetStats();
	TestTrue(
		FString::Printf(TEXT("Min observed attack-start gap %.3f s >= %.2f s"), Stats.MinObservedStartGapSec, Tuning.MinAttackStartGapSec),
		Stats.MinObservedStartGapSec + 0.001 >= static_cast<double>(Tuning.MinAttackStartGapSec));
	TestTrue(
		FString::Printf(TEXT("Co-op multi-player rings independent: PeakTotalAcrossAllTargets=%d > K=%d"), Stats.PeakTotalAcrossAllTargets, Tuning.MaxConcurrentAttackers_K),
		Stats.PeakTotalAcrossAllTargets > Tuning.MaxConcurrentAttackers_K);
	TestTrue(
		FString::Printf(TEXT("Anti-vacuous grants (%d >= 100)"), Stats.TotalGrants),
		Stats.TotalGrants >= 100);
	TestTrue(
		FString::Printf(TEXT("Anti-vacuous denials (%d > 0)"), Stats.TotalDenials),
		Stats.TotalDenials > 0);
	TestTrue(
		FString::Printf(TEXT("Deliberate leakers auto-expired (%d >= 2)"), Stats.ExpiredTokenLeases),
		Stats.ExpiredTokenLeases >= 2);
	TestTrue(
		FString::Printf(TEXT("Stale slot leases auto-reclaimed (%d >= 1)"), Stats.ExpiredSlotLeases),
		Stats.ExpiredSlotLeases >= 1);
	TestTrue(
		FString::Printf(TEXT("Off-screen tax enforced (%d OffScreenNoTell denials > 0)"),
			Stats.DenialsByReason[static_cast<int32>(EAshenTokenDenial::OffScreenNoTell)]),
		Stats.DenialsByReason[static_cast<int32>(EAshenTokenDenial::OffScreenNoTell)] > 0);

	// Explicit regression check for Blocker 2 (priority OpeningWindow + older non-priority waiter must NOT livelock!)
	{
		AActor* LivelockTarget = SpawnPositionedTestActor(World, FVector(3200.f, 0.f, 100.f), FRotator::ZeroRotator);
		AActor* BlockerHolder1 = SpawnPositionedTestActor(World, FVector(3350.f, 0.f, 100.f), FRotator::ZeroRotator);
		AActor* BlockerHolder2 = SpawnPositionedTestActor(World, FVector(3350.f, 40.f, 100.f), FRotator::ZeroRotator);
		AActor* OldWaiter = SpawnPositionedTestActor(World, FVector(3350.f, -40.f, 100.f), FRotator::ZeroRotator);
		AActor* PrioritySkirm = SpawnPositionedTestActor(World, FVector(3360.f, 20.f, 100.f), FRotator::ZeroRotator);
		Director->RegisterAgent(BlockerHolder1, ArchFront.Get(), GoblinSquadId);
		Director->RegisterAgent(BlockerHolder2, ArchFront.Get(), GoblinSquadId);
		Director->RegisterAgent(OldWaiter, ArchFront.Get(), GoblinSquadId);
		Director->RegisterAgent(PrioritySkirm, ArchSkirm.Get(), RivalSquadId);

		// Drain RivalSquad active leases first by advancing past 3.0s
		for (int32 T = 0; T < 70; ++T) { WorldWrapper.TickTestWorld(Dt); }

		EAshenTokenDenial D = EAshenTokenDenial::None;
		const uint32 H1 = Director->RequestToken(BlockerHolder1, LivelockTarget, EAshenTokenKind::Light, true, D);
		for (int32 T = 0; T < 10; ++T) { WorldWrapper.TickTestWorld(Dt); }
		const uint32 H2 = Director->RequestToken(BlockerHolder2, LivelockTarget, EAshenTokenKind::Light, true, D);
		TestTrue(TEXT("Livelock setup: filled K=2 slots"), H1 != 0 && H2 != 0);

		// OldWaiter waits for 1.5 s while pool is full
		for (int32 T = 0; T < 30; ++T)
		{
			WorldWrapper.TickTestWorld(Dt);
			Director->RequestToken(OldWaiter, LivelockTarget, EAshenTokenKind::Light, true, D);
		}
		// Now publish TargetOpened for RivalSquad so PrioritySkirm has priority with only 0.1 s wait
		Director->PublishSquadEvent(RivalSquadId, EAshenSquadEventKind::TargetOpened, BlockerHolder1, LivelockTarget, 1.2f);
		WorldWrapper.TickTestWorld(Dt);
		Director->RequestToken(OldWaiter, LivelockTarget, EAshenTokenKind::Light, true, D);
		Director->RequestToken(PrioritySkirm, LivelockTarget, EAshenTokenKind::Light, true, D);

		// Free 1 slot (GapSinceLast is already >= 1.5 s >> 0.35 s): PrioritySkirm MUST win immediately (OldWaiter yields, PrioritySkirm does NOT yield!)
		Director->ReleaseToken(H1);
		WorldWrapper.TickTestWorld(Dt);
		const uint32 OldGrant = Director->RequestToken(OldWaiter, LivelockTarget, EAshenTokenKind::Light, true, D);
		TestEqual(TEXT("OldWaiter yields to PrioritySkirm during OpeningWindow"), OldGrant, 0u);
		const uint32 PrioGrant = Director->RequestToken(PrioritySkirm, LivelockTarget, EAshenTokenKind::Light, true, D);
		TestTrue(TEXT("PrioritySkirm granted immediately (zero mutual-yield livelock)"), PrioGrant != 0);
		Director->ReleaseToken(H2);
		Director->ReleaseToken(PrioGrant);
	}

	// Verify no surviving agent was permanently starved over the 120 s soak
	for (int32 i = 0; i < Agents.Num(); ++i)
	{
		if (Agents[i].Actor)
		{
			TestTrue(FString::Printf(TEXT("Surviving agent %d received >= 1 grant (got %d)"), i, Agents[i].GrantsReceived),
				Agents[i].GrantsReceived >= 1);
		}
	}

	UE_LOG(LogTemp, Display, TEXT("[DIRECTOR_SOAK_120S] Grants=%d Denials=%d ExpiredTokens=%d OffScreenDenials=%d MinGap=%.3fs PeakTotal=%d"),
		Stats.TotalGrants,
		Stats.TotalDenials,
		Stats.ExpiredTokenLeases,
		Stats.DenialsByReason[static_cast<int32>(EAshenTokenDenial::OffScreenNoTell)],
		Stats.MinObservedStartGapSec,
		Stats.PeakTotalAcrossAllTargets);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
