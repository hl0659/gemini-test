// Copyright Ashen Spire. All Rights Reserved.

#include "AshenDungeonLayoutGenerator.h"

float FAshenDungeonLayoutGenerator::SnapYaw90(float YawDeg)
{
	float Snapped = FMath::RoundToFloat(YawDeg / 90.f) * 90.f;
	Snapped = FMath::Fmod(Snapped, 360.f);
	if (Snapped < 0.f)
	{
		Snapped += 360.f;
	}
	return Snapped;
}

FAshenRoomArchetypeSpec FAshenDungeonLayoutGenerator::GetArchetypeSpec(EAshenRoomArchetype Archetype)
{
	FAshenRoomArchetypeSpec Spec;
	Spec.Archetype = Archetype;
	Spec.DoorWidth = 280.f;
	Spec.DoorHeight = 320.f;
	Spec.MinFloorZ = 0.f;

	switch (Archetype)
	{
	case EAshenRoomArchetype::ShrineHub:
		Spec.Dimensions = FVector(900.f, 900.f, 440.f);
		Spec.Sockets = {
			{ EAshenCardinalWall::North, FVector(450.f, 0.f, 0.f), 0.f }
		};
		break;

	case EAshenRoomArchetype::Corridor:
		Spec.Dimensions = FVector(900.f, 460.f, 380.f);
		Spec.Sockets = {
			{ EAshenCardinalWall::South, FVector(-450.f,    0.f, 0.f), 180.f },
			{ EAshenCardinalWall::North, FVector( 450.f,    0.f, 0.f),   0.f },
			{ EAshenCardinalWall::East,  FVector(   0.f,  230.f, 0.f),  90.f },
			{ EAshenCardinalWall::West,  FVector(   0.f, -230.f, 0.f), 270.f }
		};
		break;

	case EAshenRoomArchetype::ShortcutCorridor:
		// Matches Stairwell X-length (1000 cm) so lower Jaquays loop back-edges close to exact 0.0 cm seams!
		Spec.Dimensions = FVector(1000.f, 460.f, 380.f);
		Spec.Sockets = {
			{ EAshenCardinalWall::South, FVector(-500.f, 0.f, 0.f), 180.f },
			{ EAshenCardinalWall::North, FVector( 500.f, 0.f, 0.f),   0.f }
		};
		break;

	case EAshenRoomArchetype::Stairwell:
		Spec.Dimensions = FVector(1000.f, 480.f, 420.f);
		Spec.MinFloorZ = -200.f;
		// Socket 0 = South Upper Entry (Z=0), Socket 1 = North Lower Exit (Z=-200)
		Spec.Sockets = {
			{ EAshenCardinalWall::South, FVector(-500.f, 0.f,    0.f), 180.f },
			{ EAshenCardinalWall::North, FVector( 500.f, 0.f, -200.f),   0.f }
		};
		break;

	case EAshenRoomArchetype::VerticalAtrium:
		// 2-Story Release Hall: Upper South/Side Gallery (Z=0) overlooking soaring Lower Cistern (Z=-200)
		Spec.Dimensions = FVector(1200.f, 1200.f, 560.f);
		Spec.MinFloorZ = -200.f;
		Spec.Sockets = {
			{ EAshenCardinalWall::South, FVector(-600.f,    0.f,    0.f), 180.f }, // Upper Entry from Entry Hallway
			{ EAshenCardinalWall::North, FVector( 600.f,    0.f, -200.f),   0.f }, // Lower Exit to Shortcut Passage
			{ EAshenCardinalWall::East,  FVector(   0.f,  600.f,    0.f),  90.f }, // Upper East Wing
			{ EAshenCardinalWall::West,  FVector(   0.f, -600.f,    0.f), 270.f }  // Upper West Wing
		};
		break;

	case EAshenRoomArchetype::CombatChamber:
		Spec.Dimensions = FVector(1200.f, 1200.f, 480.f);
		Spec.Sockets = {
			{ EAshenCardinalWall::South, FVector(-600.f,    0.f, 0.f), 180.f },
			{ EAshenCardinalWall::North, FVector( 600.f,    0.f, 0.f),   0.f },
			{ EAshenCardinalWall::East,  FVector(   0.f,  600.f, 0.f),  90.f },
			{ EAshenCardinalWall::West,  FVector(   0.f, -600.f, 0.f), 270.f }
		};
		break;

	case EAshenRoomArchetype::BossVault:
		Spec.Dimensions = FVector(1500.f, 1500.f, 560.f);
		Spec.Sockets = {
			{ EAshenCardinalWall::South, FVector(-750.f, 0.f, 0.f), 180.f }
		};
		break;
	}

	return Spec;
}

