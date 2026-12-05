// Copyright Ashen Spire. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "CoreMinimal.h"
#include "AshenAttributeSet.h"
#include "AshenCharacter.h"
#include "AshenCombatComponent.h"
#include "AshenEquipmentComponent.h"
#include "ClothingSimulationInstance.h"
#include "ClothingSimulationInterface.h"
#include "ClothingSystemRuntimeTypes.h"
#include "UnrealClient.h"
#include "AshenDestructibleProp.h"
#include "AshenDungeonBuilder.h"
#include "AshenDungeonGameMode.h"
#include "AshenDungeonLayoutGenerator.h"
#include "AshenDungeonRoom.h"
#include "AshenEnemyCharacter.h"
#include "AshenLookDevRig.h"
#include "AshenShrineActor.h"
#include "AshenSkillComponent.h"
#include "AshenSkillDataAsset.h"
#include "AshenTorchActor.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PointLight.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenLookDevRigPresetsTest,
	"AshenWorld.LookDevRig.PresetsJsonAndMoodSwitching",
	AshenWorldTestHelpers::TestFlags)

bool FAshenLookDevRigPresetsTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	WorldWrapper.CreateTestWorld(EWorldType::Game);
	UWorld* World = WorldWrapper.GetTestWorld();
	if (!World)
	{
		AddError(TEXT("Failed to create test world for Look-Dev Rig test"));
		return false;
	}

	APostProcessVolume* PPV = World->SpawnActor<APostProcessVolume>();
	PPV->bUnbound = true;
	AExponentialHeightFog* Fog = World->SpawnActor<AExponentialHeightFog>();
	ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>();
	ASkyLight* Sky = World->SpawnActor<ASkyLight>();
	APointLight* ColdSeepage = World->SpawnActor<APointLight>();
	ColdSeepage->Tags.Add(FName(TEXT("LookDevColdSeepage")));

	AStaticMeshActor* Roof = World->SpawnActor<AStaticMeshActor>();
	Roof->Tags.Add(FName(TEXT("LookDevRoof")));

	AAshenTorchActor* Torch = World->SpawnActor<AAshenTorchActor>();
	Torch->bLit = true;
	Torch->BaseIntensityCd = 24.f;
	Torch->BaseTemperatureK = 2040.f;
	Torch->VolumetricScatter = 1.35f;

	AAshenLookDevRig* Rig = World->SpawnActor<AAshenLookDevRig>();
	Rig->bMountViewportUI = false;

	WorldWrapper.BeginPlayInTestWorld();

	// 1. Canonical Floor 1 JSON loaded cleanly with 4 presets
	const FString CanonicalJson = AAshenLookDevRig::GetDefaultPresetsFilePath();
	TestTrue(TEXT("Canonical Config/LookDev/Floor1_ArtDirection_Presets.json exists"), FPaths::FileExists(CanonicalJson));
	TestTrue(TEXT("Rig loads canonical Floor 1 presets JSON"), Rig->LoadPresetsFromJson(CanonicalJson));
	TestEqual(TEXT("Loaded 4 Floor 1 presets (Mood B, Mood A Overland, Village Dusk, Neutral 6500K)"), Rig->Presets.Num(), 4);

	// 2. Mood B: Subterranean Dungeon keeps roof closed, Sun/Sky OFF, fog dense, torch 1.0x
	TestTrue(TEXT("Select Mood B: Subterranean Dungeon"), Rig->SelectPresetById(TEXT("Floor1_MoodB_SubterraneanDungeon")));
	TestFalse(TEXT("Mood B keeps Dungeon Roof visible"), Roof->IsHidden());
	TestTrue(TEXT("Mood B turns DirectionalLight Sun OFF"), Sun->GetLightComponent()->Intensity <= 0.01f);
	TestTrue(TEXT("Mood B turns SkyLight OFF"), Sky->GetLightComponent()->Intensity <= 0.01f);
	TestTrue(TEXT("Mood B applies dense dungeon fog (~0.019)"), FMath::IsNearlyEqual(Fog->GetComponent()->FogDensity, 0.019f, 0.001f));
	TestTrue(TEXT("Mood B keeps doorway torch intensity at 24 cd"), FMath::IsNearlyEqual(Torch->BaseIntensityCd, 24.0f, 0.2f));
	TestTrue(TEXT("Mood B sets PostProcess ExposureBias=0.10"), FMath::IsNearlyEqual(PPV->Settings.AutoExposureBias, 0.10f, 0.01f));

	// 3. Mood A: Highland Overland lifts roof, turns Sun/Sky ON, lightens fog, subdues torches
	TestTrue(TEXT("Select Mood A: Highland Overland"), Rig->SelectPresetById(TEXT("Floor1_MoodA_HighlandOverland")));
	TestTrue(TEXT("Mood A lifts Dungeon Roof (hidden) for true exterior sun/sky preview"), Roof->IsHidden());
	TestTrue(TEXT("Mood A activates Highland Sun (>5 lux)"), Sun->GetLightComponent()->Intensity >= 5.0f);
	TestTrue(TEXT("Mood A activates SkyLight (>1.0)"), Sky->GetLightComponent()->Intensity >= 1.0f);
	TestTrue(TEXT("Mood A lightens distant valley fog (~0.0045)"), FMath::IsNearlyEqual(Fog->GetComponent()->FogDensity, 0.0045f, 0.001f));
	TestTrue(TEXT("Mood A subdues exterior torch intensity (~10.8 cd)"), FMath::IsNearlyEqual(Torch->BaseIntensityCd, 10.8f, 0.3f));

	// 4. Live slider mutation -> Save JSON -> Reload roundtrip preserves custom value & Layer 1 PBR anchors
	if (FAshenLookDevPreset* Mut = Rig->GetActivePresetMutable())
	{
		Mut->ExposureBias = 0.42f;
		Mut->ShadowCoolness = 0.14f;
		Rig->ApplyCurrentPreset();
	}
	TestTrue(TEXT("Mutated ExposureBias applied live to PostProcessVolume"), FMath::IsNearlyEqual(PPV->Settings.AutoExposureBias, 0.42f, 0.01f));

	const FString TempJson = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("QA"), TEXT("LookDevRoundtripTest.json"));
	// Seed temp copy from canonical file so we verify layer1_pbr_anchors preservation too
	FString OrigContent;
	FFileHelper::LoadFileToString(OrigContent, *CanonicalJson);
	FFileHelper::SaveStringToFile(OrigContent, *TempJson);

	TestTrue(TEXT("SavePresetsToJson succeeds"), Rig->SavePresetsToJson(TempJson, false));
	FString SavedStr;
	FFileHelper::LoadFileToString(SavedStr, *TempJson);
	TestTrue(TEXT("Saved JSON preserves layer1_pbr_anchors"), SavedStr.Contains(TEXT("layer1_pbr_anchors")));

	Rig->ResetCurrentPresetToDefault();
	TestTrue(TEXT("Reset restores default Mood A ExposureBias=0.25"), FMath::IsNearlyEqual(Rig->GetActivePreset()->ExposureBias, 0.25f, 0.01f));

	TestTrue(TEXT("Reloading saved JSON restores dialed values"), Rig->LoadPresetsFromJson(TempJson));
	TestTrue(TEXT("Roundtripped ExposureBias == 0.42"), FMath::IsNearlyEqual(Rig->GetActivePreset()->ExposureBias, 0.42f, 0.01f));
	TestTrue(TEXT("Roundtripped ShadowCoolness == 0.14"), FMath::IsNearlyEqual(Rig->GetActivePreset()->ShadowCoolness, 0.14f, 0.01f));

	IFileManager::Get().Delete(*TempJson, false, true, true);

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
				for (TActorIterator<AAshenLookDevRig> It(PIEWorld); It; ++It)
				{
					LookDevRig = *It;
					break;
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
				// Phase 1 (Ticks 0..45, BEFORE combat!): 3P Orbit Live-PIE visual proof of UE 5.9 Mutable A/B + Live Chaos Cloth Billow + Head Weld!
				const FString ShotDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("QA"), TEXT("PIEVerify"));
				if (TickCount == 8)
				{
					if (!PlayerChar->IsThirdPersonMode())
					{
						PlayerChar->ToggleThirdPersonCamera();
					}
					if (AController* Ctrl = PlayerChar->GetController())
					{
						const float CharYaw = PlayerChar->GetActorRotation().Yaw;
						Ctrl->SetControlRotation(FRotator(-10.f, CharYaw - 28.f, 0.f));
					}
				}
				else if (TickCount >= 13 && TickCount <= 22)
				{
					// Run & curve-turn in 3P so real Chaos Cloth billows dramatically behind John!
					const FVector Fwd = PlayerChar->GetActorForwardVector();
					const FVector Right = PlayerChar->GetActorRightVector();
					PlayerChar->AddMovementInput((Fwd * 0.85f + Right * 0.52f).GetSafeNormal(), 1.0f);
					if (AController* Ctrl = PlayerChar->GetController())
					{
						FRotator R = Ctrl->GetControlRotation();
						R.Yaw += 7.5f;
						Ctrl->SetControlRotation(R);
					}
					if (TickCount == 21)
					{
						IFileManager::Get().MakeDirectory(*ShotDir, true);
						FScreenshotRequest::RequestScreenshot(FPaths::Combine(ShotDir, TEXT("PIE_Step3_3P_ClothMotion.png")), false, false);
					}
				}
				else if (TickCount == 24)
				{
					if (AController* Ctrl = PlayerChar->GetController())
					{
						const float CharYaw = PlayerChar->GetActorRotation().Yaw;
						Ctrl->SetControlRotation(FRotator(-8.f, CharYaw + 152.f, 0.f));
					}
				}
				else if (TickCount == 28)
				{
					IFileManager::Get().MakeDirectory(*ShotDir, true);
					FScreenshotRequest::RequestScreenshot(FPaths::Combine(ShotDir, TEXT("PIE_Step3_3P_MeshyGambeson.png")), false, false);
				}
				else if (TickCount == 30)
				{
					if (UAshenEquipmentComponent* Equip = PlayerChar->GetEquipmentComponent())
					{
						Equip->CycleChestAB(); // Live runtime Mutable swap: Meshy Gambeson -> ROG Scout Tunic + Shoulders!
					}
				}
				else if (TickCount == 42)
				{
					FScreenshotRequest::RequestScreenshot(FPaths::Combine(ShotDir, TEXT("PIE_Step3_3P_ROGScout.png")), false, false);
				}
				else if (TickCount == 44)
				{
					if (UAshenEquipmentComponent* Equip = PlayerChar->GetEquipmentComponent())
					{
						Equip->CycleChestAB(); // ROG -> None
						Equip->CycleChestAB(); // None -> Meshy Gambeson
					}
					if (PlayerChar->IsThirdPersonMode())
					{
						PlayerChar->ToggleThirdPersonCamera();
					}
				}

				// Phase 2 (Ticks 48..115): 1P Movement + Real Sword Combat vs Chaos Destructible Crates!
				if (TickCount >= 48 && TickCount < 82)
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
				else if (TickCount == 83 && TargetCrate.IsValid() && !TargetCrate->IsDestroyed())
				{
					// Position comfortably in sword reach (~120 cm) if obstacle slowed approach, then execute real LMB swings
					const FVector CrateLoc = TargetCrate->GetActorLocation();
					FVector ToPlayer = PlayerChar->GetActorLocation() - CrateLoc;
					ToPlayer.Z = 0.f;
					const FVector ApproachDir = ToPlayer.IsNearlyZero() ? FVector(1.f, 0.f, 0.f) : ToPlayer.GetSafeNormal();
					if (FVector::Dist2D(PlayerChar->GetActorLocation(), CrateLoc) > 145.f)
					{
						PlayerChar->SetActorLocation(CrateLoc + ApproachDir * 125.f + FVector(0.f, 0.f, 98.f), false, nullptr, ETeleportType::TeleportPhysics);
					}
					if (AController* Ctrl = PlayerChar->GetController())
					{
						const FVector EyeLoc = PlayerChar->GetActorLocation() + FVector(0.f, 0.f, 82.f);
						Ctrl->SetControlRotation((CrateLoc + FVector(0.f, 0.f, 28.f) - EyeLoc).Rotation());
					}
				}

				if (UAshenCombatComponent* Combat = PlayerChar->GetCombatComponent())
				{
					if (TickCount == 88 || TickCount == 104)
					{
						Combat->RequestAttackPressed();
					}
					else if (TickCount == 91 || TickCount == 107)
					{
						Combat->RequestAttackReleased();
						++SwingsTriggered;
					}
				}

				if (TickCount == 54)
				{
					FScreenshotRequest::RequestScreenshot(FPaths::Combine(ShotDir, TEXT("PIE_Step3_1P_IdleGrip.png")), false, false);
				}
				else if (TickCount == 109)
				{
					FScreenshotRequest::RequestScreenshot(FPaths::Combine(ShotDir, TEXT("PIE_Step3_1P_ArmedView.png")), false, false);
				}
				if (UAshenEquipmentComponent* Equip = PlayerChar->GetEquipmentComponent())
				{
					if (USkeletalMeshComponent* CloakComp = Equip->GetCloakMeshComp())
					{
						int32 NumCloths = 0;
						int32 NumDynamic = 0;
						for (const FClothingSimulationInstance& Inst : CloakComp->GetClothingSimulationInstances())
						{
							if (const IClothingSimulationInterface* Sim = Inst.GetClothingSimulation())
							{
								NumCloths += Sim->GetNumCloths();
								NumDynamic += Sim->GetNumDynamicParticles();
							}
						}
						if (NumCloths > 0 && NumDynamic > 0)
						{
							bCloakSimActive = true;
							CloakNumCloths = NumCloths;
							CloakDynamicParticles = NumDynamic;
						}
						if (TickCount == 20)
						{
							const USkeletalMesh* CloakSkm = CloakComp->GetSkeletalMeshAsset();
							UE_LOG(LogTemp, Display, TEXT("[PIE_CLOTH_DIAG] instances=%d cloths=%d dynamic=%d allow=%d disable=%d suspended=%d has_active=%d sim_map=%d"),
								CloakComp->GetClothingSimulationInstances().Num(), NumCloths, NumDynamic,
								CloakComp->GetAllowClothActors() ? 1 : 0,
								CloakComp->bDisableClothSimulation ? 1 : 0,
								CloakComp->IsClothingSimulationSuspended() ? 1 : 0,
								(CloakSkm && CloakSkm->HasActiveClothingAssets()) ? 1 : 0,
								CloakComp->GetCurrentClothingData_AnyThread().Num());
						}
						bCloakSimSuspended = CloakComp->IsClothingSimulationSuspended();

						// Measure real simulated Chaos Cloth particle motion in local component space (cm)
						const TMap<int32, FClothSimulData>& SimMap = CloakComp->GetCurrentClothingData_AnyThread();
						for (const TPair<int32, FClothSimulData>& Pair : SimMap)
						{
							const TArray<FVector3f, TAlignedHeapAllocator<16>>& Pos = Pair.Value.Positions;
							if (Pos.Num() > 0)
							{
								if (TickCount == 12 || BaselineClothPositions.Num() != Pos.Num())
								{
									BaselineClothPositions.SetNum(Pos.Num());
									for (int32 i = 0; i < Pos.Num(); ++i)
									{
										BaselineClothPositions[i] = FVector(Pos[i]);
									}
								}
								else if (TickCount >= 14 && TickCount <= 40)
								{
									for (int32 i = 0; i < Pos.Num(); ++i)
									{
										const float DeltaCm = static_cast<float>(FVector::Dist(FVector(Pos[i]), BaselineClothPositions[i]));
										MaxCloakParticleDeltaCm = FMath::Max(MaxCloakParticleDeltaCm, DeltaCm);
									}
								}
							}
							break;
						}
					}
				}

				// Track real live-PIE MetaHuman Face-to-Head weld accuracy while in 3P (head unhidden!) + Rival Knight!
				if (USkeletalMeshComponent* BodyMesh = PlayerChar->GetMesh())
				{
					if (USkeletalMesh* CurBodySkm = BodyMesh->GetSkeletalMeshAsset())
					{
						LastBodyMeshName = CurBodySkm->GetName();
						LastBodyMatCount = CurBodySkm->GetNumMaterials();
					}
					if (PlayerChar->IsThirdPersonMode() && TickCount >= 24 && !BodyMesh->IsBoneHiddenByName(TEXT("head")))
					{
						if (USkeletalMeshComponent* HeadComp = PlayerChar->GetFullBodyHeadMeshComp())
						{
							if (HeadComp->GetSkeletalMeshAsset() && HeadComp->GetBoneIndex(TEXT("head")) != INDEX_NONE && BodyMesh->GetBoneIndex(TEXT("head")) != INDEX_NONE)
							{
								const float HeadWeldDist = FVector::Dist(HeadComp->GetSocketLocation(TEXT("head")), BodyMesh->GetSocketLocation(TEXT("head")));
								MaxHeadSkullOffsetCm = FMath::Max(MaxHeadSkullOffsetCm, HeadWeldDist);
							}
						}
					}
				}
			}

			++TickCount;
			if (TickCount < 120)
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

			const int32 LookDevPresetCount = LookDevRig.IsValid() ? LookDevRig->Presets.Num() : 0;
			const bool bPlayerMutableActive = PlayerChar.IsValid() && PlayerChar->GetEquipmentComponent() && PlayerChar->GetEquipmentComponent()->IsUsingMutableRuntime();
			Test->TestTrue(TEXT("Live PIE has >= 2 lit AAshenTorchActors"), LitTorches.Num() >= 2);
			Test->TestTrue(TEXT("Live PIE torch light dynamically flickers (>0.2 cd range)"), FlickerRangeCd > 0.2f);
			Test->TestTrue(TEXT("Live PIE player character moved via real movement input (>25 cm)"), MovedCm > 25.f);
			Test->TestTrue(TEXT("Live PIE has Chaos destructible crates"), Crates.Num() >= 4);
			Test->TestTrue(TEXT("Live PIE sword sweeps damaged or shattered a Chaos crate"), (ShatteredCrates + DamagedCrates) >= 1);
			Test->TestTrue(TEXT("Live PIE has Gate 3 AAshenEnemyCharacter with valid mesh, anim instance & weapon"), ValidEnemyVisuals >= 1);
			Test->TestTrue(TEXT("Live PIE has Phase 2B AAshenLookDevRig with >= 4 Floor 1 presets loaded"), LookDevPresetCount >= 4);
			Test->TestTrue(TEXT("Live PIE Player EquipmentComponent has UE 5.9 Mutable runtime active"), bPlayerMutableActive);
			if (PlayerChar.IsValid() && PlayerChar->GetEquipmentComponent() && PlayerChar->GetEquipmentComponent()->GetLoadout().bCloak)
			{
				Test->TestTrue(TEXT("Live PIE Cloak component is attached & visible when bCloak=true"), PlayerChar->GetEquipmentComponent()->GetCloakMeshComp() != nullptr);
			}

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
				TEXT("  \"lookdev_presets_loaded\": %d,\n")
				TEXT("  \"mutable_active\": %s,\n")
				TEXT("  \"body_mesh_name\": \"%s\",\n")
				TEXT("  \"body_materials\": %d,\n")
				TEXT("  \"cloak_sim_active\": %s,\n")
				TEXT("  \"cloak_sim_suspended\": %s,\n")
				TEXT("  \"cloak_num_cloths\": %d,\n")
				TEXT("  \"cloak_dynamic_particles\": %d,\n")
				TEXT("  \"cloak_max_motion_cm\": %.2f,\n")
				TEXT("  \"max_head_skull_offset_cm\": %.2f,\n")
				TEXT("  \"pass\": %s\n")
				TEXT("}\n"),
				TickCount, AvgMs, P95Ms, P99Ms, AvgFps,
				LitTorches.Num(), FlickerRangeCd, MovedCm, SwingsTriggered,
				Crates.Num(), DamagedCrates, ShatteredCrates, SpawnedDebris,
				Enemies.Num(), AliveEnemies, ValidEnemyVisuals, LookDevPresetCount,
				bPlayerMutableActive ? TEXT("true") : TEXT("false"),
				*LastBodyMeshName, LastBodyMatCount,
				bCloakSimActive ? TEXT("true") : TEXT("false"),
				bCloakSimSuspended ? TEXT("true") : TEXT("false"),
				CloakNumCloths, CloakDynamicParticles, MaxCloakParticleDeltaCm,
				MaxHeadSkullOffsetCm,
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
		TWeakObjectPtr<AAshenLookDevRig> LookDevRig;
		FVector StartPlayerLoc = FVector::ZeroVector;
		float MinTorchCd = FLT_MAX;
		float MaxTorchCd = -FLT_MAX;
		float MaxHeadSkullOffsetCm = 0.f;
		FString LastBodyMeshName;
		int32 LastBodyMatCount = 0;
		bool bCloakSimActive = false;
		bool bCloakSimSuspended = false;
		int32 CloakNumCloths = 0;
		int32 CloakDynamicParticles = 0;
		float MaxCloakParticleDeltaCm = 0.f;
		TArray<FVector> BaselineClothPositions;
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

