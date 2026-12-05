// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AshenDungeonTypes.h"

/**
 * Pure deterministic C++ Modular Room-Tile Stitcher solver (AshenWorld v1).
 * Takes a Seed and produces a non-overlapping, socket-aligned 3D room graph:
 * ShrineHub -> Corridors / CombatChambers / Descending Stairwell (+ optional Side Branch) -> BossVault.
 */
class ASHENWORLD_API FAshenDungeonLayoutGenerator
{
public:
	/** Returns canonical dimensions and doorway sockets for each Stage 1 greybox room archetype. */
	static FAshenRoomArchetypeSpec GetArchetypeSpec(EAshenRoomArchetype Archetype);

	/** Generates a deterministic, verified non-overlapping mini-dungeon layout from Seed. */
	static FAshenDungeonLayout GenerateLayout(int32 Seed);

	/** Computes the world-space AABB of a room placed at WorldTransform (shrunk by InsetCm for flush-seam overlap tests). */
	static FBox ComputeRoomWorldBounds(const FAshenRoomArchetypeSpec& Spec, const FTransform& WorldTransform, float InsetCm = 0.f);

	/** Returns the world position and world outward yaw of a specific doorway socket on a placed room. */
	static void GetSocketWorldTransform(const FAshenRoomArchetypeSpec& Spec, const FTransform& RoomTransform, int32 SocketIndex, FVector& OutWorldPos, float& OutWorldYaw);

private:
	static bool TryAttachRoom(
		FAshenDungeonLayout& Layout,
		int32 ParentRoomIdx,
		int32 ParentSocketIdx,
		EAshenRoomArchetype ChildArchetype,
		const FString& Label,
		bool bIsSideBranch,
		int32& OutNewRoomIdx);

	static bool TryConnectLoopBackEdge(
		FAshenDungeonLayout& Layout,
		int32 RoomAIdx,
		int32 RoomASockIdx,
		int32 RoomBIdx,
		FVector& OutSeamWorldPos,
		float& OutSeamWorldYaw);

	static void PopulateEncounterForRoom(FAshenPlacedRoomNode& Room, FRandomStream& Rng);
	static float SnapYaw90(float YawDeg);
};