FBox FAshenDungeonLayoutGenerator::ComputeRoomWorldBounds(const FAshenRoomArchetypeSpec& Spec, const FTransform& WorldTransform, float InsetCm)
{
	const float HX = FMath::Max(10.f, Spec.Dimensions.X * 0.5f - InsetCm);
	const float HY = FMath::Max(10.f, Spec.Dimensions.Y * 0.5f - InsetCm);
	const float MinZ = Spec.MinFloorZ - 20.f;
	const float MaxZ = Spec.Dimensions.Z + 20.f;

	const FVector LocalCorners[8] = {
		FVector(-HX, -HY, MinZ), FVector( HX, -HY, MinZ),
		FVector(-HX,  HY, MinZ), FVector( HX,  HY, MinZ),
		FVector(-HX, -HY, MaxZ), FVector( HX, -HY, MaxZ),
		FVector(-HX,  HY, MaxZ), FVector( HX,  HY, MaxZ)
	};

	FBox Box(ForceInit);
	for (const FVector& C : LocalCorners)
	{
		Box += WorldTransform.TransformPosition(C);
	}
	return Box;
}

void FAshenDungeonLayoutGenerator::GetSocketWorldTransform(
	const FAshenRoomArchetypeSpec& Spec,
	const FTransform& RoomTransform,
	int32 SocketIndex,
	FVector& OutWorldPos,
	float& OutWorldYaw)
{
	if (!Spec.Sockets.IsValidIndex(SocketIndex))
	{
		OutWorldPos = RoomTransform.GetLocation();
		OutWorldYaw = SnapYaw90(RoomTransform.GetRotation().Rotator().Yaw);
		return;
	}

	const FAshenDoorSocketDef& Sock = Spec.Sockets[SocketIndex];
	OutWorldPos = RoomTransform.TransformPosition(Sock.LocalPosition);
	OutWorldYaw = SnapYaw90(RoomTransform.GetRotation().Rotator().Yaw + Sock.LocalOutwardYaw);
}

bool FAshenDungeonLayoutGenerator::TryAttachRoom(
	FAshenDungeonLayout& Layout,
	int32 ParentRoomIdx,
	int32 ParentSocketIdx,
	EAshenRoomArchetype ChildArchetype,
	const FString& Label,
	bool bIsSideBranch,
	int32& OutNewRoomIdx)
{
	OutNewRoomIdx = INDEX_NONE;
	if (!Layout.Rooms.IsValidIndex(ParentRoomIdx))
	{
		return false;
	}

	FAshenPlacedRoomNode& Parent = Layout.Rooms[ParentRoomIdx];
	if (Parent.ConnectedSocketIndices.Contains(ParentSocketIdx))
	{
		return false;
	}

	const FAshenRoomArchetypeSpec ParentSpec = GetArchetypeSpec(Parent.Archetype);
	if (!ParentSpec.Sockets.IsValidIndex(ParentSocketIdx))
	{
		return false;
	}

	const FAshenRoomArchetypeSpec ChildSpec = GetArchetypeSpec(ChildArchetype);
	if (ChildSpec.Sockets.Num() == 0)
	{
		return false;
	}

	FVector ParentSockWorldPos;
	float ParentSockWorldYaw = 0.f;
	GetSocketWorldTransform(ParentSpec, Parent.WorldTransform, ParentSocketIdx, ParentSockWorldPos, ParentSockWorldYaw);

	const float ChildYaw = SnapYaw90(ParentSockWorldYaw);
	const FQuat ChildRot = FRotator(0.f, ChildYaw, 0.f).Quaternion();
	const FVector ChildEntryOffsetWorld = ChildRot.RotateVector(ChildSpec.Sockets[0].LocalPosition);
	const FVector ChildOrigin = ParentSockWorldPos - ChildEntryOffsetWorld;
	const FTransform ChildTransform(ChildRot, ChildOrigin, FVector::OneVector);

	const FBox TestBox = ComputeRoomWorldBounds(ChildSpec, ChildTransform, 30.f);
	for (const FAshenPlacedRoomNode& Existing : Layout.Rooms)
	{
		const FAshenRoomArchetypeSpec ExistSpec = GetArchetypeSpec(Existing.Archetype);
		const FBox ExistBox = ComputeRoomWorldBounds(ExistSpec, Existing.WorldTransform, 30.f);
		if (TestBox.Intersect(ExistBox))
		{
			return false;
		}
	}

	FAshenPlacedRoomNode NewNode;
	NewNode.RoomIndex = Layout.Rooms.Num();
	NewNode.ParentRoomIndex = ParentRoomIdx;
	NewNode.DepthFromShrine = Parent.DepthFromShrine + 1;
	NewNode.bIsSideBranch = bIsSideBranch;
	NewNode.Archetype = ChildArchetype;
	NewNode.RoomLabel = Label;
	NewNode.WorldTransform = ChildTransform;
	NewNode.WorldBounds = ComputeRoomWorldBounds(ChildSpec, ChildTransform, 0.f);
	NewNode.ConnectedSocketIndices.Add(0);

	Parent.ConnectedSocketIndices.Add(ParentSocketIdx);
	OutNewRoomIdx = Layout.Rooms.Add(MoveTemp(NewNode));
	return true;
}

