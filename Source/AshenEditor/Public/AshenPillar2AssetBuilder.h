// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "AshenPillar2AssetBuilder.generated.h"

/**
 * Deterministic Stage 2 Pillar 2 Editor Asset Builder:
 * Builds compiled UE 5.8 Niagara VFX Systems (/Game/Art/VFX/NS_Ashen_*)
 * and UE 5.8 MetaSound Sources (/Game/Audio/MetaSounds/MS_Ashen_*)
 * cleanly from headless Editor Python with zero manual clicking.
 */
UCLASS()
class ASHENEDITOR_API UAshenPillar2AssetBuilder : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Builds all 3 custom particle materials + 6 compiled Niagara VFX systems in /Game/Art/VFX/. */
	UFUNCTION(BlueprintCallable, Category = "AshenEditor|Pillar2")
	static bool BuildAllNiagaraVFX();

	/** Builds all 13 UE 5.8 MetaSound Source assets in /Game/Audio/MetaSounds/ from /Game/Audio/Combat/ WAVs. */
	UFUNCTION(BlueprintCallable, Category = "AshenEditor|Pillar2")
	static bool BuildAllMetaSounds();

	/** Logs all RapidIterationParameters on our 3 template-backed Niagara systems for exact tuning. */
	UFUNCTION(BlueprintCallable, Category = "AshenEditor|Pillar2")
	static void DumpNiagaraParams();

	/** Deterministically poses a SkeletalMeshComponent at an exact AnimSequence timestamp for headless DX12 QA captures. */
	UFUNCTION(BlueprintCallable, Category = "AshenEditor|QA")
	static void PoseSkeletalMeshAtTime(USkeletalMeshComponent* SkelComp, UAnimSequence* AnimSeq, float TimeSeconds);

	/** Generates and assigns valid UPhysicsAssets for all 3 Floor 1 native monsters (ragdoll & knockdown ready). */
	UFUNCTION(BlueprintCallable, Category = "AshenEditor|Pillar3")
	static bool EnsureMonsterPhysicsAssets();

	/** Synchronously flushes UE 5.8 async StaticMesh, SkeletalMesh, Texture, and Shader compilation + render commands before headless capture. */
	UFUNCTION(BlueprintCallable, Category = "AshenEditor|QA")
	static void FlushAllAssetCompilation();

	/** Starts a looping AnimSequence in SingleNode mode on a SkeletalMeshComponent for headless DX12 video capture. */
	UFUNCTION(BlueprintCallable, Category = "AshenEditor|QA")
	static void StartSkeletalAnimLoop(USkeletalMeshComponent* SkelComp, UAnimSequence* AnimSeq, float StartTimeSeconds = 0.0f);

	/** Advances world shader time, flickering torches, Niagara VFX, and skeletal animations by DeltaSeconds for live headless DX12 video capture. */
	UFUNCTION(BlueprintCallable, Category = "AshenEditor|QA")
	static void AdvanceWorldForVideoCapture(UWorld* World, float DeltaSeconds);

	/** Creates or updates a named socket on a SkeletalMesh (and its USkeleton) with exact local offset/rotation. */
	UFUNCTION(BlueprintCallable, Category = "AshenEditor|Rigging")
	static bool UpsertSkeletalMeshSocket(
		USkeletalMesh* Mesh,
		FName SocketName,
		FName BoneName,
		FVector RelativeLocation,
		FRotator RelativeRotation,
		FVector RelativeScale = FVector(1.f, 1.f, 1.f));

	/** Assigns a project-local USkeleton to a USkeletalMesh and rebuilds its socket map. */
	UFUNCTION(BlueprintCallable, Category = "AshenEditor|Rigging")
	static bool AssignSkeletalMeshSkeleton(USkeletalMesh* Mesh, USkeleton* NewSkeleton);

	/** Step C: Syncs Config/Equipment/GearCatalog.json into /Game/Data/DT_AshenGear (Single Source of Truth DataTable). */
	UFUNCTION(BlueprintCallable, Category = "AshenEditor|Step3")
	static bool SyncGearDataTableFromJson();

	/** Step 3: Builds & compiles /Game/Art/Gear/Mutable/CO_Ashen_Hero_Base dynamically from /Game/Data/DT_AshenGear. */
	UFUNCTION(BlueprintCallable, Category = "AshenEditor|Step3")
	static bool BuildHeroMutableObject();

	/** Step 3: Generates & binds a real Chaos Cloth UClothingAssetCommon (with shoulder-to-hem weight gradient & PA_Ashen_MetaHuman colliders) onto SKM_Gear_ROG_Cloak_John. */
	UFUNCTION(BlueprintCallable, Category = "AshenEditor|Step3")
	static bool AttachChaosClothToCloak();
};
