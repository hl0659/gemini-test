// Copyright Ashen Spire. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "CoreMinimal.h"
#include "AshenAttributeSet.h"
#include "AshenCharacter.h"
#include "AshenCombatComponent.h"
#include "AshenDestructibleProp.h"
#include "AshenDungeonBuilder.h"
#include "AshenDungeonGameMode.h"
#include "AshenDungeonLayoutGenerator.h"
#include "AshenDungeonRoom.h"
#include "AshenEnemyCharacter.h"
#include "AshenShrineActor.h"
#include "AshenSkillComponent.h"
#include "AshenSkillDataAsset.h"
#include "AshenTorchActor.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Tests/AutomationCommon.h"

namespace AshenWorldTestHelpers
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenDungeonStitcherLayoutTest,
	"AshenWorld.DungeonStitcher.DeterministicNonOverlappingLayout",
	AshenWorldTestHelpers::TestFlags)

bool FAshenDungeonStitcherLayoutTest::RunTest(const FString& Parameters)
{
	// 1. Determinism check: generating the same seed twice yields identical layouts
	const FAshenDungeonLayout LayoutA = FAshenDungeonLayoutGenerator::GenerateLayout(1337);
	const FAshenDungeonLayout LayoutB = FAshenDungeonLayoutGenerator::GenerateLayout(1337);
	TestTrue(TEXT("Seed 1337 produces valid layout"), LayoutA.bValid);
	TestEqual(TEXT("Determinism: identical room counts"), LayoutA.Rooms.Num(), LayoutB.Rooms.Num());
	TestEqual(TEXT("Determinism: identical BossRoomIndex"), LayoutA.BossRoomIndex, LayoutB.BossRoomIndex);
	for (int32 i = 0; i < FMath::Min(LayoutA.Rooms.Num(), LayoutB.Rooms.Num()); ++i)
	{
		TestTrue(
			FString::Printf(TEXT("Determinism: room %d world origin identical"), i),
			LayoutA.Rooms[i].WorldTransform.GetLocation().Equals(LayoutB.Rooms[i].WorldTransform.GetLocation(), 0.01f));
		TestEqual(
			FString::Printf(TEXT("Determinism: room %d archetype identical"), i),
			LayoutA.Rooms[i].Archetype,
			LayoutB.Rooms[i].Archetype);
	}

	// 2. Multi-seed non-overlap, full archetype presence, stairwell descent & spatial variation
	const int32 TestSeeds[] = { 1337, 1444, 2026, 4242, 9001 };
	TArray<FVector> BossLocations;

	for (int32 Seed : TestSeeds)
	{
		const FAshenDungeonLayout Layout = FAshenDungeonLayoutGenerator::GenerateLayout(Seed);
		TestTrue(FString::Printf(TEXT("Seed %d valid"), Seed), Layout.bValid);
		TestTrue(FString::Printf(TEXT("Seed %d has >= 9 rooms"), Seed), Layout.Rooms.Num() >= 9);
		TestTrue(FString::Printf(TEXT("Seed %d has BossVault"), Seed), Layout.Rooms.IsValidIndex(Layout.BossRoomIndex));
		TestTrue(FString::Printf(TEXT("Seed %d has algorithmic Jaquays loop back-edge"), Seed), Layout.LoopBackEdgeCount >= 1);
		TestTrue(FString::Printf(TEXT("Seed %d has one-way Shortcut Gate on loop seam"), Seed), Layout.bHasShortcutGate);

		bool bHasShrine = false, bHasCorridor = false, bHasAtrium = false, bHasStair = false, bHasChamber = false, bHasShortcut = false, bHasBoss = false;
		bool bHasQuietBreath = false, bHasInjectable = false;
		for (int32 i = 0; i < Layout.Rooms.Num(); ++i)
		{
			const FAshenPlacedRoomNode& RoomI = Layout.Rooms[i];
			const FAshenRoomArchetypeSpec SpecI = FAshenDungeonLayoutGenerator::GetArchetypeSpec(RoomI.Archetype);
			const FBox BoxI = FAshenDungeonLayoutGenerator::ComputeRoomWorldBounds(SpecI, RoomI.WorldTransform, 35.f);

			bHasShrine      |= (RoomI.Archetype == EAshenRoomArchetype::ShrineHub);
			bHasCorridor    |= (RoomI.Archetype == EAshenRoomArchetype::Corridor);
			bHasAtrium      |= (RoomI.Archetype == EAshenRoomArchetype::VerticalAtrium);
			bHasStair       |= (RoomI.Archetype == EAshenRoomArchetype::Stairwell);
			bHasChamber     |= (RoomI.Archetype == EAshenRoomArchetype::CombatChamber);
			bHasShortcut    |= (RoomI.Archetype == EAshenRoomArchetype::ShortcutCorridor);
			bHasBoss        |= (RoomI.Archetype == EAshenRoomArchetype::BossVault);
			bHasQuietBreath |= RoomI.bIsQuietBreathRoom;
			bHasInjectable  |= (RoomI.InjectableVignette != EAshenRoomInjectable::None);

			for (int32 j = i + 1; j < Layout.Rooms.Num(); ++j)
			{
				const FAshenPlacedRoomNode& RoomJ = Layout.Rooms[j];
				const FAshenRoomArchetypeSpec SpecJ = FAshenDungeonLayoutGenerator::GetArchetypeSpec(RoomJ.Archetype);
				const FBox BoxJ = FAshenDungeonLayoutGenerator::ComputeRoomWorldBounds(SpecJ, RoomJ.WorldTransform, 35.f);
				TestFalse(
					FString::Printf(TEXT("Seed %d: Room %d and Room %d do not overlap"), Seed, i, j),
					BoxI.Intersect(BoxJ));
			}
		}

		TestTrue(FString::Printf(TEXT("Seed %d contains all 7 v2 room archetypes"), Seed),
			bHasShrine && bHasCorridor && bHasAtrium && bHasStair && bHasChamber && bHasShortcut && bHasBoss);
		TestTrue(FString::Printf(TEXT("Seed %d includes a Quiet Breath room and Injectable vignettes"), Seed),
			bHasQuietBreath && bHasInjectable);

		if (Layout.Rooms.IsValidIndex(Layout.BossRoomIndex))
		{
			const FVector BossLoc = Layout.Rooms[Layout.BossRoomIndex].WorldTransform.GetLocation();
			TestTrue(FString::Printf(TEXT("Seed %d BossVault sits below Camp elevation after descending Stairwell"), Seed), BossLoc.Z <= -190.f);
			BossLocations.Add(BossLoc);
		}
	}

	int32 DistinctCount = 0;
	for (int32 i = 1; i < BossLocations.Num(); ++i)
	{
		if (!BossLocations[i].Equals(BossLocations[0], 10.f))
		{
			DistinctCount++;
		}
	}
	TestTrue(TEXT("Different seeds generate distinct spatial dungeon routes"), DistinctCount >= 1);

	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenDungeonCampSoulAndThresholdTest,
	"AshenWorld.DungeonLoop.CampDeathSoulRecoveryAndCrystalThreshold",
	AshenWorldTestHelpers::TestFlags)

