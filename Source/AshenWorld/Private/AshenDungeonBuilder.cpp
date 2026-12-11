// Copyright Ashen Spire. All Rights Reserved.

#include "AshenDungeonBuilder.h"
#include "AshenAIController.h"
#include "AshenCombatDirectorSubsystem.h"
#include "AshenDungeonLayoutGenerator.h"
#include "AshenDungeonRoom.h"
#include "AshenEnemyArchetype.h"
#include "AshenEnemyCharacter.h"
#include "AshenShrineActor.h"
#include "Engine/World.h"

DEFINE_LOG_CATEGORY_STATIC(LogAshenDungeonBuilder, Log, All);

AAshenDungeonBuilder::AAshenDungeonBuilder()
{
	PrimaryActorTick.bCanEverTick = false;
}

void AAshenDungeonBuilder::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		if (UAshenCombatDirectorSubsystem* Director = World->GetSubsystem<UAshenCombatDirectorSubsystem>())
		{
			if (ReinforceDelegateHandle.IsValid())
			{
				Director->OnSquadReinforcementsRequested.Remove(ReinforceDelegateHandle);
			}
			if (FleeDelegateHandle.IsValid())
			{
				Director->OnSquadFleeStarted.Remove(FleeDelegateHandle);
			}
		}
	}
	ReinforceDelegateHandle.Reset();
	FleeDelegateHandle.Reset();
	Super::EndPlay(EndPlayReason);
}

FName AAshenDungeonBuilder::MakeRoomSquadId(int32 RoomIndex) const
{
	return FName(*FString::Printf(TEXT("Dungeon_Room_%d"), RoomIndex));
}

void AAshenDungeonBuilder::ClearDungeon()
{
	for (TWeakObjectPtr<AAshenEnemyCharacter>& EnemyPtr : SpawnedEnemies)
	{
		if (AAshenEnemyCharacter* Enemy = EnemyPtr.Get())
		{
			Enemy->OnEnemyDefeated.RemoveAll(this);
			Enemy->Destroy();
		}
	}
	SpawnedEnemies.Reset();

	for (TWeakObjectPtr<AAshenDungeonRoom>& RoomPtr : SpawnedRooms)
	{
		if (AAshenDungeonRoom* Room = RoomPtr.Get())
		{
			Room->Destroy();
		}
	}
	SpawnedRooms.Reset();

	if (AAshenShrineActor* Shrine = ShrineActor.Get())
	{
		Shrine->Destroy();
	}
	ShrineActor.Reset();

	if (AAshenShrineActor* Threshold = CrystalThresholdActor.Get())
	{
		Threshold->Destroy();
	}
	CrystalThresholdActor.Reset();

	if (AAshenShrineActor* Gate = ShortcutGateActor.Get())
	{
		Gate->Destroy();
	}
	ShortcutGateActor.Reset();

	ClearSoulFragment();

	for (TWeakObjectPtr<AAshenShrineActor>& ShardPtr : ActiveClassSoulShards)
	{
		if (AAshenShrineActor* Shard = ShardPtr.Get())
		{
			Shard->Destroy();
		}
	}
	ActiveClassSoulShards.Reset();

	if (UWorld* World = GetWorld())
	{
		if (UAshenCombatDirectorSubsystem* Director = World->GetSubsystem<UAshenCombatDirectorSubsystem>())
		{
			for (const TPair<FName, int32>& Pair : SquadIdToRoomIndex)
			{
				Director->ResetSquad(Pair.Key);
			}
		}
	}
	SquadIdToRoomIndex.Reset();
	RemainingEnemiesPerRoom.Reset();
	ClearedEncounterRooms = 0;
	bBossDefeated = false;
	ActiveLayout = FAshenDungeonLayout();
}

AAshenShrineActor* AAshenDungeonBuilder::SpawnSoulFragmentAt(const FVector& WorldLocation)
{
	ClearSoulFragment();

	for (TWeakObjectPtr<AAshenShrineActor>& ShardPtr : ActiveClassSoulShards)
	{
		if (AAshenShrineActor* Shard = ShardPtr.Get())
		{
			Shard->Destroy();
		}
	}
	ActiveClassSoulShards.Reset();

	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FTransform SoulXform(FRotator::ZeroRotator, WorldLocation);
	AAshenShrineActor* Fragment = World->SpawnActor<AAshenShrineActor>(AAshenShrineActor::StaticClass(), SoulXform, SpawnParams);
	if (Fragment)
	{
		Fragment->ConfigurePointMode(EAshenWorldPointMode::SoulFragment, true);
		SoulFragmentActor = Fragment;
	}
	return Fragment;
}