bool FAshenDungeonLayoutGenerator::TryConnectLoopBackEdge(
	FAshenDungeonLayout& Layout,
	int32 RoomAIdx,
	int32 RoomASockIdx,
	int32 RoomBIdx,
	FVector& OutSeamWorldPos,
	float& OutSeamWorldYaw)
{
	if (!Layout.Rooms.IsValidIndex(RoomAIdx) || !Layout.Rooms.IsValidIndex(RoomBIdx))
	{
		return false;
	}

	FAshenPlacedRoomNode& RoomA = Layout.Rooms[RoomAIdx];
	FAshenPlacedRoomNode& RoomB = Layout.Rooms[RoomBIdx];
	const FAshenRoomArchetypeSpec SpecA = GetArchetypeSpec(RoomA.Archetype);
	const FAshenRoomArchetypeSpec SpecB = GetArchetypeSpec(RoomB.Archetype);

	if (!SpecA.Sockets.IsValidIndex(RoomASockIdx))
	{
		return false;
	}

	FVector PosA;
	float YawA = 0.f;
	GetSocketWorldTransform(SpecA, RoomA.WorldTransform, RoomASockIdx, PosA, YawA);

	for (int32 SockB = 0; SockB < SpecB.Sockets.Num(); ++SockB)
	{
		if (RoomB.ConnectedSocketIndices.Contains(SockB))
		{
			continue;
		}

		FVector PosB;
		float YawB = 0.f;
		GetSocketWorldTransform(SpecB, RoomB.WorldTransform, SockB, PosB, YawB);

		const float YawDiff = FMath::Abs(FMath::FindDeltaAngleDegrees(YawA, YawB));
		if (PosA.Equals(PosB, 10.f) && YawDiff >= 170.f)
		{
			RoomA.ConnectedSocketIndices.AddUnique(RoomASockIdx);
			RoomB.ConnectedSocketIndices.AddUnique(SockB);
			Layout.LoopBackEdgeCount++;
			OutSeamWorldPos = PosA;
			OutSeamWorldYaw = YawA; // Points from RoomA (ShortcutPassage) into RoomB (Deep/Unlock Side)!
			return true;
		}
	}

	return false;
}

