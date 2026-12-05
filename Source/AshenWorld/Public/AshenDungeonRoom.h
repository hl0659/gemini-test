// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AshenDungeonTypes.h"
#include "AshenDungeonRoom.generated.h"

class UAudioComponent;
class UMaterialInterface;
class UNiagaraComponent;
class UNiagaraSystem;
class UPointLightComponent;
class USceneComponent;
class USoundBase;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * Modular Gothic Crypt Room Builder (AshenWorld Stage 2 Vertical Slice).
 * Combines airtight world-aligned PBR structural envelopes (zero UV stretching, clean Dynamic NavMesh)
 * with Nanite Gothic architectural modules (wall bays, clustered piers, pointed doorway archivolts,
 * ceiling vault ribs, carved gallery balustrades, forged sconces, standing braziers, physical
 * highland entrance portcullis facade, and storytelling vignettes).
 */
UCLASS()
class ASHENWORLD_API AAshenDungeonRoom : public AActor
{
	GENERATED_BODY()

public:
	AAshenDungeonRoom();

	/** Constructs the dressed room's structural envelope, Gothic architecture, stairs, lighting & vignettes. */
	void BuildFromLayoutNode(const FAshenPlacedRoomNode& InNode);

	const FAshenPlacedRoomNode& GetLayoutNode() const { return LayoutNode; }
	int32 GetRoomIndex() const { return LayoutNode.RoomIndex; }
	EAshenRoomArchetype GetArchetype() const { return LayoutNode.Archetype; }
	bool IsCleared() const { return bIsCleared; }
	void SetCleared(bool bInCleared) { bIsCleared = bInCleared; }
	int32 GetBuiltMeshCount() const { return BuiltMeshComponents.Num(); }

protected:
	UStaticMeshComponent* AddBoxBlock(
		const FName& Name,
		const FVector& LocalCenter,
		const FVector& SizeCm,
		UMaterialInterface* Material,
		const FRotator& LocalRot = FRotator::ZeroRotator,
		bool bEnableCollision = true);

	UStaticMeshComponent* AddMeshProp(
		const FName& Name,
		UStaticMesh* Mesh,
		const FVector& LocalPos,
		const FRotator& LocalRot = FRotator::ZeroRotator,
		const FVector& LocalScale = FVector::OneVector,
		bool bEnableCollision = false,
		UMaterialInterface* OverrideMat0 = nullptr,
		int32 OverrideSlot = 0);

	void BuildCardinalWall(
		EAshenCardinalWall Wall,
		const FAshenRoomArchetypeSpec& Spec,
		bool bHasDoorway,
		float DoorFloorZ,
		UMaterialInterface* WallMat,
		UMaterialInterface* TrimMat);

	void DressCardinalWallGothic(
		EAshenCardinalWall Wall,
		const FAshenRoomArchetypeSpec& Spec,
		bool bHasDoorway,
		float DoorFloorZ);

	void BuildStairwellGeometry(const FAshenRoomArchetypeSpec& Spec, UMaterialInterface* FloorMat, UMaterialInterface* TrimMat);
	void BuildVerticalAtriumGeometry(const FAshenRoomArchetypeSpec& Spec, UMaterialInterface* FloorMat, UMaterialInterface* TrimMat);
	void BuildRoomFeatures(const FAshenRoomArchetypeSpec& Spec, UMaterialInterface* TrimMat, UMaterialInterface* EmberMat);
	void BuildInjectableVignette(const FAshenRoomArchetypeSpec& Spec, UMaterialInterface* TrimMat, UMaterialInterface* EmberMat);
	void AddRoomLight(
		const FName& Name,
		const FVector& LocalPos,
		const FLinearColor& Color,
		float Intensity,
		float Radius,
		bool bCastShadows = false);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dungeon")
	TObjectPtr<USceneComponent> RoomRoot;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> BuiltMeshComponents;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UPointLightComponent>> BuiltLights;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UNiagaraComponent>> BuiltNiagaraComponents;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UAudioComponent>> BuiltAudioComponents;

	UPROPERTY()
	TObjectPtr<UStaticMesh> CubeMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> GothicWallBayMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> GothicPillarMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> GothicGateArchMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> GothicBrazierMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> GothicPewMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> CryptDoorArchMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> CryptVaultRibMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> CryptBalustradeMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> CryptWallSconceMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> CryptCampBedrollMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> CryptMonolithShardMesh;

	UPROPERTY()
	TObjectPtr<UNiagaraSystem> BrazierFireVFX;

	UPROPERTY()
	TObjectPtr<UNiagaraSystem> TorchFlameVFX;

	UPROPERTY()
	TObjectPtr<USoundBase> BrazierFireLoopSFX;

	FAshenPlacedRoomNode LayoutNode;
	bool bIsCleared = false;
};
