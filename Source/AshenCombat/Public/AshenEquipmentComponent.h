// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AshenEquipmentComponent.generated.h"

class UCustomizableObject;
class UCustomizableObjectInstance;
class UCustomizableSkeletalComponent;
class USkeletalMesh;
class USkeletalMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EAshenChestGear : uint8
{
	None           UMETA(DisplayName = "Bare Torso"),
	MeshyGambeson  UMETA(DisplayName = "Meshy Quilted Gambeson"),
	GothicPlate    UMETA(DisplayName = "Fluted Gothic Plate")
};

USTRUCT(BlueprintType)
struct ASHENCOMBAT_API FAshenEquipmentLoadout
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Equipment")
	EAshenChestGear Chest = EAshenChestGear::MeshyGambeson;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Equipment")
	bool bPants = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Equipment")
	bool bBoots = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Equipment")
	bool bGloves = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Equipment")
	bool bBelt = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Equipment")
	bool bShoulders = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Equipment")
	bool bCloak = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Equipment")
	bool bHipScabbard = true;

	/** Optional data-driven DT_AshenGear / Mutable option overrides (NAME_None falls back to the slot's default row). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Equipment|Rows")
	FName ChestOption = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Equipment|Rows")
	FName LegsOption = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Equipment|Rows")
	FName FeetOption = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Equipment|Rows")
	FName HandsOption = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Equipment|Rows")
	FName WaistOption = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Equipment|Rows")
	FName HelmOption = NAME_None;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FAshenEquipmentChangedEvent, const FAshenEquipmentLoadout& /*NewLoadout*/);

/**
 * Shared Modular RPG Equipment Component (Player & Rival Climbers).
 * Drives UE 5.9 Mutable (CO_Ashen_Hero_Base -> UCustomizableObjectInstance) for
 * 1-draw-call merged armor + hidden-skin culling + conditional tuck, pairs a
 * dedicated Chaos Cloth Cloak component, and manages the physical Forma Hip Scabbard
 * with damped 2nd-order pendulum sway + sheathed sword state.
 */