void FAshenDungeonLayoutGenerator::PopulateEncounterForRoom(FAshenPlacedRoomNode& Room, FRandomStream& Rng)
{
	Room.EncounterSpawns.Reset();
	Room.RoomClearShardBonus = 0;

	if (Room.bIsQuietBreathRoom)
	{
		// Deliberate zero-enemy Breath chamber (storytelling vignette + Shortcut Gate relief!)
		return;
	}

	const int32 Tier = FMath::Max(0, Room.DepthFromShrine - 1);

	switch (Room.Archetype)
	{
	case EAshenRoomArchetype::ShrineHub:
	case EAshenRoomArchetype::ShortcutCorridor:
		break;

	case EAshenRoomArchetype::Corridor:
		if (Room.DepthFromShrine <= 2)
		{
			// Opening hallway goblin scout pack (pure Floor 1 Goblin slice; legacy Ash Hound held until A4)
			Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector( 120.f, -90.f, 0.f), 170.f, 0 });
			Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector( 220.f,  90.f, 0.f), 190.f, 0 });
			Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector( 310.f,   0.f, 0.f), 180.f, 0 });
			Room.RoomClearShardBonus = 30;
		}
		// Deeper approach corridors (e.g., Vault Approach) stay eerily empty for atmospheric tension!
		break;

	case EAshenRoomArchetype::VerticalAtrium:
		// Lower cistern nocturnal goblin patrol visible from the Upper Gallery (Z=-200)
		Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector(  90.f, -240.f, -200.f), 165.f, 0 });
		Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector( 160.f,  -70.f, -200.f), 175.f, 0 });
		Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector( 160.f,   90.f, -200.f), 185.f, 0 });
		Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector(  90.f,  240.f, -200.f), 195.f, 0 });
		Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector( 290.f,    0.f, -200.f), 180.f, 0 });
		Room.RoomClearShardBonus = 50;
		break;

	case EAshenRoomArchetype::Stairwell:
		// Lower stair landing goblin ambush pack
		Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector( 240.f, -110.f, -200.f), 170.f, 0 });
		Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector( 240.f,  110.f, -200.f), 190.f, 0 });
		Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector( 350.f,  -70.f, -200.f), 175.f, 0 });
		Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector( 350.f,   70.f, -200.f), 185.f, 0 });
		Room.RoomClearShardBonus = 45;
		break;

	case EAshenRoomArchetype::CombatChamber:
		if (Room.bIsSideBranch)
		{
			// Side alcove elite Highland Troll treasure guardian + goblin retinue (Hayden 2026-12-10)
			Room.EncounterSpawns.Add({ EAshenEnemyRole::HeavyBrute, FVector( 260.f,    0.f, 0.f), 180.f, 0, UAshenEnemyArchetype::HeavyBrutePath });
			Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin,     FVector(  90.f, -210.f, 0.f), 165.f, 0 });
			Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin,     FVector(  90.f,  210.f, 0.f), 195.f, 0 });
			Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin,     FVector( 160.f, -150.f, 0.f), 175.f, 0 });
			Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin,     FVector( 310.f,  170.f, 0.f), 190.f, 0, UAshenEnemyArchetype::GoblinShamanPath });
			Room.RoomClearShardBonus = 95;
		}
		else if (Room.InjectableVignette == EAshenRoomInjectable::RivalClimberAmbush)
		{
			// Nocturnal goblin ambush pack (pure Goblin A3.5 vertical slice)
			Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector(  90.f, -300.f, 0.f), 155.f, 0 });
			Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector( 130.f, -100.f, 0.f), 175.f, 0 });
			Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector( 130.f,  100.f, 0.f), 185.f, 0 });
			Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector(  90.f,  300.f, 0.f), 205.f, 0 });
			Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector( 280.f, -180.f, 0.f), 165.f, 0 });
			Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector( 310.f,    0.f, 0.f), 180.f, 0, UAshenEnemyArchetype::GoblinShamanPath });
			Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector( 280.f,  180.f, 0.f), 195.f, 0 });
			Room.RoomClearShardBonus = 65;
		}
		else if (Room.DepthFromShrine <= 3)
		{
			// Upper Guardhouse: 8-goblin nocturnal scout pack (Cleaver/Shiv mix, Director tokens + morale)
			Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector(  80.f, -340.f, 0.f), 155.f, 0 });
			Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector( 120.f, -120.f, 0.f), 170.f, 0 });
			Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector( 120.f,  120.f, 0.f), 190.f, 0 });
			Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector(  80.f,  340.f, 0.f), 205.f, 0 });
			Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector( 270.f, -300.f, 0.f), 165.f, 0 });
			Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector( 310.f, -100.f, 0.f), 175.f, 0 });
			Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector( 310.f,  100.f, 0.f), 185.f, 0, UAshenEnemyArchetype::GoblinShamanPath });
			Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector( 270.f,  300.f, 0.f), 195.f, 0 });
			Room.RoomClearShardBonus = 65;
		}
		else
		{
			// Deep Crypt Chamber: 12-goblin nocturnal horde encounter (A3.5 vertical slice!)
			Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector(  40.f, -380.f, 0.f), 150.f, 0 });
			Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector(  80.f, -140.f, 0.f), 170.f, 0 });
			Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector(  80.f,  140.f, 0.f), 190.f, 0 });
			Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector(  40.f,  380.f, 0.f), 210.f, 0 });
			Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector( 220.f, -340.f, 0.f), 160.f, 0 });
			Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector( 250.f, -110.f, 0.f), 175.f, 0 });
			Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector( 250.f,  110.f, 0.f), 185.f, 0 });
			Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector( 220.f,  340.f, 0.f), 200.f, 0 });
			Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector( 390.f, -300.f, 0.f), 165.f, 0 });
			Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector( 410.f, -100.f, 0.f), 178.f, 0, UAshenEnemyArchetype::GoblinShamanPath });
			Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector( 410.f,  100.f, 0.f), 182.f, 0, UAshenEnemyArchetype::GoblinShamanPath });
			Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin, FVector( 390.f,  300.f, 0.f), 195.f, 0 });
			Room.RoomClearShardBonus = 110;
		}
		break;

	case EAshenRoomArchetype::BossVault:
		// Boss Vault Highland Troll centerpiece + nocturnal Goblin warren retinue (Hayden 2026-12-10)
		Room.EncounterSpawns.Add({ EAshenEnemyRole::HeavyBrute, FVector( 220.f,    0.f, 0.f), 180.f, 1, UAshenEnemyArchetype::HeavyBrutePath });
		Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin,     FVector( -40.f, -340.f, 0.f), 150.f, 0 });
		Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin,     FVector(   0.f, -150.f, 0.f), 170.f, 0 });
		Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin,     FVector(   0.f,  150.f, 0.f), 190.f, 0 });
		Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin,     FVector( -40.f,  340.f, 0.f), 210.f, 0 });
		Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin,     FVector( 180.f, -310.f, 0.f), 160.f, 0 });
		Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin,     FVector( 180.f,  310.f, 0.f), 200.f, 0 });
		Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin,     FVector( 350.f, -180.f, 0.f), 175.f, 0, UAshenEnemyArchetype::GoblinShamanPath });
		Room.EncounterSpawns.Add({ EAshenEnemyRole::Goblin,     FVector( 350.f,  180.f, 0.f), 185.f, 0, UAshenEnemyArchetype::GoblinShamanPath });
		Room.RoomClearShardBonus = 175;
		break;
	}

	// Organic huddle-cluster scatter: break up rigid grid formations into natural 2-3 goblin huddles + varied facing angles
	// while staying strictly inside the room's safe interior (135 cm wall/pillar clearance) and preserving floor Z.
	if (Room.EncounterSpawns.Num() >= 3)
	{
		const FAshenRoomArchetypeSpec RoomSpec = GetArchetypeSpec(Room.Archetype);
		const float WallClearY = 135.f;
		const float SafeHalfY = FMath::Max(60.f, RoomSpec.Dimensions.Y * 0.5f - WallClearY);
		float MinX = FLT_MAX, MaxX = -FLT_MAX, MinY = FLT_MAX, MaxY = -FLT_MAX;
		for (const FAshenEncounterSpawnSpec& S : Room.EncounterSpawns)
		{
			MinX = FMath::Min(MinX, S.LocalOffset.X);
			MaxX = FMath::Max(MaxX, S.LocalOffset.X);
			MinY = FMath::Min(MinY, S.LocalOffset.Y);
			MaxY = FMath::Max(MaxY, S.LocalOffset.Y);
		}
		MinY = FMath::Clamp(MinY, -SafeHalfY, SafeHalfY);
		MaxY = FMath::Clamp(MaxY, -SafeHalfY, SafeHalfY);

		const int32 NumClusters = (Room.EncounterSpawns.Num() >= 8) ? 3 : 2;
		const bool bNarrowRoom = (SafeHalfY <= 115.f);
		TArray<FVector2D> ClusterCenters;
		ClusterCenters.Reserve(NumClusters);
		for (int32 c = 0; c < NumClusters; ++c)
		{
			const float T = (NumClusters > 1) ? (static_cast<float>(c) / static_cast<float>(NumClusters - 1)) : 0.5f;
			const float CX = FMath::Clamp(FMath::Lerp(MinX + 20.f, MaxX - 20.f, Rng.FRandRange(0.15f, 0.85f)), MinX, MaxX);
			const float CY = FMath::Clamp(FMath::Lerp(MinY, MaxY, FMath::Clamp(T + Rng.FRandRange(-0.18f, 0.18f), 0.10f, 0.90f)), -SafeHalfY, SafeHalfY);
			ClusterCenters.Add(FVector2D(CX, CY));
		}

		TArray<FVector2D> Placed;
		Placed.Reserve(Room.EncounterSpawns.Num());
		// Reserve fixed centerpiece positions for HeavyBrute trolls first so goblin huddles never overlap their 54 cm capsules.
		for (const FAshenEncounterSpawnSpec& S : Room.EncounterSpawns)
		{
			if (S.Role == EAshenEnemyRole::HeavyBrute)
			{
				Placed.Add(FVector2D(S.LocalOffset.X, FMath::Clamp(S.LocalOffset.Y, -SafeHalfY, SafeHalfY)));
			}
		}
		for (int32 i = 0; i < Room.EncounterSpawns.Num(); ++i)
		{
			FAshenEncounterSpawnSpec& Spec = Room.EncounterSpawns[i];
			if (Spec.Role == EAshenEnemyRole::HeavyBrute)
			{
				continue;
			}
			const bool bIsScout = (i == 0 && Room.EncounterSpawns.Num() >= 5);
			const FVector2D Hub = ClusterCenters[i % NumClusters];
			FVector2D BestPos(Spec.LocalOffset.X, FMath::Clamp(Spec.LocalOffset.Y, -SafeHalfY, SafeHalfY));
			bool bFound = false;

			for (int32 Attempt = 0; Attempt < 16; ++Attempt)
			{
				FVector2D Cand;
				if (bIsScout)
				{
					Cand = FVector2D(Rng.FRandRange(MinX, FMath::Lerp(MinX, MaxX, 0.45f)), Rng.FRandRange(MinY, MaxY));
				}
				else
				{
					const float Ang = Rng.FRandRange(0.f, UE_TWO_PI);
					const float Rad = bNarrowRoom ? Rng.FRandRange(45.f, 90.f) : Rng.FRandRange(65.f, 175.f);
					Cand = FVector2D(
						FMath::Clamp(Hub.X + FMath::Cos(Ang) * Rad, MinX, MaxX),
						FMath::Clamp(Hub.Y + FMath::Sin(Ang) * Rad, -SafeHalfY, SafeHalfY));
				}
				bool bClear = true;
				for (const FVector2D& Other : Placed)
				{
					if (FVector2D::DistSquared(Cand, Other) < FMath::Square(96.f))
					{
						bClear = false;
						break;
					}
				}
				if (bClear)
				{
					BestPos = Cand;
					bFound = true;
					break;
				}
			}
			Placed.Add(bFound ? BestPos : FVector2D(Spec.LocalOffset.X, FMath::Clamp(Spec.LocalOffset.Y, -SafeHalfY, SafeHalfY)));
			Spec.LocalOffset.X = Placed.Last().X;
			Spec.LocalOffset.Y = Placed.Last().Y;

			// Natural facing: huddled goblins mostly face inward toward their huddle mates (+/-35 deg); scouts look toward the room/doorway.
			if (bIsScout)
			{
				Spec.LocalYaw = FRotator::ClampAxis(180.f + Rng.FRandRange(-45.f, 45.f));
			}
			else
			{
				const FVector2D ToHub = Hub - Placed.Last();
				const float HubYaw = (ToHub.SizeSquared() > 100.f)
					? FMath::RadiansToDegrees(FMath::Atan2(ToHub.Y, ToHub.X))
					: Rng.FRandRange(0.f, 360.f);
				Spec.LocalYaw = FRotator::ClampAxis(HubYaw + Rng.FRandRange(-38.f, 38.f));
			}
		}
	}
}

