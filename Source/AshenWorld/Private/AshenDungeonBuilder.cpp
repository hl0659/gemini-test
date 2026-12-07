// Copyright Ashen Spire. All Rights Reserved.

#include "AshenDungeonBuilder.h"
#include "AshenAIController.h"
#include "AshenDungeonLayoutGenerator.h"
#include "AshenDungeonRoom.h"
#include "AshenEnemyCharacter.h"
#include "AshenShrineActor.h"
#include "Engine/World.h"

AAshenDungeonBuilder::AAshenDungeonBuilder()
{
	PrimaryActorTick.bCanEverTick = false;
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

		// Spawn room's encounter enemies
		if (Node.EncounterSpawns.Num() > 0)
		{
			int32 SpawnedInRoom = 0;
			for (int32 SpawnIdx = 0; SpawnIdx < Node.EncounterSpawns.Num(); ++SpawnIdx)
			{
				const FAshenEncounterSpawnSpec& EnemySpec = Node.EncounterSpawns[SpawnIdx];
				const FVector WorldPos = Node.WorldTransform.TransformPosition(EnemySpec.LocalOffset + FVector(0.f, 0.f, 96.f));
				const float WorldYaw = Node.WorldTransform.GetRotation().Rotator().Yaw + EnemySpec.LocalYaw;
				const FRotator WorldRot(0.f, WorldYaw, 0.f);

				FActorSpawnParameters EnemyParams;
				EnemyParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

				AAshenEnemyCharacter* Enemy = World->SpawnActor<AAshenEnemyCharacter>(AAshenEnemyCharacter::StaticClass(), WorldPos, WorldRot, EnemyParams);
				if (Enemy)
				{
					Enemy->SetAssignedRoomIndex(Node.RoomIndex);
					Enemy->ApplyEnemyRole(EnemySpec.Role, EnemySpec.DifficultyTier, true);
					if (AAshenAIController* EnemyAI = Cast<AAshenAIController>(Enemy->GetController()))
					{
						const uint32 MixedSeed = (static_cast<uint32>(Seed) * 2654435761u)
							^ (static_cast<uint32>(Node.RoomIndex) * 2246822519u)
							^ (static_cast<uint32>(SpawnIdx) * 3266489917u);
						EnemyAI->SetAISeed(static_cast<int32>(MixedSeed));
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
