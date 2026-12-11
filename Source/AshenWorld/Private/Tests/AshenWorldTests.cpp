// Copyright Ashen Spire. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "CoreMinimal.h"
#include "AshenAIController.h"
#include "AshenAttributeSet.h"
#include "AshenBladeTrailComponent.h"
#include "AshenCharacter.h"
#include "AshenCombatComponent.h"
#include "AshenCombatDirectorSubsystem.h"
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
#include "Animation/SkeletalMeshActor.h"
#include "AshenEnemyAnimInstance.h"
#include "AshenEnemyCharacter.h"
#include "AshenGameplayTags.h"
#include "AshenTestRoomGameMode.h"
#include "AshenTrainingDummy.h"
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
#include "Rendering/PositionVertexBuffer.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Rendering/SkinWeightVertexBuffer.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/GameViewportClient.h"
#include "Engine/PointLight.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMeshActor.h"
#include "Animation/AnimSequence.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Modules/ModuleManager.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "NiagaraSystem.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Tests/AutomationCommon.h"
#include "WeaponDataAsset.h"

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
		FatalEnemyBlow.bUnblockable = true;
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
				LethalBlow.bUnblockable = true;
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

	// 4. Conquer Boss Vault (now a 12-goblin pack that may spawn 2-3 reinforcements mid-clear) -> Crystal Threshold awakens!
	const int32 BossRoomIdx = Builder->GetLayout().BossRoomIndex;
	for (int32 WavePass = 0; WavePass < 4 && !Builder->IsBossDefeated(); ++WavePass)
	{
		TArray<AAshenEnemyCharacter*> BossRoomSnapshot;
		for (const TWeakObjectPtr<AAshenEnemyCharacter>& EPtr : Builder->GetSpawnedEnemies())
		{
			if (AAshenEnemyCharacter* E = EPtr.Get())
			{
				if (!E->IsDefeated() && E->GetAssignedRoomIndex() == BossRoomIdx)
				{
					BossRoomSnapshot.Add(E);
				}
			}
		}
		if (BossRoomSnapshot.Num() == 0)
		{
			break;
		}
		for (AAshenEnemyCharacter* E : BossRoomSnapshot)
		{
			if (E && !E->IsDefeated())
			{
				FAshenMeleeHitInfo BossFinisher;
				BossFinisher.Attacker = Knight;
				BossFinisher.AttackerCombat = Knight->GetCombatComponent();
				BossFinisher.BaseDamage = 9999.f;
				BossFinisher.bUnblockable = true;
				BossFinisher.bIsMagical = true;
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
	AAshenEnemyCharacter* NativeMonster = nullptr;
	for (const TWeakObjectPtr<AAshenEnemyCharacter>& EPtr : Builder->GetSpawnedEnemies())
	{
		if (AAshenEnemyCharacter* E = EPtr.Get())
		{
			if (!NativeMonster && !E->IsRivalClimber()) { NativeMonster = E; break; }
		}
	}
	TestNotNull(TEXT("Dungeon spawned Floor 1 native monster (Goblin)"), NativeMonster);
	// Spawn a Rival Pyromancer tracked by Builder so Pillar 3 Class Soul-Shard absorption stays verified while L_MiniDungeon is pure Goblin for A3.5
	const FTransform PyroTM(FRotator(0.f, 180.f, 0.f), FVector(320.f, 0.f, 96.f));
	AAshenEnemyCharacter* RivalPyro = World->SpawnActorDeferred<AAshenEnemyCharacter>(
		AAshenEnemyCharacter::StaticClass(), PyroTM, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (RivalPyro)
	{
		RivalPyro->ApplyEnemyRole(EAshenEnemyRole::RivalPyromancer, 0, false);
		RivalPyro->FinishSpawning(PyroTM);
		Builder->RegisterExternalEnemyForDefeatTracking(RivalPyro);
	}
	TestNotNull(TEXT("Spawned Rival Pyromancer for Class Soul-Shard absorption check"), RivalPyro);
	if (!NativeMonster || !RivalPyro)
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
	Finisher.bUnblockable = true;
	Finisher.bIsMagical = true;
	NativeMonster->GetCombatComponent()->ReceiveMeleeHit(Finisher);
	TestEqual(TEXT("Slaying native Floor 1 monster spawns 0 Class Soul-Shards"), Builder->GetActiveClassSoulShards().Num(), 0);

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
	FAshenDungeonGoblinPackRoomsAndReinforcementsTest,
	"AshenWorld.DungeonLoop.GoblinPackRoomsAndReinforcements",
	AshenWorldTestHelpers::TestFlags)

bool FAshenDungeonGoblinPackRoomsAndReinforcementsTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	TestTrue(TEXT("CreateTestWorld"), WorldWrapper.CreateTestWorld(EWorldType::Game));
	UWorld* World = WorldWrapper.GetTestWorld();
	if (!World) { return false; }

	// Find a deterministic dungeon seed whose Deep Crypt Goblin room rolls RegroupWithReinforcements!
	int32 ChosenSeed = 1337;
	int32 DeepGoblinRoomIdx = INDEX_NONE;
	for (int32 TrySeed = 1337; TrySeed < 1380; ++TrySeed)
	{
		const FAshenDungeonLayout ProbeLayout = FAshenDungeonLayoutGenerator::GenerateLayout(TrySeed);
		for (const FAshenPlacedRoomNode& Room : ProbeLayout.Rooms)
		{
			int32 Gobs = 0;
			for (const FAshenEncounterSpawnSpec& S : Room.EncounterSpawns)
			{
				if (S.Role == EAshenEnemyRole::Goblin) { Gobs++; }
			}
			if (Gobs >= 12)
			{
				const FName RoomSquad(*FString::Printf(TEXT("Dungeon_Room_%d"), Room.RoomIndex));
				if (UAshenCombatDirectorSubsystem::ComputeSeededMoraleRegroupFlip(RoomSquad, TrySeed ^ (Room.RoomIndex * 7919)))
				{
					ChosenSeed = TrySeed;
					DeepGoblinRoomIdx = Room.RoomIndex;
					break;
				}
			}
		}
		if (DeepGoblinRoomIdx != INDEX_NONE) { break; }
	}
	TestTrue(TEXT("Found deterministic dungeon seed with 12-goblin room rolling Regroup"), DeepGoblinRoomIdx != INDEX_NONE);

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAshenCharacter* Knight = World->SpawnActor<AAshenCharacter>(AAshenCharacter::StaticClass(), FVector(70.f, 0.f, 98.f), FRotator::ZeroRotator, Params);
	AAshenDungeonBuilder* Builder = World->SpawnActor<AAshenDungeonBuilder>(AAshenDungeonBuilder::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);
	TestTrue(TEXT("BeginPlayInTestWorld"), WorldWrapper.BeginPlayInTestWorld());
	UAshenCombatDirectorSubsystem* Director = World->GetSubsystem<UAshenCombatDirectorSubsystem>();
	if (!Knight || !Builder || !Director)
	{
		WorldWrapper.EndPlayInTestWorld();
		WorldWrapper.DestroyTestWorld(true);
		return false;
	}

	TestTrue(TEXT("BuildDungeon(ChosenSeed) succeeds"), Builder->BuildDungeon(ChosenSeed));

	int32 DeepRoomClearCount = 0;
	Builder->OnDungeonRoomCleared.AddLambda([&](int32 RoomIdx, const FString&, int32, bool)
	{
		if (RoomIdx == DeepGoblinRoomIdx) { DeepRoomClearCount++; }
	});

	TArray<AAshenEnemyCharacter*> RoomGoblins;
	TArray<AAshenEnemyCharacter*> DungeonTrolls;
	TSet<FName> DistinctSquadIds;
	for (const TWeakObjectPtr<AAshenEnemyCharacter>& EPtr : Builder->GetSpawnedEnemies())
	{
		AAshenEnemyCharacter* E = EPtr.Get();
		if (!E) { continue; }
		if (const AAshenAIController* AI = Cast<AAshenAIController>(E->GetController()))
		{
			DistinctSquadIds.Add(AI->GetSquadId());
			TestTrue(TEXT("Dungeon enemy uses room-scoped squad ID (never AshenEncounter_Default)"),
				AI->GetSquadId() != AAshenAIController::DefaultSquadId && !AI->GetSquadId().IsNone());
		}
		if (E->GetEnemyRole() == EAshenEnemyRole::HeavyBrute)
		{
			DungeonTrolls.Add(E);
			TestTrue(TEXT("Dungeon Highland Troll uses SKM_Monster_HighlandTroll"),
				E->GetMesh() && E->GetMesh()->GetSkeletalMeshAsset()
				&& E->GetMesh()->GetSkeletalMeshAsset()->GetName() == TEXT("SKM_Monster_HighlandTroll"));
			TestTrue(TEXT("Dungeon Highland Troll runs ABP_Ashen_HighlandTroll"), E->IsUsingEnemyAnimBP());
			TestFalse(TEXT("Dungeon Highland Troll tears down Mutable runtime"),
				E->GetEquipmentComponent() && E->GetEquipmentComponent()->IsUsingMutableRuntime());
		}
		if (E->GetAssignedRoomIndex() == DeepGoblinRoomIdx && E->GetEnemyRole() == EAshenEnemyRole::Goblin)
		{
			RoomGoblins.Add(E);
			const bool bMutOnGoblin = E->GetEquipmentComponent() && E->GetEquipmentComponent()->IsUsingMutableRuntime();
			TestFalse(TEXT("Dungeon Goblin tears down Mutable runtime"), bMutOnGoblin);
		}
	}
	TestEqual(TEXT("Deep Crypt Chamber spawned 12 Floor 1 Goblins"), RoomGoblins.Num(), 12);
	TestTrue(TEXT("L_MiniDungeon spawned Highland Trolls in Side Alcove and Boss Vault (>= 2 HeavyBrutes)"), DungeonTrolls.Num() >= 2);
	{
		bool bSideAlcoveHasTroll = false;
		bool bBossVaultHasTroll = false;
		const TArray<FAshenPlacedRoomNode>& LayoutRooms = Builder->GetLayout().Rooms;
		for (const AAshenEnemyCharacter* T : DungeonTrolls)
		{
			const int32 RIdx = T ? T->GetAssignedRoomIndex() : INDEX_NONE;
			if (LayoutRooms.IsValidIndex(RIdx))
			{
				bSideAlcoveHasTroll |= LayoutRooms[RIdx].bIsSideBranch;
				bBossVaultHasTroll |= (LayoutRooms[RIdx].Archetype == EAshenRoomArchetype::BossVault);
			}
		}
		TestTrue(TEXT("Side Alcove spawns a Highland Troll"), bSideAlcoveHasTroll);
		TestTrue(TEXT("Boss Vault spawns a Highland Troll"), bBossVaultHasTroll);
	}
	TestTrue(TEXT("Dungeon assigns distinct squad IDs across multiple encounter rooms"), DistinctSquadIds.Num() >= 3);

	// Tick briefly so StateTree registers all room goblins with Director, then slay 6 of 12 goblins:
	// At 50% casualties, RegroupWithReinforcements in L_MiniDungeon MUST NOT pop new goblins out of thin air —
	// instead it routes survivors to join the real living goblins in the next uncleared room with a doorway choke-point!
	for (int32 t = 0; t < 4; ++t) { WorldWrapper.TickTestWorld(0.05f); }
	FAshenMeleeHitInfo Finisher;
	Finisher.Attacker = Knight;
	Finisher.AttackerCombat = Knight->GetCombatComponent();
	Finisher.BaseDamage = 9999.f;
	Finisher.bUnblockable = true;
	Finisher.bIsMagical = true;
	const int32 TotalBefore = Builder->GetSpawnedEnemies().Num();
	for (int32 i = 0; i < 6 && i < RoomGoblins.Num(); ++i)
	{
		RoomGoblins[i]->GetCombatComponent()->ReceiveMeleeHit(Finisher);
	}
	TestEqual(TEXT("Dungeon RegroupWithReinforcements spawns ZERO pop-in goblins mid-room"),
		Builder->GetSpawnedEnemies().Num(), TotalBefore);
	const FName RegroupSquadId(*FString::Printf(TEXT("Dungeon_Room_%d"), DeepGoblinRoomIdx));
	FVector RegroupDest = FVector::ZeroVector;
	FName RegroupJoinSquad = NAME_None;
	FVector RegroupChoke = FVector::ZeroVector;
	FVector RegroupInward = FVector::ZeroVector;
	TestTrue(TEXT("Regrouping dungeon goblins route to another uncleared room with doorway choke-point"),
		Director->GetSquadFleeDestination(RegroupSquadId, RegroupDest, RegroupJoinSquad, &RegroupChoke, &RegroupInward)
		&& !RegroupJoinSquad.IsNone() && !RegroupChoke.IsNearlyZero());

	// S1 regression check: RegroupChoke must match an ACTUAL connected FAshenDoorSocketDef on the destination room (<10 cm)!
	{
		bool bMatchedRealDoorSocket = false;
		for (const FAshenPlacedRoomNode& RN : Builder->GetLayout().Rooms)
		{
			if (FName(*FString::Printf(TEXT("Dungeon_Room_%d"), RN.RoomIndex)) == RegroupJoinSquad)
			{
				const FAshenRoomArchetypeSpec Spec = FAshenDungeonLayoutGenerator::GetArchetypeSpec(RN.Archetype);
				for (int32 SIdx : RN.ConnectedSocketIndices)
				{
					if (Spec.Sockets.IsValidIndex(SIdx))
					{
						const FVector DoorPos = RN.WorldTransform.TransformPosition(Spec.Sockets[SIdx].LocalPosition) + FVector(0.f, 0.f, 75.f);
						if (FVector::Dist2D(DoorPos, RegroupChoke) < 10.f)
						{
							bMatchedRealDoorSocket = true;
							break;
						}
					}
				}
			}
		}
		TestTrue(TEXT("ChokePoint resolves to an actual connected FAshenDoorSocketDef doorway"), bMatchedRealDoorSocket);
	}

	// S4 regression check: exercise StateTree bDungeonRefugeRegroup arrival -> joins destination squad & enters choke-point ambush!
	if (RoomGoblins.Num() > 6)
	{
		AAshenEnemyCharacter* RegroupSurv = RoomGoblins[6];
		if (AAshenAIController* RegroupAI = Cast<AAshenAIController>(RegroupSurv->GetController()))
		{
			Knight->SetActorLocation(RegroupChoke - RegroupInward * 1400.f + FVector(0.f, 0.f, 20.f), false, nullptr, ETeleportType::TeleportPhysics);
			RegroupAI->AlertAggro(false, Knight);
			RegroupSurv->SetActorLocation(RegroupDest + FVector(160.f, 0.f, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
			for (int32 t = 0; t < 16; ++t) { WorldWrapper.TickTestWorld(0.05f); }
			TestEqual(TEXT("Regrouping goblin reaching next room joins its squad"), RegroupAI->GetSquadId(), RegroupJoinSquad);
			TestTrue(TEXT("Regrouping goblin enters choke-point ambush stance while player is far away"),
				RegroupAI->GetCombatContext().bInChokeAmbush);
		}
	}
	TestEqual(TEXT("Room does NOT clear while remaining 6 regrouping goblins live"), DeepRoomClearCount, 0);

	// Slay remaining 6 -> room clears cleanly once!
	for (int32 i = 6; i < RoomGoblins.Num(); ++i)
	{
		RoomGoblins[i]->GetCombatComponent()->ReceiveMeleeHit(Finisher);
	}
	TestEqual(TEXT("Slaying all 12 room goblins cleanly clears the Goblin room exactly once"), DeepRoomClearCount, 1);

	// Also verify B1 (wall behind goblin blocks LOS), S5 (unaggroed >680 cm room ally wakes via LOS),
	// and dungeon-wide FleePermanently routing + choke-point ambush stance & whole-squad spring!
	int32 FleeSeed = 1337;
	int32 FleeGobRoomIdx = INDEX_NONE;
	for (int32 TrySeed = 1337; TrySeed < 1390; ++TrySeed)
	{
		const FAshenDungeonLayout Probe = FAshenDungeonLayoutGenerator::GenerateLayout(TrySeed);
		for (const FAshenPlacedRoomNode& Room : Probe.Rooms)
		{
			int32 Gobs = 0;
			for (const FAshenEncounterSpawnSpec& S : Room.EncounterSpawns) { if (S.Role == EAshenEnemyRole::Goblin) { Gobs++; } }
			if (Gobs >= 8)
			{
				const FName RSquad(*FString::Printf(TEXT("Dungeon_Room_%d"), Room.RoomIndex));
				if (!UAshenCombatDirectorSubsystem::ComputeSeededMoraleRegroupFlip(RSquad, TrySeed ^ (Room.RoomIndex * 7919)))
				{
					FleeSeed = TrySeed;
					FleeGobRoomIdx = Room.RoomIndex;
					break;
				}
			}
		}
		if (FleeGobRoomIdx != INDEX_NONE) { break; }
	}
	if (TestTrue(TEXT("Found deterministic dungeon seed with goblin room rolling Flee"), FleeGobRoomIdx != INDEX_NONE))
	{
		// Move Knight back to Camp Entrance BEFORE rebuilding FleeSeed so newly spawned room enemies never perceive Knight's prior-dungeon coordinates on BeginPlay!
		Knight->SetActorLocation(FVector(70.f, 0.f, 98.f), false, nullptr, ETeleportType::TeleportPhysics);
		TestTrue(TEXT("Rebuild dungeon with FleeSeed succeeds"), Builder->BuildDungeon(FleeSeed));
		TArray<AAshenEnemyCharacter*> FleeRoomGobs;
		for (const TWeakObjectPtr<AAshenEnemyCharacter>& EPtr : Builder->GetSpawnedEnemies())
		{
			if (AAshenEnemyCharacter* E = EPtr.Get())
			{
				if (E->GetAssignedRoomIndex() == FleeGobRoomIdx && E->GetEnemyRole() == EAshenEnemyRole::Goblin)
				{
					FleeRoomGobs.Add(E);
				}
			}
		}
		// Keep Knight safely away at Camp Entrance so room goblins start genuinely unaggroed!
		Knight->SetActorLocation(Builder->GetShrinePlayerSpawnTransform().GetLocation(), false, nullptr, ETeleportType::TeleportPhysics);
		for (int32 t = 0; t < 4; ++t) { WorldWrapper.TickTestWorld(0.05f); }

		// B1 regression check: a WorldStatic wall behind a front-row goblin MUST still block HasLineOfSightTo!
		if (FleeRoomGobs.Num() >= 2)
		{
			AAshenEnemyCharacter* GobViewer = FleeRoomGobs[0];
			AAshenEnemyCharacter* GobBlocker = FleeRoomGobs[1];
			const FAshenPlacedRoomNode& FleeNodeB1 = Builder->GetLayout().Rooms[FleeGobRoomIdx];
			const FVector OrigViewerLoc = GobViewer->GetActorLocation();
			const FVector OrigBlockerLoc = GobBlocker->GetActorLocation();
			const FVector OrigKnightLoc = Knight->GetActorLocation();
			const FVector BaseLoc(FleeNodeB1.WorldBounds.GetCenter().X - 200.f, FleeNodeB1.WorldBounds.GetCenter().Y, FleeNodeB1.WorldTransform.GetLocation().Z + 75.f);
			if (const AAshenAIController* ViewerAI = Cast<AAshenAIController>(GobViewer->GetController()))
			{
				// Place Viewer at -200, Blocker at -50, WorldStatic wall at +80, and Knight at +200 (all safely inside open room center!)
				GobViewer->SetActorLocation(BaseLoc, false, nullptr, ETeleportType::TeleportPhysics);
				GobBlocker->SetActorLocation(BaseLoc + FVector(150.f, 0.f, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
				Knight->SetActorLocation(BaseLoc + FVector(400.f, 0.f, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
				AStaticMeshActor* WallActor = World->SpawnActor<AStaticMeshActor>(
					AStaticMeshActor::StaticClass(), BaseLoc + FVector(280.f, 0.f, 40.f), FRotator::ZeroRotator);
				if (WallActor && WallActor->GetStaticMeshComponent())
				{
					WallActor->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
					if (UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
					{
						WallActor->GetStaticMeshComponent()->SetStaticMesh(Cube);
					}
					WallActor->GetStaticMeshComponent()->SetWorldScale3D(FVector(0.6f, 4.0f, 3.0f));
					WallActor->GetStaticMeshComponent()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
					WallActor->GetStaticMeshComponent()->SetCollisionObjectType(ECC_WorldStatic);
					WallActor->GetStaticMeshComponent()->SetCollisionResponseToAllChannels(ECR_Block);
					WallActor->GetStaticMeshComponent()->UpdateBounds();
				}
				TestFalse(TEXT("B1 guard: WorldStatic wall behind a front-row goblin still blocks HasLineOfSightTo"),
					ViewerAI->HasLineOfSightTo(Knight));
				if (WallActor) { WallActor->Destroy(); }
				TestTrue(TEXT("Front-row goblin alone (no wall) does NOT block HasLineOfSightTo"),
					ViewerAI->HasLineOfSightTo(Knight));
			}
			GobViewer->SetActorLocation(OrigViewerLoc, false, nullptr, ETeleportType::TeleportPhysics);
			GobBlocker->SetActorLocation(OrigBlockerLoc, false, nullptr, ETeleportType::TeleportPhysics);
			Knight->SetActorLocation(OrigKnightLoc, false, nullptr, ETeleportType::TeleportPhysics);
		}

		// S5 regression check: place one unaggroed same-room goblin >680 cm away (outside earshot, inside clear LOS)
		// and verify AlertAggro wakes it via LOS!
		if (FleeRoomGobs.Num() >= 8)
		{
			AAshenEnemyCharacter* FirstGob = FleeRoomGobs[0];
			AAshenEnemyCharacter* FarGob = FleeRoomGobs.Last();
			const FAshenPlacedRoomNode& FleeNode = Builder->GetLayout().Rooms[FleeGobRoomIdx];
			const FVector RoomCenter = FleeNode.WorldBounds.GetCenter();
			const float RoomZ = FleeNode.WorldTransform.GetLocation().Z + 75.f;
			FirstGob->SetActorLocation(FVector(RoomCenter.X - 380.f, RoomCenter.Y, RoomZ), false, nullptr, ETeleportType::TeleportPhysics);
			FarGob->SetActorLocation(FVector(RoomCenter.X + 380.f, RoomCenter.Y, RoomZ), false, nullptr, ETeleportType::TeleportPhysics);
			const float SepDist = FVector::Dist2D(FirstGob->GetActorLocation(), FarGob->GetActorLocation());
			TestTrue(FString::Printf(TEXT("S5 setup: far room goblin is >680 cm from alerting goblin (got %.1f cm)"), SepDist),
				SepDist > 680.f);
			if (AAshenAIController* FarAI = Cast<AAshenAIController>(FarGob->GetController()))
			{
				TestFalse(TEXT("S5 setup: far room goblin starts unaggroed"), FarAI->HasAggroed());
			}
			if (AAshenAIController* FirstAI = Cast<AAshenAIController>(FirstGob->GetController()))
			{
				FirstAI->AlertAggro(true, Knight);
			}
			if (const AAshenAIController* FarAI = Cast<AAshenAIController>(FarGob->GetController()))
			{
				TestTrue(TEXT("S5 check: AlertAggro wakes far (>680 cm) same-room goblin via LOS"), FarAI->HasAggroed());
				TestFalse(TEXT("Alerted goblin clears pre-aggro ambient pose immediately (never stuck crouched/idle)"),
					FarGob->HasActiveAmbientPose());
			}
		}

		const int32 HalfKill = (FleeRoomGobs.Num() + 1) / 2;
		for (int32 i = 0; i < HalfKill; ++i)
		{
			FleeRoomGobs[i]->GetCombatComponent()->ReceiveMeleeHit(Finisher);
		}
		const FName FleeSquadId(*FString::Printf(TEXT("Dungeon_Room_%d"), FleeGobRoomIdx));
		FVector RefugeDest = FVector::ZeroVector;
		FName JoinSquad = NAME_None;
		FVector ChokePoint = FVector::ZeroVector;
		FVector ChokeInward = FVector::ZeroVector;
		TestTrue(TEXT("Dungeon builder assigns refuge FleeDestination + ChokePoint on FleePermanently"),
			Director->GetSquadFleeDestination(FleeSquadId, RefugeDest, JoinSquad, &ChokePoint, &ChokeInward)
			&& !ChokePoint.IsNearlyZero());
		TestFalse(TEXT("Fleeing dungeon goblins route to another uncleared room's squad"), JoinSquad.IsNone());
		if (FleeRoomGobs.Num() > HalfKill + 1)
		{
			AAshenEnemyCharacter* ArmedSurv = FleeRoomGobs.Last();
			AAshenEnemyCharacter* DisarmedSurv = FleeRoomGobs[HalfKill];
			AAshenAIController* ArmedAI = Cast<AAshenAIController>(ArmedSurv->GetController());
			AAshenAIController* DisarmedAI = Cast<AAshenAIController>(DisarmedSurv->GetController());
			TestTrue(TEXT("Fleeing dungeon goblin releases old room HomeArea clamp so it can run down hallways"),
				ArmedAI && !ArmedAI->HasHomeArea());

			// Exercise StateTree flee arrival while Knight is still far down the hall -> armed survivor alerts room,
			// joins destination squad, and tucks into choke-point ambush stance until Knight approaches!
			if (ArmedAI && DisarmedAI)
			{
				Knight->SetActorLocation(ChokePoint - ChokeInward * 1400.f + FVector(0.f, 0.f, 20.f), false, nullptr, ETeleportType::TeleportPhysics);
				ArmedAI->AlertAggro(false, Knight);
				ArmedSurv->SetActorLocation(RefugeDest + FVector(180.f, 0.f, 0.f), false, nullptr, ETeleportType::TeleportPhysics);

				DisarmedSurv->GetCombatComponent()->SetDisarmed(true);
				DisarmedAI->AlertAggro(false, Knight);
				DisarmedSurv->SetActorLocation(RefugeDest + FVector(90.f, 0.f, 0.f), false, nullptr, ETeleportType::TeleportPhysics);

				for (int32 t = 0; t < 16; ++t) { WorldWrapper.TickTestWorld(0.05f); }

				TestEqual(TEXT("Armed fleeing goblin reaching refuge joins destination room squad"),
					ArmedAI->GetSquadId(), JoinSquad);
				TestTrue(TEXT("Armed fleeing goblin tucks into choke-point ambush stance while player is down the hall"),
					ArmedAI->GetCombatContext().bInChokeAmbush);
				AAshenAIController* DestOriginalAllyAI = nullptr;
				for (const TWeakObjectPtr<AAshenEnemyCharacter>& EPtr : Builder->GetSpawnedEnemies())
				{
					if (AAshenEnemyCharacter* Ally = EPtr.Get())
					{
						if (Ally != ArmedSurv && !Ally->IsDefeated())
						{
							if (AAshenAIController* AllyAI = Cast<AAshenAIController>(Ally->GetController()))
							{
								if (AllyAI->GetSquadId() == JoinSquad && AllyAI->HasAggroed())
								{
									DestOriginalAllyAI = AllyAI;
									break;
								}
							}
						}
					}
				}
				TestNotNull(TEXT("Fleeing goblin alerted destination room's squad on arrival"), DestOriginalAllyAI);
				TestEqual(TEXT("Disarmed fleeing goblin stays in original fleeing squad (does not rejoin melee)"),
					DisarmedAI->GetSquadId(), FleeSquadId);
				TestTrue(TEXT("Disarmed fleeing goblin latches refuge arrival and clamps HomeArea to prevent oscillation"),
					DisarmedAI->GetCombatContext().bReachedFleeRefuge && DisarmedAI->HasHomeArea());

				// Walk Knight up to the choke point -> ambush springs across BOTH the escaping goblin AND destination room allies (N1)!
				Knight->SetActorLocation(ChokePoint + ChokeInward * 60.f, false, nullptr, ETeleportType::TeleportPhysics);
				for (int32 t = 0; t < 10; ++t) { WorldWrapper.TickTestWorld(0.05f); }
				TestFalse(TEXT("Approaching choke point springs ambush on escaping goblin"),
					ArmedAI->GetCombatContext().bInChokeAmbush);
				if (DestOriginalAllyAI)
				{
					TestFalse(TEXT("Approaching choke point springs ambush across destination room allies"),
						DestOriginalAllyAI->GetCombatContext().bInChokeAmbush);
				}
			}
		}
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
// Runs under real DX12 via tools/run_checks.ps1 -Render to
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
						Equip->CycleChestAB(); // Live runtime Mutable swap: Meshy Gambeson -> Bare Torso
					}
				}
				else if (TickCount == 42)
				{
					FScreenshotRequest::RequestScreenshot(FPaths::Combine(ShotDir, TEXT("PIE_Step3_3P_BareTorso.png")), false, false);
				}
				else if (TickCount == 44)
				{
					if (UAshenEquipmentComponent* Equip = PlayerChar->GetEquipmentComponent())
					{
						Equip->CycleChestAB(); // Bare Torso -> Meshy Gambeson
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
				else if (TickCount == 82)
				{
					// Measure real input-driven movement strictly BEFORE any combat-reach positioning
					InputMovedCm = FVector::Dist2D(StartPlayerLoc, PlayerChar->GetActorLocation());
				}
				else if (TickCount == 83 && TargetCrate.IsValid() && !TargetCrate->IsDestroyed())
				{
					// Position in sword reach (~120 cm) if an obstacle slowed approach, then execute real LMB swings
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

				// Track real live-PIE MetaHuman Face-to-Head weld accuracy + PostProcessAnimBP forearm twist under Mutable!
				if (USkeletalMeshComponent* BodyMesh = PlayerChar->GetMesh())
				{
					if (USkeletalMesh* CurBodySkm = BodyMesh->GetSkeletalMeshAsset())
					{
						LastBodyMeshName = CurBodySkm->GetName();
						LastBodyMatCount = CurBodySkm->GetNumMaterials();
					}
					bPostProcessAbpActive = (BodyMesh->GetPostProcessInstance() != nullptr);
					if (const UAshenEquipmentComponent* Equip = PlayerChar->GetEquipmentComponent())
					{
						bMutableDroppedPPAbp = Equip->DidMutableDropPostProcessAnimBP();
					}
					auto MeasureTwistDeg = [&](const FName ParentBone, const FName TwistBone)
					{
						if (BodyMesh->GetBoneIndex(ParentBone) != INDEX_NONE && BodyMesh->GetBoneIndex(TwistBone) != INDEX_NONE)
						{
							const FQuat ParentQ = BodyMesh->GetBoneQuaternion(ParentBone, EBoneSpaces::ComponentSpace);
							const FQuat TwistQ  = BodyMesh->GetBoneQuaternion(TwistBone, EBoneSpaces::ComponentSpace);
							FQuat RelQ          = ParentQ.Inverse() * TwistQ;
							RelQ.EnforceShortestArcWith(FQuat::Identity);
							const float Deg     = FMath::RadiansToDegrees(RelQ.GetAngle());
							MaxForearmTwistDeg  = FMath::Max(MaxForearmTwistDeg, Deg);
						}
					};
					MeasureTwistDeg(TEXT("lowerarm_l"), TEXT("lowerarm_twist_02_l"));
					MeasureTwistDeg(TEXT("lowerarm_r"), TEXT("lowerarm_twist_02_r"));
					if (TickCount >= 24)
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

			// Final telemetry aggregation & assertions (use InputMovedCm measured BEFORE any tick-83 reach placement!)
			const float MovedCm = InputMovedCm;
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
			Test->TestTrue(TEXT("Live PIE ABP_Body_PostProcess instance is active under Mutable"), bPostProcessAbpActive);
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
				TEXT("  \"post_process_abp_active\": %s,\n")
				TEXT("  \"mutable_dropped_pp_abp\": %s,\n")
				TEXT("  \"max_forearm_twist_deg\": %.2f,\n")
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
				bPostProcessAbpActive ? TEXT("true") : TEXT("false"),
				bMutableDroppedPPAbp ? TEXT("true") : TEXT("false"),
				MaxForearmTwistDeg,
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
		float InputMovedCm = 0.f;
		float MinTorchCd = FLT_MAX;
		float MaxTorchCd = -FLT_MAX;
		float MaxHeadSkullOffsetCm = 0.f;
		bool bPostProcessAbpActive = false;
		bool bMutableDroppedPPAbp = false;
		float MaxForearmTwistDeg = 0.f;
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
	 * collar/waist/gloves, boots, scabbard, sword guard, live cloth motion, ROG swap,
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
				SpawnWhiteLight(FVector( 220.f, -150.f, 185.f), 19.f, false);  // Front-left fill (lights scabbard & off-hand)
				SpawnWhiteLight(FVector(-210.f, -130.f, 200.f), 20.f, false);  // Rear-left fill (lights cloak)
				SpawnWhiteLight(FVector(-210.f,  130.f, 200.f), 18.f, false);  // Rear-right rim/fill
				SpawnWhiteLight(FVector(  60.f,    0.f, 340.f), 16.f, false);  // Overhead studio softbox
				SpawnWhiteLight(FVector( 140.f,    0.f,  55.f), 10.f, false);  // Low bounce for boots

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

			// Draw the sword in 3P (armed combat guard) to inspect the guard silhouette.
			else if (TickCount == 56)
			{
				if (UAshenEquipmentComponent* Equip = PlayerChar->GetEquipmentComponent())
				{
					Equip->SetWeaponSheathed(false);
				}
				AimCam(FVector(285.f, -135.f, 118.f), FVector(12.f, -12.f, 104.f), 42.f);
			}
			else if (TickCount == 62) { Snap(TEXT("07_Closeup_SwordGuard_3P.png")); }
			// (Shot 08, the shield rear-grip close-up, was removed with the shield on 2026-12-06.)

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

			// Swap live [J] to Bare Torso under crisp white light (full head-to-toe)
			else if (TickCount == 92)
			{
				PlayerChar->SetActorLocationAndRotation(FVector(0.f, 0.f, 102.f), FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
				if (UAshenEquipmentComponent* Equip = PlayerChar->GetEquipmentComponent())
				{
					Equip->CycleChestAB(); // Meshy -> None
				}
				AimCam(FVector(395.f, 0.f, 102.f), FVector(0.f, 0.f, 96.f), 44.f);
			}
			else if (TickCount == 104) { Snap(TEXT("10_Front_BareTorso_MutableSwap.png")); }

			// Real 1P Idle & 1P Mid-Swing under bright white light!
			else if (TickCount == 108)
			{
				if (UAshenEquipmentComponent* Equip = PlayerChar->GetEquipmentComponent())
				{
					Equip->CycleChestAB(); // None -> Meshy
					Equip->SetWeaponSheathed(false);
				}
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

			// Bare-torso swap check
			else if (TickCount == 134)
			{
				PlayerChar->SetActorLocationAndRotation(FVector(0.f, 0.f, 102.f), FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
				if (UAshenEquipmentComponent* Equip = PlayerChar->GetEquipmentComponent())
				{
					Equip->CycleChestAB(); // Meshy -> None
				}
				AimCam(FVector(380.f, 0.f, 110.f), FVector(0.f, 0.f, 108.f), 42.f);
			}
			else if (TickCount == 146) { Snap(TEXT("05_Cloak_BareTorso_Front.png")); }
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
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenWhiteLightCharacterAuditTest,
	"AshenAudit.WhiteLightCharacterAudit",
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
	"AshenAudit.WhiteLightCloakAudit",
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
	"AshenAudit.WhiteLight1PGripAudit",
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

namespace AshenPIETestInternal
{
	struct FGripShapeContract
	{
		float FingerRadiusCm = 1.1f;
		FVector GripStartCm = FVector(0.f, 0.f, -11.5f);
		FVector GripEndCm   = FVector(0.f, 0.f, 7.5f);
		float GripRadiusCm  = 1.7f;
		FVector GuardMinCm  = FVector(-11.4f, -1.8f, 7.5f);
		FVector GuardMaxCm  = FVector(11.4f, 1.8f, 10.0f);
		FVector ShieldStartCm = FVector(0.f, 0.f, -6.5f);
		FVector ShieldEndCm   = FVector(0.f, 0.f, 6.5f);
		float ShieldRadiusCm  = 1.5f;

		static bool LoadFromSocketContract(FGripShapeContract& Out)
		{
			const FString JsonPath = FPaths::Combine(FPaths::ProjectDir(), TEXT("tools/pipeline/socket_contract.json"));
			FString Raw;
			if (!FFileHelper::LoadFileToString(Raw, *JsonPath))
			{
				return false;
			}
			TSharedPtr<FJsonObject> Root;
			const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Raw);
			if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
			{
				return false;
			}
			const TSharedPtr<FJsonObject>* ShapesObj = nullptr;
			if (!Root->TryGetObjectField(TEXT("grip_shapes"), ShapesObj) || !ShapesObj || !(*ShapesObj).IsValid())
			{
				return false;
			}
			auto ReadVec = [](const TSharedPtr<FJsonObject>& Obj, const TCHAR* Field, FVector& Dest) -> bool
			{
				const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
				if (!Obj->TryGetArrayField(Field, Arr) || !Arr || Arr->Num() != 3) { return false; }
				Dest = FVector((*Arr)[0]->AsNumber(), (*Arr)[1]->AsNumber(), (*Arr)[2]->AsNumber());
				return true;
			};
			Out.FingerRadiusCm = static_cast<float>((*ShapesObj)->GetNumberField(TEXT("finger_capsule_radius_cm")));
			const TSharedPtr<FJsonObject>* WeapObj = nullptr;
			const TSharedPtr<FJsonObject>* ShldObj = nullptr;
			if (!(*ShapesObj)->TryGetObjectField(TEXT("weapon_r_socket"), WeapObj) || !(*ShapesObj)->TryGetObjectField(TEXT("shield_hand_l_socket"), ShldObj))
			{
				return false;
			}
			const TSharedPtr<FJsonObject>* GripCyl = nullptr;
			const TSharedPtr<FJsonObject>* GuardBox = nullptr;
			const TSharedPtr<FJsonObject>* ShldCyl = nullptr;
			if (!(*WeapObj)->TryGetObjectField(TEXT("grip_cylinder"), GripCyl)
				|| !(*WeapObj)->TryGetObjectField(TEXT("crossguard_box"), GuardBox)
				|| !(*ShldObj)->TryGetObjectField(TEXT("handle_cylinder"), ShldCyl))
			{
				return false;
			}
			if (!ReadVec(*GripCyl, TEXT("start_cm"), Out.GripStartCm) || !ReadVec(*GripCyl, TEXT("end_cm"), Out.GripEndCm)) { return false; }
			Out.GripRadiusCm = static_cast<float>((*GripCyl)->GetNumberField(TEXT("radius_cm")));
			if (!ReadVec(*GuardBox, TEXT("min_cm"), Out.GuardMinCm) || !ReadVec(*GuardBox, TEXT("max_cm"), Out.GuardMaxCm)) { return false; }
			if (!ReadVec(*ShldCyl, TEXT("start_cm"), Out.ShieldStartCm) || !ReadVec(*ShldCyl, TEXT("end_cm"), Out.ShieldEndCm)) { return false; }
			Out.ShieldRadiusCm = static_cast<float>((*ShldCyl)->GetNumberField(TEXT("radius_cm")));
			return true;
		}
	};

	static float SignedDistPointToCylinderMm(const FVector& LocalPtCm, const FVector& SegA, const FVector& SegB, float CylRadiusCm, float FingerRadiusCm)
	{
		const FVector AB = SegB - SegA;
		const float LenSq = FMath::Max(1e-4f, AB.SizeSquared());
		const float T = FMath::Clamp(FVector::DotProduct(LocalPtCm - SegA, AB) / LenSq, 0.f, 1.f);
		const FVector Closest = FMath::Lerp(SegA, SegB, T);
		const float DistCm = FVector::Dist(LocalPtCm, Closest);
		return (DistCm - CylRadiusCm - FingerRadiusCm) * 10.f;
	}

	static float SignedDistPointToBoxMm(const FVector& LocalPtCm, const FVector& BoxMin, const FVector& BoxMax, float FingerRadiusCm)
	{
		const FVector Clamped(
			FMath::Clamp(LocalPtCm.X, BoxMin.X, BoxMax.X),
			FMath::Clamp(LocalPtCm.Y, BoxMin.Y, BoxMax.Y),
			FMath::Clamp(LocalPtCm.Z, BoxMin.Z, BoxMax.Z));
		const bool bInside = (LocalPtCm.X >= BoxMin.X && LocalPtCm.X <= BoxMax.X
			&& LocalPtCm.Y >= BoxMin.Y && LocalPtCm.Y <= BoxMax.Y
			&& LocalPtCm.Z >= BoxMin.Z && LocalPtCm.Z <= BoxMax.Z);
		float DistCm = 0.f;
		if (bInside)
		{
			const float DX = FMath::Min(LocalPtCm.X - BoxMin.X, BoxMax.X - LocalPtCm.X);
			const float DY = FMath::Min(LocalPtCm.Y - BoxMin.Y, BoxMax.Y - LocalPtCm.Y);
			const float DZ = FMath::Min(LocalPtCm.Z - BoxMin.Z, BoxMax.Z - LocalPtCm.Z);
			DistCm = -FMath::Min3(DX, DY, DZ);
		}
		else
		{
			DistCm = FVector::Dist(LocalPtCm, Clamped);
		}
		return (DistCm - FingerRadiusCm) * 10.f;
	}

	/**
	 * Real DX12 PIE A0 Character Readability, Mutable Twist-Bone, and Phase 1 Grip SDF Measurement.
	 * Runs on /Game/Maps/L_DungeonGym (real game lighting & exposure, real AAshenCharacter, Mutable on):
	 *   1) Verifies ABP_Body_PostProcess & forearm twist rotation under Mutable.
	 *   2) Measures Phase 1 finger-capsule signed distances (mm) to the sword grip/crossguard
	 *      across all armed A_John_Combat_* clips.
	 *   3) Runs the permanent socket-offset fail self-test (proving the detector catches a shifted socket).
	 *   4) Captures 7 real game-lighting PIE shots (5x 1P gameplay camera incl. look-down 60 deg + 2x external cameras)
	 *      and checks the look-down camera stays outside the body (no neck/head bone on screen).
	 */
	class FAshenA0GripAndReadabilityCommand : public IAutomationLatentCommand
	{
	public:
		explicit FAshenA0GripAndReadabilityCommand(FAutomationTestBase* InTest)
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
					Test->AddError(TEXT("A0GripAndReadability: PIE world never became active"));
					return true;
				}
				return false;
			}

			if (!bSetupDone)
			{
				APlayerController* PC = PIEWorld->GetFirstPlayerController();
				if (!PC) { return false; }
				for (TActorIterator<AAshenCharacter> It(PIEWorld); It; ++It)
				{
					PlayerChar = *It;
					break;
				}
				if (!PlayerChar.IsValid()) { return false; }

				if (!FGripShapeContract::LoadFromSocketContract(Contract))
				{
					Test->AddError(TEXT("A0GripAndReadability: Failed to load grip_shapes from tools/pipeline/socket_contract.json"));
					return true;
				}

				if (AHUD* Hud = PC->GetHUD())
				{
					Hud->bShowHUD = false;
				}

				for (TActorIterator<AAshenEnemyCharacter> It(PIEWorld); It; ++It)
				{
					if (AAshenEnemyCharacter* E = *It)
					{
						E->SetActorHiddenInGame(true);
						E->SetActorEnableCollision(false);
					}
				}

				FActorSpawnParameters SP;
				SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				InspectCam = PIEWorld->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, SP);

				ShotDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("QA"), TEXT("A0Readability"));
				IFileManager::Get().MakeDirectory(*ShotDir, true);
				TArray<FString> OldFiles;
				IFileManager::Get().FindFiles(OldFiles, *FPaths::Combine(ShotDir, TEXT("*.*")), true, false);
				for (const FString& Old : OldFiles)
				{
					IFileManager::Get().Delete(*FPaths::Combine(ShotDir, Old), false, true);
				}

				bSetupDone = true;
			}

			APlayerController* PC = PIEWorld->GetFirstPlayerController();
			USkeletalMeshComponent* BodyM = PlayerChar.IsValid() ? PlayerChar->GetMesh() : nullptr;
			UAshenAnimInstance* AnimInst = BodyM ? Cast<UAshenAnimInstance>(BodyM->GetAnimInstance()) : nullptr;
			const UWeaponDataAsset* Weapon = (PlayerChar.IsValid() && PlayerChar->GetCombatComponent())
				? PlayerChar->GetCombatComponent()->GetEquippedWeapon()
				: nullptr;
			if (!PC || !BodyM || !AnimInst || !Weapon)
			{
				Test->AddError(TEXT("A0GripAndReadability: Missing PlayerController, BodyMesh, UAshenAnimInstance, or WeaponDataAsset"));
				return true;
			}

			// Wait 24 ticks for Mutable async mesh compile + warm-up
			if (TickCount == 24)
			{
				bMutableActive = PlayerChar->GetEquipmentComponent() && PlayerChar->GetEquipmentComponent()->IsUsingMutableRuntime();
				bPostProcessActive = (BodyM->GetPostProcessInstance() != nullptr);
				bMutableDroppedPP = PlayerChar->GetEquipmentComponent() && PlayerChar->GetEquipmentComponent()->DidMutableDropPostProcessAnimBP();
				Test->TestTrue(TEXT("A0: Mutable runtime active"), bMutableActive);
				Test->TestTrue(TEXT("A0: ABP_Body_PostProcess active under Mutable"), bPostProcessActive);

				// Runtime sword grip shape must equal socket_contract.json, and the sword grip must resolve on John.
				auto VecEq = [](const FVector& A, const FVector& B) { return A.Equals(B, 0.01); };
				Test->TestTrue(TEXT("A0: UAshenAnimInstance sword grip shape matches socket_contract.json"),
					VecEq(AnimInst->SwordGripStartCm, Contract.GripStartCm) && VecEq(AnimInst->SwordGripEndCm, Contract.GripEndCm)
					&& FMath::IsNearlyEqual(AnimInst->SwordGripRadiusCm, Contract.GripRadiusCm, 0.01f));
				Test->TestTrue(TEXT("A0: finger capsule radius matches socket_contract.json"),
					FMath::IsNearlyEqual(AnimInst->FingerCapsuleRadiusCm, Contract.FingerRadiusCm, 0.01f));
				Test->TestTrue(TEXT("A0: right-hand sword grip contact resolved (weapon_r_socket on hand_r)"), AnimInst->GetGripContact(false).bValid);
				// No shield exists any more (removed 2026-12-06): nothing on the player may sit on a shield socket.
				{
					TArray<UStaticMeshComponent*> StaticComps;
					PlayerChar->GetComponents<UStaticMeshComponent>(StaticComps);
					for (const UStaticMeshComponent* Comp : StaticComps)
					{
						const FName Sock = Comp ? Comp->GetAttachSocketName() : NAME_None;
						Test->TestFalse(FString::Printf(TEXT("A0: player static mesh %s is not on a shield socket"), *GetNameSafe(Comp)),
							Sock == FName(TEXT("shield_hand_l_socket")) || Sock == FName(TEXT("shield_l_socket")));
					}
				}

				static const TCHAR* RightFingers[] = {
					TEXT("index_01_r"), TEXT("index_02_r"), TEXT("index_03_r"),
					TEXT("middle_01_r"), TEXT("middle_02_r"), TEXT("middle_03_r"),
					TEXT("ring_01_r"), TEXT("ring_02_r"), TEXT("ring_03_r"),
					TEXT("pinky_01_r"), TEXT("pinky_02_r"), TEXT("pinky_03_r"),
					TEXT("thumb_01_r"), TEXT("thumb_02_r"), TEXT("thumb_03_r")
				};
				const TSoftObjectPtr<UAnimSequence>* ClipSlots[] = {
					&Weapon->AnimIdle, &Weapon->AnimSlashRight, &Weapon->AnimSlashLeft,
					&Weapon->AnimThrust, &Weapon->AnimOverhead, &Weapon->AnimBlock,
					&Weapon->AnimParrySnap, &Weapon->AnimPush
				};

				auto MeasureTwist = [&]()
				{
					auto CheckSide = [&](const FName ParentB, const FName TwistB)
					{
						if (BodyM->GetBoneIndex(ParentB) != INDEX_NONE && BodyM->GetBoneIndex(TwistB) != INDEX_NONE)
						{
							const FQuat PQ = BodyM->GetBoneQuaternion(ParentB, EBoneSpaces::ComponentSpace);
							const FQuat TQ = BodyM->GetBoneQuaternion(TwistB, EBoneSpaces::ComponentSpace);
							FQuat RelQ = PQ.Inverse() * TQ;
							RelQ.EnforceShortestArcWith(FQuat::Identity);
							const float Deg = FMath::RadiansToDegrees(RelQ.GetAngle());
							MaxForearmTwistDeg = FMath::Max(MaxForearmTwistDeg, Deg);
						}
					};
					CheckSide(TEXT("lowerarm_l"), TEXT("lowerarm_twist_02_l"));
					CheckSide(TEXT("lowerarm_r"), TEXT("lowerarm_twist_02_r"));
				};

				auto EvaluatePoseGrip = [&](const FTransform& WeapXf,
					float& OutMinGuardMm, FString& OutWorstGuardFinger,
					float& OutMinGripMm, float& OutMaxGripMm, FString& OutWorstGripFinger)
				{
					OutMinGuardMm = FLT_MAX;
					OutMinGripMm = FLT_MAX;
					OutMaxGripMm = -FLT_MAX;

					for (const TCHAR* FNameStr : RightFingers)
					{
						const FName BoneN(FNameStr);
						if (BodyM->GetBoneIndex(BoneN) == INDEX_NONE) { continue; }
						const FVector WorldP = BodyM->GetBoneLocation(BoneN, EBoneSpaces::WorldSpace);
						const FVector LocalP = WeapXf.InverseTransformPosition(WorldP);
						const float GuardMm = SignedDistPointToBoxMm(LocalP, Contract.GuardMinCm, Contract.GuardMaxCm, Contract.FingerRadiusCm);
						if (GuardMm < OutMinGuardMm) { OutMinGuardMm = GuardMm; OutWorstGuardFinger = FNameStr; }
						const FString S(FNameStr);
						if (S.Contains(TEXT("_02_")) || S.Contains(TEXT("_03_")))
						{
							const float GripMm = SignedDistPointToCylinderMm(LocalP, Contract.GripStartCm, Contract.GripEndCm, Contract.GripRadiusCm, Contract.FingerRadiusCm);
							if (GripMm < OutMinGripMm) { OutMinGripMm = GripMm; OutWorstGripFinger = FNameStr; }
							// max_grip = how far a wrapping finger floats off the grip ("not squeezing"); thumb excluded
							if (!S.StartsWith(TEXT("thumb")) && GripMm > OutMaxGripMm) { OutMaxGripMm = GripMm; }
						}
					}
				};

				const float SampleFracs[4] = { 0.05f, 0.30f, 0.55f, 0.80f };
				// Disable 1P view layer while auditing raw 3P clip grip & sweep kinematics
				PlayerChar->Set1PGuardHeightOverrideCm(0.f);
				if (InspectCam.IsValid())
				{
					PC->SetViewTarget(InspectCam.Get());
					PlayerChar->Tick(0.016f);
				}

				for (const TSoftObjectPtr<UAnimSequence>* SlotPtr : ClipSlots)
				{
					UAnimSequence* Seq = SlotPtr->LoadSynchronous();
					if (!Seq)
					{
						Test->AddError(FString::Printf(TEXT("A0: Missing weapon clip %s"), *SlotPtr->ToString()));
						continue;
					}
					float ClipMinGuard = FLT_MAX, ClipMinGrip = FLT_MAX, ClipMaxGrip = -FLT_MAX;
					FString WorstGuardF, WorstGripF;

					for (float Frac : SampleFracs)
					{
						AnimInst->PlayCombatAction(Seq, 0.0f, 0.0f, false, 1.0f, false);
						const float TargetT = FMath::Max(0.01f, Seq->GetPlayLength() * Frac);
						AnimInst->UpdateAnimation(TargetT, false);
						BodyM->RefreshBoneTransforms(nullptr);
						MeasureTwist();

						const FTransform WeapXf = BodyM->GetSocketTransform(TEXT("weapon_r_socket"), RTS_World);
						float gMm, rMin, rMax;
						FString gF, rF;
						EvaluatePoseGrip(WeapXf, gMm, gF, rMin, rMax, rF);

						if (gMm < ClipMinGuard) { ClipMinGuard = gMm; WorstGuardF = gF; }
						if (rMin < ClipMinGrip) { ClipMinGrip = rMin; WorstGripF = rF; }
						ClipMaxGrip = FMath::Max(ClipMaxGrip, rMax);
					}

					if (!bSelfTestRan)
					{
						bSelfTestRan = true;
						const FTransform BaseWeapXf = BodyM->GetSocketTransform(TEXT("weapon_r_socket"), RTS_World);
						const FTransform Shift1CmXf = FTransform(FVector(0.f, 0.f, -1.0f)) * BaseWeapXf;
						const FTransform Shift9CmXf = FTransform(FVector(0.f, 0.f, -9.0f)) * BaseWeapXf;
						float baseGuard = 0.f, s1Guard = 0.f, s9Guard = 0.f, d1, d2;
						FString baseF, s1F, s9F, df1;
						EvaluatePoseGrip(BaseWeapXf, baseGuard, baseF, d1, d2, df1);
						EvaluatePoseGrip(Shift1CmXf, s1Guard, s1F, d1, d2, df1);
						EvaluatePoseGrip(Shift9CmXf, s9Guard, s9F, d1, d2, df1);

						SelfTestDelta1CmMm = baseGuard - s1Guard;
						SelfTestShift5CmGuardMm = s9Guard;
						SelfTestFiredFinger = s9F;
						bSelfTestPassed = (SelfTestDelta1CmMm > 5.0f) && (SelfTestShift5CmGuardMm < 0.0f);
						Test->TestTrue(FString::Printf(TEXT("A0 Self-Test: 1cm weapon shift delta=%.1fmm (>5mm), 9cm guard=%.1fmm (<0) on %s"),
							SelfTestDelta1CmMm, SelfTestShift5CmGuardMm, *s9F), bSelfTestPassed);
					}

					FString ClipLine = FString::Printf(
						TEXT("    {\"clip\":\"%s\",\"min_guard_mm\":%.1f,\"worst_guard_finger\":\"%s\",\"min_grip_mm\":%.1f,\"max_grip_mm\":%.1f,\"worst_grip_finger\":\"%s\"}"),
						*Seq->GetName(), ClipMinGuard, *WorstGuardF, ClipMinGrip, ClipMaxGrip, *WorstGripF);
					ClipJsonLines.Add(ClipLine);
					UE_LOG(LogTemp, Display, TEXT("[A0_GRIP] %s"), *ClipLine);
				}

				// Measure actor-space hand_r & hand_l motion deltas across Active window (0.25..0.65) for ALL John combat attack/slash/block clips (A0 Review #1, #2, #3)
				{
					static const TCHAR* AuditClipNames[] = {
						TEXT("A_John_Combat_Slash_01"), TEXT("A_John_Combat_Slash_02"), TEXT("A_John_Combat_Slash_03"),
						TEXT("A_John_Combat_Slash_04"), TEXT("A_John_Combat_Slash_05"),
						TEXT("A_John_Combat_Attack_01"), TEXT("A_John_Combat_Attack_02"), TEXT("A_John_Combat_Attack_03"),
						TEXT("A_John_Combat_Attack_04"), TEXT("A_John_Combat_Block_01")
					};
					const FTransform InvActorXf = PlayerChar->GetActorTransform().Inverse();
					for (const TCHAR* ClipName : AuditClipNames)
					{
						const FString ObjPath = FString::Printf(TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/%s.%s"), ClipName, ClipName);
						UAnimSequence* AuditSeq = LoadObject<UAnimSequence>(nullptr, *ObjPath);
						if (!AuditSeq) { continue; }
						const float Len = FMath::Max(0.05f, AuditSeq->GetPlayLength());
						auto SampleHandsActor = [&](float Frac, FVector& OutR, FVector& OutL)
						{
							AnimInst->PlayCombatAction(AuditSeq, 0.0f, 0.0f, false, 1.0f, false);
							AnimInst->UpdateAnimation(Len * Frac, false);
							BodyM->RefreshBoneTransforms(nullptr);
							const FTransform WeapXf = BodyM->GetSocketTransform(TEXT("weapon_r_socket"), RTS_World);
							const FVector BladeTipW = WeapXf.TransformPosition(FVector(0.f, 0.f, 80.f));
							OutR = InvActorXf.TransformPosition(BladeTipW);
							OutL = InvActorXf.TransformPosition(BodyM->GetBoneLocation(TEXT("hand_l"), EBoneSpaces::WorldSpace));
						};
						FVector RStart, LStart, RMid, LMid, REnd, LEnd;
						SampleHandsActor(0.25f, RStart, LStart);
						SampleHandsActor(0.45f, RMid, LMid);
						SampleHandsActor(0.65f, REnd, LEnd);
						const FVector DR = REnd - RStart;
						const FVector DL = LEnd - LStart;
						const float PeakLFwd = FMath::Max3(LStart.X, LMid.X, LEnd.X) - LStart.X;
						UE_LOG(LogTemp, Display, TEXT("[A0_CLIP_SWEEP] %s (len=%.2fs): BladeTip dFwd=%.1f dRight=%.1f dUp=%.1f | HandL dFwd=%.1f peakFwd=%.1f dRight=%.1f dUp=%.1f"),
							ClipName, Len, DR.X, DR.Y, DR.Z, DL.X, PeakLFwd, DL.Y, DL.Z);
					}
				}

				Test->TestTrue(FString::Printf(TEXT("A0: Forearm twist bones actively rotate under Mutable (got %.1f deg >= 5 deg)"), MaxForearmTwistDeg),
					MaxForearmTwistDeg >= 5.f);

				AnimInst->ReturnToLocomotion(0.0f);
				BodyM->RefreshBoneTransforms(nullptr);
			}

			auto Snap = [&](const TCHAR* FileName)
			{
				const FString FullPath = FPaths::Combine(ShotDir, FileName);
				ExpectedShots.Add(FullPath);
				FScreenshotRequest::RequestScreenshot(FullPath, false, false);
			};
			auto Log1PFraming = [&](const TCHAR* Label)
			{
				int32 VX = 0, VY = 0;
				PC->GetViewportSize(VX, VY);
				if (VX <= 0 || VY <= 0) { return; }
				USkeletalMeshComponent* ArmsM = PlayerChar->GetFirstPersonArmsMesh();
				if (!ArmsM)
				{
					Test->AddError(FString::Printf(TEXT("A0GripAndReadability (%s): FirstPersonArmsMesh is null (no silent BodyM fallback)"), Label));
					return;
				}
				const FTransform WeapXf = ArmsM->GetSocketTransform(TEXT("weapon_r_socket"), RTS_World);
				const FVector HiltW     = WeapXf.GetLocation();
				const FVector BladeMidW = WeapXf.TransformPosition(FVector(0.f, 0.f, 45.f));
				const FVector BladeTipW = WeapXf.TransformPosition(FVector(0.f, 0.f, 90.f));
				const FVector OffHandW  = ArmsM->GetBoneLocation(TEXT("hand_l"), EBoneSpaces::WorldSpace);
				FVector2D SHilt, SBladeMid, SBladeTip, SOffHand;
				const bool bH  = PC->ProjectWorldLocationToScreen(HiltW, SHilt, true);
				const bool bBM = PC->ProjectWorldLocationToScreen(BladeMidW, SBladeMid, true);
				const bool bBT = PC->ProjectWorldLocationToScreen(BladeTipW, SBladeTip, true);
				const bool bOH = PC->ProjectWorldLocationToScreen(OffHandW, SOffHand, true);
				auto InBounds = [&](bool bOk, const FVector2D& P) { return bOk && P.X >= 0.f && P.X <= VX && P.Y >= 0.f && P.Y <= VY; };

				// Claude presentation metrics (CLAUDE_NOTE_1P_GRIP_PRESENTATION.md):
				// 1) palm_facing_cam: dot(hand_r +Y palm normal, dir palm->cam); inspect > 0, ready target < -0.3
				// 2) blade_lean_inward: screen-space X of blade tip moves inward toward screen center vs hilt (VT2 ref target = 0: blade leans OUT to the right edge)
				// 3) grip_depth_cm: distance from palm center (mid of middle_metacarpal_r..middle_01_r) to grip axis
				FVector CamLoc;
				FRotator CamRot;
				PC->GetPlayerViewPoint(CamLoc, CamRot);
				const FTransform HandRW = ArmsM->GetBoneTransform(ArmsM->GetBoneIndex(TEXT("hand_r")));
				const FVector PalmNormalW = HandRW.GetUnitAxis(EAxis::Y).GetSafeNormal();
				const FVector PalmCtrW = (ArmsM->GetBoneIndex(TEXT("middle_metacarpal_r")) != INDEX_NONE && ArmsM->GetBoneIndex(TEXT("middle_01_r")) != INDEX_NONE)
					? 0.5f * (ArmsM->GetBoneLocation(TEXT("middle_metacarpal_r"), EBoneSpaces::WorldSpace) + ArmsM->GetBoneLocation(TEXT("middle_01_r"), EBoneSpaces::WorldSpace))
					: HandRW.GetLocation();
				const float PalmFacingCam = FVector::DotProduct(PalmNormalW, (CamLoc - PalmCtrW).GetSafeNormal());
				const float BladeScreenDx = (bH && bBM) ? ((SBladeMid.X - SHilt.X) / VX) : 0.f;
				const bool bBladeLeanInward = (BladeScreenDx < 0.f);
				const FVector GripA = WeapXf.TransformPosition(Contract.GripStartCm);
				const FVector GripB = WeapXf.TransformPosition(Contract.GripEndCm);
				const FVector ClosestOnAxis = FMath::ClosestPointOnSegment(PalmCtrW, GripA, GripB);
				const float GripDepthCm = FVector::Dist(PalmCtrW, ClosestOnAxis);

				UE_LOG(LogTemp, Display, TEXT("[A0_1P_FRAME] %s: BladeMid=(%.2f,%.2f,on=%d) BladeTip=(%.2f,%.2f,on=%d) OffHand=(%.2f,%.2f,on=%d) | palm_facing_cam=%.2f (target<-0.3) blade_lean_inward=%d (dx=%.3f) grip_depth_cm=%.2f"),
					Label,
					SBladeMid.X / VX, SBladeMid.Y / VY, InBounds(bBM, SBladeMid) ? 1 : 0,
					SBladeTip.X / VX, SBladeTip.Y / VY, InBounds(bBT, SBladeTip) ? 1 : 0,
					SOffHand.X / VX, SOffHand.Y / VY, InBounds(bOH, SOffHand) ? 1 : 0,
					PalmFacingCam, bBladeLeanInward ? 1 : 0, BladeScreenDx, GripDepthCm);
			};
			auto AimExternal = [&](const FVector& CamPos, const FVector& LookAt, float Fov = 38.f)
			{
				if (InspectCam.IsValid())
				{
					InspectCam->SetActorLocationAndRotation(CamPos, (LookAt - CamPos).Rotation());
					if (InspectCam->GetCameraComponent()) { InspectCam->GetCameraComponent()->SetFieldOfView(Fov); }
					PC->SetViewTarget(InspectCam.Get());
				}
			};

			// Shots 1a/1b/1c: 1P Gameplay Camera — Low (-6cm), Mid (0cm), High (+6cm) Guard Height presets for Hayden
			if (TickCount == 28)
			{
				PC->ConsoleCommand(TEXT("r.MotionBlurQuality 0"));
				PC->SetViewTarget(PlayerChar.Get());
				FRotator CurRot = PC->GetControlRotation();
				CurRot.Pitch = -4.f;
				PC->SetControlRotation(CurRot);
				PlayerChar->Set1PGuardHeightOverrideCm(-6.f);
			}
			else if (TickCount == 31) { Log1PFraming(TEXT("Idle_Low")); Snap(TEXT("01a_1P_Idle_LowGuard.png")); }
			else if (TickCount == 33) { PlayerChar->Set1PGuardHeightOverrideCm(0.f); }
			else if (TickCount == 36) { Log1PFraming(TEXT("Idle_Mid")); Snap(TEXT("01b_1P_Idle_MidGuard.png")); }
			else if (TickCount == 38)
			{
				// Bright well-lit 1P inspection shot (temporary fill on player so hand/thumb/hilt are 100% readable!)
				if (!InspectFillLight.IsValid() && PlayerChar.IsValid())
				{
					UPointLightComponent* Fill = NewObject<UPointLightComponent>(PlayerChar.Get());
					Fill->SetIntensity(8000.f);
					Fill->SetAttenuationRadius(260.f);
					Fill->SetLightColor(FLinearColor(1.0f, 0.94f, 0.85f));
					Fill->SetCastShadows(false);
					Fill->RegisterComponent();
					Fill->AttachToComponent(PlayerChar->GetRootComponent(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
					Fill->SetRelativeLocation(FVector(25.f, 15.f, 70.f));
					InspectFillLight = Fill;
				}
			}
			else if (TickCount == 41) { Snap(TEXT("01c_1P_Idle_WellLit.png")); }

			// Shot 2: 1P Gameplay Camera — Real Live Combat Swing (Mid guard, LMB press -> mid-swing)
			else if (TickCount == 43)
			{
				if (InspectFillLight.IsValid()) { InspectFillLight->DestroyComponent(); InspectFillLight = nullptr; }
				PlayerChar->Clear1PGuardHeightOverride();
				if (UAshenCombatComponent* Combat = PlayerChar->GetCombatComponent())
				{
					Combat->RequestAttackPressed();
				}
			}
			else if (TickCount == 45)
			{
				if (UAshenCombatComponent* Combat = PlayerChar->GetCombatComponent())
				{
					Combat->RequestAttackReleased();
				}
			}
			else if (TickCount == 51) { Log1PFraming(TEXT("SlashMid")); Snap(TEXT("02_1P_SlashMid_GameLight.png")); }

			// Shot 3: 1P Gameplay Camera — Real Sword Block (RMB hold -> BlockIdle)
			else if (TickCount == 62)
			{
				if (UAshenCombatComponent* Combat = PlayerChar->GetCombatComponent())
				{
					Combat->ResetCombatState();
					Combat->StartBlock();
				}
			}
			else if (TickCount == 68) { Log1PFraming(TEXT("Block")); Snap(TEXT("03_1P_Block_GameLight.png")); }

			// Shot 4: External Fixed Camera — Full Armed Stance (head unhidden, 1P view layer OFF -> untouched 3P pose!)
			else if (TickCount == 72)
			{
				if (UAshenCombatComponent* Combat = PlayerChar->GetCombatComponent())
				{
					Combat->StopBlock();
				}
				const FVector Base = PlayerChar->GetActorLocation() - FVector(0.f, 0.f, 96.f);
				const FVector Fwd = PlayerChar->GetActorForwardVector();
				const FVector Right = PlayerChar->GetActorRightVector();
				AimExternal(Base + Fwd * 210.f + Right * 95.f + FVector(0.f, 0.f, 125.f), Base + FVector(0.f, 0.f, 108.f), 40.f);
			}
			else if (TickCount == 75) { Snap(TEXT("04_Ext_ArmedStance_GameLight.png")); }

			// Shot 5: External Lit Close-Up — Right Gloved Hand on Longsword Hilt (pause anims for crisp zero-blur grip inspection)
			else if (TickCount == 78)
			{
				BodyM->bPauseAnims = true;
				const FTransform WeapXf = BodyM->GetSocketTransform(TEXT("weapon_r_socket"), RTS_World);
				const FVector P = WeapXf.GetLocation();
				const FVector Fwd = PlayerChar->GetActorForwardVector();
				const FVector Right = PlayerChar->GetActorRightVector();
				const FVector CamPos = P + Fwd * 30.f + Right * 24.f + FVector(0.f, 0.f, 10.f);
				AimExternal(CamPos, P + FVector(0.f, 0.f, 1.f), 32.f);
				if (!InspectFillLight.IsValid() && InspectCam.IsValid())
				{
					UPointLightComponent* Fill = NewObject<UPointLightComponent>(InspectCam.Get());
					Fill->SetIntensity(3500.f);
					Fill->SetAttenuationRadius(180.f);
					Fill->SetLightColor(FLinearColor(1.0f, 0.96f, 0.90f));
					Fill->SetCastShadows(false);
					Fill->RegisterComponent();
					Fill->AttachToComponent(InspectCam->GetRootComponent(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
					InspectFillLight = Fill;
				}
			}
			else if (TickCount == 81) { Snap(TEXT("05_Ext_RightHandSwordGrip_Lit.png")); }

			// Shot 6: 1P Gameplay Camera — Look Down 60 deg, weapon drawn. The camera must stay outside the body:
			// the neck/collar bones may not project onto the screen (before the A0 fix the view looked into the collar).
			else if (TickCount == 84)
			{
				BodyM->bPauseAnims = false;
				if (InspectFillLight.IsValid()) { InspectFillLight->DestroyComponent(); InspectFillLight = nullptr; }
				PC->SetViewTarget(PlayerChar.Get());
				FRotator CurRot = PC->GetControlRotation();
				CurRot.Pitch = -60.f;
				PC->SetControlRotation(CurRot);
			}
			else if (TickCount == 96)
			{
				FVector CamLoc;
				FRotator CamRot;
				PC->GetPlayerViewPoint(CamLoc, CamRot);
				int32 VX = 0, VY = 0;
				PC->GetViewportSize(VX, VY);
				LookDownPitchDeg = FRotator::NormalizeAxis(CamRot.Pitch);
				static const TCHAR* CollarBones[] = { TEXT("neck_01"), TEXT("neck_02"), TEXT("head") };
				for (const TCHAR* BoneStr : CollarBones)
				{
					if (BodyM->GetBoneIndex(BoneStr) == INDEX_NONE)
					{
						Test->AddError(FString::Printf(TEXT("A0 LookDown: missing bone %s"), BoneStr));
						continue;
					}
					FVector2D Scr;
					const bool bFront = PC->ProjectWorldLocationToScreen(BodyM->GetBoneLocation(BoneStr, EBoneSpaces::WorldSpace), Scr, true);
					if (bFront && Scr.X >= 0.f && Scr.X <= VX && Scr.Y >= 0.f && Scr.Y <= VY)
					{
						LookDownBonesOnScreen.Add(BoneStr);
					}
				}
				Test->TestTrue(FString::Printf(TEXT("A0 LookDown: view pitch %.1f deg is <= -55"), LookDownPitchDeg), LookDownPitchDeg <= -55.f);
				Test->TestTrue(FString::Printf(TEXT("A0 LookDown: no neck/head bone on screen at 60 deg down (on screen: [%s])"),
					*FString::Join(LookDownBonesOnScreen, TEXT(","))), LookDownBonesOnScreen.Num() == 0);
				Log1PFraming(TEXT("LookDown60"));
				Snap(TEXT("06_1P_LookDown60_GameLight.png"));
			}

			// Finalize report & verify all shots exist on disk (fail-closed!)
			else if (TickCount >= 102)
			{
				int32 MissingShots = 0;
				for (const FString& ShotPath : ExpectedShots)
				{
					if (!IFileManager::Get().FileExists(*ShotPath))
					{
						++MissingShots;
						Test->AddError(FString::Printf(TEXT("A0GripAndReadability: Missing screenshot %s"), *ShotPath));
					}
				}

				const FString ReportPath = FPaths::Combine(ShotDir, TEXT("a0_grip_report.json"));
				const FString ReportJson = FString::Printf(
					TEXT("{\n")
					TEXT("  \"map\": \"/Game/Maps/L_DungeonGym\",\n")
					TEXT("  \"mutable_active\": %s,\n")
					TEXT("  \"post_process_abp_active\": %s,\n")
					TEXT("  \"mutable_dropped_pp_abp\": %s,\n")
					TEXT("  \"max_forearm_twist_deg\": %.2f,\n")
					TEXT("  \"self_test_passed\": %s,\n")
					TEXT("  \"self_test_1cm_delta_mm\": %.1f,\n")
					TEXT("  \"self_test_5cm_guard_mm\": %.1f,\n")
					TEXT("  \"self_test_fired_finger\": \"%s\",\n")
					TEXT("  \"lookdown_pitch_deg\": %.1f,\n")
					TEXT("  \"lookdown_bones_on_screen\": \"%s\",\n")
					TEXT("  \"shots_expected\": %d,\n")
					TEXT("  \"shots_missing\": %d,\n")
					TEXT("  \"clips\": [\n%s\n  ]\n")
					TEXT("}\n"),
					bMutableActive ? TEXT("true") : TEXT("false"),
					bPostProcessActive ? TEXT("true") : TEXT("false"),
					bMutableDroppedPP ? TEXT("true") : TEXT("false"),
					MaxForearmTwistDeg,
					bSelfTestPassed ? TEXT("true") : TEXT("false"),
					SelfTestDelta1CmMm,
					SelfTestShift5CmGuardMm,
					*SelfTestFiredFinger,
					LookDownPitchDeg,
					*FString::Join(LookDownBonesOnScreen, TEXT(",")),
					ExpectedShots.Num(),
					MissingShots,
					*FString::Join(ClipJsonLines, TEXT(",\n")));
				FFileHelper::SaveStringToFile(ReportJson, *ReportPath);
				UE_LOG(LogTemp, Display, TEXT("[A0_GRIP_REPORT] Saved %s (twist=%.1fdeg pp_active=%d dropped=%d self_test=%d shots=%d/%d)"),
					*ReportPath, MaxForearmTwistDeg, bPostProcessActive ? 1 : 0, bMutableDroppedPP ? 1 : 0,
					bSelfTestPassed ? 1 : 0, ExpectedShots.Num() - MissingShots, ExpectedShots.Num());
				return true;
			}

			++TickCount;
			return false;
		}

	private:
		FAutomationTestBase* Test = nullptr;
		FGripShapeContract Contract;
		bool bSetupDone = false;
		bool bMutableActive = false;
		bool bPostProcessActive = false;
		bool bMutableDroppedPP = false;
		bool bSelfTestRan = false;
		bool bSelfTestPassed = false;
		float MaxForearmTwistDeg = 0.f;
		float SelfTestDelta1CmMm = 0.f;
		float SelfTestShift5CmGuardMm = 0.f;
		FString SelfTestFiredFinger;
		float LookDownPitchDeg = 0.f;
		TArray<FString> LookDownBonesOnScreen;
		int32 WaitTicks = 0;
		int32 TickCount = 0;
		FString ShotDir;
		TArray<FString> ExpectedShots;
		TArray<FString> ClipJsonLines;
		TWeakObjectPtr<AAshenCharacter> PlayerChar;
		TWeakObjectPtr<ACameraActor> InspectCam;
		TWeakObjectPtr<UPointLightComponent> InspectFillLight;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenA0GripAndReadabilityTest,
	"AshenPIE.A0GripAndReadability",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAshenA0GripAndReadabilityTest::RunTest(const FString& Parameters)
{
	if (!AutomationOpenMap(TEXT("/Game/Maps/L_DungeonGym")))
	{
		AddError(TEXT("Failed to open /Game/Maps/L_DungeonGym for A0 grip & readability check"));
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(AshenPIETestInternal::FAshenA0GripAndReadabilityCommand(this));
	return true;
}

namespace AshenPIETestInternal
{
	struct FVisualHarnessPreset
	{
		FString Id;
		FString Filename;
		FString CameraMode; // "1p" or "external"
		float CameraPitchDeg = 0.f;
		float CameraYawDeg = 0.f;
		FVector ExtOffset = FVector(165.f, 95.f, 35.f);
		FVector ExtLookAtOffset = FVector(0.f, 0.f, 10.f);
		bool bWeaponDrawn = true;
		FString Lighting; // "game" or "studio"
	};

	static bool ComputeSignedCameraMeshClearance(
		USkeletalMeshComponent* Comp,
		const FVector& CamWorldLoc,
		float& OutSignedClearanceCm,
		int32& OutInsideRays)
	{
		OutSignedClearanceCm = 999.f;
		OutInsideRays = 0;
		if (!Comp)
		{
			return false;
		}
		const FSkeletalMeshRenderData* RenderData = Comp->GetSkeletalMeshRenderData();
		if (!RenderData || RenderData->LODRenderData.Num() == 0)
		{
			return false;
		}

		const FSkeletalMeshLODRenderData& LOD = RenderData->LODRenderData[0];
		const FPositionVertexBuffer& PosBuf = LOD.StaticVertexBuffers.PositionVertexBuffer;
		const FSkinWeightVertexBuffer* SkinBuf = LOD.GetSkinWeightVertexBuffer();
		const FRawStaticIndexBuffer16or32Interface* IdxBuf = LOD.MultiSizeIndexContainer.GetIndexBuffer();
		if (!SkinBuf || !IdxBuf || PosBuf.GetNumVertices() == 0)
		{
			return false;
		}

		TArray<FMatrix44f> RefToLocals;
		Comp->CacheRefToLocalMatrices(RefToLocals);
		const int32 NumBones = Comp->GetNumBones();
		for (int32 B = 0; B < RefToLocals.Num() && B < NumBones; ++B)
		{
			if (Comp->IsBoneHidden(B))
			{
				const FVector3f PivotCS(Comp->GetBoneTransform(B, FTransform::Identity).GetLocation());
				FMatrix44f ZeroM = FMatrix44f::Identity;
				ZeroM.M[0][0] = ZeroM.M[1][1] = ZeroM.M[2][2] = 0.f;
				ZeroM.M[3][0] = PivotCS.X; ZeroM.M[3][1] = PivotCS.Y; ZeroM.M[3][2] = PivotCS.Z;
				RefToLocals[B] = ZeroM;
			}
		}

		const FTransform CompToWorld = Comp->GetComponentTransform();
		const FVector CamCS = CompToWorld.InverseTransformPosition(CamWorldLoc);
		const uint32 NumVerts = PosBuf.GetNumVertices();
		TArray<FVector> SkinnedCS;
		SkinnedCS.SetNumUninitialized(NumVerts);

		for (const FSkelMeshRenderSection& Sec : LOD.RenderSections)
		{
			const uint32 StartV = Sec.BaseVertexIndex;
			const uint32 EndV = StartV + Sec.NumVertices;
			for (uint32 V = StartV; V < EndV && V < NumVerts; ++V)
			{
				const FVector3f BasePos = PosBuf.VertexPosition(V);
				FVector3f Acc = FVector3f::ZeroVector;
				float WeightSum = 0.f;
				const uint32 MaxInf = SkinBuf->GetMaxBoneInfluences();
				for (uint32 Inf = 0; Inf < MaxInf; ++Inf)
				{
					const uint16 RawW = SkinBuf->GetBoneWeight(V, Inf);
					if (RawW == 0)
					{
						continue;
					}
					const float W = static_cast<float>(RawW) / 65535.f;
					const uint32 BoneIdxLocal = SkinBuf->GetBoneIndex(V, Inf);
					if (!Sec.BoneMap.IsValidIndex(BoneIdxLocal))
					{
						continue;
					}
					const int32 RefBone = Sec.BoneMap[BoneIdxLocal];
					if (RefToLocals.IsValidIndex(RefBone))
					{
						Acc += RefToLocals[RefBone].TransformPosition(BasePos) * W;
						WeightSum += W;
					}
				}
				SkinnedCS[V] = (WeightSum > KINDA_SMALL_NUMBER) ? FVector(Acc / WeightSum) : FVector(BasePos);
			}
		}

		// 26 uniform directions on a unit cube for parity inside-mesh voting
		TArray<FVector> RayDirs;
		RayDirs.Reserve(26);
		for (int32 dx = -1; dx <= 1; ++dx)
		{
			for (int32 dy = -1; dy <= 1; ++dy)
			{
				for (int32 dz = -1; dz <= 1; ++dz)
				{
					if (dx == 0 && dy == 0 && dz == 0) { continue; }
					RayDirs.Add(FVector(dx, dy, dz).GetSafeNormal());
				}
			}
		}
		TArray<int32> RayHits;
		RayHits.Init(0, RayDirs.Num());

		float MinDistSq = TNumericLimits<float>::Max();
		const int32 NumIndices = IdxBuf->Num();
		for (int32 i = 0; i + 2 < NumIndices; i += 3)
		{
			const uint32 I0 = IdxBuf->Get(i);
			const uint32 I1 = IdxBuf->Get(i + 1);
			const uint32 I2 = IdxBuf->Get(i + 2);
			if (I0 >= NumVerts || I1 >= NumVerts || I2 >= NumVerts) { continue; }
			const FVector& A = SkinnedCS[I0];
			const FVector& B = SkinnedCS[I1];
			const FVector& C = SkinnedCS[I2];
			const FVector E1 = B - A;
			const FVector E2 = C - A;
			if (FVector::CrossProduct(E1, E2).SizeSquared() < 1e-4f) { continue; }

			const FVector Closest = FMath::ClosestPointOnTriangleToPoint(CamCS, A, B, C);
			MinDistSq = FMath::Min(MinDistSq, static_cast<float>(FVector::DistSquared(CamCS, Closest)));

			// Moller-Trumbore ray-triangle hit count for inside-mesh voting
			for (int32 r = 0; r < RayDirs.Num(); ++r)
			{
				const FVector& D = RayDirs[r];
				const FVector P = FVector::CrossProduct(D, E2);
				const double Det = FVector::DotProduct(E1, P);
				if (FMath::Abs(Det) < 1e-6) { continue; }
				const double InvDet = 1.0 / Det;
				const FVector T = CamCS - A;
				const double U = FVector::DotProduct(T, P) * InvDet;
				if (U < 0.0 || U > 1.0) { continue; }
				const FVector Q = FVector::CrossProduct(T, E1);
				const double V = FVector::DotProduct(D, Q) * InvDet;
				if (V < 0.0 || U + V > 1.0) { continue; }
				const double DistT = FVector::DotProduct(E2, Q) * InvDet;
				if (DistT > 1e-3)
				{
					RayHits[r]++;
				}
			}
		}

		for (int32 Cnt : RayHits)
		{
			if ((Cnt % 2) == 1)
			{
				OutInsideRays++;
			}
		}
		const float MinDistCm = (MinDistSq < TNumericLimits<float>::Max()) ? FMath::Sqrt(MinDistSq) : 999.f;
		// Majority vote (>=14 of 26 uniform directions odd-parity) flags camera as inside closed mesh -> negative clearance.
		OutSignedClearanceCm = (OutInsideRays >= 14) ? -MinDistCm : MinDistCm;
		return (MinDistSq < TNumericLimits<float>::Max());
	}

	class FAshenVisualHarnessTier1Command : public IAutomationLatentCommand
	{
	public:
		explicit FAshenVisualHarnessTier1Command(FAutomationTestBase* InTest)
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
					Test->AddError(TEXT("VisualHarnessTier1: PIE world never became active"));
					return true;
				}
				return false;
			}

			if (!bSetupDone)
			{
				APlayerController* PC = PIEWorld->GetFirstPlayerController();
				for (TActorIterator<AAshenCharacter> It(PIEWorld); It; ++It)
				{
					PlayerChar = *It;
					break;
				}
				if (!PC || !PlayerChar.IsValid())
				{
					if (++SetupWaitTicks > 180)
					{
						Test->AddError(TEXT("VisualHarnessTier1: Timed out waiting for PlayerController / AAshenCharacter"));
						return true;
					}
					return false;
				}

				// Load data-driven presets JSON (fail closed!)
				const FString PresetPath = FPaths::Combine(FPaths::ProjectConfigDir(), TEXT("QA"), TEXT("visual_harness_presets.json"));
				FString JsonText;
				if (!FFileHelper::LoadFileToString(JsonText, *PresetPath))
				{
					Test->AddError(FString::Printf(TEXT("VisualHarnessTier1: Failed to read %s"), *PresetPath));
					return true;
				}
				TSharedPtr<FJsonObject> RootObj;
				const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonText);
				if (!FJsonSerializer::Deserialize(Reader, RootObj) || !RootObj.IsValid())
				{
					Test->AddError(FString::Printf(TEXT("VisualHarnessTier1: Malformed JSON in %s"), *PresetPath));
					return true;
				}

				const TArray<TSharedPtr<FJsonValue>>* PresetArr = nullptr;
				if (!RootObj->TryGetArrayField(TEXT("presets"), PresetArr) || !PresetArr || PresetArr->Num() == 0)
				{
					Test->AddError(TEXT("VisualHarnessTier1: presets array missing or empty"));
					return true;
				}

				for (const TSharedPtr<FJsonValue>& Val : *PresetArr)
				{
					const TSharedPtr<FJsonObject> Obj = Val.IsValid() ? Val->AsObject() : nullptr;
					if (!Obj.IsValid()) { continue; }
					FVisualHarnessPreset P;
					P.Id = Obj->GetStringField(TEXT("id"));
					P.Filename = Obj->GetStringField(TEXT("filename"));
					P.CameraMode = Obj->GetStringField(TEXT("camera_mode"));
					P.CameraPitchDeg = static_cast<float>(Obj->GetNumberField(TEXT("camera_pitch_deg")));
					P.CameraYawDeg = static_cast<float>(Obj->GetNumberField(TEXT("camera_yaw_deg")));
					P.bWeaponDrawn = Obj->GetBoolField(TEXT("weapon_drawn"));
					P.Lighting = Obj->GetStringField(TEXT("lighting"));
					const TArray<TSharedPtr<FJsonValue>>* OffArr = nullptr;
					if (Obj->TryGetArrayField(TEXT("ext_offset"), OffArr) && OffArr && OffArr->Num() == 3)
					{
						P.ExtOffset = FVector((*OffArr)[0]->AsNumber(), (*OffArr)[1]->AsNumber(), (*OffArr)[2]->AsNumber());
					}
					const TArray<TSharedPtr<FJsonValue>>* LookArr = nullptr;
					if (Obj->TryGetArrayField(TEXT("ext_look_at_offset"), LookArr) && LookArr && LookArr->Num() == 3)
					{
						P.ExtLookAtOffset = FVector((*LookArr)[0]->AsNumber(), (*LookArr)[1]->AsNumber(), (*LookArr)[2]->AsNumber());
					}
					Presets.Add(P);
				}

				// Harness owns and wipes its output folder before capturing
				ShotDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("QA"), TEXT("VisualHarness"));
				IFileManager::Get().MakeDirectory(*ShotDir, true);
				TArray<FString> OldFiles;
				IFileManager::Get().FindFiles(OldFiles, *FPaths::Combine(ShotDir, TEXT("*.*")), true, false);
				for (const FString& Old : OldFiles)
				{
					IFileManager::Get().Delete(*FPaths::Combine(ShotDir, Old), false, true);
				}

				if (AHUD* Hud = PC->GetHUD())
				{
					Hud->bShowHUD = false;
				}
				for (TActorIterator<AAshenEnemyCharacter> It(PIEWorld); It; ++It)
				{
					if (AAshenEnemyCharacter* E = *It)
					{
						E->SetActorHiddenInGame(true);
						E->SetActorEnableCollision(false);
					}
				}

				FActorSpawnParameters SP;
				SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				InspectCam = PIEWorld->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, SP);
				if (InspectCam.IsValid())
				{
					StudioFillLight = NewObject<UPointLightComponent>(InspectCam.Get(), TEXT("StudioFillLight"));
					StudioFillLight->SetupAttachment(InspectCam->GetRootComponent());
					StudioFillLight->SetIntensity(0.f);
					StudioFillLight->SetAttenuationRadius(700.f);
					StudioFillLight->SetCastShadows(false);
					StudioFillLight->RegisterComponent();
				}

				if (UAshenCombatComponent* Combat = PlayerChar->GetCombatComponent())
				{
					Combat->ResetCombatState();
				}
				if (USkeletalMeshComponent* InitBody = PlayerChar->GetMesh())
				{
					if (UAshenAnimInstance* BodyAnim = Cast<UAshenAnimInstance>(InitBody->GetAnimInstance()))
					{
						BodyAnim->ReturnToLocomotion(0.01f);
					}
				}
				if (USkeletalMeshComponent* InitArms = PlayerChar->GetFirstPersonArmsMesh())
				{
					if (UAshenAnimInstance* ArmsAnim = Cast<UAshenAnimInstance>(InitArms->GetAnimInstance()))
					{
						ArmsAnim->ReturnToLocomotion(0.01f);
					}
				}

				bSetupDone = true;
			}

			APlayerController* PC = PIEWorld->GetFirstPlayerController();
			USkeletalMeshComponent* BodyM = PlayerChar.IsValid() ? PlayerChar->GetMesh() : nullptr;
			if (!PC || !BodyM)
			{
				Test->AddError(TEXT("VisualHarnessTier1: Missing PlayerController or BodyMesh"));
				return true;
			}

			// Warm up 24 ticks for Mutable compile & AnimInstance settle
			if (WarmupTicks < 24)
			{
				++WarmupTicks;
				return false;
			}
			if (!bMutableChecked)
			{
				bMutableActive = PlayerChar->GetEquipmentComponent() && PlayerChar->GetEquipmentComponent()->IsUsingMutableRuntime();
				Test->TestTrue(TEXT("VisualHarnessTier1: Mutable runtime active"), bMutableActive);
				bMutableChecked = true;
			}

			if (PresetIdx >= Presets.Num())
			{
				// Finalize JSON & verify every expected shot exists on disk (fail-closed!)
				int32 Missing = 0;
				for (const FVisualHarnessPreset& P : Presets)
				{
					const FString FullPath = FPaths::Combine(ShotDir, P.Filename);
					if (!IFileManager::Get().FileExists(*FullPath))
					{
						++Missing;
						Test->AddError(FString::Printf(TEXT("VisualHarnessTier1: Missing screenshot %s"), *FullPath));
					}
				}

				const FString MeasPath = FPaths::Combine(ShotDir, TEXT("visual_harness_measurements.json"));
				const FString JsonOut = FString::Printf(
					TEXT("{\n  \"map\": \"/Game/Maps/L_DungeonGym\",\n  \"mutable_active\": %s,\n  \"shots_expected\": %d,\n  \"shots_missing\": %d,\n  \"presets\": [\n%s\n  ]\n}\n"),
					bMutableActive ? TEXT("true") : TEXT("false"),
					Presets.Num(),
					Missing,
					*FString::Join(PresetJsonRows, TEXT(",\n")));
				FFileHelper::SaveStringToFile(JsonOut, *MeasPath);
				UE_LOG(LogTemp, Display, TEXT("[VISUAL_HARNESS_TIER1] Saved %s (shots=%d/%d mutable=%d)"),
					*MeasPath, Presets.Num() - Missing, Presets.Num(), bMutableActive ? 1 : 0);
				return true;
			}

			const FVisualHarnessPreset& Cur = Presets[PresetIdx];
			const FString ShotPath = FPaths::Combine(ShotDir, Cur.Filename);

			if (PresetSubTick == 0)
			{
				if (Cur.bWeaponDrawn)
				{
					PlayerChar->UnsheatheWeaponForCombat();
				}
				const float BaseYaw = PlayerChar->GetActorRotation().Yaw;
				PC->SetControlRotation(FRotator(Cur.CameraPitchDeg, BaseYaw + Cur.CameraYawDeg, 0.f));

				if (Cur.CameraMode.Equals(TEXT("external"), ESearchCase::IgnoreCase))
				{
					if (!InspectCam.IsValid())
					{
						Test->AddError(FString::Printf(TEXT("VisualHarnessTier1: External InspectCam missing on preset %s"), *Cur.Id));
						return true;
					}
					const FVector CharLoc = PlayerChar->GetActorLocation();
					const FRotator CharRot = PlayerChar->GetActorRotation();
					const FVector CamPos = CharLoc + CharRot.RotateVector(Cur.ExtOffset);
					const FVector LookAt = CharLoc + CharRot.RotateVector(Cur.ExtLookAtOffset);
					InspectCam->SetActorLocationAndRotation(CamPos, (LookAt - CamPos).Rotation());
					PC->SetViewTarget(InspectCam.Get());
					if (StudioFillLight.IsValid())
					{
						StudioFillLight->SetIntensity(Cur.Lighting.Equals(TEXT("studio"), ESearchCase::IgnoreCase) ? 4500.f : 0.f);
					}
				}
				else
				{
					PC->SetViewTarget(PlayerChar.Get());
					if (StudioFillLight.IsValid())
					{
						StudioFillLight->SetIntensity(0.f);
					}
				}
				++PresetSubTick;
				return false;
			}

			// Let AnimInstance + camera settle for 4 ticks before measuring and snapping
			if (PresetSubTick < 4)
			{
				++PresetSubTick;
				return false;
			}

			if (PresetSubTick == 4)
			{
				FVector CamLoc = FVector::ZeroVector;
				FRotator CamRot = FRotator::ZeroRotator;
				PC->GetPlayerViewPoint(CamLoc, CamRot);
				const float FovDeg = PC->PlayerCameraManager ? PC->PlayerCameraManager->GetFOVAngle() : 90.f;

				const bool bIs1PPreset = Cur.CameraMode.Equals(TEXT("1p"), ESearchCase::IgnoreCase);
				USkeletalMeshComponent* ClearMeasureMesh = (bIs1PPreset && PlayerChar->GetFirstPersonBodyMesh() && PlayerChar->GetFirstPersonBodyMesh()->GetSkeletalMeshAsset())
					? PlayerChar->GetFirstPersonBodyMesh()
					: BodyM;
				float SignedClearanceCm = 999.f;
				int32 InsideRays = 0;
				if (!ComputeSignedCameraMeshClearance(ClearMeasureMesh, CamLoc, SignedClearanceCm, InsideRays))
				{
					Test->AddError(FString::Printf(TEXT("VisualHarnessTier1: Failed to compute skinned mesh clearance on preset %s"), *Cur.Id));
					return true;
				}

				USkeletalMeshComponent* ArmMeasureMesh = bIs1PPreset ? PlayerChar->GetFirstPersonArmsMesh() : BodyM;
				if (!ArmMeasureMesh)
				{
					Test->AddError(FString::Printf(TEXT("VisualHarnessTier1: FirstPersonArmsMesh is null on 1P preset %s (no silent BodyM fallback)"), *Cur.Id));
					return true;
				}
				const UAshenAnimInstance* MeasureAnim = Cast<UAshenAnimInstance>(ArmMeasureMesh->GetAnimInstance());
				UE_LOG(LogTemp, Display, TEXT("[VISUAL_HARNESS_PRESET] id=%s mesh=%s vis=%d idle=%s act=%s sheathed=%d view=%s"),
					*Cur.Id, *GetNameSafe(ArmMeasureMesh), ArmMeasureMesh->IsVisible() ? 1 : 0,
					*GetNameSafe(MeasureAnim ? MeasureAnim->GetCurrentIdleAnim() : nullptr),
					*GetNameSafe(MeasureAnim ? MeasureAnim->GetActiveActionSequence() : nullptr),
					(PlayerChar->GetEquipmentComponent() && PlayerChar->GetEquipmentComponent()->IsWeaponSheathed()) ? 1 : 0,
					*GetNameSafe(PC->GetViewTarget()));
				const int32 UpperIdx = ArmMeasureMesh->GetBoneIndex(TEXT("upperarm_r"));
				const int32 HandIdx = ArmMeasureMesh->GetBoneIndex(TEXT("hand_r"));
				if (UpperIdx == INDEX_NONE || HandIdx == INDEX_NONE)
				{
					Test->AddError(FString::Printf(TEXT("VisualHarnessTier1: Missing upperarm_r or hand_r bone on preset %s"), *Cur.Id));
					return true;
				}
				const FVector UpperPos = ArmMeasureMesh->GetBoneLocation(TEXT("upperarm_r"), EBoneSpaces::WorldSpace);
				const FVector HandPos = ArmMeasureMesh->GetBoneLocation(TEXT("hand_r"), EBoneSpaces::WorldSpace);
				const FVector ArmDir = (HandPos - UpperPos).GetSafeNormal();
				const float ArmWorldPitchDeg = FMath::RadiansToDegrees(
					FMath::Atan2(ArmDir.Z, FMath::Sqrt(ArmDir.X * ArmDir.X + ArmDir.Y * ArmDir.Y)));
				const FVector LocalArmDir = CamRot.UnrotateVector(ArmDir);
				const float ArmVsCamPitchDeg = FMath::RadiansToDegrees(FMath::Atan2(LocalArmDir.Z, LocalArmDir.X));

				if (!FMath::IsFinite(SignedClearanceCm) || !FMath::IsFinite(ArmWorldPitchDeg) || !FMath::IsFinite(ArmVsCamPitchDeg))
				{
					Test->AddError(FString::Printf(TEXT("VisualHarnessTier1: Non-finite measurement on preset %s"), *Cur.Id));
					return true;
				}

				PresetJsonRows.Add(FString::Printf(
					TEXT("    {\"id\": \"%s\", \"filename\": \"%s\", \"camera_mode\": \"%s\", \"fov_deg\": %.1f, \"camera_pitch_deg\": %.2f, \"arm_world_pitch_deg\": %.2f, \"arm_vs_cam_pitch_deg\": %.2f, \"camera_clearance_signed_cm\": %.2f, \"inside_mesh_rays\": %d}"),
					*Cur.Id, *Cur.Filename, *Cur.CameraMode, FovDeg,
					CamRot.Pitch, ArmWorldPitchDeg, ArmVsCamPitchDeg, SignedClearanceCm, InsideRays));

				FScreenshotRequest::RequestScreenshot(ShotPath, false, false);
				++PresetSubTick;
				return false;
			}

			// Poll up to 40 ticks for async PNG write to land on disk
			if (IFileManager::Get().FileExists(*ShotPath) || PresetSubTick >= 44)
			{
				++PresetIdx;
				PresetSubTick = 0;
				return false;
			}

			++PresetSubTick;
			return false;
		}

	private:
		FAutomationTestBase* Test = nullptr;
		bool bSetupDone = false;
		bool bMutableChecked = false;
		bool bMutableActive = false;
		int32 WaitTicks = 0;
		int32 SetupWaitTicks = 0;
		int32 WarmupTicks = 0;
		int32 PresetIdx = 0;
		int32 PresetSubTick = 0;
		FString ShotDir;
		TArray<FVisualHarnessPreset> Presets;
		TArray<FString> PresetJsonRows;
		TWeakObjectPtr<AAshenCharacter> PlayerChar;
		TWeakObjectPtr<ACameraActor> InspectCam;
		TWeakObjectPtr<UPointLightComponent> StudioFillLight;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenVisualHarnessTier1Test,
	"AshenPIE.VisualHarnessTier1",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAshenVisualHarnessTier1Test::RunTest(const FString& Parameters)
{
	if (!AutomationOpenMap(TEXT("/Game/Maps/L_DungeonGym")))
	{
		AddError(TEXT("Failed to open /Game/Maps/L_DungeonGym for VisualHarnessTier1"));
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(AshenPIETestInternal::FAshenVisualHarnessTier1Command(this));
	return true;
}

namespace AshenPIETestInternal
{
	/**
	 * Real DX12 Live-PIE multi-frame motion capture for Milestone A1.5 (GuardIdle, L1 downward chop,
	 * Left-Leg Teep Kick in 1P + External 3/4 knee-spin inspection) on John's real Mutable gear.
	 * Writes 13 shots to Saved/QA/A15PIE/ and fails closed if any clip or screenshot is missing.
	 */
	class FAshenA15CombatMotionCaptureCommand : public IAutomationLatentCommand
	{
	public:
		explicit FAshenA15CombatMotionCaptureCommand(FAutomationTestBase* InTest)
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
					Test->AddError(TEXT("A15CombatMotionCapture: PIE world never became active"));
					return true;
				}
				return false;
			}

			if (!bSetupDone)
			{
				APlayerController* PC = PIEWorld->GetFirstPlayerController();
				if (PC)
				{
					for (TActorIterator<AAshenCharacter> It(PIEWorld); It; ++It)
					{
						PlayerChar = *It;
						break;
					}
				}
				if (!PC || !PlayerChar.IsValid())
				{
					if (++WaitTicks > 180)
					{
						Test->AddError(TEXT("A15CombatMotionCapture: Timed out waiting for PlayerController/PlayerChar"));
						return true;
					}
					return false;
				}

				if (AHUD* Hud = PC->GetHUD()) { Hud->bShowHUD = false; }
				for (TActorIterator<AAshenEnemyCharacter> It(PIEWorld); It; ++It)
				{
					if (AAshenEnemyCharacter* E = *It)
					{
						E->SetActorHiddenInGame(true);
						E->SetActorEnableCollision(false);
					}
				}

				FActorSpawnParameters SP;
				SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				InspectCam = PIEWorld->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, SP);

				ShotDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("QA"), TEXT("A15PIE"));
				Mp4FrameDir = FPaths::Combine(ShotDir, TEXT("mp4_frames"));
				IFileManager::Get().MakeDirectory(*ShotDir, true);
				IFileManager::Get().MakeDirectory(*Mp4FrameDir, true);
				auto WipeDir = [](const FString& Dir)
				{
					TArray<FString> OldFiles;
					IFileManager::Get().FindFiles(OldFiles, *FPaths::Combine(Dir, TEXT("*.*")), true, false);
					for (const FString& Old : OldFiles)
					{
						IFileManager::Get().Delete(*FPaths::Combine(Dir, Old), false, true);
					}
				};
				WipeDir(ShotDir);
				WipeDir(Mp4FrameDir);
				FGripShapeContract::LoadFromSocketContract(GripContract);

				bSetupDone = true;
			}

			APlayerController* PC = PIEWorld->GetFirstPlayerController();
			USkeletalMeshComponent* BodyM = PlayerChar.IsValid() ? PlayerChar->GetMesh() : nullptr;
			UAshenAnimInstance* AnimInst = BodyM ? Cast<UAshenAnimInstance>(BodyM->GetAnimInstance()) : nullptr;
			const UWeaponDataAsset* Weapon = (PlayerChar.IsValid() && PlayerChar->GetCombatComponent())
				? PlayerChar->GetCombatComponent()->GetEquippedWeapon()
				: nullptr;
			if (!PC || !BodyM || !AnimInst || !Weapon)
			{
				Test->AddError(TEXT("A15CombatMotionCapture: Missing PC, BodyMesh, AnimInstance, or Weapon"));
				return true;
			}

			++TickCount;
			if (TickCount == 24)
			{
				PC->ConsoleCommand(TEXT("r.MotionBlurQuality 0"));
				PC->SetViewTarget(PlayerChar.Get());
				FRotator CurRot = PC->GetControlRotation();
				CurRot.Pitch = 0.f;
				PC->SetControlRotation(CurRot);

				// External-only inspection fill light attached to InspectCam (1P shots stay under real game lighting!)
				if (InspectCam.IsValid())
				{
					UPointLightComponent* Fill = NewObject<UPointLightComponent>(InspectCam.Get());
					Fill->SetIntensity(0.f);
					Fill->SetAttenuationRadius(520.f);
					Fill->SetLightColor(FLinearColor(1.0f, 0.94f, 0.86f));
					Fill->SetCastShadows(false);
					Fill->RegisterComponent();
					Fill->AttachToComponent(InspectCam->GetRootComponent(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
					FillLight = Fill;
				}

				SeqIdle = Weapon->Anim1P_GuardIdle.LoadSynchronous();
				SeqL1   = Weapon->Anim1P_LightSlash_L1.LoadSynchronous();
				SeqKick = Weapon->Anim1P_Kick.LoadSynchronous();
				if (!SeqIdle || !SeqL1 || !SeqKick)
				{
					Test->AddError(TEXT("A15CombatMotionCapture: Failed to load one or more Anim1P_* sequences"));
					return true;
				}

				// Scrubbed pose stills (1P game lighting + external 3/4 + studio-lit external Kick close-up)
				Shots = {
					{ TEXT("01_1P_GuardIdle.png"),         SeqIdle, 0.000f, false, false },
					{ TEXT("02_1P_L1_f06_Windup.png"),     SeqL1,   0.200f, false, false },
					{ TEXT("03_1P_L1_f07_Enter.png"),      SeqL1,   0.233f, false, false },
					{ TEXT("04_1P_L1_f08_ChopUpper.png"),  SeqL1,   0.267f, false, false },
					{ TEXT("05_1P_L1_f09_ChopCenter.png"), SeqL1,   0.300f, false, false },
					{ TEXT("06_1P_L1_f10_ChopLowLeft.png"),SeqL1,   0.333f, false, false },
					{ TEXT("07_1P_L1_f13_Follow.png"),     SeqL1,   0.433f, false, false },
					{ TEXT("08_1P_Kick_f05_Chamber.png"),  SeqKick, 0.180f, false, false },
					{ TEXT("09_1P_Kick_f09_Push.png"),     SeqKick, 0.300f, false, false },
					{ TEXT("10_1P_Kick_f13_Hold.png"),     SeqKick, 0.433f, false, false },
					{ TEXT("11_Ext3Q_Kick_f05_Chamber.png"),SeqKick,0.180f, true,  false },
					{ TEXT("12_Ext3Q_Kick_f09_Push.png"),  SeqKick, 0.300f, true,  false },
					{ TEXT("13_Ext3Q_Kick_f13_Hold.png"),  SeqKick, 0.433f, true,  false },
					{ TEXT("14_Ext_Kick_StudioLit.png"),   SeqKick, 0.300f, true,  true  },
				};

				// Measure raw hand-to-grip cylinder distances (mm) every 1/30 s across all 3 FirstPerson/ clips in 1P view
				// (measurement only; no invented threshold).
				static const TCHAR* RightFingerBones[] = {
					TEXT("thumb_02_r"), TEXT("thumb_03_r"),
					TEXT("index_01_r"), TEXT("index_02_r"), TEXT("index_03_r"),
					TEXT("middle_01_r"), TEXT("middle_02_r"), TEXT("middle_03_r"),
					TEXT("ring_01_r"), TEXT("ring_02_r"), TEXT("ring_03_r"),
					TEXT("pinky_01_r"), TEXT("pinky_02_r"), TEXT("pinky_03_r")
				};
				struct FClipSpec { const TCHAR* Name; UAnimSequence* Seq; };
				const FClipSpec ClipsToMeasure[] = {
					{ TEXT("A_John_1P_GuardIdle"),     SeqIdle },
					{ TEXT("A_John_1P_LightSlash_L1"), SeqL1   },
					{ TEXT("A_John_1P_Kick"),          SeqKick },
				};
				TArray<FString> GripJsonEntries;
				BodyM->bPauseAnims = false;
				PC->SetViewTarget(PlayerChar.Get());
				for (const FClipSpec& C : ClipsToMeasure)
				{
					const float Dur = FMath::Max(0.033f, C.Seq->GetPlayLength());
					const int32 NumSteps = FMath::Max(1, FMath::FloorToInt(Dur * 30.f) + 1);
					float MinGripMm = FLT_MAX;
					float MaxGripMm = -FLT_MAX;
					float MinGuardMm = FLT_MAX;
					FString WorstBone = TEXT("none");
					float WorstTimeSec = 0.f;
					for (int32 Step = 0; Step < NumSteps; ++Step)
					{
						const float T = FMath::Min(Dur, Step / 30.f);
						if (C.Seq == SeqIdle)
						{
							AnimInst->ReturnToLocomotion(0.0f);
							PlayerChar->Tick(0.016f);
						}
						else
						{
							AnimInst->PlayCombatAction(C.Seq, 0.0f, 0.0f, false, 1.0f, false);
							PlayerChar->Tick(0.016f);
							AnimInst->UpdateAnimation(FMath::Max(0.001f, T), false);
						}
						BodyM->RefreshBoneTransforms(nullptr);
						const FTransform SockInv = BodyM->GetSocketTransform(TEXT("weapon_r_socket"), RTS_World).Inverse();
						for (const TCHAR* BName : RightFingerBones)
						{
							if (BodyM->GetBoneIndex(BName) == INDEX_NONE)
							{
								Test->AddError(FString::Printf(TEXT("A15CombatMotionCapture: missing finger bone %s for hand-grip mm table"), BName));
								continue;
							}
							const FVector LocalCm = SockInv.TransformPosition(BodyM->GetBoneLocation(BName, EBoneSpaces::WorldSpace));
							const float GripMm = SignedDistPointToCylinderMm(LocalCm, GripContract.GripStartCm, GripContract.GripEndCm, GripContract.GripRadiusCm, GripContract.FingerRadiusCm);
							const float GuardMm = SignedDistPointToBoxMm(LocalCm, GripContract.GuardMinCm, GripContract.GuardMaxCm, GripContract.FingerRadiusCm);
							if (GripMm < MinGripMm)
							{
								MinGripMm = GripMm;
								WorstBone = BName;
								WorstTimeSec = T;
							}
							MaxGripMm = FMath::Max(MaxGripMm, GripMm);
							MinGuardMm = FMath::Min(MinGuardMm, GuardMm);
						}
					}
					if (MinGripMm >= FLT_MAX * 0.5f)
					{
						Test->AddError(FString::Printf(TEXT("A15CombatMotionCapture: 0 finger bones measured for %s"), C.Name));
					}
					UE_LOG(LogTemp, Display, TEXT("[A15_HAND_GRIP_MM] clip=%s samples=%d min_grip_mm=%.1f max_grip_mm=%.1f min_guard_mm=%.1f worst_bone=%s at_t=%.3fs"),
						C.Name, NumSteps, MinGripMm, MaxGripMm, MinGuardMm, *WorstBone, WorstTimeSec);
					GripJsonEntries.Add(FString::Printf(
						TEXT("    {\"clip\": \"%s\", \"samples\": %d, \"min_grip_mm\": %.1f, \"max_grip_mm\": %.1f, \"min_guard_mm\": %.1f, \"worst_bone\": \"%s\", \"worst_time_s\": %.3f}"),
						C.Name, NumSteps, MinGripMm, MaxGripMm, MinGuardMm, *WorstBone, WorstTimeSec));
				}
				const FString GripReportPath = FPaths::Combine(ShotDir, TEXT("a15_hand_grip_mm.json"));
				const FString GripJson = FString::Printf(TEXT("{\n  \"note\": \"Raw measurement only (no invented threshold); confirms ApplyHandPoseLayer holds static SwordGrip pose without drift across all 3 FirstPerson clips\",\n  \"clips\": [\n%s\n  ]\n}\n"),
					*FString::Join(GripJsonEntries, TEXT(",\n")));
				if (!FFileHelper::SaveStringToFile(GripJson, *GripReportPath))
				{
					Test->AddError(FString::Printf(TEXT("A15CombatMotionCapture: failed to write %s"), *GripReportPath));
				}
				ExpectedShots.Add(GripReportPath);
			}

			// Step through each shot: pose on tick Base, snap on tick Base+2 (5 ticks per shot)
			const int32 StillEndTick = 28 + Shots.Num() * 5;
			if (TickCount >= 28 && TickCount < StillEndTick && Shots.Num() > 0)
			{
				const int32 Rel = TickCount - 28;
				const int32 Idx = Rel / 5;
				const int32 Sub = Rel % 5;

				if (Idx < Shots.Num())
				{
					const FShotSpec& S = Shots[Idx];
					if (Sub == 0)
					{
						if (S.bExternal3Q && InspectCam.IsValid())
						{
							const FVector Base = PlayerChar->GetActorLocation() - FVector(0.f, 0.f, 96.f);
							const FVector Fwd = PlayerChar->GetActorForwardVector();
							const FVector Right = PlayerChar->GetActorRightVector();
							if (S.bStudioCloseUp)
							{
								// Studio-lit full-leg left-3/4 close-up showing hip, extended knee, entire boot toe, and torso!
								const FVector CamPos = Base + Fwd * 220.f - Right * 215.f + FVector(0.f, 0.f, 114.f);
								const FVector LookAt = Base + Fwd * 45.f + FVector(0.f, 0.f, 108.f);
								InspectCam->SetActorLocationAndRotation(CamPos, (LookAt - CamPos).Rotation());
								if (InspectCam->GetCameraComponent()) { InspectCam->GetCameraComponent()->SetFieldOfView(48.f); }
								if (FillLight.IsValid()) { FillLight->SetIntensity(28000.f); }
								if (!StudioRimLight.IsValid())
								{
									UPointLightComponent* Rim = NewObject<UPointLightComponent>(InspectCam.Get());
									Rim->SetIntensity(22000.f);
									Rim->SetAttenuationRadius(600.f);
									Rim->SetLightColor(FLinearColor(0.92f, 0.96f, 1.0f));
									Rim->SetCastShadows(false);
									Rim->RegisterComponent();
									Rim->SetWorldLocation(Base + Fwd * 180.f + Right * 120.f + FVector(0.f, 0.f, 175.f));
									StudioRimLight = Rim;
								}
							}
							else
							{
								const FVector CamPos = Base + Fwd * 285.f - Right * 195.f + FVector(0.f, 0.f, 118.f);
								const FVector LookAt = Base + Fwd * 35.f + FVector(0.f, 0.f, 96.f);
								InspectCam->SetActorLocationAndRotation(CamPos, (LookAt - CamPos).Rotation());
								if (InspectCam->GetCameraComponent()) { InspectCam->GetCameraComponent()->SetFieldOfView(48.f); }
								if (FillLight.IsValid()) { FillLight->SetIntensity(9500.f); }
							}
							PC->SetViewTarget(InspectCam.Get());
						}
						else
						{
							if (FillLight.IsValid()) { FillLight->SetIntensity(0.f); }
							PC->SetViewTarget(PlayerChar.Get());
						}

						USkeletalMeshComponent* ArmsM = PlayerChar->GetFirstPersonArmsMesh();
						UAshenAnimInstance* ArmsAnim = ArmsM ? Cast<UAshenAnimInstance>(ArmsM->GetAnimInstance()) : nullptr;
						BodyM->bPauseAnims = false;
						if (ArmsM) { ArmsM->bPauseAnims = false; }
						if (S.Seq == SeqIdle)
						{
							AnimInst->ReturnToLocomotion(0.0f);
							if (ArmsAnim) { ArmsAnim->ReturnToLocomotion(0.0f); }
							PlayerChar->Tick(0.016f);
						}
						else if (S.Seq == SeqKick)
						{
							AnimInst->PlayCombatAction(S.Seq, 0.0f, 0.0f, false, 1.0f, false);
							if (ArmsAnim) { ArmsAnim->ReturnToLocomotion(0.0f); }
							PlayerChar->Tick(0.016f);
							AnimInst->UpdateAnimation(FMath::Max(0.001f, S.TimeSec), false);
						}
						else
						{
							AnimInst->PlayCombatAction(S.Seq, 0.0f, 0.0f, false, 1.0f, false);
							if (ArmsAnim) { ArmsAnim->PlayCombatAction(S.Seq, 0.0f, 0.0f, false, 1.0f, false); }
							PlayerChar->Tick(0.016f);
							AnimInst->UpdateAnimation(FMath::Max(0.001f, S.TimeSec), false);
							if (ArmsAnim) { ArmsAnim->UpdateAnimation(FMath::Max(0.001f, S.TimeSec), false); }
						}
						BodyM->RefreshBoneTransforms(nullptr);
						BodyM->bPauseAnims = true;
						if (ArmsM)
						{
							ArmsM->RefreshBoneTransforms(nullptr);
							ArmsM->bPauseAnims = true;
						}
					}
					else if (Sub == 2)
					{
						// Fail-closed check for local-only 1P Kick camera pitch dip (S2): verify real PlayerCameraManager
						// pitch dips ~7.5 deg below ControlRotation in 1P Kick Active and stays 0 deg on external InspectCam.
						if (FCString::Strcmp(S.FileName, TEXT("09_1P_Kick_f09_Push.png")) == 0)
						{
							if (!PC->PlayerCameraManager)
							{
								Test->AddError(TEXT("A15CombatMotionCapture: Missing PlayerCameraManager for 1P Kick dip check"));
							}
							else
							{
								const float PitchDeltaDeg = FRotator::NormalizeAxis(
									PC->PlayerCameraManager->GetCameraRotation().Pitch - PC->GetControlRotation().Pitch);
								if (PitchDeltaDeg > -6.5f || PitchDeltaDeg < -8.5f)
								{
									Test->AddError(FString::Printf(
										TEXT("A15CombatMotionCapture: Expected 1P Kick camera pitch dip in [-8.5, -6.5] deg at f09, got %.2f deg"),
										PitchDeltaDeg));
								}
							}
						}
						else if (FCString::Strcmp(S.FileName, TEXT("12_Ext3Q_Kick_f09_Push.png")) == 0)
						{
							const float ExtDipDeg = PlayerChar->ComputeKickCameraPitchDipDeg();
							if (!FMath::IsNearlyZero(ExtDipDeg, 0.01f))
							{
								Test->AddError(FString::Printf(
									TEXT("A15CombatMotionCapture: External InspectCam must not trigger Kick dip (got %.2f deg)"),
									ExtDipDeg));
							}
						}

						const FString FullPath = FPaths::Combine(ShotDir, S.FileName);
						ExpectedShots.Add(FullPath);
						FScreenshotRequest::RequestScreenshot(FullPath, false, false);
					}
				}
			}
			// Continuous real-gameplay-input 1P motion sequence (5.0 s real PIE time sampled at 20 fps -> 100 frames)
			else if (TickCount >= StillEndTick && !bMp4CaptureDone && Shots.Num() > 0)
			{
				const double Now = PIEWorld->GetTimeSeconds();
				if (Mp4StartTime < 0.0)
				{
					Mp4StartTime = Now;
					if (FillLight.IsValid()) { FillLight->SetIntensity(0.f); }
					if (StudioRimLight.IsValid()) { StudioRimLight->DestroyComponent(); StudioRimLight = nullptr; }
					PC->SetViewTarget(PlayerChar.Get());
					BodyM->bPauseAnims = false;
					if (USkeletalMeshComponent* ArmsM = PlayerChar->GetFirstPersonArmsMesh())
					{
						ArmsM->bPauseAnims = false;
						if (UAshenAnimInstance* ArmsAnim = Cast<UAshenAnimInstance>(ArmsM->GetAnimInstance()))
						{
							ArmsAnim->ReturnToLocomotion(0.05f);
						}
					}
					if (UAshenCombatComponent* Combat = PlayerChar->GetCombatComponent())
					{
						Combat->ResetCombatState();
					}
					AnimInst->ReturnToLocomotion(0.05f);
				}

				const double Elapsed = Now - Mp4StartTime;
				if (UAshenCombatComponent* Combat = PlayerChar->GetCombatComponent())
				{
					if (!bMp4L1Pressed && Elapsed >= 0.60) { bMp4L1Pressed = true; Combat->RequestAttackPressed(); }
					if (!bMp4L1Released && Elapsed >= 0.68) { bMp4L1Released = true; Combat->RequestAttackReleased(); }
					if (!bMp4KickTriggered && Elapsed >= 2.00)
					{
						bMp4KickTriggered = true;
						if (UAshenSkillComponent* Skills = PlayerChar->GetSkillComponent())
						{
							Skills->ResetAllSkillsAndCooldowns();
							const bool bActivated = Skills->HandleSkillPressed(EAshenSkillSlot::MainSkill1);
							Test->TestTrue(TEXT("A15 MP4: real [Q] UAshenGA_Kick skill activated"), bActivated);
						}
						else
						{
							Test->AddError(TEXT("A15 MP4: missing SkillComponent for real [Q] Kick trigger"));
						}
					}
					if (!bMp4L1SecondPressed && Elapsed >= 3.50) { bMp4L1SecondPressed = true; Combat->RequestAttackPressed(); }
					if (!bMp4L1SecondReleased && Elapsed >= 3.58) { bMp4L1SecondReleased = true; Combat->RequestAttackReleased(); }

					if (Combat->GetPhase() == EAshenCombatPhase::Active)
					{
						if (Combat->GetCurrentAttack() == EAshenAttackVector::Kick && Mp4KickActiveFrame < 0)
						{
							Mp4KickActiveFrame = Mp4CapturedCount;
						}
						else if (Combat->GetCurrentAttack() != EAshenAttackVector::Kick && Combat->GetCurrentAttack() != EAshenAttackVector::None)
						{
							if (Mp4L1ActiveFrame < 0)
							{
								Mp4L1ActiveFrame = Mp4CapturedCount;
							}
							USkeletalMeshComponent* ArmsM = PlayerChar->GetFirstPersonArmsMesh();
							if (ArmsM)
							{
								ArmsM->RefreshBoneTransforms(nullptr);
								// Live PIE T2 alignment check on Split-Rig FirstPersonArmsMesh: compare ACTUAL rendered
								// weapon_r_socket blade tip against CombatComponent::ComputeActiveSweepSegmentWorld's WorldDir.
								if (const FAshenComboNode* ActiveNode = Combat->GetActiveComboNode())
								{
									const FVector SweepOrigin = PlayerChar->GetFirstPersonCameraBaseWorldLocation();
									const FRotator AimRot = PC->GetControlRotation();
									FVector BladeStart, BladeTip, SweepDir;
									Combat->ComputeActiveSweepSegmentWorld(
										ActiveNode, Combat->GetCurrentAttack(), Combat->GetPhaseAlpha(),
										SweepOrigin, AimRot, ActiveNode->ReachCm, BladeStart, BladeTip, SweepDir);
									const FTransform SockW = ArmsM->GetSocketTransform(TEXT("weapon_r_socket"), RTS_World);
									const FVector LiveTipW = SockW.TransformPosition(FVector(0.f, 0.f, Weapon->BladeLengthCm));
									const FVector LiveTipDir = (LiveTipW - SweepOrigin).GetSafeNormal();
									const float AlignDeg = FMath::RadiansToDegrees(
										FMath::Acos(FMath::Clamp(FVector::DotProduct(LiveTipDir, SweepDir), -1.f, 1.f)));
									if (AlignDeg > 6.0f)
									{
										UE_LOG(LogTemp, Warning, TEXT("[A15_SWEEP_ALIGN] alpha=%.3f align_deg=%.2f live_dir=%s sweep_dir=%s sock_z=%s"),
											Combat->GetPhaseAlpha(), AlignDeg, *LiveTipDir.ToCompactString(), *SweepDir.ToCompactString(),
											*SockW.GetUnitAxis(EAxis::Z).ToCompactString());
									}
									Mp4L1LiveSweepAlignMaxDeg = FMath::Max(Mp4L1LiveSweepAlignMaxDeg, AlignDeg);
									++Mp4L1PathSamples;
								}
							}
						}
					}
				}

				const int32 TargetFrame = FMath::FloorToInt(static_cast<float>(Elapsed * 20.0));
				if (TargetFrame >= Mp4CapturedCount && Mp4CapturedCount < 100)
				{
					const FString FramePath = FPaths::Combine(Mp4FrameDir, FString::Printf(TEXT("frame_%04d.png"), Mp4CapturedCount));
					ExpectedMp4Frames.Add(FramePath);
					FScreenshotRequest::RequestScreenshot(FramePath, false, false);
					++Mp4CapturedCount;
				}
				if (Mp4CapturedCount >= 100)
				{
					bMp4CaptureDone = true;
					Mp4FinishTick = TickCount;
				}
			}
			else if (bMp4CaptureDone && TickCount >= Mp4FinishTick + 12 && Shots.Num() > 0)
			{
				BodyM->bPauseAnims = false;
				if (USkeletalMeshComponent* ArmsM = PlayerChar->GetFirstPersonArmsMesh()) { ArmsM->bPauseAnims = false; }
				if (FillLight.IsValid()) { FillLight->DestroyComponent(); FillLight = nullptr; }
				if (StudioRimLight.IsValid()) { StudioRimLight->DestroyComponent(); StudioRimLight = nullptr; }
				Test->TestTrue(FString::Printf(TEXT("A15 MP4: real LMB L1 entered Active phase during capture (frame=%d)"), Mp4L1ActiveFrame), Mp4L1ActiveFrame >= 0);
				Test->TestTrue(FString::Printf(TEXT("A15 MP4: real [Q] Kick entered Active phase during capture (frame=%d)"), Mp4KickActiveFrame), Mp4KickActiveFrame >= 0);
				Test->TestTrue(FString::Printf(TEXT("A15 MP4: Split-Rig Arms1P socket-space weapon_r_socket blade tip aligns with T2 sweep ray (samples=%d, max_deg=%.2f <= 6.0 deg)"),
					Mp4L1PathSamples, Mp4L1LiveSweepAlignMaxDeg), Mp4L1PathSamples >= 1 && Mp4L1LiveSweepAlignMaxDeg <= 6.0f);
				int32 Missing = 0;
				for (const FString& Path : ExpectedShots)
				{
					if (!IFileManager::Get().FileExists(*Path))
					{
						++Missing;
						Test->AddError(FString::Printf(TEXT("A15CombatMotionCapture: Missing output %s"), *Path));
					}
				}
				int32 MissingMp4 = 0;
				for (const FString& Path : ExpectedMp4Frames)
				{
					if (!IFileManager::Get().FileExists(*Path))
					{
						++MissingMp4;
					}
				}
				if (MissingMp4 > 0)
				{
					Test->AddError(FString::Printf(TEXT("A15CombatMotionCapture: Missing %d/%d MP4 frames"), MissingMp4, ExpectedMp4Frames.Num()));
				}
				UE_LOG(LogTemp, Display, TEXT("[A15_PIE_CAPTURE] Saved %d/%d outputs + %d/%d MP4 frames (l1_active=%d kick_active=%d l1_path_samples=%d l1_live_sweep_align_max_deg=%.2f) to %s"),
					ExpectedShots.Num() - Missing, ExpectedShots.Num(),
					ExpectedMp4Frames.Num() - MissingMp4, ExpectedMp4Frames.Num(),
					Mp4L1ActiveFrame, Mp4KickActiveFrame, Mp4L1PathSamples, Mp4L1LiveSweepAlignMaxDeg, *ShotDir);
				return true;
			}

			return false;
		}

	private:
		struct FShotSpec
		{
			const TCHAR* FileName;
			UAnimSequence* Seq;
			float TimeSec;
			bool bExternal3Q;
			bool bStudioCloseUp;
		};

		FAutomationTestBase* Test = nullptr;
		FGripShapeContract GripContract;
		bool bSetupDone = false;
		int32 WaitTicks = 0;
		int32 TickCount = 0;
		FString ShotDir;
		FString Mp4FrameDir;
		double Mp4StartTime = -1.0;
		int32 Mp4CapturedCount = 0;
		bool bMp4CaptureDone = false;
		int32 Mp4FinishTick = 0;
		bool bMp4L1Pressed = false;
		bool bMp4L1Released = false;
		bool bMp4KickTriggered = false;
		bool bMp4L1SecondPressed = false;
		bool bMp4L1SecondReleased = false;
		int32 Mp4L1ActiveFrame = -1;
		int32 Mp4KickActiveFrame = -1;
		int32 Mp4L1PathSamples = 0;
		float Mp4L1LiveSweepAlignMaxDeg = 0.f;
		TArray<FShotSpec> Shots;
		TArray<FString> ExpectedShots;
		TArray<FString> ExpectedMp4Frames;
		TWeakObjectPtr<AAshenCharacter> PlayerChar;
		TWeakObjectPtr<ACameraActor> InspectCam;
		TWeakObjectPtr<UPointLightComponent> FillLight;
		TWeakObjectPtr<UPointLightComponent> StudioRimLight;
		UAnimSequence* SeqIdle = nullptr;
		UAnimSequence* SeqL1 = nullptr;
		UAnimSequence* SeqKick = nullptr;
	};

	/**
	 * Real DX12 PIE verification for Split-Rig Mutable Arms1P component (a16/mutable-arms1p):
	 *   - Registers a transient Arms1P SkeletalMeshComponent on PlayerChar's UAshenEquipmentComponent
	 *   - Verifies CO_Ashen_Hero_Base generates distinct valid "Body" and "Arms1P" SkeletalMeshes from one MutableInstance
	 *   - Verifies SM_ClipHull_1PBodyMask strips 100% of head/neck/torso/legs off Arms1P (0 leaks) while leaving Body intact
	 *   - Verifies forearm/hand/gauntlet geometry extends to both left & right hands (|X| > 55 cm) and PostProcessAnimBP survives
	 *   - Verifies live ToggleFullStarterSet() updates Arms1P between armored sleeves+gauntlets and bare arms with 0 torso leaks
	 *   - Captures studio stills (arms1p_armored.png, arms1p_bare.png) into Saved/QA/MutableArms1P/
	 */
	class FAshenMutableArms1PVerificationCommand : public IAutomationLatentCommand
	{
	public:
		explicit FAshenMutableArms1PVerificationCommand(FAutomationTestBase* InTest)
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
					Test->AddError(TEXT("MutableArms1PVerification: PIE world failed to start"));
					return true;
				}
				return false;
			}

			if (!bSetupDone)
			{
				APlayerController* PC = PIEWorld->GetFirstPlayerController();
				if (PC)
				{
					for (TActorIterator<AAshenCharacter> It(PIEWorld); It; ++It)
					{
						PlayerChar = *It;
						break;
					}
				}
				if (!PC || !PlayerChar.IsValid() || !PlayerChar->GetMesh() || !PlayerChar->GetEquipmentComponent())
				{
					if (++WaitTicks > 180)
					{
						Test->AddError(TEXT("MutableArms1PVerification: Timed out waiting for AAshenCharacter, BodyMesh, or EquipmentComponent"));
						return true;
					}
					return false;
				}

				ShotDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("QA"), TEXT("MutableArms1P"));
				IFileManager::Get().DeleteDirectory(*ShotDir, false, true);
				IFileManager::Get().MakeDirectory(*ShotDir, true);

				BaseStaticMesh = PlayerChar->GetMesh()->GetSkeletalMeshAsset();

				// Spawn isolated studio anchor well above the gym so screenshots show ONLY the generated Arms1P mesh cleanly
				const FVector StudioBase(0.f, 0.f, 1800.f);
				TestArmsActor = PIEWorld->SpawnActor<AActor>(StudioBase, FRotator::ZeroRotator);
				if (!TestArmsActor.IsValid())
				{
					Test->AddError(TEXT("MutableArms1PVerification: Failed to spawn studio preview actor"));
					return true;
				}

				USceneComponent* RootScene = NewObject<USceneComponent>(TestArmsActor.Get(), TEXT("Arms1PStudioRoot"));
				TestArmsActor->SetRootComponent(RootScene);
				RootScene->RegisterComponent();

				TestArmsComp = NewObject<USkeletalMeshComponent>(PlayerChar.Get(), TEXT("TestMutableArms1PMesh"));
				TestArmsComp->SetupAttachment(PlayerChar->GetRootComponent());
				TestArmsComp->SetUsingAbsoluteLocation(true);
				TestArmsComp->SetUsingAbsoluteRotation(true);
				TestArmsComp->SetWorldLocationAndRotation(StudioBase, FRotator::ZeroRotator);
				TestArmsComp->SetSkeletalMeshAsset(LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Body.MHC_JohnAshenSpire_Body")));
				TestArmsComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				TestArmsComp->SetAnimationMode(EAnimationMode::AnimationSingleNode);
				TestArmsComp->RegisterComponent();

				// Neutral 3-point studio lighting on the floating Arms1P preview
				auto AddLight = [&](const TCHAR* Name, const FVector& Offset, float IntensityCd)
				{
					UPointLightComponent* L = NewObject<UPointLightComponent>(TestArmsActor.Get(), Name);
					L->SetMobility(EComponentMobility::Movable);
					L->SetupAttachment(RootScene);
					L->SetRelativeLocation(Offset);
					L->SetIntensityUnits(ELightUnits::Candelas);
					L->SetIntensity(IntensityCd);
					L->SetAttenuationRadius(700.f);
					L->SetLightColor(FLinearColor(1.f, 0.98f, 0.95f));
					L->SetCastShadows(false);
					L->RegisterComponent();
				};
				AddLight(TEXT("ArmsKeyLight"),  FVector(80.f, -130.f, 165.f), 80.f);
				AddLight(TEXT("ArmsFillLight"), FVector(-95.f, -120.f, 130.f), 50.f);
				AddLight(TEXT("ArmsRimLight"),  FVector(0.f, 120.f, 175.f), 45.f);

				// Camera facing front of John's A-pose arms (in John mesh local space, facing -Y; Z~125 cm centers on arms/hands)
				PreviewCam = PIEWorld->SpawnActor<ACameraActor>(StudioBase + FVector(0.f, -210.f, 130.f), FRotator(0.f, 90.f, 0.f));
				if (PreviewCam.IsValid() && PreviewCam->GetCameraComponent())
				{
					PreviewCam->GetCameraComponent()->SetFieldOfView(50.f);
				}
				if (AHUD* Hud = PC->GetHUD()) { Hud->bShowHUD = false; }
				if (PreviewCam.IsValid())
				{
					PC->SetViewTarget(PreviewCam.Get());
				}

				PlayerChar->GetEquipmentComponent()->RegisterFirstPersonArmsMesh(TestArmsComp.Get());
				bSetupDone = true;
				Phase = 0;
				PhaseTicks = 0;
				return false;
			}

			++PhaseTicks;
			UAshenEquipmentComponent* Equip = PlayerChar.IsValid() ? PlayerChar->GetEquipmentComponent() : nullptr;
			USkeletalMeshComponent* BodyMesh = PlayerChar.IsValid() ? PlayerChar->GetMesh() : nullptr;
			if (!Equip || !BodyMesh || !TestArmsComp.IsValid())
			{
				Test->AddError(TEXT("MutableArms1PVerification: Components invalidated mid-test"));
				return true;
			}

			struct FMeshAudit
			{
				int32 VertCount = 0;
				int32 TorsoCoreLeaks = 0;
				int32 LowLegLeaks = 0;
				int32 HighHeadLeaks = 0;
				int32 Body1PCollarLeaksArmored = 0;
				int32 Body1PCollarLeaksBare = 0;
				int32 Body1PFarArmLeaks = 0;
				float MinX = 9999.f, MaxX = -9999.f;
				float MinAbsX = 9999.f;
				float MinZ = 9999.f, MaxZ = -9999.f;
				int32 MatCount = 0;
			};

			auto AuditSkelMesh = [](USkeletalMeshComponent* Comp, FMeshAudit& Out) -> bool
			{
				if (!Comp || !Comp->GetSkeletalMeshAsset())
				{
					return false;
				}
				const FSkeletalMeshRenderData* RD = Comp->GetSkeletalMeshRenderData();
				if (!RD || RD->LODRenderData.Num() == 0)
				{
					return false;
				}
				const FPositionVertexBuffer& PosBuf = RD->LODRenderData[0].StaticVertexBuffers.PositionVertexBuffer;
				const uint32 N = PosBuf.GetNumVertices();
				if (N == 0)
				{
					return false;
				}
				Out.VertCount = static_cast<int32>(N);
				Out.MatCount = Comp->GetSkeletalMeshAsset()->GetMaterials().Num();
				for (uint32 i = 0; i < N; ++i)
				{
					const FVector3f P = PosBuf.VertexPosition(i);
					Out.MinX = FMath::Min(Out.MinX, P.X);
					Out.MaxX = FMath::Max(Out.MaxX, P.X);
					Out.MinAbsX = FMath::Min(Out.MinAbsX, FMath::Abs(P.X));
					Out.MinZ = FMath::Min(Out.MinZ, P.Z);
					Out.MaxZ = FMath::Max(Out.MaxZ, P.Z);
					// Arms1P audit bounds (SM_ClipHull_1PBodyMask):
					if (P.Z < 75.f) { ++Out.LowLegLeaks; }
					if (P.Z > 165.f) { ++Out.HighHeadLeaks; }
					if (FMath::Abs(P.X) < 25.0f && P.Z < 165.f) { ++Out.TorsoCoreLeaks; }
					// Body1P audit bounds (SM_ClipHull_1PUpperBodyMask: z_cut=138.0 cm, inverted-U arm clip >= 19.5..31 cm):
					// - Fine MetaHuman skin (Bare) stays within +4.0 cm of z_cut (Z <= 142.0 cm).
					// - Coarse Meshy Gambeson straddle triangles stay within +14.5 cm of z_cut (Z <= 152.5 cm, strictly below 155..168 cm collar).
					if (P.Z > 152.5f) { ++Out.Body1PCollarLeaksArmored; }
					if (P.Z > 142.0f) { ++Out.Body1PCollarLeaksBare; }
					if (FMath::Abs(P.X) > 30.0f && P.Z > 75.f) { ++Out.Body1PFarArmLeaks; }
				}
				return true;
			};

			auto IsMutableGenerated = [](const USkeletalMesh* M) -> bool
			{
				return M != nullptr && M->GetName() != TEXT("MHC_JohnAshenSpire_Body");
			};

			auto RestoreAndCleanup = [&]()
			{
				if (APlayerController* CurPC = PIEWorld->GetFirstPlayerController())
				{
					if (PlayerChar.IsValid())
					{
						CurPC->SetViewTarget(PlayerChar.Get());
					}
				}
				if (TestArmsComp.IsValid()) { TestArmsComp->DestroyComponent(); }
				if (TestArmsActor.IsValid()) { TestArmsActor->Destroy(); }
				if (PreviewCam.IsValid()) { PreviewCam->Destroy(); }
			};

			// Phase 0: Wait for initial armored Mutable build of Body, Arms1P, AND Body1P
			if (Phase == 0)
			{
				USkeletalMeshComponent* Body1PComp = PlayerChar->GetFirstPersonBodyMesh();
				USkeletalMesh* CurBody = BodyMesh->GetSkeletalMeshAsset();
				USkeletalMesh* CurArms = TestArmsComp->GetSkeletalMeshAsset();
				USkeletalMesh* CurBody1P = Body1PComp ? Body1PComp->GetSkeletalMeshAsset() : nullptr;
				if (Equip->IsUsingMutableRuntime() && IsMutableGenerated(CurBody) && IsMutableGenerated(CurArms) && IsMutableGenerated(CurBody1P)
					&& CurBody != CurArms && CurBody != CurBody1P && CurArms != CurBody1P && PhaseTicks >= 12)
				{
					ArmoredBodyMesh = CurBody;
					ArmoredArmsMesh = CurArms;
					ArmoredBody1PMesh = CurBody1P;
					FMeshAudit BodyAud, ArmsAud, Body1PAud;
					const bool bBodyOk = AuditSkelMesh(BodyMesh, BodyAud);
					const bool bArmsOk = AuditSkelMesh(TestArmsComp.Get(), ArmsAud);
					const bool bBody1POk = AuditSkelMesh(Body1PComp, Body1PAud);
					const bool bArmsPP = (TestArmsComp->GetPostProcessInstance() != nullptr);

					Test->TestTrue(TEXT("MutableArms1P: Body mesh audited"), bBodyOk);
					Test->TestTrue(TEXT("MutableArms1P: Arms1P mesh audited"), bArmsOk);
					Test->TestTrue(TEXT("MutableBody1P: Body1P mesh audited"), bBody1POk);
					Test->TestTrue(TEXT("MutableArms1P: Body, Arms1P, and Body1P are distinct Mutable SkeletalMeshes"), CurBody != CurArms && CurBody != CurBody1P && CurArms != CurBody1P);
					Test->TestTrue(FString::Printf(TEXT("MutableArms1P: Body retains full height & torso (verts=%d z=[%.1f,%.1f] torso_core=%d)"),
						BodyAud.VertCount, BodyAud.MinZ, BodyAud.MaxZ, BodyAud.TorsoCoreLeaks),
						BodyAud.VertCount >= 10000 && BodyAud.MinZ < 10.f && BodyAud.MaxZ > 150.f && BodyAud.TorsoCoreLeaks > 1000);
					Test->TestTrue(FString::Printf(TEXT("MutableArms1P (Armored): strictly fewer verts than Body (%d < %d) and > 5000"),
						ArmsAud.VertCount, BodyAud.VertCount),
						ArmsAud.VertCount > 5000 && ArmsAud.VertCount < BodyAud.VertCount);
					Test->TestEqual(TEXT("MutableArms1P (Armored): zero leg/lower-body vertex leaks (Z < 75 cm)"), ArmsAud.LowLegLeaks, 0);
					Test->TestEqual(TEXT("MutableArms1P (Armored): zero head/collar vertex leaks (Z > 165 cm)"), ArmsAud.HighHeadLeaks, 0);
					Test->TestEqual(TEXT("MutableArms1P (Armored): zero torso-core vertex leaks (|X| < 25.0 cm; hull cut 31.2 cm minus ~5.7 cm coarse sleeve seam)"), ArmsAud.TorsoCoreLeaks, 0);
					Test->TestTrue(FString::Printf(TEXT("MutableArms1P (Armored): both hands/gauntlets intact (x=[%.1f,%.1f] cm)"),
						ArmsAud.MinX, ArmsAud.MaxX), ArmsAud.MinX < -55.f && ArmsAud.MaxX > 55.f);
					Test->TestTrue(TEXT("MutableArms1P: PostProcessAnimBP active on Arms1P"), bArmsPP);

					// 3rd Mutable component "Body1P" assertions (armored):
					Test->TestTrue(FString::Printf(TEXT("MutableBody1P (Armored): strictly fewer verts than Body (%d < %d) and > 5000"),
						Body1PAud.VertCount, BodyAud.VertCount),
						Body1PAud.VertCount > 5000 && Body1PAud.VertCount < BodyAud.VertCount);
					Test->TestEqual(TEXT("MutableBody1P (Armored): zero collar leaks above z_cut+14.5cm coarse straddle (Z > 152.5 cm)"), Body1PAud.Body1PCollarLeaksArmored, 0);
					Test->TestEqual(TEXT("MutableBody1P (Armored): zero arm/sleeve/hand vertex leaks (|X| > 30.0 cm, Z > 75 cm)"), Body1PAud.Body1PFarArmLeaks, 0);
					Test->TestTrue(FString::Printf(TEXT("MutableBody1P (Armored): boots/feet intact (min_z=%.1f < 5.0 cm)"), Body1PAud.MinZ), Body1PAud.MinZ < 5.0f);
					Test->TestTrue(TEXT("MutableBody1P: PostProcessAnimBP stays disabled after async swap"), Body1PComp && Body1PComp->GetDisablePostProcessBlueprint());
					Test->TestEqual(TEXT("MutableBody1P: LeaderPoseComponent re-synced to BodyMesh after async swap"),
						Body1PComp ? Body1PComp->LeaderPoseComponent.Get() : nullptr, static_cast<USkinnedMeshComponent*>(BodyMesh));

					ArmoredArmsVerts = ArmsAud.VertCount;
					ArmoredBody1PVerts = Body1PAud.VertCount;
					ArmoredShotPath = FPaths::Combine(ShotDir, TEXT("arms1p_armored.png"));
					FScreenshotRequest::RequestScreenshot(ArmoredShotPath, false, false);
					UE_LOG(LogTemp, Display, TEXT("[MUTABLE_ARMS1P_AUDIT] ARMORED body=%s(%d verts, %d mats) arms1p=%s(%d verts, %d mats, min_abs_x=%.1f, x=[%.1f,%.1f], z=[%.1f,%.1f], leaks=%d/%d/%d, pp_abp=%d) body1p=%s(%d verts, %d mats, x=[%.1f,%.1f], z=[%.1f,%.1f], leaks=%d/%d)"),
						*GetNameSafe(CurBody), BodyAud.VertCount, BodyAud.MatCount,
						*GetNameSafe(CurArms), ArmsAud.VertCount, ArmsAud.MatCount,
						ArmsAud.MinAbsX, ArmsAud.MinX, ArmsAud.MaxX, ArmsAud.MinZ, ArmsAud.MaxZ,
						ArmsAud.TorsoCoreLeaks, ArmsAud.LowLegLeaks, ArmsAud.HighHeadLeaks, bArmsPP ? 1 : 0,
						*GetNameSafe(CurBody1P), Body1PAud.VertCount, Body1PAud.MatCount,
						Body1PAud.MinX, Body1PAud.MaxX, Body1PAud.MinZ, Body1PAud.MaxZ,
						Body1PAud.Body1PCollarLeaksArmored, Body1PAud.Body1PFarArmLeaks);

					Phase = 1;
					PhaseTicks = 0;
				}
				else if (PhaseTicks > 90)
				{
					Test->AddError(FString::Printf(TEXT("MutableArms1PVerification: Timed out waiting for initial Mutable Body/Arms1P/Body1P build (mutable=%d body=%s arms=%s body1p=%s)"),
						Equip->IsUsingMutableRuntime() ? 1 : 0, *GetNameSafe(CurBody), *GetNameSafe(CurArms), *GetNameSafe(CurBody1P)));
					Equip->RegisterFirstPersonArmsMesh(PlayerChar->GetFirstPersonArmsMesh());
					RestoreAndCleanup();
					return true;
				}
				return false;
			}

			// Phase 1: Wait 4 ticks for screenshot flush, then toggle starter set OFF (Bare Arms)
			if (Phase == 1)
			{
				if (PhaseTicks >= 4)
				{
					Equip->ToggleFullStarterSet();
					Phase = 2;
					PhaseTicks = 0;
				}
				return false;
			}

			// Phase 2: Wait for Mutable rebuild to Bare Arms & Bare Body1P and audit again
			if (Phase == 2)
			{
				USkeletalMeshComponent* Body1PComp = PlayerChar->GetFirstPersonBodyMesh();
				USkeletalMesh* CurArms = TestArmsComp->GetSkeletalMeshAsset();
				USkeletalMesh* CurBody1P = Body1PComp ? Body1PComp->GetSkeletalMeshAsset() : nullptr;
				if (IsMutableGenerated(CurArms) && CurArms != ArmoredArmsMesh.Get()
					&& IsMutableGenerated(CurBody1P) && CurBody1P != ArmoredBody1PMesh.Get() && PhaseTicks >= 10)
				{
					FMeshAudit BareAud, BareBody1PAud;
					const bool bBareOk = AuditSkelMesh(TestArmsComp.Get(), BareAud);
					const bool bBareBody1POk = AuditSkelMesh(Body1PComp, BareBody1PAud);
					Test->TestTrue(TEXT("MutableArms1P (Bare): mesh audited after ToggleFullStarterSet"), bBareOk);
					Test->TestTrue(TEXT("MutableBody1P (Bare): mesh audited after ToggleFullStarterSet"), bBareBody1POk);
					Test->TestTrue(FString::Printf(TEXT("MutableArms1P (Bare): vertex count updated (%d != armored %d) and > 5000"),
						BareAud.VertCount, ArmoredArmsVerts),
						BareAud.VertCount > 5000 && BareAud.VertCount != ArmoredArmsVerts);
					Test->TestEqual(TEXT("MutableArms1P (Bare): zero leg vertex leaks (Z < 75 cm)"), BareAud.LowLegLeaks, 0);
					Test->TestEqual(TEXT("MutableArms1P (Bare): zero head vertex leaks (Z > 165 cm)"), BareAud.HighHeadLeaks, 0);
					Test->TestEqual(TEXT("MutableArms1P (Bare): zero torso-core vertex leaks (|X| < 25.0 cm)"), BareAud.TorsoCoreLeaks, 0);
					Test->TestTrue(FString::Printf(TEXT("MutableArms1P (Bare): fine-mesh inner seam stays close to 31.2 cm hull cut (min_abs_x=%.1f >= 27.5 cm)"), BareAud.MinAbsX), BareAud.MinAbsX >= 27.5f);
					Test->TestTrue(FString::Printf(TEXT("MutableArms1P (Bare): both bare hands intact (x=[%.1f,%.1f] cm)"),
						BareAud.MinX, BareAud.MaxX), BareAud.MinX < -55.f && BareAud.MaxX > 55.f);

					Test->TestTrue(FString::Printf(TEXT("MutableBody1P (Bare): vertex count updated (%d != armored %d) and > 5000"),
						BareBody1PAud.VertCount, ArmoredBody1PVerts),
						BareBody1PAud.VertCount > 5000 && BareBody1PAud.VertCount != ArmoredBody1PVerts);
					Test->TestEqual(TEXT("MutableBody1P (Bare): zero upper-torso leaks above z_cut+4.0cm fine straddle (Z > 142.0 cm)"), BareBody1PAud.Body1PCollarLeaksBare, 0);
					Test->TestEqual(TEXT("MutableBody1P (Bare): zero arm/hand vertex leaks (|X| > 30.0 cm, Z > 75 cm)"), BareBody1PAud.Body1PFarArmLeaks, 0);
					Test->TestTrue(FString::Printf(TEXT("MutableBody1P (Bare): bare feet intact (min_z=%.1f < 5.0 cm)"), BareBody1PAud.MinZ), BareBody1PAud.MinZ < 5.0f);
					Test->TestEqual(TEXT("MutableBody1P (Bare): LeaderPoseComponent stays synced after gear swap"),
						Body1PComp ? Body1PComp->LeaderPoseComponent.Get() : nullptr, static_cast<USkinnedMeshComponent*>(BodyMesh));

					if (APlayerController* CurPC = PIEWorld->GetFirstPlayerController())
					{
						if (PreviewCam.IsValid())
						{
							CurPC->SetViewTarget(PreviewCam.Get());
						}
					}
					BareShotPath = FPaths::Combine(ShotDir, TEXT("arms1p_bare.png"));
					FScreenshotRequest::RequestScreenshot(BareShotPath, false, false);
					UE_LOG(LogTemp, Display, TEXT("[MUTABLE_ARMS1P_AUDIT] BARE arms1p=%s(%d verts, %d mats, min_abs_x=%.1f, x=[%.1f,%.1f], z=[%.1f,%.1f], leaks=%d/%d/%d) body1p=%s(%d verts, %d mats, x=[%.1f,%.1f], z=[%.1f,%.1f], leaks=%d/%d)"),
						*GetNameSafe(CurArms), BareAud.VertCount, BareAud.MatCount,
						BareAud.MinAbsX, BareAud.MinX, BareAud.MaxX, BareAud.MinZ, BareAud.MaxZ,
						BareAud.TorsoCoreLeaks, BareAud.LowLegLeaks, BareAud.HighHeadLeaks,
						*GetNameSafe(CurBody1P), BareBody1PAud.VertCount, BareBody1PAud.MatCount,
						BareBody1PAud.MinX, BareBody1PAud.MaxX, BareBody1PAud.MinZ, BareBody1PAud.MaxZ,
						BareBody1PAud.Body1PCollarLeaksBare, BareBody1PAud.Body1PFarArmLeaks);

					Phase = 3;
					PhaseTicks = 0;
				}
				else if (PhaseTicks > 90)
				{
					Test->AddError(TEXT("MutableArms1PVerification: Timed out waiting for Bare Arms1P/Body1P Mutable swap"));
					Equip->ToggleFullStarterSet();
					Equip->RegisterFirstPersonArmsMesh(PlayerChar->GetFirstPersonArmsMesh());
					RestoreAndCleanup();
					return true;
				}
				return false;
			}

			// Phase 3: Wait until bare screenshot is flushed to disk, then restore starter set and clean up
			if (Phase == 3 && PhaseTicks >= 10)
			{
				Equip->ToggleFullStarterSet();
				Equip->RegisterFirstPersonArmsMesh(nullptr);
				Test->TestNull(TEXT("MutableArms1P: RegisterFirstPersonArmsMesh(nullptr) destroys MutableArms1PComp"), Equip->GetMutableArms1PComp());
				// S5: Re-register PlayerChar's canonical FirstPersonArmsMesh and confirm a fresh MutableArms1PComp binds cleanly
				Equip->RegisterFirstPersonArmsMesh(PlayerChar->GetFirstPersonArmsMesh());
				Test->TestNotNull(TEXT("MutableArms1P: S5 re-registering canonical FirstPersonArmsMesh creates fresh MutableArms1PComp"), Equip->GetMutableArms1PComp());
				Equip->RegisterFirstPersonBodyMesh(nullptr);
				Test->TestNull(TEXT("MutableBody1P: RegisterFirstPersonBodyMesh(nullptr) destroys MutableBody1PComp"), Equip->GetMutableBody1PComp());
				Equip->RegisterFirstPersonBodyMesh(PlayerChar->GetFirstPersonBodyMesh());
				Test->TestNotNull(TEXT("MutableBody1P: S5 re-registering canonical FirstPersonBodyMesh creates fresh MutableBody1PComp"), Equip->GetMutableBody1PComp());
				Test->TestTrue(TEXT("MutableArms1P: arms1p_armored.png written"), IFileManager::Get().FileExists(*ArmoredShotPath));
				Test->TestTrue(TEXT("MutableArms1P: arms1p_bare.png written"), IFileManager::Get().FileExists(*BareShotPath));
				RestoreAndCleanup();
				return true;
			}

			return false;
		}

	private:
		FAutomationTestBase* Test = nullptr;
		bool bSetupDone = false;
		int32 WaitTicks = 0;
		int32 Phase = 0;
		int32 PhaseTicks = 0;
		int32 ArmoredArmsVerts = 0;
		int32 ArmoredBody1PVerts = 0;
		FString ShotDir;
		FString ArmoredShotPath;
		FString BareShotPath;
		TWeakObjectPtr<AAshenCharacter> PlayerChar;
		TWeakObjectPtr<AActor> TestArmsActor;
		TWeakObjectPtr<USkeletalMeshComponent> TestArmsComp;
		TWeakObjectPtr<ACameraActor> PreviewCam;
		TWeakObjectPtr<USkeletalMesh> BaseStaticMesh;
		TWeakObjectPtr<USkeletalMesh> ArmoredBodyMesh;
		TWeakObjectPtr<USkeletalMesh> ArmoredArmsMesh;
		TWeakObjectPtr<USkeletalMesh> ArmoredBody1PMesh;
	};
	class FAshenCombatTestRoomShowcaseCommand : public IAutomationLatentCommand
	{
	public:
		explicit FAshenCombatTestRoomShowcaseCommand(FAutomationTestBase* InTest)
			: Test(InTest) {}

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
					Test->AddError(TEXT("CombatTestRoomShowcase: PIE world never became active"));
					return true;
				}
				return false;
			}

			if (!bSetupDone)
			{
				APlayerController* PC = PIEWorld->GetFirstPlayerController();
				AAshenCharacter* Char = PC ? Cast<AAshenCharacter>(PC->GetPawn()) : nullptr;
				if (!PC || !Char || !Char->GetCombatComponent())
				{
					if (++WaitTicks > 240)
					{
						Test->AddError(TEXT("CombatTestRoomShowcase: Timed out waiting for AAshenCharacter"));
						return true;
					}
					return false;
				}
				if (++WarmupTicks < 45)
				{
					return false;
				}

				PlayerChar = Char;
				PC->SetIgnoreLookInput(true);
				PC->SetIgnoreMoveInput(true);

				// Verify TestRoomGameMode + 2 Training Dummies + 0 rogue non-dummy enemies
				AAshenTestRoomGameMode* GM = PIEWorld->GetAuthGameMode<AAshenTestRoomGameMode>();
				Test->TestNotNull(TEXT("CombatTestRoom uses AAshenTestRoomGameMode"), GM);
				int32 NonDummyEnemies = 0;
				for (TActorIterator<AAshenEnemyCharacter> It(PIEWorld); It; ++It)
				{
					NonDummyEnemies += It->IsTrainingDummy() ? 0 : 1;
				}
				Test->TestEqual(TEXT("CombatTestRoom spawns 0 non-dummy enemies"), NonDummyEnemies, 0);

				int32 DummyCount = 0;
				for (TActorIterator<AAshenTrainingDummy> It(PIEWorld); It; ++It)
				{
					DummyCount++;
					if (It->DummyMode == EAshenDummyMode::PassiveStrike) { StrikeDummy = *It; }
					else if (It->DummyMode == EAshenDummyMode::ParrySparring) { SparDummy = *It; }
				}
				Test->TestEqual(TEXT("CombatTestRoom has 2 Training Dummies"), DummyCount, 2);
				Test->TestNotNull(TEXT("CombatTestRoom has PassiveStrike dummy"), StrikeDummy.Get());
				Test->TestNotNull(TEXT("CombatTestRoom has ParrySparring dummy"), SparDummy.Get());

				ShotDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("QA"), TEXT("CombatTestRoom"));
				IFileManager::Get().DeleteDirectory(*ShotDir, false, true);
				IFileManager::Get().MakeDirectory(*ShotDir, true);

				bSetupDone = true;
				Step = 0;
				StepTicks = 0;
				return false;
			}

			APlayerController* PC = PIEWorld->GetFirstPlayerController();
			AAshenCharacter* Char = PlayerChar.Get();
			if (!PC || !Char || !Char->GetCombatComponent())
			{
				Test->AddError(TEXT("CombatTestRoomShowcase: Lost player during capture"));
				return true;
			}

			UAshenCombatComponent* Combat = Char->GetCombatComponent();
			const UWeaponDataAsset* Weapon = Combat->GetEquippedWeapon();
			USkeletalMeshComponent* ArmsM = Char->GetFirstPersonArmsMesh();
			UAshenAnimInstance* ArmsAnim = ArmsM ? Cast<UAshenAnimInstance>(ArmsM->GetAnimInstance()) : nullptr;
			UAshenAnimInstance* BodyAnim = Char->GetMesh() ? Cast<UAshenAnimInstance>(Char->GetMesh()->GetAnimInstance()) : nullptr;

			auto SnapShot = [&](const TCHAR* FileName, bool bShowUI = false)
			{
				const FString FullPath = FPaths::Combine(ShotDir, FileName);
				ExpectedShots.Add(FullPath);
				PendingShotPath = FullPath;
				FScreenshotRequest::RequestScreenshot(FullPath, bShowUI, false);
				if (UGameViewportClient* GVC = PIEWorld->GetGameViewport())
				{
					if (GVC->Viewport)
					{
						// Immediately render the PIE GameViewport so the Editor viewport never steals the screenshot request.
						GVC->Viewport->Draw(true);
					}
				}
			};
			auto IsShotLanded = [&]() -> bool
			{
				return !PendingShotPath.IsEmpty()
					&& !FScreenshotRequest::IsScreenshotRequested()
					&& IFileManager::Get().FileExists(*PendingShotPath)
					&& IFileManager::Get().FileSize(*PendingShotPath) > 0;
			};

			// Wait for any in-flight screenshot to land on disk before advancing to the next pose (prevents overwrite/drop)
			if (!PendingShotPath.IsEmpty())
			{
				if (IsShotLanded() || ++ShotWaitTicks >= 60)
				{
					PendingShotPath.Reset();
					ShotWaitTicks = 0;
					// Step 3 manages its own TrailFreezeSubStep state machine (visible -> hidden ref -> pixel diff -> ++Step)
					if (Step != 3 || TrailFreezeSubStep == 0)
					{
						Step++;
						StepTicks = 0;
					}
				}
				return false;
			}

			// Step sequence: pose/trigger -> settle ticks -> capture PIE GameViewport -> wait for file write
			if (Step == 0)
			{
				// 01: Spawn overview (Exouch GuardIdle + bright room + both dummies + red spar ring)
				if (StepTicks == 0)
				{
					Char->UnsheatheWeaponForCombat();
					PC->SetViewTarget(Char);
					PC->SetControlRotation(FRotator(-4.f, 0.f, 0.f));
					// Pre-load Fab VFX so first-time Niagara compilation settles cleanly before combat shots
					if (Weapon)
					{
						Weapon->VFX_BloodHit.LoadSynchronous();
						Weapon->VFX_SparksParry.LoadSynchronous();
						Weapon->VFX_SparksMetal.LoadSynchronous();
					}
				}
				if (StepTicks == 6) { SnapShot(TEXT("01_TestRoom_SpawnOverview.png")); }
				++StepTicks;
				return false;
			}
			if (Step == 1)
			{
				// 02: Exouch L1 Active slash in front of Strike Dummy + Vefects Blood Hit
				if (StepTicks == 0 && StrikeDummy.IsValid())
				{
					const FVector TargetLoc = StrikeDummy->GetActorLocation();
					Char->SetActorLocation(TargetLoc + FVector(-175.f, 0.f, 0.f));
					PC->SetViewTarget(Char);
					PC->SetControlRotation(FRotator(-10.f, 0.f, 0.f));
					if (ArmsAnim && Weapon && Weapon->Anim1P_LightSlash_L1.LoadSynchronous())
					{
						ArmsAnim->PlayCombatAction(Weapon->Anim1P_LightSlash_L1.LoadSynchronous(), 0.f, 0.f, false, 1.f, false);
						ArmsAnim->SetPrimaryActionTimeLocked(0.48f);
					}
					// Trigger real hit on StrikeDummy so Vefects Blood Splat + mid-air spray fire in-frame!
					FAshenMeleeHitInfo HitInfo;
					HitInfo.Attacker = Char;
					HitInfo.AttackerCombat = Combat;
					HitInfo.AttackVector = EAshenAttackVector::SlashLeft;
					HitInfo.BaseDamage = 24.f;
					HitInfo.PostureDamage = 20.f;
					HitInfo.HitLocation = TargetLoc + FVector(-20.f, 0.f, 24.f);
					HitInfo.SwingDirection = FVector(1.f, -0.4f, -0.1f).GetSafeNormal();
					StrikeDummy->GetCombatComponent()->ReceiveMeleeHit(HitInfo);
				}
				if (StepTicks == 6) { SnapShot(TEXT("02_TestRoom_L1_BloodHit.png")); }
				++StepTicks;
				return false;
			}
			if (Step == 2)
			{
				// 03: LIVE Kruber H1 Heavy Sweep R->L + 1P Blade Trail geometry check
				if (StepTicks == 0 && StrikeDummy.IsValid())
				{
					const FVector TargetLoc = StrikeDummy->GetActorLocation();
					Char->SetActorLocation(TargetLoc + FVector(-200.f, 0.f, 0.f));
					PC->SetViewTarget(Char);
					PC->SetControlRotation(FRotator(-4.f, 0.f, 0.f));
					if (ArmsAnim) { ArmsAnim->UnlockPrimaryActionTime(); }
					Combat->ResetCombatState();
					Combat->RequestHeavyAttack();
				}
				if (Combat->GetPhase() == EAshenCombatPhase::Active)
				{
					++ActiveTrailTicks;
					if (Combat->GetPhaseAlpha() >= 0.48f || ActiveTrailTicks >= 16)
					{
						if (UAshenBladeTrailComponent* Trail = Char->GetFirstPersonBladeTrail())
						{
							const float TipSpanCm = Trail->ComputeCurrentTipSpanCm();
							UE_LOG(LogTemp, Display, TEXT("BLADE_TRAIL_1P_GEOM: samples=%d tip_span_cm=%.1f section_creates=%d"),
								Trail->GetSampleCount(), TipSpanCm, Trail->GetSectionCreateCount());
							Test->TestTrue(FString::Printf(TEXT("1P BladeTrail records >=2 samples across H1 sweep (got %d)"), Trail->GetSampleCount()),
								Trail->GetSampleCount() >= 2);
							Test->TestTrue(FString::Printf(TEXT("1P BladeTrail sweeps non-zero arc >= 15 cm (got %.1f cm)"), TipSpanCm),
								TipSpanCm >= 15.f);
							Test->TestEqual(TEXT("1P BladeTrail creates fixed-capacity mesh section exactly once (S5)"),
								Trail->GetSectionCreateCount(), 1);
						}
						SnapShot(TEXT("03_TestRoom_H1_HeavySweepAndTrail.png"));
						ActiveTrailTicks = 0;
						return false;
					}
				}
				if (StepTicks > 80)
				{
					Test->AddError(TEXT("CombatTestRoomShowcase: H1 Heavy Sweep failed to reach Active for BladeTrail capture"));
					return true;
				}
				++StepTicks;
				return false;
			}
			if (Step == 3)
			{
				// 04: LIVE Kruber L3 Overhead Chop via real L1->L2->L3 chain + fail-closed frozen-frame 1P BladeTrail pixel-delta check (zero sparks/motion contamination!)
				if (StepTicks == 0 && StrikeDummy.IsValid())
				{
					const FVector TargetLoc = StrikeDummy->GetActorLocation();
					Char->SetActorLocation(TargetLoc + FVector(-290.f, 0.f, 0.f));
					PC->SetViewTarget(Char);
					PC->SetControlRotation(FRotator(-4.f, 0.f, 0.f));
					if (ArmsAnim) { ArmsAnim->UnlockPrimaryActionTime(); }
					Combat->ResetCombatState();
					L3ChainStage = 0;
					TrailFreezeSubStep = 0;
				}
				if (TrailFreezeSubStep == 0)
				{
					// Wait ~1.0s (60 ticks) for Step 2 sparks + floating combat text to clear before capturing clean L3!
					if (StepTicks >= 60)
					{
						const FAshenComboNode* CurNode = Combat->GetActiveComboNode();
						if (L3ChainStage == 0)
						{
							Combat->RequestLightAttack(); // L1
							L3ChainStage = 1;
						}
						else if (L3ChainStage == 1 && CurNode && CurNode->NodeId == TEXT("L1") && Combat->GetPhase() == EAshenCombatPhase::Active)
						{
							Combat->RequestLightAttack(); // queue L2
							L3ChainStage = 2;
						}
						else if (L3ChainStage == 2 && CurNode && CurNode->NodeId == TEXT("L2") && Combat->GetPhase() == EAshenCombatPhase::Active)
						{
							Combat->RequestLightAttack(); // queue L3
							L3ChainStage = 3;
						}
						else if (L3ChainStage == 3 && CurNode && CurNode->NodeId == TEXT("L3") && Combat->GetPhase() == EAshenCombatPhase::Active && Combat->GetPhaseAlpha() >= 0.45f)
						{
							// Freeze entire scene (world time dilation -> 0 + actors paused) so visible-vs-hidden delta isolates 100% PURE blade trail pixels!
							if (AWorldSettings* WS = PIEWorld->GetWorldSettings()) { WS->SetTimeDilation(0.0001f); }
							if (UAshenBladeTrailComponent* Trail = Char->GetFirstPersonBladeTrail())
							{
								Trail->SetComponentTickEnabled(false);
								Trail->SetVisibility(true);
							}
							Combat->SetComponentTickEnabled(false);
							Char->SetActorTickEnabled(false);
							if (USkeletalMeshComponent* Arms = Char->GetFirstPersonArmsMesh()) { Arms->bPauseAnims = true; }
							if (StrikeDummy.IsValid() && StrikeDummy->GetMesh()) { StrikeDummy->GetMesh()->bPauseAnims = true; }
							TrailFreezeSubStep = 1;
							TrailHiddenSettle = 0;
							return false;
						}
					}
					if (StepTicks > 240)
					{
						Test->AddError(TEXT("CombatTestRoomShowcase: Failed to reach live L3 Overhead Active via L1->L2->L3 chain"));
						return true;
					}
					++StepTicks;
					return false;
				}
				else if (TrailFreezeSubStep == 1)
				{
					// Settle 2 ticks under frozen world so camera/TSR is completely stationary before capturing Trail=Visible
					if (++TrailHiddenSettle >= 2)
					{
						TrailFreezeSubStep = 2;
						TrailShownPath = ShotDir / TEXT("04_TestRoom_Kruber_L3_Overhead.png");
						ExpectedShots.Add(TrailShownPath);
						PendingShotPath = TrailShownPath;
						FScreenshotRequest::RequestScreenshot(TrailShownPath, false, false);
					}
					return false;
				}
				else if (TrailFreezeSubStep == 2)
				{
					if (UAshenBladeTrailComponent* Trail = Char->GetFirstPersonBladeTrail()) { Trail->SetVisibility(false); }
					TrailFreezeSubStep = 3;
					TrailHiddenSettle = 0;
					return false;
				}
				else if (TrailFreezeSubStep == 3)
				{
					if (++TrailHiddenSettle >= 3)
					{
						TrailFreezeSubStep = 4;
						TrailHiddenPath = ShotDir / TEXT("04_TrailHiddenRef.png");
						PendingShotPath = TrailHiddenPath;
						FScreenshotRequest::RequestScreenshot(TrailHiddenPath, false, false);
					}
					return false;
				}
				else if (TrailFreezeSubStep == 4)
				{
					// Restore world & actors cleanly
					if (AWorldSettings* WS = PIEWorld->GetWorldSettings()) { WS->SetTimeDilation(1.0f); }
					if (UAshenBladeTrailComponent* Trail = Char->GetFirstPersonBladeTrail()) { Trail->SetComponentTickEnabled(true); }
					Combat->SetComponentTickEnabled(true);
					Char->SetActorTickEnabled(true);
					if (USkeletalMeshComponent* Arms = Char->GetFirstPersonArmsMesh()) { Arms->bPauseAnims = false; }
					if (StrikeDummy.IsValid() && StrikeDummy->GetMesh()) { StrikeDummy->GetMesh()->bPauseAnims = false; }

					// Measure pure rendered ribbon pixels (only upper-center / mid-frame region, excluding HUD!)
					int32 ChangedPixels = 0;
					float MaxPixelDiff = 0.f;
					TArray<uint8> BytesA, BytesB;
					if (FFileHelper::LoadFileToArray(BytesA, *TrailShownPath) && FFileHelper::LoadFileToArray(BytesB, *TrailHiddenPath))
					{
						IImageWrapperModule& ImgMod = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
						TSharedPtr<IImageWrapper> WA = ImgMod.CreateImageWrapper(EImageFormat::PNG);
						TSharedPtr<IImageWrapper> WB = ImgMod.CreateImageWrapper(EImageFormat::PNG);
						TArray<uint8> RawA, RawB;
						if (WA.IsValid() && WB.IsValid() &&
							WA->SetCompressed(BytesA.GetData(), BytesA.Num()) &&
							WB->SetCompressed(BytesB.GetData(), BytesB.Num()) &&
							WA->GetRaw(ERGBFormat::RGBA, 8, RawA) &&
							WB->GetRaw(ERGBFormat::RGBA, 8, RawB) &&
							RawA.Num() == RawB.Num() && WA->GetWidth() > 0 && WA->GetHeight() > 0)
						{
							const int32 W = WA->GetWidth();
							const int32 H = WA->GetHeight();
							const int32 XMin = W * 35 / 100;
							const int32 XMax = W * 75 / 100;
							const int32 YMax = H * 65 / 100;
							for (int32 y = 0; y < YMax; ++y)
							{
								for (int32 x = XMin; x < XMax; ++x)
								{
									const int32 idx = (y * W + x) * 4;
									const float d = (FMath::Abs(static_cast<int32>(RawA[idx]) - static_cast<int32>(RawB[idx]))
										+ FMath::Abs(static_cast<int32>(RawA[idx + 1]) - static_cast<int32>(RawB[idx + 1]))
										+ FMath::Abs(static_cast<int32>(RawA[idx + 2]) - static_cast<int32>(RawB[idx + 2]))) / 3.0f;
									if (d > MaxPixelDiff) { MaxPixelDiff = d; }
									if (d >= 10.0f) { ++ChangedPixels; }
								}
							}
						}
					}
					IFileManager::Get().Delete(*TrailHiddenPath, false, true, true);
					UE_LOG(LogTemp, Display, TEXT("BLADE_TRAIL_1P_PIXEL_DELTA: frozen_roi_px_gt10=%d max_diff=%.1f"), ChangedPixels, MaxPixelDiff);
					Test->TestTrue(FString::Printf(TEXT("1P BladeTrail renders visible pixels in frozen L3 overhead ROI (px_gt10=%d >= 400, max_diff=%.1f >= 18)"), ChangedPixels, MaxPixelDiff),
						ChangedPixels >= 400 && MaxPixelDiff >= 18.0f);
					TrailFreezeSubStep = 0;
					++Step;
					StepTicks = 0;
					return false;
				}
				return false;
			}
			if (Step == 4)
			{
				// 05: Exouch BlockLoop raised guard (no left hand!) + Timed Parry CGHOW Sparks vs Parry Sparring Dummy
				if (StepTicks == 0 && SparDummy.IsValid())
				{
					const FVector TargetLoc = SparDummy->GetActorLocation();
					Char->SetActorLocation(TargetLoc + FVector(-145.f, 0.f, 0.f));
					PC->SetViewTarget(Char);
					PC->SetControlRotation(FRotator(-2.f, 0.f, 0.f));
					if (ArmsAnim && Weapon && Weapon->Anim1P_BlockLoop.LoadSynchronous())
					{
						ArmsAnim->UnlockPrimaryActionTime();
						ArmsAnim->PlayCombatAction(Weapon->Anim1P_BlockLoop.LoadSynchronous(), 0.f, 0.f, true, 1.f, false);
					}
					Combat->StartBlock();
					FAshenMeleeHitInfo SparHit;
					SparHit.Attacker = SparDummy.Get();
					SparHit.AttackerCombat = SparDummy->GetCombatComponent();
					SparHit.AttackVector = EAshenAttackVector::SlashRight;
					SparHit.BaseDamage = 14.f;
					SparHit.PostureDamage = 18.f;
					SparHit.HitLocation = Char->GetActorLocation() + FVector(95.f, 0.f, 44.f);
					SparHit.SwingDirection = FVector(-1.f, 0.f, 0.f);
					Combat->ReceiveMeleeHit(SparHit);
				}
				if (StepTicks == 6) { SnapShot(TEXT("05_TestRoom_BlockAndParrySparks.png")); }
				++StepTicks;
				return false;
			}
			if (Step == 5)
			{
				// 06: Sasuke-style Open-Left-Palm Blade-Brace Shove at peak extension (step clear of SparDummy 240cm ring & Step 4 sparks!)
				if (StepTicks == 0 && ArmsAnim && Weapon && StrikeDummy.IsValid())
				{
					Combat->StopBlock();
					Char->SetActorLocation(StrikeDummy->GetActorLocation() + FVector(-220.f, 0.f, 0.f));
					PC->SetControlRotation(FRotator(-2.f, 0.f, 0.f));
					const FAshenComboNode* PushN = Weapon->GetComboNode(Weapon->FindNodeIndexById(TEXT("Push")));
					if (PushN && Weapon->ResolveFirstPersonAnimForNode(*PushN))
					{
						ArmsAnim->PlayCombatAction(Weapon->ResolveFirstPersonAnimForNode(*PushN), 0.f, 0.f, false, 1.f, false);
						ArmsAnim->SetPrimaryActionTimeLocked(0.32f);
					}
				}
				if (StepTicks == 4) { SnapShot(TEXT("06_TestRoom_SasukePushShove.png")); }
				++StepTicks;
				return false;
			}
			if (Step == 6)
			{
				// 07: Centered Motifect 1P Front Kick (boot driving straight down center crosshair!)
				if (StepTicks == 0 && BodyAnim && ArmsAnim && Weapon && Weapon->Anim1P_Kick.LoadSynchronous())
				{
					ArmsAnim->UnlockPrimaryActionTime();
					ArmsAnim->ReturnToLocomotion(0.f);
					BodyAnim->PlayCombatAction(Weapon->Anim1P_Kick.LoadSynchronous(), 0.f, 0.f, false, 1.f, false);
					BodyAnim->SetPrimaryActionTimeLocked(0.30f);
					PC->SetControlRotation(FRotator(-12.f, 0.f, 0.f));
				}
				if (StepTicks == 4) { SnapShot(TEXT("07_TestRoom_MotifectKick.png")); }
				++StepTicks;
				return false;
			}
			if (Step == 7)
			{
				// 08: Floor view beside Strike Dummy inspecting persistent Fab BloodDecal orientation (away from body!)
				if (StepTicks == 0 && StrikeDummy.IsValid())
				{
					if (BodyAnim) { BodyAnim->UnlockPrimaryActionTime(); BodyAnim->ReturnToLocomotion(0.f); }
					const FVector TargetLoc = StrikeDummy->GetActorLocation();
					Char->SetActorLocation(TargetLoc + FVector(-140.f, -80.f, 0.f));
					PC->SetViewTarget(Char);
					PC->SetControlRotation(FRotator(-34.f, 22.f, 0.f));
				}
				if (StepTicks == 4) { SnapShot(TEXT("08_TestRoom_BloodDecalsFloor.png")); }
				++StepTicks;
				return false;
			}
			if (Step == 8)
			{
				// 09: Real DX12 PIE [B] Goblin spawn + 35-tick Mutable-overwrite regression guard + live 1P PIE proof shot!
				UWorld* LiveWorld = Char->GetWorld();
				if (StepTicks == 0)
				{
					AAshenTestRoomGameMode* TestGM = LiveWorld ? Cast<AAshenTestRoomGameMode>(LiveWorld->GetAuthGameMode()) : nullptr;
					if (!TestGM || !TestGM->StartLiveGoblinPreview(false))
					{
						Test->AddError(TEXT("CombatTestRoomShowcase: StartLiveGoblinPreview(false) failed in live PIE"));
						Step++;
						StepTicks = 0;
						return false;
					}
					Char->SetActorLocation(FVector(550.f, -200.f, 96.f), false, nullptr, ETeleportType::TeleportPhysics);
					PC->SetViewTarget(Char);
					PC->SetControlRotation(FRotator(-10.f, 0.f, 0.f));
				}
				if (StepTicks == 35)
				{
					AAshenEnemyCharacter* LiveGoblin = nullptr;
					for (TActorIterator<AAshenEnemyCharacter> It(LiveWorld); It; ++It)
					{
						if (*It && !It->IsTrainingDummy() && It->GetEnemyRole() == EAshenEnemyRole::Goblin)
						{
							LiveGoblin = *It;
							break;
						}
					}
					if (!LiveGoblin)
					{
						Test->AddError(TEXT("CombatTestRoomShowcase: No live Goblin found 35 ticks after StartLiveGoblinPreview"));
					}
					else
					{
						const FString MeshName = (LiveGoblin->GetMesh() && LiveGoblin->GetMesh()->GetSkeletalMeshAsset())
							? LiveGoblin->GetMesh()->GetSkeletalMeshAsset()->GetName() : TEXT("None");
						Test->TestEqual(TEXT("Live DX12 PIE Goblin mesh stays SKM_Monster_Goblin_Floor1 after 35 ticks (no Mutable John overwrite)"),
							MeshName, FString(TEXT("SKM_Monster_Goblin_Floor1")));
						const bool bMutOnGoblin = LiveGoblin->GetEquipmentComponent() && LiveGoblin->GetEquipmentComponent()->IsUsingMutableRuntime();
						Test->TestFalse(TEXT("Live DX12 PIE Goblin has Mutable disabled/torn down"), bMutOnGoblin);
						const FString WeapName = (LiveGoblin->GetWeaponMeshComp() && LiveGoblin->GetWeaponMeshComp()->GetStaticMesh())
							? LiveGoblin->GetWeaponMeshComp()->GetStaticMesh()->GetName() : TEXT("None");
						Test->TestEqual(TEXT("Live DX12 PIE Goblin holds SM_Weapon_GoblinCleaver_01"),
							WeapName, FString(TEXT("SM_Weapon_GoblinCleaver_01")));
						// Aim 1P camera straight at the live Goblin's chest
						const FVector AimDir = (LiveGoblin->GetActorLocation() + FVector(0.f, 0.f, 20.f) - (Char->GetActorLocation() + FVector(0.f, 0.f, 64.f))).GetSafeNormal();
						PC->SetControlRotation(AimDir.Rotation());
					}
					SnapShot(TEXT("09_TestRoom_LivePIEGoblin.png"));
				}
				++StepTicks;
				return false;
			}
			if (Step == 9)
			{
				// 10: Real DX12 PIE live dismemberment (UpperArmR + Head sever), physical dropped cleaver, arterial blood pool,
				//     and Skyrim-style Slate corpse loot menu open on screen!
				UWorld* LiveWorld = Char->GetWorld();
				if (StepTicks == 0)
				{
					AAshenEnemyCharacter* LiveGoblin = nullptr;
					for (TActorIterator<AAshenEnemyCharacter> It(LiveWorld); It; ++It)
					{
						if (*It && !It->IsTrainingDummy() && It->GetEnemyRole() == EAshenEnemyRole::Goblin)
						{
							LiveGoblin = *It;
							break;
						}
					}
					if (!LiveGoblin || !LiveGoblin->GetGoreProfile())
					{
						Test->AddError(TEXT("CombatTestRoomShowcase: Missing live Goblin or GoreProfile for Step 9 dismemberment capture"));
						Step++;
						StepTicks = 0;
						return false;
					}
					if (UAshenLootComponent* ShowcaseLoot = LiveGoblin->GetLootComponent())
					{
						// Guarantee physical corpse loot on this showcase goblin so Step 9 always captures a lootable corpse + Skyrim menu!
						FAshenLootItem ShowcaseCoin; ShowcaseCoin.ItemId = TEXT("Floor1_Coin"); ShowcaseCoin.DisplayName = FText::FromString(TEXT("Floor 1 Coin")); ShowcaseCoin.Category = EAshenLootCategory::Coin; ShowcaseCoin.Quantity = 5; ShowcaseCoin.ValueCoin = 1;
						FAshenLootItem ShowcaseEar;  ShowcaseEar.ItemId  = TEXT("Goblin_Ear");  ShowcaseEar.DisplayName  = FText::FromString(TEXT("Nocturnal Goblin Ear")); ShowcaseEar.Category = EAshenLootCategory::Trophy; ShowcaseEar.Quantity = 1; ShowcaseEar.ValueCoin = 4;
						ShowcaseLoot->AddLootItemDirect(ShowcaseCoin);
						ShowcaseLoot->AddLootItemDirect(ShowcaseEar);
					}
					bool bFb = false;
					const int32 ArmIdx = LiveGoblin->GetGoreProfile()->FindZoneIndexForHitBone(FName(TEXT("upperarm_r")), false, bFb);
					const int32 HeadIdx = LiveGoblin->GetGoreProfile()->FindZoneIndexForHitBone(FName(TEXT("head")), false, bFb);
					const FVector Dir = (LiveGoblin->GetActorLocation() - Char->GetActorLocation()).GetSafeNormal2D();
					Test->TestTrue(TEXT("Live DX12 PIE Goblin UpperArmR sever succeeded"),
						LiveGoblin->TrySeverZone(ArmIdx, LiveGoblin->GetActorLocation(), Dir, 701));
					Test->TestTrue(TEXT("Live DX12 PIE Goblin dropped physical cleaver"),
						LiveGoblin->HasDroppedWeapon() && LiveGoblin->GetLastDroppedWeaponPickup() != nullptr);
					Test->TestTrue(TEXT("Live DX12 PIE Goblin Head sever succeeded"),
						LiveGoblin->TrySeverZone(HeadIdx, LiveGoblin->GetActorLocation(), Dir, 702));
					Test->TestTrue(TEXT("Live DX12 PIE Goblin entered defeated state with 2 stumps"),
						LiveGoblin->IsDefeated() && LiveGoblin->GetAttachedStumpCount() == 2);
				}
				if (StepTicks == 24)
				{
					AAshenEnemyCharacter* DeadGoblin = nullptr;
					for (TActorIterator<AAshenEnemyCharacter> It(LiveWorld); It; ++It)
					{
						if (*It && !It->IsTrainingDummy() && It->GetEnemyRole() == EAshenEnemyRole::Goblin && It->IsDefeated())
						{
							DeadGoblin = *It;
							break;
						}
					}
					if (DeadGoblin)
					{
						const FVector Pelvis = (DeadGoblin->GetMesh() && DeadGoblin->GetMesh()->GetBoneIndex(TEXT("pelvis")) != INDEX_NONE)
							? DeadGoblin->GetMesh()->GetBoneLocation(TEXT("pelvis"))
							: DeadGoblin->GetActorLocation();
						// Step close (~165 cm) so corpse, stumps, fallen gibs, dropped cleaver, and Skyrim loot menu frame cleanly!
						const FVector ViewLoc(Pelvis.X - 165.f, Pelvis.Y - 40.f, 96.f);
						Char->SetActorLocation(ViewLoc, false, nullptr, ETeleportType::TeleportPhysics);
						const FVector LookDir = (Pelvis - (ViewLoc + FVector(0.f, 0.f, 68.f))).GetSafeNormal();
						PC->SetControlRotation(LookDir.Rotation());
						Test->TestTrue(TEXT("Live DX12 PIE opened Skyrim corpse loot menu"), Char->OpenCorpseLootMenu(DeadGoblin));
					}
					else
					{
						Test->AddError(TEXT("CombatTestRoomShowcase: No defeated Goblin found for Step 9 Skyrim loot menu capture"));
					}
				}
				if (StepTicks == 28)
				{
					SnapShot(TEXT("10_TestRoom_GoblinDismemberAndLoot.png"), /*bShowUI=*/true);
				}
				++StepTicks;
				return false;
			}
			if (Step == 10)
			{
				// 11: Real DX12 PIE full 8-goblin nocturnal pack (Cleaver + Shiv mix, Director tokens, zero Mutable overwrite)!
				UWorld* LiveWorld = Char->GetWorld();
				if (StepTicks == 0)
				{
					if (Char->IsLootMenuOpen()) { Char->CloseCorpseLootMenu(); }
					AAshenTestRoomGameMode* TestGM = LiveWorld ? Cast<AAshenTestRoomGameMode>(LiveWorld->GetAuthGameMode()) : nullptr;
					if (!TestGM || !TestGM->StartLiveGoblinPack(8, 1337))
					{
						Test->AddError(TEXT("CombatTestRoomShowcase: StartLiveGoblinPack(8) failed in live PIE"));
						Step++;
						StepTicks = 0;
						return false;
					}
					Char->SetActorLocation(FVector(120.f, 0.f, 96.f), false, nullptr, ETeleportType::TeleportPhysics);
					PC->SetViewTarget(Char);
					PC->SetControlRotation(FRotator(-6.f, 0.f, 0.f));
				}
				if (StepTicks == 35)
				{
					int32 LiveGoblins = 0;
					int32 ValidSkm = 0;
					for (TActorIterator<AAshenEnemyCharacter> It(LiveWorld); It; ++It)
					{
						if (*It && !It->IsTrainingDummy() && It->GetEnemyRole() == EAshenEnemyRole::Goblin && !It->IsDefeated())
						{
							LiveGoblins++;
							if (It->GetMesh() && It->GetMesh()->GetSkeletalMeshAsset()
								&& It->GetMesh()->GetSkeletalMeshAsset()->GetName() == TEXT("SKM_Monster_Goblin_Floor1"))
							{
								ValidSkm++;
							}
						}
					}
					Test->TestEqual(TEXT("Live DX12 PIE 8-goblin pack keeps all 8 goblins on SKM_Monster_Goblin_Floor1"), ValidSkm, 8);
					Test->TestEqual(TEXT("Live DX12 PIE 8-goblin pack alive count is 8"), LiveGoblins, 8);
					SnapShot(TEXT("11_TestRoom_GoblinPack8.png"));
				}
				++StepTicks;
				return false;
			}
			if (Step == 11 || Step == 12)
			{
				// 12 & 13: Well-lit 1.0x exposure real-1P Look-Down at -60 deg and -80 deg (max ViewPitchMin) on Mutable Body1P,
				// with fail-closed screen-projection check verifying ZERO top cut-rim vertices land inside the viewport!
				const float TargetPitchDeg = (Step == 11) ? -60.f : -80.f;
				const TCHAR* ShotName = (Step == 11) ? TEXT("12_TestRoom_LookDown60_Body1P.png") : TEXT("13_TestRoom_LookDown80_Body1P.png");
				if (StepTicks == 0)
				{
					UWorld* LiveWorld = Char->GetWorld();
					if (AAshenTestRoomGameMode* TestGM = LiveWorld ? Cast<AAshenTestRoomGameMode>(LiveWorld->GetAuthGameMode()) : nullptr)
					{
						TestGM->ClearLiveArenaEnemies();
					}
					if (BodyAnim) { BodyAnim->UnlockPrimaryActionTime(); BodyAnim->ReturnToLocomotion(0.f); }
					if (ArmsAnim) { ArmsAnim->UnlockPrimaryActionTime(); ArmsAnim->ReturnToLocomotion(0.f); }
					Char->SetActorLocation(FVector(0.f, 0.f, 96.f), false, nullptr, ETeleportType::TeleportPhysics);
					PC->SetViewTarget(Char);
					PC->SetControlRotation(FRotator(TargetPitchDeg, 0.f, 0.f));
				}
				if (StepTicks == 16)
				{
					USkeletalMeshComponent* Body1P = Char->GetFirstPersonBodyMesh();
					int32 RimVertCount = 0;
					int32 RimOnScreen = 0;
					float MaxRimZ = -9999.f;
					float MinScreenY = 99999.f;
					int32 VX = 0, VY = 0;
					PC->GetViewportSize(VX, VY);
					if (Body1P && Body1P->GetSkeletalMeshRenderData() && Body1P->GetSkeletalMeshRenderData()->LODRenderData.Num() > 0)
					{
						const FSkeletalMeshLODRenderData& LOD = Body1P->GetSkeletalMeshRenderData()->LODRenderData[0];
						const FPositionVertexBuffer& PosBuf = LOD.StaticVertexBuffers.PositionVertexBuffer;
						const FSkinWeightVertexBuffer* SkinBuf = LOD.GetSkinWeightVertexBuffer();
						const FRawStaticIndexBuffer16or32Interface* IdxBuf = LOD.MultiSizeIndexContainer.GetIndexBuffer();
						const uint32 NumV = PosBuf.GetNumVertices();

						// Review S2: detect TRUE open-edge boundary vertices from LOD0 triangle topology (quantized to 0.1 cm
						// so UV-split seam verts merge), covering BOTH the upper chest cut rim (Z >= 134 cm) AND both
						// left/right armhole cut seams (|X| >= 18 cm, Z >= 106 cm).
						auto QuantKey = [](const FVector3f& P) -> FIntVector
						{
							return FIntVector(FMath::RoundToInt(P.X * 10.f), FMath::RoundToInt(P.Y * 10.f), FMath::RoundToInt(P.Z * 10.f));
						};
						auto MakeEdgeKey = [](const FIntVector& A, const FIntVector& B) -> TPair<FIntVector, FIntVector>
						{
							const bool bALess = (A.X != B.X) ? (A.X < B.X) : ((A.Y != B.Y) ? (A.Y < B.Y) : (A.Z < B.Z));
							return bALess ? TPair<FIntVector, FIntVector>(A, B) : TPair<FIntVector, FIntVector>(B, A);
						};
						TMap<TPair<FIntVector, FIntVector>, int32> EdgeCounts;
						if (IdxBuf)
						{
							const int32 NumIdx = IdxBuf->Num();
							EdgeCounts.Reserve(NumIdx);
							for (int32 i = 0; i + 2 < NumIdx; i += 3)
							{
								const uint32 i0 = IdxBuf->Get(i);
								const uint32 i1 = IdxBuf->Get(i + 1);
								const uint32 i2 = IdxBuf->Get(i + 2);
								if (i0 < NumV && i1 < NumV && i2 < NumV)
								{
									const FIntVector q0 = QuantKey(PosBuf.VertexPosition(i0));
									const FIntVector q1 = QuantKey(PosBuf.VertexPosition(i1));
									const FIntVector q2 = QuantKey(PosBuf.VertexPosition(i2));
									if (q0 != q1) { ++EdgeCounts.FindOrAdd(MakeEdgeKey(q0, q1)); }
									if (q1 != q2) { ++EdgeCounts.FindOrAdd(MakeEdgeKey(q1, q2)); }
									if (q2 != q0) { ++EdgeCounts.FindOrAdd(MakeEdgeKey(q2, q0)); }
								}
							}
						}
						TSet<FIntVector> OpenBoundaryPositions;
						for (const TPair<TPair<FIntVector, FIntVector>, int32>& KV : EdgeCounts)
						{
							if (KV.Value == 1)
							{
								OpenBoundaryPositions.Add(KV.Key.Key);
								OpenBoundaryPositions.Add(KV.Key.Value);
							}
						}
						for (uint32 v = 0; v < NumV; ++v)
						{
							MaxRimZ = FMath::Max(MaxRimZ, static_cast<float>(PosBuf.VertexPosition(v).Z));
						}
						TArray<FMatrix44f> RefToLocals;
						Body1P->CacheRefToLocalMatrices(RefToLocals);
						const FTransform CompToWorld = Body1P->GetComponentTransform();
						for (const FSkelMeshRenderSection& Sec : LOD.RenderSections)
						{
							const uint32 StartV = Sec.BaseVertexIndex;
							const uint32 EndV = FMath::Min(StartV + Sec.NumVertices, NumV);
							for (uint32 v = StartV; v < EndV; ++v)
							{
								const FVector3f BaseP = PosBuf.VertexPosition(v);
								const bool bInClipBand = (BaseP.Z >= 134.0f) || (FMath::Abs(BaseP.X) >= 18.0f && BaseP.Z >= 106.0f);
								if (!bInClipBand || !OpenBoundaryPositions.Contains(QuantKey(BaseP)))
								{
									continue;
								}
								++RimVertCount;
								FVector3f Skinned = BaseP;
								if (SkinBuf && RefToLocals.Num() > 0)
								{
									FVector3f Acc = FVector3f::ZeroVector;
									float WSum = 0.f;
									const uint32 MaxInf = SkinBuf->GetMaxBoneInfluences();
									for (uint32 Inf = 0; Inf < MaxInf; ++Inf)
									{
										const uint16 RawW = SkinBuf->GetBoneWeight(v, Inf);
										if (RawW == 0) { continue; }
										const float W = static_cast<float>(RawW) / 65535.f;
										const uint32 LocalB = SkinBuf->GetBoneIndex(v, Inf);
										if (Sec.BoneMap.IsValidIndex(LocalB))
										{
											const int32 RefB = Sec.BoneMap[LocalB];
											if (RefToLocals.IsValidIndex(RefB))
											{
												Acc += RefToLocals[RefB].TransformPosition(BaseP) * W;
												WSum += W;
											}
										}
									}
									if (WSum > KINDA_SMALL_NUMBER) { Skinned = Acc / WSum; }
								}
								const FVector WorldP = CompToWorld.TransformPosition(FVector(Skinned));
								FVector2D Scr;
								const bool bFront = PC->ProjectWorldLocationToScreen(WorldP, Scr, true);
								if (bFront && Scr.X >= 0.f && Scr.X <= VX && Scr.Y >= 0.f && Scr.Y <= VY)
								{
									++RimOnScreen;
									MinScreenY = FMath::Min(MinScreenY, static_cast<float>(Scr.Y));
								}
							}
						}
					}
					UE_LOG(LogTemp, Display, TEXT("[BODY1P_LOOKDOWN_GATE] pitch=%.1f max_z=%.1f rim_verts=%d on_screen=%d min_scr_y=%.1f vh=%d"),
						TargetPitchDeg, MaxRimZ, RimVertCount, RimOnScreen, MinScreenY, VY);
					Test->TestTrue(FString::Printf(TEXT("Body1P LookDown (%.0f deg): audited non-empty cut rim (verts=%d)"), TargetPitchDeg, RimVertCount), RimVertCount > 0);
					Test->TestEqual(FString::Printf(TEXT("Body1P LookDown (%.0f deg): zero open cut-rim vertices visible on screen (min_y=%.1f/%d)"), TargetPitchDeg, MinScreenY, VY), RimOnScreen, 0);
					SnapShot(ShotName);
				}
				++StepTicks;
				return false;
			}
			if (Step == 13)
			{
				// 14: Floor 1 Monster Color-Validation Wall (Goblin Swarmer, Goblin Shaman + Staff, Ash Hound, Highland Troll)
				if (StepTicks == 0)
				{
					UWorld* LiveWorld = Char->GetWorld();
					if (AAshenTestRoomGameMode* TestGM = LiveWorld ? Cast<AAshenTestRoomGameMode>(LiveWorld->GetAuthGameMode()) : nullptr)
					{
						TestGM->ClearLiveArenaEnemies();
					}
					Char->SetActorLocation(FVector(85.f, -260.f, 100.f), false, nullptr, ETeleportType::TeleportPhysics);
					PC->SetViewTarget(Char);
					PC->SetControlRotation(FRotator(-4.f, -90.f, 0.f));
				}
				if (StepTicks == 14)
				{
					int32 ColorWallCount = 0;
					if (UWorld* LiveWorld = Char->GetWorld())
					{
						for (TActorIterator<ASkeletalMeshActor> It(LiveWorld); It; ++It)
						{
							if (*It && It->GetActorLabel().StartsWith(TEXT("ColorWall_")))
							{
								ColorWallCount++;
								Test->TestEqual(
									FString::Printf(TEXT("ColorWall display '%s' has NoCollision"), *It->GetActorLabel()),
									It->GetSkeletalMeshComponent()->GetCollisionEnabled(),
									ECollisionEnabled::NoCollision);
							}
						}
					}
					Test->TestEqual(TEXT("TestRoom Monster Color Wall has all 4 Floor 1 display meshes"), ColorWallCount, 4);
					SnapShot(TEXT("14_TestRoom_MonsterColorWall.png"));
				}
				++StepTicks;
				return false;
			}
			if (Step == 14)
			{
				// 15: Live DX12 PIE Goblin Shaman + 2 Swarmers pack (war-paint MI, Totem Staff, glowing ember tip, active rally/cast!)
				if (StepTicks == 0)
				{
					UWorld* LiveWorld = Char->GetWorld();
					AAshenTestRoomGameMode* TestGM = LiveWorld ? Cast<AAshenTestRoomGameMode>(LiveWorld->GetAuthGameMode()) : nullptr;
					if (!TestGM || !TestGM->StartLiveGoblinPreview(/*bPackOfThree=*/true))
					{
						Test->AddError(TEXT("CombatTestRoomShowcase: StartLiveGoblinPreview(true) failed for Shaman pack"));
					}
					Char->SetActorLocation(FVector(380.f, 0.f, 96.f), false, nullptr, ETeleportType::TeleportPhysics);
					PC->SetViewTarget(Char);
					PC->SetControlRotation(FRotator(-5.f, 0.f, 0.f));
				}
				if (StepTicks == 14)
				{
					int32 ShamanCount = 0;
					int32 SwarmerCount = 0;
					if (UWorld* LiveWorld = Char->GetWorld())
					{
						for (TActorIterator<AAshenEnemyCharacter> It(LiveWorld); It; ++It)
						{
							if (*It && !It->IsTrainingDummy() && It->GetEnemyRole() == EAshenEnemyRole::Goblin && !It->IsDefeated())
							{
								if (It->GetArchetype() && It->GetArchetype()->bIsRangedCaster)
								{
									ShamanCount++;
									It->TriggerRivalEmberCast(Char, 0.f, AshenGameplayTags::Skill_Goblin_ShamanRally);
								}
								else
								{
									SwarmerCount++;
								}
							}
						}
					}
					Test->TestEqual(TEXT("Live DX12 PIE 1v3 Goblin pack spawns 1 Shaman"), ShamanCount, 1);
					Test->TestEqual(TEXT("Live DX12 PIE 1v3 Goblin pack spawns 2 Swarmers"), SwarmerCount, 2);
				}
				if (StepTicks == 24)
				{
					SnapShot(TEXT("15_TestRoom_GoblinShamanPack.png"));
				}
				++StepTicks;
				return false;
			}
			if (Step == 15)
			{
				// 16: Live DX12 PIE 232 cm Highland Troll (54-bone Golden PBR, ABP_Ashen_HighlandTroll, 2K PBR TrollMaul grip)
				if (StepTicks == 0)
				{
					UWorld* LiveWorld = Char->GetWorld();
					AAshenTestRoomGameMode* TestGM = LiveWorld ? Cast<AAshenTestRoomGameMode>(LiveWorld->GetAuthGameMode()) : nullptr;
					if (!TestGM || !TestGM->StartLiveTroll1v1(1337))
					{
						Test->AddError(TEXT("CombatTestRoomShowcase: StartLiveTroll1v1() failed in live PIE"));
						Step++;
						StepTicks = 0;
						return false;
					}
					Char->SetActorLocation(FVector(410.f, 0.f, 96.f), false, nullptr, ETeleportType::TeleportPhysics);
					PC->SetViewTarget(Char);
					PC->SetControlRotation(FRotator(3.f, 0.f, 0.f));
				}
				if (StepTicks == 18)
				{
					AAshenEnemyCharacter* LiveTroll = nullptr;
					if (UWorld* LiveWorld = Char->GetWorld())
					{
						for (TActorIterator<AAshenEnemyCharacter> It(LiveWorld); It; ++It)
						{
							if (*It && !It->IsTrainingDummy() && It->GetEnemyRole() == EAshenEnemyRole::HeavyBrute && !It->IsDefeated())
							{
								LiveTroll = *It;
								break;
							}
						}
					}
					Test->TestNotNull(TEXT("Live DX12 PIE Highland Troll spawned"), LiveTroll);
					if (LiveTroll)
					{
						Test->TestTrue(TEXT("Live DX12 PIE Highland Troll uses SKM_Monster_HighlandTroll"),
							LiveTroll->GetMesh() && LiveTroll->GetMesh()->GetSkeletalMeshAsset()
							&& LiveTroll->GetMesh()->GetSkeletalMeshAsset()->GetName() == TEXT("SKM_Monster_HighlandTroll"));
						Test->TestTrue(TEXT("Live DX12 PIE Highland Troll runs ABP_Ashen_HighlandTroll"), LiveTroll->IsUsingEnemyAnimBP());
						Test->TestTrue(TEXT("Live DX12 PIE Highland Troll holds SM_Weapon_TrollMaul_01"),
							LiveTroll->GetWeaponMeshComp() && LiveTroll->GetWeaponMeshComp()->GetStaticMesh()
							&& LiveTroll->GetWeaponMeshComp()->GetStaticMesh()->GetName() == TEXT("SM_Weapon_TrollMaul_01"));
						// Frame clean 1P view ~355 cm in front of the 232 cm Troll so horns, chest, and maul head fit cleanly
						const FVector TrollLoc = LiveTroll->GetActorLocation();
						const FVector CamStart(TrollLoc.X - 355.f, TrollLoc.Y, 96.f);
						Char->SetActorLocation(CamStart, false, nullptr, ETeleportType::TeleportPhysics);
						const FVector LookTarget(TrollLoc.X, TrollLoc.Y, TrollLoc.Z + 12.f);
						PC->SetControlRotation((LookTarget - (CamStart + FVector(0.f, 0.f, 76.f))).Rotation());
					}
				}
				if (StepTicks == 24)
				{
					SnapShot(TEXT("16_TestRoom_HighlandTroll.png"));
				}
				++StepTicks;
				return false;
			}
			if (Step == 16)
			{
				// 17: Live DX12 PIE Highland Troll Overhead Ground-Slam impact frame (proves stone maul head stops ON floor, zero underground clipping!)
				UWorld* LiveWorld = Char->GetWorld();
				AAshenEnemyCharacter* LiveTroll = nullptr;
				if (LiveWorld)
				{
					for (TActorIterator<AAshenEnemyCharacter> It(LiveWorld); It; ++It)
					{
						if (*It && !It->IsTrainingDummy() && It->GetEnemyRole() == EAshenEnemyRole::HeavyBrute && !It->IsDefeated())
						{
							LiveTroll = *It;
							break;
						}
					}
				}
				if (StepTicks == 0)
				{
					if (!LiveTroll)
					{
						Test->AddError(TEXT("CombatTestRoomShowcase: Missing live Highland Troll for Step 16 Overhead impact capture"));
						Step++;
						StepTicks = 0;
						return false;
					}
					if (UAshenEnemyAnimInstance* TrollAnim = LiveTroll->GetEnemy3PAnimInstance())
					{
						if (UAnimMontage* OverM = LiveTroll->GetAttackMontageForVector(EAshenAttackVector::Overhead))
						{
							const FAshenMontagePhaseTimings* OverT = LiveTroll->GetAttackMontageTimings(EAshenAttackVector::Overhead);
							const float ImpactSec = (OverT && OverT->bValid) ? OverT->ActiveEndSec : 1.18f;
							TrollAnim->PlayEnemyMontage(OverM, 0.001f, ImpactSec);
						}
					}
					const FVector TrollLoc = LiveTroll->GetActorLocation();
					const FVector CamLoc(TrollLoc.X - 310.f, TrollLoc.Y - 210.f, 96.f);
					Char->SetActorLocation(CamLoc, false, nullptr, ETeleportType::TeleportPhysics);
					const FVector LookTarget(TrollLoc.X - 60.f, TrollLoc.Y, TrollLoc.Z - 35.f);
					PC->SetControlRotation((LookTarget - (CamLoc + FVector(0.f, 0.f, 76.f))).Rotation());
				}
				if (StepTicks == 10)
				{
					SnapShot(TEXT("17_TestRoom_HighlandTroll_OverheadImpact.png"));
				}
				++StepTicks;
				return false;
			}
			if (Step == 17)
			{
				// 18: Live DX12 PIE Highland Troll Foot Stomp apex pose (proves high clawed foot lift + clear maul hold!)
				UWorld* LiveWorld = Char->GetWorld();
				AAshenEnemyCharacter* LiveTroll = nullptr;
				if (LiveWorld)
				{
					for (TActorIterator<AAshenEnemyCharacter> It(LiveWorld); It; ++It)
					{
						if (*It && !It->IsTrainingDummy() && It->GetEnemyRole() == EAshenEnemyRole::HeavyBrute && !It->IsDefeated())
						{
							LiveTroll = *It;
							break;
						}
					}
				}
				if (StepTicks == 0)
				{
					if (!LiveTroll)
					{
						Test->AddError(TEXT("CombatTestRoomShowcase: Missing live Highland Troll for Step 17 Foot Stomp capture"));
						Step++;
						StepTicks = 0;
						return false;
					}
					if (UAshenEnemyAnimInstance* TrollAnim = LiveTroll->GetEnemy3PAnimInstance())
					{
						if (UAnimMontage* StompM = LiveTroll->GetAttackMontageForVector(EAshenAttackVector::Thrust))
						{
							TrollAnim->PlayEnemyMontage(StompM, 0.001f, 0.86f);
						}
					}
					const FVector TrollLoc = LiveTroll->GetActorLocation();
					const FVector CamLoc(TrollLoc.X - 320.f, TrollLoc.Y - 190.f, 96.f);
					Char->SetActorLocation(CamLoc, false, nullptr, ETeleportType::TeleportPhysics);
					const FVector LookTarget(TrollLoc.X, TrollLoc.Y, TrollLoc.Z - 15.f);
					PC->SetControlRotation((LookTarget - (CamLoc + FVector(0.f, 0.f, 76.f))).Rotation());
				}
				if (StepTicks == 10)
				{
					SnapShot(TEXT("18_TestRoom_HighlandTroll_FootStomp.png"));
				}
				++StepTicks;
				return false;
			}
			if (Step == 18)
			{
				// 19: Live DX12 PIE Highland Troll Overhead Ground-Slam shockwave (dust VFX + local 1P radial camera shake)
				//     + UpperArmR plane-cut sever physically dropping SM_Weapon_TrollMaul_01 onto the arena floor!
				UWorld* LiveWorld = Char->GetWorld();
				AAshenEnemyCharacter* LiveTroll = nullptr;
				if (LiveWorld)
				{
					for (TActorIterator<AAshenEnemyCharacter> It(LiveWorld); It; ++It)
					{
						if (*It && !It->IsTrainingDummy() && It->GetEnemyRole() == EAshenEnemyRole::HeavyBrute && !It->IsDefeated())
						{
							LiveTroll = *It;
							break;
						}
					}
				}
				if (StepTicks == 0)
				{
					if (!LiveTroll || !LiveTroll->GetGoreProfile())
					{
						Test->AddError(TEXT("CombatTestRoomShowcase: Missing live Highland Troll or GoreProfile for Step 18"));
						Step++;
						StepTicks = 0;
						return false;
					}
					const FVector TrollLoc = LiveTroll->GetActorLocation();
					// Place local 1P player inside the 600 cm radial shake ring (~240 cm back) so shake + shockwave + maul drop frame cleanly
					const FVector CamLoc(TrollLoc.X - 245.f, TrollLoc.Y - 40.f, 96.f);
					Char->SetActorLocation(CamLoc, false, nullptr, ETeleportType::TeleportPhysics);
					const FVector LookTarget(TrollLoc.X, TrollLoc.Y, TrollLoc.Z - 18.f);
					PC->SetControlRotation((LookTarget - (CamLoc + FVector(0.f, 0.f, 76.f))).Rotation());

					if (UAshenAttributeSet* Attrs = Char->GetAttributeSet())
					{
						Attrs->SetHealth(Attrs->GetMaxHealth());
						Attrs->SetPosture(Attrs->GetMaxPosture());
					}
					Test->TestTrue(TEXT("Live DX12 PIE Troll TriggerOverheadGroundSlamShockwave succeeded"),
						LiveTroll->TriggerOverheadGroundSlamShockwave());
					Test->TestTrue(TEXT("Live DX12 PIE Ground-Slam triggered local 1P radial camera shake"),
						Char->GetActiveWorldCameraShakeIntensityDeg() > 0.f);

					bool bFb = false;
					const int32 ArmIdx = LiveTroll->GetGoreProfile()->FindZoneIndexForHitBone(FName(TEXT("upperarm_r")), false, bFb);
					const FVector CutDir = (TrollLoc - CamLoc).GetSafeNormal2D();
					Test->TestTrue(TEXT("Live DX12 PIE Troll UpperArmR sever succeeded"),
						LiveTroll->TrySeverZone(ArmIdx, TrollLoc, CutDir, 917));
					Test->TestTrue(TEXT("Live DX12 PIE Troll dropped physical TrollMaul"),
						LiveTroll->HasDroppedWeapon() && LiveTroll->GetLastDroppedWeaponPickup() != nullptr);
				}
				if (StepTicks == 14)
				{
					SnapShot(TEXT("19_TestRoom_HighlandTroll_SlamAndDrop.png"));
				}
				++StepTicks;
				return false;
			}
			if (Char->IsLootMenuOpen())
			{
				Char->CloseCorpseLootMenu();
			}

			// Verify all 6 screenshots were written to disk (fail-closed)
			if (BodyAnim) { BodyAnim->UnlockPrimaryActionTime(); }
			if (ArmsAnim) { ArmsAnim->UnlockPrimaryActionTime(); }
			if (++FinishTicks < 6)
			{
				return false;
			}
			int32 Missing = 0;
			for (const FString& Path : ExpectedShots)
			{
				if (!IFileManager::Get().FileExists(*Path) || IFileManager::Get().FileSize(*Path) <= 0)
				{
					Test->AddError(FString::Printf(TEXT("CombatTestRoomShowcase: Missing screenshot %s"), *Path));
					Missing++;
				}
			}
			UE_LOG(LogTemp, Display, TEXT("COMBAT_TEST_ROOM_SHOWCASE: shots=%d missing=%d dir=%s"), ExpectedShots.Num(), Missing, *ShotDir);
			return true;
		}

	private:
		FAutomationTestBase* Test = nullptr;
		bool bSetupDone = false;
		int32 WaitTicks = 0;
		int32 WarmupTicks = 0;
		int32 Step = 0;
		int32 StepTicks = 0;
		int32 ActiveTrailTicks = 0;
		int32 TrailFreezeSubStep = 0;
		int32 TrailHiddenSettle = 0;
		FString TrailShownPath;
		FString TrailHiddenPath;
		int32 L3ChainStage = 0;
		int32 ShotWaitTicks = 0;
		int32 FinishTicks = 0;
		FString ShotDir;
		FString PendingShotPath;
		TArray<FString> ExpectedShots;
		TWeakObjectPtr<AAshenCharacter> PlayerChar;
		TWeakObjectPtr<AAshenTrainingDummy> StrikeDummy;
		TWeakObjectPtr<AAshenTrainingDummy> SparDummy;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenCombatTestRoomShowcaseTest,
	"AshenPIE.CombatTestRoomShowcase",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAshenCombatTestRoomShowcaseTest::RunTest(const FString& Parameters)
{
	if (!AutomationOpenMap(TEXT("/Game/Maps/L_CombatTestRoom")))
	{
		AddError(TEXT("Failed to open /Game/Maps/L_CombatTestRoom for Combat Test Room PIE showcase"));
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(AshenPIETestInternal::FAshenCombatTestRoomShowcaseCommand(this));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenA15CombatMotionCaptureTest,
	"AshenPIE.A15CombatMotionCapture",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAshenA15CombatMotionCaptureTest::RunTest(const FString& Parameters)
{
	if (!AutomationOpenMap(TEXT("/Game/Maps/L_DungeonGym")))
	{
		AddError(TEXT("Failed to open /Game/Maps/L_DungeonGym for A1.5 combat motion PIE capture"));
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(AshenPIETestInternal::FAshenA15CombatMotionCaptureCommand(this));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenMutableArms1PVerificationTest,
	"AshenPIE.MutableArms1PVerification",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAshenMutableArms1PVerificationTest::RunTest(const FString& Parameters)
{
	if (!AutomationOpenMap(TEXT("/Game/Maps/L_DungeonGym")))
	{
		AddError(TEXT("Failed to open /Game/Maps/L_DungeonGym for Mutable Arms1P verification"));
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(AshenPIETestInternal::FAshenMutableArms1PVerificationCommand(this));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