FAshenDungeonLayout FAshenDungeonLayoutGenerator::GenerateLayout(int32 Seed)
{
	FAshenDungeonLayout Layout;
	Layout.Seed = Seed;
	FRandomStream Rng(Seed);

	// 0. CAMP ENTRANCE (Room 0 at World Origin)
	{
		const FAshenRoomArchetypeSpec CampSpec = GetArchetypeSpec(EAshenRoomArchetype::ShrineHub);
		FAshenPlacedRoomNode Camp;
		Camp.RoomIndex = 0;
		Camp.ParentRoomIndex = INDEX_NONE;
		Camp.DepthFromShrine = 0;
		Camp.Archetype = EAshenRoomArchetype::ShrineHub;
		Camp.RoomLabel = TEXT("CAMP ENTRANCE");
		Camp.WorldTransform = FTransform::Identity;
		Camp.WorldBounds = ComputeRoomWorldBounds(CampSpec, Camp.WorldTransform, 0.f);
		Layout.Rooms.Add(MoveTemp(Camp));
		Layout.ShrineRoomIndex = 0;
	}

	// 1. COMPRESSION: Entry Hallway straight North from Camp Entrance
	int32 EntryHallIdx = INDEX_NONE;
	TryAttachRoom(Layout, 0, 0, EAshenRoomArchetype::Corridor, TEXT("ENTRY HALLWAY"), false, EntryHallIdx);

	// 2. RELEASE (2-Story Verticality + Cross-Level Sightline): Sunken Atrium
	int32 AtriumIdx = INDEX_NONE;
	if (EntryHallIdx != INDEX_NONE)
	{
		TryAttachRoom(Layout, EntryHallIdx, 1, EAshenRoomArchetype::VerticalAtrium, TEXT("SUNKEN ATRIUM"), false, AtriumIdx);
	}

	// Seed-driven East (+Y, Socket 2) vs. West (-Y, Socket 3) Jaquays 3D Loop mirroring!
	const bool bLoopEast = (Rng.FRand() < 0.5f);
	const int32 AtriumUpperWingSock = bLoopEast ? 2 : 3;
	const int32 GuardhouseNorthSock = bLoopEast ? 3 : 2; // World +X outward socket on rotated Upper Guardhouse
	const int32 DeepCryptInwardSock = bLoopEast ? 3 : 2; // World inward toward Y=0 from Deep Crypt Chamber

	// 3. UPPER WING: Upper Guardhouse (Z=0) -> Descending Stairwell (Z: 0 -> -200) -> Deep Crypt Chamber (Z=-200) -> Quiet Cistern (Breath + Loop Hub!)
	int32 UpperGuardhouseIdx = INDEX_NONE;
	int32 StairwellIdx = INDEX_NONE;
	int32 DeepCryptIdx = INDEX_NONE;
	int32 QuietCisternIdx = INDEX_NONE;
	int32 ShortcutPassageIdx = INDEX_NONE;

	if (AtriumIdx != INDEX_NONE)
	{
		TryAttachRoom(Layout, AtriumIdx, AtriumUpperWingSock, EAshenRoomArchetype::CombatChamber, TEXT("UPPER GUARDHOUSE"), false, UpperGuardhouseIdx);
	}
	if (UpperGuardhouseIdx != INDEX_NONE)
	{
		// Deterministic Remnant-2-style Injectable Vignette inside Upper Guardhouse
		Layout.Rooms[UpperGuardhouseIdx].InjectableVignette = (Rng.FRand() < 0.5f)
			? EAshenRoomInjectable::FallenClimberCamp
			: EAshenRoomInjectable::RivalClimberAmbush;

		TryAttachRoom(Layout, UpperGuardhouseIdx, GuardhouseNorthSock, EAshenRoomArchetype::Stairwell, TEXT("DESCENDING STAIRWELL"), false, StairwellIdx);
	}
	if (StairwellIdx != INDEX_NONE)
	{
		TryAttachRoom(Layout, StairwellIdx, 1, EAshenRoomArchetype::CombatChamber, TEXT("DEEP CRYPT CHAMBER"), false, DeepCryptIdx);
	}
	if (DeepCryptIdx != INDEX_NONE)
	{
		Layout.Rooms[DeepCryptIdx].InjectableVignette = EAshenRoomInjectable::AncientCrucibleRelic;
		TryAttachRoom(Layout, DeepCryptIdx, DeepCryptInwardSock, EAshenRoomArchetype::CombatChamber, TEXT("QUIET CISTERN"), false, QuietCisternIdx);
	}
	if (QuietCisternIdx != INDEX_NONE)
	{
		// Pacing Breath Room: zero enemies, glowing cistern pool vignette + One-Way Shortcut Gate back to Sunken Atrium!
		Layout.Rooms[QuietCisternIdx].bIsQuietBreathRoom = true;
		Layout.Rooms[QuietCisternIdx].InjectableVignette = EAshenRoomInjectable::QuietBreathPool;
	}

	// 4. ALGORITHMIC JAQUAYS BACK-EDGE: Shortcut Passage connecting Sunken Atrium Lower North (Z=-200) <-> Quiet Cistern!
	if (AtriumIdx != INDEX_NONE && QuietCisternIdx != INDEX_NONE)
	{
		if (TryAttachRoom(Layout, AtriumIdx, 1, EAshenRoomArchetype::ShortcutCorridor, TEXT("SHORTCUT PASSAGE"), false, ShortcutPassageIdx))
		{
			FVector GatePos;
			float GateYaw = 0.f;
			if (TryConnectLoopBackEdge(Layout, ShortcutPassageIdx, 1, QuietCisternIdx, GatePos, GateYaw))
			{
				Layout.bHasShortcutGate = true;
				Layout.ShortcutGateTransform = FTransform(FRotator(0.f, GateYaw, 0.f), GatePos, FVector::OneVector);
			}
		}
	}

	// 5. CLIMAX WING: Seed-chosen Vault Approach + Boss Vault (branching off Quiet Cistern or Deep Crypt Chamber!)
	TArray<int32> BossParents;
	if (Rng.FRand() < 0.5f)
	{
		if (QuietCisternIdx != INDEX_NONE) { BossParents.Add(QuietCisternIdx); }
		if (DeepCryptIdx != INDEX_NONE)    { BossParents.Add(DeepCryptIdx); }
	}
	else
	{
		if (DeepCryptIdx != INDEX_NONE)    { BossParents.Add(DeepCryptIdx); }
		if (QuietCisternIdx != INDEX_NONE) { BossParents.Add(QuietCisternIdx); }
	}

	int32 VaultApproachIdx = INDEX_NONE;
	for (int32 ParentIdx : BossParents)
	{
		const FAshenRoomArchetypeSpec ParentSpec = GetArchetypeSpec(Layout.Rooms[ParentIdx].Archetype);
		TArray<int32> OpenSocks;
		for (int32 s = 1; s < ParentSpec.Sockets.Num(); ++s)
		{
			if (!Layout.Rooms[ParentIdx].ConnectedSocketIndices.Contains(s))
			{
				OpenSocks.Add(s);
			}
		}
		for (int32 i = OpenSocks.Num() - 1; i > 0; --i)
		{
			OpenSocks.Swap(i, Rng.RandRange(0, i));
		}
		for (int32 Sock : OpenSocks)
		{
			if (TryAttachRoom(Layout, ParentIdx, Sock, EAshenRoomArchetype::Corridor, TEXT("VAULT APPROACH"), false, VaultApproachIdx))
			{
				break;
			}
		}
		if (VaultApproachIdx != INDEX_NONE)
		{
			break;
		}
	}

	if (VaultApproachIdx != INDEX_NONE)
	{
		int32 BossIdx = INDEX_NONE;
		if (TryAttachRoom(Layout, VaultApproachIdx, 1, EAshenRoomArchetype::BossVault, TEXT("ASHEN BOSS VAULT"), false, BossIdx))
		{
			Layout.BossRoomIndex = BossIdx;
		}
	}

	// 6. OPTIONAL RISK/REWARD SIDE BRANCH: Brute Treasury Alcove off Upper Guardhouse (or Deep Crypt)
	const int32 SideCandidates[] = { UpperGuardhouseIdx, DeepCryptIdx };
	for (int32 SideParent : SideCandidates)
	{
		if (SideParent == INDEX_NONE) { continue; }
		const FAshenRoomArchetypeSpec Spec = GetArchetypeSpec(Layout.Rooms[SideParent].Archetype);
		bool bPlacedAlcove = false;
		for (int32 s = 1; s < Spec.Sockets.Num(); ++s)
		{
			if (!Layout.Rooms[SideParent].ConnectedSocketIndices.Contains(s))
			{
				int32 AlcoveIdx = INDEX_NONE;
				if (TryAttachRoom(Layout, SideParent, s, EAshenRoomArchetype::CombatChamber, TEXT("BRUTE TREASURY ALCOVE"), true, AlcoveIdx))
				{
					bPlacedAlcove = true;
					break;
				}
			}
		}
		if (bPlacedAlcove)
		{
			break;
		}
	}

	// 7. Populate room encounters & count active encounter rooms
	Layout.TotalEncounterRooms = 0;
	for (FAshenPlacedRoomNode& Room : Layout.Rooms)
	{
		PopulateEncounterForRoom(Room, Rng);
		if (Room.EncounterSpawns.Num() > 0)
		{
			Layout.TotalEncounterRooms++;
		}
	}

	Layout.bValid = (Layout.Rooms.Num() >= 8 && Layout.BossRoomIndex != INDEX_NONE && Layout.LoopBackEdgeCount >= 1);
	return Layout;
}