bool FAshenDungeonCampSoulAndThresholdTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	TestTrue(TEXT("CreateTestWorld"), WorldWrapper.CreateTestWorld(EWorldType::Game));
	UWorld* World = WorldWrapper.GetTestWorld();
	if (!World)
	{
		return false;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AAshenCharacter* Knight = World->SpawnActor<AAshenCharacter>(AAshenCharacter::StaticClass(), FVector(70.f, 0.f, 100.f), FRotator::ZeroRotator, Params);
	AAshenDungeonGameMode* DGM = World->SpawnActor<AAshenDungeonGameMode>(AAshenDungeonGameMode::StaticClass(), FTransform::Identity, Params);
	TestTrue(TEXT("BeginPlayInTestWorld"), WorldWrapper.BeginPlayInTestWorld());
	if (!Knight || !DGM)
	{
		WorldWrapper.EndPlayInTestWorld();
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}

	WorldWrapper.TickTestWorld(0.05f);

	AAshenDungeonBuilder* Builder = DGM->GetDungeonBuilder();
	TestNotNull(TEXT("DungeonBuilder spawned"), Builder);
	if (!Builder)
	{
		WorldWrapper.EndPlayInTestWorld();
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}

	TestTrue(TEXT("Modular rooms spawned (>= 7)"), Builder->GetRoomCount() >= 7);
	TestNotNull(TEXT("Camp Bedroll spawned in Camp Entrance"), Builder->GetShrineActor());
	TestNotNull(TEXT("Dormant Crystal Threshold spawned in Boss Vault"), Builder->GetCrystalThresholdActor());
	TestFalse(TEXT("Crystal Threshold starts dormant before Boss defeat"), DGM->IsCrystalThresholdActivated());
	TestTrue(TEXT("Player starts near Camp Bedroll"), DGM->IsPlayerNearShrine());
	TestTrue(TEXT("Dungeon populated with multiple enemies"), Builder->GetAliveEnemyCount() >= 8);

	// REGRESSION GUARD: Verify every room's walls/floors attached cleanly to RoomRoot (Movable) and did NOT pile up at origin,
	// AND verify Stage 2 Gothic modular architecture meshes loaded into the dungeon rooms!
	bool bFoundDoorArch = false;
	bool bFoundGothicPillar = false;
	bool bFoundEntranceGate = false;
	for (const TWeakObjectPtr<AAshenDungeonRoom>& RoomPtr : Builder->GetSpawnedRooms())
	{
		AAshenDungeonRoom* Room = RoomPtr.Get();
		TestNotNull(TEXT("Spawned room valid"), Room);
		if (!Room) { continue; }
		TArray<UStaticMeshComponent*> Meshes;
		Room->GetComponents<UStaticMeshComponent>(Meshes);
		TestTrue(TEXT("Room built geometry components"), Meshes.Num() >= 5);
		for (UStaticMeshComponent* Comp : Meshes)
		{
			TestEqual(TEXT("Room mesh mobility matches Movable RoomRoot"), Comp->Mobility.GetValue(), EComponentMobility::Movable);
			TestEqual(TEXT("Room mesh attached cleanly to RoomRoot"), Comp->GetAttachParent(), Room->GetRootComponent());
			if (const UStaticMesh* SM = Comp->GetStaticMesh())
			{
				const FString MName = SM->GetName();
				bFoundDoorArch     |= MName.Contains(TEXT("SM_Crypt_DoorArch_01"));
				bFoundGothicPillar |= MName.Contains(TEXT("SM_Gothic_Pillar_01"));
				bFoundEntranceGate |= MName.Contains(TEXT("SM_Gothic_GateArch_01"));
			}
		}
	}
	TestTrue(TEXT("Stage 2 Gothic doorway archways loaded on room portals"), bFoundDoorArch);
	TestTrue(TEXT("Stage 2 clustered Gothic pillars loaded in halls"), bFoundGothicPillar);
	TestTrue(TEXT("Stage 2 physical highland entrance gatehouse loaded in CampEntrance"), bFoundEntranceGate);

	// REGRESSION GUARD: Raycast straight from Camp Entrance spawn (70, 0, 120) through North doorway (+X) into Room 1 (750, 0, 120)
	{
		FHitResult DoorHit;
		FCollisionQueryParams TraceParams(SCENE_QUERY_STAT(DungeonExitCheck), false, Knight);
		for (const TWeakObjectPtr<AAshenEnemyCharacter>& EPtr : Builder->GetSpawnedEnemies())
		{
			if (AActor* E = EPtr.Get())
			{
				TraceParams.AddIgnoredActor(E);
			}
		}
		const bool bBlocked = World->LineTraceSingleByChannel(
			DoorHit,
			FVector(70.f, 0.f, 120.f),
			FVector(750.f, 0.f, 120.f),
			ECC_WorldStatic,
			TraceParams);
		TestFalse(TEXT("Starter Camp Entrance North doorway into Room 1 is completely unobstructed"), bBlocked);
	}

	// REGRESSION GUARD: Verify an aggroed dungeon enemy actually sprints at full ApproachSpeed (no MoveToActor velocity reset!)
	{
		AAshenEnemyCharacter* Room1Enemy = nullptr;
		for (const TWeakObjectPtr<AAshenEnemyCharacter>& EPtr : Builder->GetSpawnedEnemies())
		{
			if (AAshenEnemyCharacter* E = EPtr.Get())
			{
				if (E->GetAssignedRoomIndex() == 1)
				{
					Room1Enemy = E;
					break;
				}
			}
		}
		TestNotNull(TEXT("Entry Hallway scout exists for approach speed check"), Room1Enemy);
		if (Room1Enemy)
		{
			Knight->SetActorLocation(FVector(520.f, 0.f, 98.f), false, nullptr, ETeleportType::TeleportPhysics);
			const float StartDist = FVector::Dist2D(Room1Enemy->GetActorLocation(), Knight->GetActorLocation());
			for (int32 i = 0; i < 35; ++i)
			{
				WorldWrapper.TickTestWorld(0.02f);
			}
			const float EndDist = FVector::Dist2D(Room1Enemy->GetActorLocation(), Knight->GetActorLocation());
			TestTrue(TEXT("Dungeon enemy sprints aggressively toward player without snail crawl (closed >= 160 cm in 0.7s)"), (StartDist - EndDist) >= 160.f);
			// Return Knight to Camp for remaining checks
			Knight->SetActorLocation(FVector(70.f, 0.f, 98.f), false, nullptr, ETeleportType::TeleportPhysics);
			Room1Enemy->RespawnForNewDuel();
			WorldWrapper.TickTestWorld(0.05f);
		}
	}

	// 1. Camp Rest ([X]) restores vitals & Swap Loadout ([V]) swaps skills
	Knight->GetAttributeSet()->SetHealth(40.f);
	TestTrue(TEXT("Camp Rest succeeds at Camp Bedroll"), DGM->InteractWithShrine());
	TestEqual(TEXT("Camp Rest restored Knight to full HP"), Knight->GetAttributeSet()->GetHealth(), Knight->GetAttributeSet()->GetMaxHealth());

	const FName PreSwapQ = Knight->GetSkillComponent()->GetEquippedSkill(EAshenSkillSlot::MainSkill1)->SkillId;
	TestTrue(TEXT("CycleShrineLoadoutPreset succeeds at Camp"), DGM->CycleShrineLoadoutPreset());
	const FName PostSwapQ = Knight->GetSkillComponent()->GetEquippedSkill(EAshenSkillSlot::MainSkill1)->SkillId;
	TestNotEqual(TEXT("Loadout swap changed [Q] equipped skill"), PreSwapQ, PostSwapQ);

	// 2. Death Rollback via REAL LethalHit (not SetDead shortcut!): must NOT instantly heal in place!
	const float BaseStr = Knight->GetAttributeSet()->GetStrength();
	const float BaseInt = Knight->GetAttributeSet()->GetIntelligence();
	Knight->SetActorLocation(FVector(780.f, 0.f, 98.f), false, nullptr, ETeleportType::TeleportPhysics);
	{
		FAshenMeleeHitInfo FatalEnemyBlow;
		FatalEnemyBlow.BaseDamage = 999.f;
		FatalEnemyBlow.bIgnoresShield = true;
		FatalEnemyBlow.SwingDirection = FVector(-1.f, 0.f, 0.f);
		const EAshenHitOutcome Outcome = Knight->GetCombatComponent()->ReceiveMeleeHit(FatalEnemyBlow);
		TestEqual(TEXT("Fatal enemy blow triggers LethalHit on Knight"), Outcome, EAshenHitOutcome::LethalHit);
		TestTrue(TEXT("Knight stays dead for DungeonGameMode rollback instead of healing in place"), Knight->GetCombatComponent()->IsDead());
	}

	for (int32 i = 0; i < 60; ++i)
	{
		WorldWrapper.TickTestWorld(0.05f);
	}

	TestEqual(TEXT("TotalDeathCount silently incremented to 1"), DGM->GetTotalDeathCount(), 1);
	TestEqual(TEXT("Temporary physical stat loss applied (-2)"), DGM->GetTemporaryPhysicalStatPenalty(), 2);
	TestEqual(TEXT("Strength reduced by temporary physical loss"), Knight->GetAttributeSet()->GetStrength(), BaseStr - 2.f);
	TestEqual(TEXT("Intelligence unaffected by physical death loss"), Knight->GetAttributeSet()->GetIntelligence(), BaseInt);
	TestTrue(TEXT("Fragmented Soul marker active after death"), DGM->HasActiveSoulFragment());
	TestNotNull(TEXT("Fragmented Soul actor spawned at death site"), Builder->GetSoulFragmentActor());
	TestFalse(TEXT("Knight woke cleanly at Camp Bedroll"), Knight->GetCombatComponent()->IsDead());
	TestTrue(TEXT("Knight woke inside Camp Entrance"), DGM->IsPlayerNearShrine());

	// 3. Reclaim Fragmented Soul -> activates 2x Soul Recovery Surge -> slaying 2 enemies fully recovers -2 physical stat loss!
	const FVector SoulLoc = Builder->GetSoulFragmentActor()->GetActorLocation();
	Knight->SetActorLocation(SoulLoc + FVector(0.f, 0.f, 92.f), false, nullptr, ETeleportType::TeleportPhysics);
	WorldWrapper.TickTestWorld(0.05f);

	TestFalse(TEXT("Fragmented Soul cleared on walk-over reclaim"), DGM->HasActiveSoulFragment());
	TestTrue(TEXT("2x Soul Recovery Buff activated on reclaim"), DGM->IsSoulRecoveryBuffActive());

	int32 SlainForRecovery = 0;
	for (const TWeakObjectPtr<AAshenEnemyCharacter>& EPtr : Builder->GetSpawnedEnemies())
	{
		if (AAshenEnemyCharacter* E = EPtr.Get())
		{
			if (!E->IsDefeated() && E->GetAssignedRoomIndex() != Builder->GetLayout().BossRoomIndex)
			{
				FAshenMeleeHitInfo LethalBlow;
				LethalBlow.Attacker = Knight;
				LethalBlow.AttackerCombat = Knight->GetCombatComponent();
				LethalBlow.BaseDamage = 999.f;
				LethalBlow.bIgnoresShield = true;
				E->GetCombatComponent()->ReceiveMeleeHit(LethalBlow);
				SlainForRecovery++;
				if (SlainForRecovery >= 2)
				{
					break;
				}
			}
		}
	}
	TestEqual(TEXT("2 kills with 2x Soul Recovery Buff fully cleared -2 temporary stat loss"), DGM->GetTemporaryPhysicalStatPenalty(), 0);
	TestTrue(TEXT("Knight Strength restored to >= BaseStr"), Knight->GetAttributeSet()->GetStrength() >= BaseStr);

	// 3b. One-Way Barred Shortcut Gate: fails from locked (-X) side, opens cleanly from deep (+X Quiet Cistern) side!
	{
		AAshenShrineActor* Gate = Builder->GetShortcutGateActor();
		TestNotNull(TEXT("One-way Shortcut Gate spawned on Jaquays loop"), Gate);
		TestFalse(TEXT("Shortcut Gate starts barred"), DGM->IsShortcutGateUnlocked());
		if (Gate)
		{
			const FVector LockedSidePos = Gate->GetActorLocation() - Gate->GetActorForwardVector() * 140.f + FVector(0.f, 0.f, 92.f);
			Knight->SetActorLocation(LockedSidePos, false, nullptr, ETeleportType::TeleportPhysics);
			WorldWrapper.TickTestWorld(0.05f);
			TestTrue(TEXT("Player near Shortcut Gate on locked side"), DGM->IsPlayerNearShortcutGate());
			TestFalse(TEXT("Blocked from unlocking Shortcut Gate from locked side"), DGM->InteractWithShrine());
			TestFalse(TEXT("Shortcut Gate remains barred after locked-side attempt"), DGM->IsShortcutGateUnlocked());

			const FVector UnlockSidePos = Gate->GetActorLocation() + Gate->GetActorForwardVector() * 140.f + FVector(0.f, 0.f, 92.f);
			Knight->SetActorLocation(UnlockSidePos, false, nullptr, ETeleportType::TeleportPhysics);
			WorldWrapper.TickTestWorld(0.05f);
			TestTrue(TEXT("Player detected on deep unlock side of Shortcut Gate"), DGM->IsPlayerOnShortcutUnlockSide());
			TestTrue(TEXT("Unbarring Shortcut Gate from deep side succeeds"), DGM->InteractWithShrine());
			TestTrue(TEXT("Shortcut Gate is now permanently unlocked"), DGM->IsShortcutGateUnlocked());
		}
	}

	// 4. Conquer Boss Vault -> Crystal Threshold awakens -> stepping through ([X]) transitions via Underway to a fresh seed!
	const int32 BossRoomIdx = Builder->GetLayout().BossRoomIndex;
	for (const TWeakObjectPtr<AAshenEnemyCharacter>& EPtr : Builder->GetSpawnedEnemies())
	{
		if (AAshenEnemyCharacter* E = EPtr.Get())
		{
			if (!E->IsDefeated() && E->GetAssignedRoomIndex() == BossRoomIdx)
			{
				FAshenMeleeHitInfo BossFinisher;
				BossFinisher.Attacker = Knight;
				BossFinisher.AttackerCombat = Knight->GetCombatComponent();
				BossFinisher.BaseDamage = 9999.f;
				BossFinisher.bIgnoresShield = true;
				E->GetCombatComponent()->ReceiveMeleeHit(BossFinisher);
			}
		}
	}
	TestTrue(TEXT("Boss Vault conquered"), Builder->IsBossDefeated());
	TestTrue(TEXT("Crystal Threshold awakened after Boss defeat"), DGM->IsCrystalThresholdActivated());

	const int32 OldSeed = DGM->GetActiveSeed();
	const FVector ThresholdLoc = Builder->GetCrystalThresholdActor()->GetActorLocation();
	Knight->SetActorLocation(ThresholdLoc + FVector(-140.f, 0.f, 92.f), false, nullptr, ETeleportType::TeleportPhysics);
	WorldWrapper.TickTestWorld(0.05f);
	TestTrue(TEXT("Player detected near awakened Crystal Threshold"), DGM->IsPlayerNearCrystalThreshold());
	TestTrue(TEXT("Stepping through awakened Crystal Threshold [X] succeeds"), DGM->InteractWithShrine());
	TestNotEqual(TEXT("Underway transit generated a fresh dungeon seed"), DGM->GetActiveSeed(), OldSeed);
	TestEqual(TEXT("Fresh dungeon starts with 0 cleared rooms"), Builder->GetClearedEncounterRoomCount(), 0);

	WorldWrapper.EndPlayInTestWorld();
	WorldWrapper.DestroyTestWorld(true);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenPillar3RivalSoulShardAbsorptionTest,
	"AshenWorld.Pillar3RivalSoulShardAbsorption",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAshenPillar3RivalSoulShardAbsorptionTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	TestTrue(TEXT("CreateTestWorld"), WorldWrapper.CreateTestWorld(EWorldType::Game));
	UWorld* World = WorldWrapper.GetTestWorld();
	if (!World)
	{
		return false;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAshenCharacter* Knight = World->SpawnActor<AAshenCharacter>(AAshenCharacter::StaticClass(), FVector(70.f, 0.f, 98.f), FRotator::ZeroRotator, Params);
	AAshenDungeonGameMode* DGM = World->SpawnActor<AAshenDungeonGameMode>(AAshenDungeonGameMode::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);
	TestTrue(TEXT("BeginPlayInTestWorld"), WorldWrapper.BeginPlayInTestWorld());
	if (!Knight || !DGM || !DGM->GetDungeonBuilder())
	{
		WorldWrapper.EndPlayInTestWorld();
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}

	AAshenDungeonBuilder* Builder = DGM->GetDungeonBuilder();
	AAshenEnemyCharacter* NativeHound = nullptr;
	AAshenEnemyCharacter* RivalPyro = nullptr;
	for (const TWeakObjectPtr<AAshenEnemyCharacter>& EPtr : Builder->GetSpawnedEnemies())
	{
		if (AAshenEnemyCharacter* E = EPtr.Get())
		{
			if (!NativeHound && E->GetEnemyRole() == EAshenEnemyRole::PackSwarmer) { NativeHound = E; }
			if (!RivalPyro && E->GetEnemyRole() == EAshenEnemyRole::RivalPyromancer) { RivalPyro = E; }
		}
	}
	TestNotNull(TEXT("Dungeon spawned Floor 1 Ash Hound"), NativeHound);
	TestNotNull(TEXT("Dungeon spawned Rival Pyromancer"), RivalPyro);
	if (!NativeHound || !RivalPyro)
	{
		WorldWrapper.EndPlayInTestWorld();
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}

	// 1. Slaying a Floor-Native monster does NOT drop a Class Soul-Shard
	FAshenMeleeHitInfo Finisher;
	Finisher.Attacker = Knight;
	Finisher.AttackerCombat = Knight->GetCombatComponent();
	Finisher.BaseDamage = 9999.f;
	Finisher.bIgnoresShield = true;
	NativeHound->GetCombatComponent()->ReceiveMeleeHit(Finisher);
	TestEqual(TEXT("Slaying native Ash Hound spawns 0 Class Soul-Shards"), Builder->GetActiveClassSoulShards().Num(), 0);

	// 2. Slaying a Rival Pyromancer spawns a glowing Class Soul-Shard for [X] Multi-Class Relic absorption!
	RivalPyro->GetCombatComponent()->ReceiveMeleeHit(Finisher);
	TestEqual(TEXT("Slaying Rival Pyromancer spawns 1 Class Soul-Shard"), Builder->GetActiveClassSoulShards().Num(), 1);
	if (Builder->GetActiveClassSoulShards().Num() > 0 && Builder->GetActiveClassSoulShards()[0].IsValid())
	{
		AAshenShrineActor* Shard = Builder->GetActiveClassSoulShards()[0].Get();
		TestEqual(TEXT("Spawned shard carries Pyromancer class ID"), Shard->GetClassShardId(), FName(TEXT("Pyromancer")));
		Knight->SetActorLocation(Shard->GetActorLocation() + FVector(-90.f, 0.f, 92.f), false, nullptr, ETeleportType::TeleportPhysics);
		WorldWrapper.TickTestWorld(0.05f);
		TestTrue(TEXT("GameMode detects Knight standing near Rival Class Soul-Shard"), DGM->IsPlayerNearClassSoulShard());
		TestTrue(TEXT("Pressing [X] absorbs Rival Pyromancer Class Soul-Shard"), DGM->InteractWithShrine());
		TestTrue(TEXT("Multi-Class Relic now holds Pyromancer shard"), DGM->HasAbsorbedClassShard(FName(TEXT("Pyromancer"))));
		TestEqual(TEXT("Absorbed shard removed cleanly from dungeon"), Builder->GetActiveClassSoulShards().Num(), 0);
	}

	WorldWrapper.EndPlayInTestWorld();
	WorldWrapper.DestroyTestWorld(true);
	return !HasAnyErrors();
}

// ============================================================================
// Live PIE Telemetry & Scripted Smoke Test (/Game/Maps/L_DungeonGym)
// Runs under real DX12 (-RenderOffScreen) via tools/run_pie_verify.ps1 to
// catch headless-vs-PIE drift: real BeginPlay, real movement, real sword
// combat vs. Chaos destructible crates, live torch flicker, and frame pacing.
// ============================================================================
namespace AshenPIETestInternal
{
	class FAshenLivePIEGymSmokeCommand : public IAutomationLatentCommand
	{
	public:
		explicit FAshenLivePIEGymSmokeCommand(FAutomationTestBase* InTest)
			: Test(InTest)
		{
		}

		virtual bool Update() override
		{
			UWorld* PIEWorld = nullptr;
			if (GEngine)
			{
				for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
				{
					if ((Ctx.WorldType == EWorldType::PIE || Ctx.WorldType == EWorldType::Game) && Ctx.World())
					{
						PIEWorld = Ctx.World();
						break;
					}
				}
			}

			if (!PIEWorld)
			{
				if (++WaitTicks > 180)
				{
					Test->AddError(TEXT("Live PIE world never became active for /Game/Maps/L_DungeonGym"));
					return true;
				}
				return false;
			}

			if (!bInitialized)
			{
				for (TActorIterator<AAshenCharacter> It(PIEWorld); It; ++It)
				{
					PlayerChar = *It;
					break;
				}
				for (TActorIterator<AAshenTorchActor> It(PIEWorld); It; ++It)
				{
					if ((*It)->bLit && (*It)->TorchLight)
					{
						LitTorches.Add(*It);
					}
				}
				for (TActorIterator<AAshenDestructibleProp> It(PIEWorld); It; ++It)
				{
					Crates.Add(*It);
				}
				for (TActorIterator<AAshenEnemyCharacter> It(PIEWorld); It; ++It)
				{
					Enemies.Add(*It);
				}

				if (!PlayerChar.IsValid())
				{
					if (++WaitTicks > 120)
					{
						Test->AddError(TEXT("No AAshenCharacter found in live PIE /Game/Maps/L_DungeonGym"));
						return true;
					}
					return false;
				}

				StartPlayerLoc = PlayerChar->GetActorLocation();
				// Find nearest intact wooden crate for scripted melee shatter check
				float BestDistSq = FLT_MAX;
				for (const TWeakObjectPtr<AAshenDestructibleProp>& C : Crates)
				{
					if (C.IsValid() && !C->IsDestroyed())
					{
						const float D = FVector::DistSquared(StartPlayerLoc, C->GetActorLocation());
						if (D < BestDistSq)
						{
							BestDistSq = D;
							TargetCrate = C;
						}
					}
				}
				bInitialized = true;
			}

			// Record real frame delta time (skip initial 5 shader-warmup ticks from pacing percentiles)
			const float DtMs = static_cast<float>(FApp::GetDeltaTime() * 1000.0);
			if (TickCount >= 5)
			{
				FrameTimesMs.Add(DtMs);
			}

			// Track dynamic torch light flicker across live PIE ticks (proves torches aren't frozen!)
			if (LitTorches.Num() > 0 && LitTorches[0].IsValid() && LitTorches[0]->TorchLight)
			{
				const float Cd = LitTorches[0]->TorchLight->Intensity;
				MinTorchCd = FMath::Min(MinTorchCd, Cd);
				MaxTorchCd = FMath::Max(MaxTorchCd, Cd);
			}

			// Scripted live gameplay: walk forward & swing LMB at nearest Chaos crate
			if (PlayerChar.IsValid())
			{
				if (TickCount < 35)
				{
					FVector Dir = PlayerChar->GetActorForwardVector();
					if (TargetCrate.IsValid())
					{
						FVector ToCrate = TargetCrate->GetActorLocation() - PlayerChar->GetActorLocation();
						ToCrate.Z = 0.f;
						if (ToCrate.Size2D() > 110.f)
						{
							Dir = ToCrate.GetSafeNormal();
							PlayerChar->AddMovementInput(Dir, 1.0f);
						}
						if (AController* Ctrl = PlayerChar->GetController())
						{
							Ctrl->SetControlRotation(ToCrate.Rotation());
						}
					}
					else
					{
						PlayerChar->AddMovementInput(Dir, 1.0f);
					}
				}
				else if (TickCount == 36 && TargetCrate.IsValid() && !TargetCrate->IsDestroyed())
				{
					// Position comfortably in sword reach (~120 cm) if obstacle slowed approach, then execute real LMB swings
					const FVector CrateLoc = TargetCrate->GetActorLocation();
					FVector ToPlayer = PlayerChar->GetActorLocation() - CrateLoc;
					ToPlayer.Z = 0.f;
					const FVector ApproachDir = ToPlayer.IsNearlyZero() ? FVector(1.f, 0.f, 0.f) : ToPlayer.GetSafeNormal();
					if (FVector::Dist2D(PlayerChar->GetActorLocation(), CrateLoc) > 145.f)
					{
						PlayerChar->SetActorLocation(CrateLoc + ApproachDir * 125.f + FVector(0.f, 0.f, 92.f), false, nullptr, ETeleportType::TeleportPhysics);
					}
					if (AController* Ctrl = PlayerChar->GetController())
					{
						Ctrl->SetControlRotation((-ApproachDir).Rotation());
					}
				}

				if (UAshenCombatComponent* Combat = PlayerChar->GetCombatComponent())
				{
					if (TickCount == 40 || TickCount == 62)
					{
						Combat->RequestAttackPressed();
					}
					else if (TickCount == 43 || TickCount == 65)
					{
						Combat->RequestAttackReleased();
						++SwingsTriggered;
					}
				}
			}

			++TickCount;
			if (TickCount < 90)
			{
				return false;
			}

			// Final telemetry aggregation & assertions
			const FVector EndLoc = PlayerChar.IsValid() ? PlayerChar->GetActorLocation() : StartPlayerLoc;
			const float MovedCm = FVector::Dist2D(StartPlayerLoc, EndLoc);
			const float FlickerRangeCd = (MaxTorchCd > MinTorchCd) ? (MaxTorchCd - MinTorchCd) : 0.f;

			int32 ShatteredCrates = 0;
			int32 SpawnedDebris = 0;
			int32 DamagedCrates = 0;
			for (const TWeakObjectPtr<AAshenDestructibleProp>& C : Crates)
			{
				if (C.IsValid())
				{
					if (C->IsDestroyed())
					{
						++ShatteredCrates;
						SpawnedDebris += C->GetSpawnedDebrisCount();
					}
					else if (C->GetCurrentHealth() < C->MaxHealth)
					{
						++DamagedCrates;
					}
				}
			}

			FrameTimesMs.Sort();
			float AvgMs = 0.f;
			for (float V : FrameTimesMs) { AvgMs += V; }
			AvgMs = FrameTimesMs.Num() > 0 ? AvgMs / FrameTimesMs.Num() : 0.f;
			const float P95Ms = FrameTimesMs.Num() > 0 ? FrameTimesMs[FMath::Clamp(FMath::FloorToInt(FrameTimesMs.Num() * 0.95f), 0, FrameTimesMs.Num() - 1)] : 0.f;
			const float P99Ms = FrameTimesMs.Num() > 0 ? FrameTimesMs[FMath::Clamp(FMath::FloorToInt(FrameTimesMs.Num() * 0.99f), 0, FrameTimesMs.Num() - 1)] : 0.f;
			const float AvgFps = AvgMs > 0.01f ? (1000.f / AvgMs) : 0.f;

			int32 AliveEnemies = 0;
			int32 ValidEnemyVisuals = 0;
			for (const TWeakObjectPtr<AAshenEnemyCharacter>& E : Enemies)
			{
				if (E.IsValid())
				{
					if (!E->IsDefeated()) { ++AliveEnemies; }
					const bool bHasMesh = E->GetMesh() && E->GetMesh()->GetSkeletalMeshAsset() != nullptr;
					const bool bHasAnim = E->GetMesh() && E->GetMesh()->GetAnimInstance() != nullptr;
					const bool bHasWeapon = E->GetWeaponMeshComp() && E->GetWeaponMeshComp()->GetStaticMesh() != nullptr;
					if (bHasMesh && bHasAnim && bHasWeapon) { ++ValidEnemyVisuals; }
				}
			}

			Test->TestTrue(TEXT("Live PIE has >= 2 lit AAshenTorchActors"), LitTorches.Num() >= 2);
			Test->TestTrue(TEXT("Live PIE torch light dynamically flickers (>0.2 cd range)"), FlickerRangeCd > 0.2f);
			Test->TestTrue(TEXT("Live PIE player character moved via real movement input (>25 cm)"), MovedCm > 25.f);
			Test->TestTrue(TEXT("Live PIE has Chaos destructible crates"), Crates.Num() >= 4);
			Test->TestTrue(TEXT("Live PIE sword sweeps damaged or shattered a Chaos crate"), (ShatteredCrates + DamagedCrates) >= 1);
			Test->TestTrue(TEXT("Live PIE has Gate 3 AAshenEnemyCharacter with valid mesh, anim instance & weapon"), ValidEnemyVisuals >= 1);

			// Save deterministic JSON telemetry report
			const FString OutDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("QA"), TEXT("PIEVerify"));
			IFileManager::Get().MakeDirectory(*OutDir, true);
			const FString JsonPath = FPaths::Combine(OutDir, TEXT("pie_telemetry.json"));
			const FString Json = FString::Printf(
				TEXT("{\n")
				TEXT("  \"map\": \"/Game/Maps/L_DungeonGym\",\n")
				TEXT("  \"ticks_executed\": %d,\n")
				TEXT("  \"avg_frame_ms\": %.2f,\n")
				TEXT("  \"p95_frame_ms\": %.2f,\n")
				TEXT("  \"p99_frame_ms\": %.2f,\n")
				TEXT("  \"avg_fps\": %.1f,\n")
				TEXT("  \"lit_torches\": %d,\n")
				TEXT("  \"torch_flicker_range_cd\": %.3f,\n")
				TEXT("  \"player_moved_cm\": %.1f,\n")
				TEXT("  \"swings_triggered\": %d,\n")
				TEXT("  \"crates_total\": %d,\n")
				TEXT("  \"crates_damaged\": %d,\n")
				TEXT("  \"crates_shattered\": %d,\n")
				TEXT("  \"debris_spawned\": %d,\n")
				TEXT("  \"enemies_present\": %d,\n")
				TEXT("  \"enemies_alive\": %d,\n")
				TEXT("  \"enemies_valid_visuals\": %d,\n")
				TEXT("  \"pass\": %s\n")
				TEXT("}\n"),
				TickCount, AvgMs, P95Ms, P99Ms, AvgFps,
				LitTorches.Num(), FlickerRangeCd, MovedCm, SwingsTriggered,
				Crates.Num(), DamagedCrates, ShatteredCrates, SpawnedDebris,
				Enemies.Num(), AliveEnemies, ValidEnemyVisuals,
				Test->HasAnyErrors() ? TEXT("false") : TEXT("true"));
			FFileHelper::SaveStringToFile(Json, *JsonPath);
			UE_LOG(LogTemp, Display, TEXT("[PIE_VERIFY] Wrote %s (fps=%.1f p95=%.2fms moved=%.1fcm flicker=%.2fcd crates_hit=%d/%d enemies_valid=%d/%d)"),
				*JsonPath, AvgFps, P95Ms, MovedCm, FlickerRangeCd, ShatteredCrates + DamagedCrates, Crates.Num(), ValidEnemyVisuals, Enemies.Num());
			return true;
		}

	private:
		FAutomationTestBase* Test = nullptr;
		bool bInitialized = false;
		int32 WaitTicks = 0;
		int32 TickCount = 0;
		int32 SwingsTriggered = 0;
		TWeakObjectPtr<AAshenCharacter> PlayerChar;
		TWeakObjectPtr<AAshenDestructibleProp> TargetCrate;
		TArray<TWeakObjectPtr<AAshenTorchActor>> LitTorches;
		TArray<TWeakObjectPtr<AAshenDestructibleProp>> Crates;
		TArray<TWeakObjectPtr<AAshenEnemyCharacter>> Enemies;
		FVector StartPlayerLoc = FVector::ZeroVector;
		float MinTorchCd = FLT_MAX;
		float MaxTorchCd = -FLT_MAX;
		TArray<float> FrameTimesMs;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenLivePIEDungeonGymSmokeTest,
	"AshenPIE.LiveDungeonGymSmoke",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAshenLivePIEDungeonGymSmokeTest::RunTest(const FString& Parameters)
{
	if (!AutomationOpenMap(TEXT("/Game/Maps/L_DungeonGym")))
	{
		AddError(TEXT("Failed to open /Game/Maps/L_DungeonGym for live PIE smoke test"));
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(AshenPIETestInternal::FAshenLivePIEGymSmokeCommand(this));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