namespace AshenPIETestInternal
{
	/**
	 * Dedicated bright 6500K White-Light Live-PIE Character Audit on /Game/Maps/L_LookDevStudio.
	 * Spawns ONLY John (AAshenCharacter) under omnidirectional 6500K white light with MotionBlur=0
	 * and locked neutral exposure, capturing 12 razor-sharp live-PIE views (front, side, back,
	 * collar/waist/gloves, boots, scabbard, shield front & rear strap, live cloth motion, ROG swap,
	 * and 1P idle + mid-swing) directly into Saved/QA/WhiteLight/.
	 */
	class FAshenWhiteLightAuditCommand : public IAutomationLatentCommand
	{
	public:
		explicit FAshenWhiteLightAuditCommand(FAutomationTestBase* InTest)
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
					Test->AddError(TEXT("WhiteLightAudit: PIE world never became active"));
					return true;
				}
				return false;
			}

			if (!bSetupDone)
			{
				APlayerController* PC = PIEWorld->GetFirstPlayerController();
				if (!PC)
				{
					return false;
				}

				// Clear EVERY enemy, showcase skeletal actor, and HUD so ONLY John + neutral studio floor remain!
				TArray<AActor*> ToDestroy;
				for (TActorIterator<AActor> It(PIEWorld); It; ++It)
				{
					AActor* A = *It;
					if (!A || A == PC) { continue; }
					const FString ClsName = A->GetClass()->GetName();
					if (A->IsA<AAshenEnemyCharacter>() || ClsName.Contains(TEXT("SkeletalMeshActor")) || ClsName.Contains(TEXT("LookDev")) || ClsName.Contains(TEXT("Duel")) || ClsName.Contains(TEXT("PointLight")) || ClsName.Contains(TEXT("PostProcess")))
					{
						ToDestroy.Add(A);
					}
					else if (A->IsA<AStaticMeshActor>())
					{
						FVector Origin, Extent;
						A->GetActorBounds(false, Origin, Extent);
						// Preserve the big flat studio floor plane so John stands solidly on neutral grey ground!
						const bool bIsStudioFloor = (Extent.X > 250.f && Extent.Y > 250.f && Extent.Z < 80.f);
						if (!bIsStudioFloor)
						{
							A->SetActorHiddenInGame(true);
							A->SetActorEnableCollision(false);
						}
					}
				}
				for (AActor* A : ToDestroy)
				{
					if (A) { A->Destroy(); }
				}
				if (AHUD* Hud = PC->GetHUD())
				{
					Hud->bShowHUD = false;
				}

				for (TActorIterator<AAshenCharacter> It(PIEWorld); It; ++It)
				{
					PlayerChar = *It;
					break;
				}
				if (!PlayerChar.IsValid())
				{
					FActorSpawnParameters SP;
					SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
					PlayerChar = PIEWorld->SpawnActor<AAshenCharacter>(AAshenCharacter::StaticClass(), FVector(0.f, 0.f, 102.f), FRotator::ZeroRotator, SP);
					if (PlayerChar.IsValid())
					{
						PC->Possess(PlayerChar.Get());
					}
				}
				if (!PlayerChar.IsValid())
				{
					return false;
				}
				PlayerChar->SetActorLocationAndRotation(FVector(0.f, 0.f, 102.f), FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);

				// Spawn crisp, evenly balanced 6500K omnidirectional white-light studio rig around John (zero dark shadows, zero blown highlights!)
				auto SpawnWhiteLight = [&](const FVector& Loc, float IntensityCd, bool bShadows)
				{
					FActorSpawnParameters LSP;
					LSP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
					if (APointLight* PL = PIEWorld->SpawnActor<APointLight>(APointLight::StaticClass(), Loc, FRotator::ZeroRotator, LSP))
					{
						if (UPointLightComponent* Comp = PL->PointLightComponent)
						{
							Comp->SetMobility(EComponentMobility::Movable);
							Comp->SetLightColor(FLinearColor(1.0f, 1.0f, 1.0f));
							Comp->SetUseTemperature(true);
							Comp->SetTemperature(6500.f);
							Comp->SetIntensityUnits(ELightUnits::Candelas);
							Comp->SetIntensity(IntensityCd);
							Comp->SetAttenuationRadius(2000.f);
							Comp->SetSourceRadius(70.f);
							Comp->SetCastShadows(bShadows);
						}
					}
				};
				SpawnWhiteLight(FVector( 240.f,  110.f, 230.f), 26.f, true);   // Front-right key
				SpawnWhiteLight(FVector( 220.f, -150.f, 185.f), 19.f, false);  // Front-left fill (lights scabbard & shield!)
				SpawnWhiteLight(FVector(-210.f, -130.f, 200.f), 20.f, false);  // Rear-left fill (lights shield rear & cloak!)
				SpawnWhiteLight(FVector(-210.f,  130.f, 200.f), 18.f, false);  // Rear-right rim/fill
				SpawnWhiteLight(FVector(  60.f,    0.f, 340.f), 16.f, false);  // Overhead studio softbox
				SpawnWhiteLight(FVector( 140.f,    0.f,  55.f), 10.f, false);  // Low bounce for boots & inner shield

				// Unbound neutral PostProcessVolume: balanced manual exposure + ZERO motion blur for razor-sharp audit frames!
				FActorSpawnParameters PSP;
				PSP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				if (APostProcessVolume* PPV = PIEWorld->SpawnActor<APostProcessVolume>(APostProcessVolume::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, PSP))
				{
					PPV->bUnbound = true;
					PPV->Priority = 100.f;
					PPV->Settings.bOverride_AutoExposureMethod = true;
					PPV->Settings.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
					PPV->Settings.bOverride_AutoExposureBias = true;
					PPV->Settings.AutoExposureBias = 9.5f;
					PPV->Settings.bOverride_MotionBlurAmount = true;
					PPV->Settings.MotionBlurAmount = 0.0f;
					PPV->Settings.bOverride_BloomIntensity = true;
					PPV->Settings.BloomIntensity = 0.05f;
					PPV->Settings.bOverride_VignetteIntensity = true;
					PPV->Settings.VignetteIntensity = 0.0f;
				}

				// Dedicated sharp audit camera actor
				AuditCam = PIEWorld->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FVector(280.f, 0.f, 110.f), FRotator(0.f, 180.f, 0.f), PSP);
				if (AuditCam.IsValid() && AuditCam->GetCameraComponent())
				{
					AuditCam->GetCameraComponent()->SetFieldOfView(38.f);
				}

				// Ensure 3P mode so full body + head + gear render cleanly
				PlayerChar->SetThirdPersonMode(true, true);
				if (UAshenEquipmentComponent* Equip = PlayerChar->GetEquipmentComponent())
				{
					Equip->SetWeaponSheathed(true);
				}
				PC->SetViewTarget(AuditCam.Get());
				ShotDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("QA"), TEXT("WhiteLight"));
				IFileManager::Get().MakeDirectory(*ShotDir, true);
				bSetupDone = true;
			}

			APlayerController* PC = PIEWorld->GetFirstPlayerController();
			if (!PlayerChar.IsValid() || !PC || !AuditCam.IsValid())
			{
				Test->AddError(TEXT("WhiteLightAudit: Missing PlayerChar, PlayerController, or AuditCam"));
				return true;
			}

			auto AimCam = [&](const FVector& OffsetFromOrigin, const FVector& LookAtOffset, float Fov = 38.f)
			{
				const FVector Base = PlayerChar->GetActorLocation() - FVector(0.f, 0.f, 96.f); // feet at Z=Base.Z
				const FVector CamPos = Base + OffsetFromOrigin;
				const FVector Target = Base + LookAtOffset;
				AuditCam->SetActorLocationAndRotation(CamPos, (Target - CamPos).Rotation());
				if (AuditCam->GetCameraComponent())
				{
					AuditCam->GetCameraComponent()->SetFieldOfView(Fov);
				}
				PC->SetViewTarget(AuditCam.Get());
			};
			auto Snap = [&](const TCHAR* Name)
			{
				FScreenshotRequest::RequestScreenshot(FPaths::Combine(ShotDir, Name), false, false);
			};

			// Wait 20 ticks for UE 5.9 Mutable async mesh build (Body_3) + Chaos Cloth settle
			// ALL full-body cameras pull back to 395 cm (FOV 44 deg) so 100% of John (head-to-toes!) fits in frame!
			if (TickCount == 20)      { AimCam(FVector(395.f, 0.f, 102.f), FVector(0.f, 0.f, 96.f), 44.f); }
			else if (TickCount == 23) { Snap(TEXT("01_Front_MeshyGambeson.png")); }

			else if (TickCount == 26) { AimCam(FVector(55.f, -395.f, 102.f), FVector(0.f, 0.f, 96.f), 44.f); }
			else if (TickCount == 29) { Snap(TEXT("02_LeftSide_Scabbard_Glove.png")); }

			else if (TickCount == 32) { AimCam(FVector(-395.f, 0.f, 102.f), FVector(0.f, 0.f, 96.f), 44.f); }
			else if (TickCount == 35) { Snap(TEXT("03_Back_Cloak_Silhouette.png")); }

			else if (TickCount == 38) { AimCam(FVector(155.f, 0.f, 140.f), FVector(0.f, 0.f, 134.f), 36.f); }
			else if (TickCount == 41) { Snap(TEXT("04_Closeup_Collar_Waist_Hands.png")); }

			else if (TickCount == 44) { AimCam(FVector(215.f, 25.f, 36.f), FVector(0.f, 0.f, 28.f), 38.f); }
			else if (TickCount == 47) { Snap(TEXT("05_Closeup_Boots_Pants.png")); }

			else if (TickCount == 50) { AimCam(FVector(85.f, -150.f, 96.f), FVector(8.f, -18.f, 92.f), 36.f); }
			else if (TickCount == 53) { Snap(TEXT("06_Closeup_Scabbard_LeftHip.png")); }

			// Draw sword & shield in 3P (armed combat guard!) to inspect upright shield front & TRUE inside rear grip!
			else if (TickCount == 56)
			{
				if (UAshenEquipmentComponent* Equip = PlayerChar->GetEquipmentComponent())
				{
					Equip->SetWeaponSheathed(false);
				}
				AimCam(FVector(285.f, -135.f, 118.f), FVector(12.f, -12.f, 104.f), 42.f);
			}
			else if (TickCount == 62) { Snap(TEXT("07_Closeup_Shield_Front_3P.png")); }

			// TRUE inside rear view of the shield: aim directly from the shield's own rear normal (+Y) onto the forearm straps!
			else if (TickCount == 65)
			{
				if (UAshenEquipmentComponent* Equip = PlayerChar->GetEquipmentComponent())
				{
					if (USkeletalMeshComponent* CloakC = Equip->GetCloakMeshComp()) { CloakC->SetVisibility(false); }
				}
				if (USkeletalMeshComponent* BodyM = PlayerChar->GetMesh())
				{
					const FTransform ShXf = BodyM->GetSocketTransform(TEXT("shield_l_socket"), RTS_World);
					const FVector ShCenter = ShXf.GetLocation();
					// Rear oak & leather enarme straps face +Y in SM_Shield_KnightHeater_01 local space!
					const FVector RearDir = ShXf.GetUnitAxis(EAxis::Y);
					const FVector UpDir   = ShXf.GetUnitAxis(EAxis::X); // +X is vertical across forearm now!
					const FVector ArmDir  = -ShXf.GetUnitAxis(EAxis::Z); // -Z points elbow -> hand!
					const FVector CamPos  = ShCenter + RearDir * 32.f + UpDir * 48.f + ArmDir * 52.f;
					AuditCam->SetActorLocationAndRotation(CamPos, (ShCenter - CamPos).Rotation());
					if (AuditCam->GetCameraComponent()) { AuditCam->GetCameraComponent()->SetFieldOfView(42.f); }
					PC->SetViewTarget(AuditCam.Get());
				}
			}
			else if (TickCount == 68) { Snap(TEXT("08_Closeup_Shield_RearGrip_3P.png")); }

			// Run & sharp turn in bright white light to visually inspect live Chaos Cloth cloak motion!
			else if (TickCount >= 71 && TickCount <= 88)
			{
				if (TickCount == 71)
				{
					if (UAshenEquipmentComponent* Equip = PlayerChar->GetEquipmentComponent())
					{
						if (USkeletalMeshComponent* CloakC = Equip->GetCloakMeshComp()) { CloakC->SetVisibility(true); }
						Equip->SetWeaponSheathed(true);
					}
				}
				const FVector MoveDir = (TickCount < 80) ? FVector(1.f, 0.35f, 0.f).GetSafeNormal() : FVector(-0.35f, 1.f, 0.f).GetSafeNormal();
				PlayerChar->AddMovementInput(MoveDir, 1.0f);
				AimCam(FVector(-320.f, -185.f, 128.f), FVector(0.f, 0.f, 96.f), 44.f);
				if (TickCount == 85)
				{
					Snap(TEXT("09_Cloak_Motion_RunTurn.png"));
				}
			}

			// Swap live [J] to ROG Scout Tunic under crisp white light (full head-to-toe!)
			else if (TickCount == 92)
			{
				PlayerChar->SetActorLocationAndRotation(FVector(0.f, 0.f, 102.f), FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
				if (UAshenEquipmentComponent* Equip = PlayerChar->GetEquipmentComponent())
				{
					Equip->CycleChestAB(); // Meshy -> ROG_ScoutTunic
				}
				AimCam(FVector(395.f, 0.f, 102.f), FVector(0.f, 0.f, 96.f), 44.f);
			}
			else if (TickCount == 104) { Snap(TEXT("10_Front_ROGScout_MutableSwap.png")); }

			// Real 1P Idle & 1P Mid-Swing under bright white light!
			else if (TickCount == 108)
			{
				if (UAshenEquipmentComponent* Equip = PlayerChar->GetEquipmentComponent())
				{
					Equip->CycleChestAB(); // ROG -> None
					Equip->CycleChestAB(); // None -> Meshy
					Equip->SetWeaponSheathed(false);
				}
				PlayerChar->SetThirdPersonMode(false, true);
				PC->SetViewTarget(PlayerChar.Get());
				PC->SetControlRotation(FRotator(-6.f, 0.f, 0.f));
			}
			else if (TickCount == 114) { Snap(TEXT("11_1P_Idle_WhiteLight.png")); }
			else if (TickCount == 117)
			{
				if (UAshenCombatComponent* Combat = PlayerChar->GetCombatComponent())
				{
					Combat->RequestAttackPressed();
				}
			}
			else if (TickCount == 120)
			{
				if (UAshenCombatComponent* Combat = PlayerChar->GetCombatComponent())
				{
					Combat->RequestAttackReleased();
				}
			}
			else if (TickCount == 134) { Snap(TEXT("12_1P_MidSwing_WhiteLight.png")); }
			else if (TickCount == 138)
			{
				// Verify 1P look-down while weapons are DRAWN: camera must stay seated on neck/chest (NEVER detached behind shoulders!)
				PC->SetControlRotation(FRotator(-74.f, 0.f, 0.f));
			}
			else if (TickCount == 142) { Snap(TEXT("13_1P_LookDown_Armed_WhiteLight.png")); }
			else if (TickCount >= 146)
			{
				const bool bMut = PlayerChar->GetEquipmentComponent() && PlayerChar->GetEquipmentComponent()->IsUsingMutableRuntime();
				const FString BodyName = (PlayerChar->GetMesh() && PlayerChar->GetMesh()->GetSkeletalMeshAsset()) ? PlayerChar->GetMesh()->GetSkeletalMeshAsset()->GetName() : TEXT("None");
				UE_LOG(LogTemp, Display, TEXT("[WHITE_LIGHT_AUDIT] Complete: mutable=%d body=%s shots=%s"), bMut ? 1 : 0, *BodyName, *ShotDir);
				Test->TestTrue(TEXT("WhiteLightAudit: Mutable runtime active"), bMut);
				return true;
			}

			++TickCount;
			return false;
		}

	private:
		FAutomationTestBase* Test = nullptr;
		bool bSetupDone = false;
		int32 WaitTicks = 0;
		int32 TickCount = 0;
		FString ShotDir;
		TWeakObjectPtr<AAshenCharacter> PlayerChar;
		TWeakObjectPtr<ACameraActor> AuditCam;
	};
	class FAshenWhiteLightCloakAuditCommand : public IAutomationLatentCommand
	{
	public:
		explicit FAshenWhiteLightCloakAuditCommand(FAutomationTestBase* InTest) : Test(InTest) {}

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
					Test->AddError(TEXT("WhiteLightCloakAudit: PIE world never became active"));
					return true;
				}
				return false;
			}

			if (!bSetupDone)
			{
				APlayerController* PC = PIEWorld->GetFirstPlayerController();
				if (!PC) { return false; }

				TArray<AActor*> ToDestroy;
				for (TActorIterator<AActor> It(PIEWorld); It; ++It)
				{
					AActor* A = *It;
					if (!A || A == PC) { continue; }
					const FString ClsName = A->GetClass()->GetName();
					if (A->IsA<AAshenEnemyCharacter>() || ClsName.Contains(TEXT("SkeletalMeshActor")) || ClsName.Contains(TEXT("LookDev")) || ClsName.Contains(TEXT("Duel")) || ClsName.Contains(TEXT("PointLight")) || ClsName.Contains(TEXT("PostProcess")))
					{
						ToDestroy.Add(A);
					}
					else if (A->IsA<AStaticMeshActor>())
					{
						FVector Origin, Extent;
						A->GetActorBounds(false, Origin, Extent);
						const bool bIsStudioFloor = (Extent.X > 250.f && Extent.Y > 250.f && Extent.Z < 80.f);
						if (!bIsStudioFloor)
						{
							A->SetActorHiddenInGame(true);
							A->SetActorEnableCollision(false);
						}
					}
				}
				for (AActor* A : ToDestroy)
				{
					if (A) { A->Destroy(); }
				}
				if (AHUD* Hud = PC->GetHUD()) { Hud->bShowHUD = false; }

				for (TActorIterator<AAshenCharacter> It(PIEWorld); It; ++It)
				{
					PlayerChar = *It;
					break;
				}
				if (!PlayerChar.IsValid())
				{
					FActorSpawnParameters SP;
					SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
					PlayerChar = PIEWorld->SpawnActor<AAshenCharacter>(AAshenCharacter::StaticClass(), FVector(0.f, 0.f, 102.f), FRotator::ZeroRotator, SP);
					if (PlayerChar.IsValid()) { PC->Possess(PlayerChar.Get()); }
				}
				if (!PlayerChar.IsValid()) { return false; }
				PlayerChar->SetActorLocationAndRotation(FVector(0.f, 0.f, 102.f), FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);

				auto SpawnWhiteLight = [&](const FVector& Loc, float Intensity, bool bShadow)
				{
					FActorSpawnParameters PSP;
					PSP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
					if (APointLight* PL = PIEWorld->SpawnActor<APointLight>(APointLight::StaticClass(), Loc, FRotator::ZeroRotator, PSP))
					{
						if (UPointLightComponent* PLC = PL->PointLightComponent)
						{
							PLC->SetMobility(EComponentMobility::Movable);
							PLC->SetIntensityUnits(ELightUnits::Candelas);
							PLC->SetIntensity(Intensity);
							PLC->SetAttenuationRadius(1800.f);
							PLC->SetSourceRadius(65.f);
							PLC->SetLightColor(FLinearColor::White);
							PLC->SetCastShadows(bShadow);
						}
					}
				};
				SpawnWhiteLight(FVector( 240.f,  130.f, 200.f), 26.f, true);
				SpawnWhiteLight(FVector( 220.f, -150.f, 190.f), 19.f, false);
				SpawnWhiteLight(FVector(-220.f, -130.f, 205.f), 22.f, false);
				SpawnWhiteLight(FVector(-220.f,  130.f, 205.f), 20.f, false);
				SpawnWhiteLight(FVector(  40.f,    0.f, 340.f), 16.f, false);

				FActorSpawnParameters PSP;
				PSP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				if (APostProcessVolume* PPV = PIEWorld->SpawnActor<APostProcessVolume>(APostProcessVolume::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, PSP))
				{
					PPV->bUnbound = true;
					PPV->Priority = 100.f;
					PPV->Settings.bOverride_AutoExposureMethod = true;
					PPV->Settings.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
					PPV->Settings.bOverride_AutoExposureBias = true;
					PPV->Settings.AutoExposureBias = 9.5f;
					PPV->Settings.bOverride_MotionBlurAmount = true;
					PPV->Settings.MotionBlurAmount = 0.0f;
					PPV->Settings.bOverride_BloomIntensity = true;
					PPV->Settings.BloomIntensity = 0.05f;
					PPV->Settings.bOverride_VignetteIntensity = true;
					PPV->Settings.VignetteIntensity = 0.0f;
				}

				AuditCam = PIEWorld->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FVector(380.f, 0.f, 110.f), FRotator(0.f, 180.f, 0.f), PSP);
				PlayerChar->SetThirdPersonMode(true, true);
				if (UAshenEquipmentComponent* Equip = PlayerChar->GetEquipmentComponent())
				{
					Equip->SetWeaponSheathed(true);
				}
				PC->SetViewTarget(AuditCam.Get());
				ShotDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("QA"), TEXT("CloakAudit"));
				IFileManager::Get().MakeDirectory(*ShotDir, true);
				bSetupDone = true;
			}

			APlayerController* PC = PIEWorld->GetFirstPlayerController();
			if (!PlayerChar.IsValid() || !PC || !AuditCam.IsValid())
			{
				Test->AddError(TEXT("WhiteLightCloakAudit: Missing PlayerChar, PlayerController, or AuditCam"));
				return true;
			}

			auto AimCam = [&](const FVector& OffsetFromOrigin, const FVector& LookAtOffset, float Fov = 42.f)
			{
				const FVector Base = PlayerChar->GetActorLocation() - FVector(0.f, 0.f, 96.f);
				const FVector CamPos = Base + OffsetFromOrigin;
				const FVector Target = Base + LookAtOffset;
				AuditCam->SetActorLocationAndRotation(CamPos, (Target - CamPos).Rotation());
				if (AuditCam->GetCameraComponent()) { AuditCam->GetCameraComponent()->SetFieldOfView(Fov); }
				PC->SetViewTarget(AuditCam.Get());
			};
			auto Snap = [&](const TCHAR* Name)
			{
				FScreenshotRequest::RequestScreenshot(FPaths::Combine(ShotDir, Name), false, false);
			};

			// Wait 30 ticks so Mutable compiles & heavy-wool Chaos Cloth settles completely under gravity!
			if (TickCount == 30)      { AimCam(FVector(380.f, 0.f, 110.f), FVector(0.f, 0.f, 108.f), 42.f); }
			else if (TickCount == 33) { Snap(TEXT("01_Cloak_Rest_Front.png")); }

			else if (TickCount == 36) { AimCam(FVector(25.f, -380.f, 108.f), FVector(-10.f, 0.f, 104.f), 42.f); }
			else if (TickCount == 39) { Snap(TEXT("02_Cloak_Rest_LeftProfile.png")); }

			else if (TickCount == 42) { AimCam(FVector(-380.f, 0.f, 108.f), FVector(0.f, 0.f, 104.f), 42.f); }
			else if (TickCount == 45) { Snap(TEXT("03_Cloak_Rest_Back.png")); }

			else if (TickCount == 48) { AimCam(FVector(-165.f, 18.f, 148.f), FVector(0.f, 0.f, 138.f), 36.f); }
			else if (TickCount == 51) { Snap(TEXT("04_Cloak_Closeup_BackShoulders.png")); }

			// Multi-frame temporal sequence: Rest -> StartRun -> MidRun -> SharpTurn -> Stop -> Settle!
			else if (TickCount >= 55 && TickCount <= 130)
			{
				if (TickCount >= 58 && TickCount <= 76)
				{
					PlayerChar->AddMovementInput(FVector(1.f, 0.25f, 0.f).GetSafeNormal(), 1.0f);
				}
				else if (TickCount > 76 && TickCount <= 96)
				{
					PlayerChar->AddMovementInput(FVector(-0.35f, 1.f, 0.f).GetSafeNormal(), 1.0f);
				}
				// Ticks 97..130: stopped — verify heavy wool settles smoothly without oscillating/freaking out!
				AimCam(FVector(-295.f, -195.f, 128.f), FVector(0.f, 0.f, 102.f), 44.f);
				if (TickCount == 57)       { Snap(TEXT("strip_01_rest.png")); }
				else if (TickCount == 66)  { Snap(TEXT("strip_02_run_start.png")); }
				else if (TickCount == 76)  { Snap(TEXT("strip_03_run_mid.png")); }
				else if (TickCount == 88)  { Snap(TEXT("strip_04_sharp_turn.png")); }
				else if (TickCount == 104) { Snap(TEXT("strip_05_stop.png")); }
				else if (TickCount == 126) { Snap(TEXT("strip_06_settled.png")); }
			}

			// Sleeveless ROG Scout Tunic swap check (verify zero cardboard wings & zero chain clipping)
			else if (TickCount == 134)
			{
				PlayerChar->SetActorLocationAndRotation(FVector(0.f, 0.f, 102.f), FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
				if (UAshenEquipmentComponent* Equip = PlayerChar->GetEquipmentComponent())
				{
					Equip->CycleChestAB(); // Meshy -> ROGScoutTunic
				}
				AimCam(FVector(380.f, 0.f, 110.f), FVector(0.f, 0.f, 108.f), 42.f);
			}
			else if (TickCount == 146) { Snap(TEXT("05_Cloak_ROGScout_Front.png")); }
			else if (TickCount >= 150)
			{
				UE_LOG(LogTemp, Display, TEXT("[WHITE_LIGHT_CLOAK_AUDIT] Complete: shots=%s"), *ShotDir);
				return true;
			}

			++TickCount;
			return false;
		}

	private:
		FAutomationTestBase* Test = nullptr;
		bool bSetupDone = false;
		int32 WaitTicks = 0;
		int32 TickCount = 0;
		FString ShotDir;
		TWeakObjectPtr<AAshenCharacter> PlayerChar;
		TWeakObjectPtr<ACameraActor> AuditCam;
	};
	class FAshenWhiteLight1PGripAuditCommand : public IAutomationLatentCommand
	{
	public:
		explicit FAshenWhiteLight1PGripAuditCommand(FAutomationTestBase* InTest) : Test(InTest) {}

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
					Test->AddError(TEXT("WhiteLight1PGripAudit: PIE world never became active"));
					return true;
				}
				return false;
			}

			if (!bSetupDone)
			{
				APlayerController* PC = PIEWorld->GetFirstPlayerController();
				if (!PC) { return false; }

				TArray<AActor*> ToDestroy;
				for (TActorIterator<AActor> It(PIEWorld); It; ++It)
				{
					AActor* A = *It;
					if (!A || A == PC) { continue; }
					const FString ClsName = A->GetClass()->GetName();
					if (A->IsA<AAshenEnemyCharacter>() || ClsName.Contains(TEXT("SkeletalMeshActor")) || ClsName.Contains(TEXT("LookDev")) || ClsName.Contains(TEXT("Duel")) || ClsName.Contains(TEXT("PointLight")) || ClsName.Contains(TEXT("PostProcess")))
					{
						ToDestroy.Add(A);
					}
					else if (A->IsA<AStaticMeshActor>())
					{
						FVector Origin, Extent;
						A->GetActorBounds(false, Origin, Extent);
						const bool bIsStudioFloor = (Extent.X > 250.f && Extent.Y > 250.f && Extent.Z < 80.f);
						if (!bIsStudioFloor)
						{
							A->SetActorHiddenInGame(true);
							A->SetActorEnableCollision(false);
						}
					}
				}
				for (AActor* A : ToDestroy) { if (A) { A->Destroy(); } }
				if (AHUD* Hud = PC->GetHUD()) { Hud->bShowHUD = false; }

				for (TActorIterator<AAshenCharacter> It(PIEWorld); It; ++It) { PlayerChar = *It; break; }
				if (!PlayerChar.IsValid())
				{
					FActorSpawnParameters SP;
					SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
					PlayerChar = PIEWorld->SpawnActor<AAshenCharacter>(AAshenCharacter::StaticClass(), FVector(0.f, 0.f, 102.f), FRotator::ZeroRotator, SP);
					if (PlayerChar.IsValid()) { PC->Possess(PlayerChar.Get()); }
				}
				if (!PlayerChar.IsValid()) { return false; }
				PlayerChar->SetActorLocationAndRotation(FVector(0.f, 0.f, 102.f), FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);

				auto SpawnWhiteLight = [&](const FVector& Loc, float Intensity)
				{
					FActorSpawnParameters PSP;
					PSP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
					if (APointLight* PL = PIEWorld->SpawnActor<APointLight>(APointLight::StaticClass(), Loc, FRotator::ZeroRotator, PSP))
					{
						if (UPointLightComponent* PLC = PL->PointLightComponent)
						{
							PLC->SetMobility(EComponentMobility::Movable);
							PLC->SetIntensityUnits(ELightUnits::Candelas);
							PLC->SetIntensity(Intensity);
							PLC->SetAttenuationRadius(1800.f);
							PLC->SetSourceRadius(65.f);
							PLC->SetLightColor(FLinearColor::White);
							PLC->SetCastShadows(false);
						}
					}
				};
				SpawnWhiteLight(FVector( 160.f,  100.f, 200.f), 26.f);
				SpawnWhiteLight(FVector( 160.f, -100.f, 200.f), 22.f);
				SpawnWhiteLight(FVector( -80.f,    0.f, 230.f), 18.f);

				FActorSpawnParameters PSP;
				PSP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				if (APostProcessVolume* PPV = PIEWorld->SpawnActor<APostProcessVolume>(APostProcessVolume::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, PSP))
				{
					PPV->bUnbound = true;
					PPV->Priority = 100.f;
					PPV->Settings.bOverride_AutoExposureMethod = true;
					PPV->Settings.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
					PPV->Settings.bOverride_AutoExposureBias = true;
					PPV->Settings.AutoExposureBias = 9.5f;
					PPV->Settings.bOverride_MotionBlurAmount = true;
					PPV->Settings.MotionBlurAmount = 0.0f;
					PPV->Settings.bOverride_BloomIntensity = true;
					PPV->Settings.BloomIntensity = 0.05f;
					PPV->Settings.bOverride_VignetteIntensity = true;
					PPV->Settings.VignetteIntensity = 0.0f;
				}

				if (UAshenEquipmentComponent* Equip = PlayerChar->GetEquipmentComponent())
				{
					Equip->SetWeaponSheathed(false);
				}
				PlayerChar->SetThirdPersonMode(false, true);
				PC->SetViewTarget(PlayerChar.Get());
				PC->SetControlRotation(FRotator(-6.f, 0.f, 0.f));
				ShotDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("QA"), TEXT("1PGripAudit"));
				IFileManager::Get().MakeDirectory(*ShotDir, true);
				bSetupDone = true;
			}

			APlayerController* PC = PIEWorld->GetFirstPlayerController();
			if (!PlayerChar.IsValid() || !PC)
			{
				Test->AddError(TEXT("WhiteLight1PGripAudit: Missing PlayerChar or PlayerController"));
				return true;
			}
			auto Snap = [&](const TCHAR* Name)
			{
				FScreenshotRequest::RequestScreenshot(FPaths::Combine(ShotDir, Name), false, false);
			};

			if (TickCount == 18)      { Snap(TEXT("01_1P_Idle_Grip.png")); }
			else if (TickCount == 22)
			{
				if (UAshenCombatComponent* Combat = PlayerChar->GetCombatComponent())
				{
					Combat->RequestAttackPressed();
				}
			}
			else if (TickCount == 25)
			{
				if (UAshenCombatComponent* Combat = PlayerChar->GetCombatComponent())
				{
					Combat->RequestAttackReleased();
				}
			}
			else if (TickCount == 34) { Snap(TEXT("02_1P_MidSwing_Grip.png")); }
			else if (TickCount == 42) { Snap(TEXT("03_1P_FollowThrough_Grip.png")); }
			else if (TickCount >= 48)
			{
				UE_LOG(LogTemp, Display, TEXT("[WHITE_LIGHT_1P_GRIP_AUDIT] Complete: shots=%s"), *ShotDir);
				return true;
			}
			++TickCount;
			return false;
		}

	private:
		FAutomationTestBase* Test = nullptr;
		bool bSetupDone = false;
		int32 WaitTicks = 0;
		int32 TickCount = 0;
		FString ShotDir;
		TWeakObjectPtr<AAshenCharacter> PlayerChar;
	};
	class FAshenWhiteLightShieldGlovesAuditCommand : public IAutomationLatentCommand
	{
	public:
		explicit FAshenWhiteLightShieldGlovesAuditCommand(FAutomationTestBase* InTest) : Test(InTest) {}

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
					Test->AddError(TEXT("WhiteLightShieldGlovesAudit: PIE world never became active"));
					return true;
				}
				return false;
			}

			if (!bSetupDone)
			{
				APlayerController* PC = PIEWorld->GetFirstPlayerController();
				if (!PC) { return false; }

				TArray<AActor*> ToDestroy;
				for (TActorIterator<AActor> It(PIEWorld); It; ++It)
				{
					AActor* A = *It;
					if (!A || A == PC) { continue; }
					const FString ClsName = A->GetClass()->GetName();
					if (A->IsA<AAshenEnemyCharacter>() || ClsName.Contains(TEXT("SkeletalMeshActor")) || ClsName.Contains(TEXT("LookDev")) || ClsName.Contains(TEXT("Duel")) || ClsName.Contains(TEXT("PointLight")) || ClsName.Contains(TEXT("PostProcess")))
					{
						ToDestroy.Add(A);
					}
					else if (A->IsA<AStaticMeshActor>())
					{
						FVector Origin, Extent;
						A->GetActorBounds(false, Origin, Extent);
						if (!(Extent.X > 250.f && Extent.Y > 250.f && Extent.Z < 80.f))
						{
							A->SetActorHiddenInGame(true);
							A->SetActorEnableCollision(false);
						}
					}
				}
				for (AActor* A : ToDestroy) { if (A) { A->Destroy(); } }
				if (AHUD* Hud = PC->GetHUD()) { Hud->bShowHUD = false; }

				for (TActorIterator<AAshenCharacter> It(PIEWorld); It; ++It) { PlayerChar = *It; break; }
				if (!PlayerChar.IsValid())
				{
					FActorSpawnParameters SP;
					SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
					PlayerChar = PIEWorld->SpawnActor<AAshenCharacter>(AAshenCharacter::StaticClass(), FVector(0.f, 0.f, 102.f), FRotator::ZeroRotator, SP);
					if (PlayerChar.IsValid()) { PC->Possess(PlayerChar.Get()); }
				}
				if (!PlayerChar.IsValid()) { return false; }
				PlayerChar->SetActorLocationAndRotation(FVector(0.f, 0.f, 102.f), FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);

				auto SpawnWhiteLight = [&](const FVector& Loc, float Intensity)
				{
					FActorSpawnParameters PSP;
					PSP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
					if (APointLight* PL = PIEWorld->SpawnActor<APointLight>(APointLight::StaticClass(), Loc, FRotator::ZeroRotator, PSP))
					{
						if (UPointLightComponent* PLC = PL->PointLightComponent)
						{
							PLC->SetMobility(EComponentMobility::Movable);
							PLC->SetIntensityUnits(ELightUnits::Candelas);
							PLC->SetIntensity(Intensity);
							PLC->SetAttenuationRadius(1800.f);
							PLC->SetSourceRadius(65.f);
							PLC->SetLightColor(FLinearColor::White);
							PLC->SetCastShadows(false);
						}
					}
				};
				SpawnWhiteLight(FVector( 220.f,  120.f, 200.f), 26.f);
				SpawnWhiteLight(FVector( 220.f, -150.f, 190.f), 22.f);
				SpawnWhiteLight(FVector(-210.f, -130.f, 200.f), 22.f);
				SpawnWhiteLight(FVector(-210.f,  130.f, 200.f), 20.f);
				SpawnWhiteLight(FVector(  60.f,    0.f, 340.f), 16.f);

				FActorSpawnParameters PSP;
				PSP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				if (APostProcessVolume* PPV = PIEWorld->SpawnActor<APostProcessVolume>(APostProcessVolume::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, PSP))
				{
					PPV->bUnbound = true;
					PPV->Priority = 100.f;
					PPV->Settings.bOverride_AutoExposureMethod = true;
					PPV->Settings.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
					PPV->Settings.bOverride_AutoExposureBias = true;
					PPV->Settings.AutoExposureBias = 9.5f;
					PPV->Settings.bOverride_MotionBlurAmount = true;
					PPV->Settings.MotionBlurAmount = 0.0f;
					PPV->Settings.bOverride_BloomIntensity = true;
					PPV->Settings.BloomIntensity = 0.05f;
					PPV->Settings.bOverride_VignetteIntensity = true;
					PPV->Settings.VignetteIntensity = 0.0f;
				}

				AuditCam = PIEWorld->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FVector(280.f, 0.f, 110.f), FRotator(0.f, 180.f, 0.f), PSP);
				PlayerChar->SetThirdPersonMode(true, true);
				if (UAshenEquipmentComponent* Equip = PlayerChar->GetEquipmentComponent())
				{
					Equip->SetWeaponSheathed(false); // Armed 3P combat guard
				}
				PC->SetViewTarget(AuditCam.Get());
				ShotDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("QA"), TEXT("ShieldGlovesAudit"));
				IFileManager::Get().MakeDirectory(*ShotDir, true);
				bSetupDone = true;
			}

			APlayerController* PC = PIEWorld->GetFirstPlayerController();
			if (!PlayerChar.IsValid() || !PC || !AuditCam.IsValid())
			{
				Test->AddError(TEXT("WhiteLightShieldGlovesAudit: Missing PlayerChar, PlayerController, or AuditCam"));
				return true;
			}
			auto Snap = [&](const TCHAR* Name)
			{
				FScreenshotRequest::RequestScreenshot(FPaths::Combine(ShotDir, Name), false, false);
			};
			auto AimWorld = [&](const FVector& CamPos, const FVector& LookTarget, float Fov = 38.f)
			{
				AuditCam->SetActorLocationAndRotation(CamPos, (LookTarget - CamPos).Rotation());
				if (AuditCam->GetCameraComponent()) { AuditCam->GetCameraComponent()->SetFieldOfView(Fov); }
				PC->SetViewTarget(AuditCam.Get());
			};

			// 1. Front 3/4 view of armed shield + sword stance
			if (TickCount == 24)
			{
				const FVector Base = PlayerChar->GetActorLocation() - FVector(0.f, 0.f, 96.f);
				AimWorld(Base + FVector(255.f, -125.f, 122.f), Base + FVector(10.f, -8.f, 108.f), 40.f);
			}
			else if (TickCount == 27) { Snap(TEXT("01_Closeup_ShieldFront_3P.png")); }

			// 2. TRUE inside rear view of upright shield forearm strap + vertical leather handle + gloved left fist!
			else if (TickCount == 30)
			{
				if (USkeletalMeshComponent* BodyM = PlayerChar->GetMesh())
				{
					const FTransform ShXf = BodyM->GetSocketTransform(TEXT("shield_l_socket"), RTS_World);
					const FVector ShCenter = ShXf.GetLocation();
					const FVector RearDir = ShXf.GetUnitAxis(EAxis::Y);  // Inward toward wearer's chest/palm
					const FVector UpDir   = ShXf.GetUnitAxis(EAxis::Z);  // Arched top UP
					const FVector ArmDir  = ShXf.GetUnitAxis(EAxis::X);  // Elbow -> hand
					AimWorld(ShCenter + RearDir * 44.f + UpDir * 24.f + ArmDir * 26.f, ShCenter + RearDir * 6.f, 40.f);
				}
			}
			else if (TickCount == 33) { Snap(TEXT("02_Closeup_ShieldRearGrip_3P.png")); }

			// 3. Direct closeup on gloved RIGHT hand holding the longsword hilt!
			else if (TickCount == 36)
			{
				if (USkeletalMeshComponent* BodyM = PlayerChar->GetMesh())
				{
					const FTransform HandXf = BodyM->GetSocketTransform(TEXT("weapon_r_socket"), RTS_World);
					const FVector HPos = HandXf.GetLocation();
					AimWorld(HPos + FVector(38.f, 24.f, 14.f), HPos + FVector(0.f, 0.f, 2.f), 32.f);
				}
			}
			else if (TickCount == 39) { Snap(TEXT("03_Closeup_SwordGrip_RightGlove_3P.png")); }

			// 4. Close-up on relaxed hanging gloved left hand (sheathed idle) to verify ZERO finger/thumb-web seam!
			else if (TickCount == 42)
			{
				if (UAshenEquipmentComponent* Equip = PlayerChar->GetEquipmentComponent())
				{
					Equip->SetWeaponSheathed(true);
				}
			}
			else if (TickCount == 50)
			{
				if (USkeletalMeshComponent* BodyM = PlayerChar->GetMesh())
				{
					const FVector LHand = BodyM->GetSocketLocation(TEXT("hand_l"));
					AimWorld(LHand + FVector(28.f, -42.f, 8.f), LHand + FVector(0.f, 0.f, -4.f), 32.f);
				}
			}
			else if (TickCount == 53) { Snap(TEXT("04_Closeup_LeftGlove_Clean_3P.png")); }
			else if (TickCount >= 57)
			{
				UE_LOG(LogTemp, Display, TEXT("[WHITE_LIGHT_SHIELD_GLOVES_AUDIT] Complete: shots=%s"), *ShotDir);
				return true;
			}
			++TickCount;
			return false;
		}

	private:
		FAutomationTestBase* Test = nullptr;
		bool bSetupDone = false;
		int32 WaitTicks = 0;
		int32 TickCount = 0;
		FString ShotDir;
		TWeakObjectPtr<AAshenCharacter> PlayerChar;
		TWeakObjectPtr<ACameraActor> AuditCam;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenWhiteLightCharacterAuditTest,
	"AshenPIE.WhiteLightCharacterAudit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAshenWhiteLightCharacterAuditTest::RunTest(const FString& Parameters)
{
	if (!AutomationOpenMap(TEXT("/Game/Maps/L_LookDevStudio")))
	{
		AddError(TEXT("Failed to open /Game/Maps/L_LookDevStudio for white-light audit"));
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(AshenPIETestInternal::FAshenWhiteLightAuditCommand(this));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenWhiteLightCloakAuditTest,
	"AshenPIE.WhiteLightCloakAudit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAshenWhiteLightCloakAuditTest::RunTest(const FString& Parameters)
{
	if (!AutomationOpenMap(TEXT("/Game/Maps/L_LookDevStudio")))
	{
		AddError(TEXT("Failed to open /Game/Maps/L_LookDevStudio for white-light cloak audit"));
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(AshenPIETestInternal::FAshenWhiteLightCloakAuditCommand(this));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenWhiteLight1PGripAuditTest,
	"AshenPIE.WhiteLight1PGripAudit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAshenWhiteLight1PGripAuditTest::RunTest(const FString& Parameters)
{
	if (!AutomationOpenMap(TEXT("/Game/Maps/L_LookDevStudio")))
	{
		AddError(TEXT("Failed to open /Game/Maps/L_LookDevStudio for 1P grip audit"));
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(AshenPIETestInternal::FAshenWhiteLight1PGripAuditCommand(this));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenWhiteLightShieldGlovesAuditTest,
	"AshenPIE.WhiteLightShieldGlovesAudit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAshenWhiteLightShieldGlovesAuditTest::RunTest(const FString& Parameters)
{
	if (!AutomationOpenMap(TEXT("/Game/Maps/L_LookDevStudio")))
	{
		AddError(TEXT("Failed to open /Game/Maps/L_LookDevStudio for shield & gloves audit"));
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(AshenPIETestInternal::FAshenWhiteLightShieldGlovesAuditCommand(this));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