UCLASS(ClassGroup = (Ashen), meta = (BlueprintSpawnableComponent))
class ASHENCOMBAT_API UAshenEquipmentComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAshenEquipmentComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Initializes equipment visuals bound to the owning character's canonical MetaHuman body mesh (and optional Split-Rig Arms1P / Body1P meshes). */
	void InitializeForBodyMesh(USkeletalMeshComponent* InBodyMesh, const FAshenEquipmentLoadout& InitialLoadout, USkeletalMeshComponent* InArms1PMesh = nullptr, USkeletalMeshComponent* InBody1PMesh = nullptr);

	/** Detaches Mutable CustomizableSkeletalComponents and hides/clears all human armor/scabbard attachments (used when switching an enemy to a non-MetaHuman monster mesh). */
	void TeardownEquipment();

	/** Registers (or updates) an optional camera-attached Split-Rig Arms1P mesh to mirror Chest/Hands/Shoulders from the shared Mutable instance. */
	void RegisterFirstPersonArmsMesh(USkeletalMeshComponent* InArms1PMesh);

	/** Registers (or updates) an optional local-owner-only Split-Rig Body1P mesh to mirror clipped Chest/Legs/Feet/Waist from the shared Mutable instance. */
	void RegisterFirstPersonBodyMesh(USkeletalMeshComponent* InBody1PMesh);

	/** Syncs bOwnerNoSee on 3P fallback modular slots & cloak to match GetMesh() when toggling local 1P vs external view. */
	void SetBodyFallbackOwnerNoSee(bool bInOwnerNoSee);

	/** Applies a complete granular equipment loadout (updates Mutable instance + Chaos Cloth Cloak + Scabbard). */
	UFUNCTION(BlueprintCallable, Category = "Ashen|Equipment")
	void ApplyLoadout(const FAshenEquipmentLoadout& NewLoadout);

	/** Cycles Chest slot live for A/B comparison: MeshyGambeson -> ROGScoutTunic -> None. */
	UFUNCTION(BlueprintCallable, Category = "Ashen|Equipment")
	EAshenChestGear CycleChestAB();

	/** Toggles full starter armor set ON/OFF (proving live skin culling & 1-draw-call merge). */
	UFUNCTION(BlueprintCallable, Category = "Ashen|Equipment")
	bool ToggleFullStarterSet();

	/** Sheathes or draws the main sword between hand socket and physical Forma Hip Scabbard. */
	UFUNCTION(BlueprintCallable, Category = "Ashen|Equipment")
	void SetWeaponSheathed(bool bInSheathed);

	UFUNCTION(BlueprintCallable, Category = "Ashen|Equipment")
	bool ToggleWeaponSheathed();

	bool IsWeaponSheathed() const { return bWeaponSheathed; }
	const FAshenEquipmentLoadout& GetLoadout() const { return ActiveLoadout; }
	bool IsUsingMutableRuntime() const { return bMutableActive; }
	bool IsPostProcessAnimBPActive() const;
	bool DidMutableDropPostProcessAnimBP() const { return bMutableDroppedPostProcessAnimBP; }
	FString GetChestDisplayName() const;

	/** True if the active HelmOption row in DT_AshenGear marks bHideBaseHead (full-enclosed visor helm / ritual mask). */
	bool ShouldHideBaseHead() const;

	/** True if the active chest row is metal plate (drives metallic hit SFX/sparks accurately). */
	bool HasMetalArmorEquipped() const;

	/** True if the active helm row is metal (plate visor, kettle helm, iron mask). */
	bool HasMetalHelmEquipped() const;

	/** Returns normalized shoulder/chest bulk [0..1] for UAshenAnimInstance Weapon Clearance Control. */
	float GetShoulderClearanceBulk() const;

	/** Returns current pendulum sway angles (deg) on the physical hip scabbard for tests/QA. */
	FVector2D GetScabbardSwayAngles() const { return FVector2D(ScabbardSwayPitch, ScabbardSwayRoll); }

	UStaticMeshComponent* GetHipScabbardComp() const { return HipScabbardComp; }
	UStaticMeshComponent* GetSheathedSwordComp() const { return SheathedSwordComp; }
	USkeletalMeshComponent* GetCloakMeshComp() const { return CloakMeshComp; }
	USkeletalMeshComponent* GetArms1PMeshComp() const { return Arms1PMeshRef.Get(); }
	UCustomizableSkeletalComponent* GetMutableArms1PComp() const { return MutableArms1PComp; }
	USkeletalMeshComponent* GetBody1PMeshComp() const { return Body1PMeshRef.Get(); }
	UCustomizableSkeletalComponent* GetMutableBody1PComp() const { return MutableBody1PComp; }
	UCustomizableObjectInstance* GetMutableInstance() const { return MutableInstance; }

	/** Broadcast whenever armor slots or sheathe state change. */
	FAshenEquipmentChangedEvent OnEquipmentChanged;