void AAshenDungeonBuilder::ClearSoulFragment()
{
	if (AAshenShrineActor* Fragment = SoulFragmentActor.Get())
	{
		Fragment->Destroy();
	}
	SoulFragmentActor.Reset();
}

AAshenShrineActor* AAshenDungeonBuilder::SpawnClassSoulShardAt(const FVector& WorldLocation, FName ClassShardId, const FString& ClassDisplayName)
{
	UWorld* World = GetWorld();
	if (!World || ClassShardId.IsNone())
	{
		return nullptr;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FTransform ShardXform(FRotator::ZeroRotator, WorldLocation);
	AAshenShrineActor* Shard = World->SpawnActor<AAshenShrineActor>(AAshenShrineActor::StaticClass(), ShardXform, SpawnParams);
	if (Shard)
	{
		Shard->ConfigureClassSoulShard(ClassShardId, ClassDisplayName);
		ActiveClassSoulShards.Add(Shard);
	}
	return Shard;
}

void AAshenDungeonBuilder::RemoveClassSoulShard(AAshenShrineActor* ShardActor)
{
	if (!ShardActor)
	{
		return;
	}
	ActiveClassSoulShards.RemoveAll([ShardActor](const TWeakObjectPtr<AAshenShrineActor>& Ptr)
	{
		return !Ptr.IsValid() || Ptr.Get() == ShardActor;
	});
	ShardActor->Destroy();
}

bool AAshenDungeonBuilder::BuildDungeon(int32 Seed)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	ClearDungeon();

	if (UAshenCombatDirectorSubsystem* Director = World->GetSubsystem<UAshenCombatDirectorSubsystem>())
	{
		if (!ReinforceDelegateHandle.IsValid())
		{
			ReinforceDelegateHandle = Director->OnSquadReinforcementsRequested.AddUObject(
				this, &AAshenDungeonBuilder::HandleSquadReinforcementsRequested);
		}
		if (!FleeDelegateHandle.IsValid())
		{
			FleeDelegateHandle = Director->OnSquadFleeStarted.AddUObject(
				this, &AAshenDungeonBuilder::HandleSquadFleeStarted);
		}
	}

	ActiveLayout = FAshenDungeonLayoutGenerator::GenerateLayout(Seed);
	if (!ActiveLayout.bValid)
	{
		return false;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	// 1. Spawn modular rooms
	for (const FAshenPlacedRoomNode& Node : ActiveLayout.Rooms)
	{
		AAshenDungeonRoom* RoomActor = World->SpawnActor<AAshenDungeonRoom>(AAshenDungeonRoom::StaticClass(), Node.WorldTransform, SpawnParams);
		if (!RoomActor)
		{
			continue;
		}
		RoomActor->BuildFromLayoutNode(Node);
		SpawnedRooms.Add(RoomActor);

		// Place Camp Bedroll rest point inside Room 0 (CAMP ENTRANCE)
		if (Node.Archetype == EAshenRoomArchetype::ShrineHub)
		{
			const FTransform CampXform(Node.WorldTransform.GetRotation(), Node.WorldTransform.TransformPosition(FVector(-175.f, 0.f, 0.f)));
			if (AAshenShrineActor* Camp = World->SpawnActor<AAshenShrineActor>(AAshenShrineActor::StaticClass(), CampXform, SpawnParams))
			{
				Camp->ConfigurePointMode(EAshenWorldPointMode::CampBedroll, true);
				ShrineActor = Camp;
			}
		}

		// Place dormant Crystal Threshold ("Underway" exit) atop the Boss Vault dais
		if (Node.Archetype == EAshenRoomArchetype::BossVault)
		{
			const FTransform ThresholdXform(Node.WorldTransform.GetRotation(), Node.WorldTransform.TransformPosition(FVector(520.f, 0.f, 52.f)));
			if (AAshenShrineActor* Threshold = World->SpawnActor<AAshenShrineActor>(AAshenShrineActor::StaticClass(), ThresholdXform, SpawnParams))
			{
				Threshold->ConfigurePointMode(EAshenWorldPointMode::CrystalThreshold, false);
				CrystalThresholdActor = Threshold;
			}
		}

		// Spawn room's encounter enemies (deferred so VisualProfile creatures never kick off Mutable Hero builds;
		// each room gets its own Director squad ID + deterministic seed + room home bounds).
		if (Node.EncounterSpawns.Num() > 0)
		{
			const FName RoomSquadId = MakeRoomSquadId(Node.RoomIndex);
			SquadIdToRoomIndex.Add(RoomSquadId, Node.RoomIndex);

			FAshenSquadConfig RoomSquadCfg;
			RoomSquadCfg.Policy = EAshenTokenPolicy::PerTargetPool;
			RoomSquadCfg.SharedEncounterCapSolo = 2;
			RoomSquadCfg.SharedEncounterCapCoop = 3;
			RoomSquadCfg.EncounterSeed = Seed ^ (Node.RoomIndex * 7919);

			const FVector RoomCenter = Node.WorldBounds.GetCenter();
			const FVector RoomExtent = Node.WorldBounds.GetExtent();
			const float HomeRadius = FMath::Max(220.f, FMath::Min(RoomExtent.X, RoomExtent.Y) - 95.f);

			int32 SpawnedInRoom = 0;
			for (int32 SpawnIdx = 0; SpawnIdx < Node.EncounterSpawns.Num(); ++SpawnIdx)
			{
				const FAshenEncounterSpawnSpec& EnemySpec = Node.EncounterSpawns[SpawnIdx];
				float SpawnZOffset = 96.f;
				switch (EnemySpec.Role)
				{
				case EAshenEnemyRole::Goblin:          SpawnZOffset = 75.f;  break;
				case EAshenEnemyRole::HeavyBrute:      SpawnZOffset = 118.f; break;
				case EAshenEnemyRole::DungeonMiniBoss: SpawnZOffset = 130.f; break;
				default:                               SpawnZOffset = 96.f;  break;
				}
				const FVector WorldPos = Node.WorldTransform.TransformPosition(EnemySpec.LocalOffset + FVector(0.f, 0.f, SpawnZOffset));
				const float WorldYaw = Node.WorldTransform.GetRotation().Rotator().Yaw + EnemySpec.LocalYaw;
				const FRotator WorldRot(0.f, WorldYaw, 0.f);
				const FTransform SpawnTM(WorldRot, WorldPos);

				AAshenEnemyCharacter* Enemy = World->SpawnActorDeferred<AAshenEnemyCharacter>(
					AAshenEnemyCharacter::StaticClass(),
					SpawnTM,
					nullptr,
					nullptr,
					ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
				if (Enemy)
				{
					Enemy->SetAssignedRoomIndex(Node.RoomIndex);
					Enemy->SetWeaponVariantIndex(SpawnIdx);
					if (!EnemySpec.ArchetypePath.IsEmpty())
					{
						if (UAshenEnemyArchetype* OverrideArch = LoadObject<UAshenEnemyArchetype>(nullptr, *EnemySpec.ArchetypePath))
						{
							Enemy->ApplyArchetype(OverrideArch, EnemySpec.DifficultyTier);
						}
						else
						{
							UE_LOG(LogAshenDungeonBuilder, Error, TEXT("AshenDungeonBuilder: Missing ArchetypePath '%s' in room %d — aborting broken spawn (Rule 6)."),
								*EnemySpec.ArchetypePath, Node.RoomIndex);
							Enemy->Destroy();
							continue;
						}
					}
					else
					{
						Enemy->ApplyEnemyRole(EnemySpec.Role, EnemySpec.DifficultyTier, true);
					}
					Enemy->FinishSpawning(SpawnTM);

					if (AAshenAIController* EnemyAI = Cast<AAshenAIController>(Enemy->GetController()))
					{
						const uint32 MixedSeed = (static_cast<uint32>(Seed) * 2654435761u)
							^ (static_cast<uint32>(Node.RoomIndex) * 2246822519u)
							^ (static_cast<uint32>(SpawnIdx) * 3266489917u);
						EnemyAI->SetAISeed(static_cast<int32>(MixedSeed));
						EnemyAI->SetRequireLineOfSightToAggro(true);
						EnemyAI->SetHomeArea(RoomCenter, HomeRadius);
						EnemyAI->SetSquad(RoomSquadId, RoomSquadCfg);
						const uint32 RoomPoseBase = (static_cast<uint32>(Seed) * 2654435761u)
							^ (static_cast<uint32>(Node.RoomIndex) * 2246822519u);
						Enemy->ApplyPreAggroAmbientPose(static_cast<int32>(RoomPoseBase), SpawnIdx);
					}
					else
					{
						UE_LOG(LogTemp, Error, TEXT("AshenDungeonBuilder: Spawned enemy %s in room %d without AAshenAIController; AI seed not applied."), *Enemy->GetName(), Node.RoomIndex);
					}
					Enemy->OnEnemyDefeated.AddUObject(this, &AAshenDungeonBuilder::HandleEnemyDefeated);
					SpawnedEnemies.Add(Enemy);
					SpawnedInRoom++;
				}
			}

			if (SpawnedInRoom > 0)
			{
				RemainingEnemiesPerRoom.Add(Node.RoomIndex, SpawnedInRoom);
			}
		}
	}

	// Spawn One-Way Barred Shortcut Gate along the algorithmic Jaquays loop back-edge
	if (ActiveLayout.bHasShortcutGate)
	{
		if (AAshenShrineActor* Gate = World->SpawnActor<AAshenShrineActor>(AAshenShrineActor::StaticClass(), ActiveLayout.ShortcutGateTransform, SpawnParams))
		{
			Gate->ConfigurePointMode(EAshenWorldPointMode::ShortcutGate, false);
			ShortcutGateActor = Gate;
		}
	}

	return (SpawnedRooms.Num() > 0);
}

void AAshenDungeonBuilder::HandleSquadReinforcementsRequested(FName SquadId, const FVector& RallyLocation, int32 RequestedCount, int32 EncounterSeed)
{
	// Hayden (2026-12-08): Never pop new goblins out of thin air inside a room mid-fight!
	// Regrouping with reinforcements in L_MiniDungeon means sprinting to join the real living goblins
	// in the nearest other uncleared room and tucking into choke-point ambush stances beside its doorway.
	// (Future Goblin Hive dungeons will add dedicated wall-burrow/hole spawners.)
	RouteSquadToRefugeRoom(SquadId, /*bAllowExitFallback=*/false);
}

void AAshenDungeonBuilder::HandleSquadFleeStarted(FName SquadId, const FVector& ThreatLocation)
{
	RouteSquadToRefugeRoom(SquadId, /*bAllowExitFallback=*/true);
}

void AAshenDungeonBuilder::RouteSquadToRefugeRoom(FName SquadId, bool bAllowExitFallback)
{
	UWorld* World = GetWorld();
	const int32* RoomIdxPtr = SquadIdToRoomIndex.Find(SquadId);
	if (!World || !RoomIdxPtr || !ActiveLayout.Rooms.IsValidIndex(*RoomIdxPtr))
	{
		return;
	}
	UAshenCombatDirectorSubsystem* Director = World->GetSubsystem<UAshenCombatDirectorSubsystem>();
	if (!Director)
	{
		return;
	}

	const int32 SourceRoomIdx = *RoomIdxPtr;
	const FVector SourceCenter = ActiveLayout.Rooms[SourceRoomIdx].WorldBounds.GetCenter();

	// Pick the nearest OTHER uncleared dungeon room with living beasts/allies to sprint toward, alert, and ambush beside its doorway.
	int32 BestRefugeRoom = INDEX_NONE;
	float BestDistSq = FLT_MAX;
	for (const TPair<int32, int32>& Pair : RemainingEnemiesPerRoom)
	{
		if (Pair.Key == SourceRoomIdx || Pair.Value <= 0 || !ActiveLayout.Rooms.IsValidIndex(Pair.Key))
		{
			continue;
		}
		const float DistSq = FVector::DistSquared2D(SourceCenter, ActiveLayout.Rooms[Pair.Key].WorldBounds.GetCenter());
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			BestRefugeRoom = Pair.Key;
		}
	}

	FVector RefugeLoc = FVector::ZeroVector;
	FName JoinSquadId = NAME_None;
	FVector ChokePointLoc = FVector::ZeroVector;
	FVector ChokeInwardDir = FVector::ZeroVector;
	if (BestRefugeRoom != INDEX_NONE)
	{
		const FAshenPlacedRoomNode& DestNode = ActiveLayout.Rooms[BestRefugeRoom];
		const FVector DestCenter = DestNode.WorldBounds.GetCenter();
		const float FloorZ = DestNode.WorldTransform.GetLocation().Z + 75.f;
		RefugeLoc = FVector(DestCenter.X, DestCenter.Y, FloorZ);
		JoinSquadId = MakeRoomSquadId(BestRefugeRoom);

		// Resolve the ACTUAL connected doorway socket on DestNode closest to SourceCenter so ambushers tuck right
		// beside the real doorway opening (never a blank bounding-box wall)!
		const FAshenRoomArchetypeSpec DestSpec = FAshenDungeonLayoutGenerator::GetArchetypeSpec(DestNode.Archetype);
		float BestSocketDistSq = FLT_MAX;
		for (int32 SocketIdx : DestNode.ConnectedSocketIndices)
		{
			if (!DestSpec.Sockets.IsValidIndex(SocketIdx))
			{
				continue;
			}
			const FAshenDoorSocketDef& Sock = DestSpec.Sockets[SocketIdx];
			const FVector WorldDoorPos = DestNode.WorldTransform.TransformPosition(Sock.LocalPosition) + FVector(0.f, 0.f, 75.f);
			const float SockDistSq = FVector::DistSquared2D(WorldDoorPos, SourceCenter);
			if (SockDistSq < BestSocketDistSq)
			{
				BestSocketDistSq = SockDistSq;
				ChokePointLoc = WorldDoorPos;
				const FVector LocalOutward = FRotator(0.f, Sock.LocalOutwardYaw, 0.f).Vector();
				const FVector WorldOutward = DestNode.WorldTransform.TransformVectorNoScale(LocalOutward).GetSafeNormal2D();
				ChokeInwardDir = -WorldOutward;
			}
		}
		if (ChokePointLoc.IsNearlyZero() && DestSpec.Sockets.Num() > 0)
		{
			const FAshenDoorSocketDef& Sock = DestSpec.Sockets[0];
			ChokePointLoc = DestNode.WorldTransform.TransformPosition(Sock.LocalPosition) + FVector(0.f, 0.f, 75.f);
			const FVector WorldOutward = DestNode.WorldTransform.TransformVectorNoScale(FRotator(0.f, Sock.LocalOutwardYaw, 0.f).Vector()).GetSafeNormal2D();
			ChokeInwardDir = -WorldOutward;
		}
	}
	else if (bAllowExitFallback && ActiveLayout.Rooms.IsValidIndex(0))
	{
		RefugeLoc = ActiveLayout.Rooms[0].WorldBounds.GetCenter();
		RefugeLoc.Z = ActiveLayout.Rooms[0].WorldTransform.GetLocation().Z + 75.f;
	}
	else
	{
		return; // No other uncleared room to regroup with -> hold ground in current room with no pop-in spawns.
	}

	Director->SetSquadFleeDestination(SquadId, RefugeLoc, JoinSquadId, ChokePointLoc, ChokeInwardDir);

	// Release the old room HomeArea clamp on surviving members so they actually sprint out the doorway down the hallways!
	for (const TWeakObjectPtr<AAshenEnemyCharacter>& EPtr : SpawnedEnemies)
	{
		AAshenEnemyCharacter* E = EPtr.Get();
		if (!E || E->IsDefeated())
		{
			continue;
		}
		if (AAshenAIController* EAI = Cast<AAshenAIController>(E->GetController()))
		{
			if (EAI->GetSquadId() == SquadId)
			{
				EAI->SetHomeArea(FVector::ZeroVector, 0.f);
			}
		}
	}
}

void AAshenDungeonBuilder::RegisterExternalEnemyForDefeatTracking(AAshenEnemyCharacter* Enemy)
{
	if (!Enemy)
	{
		return;
	}
	Enemy->OnEnemyDefeated.AddUObject(this, &AAshenDungeonBuilder::HandleEnemyDefeated);
	SpawnedEnemies.AddUnique(Enemy);
}

void AAshenDungeonBuilder::HandleEnemyDefeated(AAshenEnemyCharacter* DefeatedEnemy)
{
	if (!DefeatedEnemy)
	{
		return;
	}

	OnDungeonEnemySlain.Broadcast(DefeatedEnemy, DefeatedEnemy->GetAshShardReward());

	// Stage 2 Pillar 3 (WORLD_BIBLE Lethal Soul Absorption): Slain Rival Climbers drop an absorbable Class Soul-Shard!
	if (DefeatedEnemy->IsRivalClimber() && !DefeatedEnemy->GetRivalClassShardId().IsNone())
	{
		const FVector DropPos = DefeatedEnemy->GetActorLocation() - FVector(0.f, 0.f, 84.f);
		SpawnClassSoulShardAt(DropPos, DefeatedEnemy->GetRivalClassShardId(), DefeatedEnemy->GetRivalClassDisplayName());
	}

	const int32 RoomIdx = DefeatedEnemy->GetAssignedRoomIndex();
	if (int32* RemainingPtr = RemainingEnemiesPerRoom.Find(RoomIdx))
	{
		*RemainingPtr = FMath::Max(0, *RemainingPtr - 1);
		if (*RemainingPtr == 0)
		{
			ClearedEncounterRooms++;
			const bool bIsBoss = (RoomIdx == ActiveLayout.BossRoomIndex);
			if (bIsBoss)
			{
				bBossDefeated = true;
				if (AAshenShrineActor* Threshold = CrystalThresholdActor.Get())
				{
					Threshold->SetThresholdActivated(true);
				}
			}

			FString Label = TEXT("CHAMBER");
			int32 Bonus = 0;
			if (ActiveLayout.Rooms.IsValidIndex(RoomIdx))
			{
				Label = ActiveLayout.Rooms[RoomIdx].RoomLabel;
				Bonus = ActiveLayout.Rooms[RoomIdx].RoomClearShardBonus;
			}
			if (SpawnedRooms.IsValidIndex(RoomIdx) && SpawnedRooms[RoomIdx].IsValid())
			{
				SpawnedRooms[RoomIdx]->SetCleared(true);
			}

			OnDungeonRoomCleared.Broadcast(RoomIdx, Label, Bonus, bIsBoss);
		}
	}
}

void AAshenDungeonBuilder::ResetAliveEnemiesToPosts()
{
	for (TWeakObjectPtr<AAshenEnemyCharacter>& EnemyPtr : SpawnedEnemies)
	{
		if (AAshenEnemyCharacter* Enemy = EnemyPtr.Get())
		{
			if (!Enemy->IsDefeated())
			{
				Enemy->RespawnForNewDuel();
			}
		}
	}
}

FTransform AAshenDungeonBuilder::GetShrinePlayerSpawnTransform() const
{
	if (ActiveLayout.Rooms.IsValidIndex(ActiveLayout.ShrineRoomIndex))
	{
		const FTransform& ShrineRoomXform = ActiveLayout.Rooms[ActiveLayout.ShrineRoomIndex].WorldTransform;
		// Spawn slightly North of the Shrine pedestal facing straight into the dungeon (+X)
		const FVector SpawnLoc = ShrineRoomXform.TransformPosition(FVector(70.f, 0.f, 98.f));
		return FTransform(ShrineRoomXform.GetRotation(), SpawnLoc, FVector::OneVector);
	}
	return FTransform(FRotator::ZeroRotator, FVector(70.f, 0.f, 98.f));
}

FString AAshenDungeonBuilder::GetRoomLabelAtLocation(const FVector& WorldLocation) const
{
	for (const FAshenPlacedRoomNode& Node : ActiveLayout.Rooms)
	{
		if (Node.WorldBounds.IsInsideOrOn(WorldLocation))
		{
			return Node.RoomLabel;
		}
	}
	return TEXT("ASHEN CORRIDOR");
}

int32 AAshenDungeonBuilder::GetAliveEnemyCount() const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<AAshenEnemyCharacter>& EnemyPtr : SpawnedEnemies)
	{
		if (const AAshenEnemyCharacter* Enemy = EnemyPtr.Get())
		{
			if (!Enemy->IsDefeated())
			{
				Count++;
			}
		}
	}
	return Count;
}

FTransform AAshenDungeonBuilder::GetRoomTransformByArchetype(EAshenRoomArchetype Archetype) const
{
	for (const FAshenPlacedRoomNode& Node : ActiveLayout.Rooms)
	{
		if (Node.Archetype == Archetype)
		{
			return Node.WorldTransform;
		}
	}
	return FTransform::Identity;
}