protected:
	bool TrySetupMutable();
	void RefreshMutableInstance();
	void RefreshFallbackModularSlots();
	void RefreshCloakAndScabbard();
	void EnsurePostProcessAnimBP(USkeletalMeshComponent* TargetMesh, bool bRecordDroppedOnBody = true);
	void SetupArms1PMutableBinding();
	void TeardownArms1PBindings();
	void RefreshArms1PFallbackSlots();
	void SetupBody1PMutableBinding();
	void TeardownBody1PBindings();
	void RefreshBody1PFallbackSlots();
	USkeletalMesh* ResolveGearRowMesh(const FName RowName);
	FName ResolveDefaultGearRowForGroup(const FString& GroupName, const FName FallbackRow);
	FName ResolveActiveChestRow() const;
	FName ResolveSlotRow(const FString& GroupName, const FName ExplicitOption, bool bEnabled, const FName FallbackRow);
	void ApplyFallbackModularSlot(TObjectPtr<USkeletalMeshComponent>& SlotComp, const FName CompName, USkeletalMeshComponent* LeaderMesh, const FName RowName, bool bEnable);
	void UpdateScabbardPendulum(float DeltaTime);
	USkeletalMeshComponent* EnsureFallbackSlot(TObjectPtr<USkeletalMeshComponent>& SlotComp, const FName CompName, USkeletalMeshComponent* TargetLeaderMesh = nullptr);

	UPROPERTY(Transient)
	TWeakObjectPtr<USkeletalMeshComponent> BodyMeshRef;

	UPROPERTY(Transient)
	TWeakObjectPtr<USkeletalMeshComponent> Arms1PMeshRef;

	UPROPERTY(Transient)
	TWeakObjectPtr<USkeletalMeshComponent> Body1PMeshRef;

	UPROPERTY(Transient)
	TWeakObjectPtr<USkeletalMesh> LastObservedBodyMesh;

	UPROPERTY(Transient)
	TWeakObjectPtr<USkeletalMesh> LastObservedArms1PMesh;

	UPROPERTY(Transient)
	TWeakObjectPtr<USkeletalMesh> LastObservedBody1PMesh;

	UPROPERTY(Transient)
	TObjectPtr<UClass> BasePostProcessAnimBP;

	bool bMutableDroppedPostProcessAnimBP = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ashen|Equipment")
	FAshenEquipmentLoadout ActiveLoadout;

	/** Preserved loadout when toggling full set off/on via [K]. */
	EAshenChestGear SavedChestBeforeStrip = EAshenChestGear::MeshyGambeson;
	FAshenEquipmentLoadout SavedLoadoutBeforeStrip;
	bool bHasSavedLoadoutBeforeStrip = false;

	bool bInitialized = false;
	bool bMutableActive = false;
	bool bWeaponSheathed = false;

	// --- UE 5.9 Mutable Runtime Objects ---
	UPROPERTY(Transient)
	TObjectPtr<UCustomizableObject> MutableObjectAsset;

	UPROPERTY(Transient)
	TObjectPtr<UCustomizableObjectInstance> MutableInstance;

	UPROPERTY(Transient)
	TObjectPtr<UCustomizableSkeletalComponent> MutableSkeletalComp;

	UPROPERTY(Transient)
	TObjectPtr<UCustomizableSkeletalComponent> MutableArms1PComp;

	UPROPERTY(Transient)
	TObjectPtr<UCustomizableSkeletalComponent> MutableBody1PComp;

	// --- Dedicated Chaos Cloth Cloak (synced via LeaderPose, simulates Chaos Cloth freely) ---
	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> CloakMeshComp;

	// --- Fallback Modular LeaderPose Slots (active if Mutable CO isn't compiled or under -NullRHI) ---
	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> FallbackChestComp;

	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> FallbackPantsComp;

	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> FallbackBootsComp;

	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> FallbackGlovesComp;

	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> FallbackBeltComp;

	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> FallbackShouldersComp;

	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> FallbackHelmComp;

	// --- Fallback Modular LeaderPose Slots for Split-Rig Arms1P (active under -NullRHI / uncompiled CO) ---
	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> FallbackArms1PChestComp;

	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> FallbackArms1PGlovesComp;

	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> FallbackArms1PShouldersComp;

	// --- Fallback Modular LeaderPose Slots for Split-Rig Body1P (active under -NullRHI / uncompiled CO) ---
	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> FallbackBody1PChestComp;

	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> FallbackBody1PPantsComp;

	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> FallbackBody1PBootsComp;

	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> FallbackBody1PBeltComp;

	UPROPERTY(Transient)
	TObjectPtr<class UDataTable> GearDataTable;

	// --- Physical Forma Hip Scabbard + Sheathed Sword ---
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> HipScabbardComp;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> SheathedSwordComp;

	// 2nd-order damped pendulum state for physical hip scabbard sway
	FVector PrevOwnerVelocity = FVector::ZeroVector;
	float PrevOwnerYaw = 0.f;
	float ScabbardSwayPitch = 0.f;
	float ScabbardSwayPitchVel = 0.f;
	float ScabbardSwayRoll = 0.f;
	float ScabbardSwayRollVel = 0.f;
	float ScabbardStridePhase = 0.f;

	static const FRotator BaseHipScabbardRot;
	static const FVector BaseHipScabbardLoc;
};
