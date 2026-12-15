// Copyright Ashen Spire. All Rights Reserved.

#include "AshenEquipmentComponent.h"
#include "AshenGearTypes.h"
#include "AshenHeadAnimInstance.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DataTable.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Character.h"
#include "MuCO/CustomizableObject.h"
#include "MuCO/CustomizableObjectInstance.h"
#include "MuCO/CustomizableSkeletalComponent.h"

namespace AshenEquipmentPaths
{
	static const TCHAR* MutableHeroCO  = TEXT("/Game/Art/Gear/Mutable/CO_Ashen_Hero_Base.CO_Ashen_Hero_Base");
	static const TCHAR* GearDataTable  = TEXT("/Game/Data/DT_AshenGear.DT_AshenGear");
	static const TCHAR* FormaScabbard  = TEXT("/Game/Art/Meshes/Weapons/SM_Gear_StarterScabbard_01.SM_Gear_StarterScabbard_01");
	static const TCHAR* FormaLongsword = TEXT("/Game/Art/Meshes/Weapons/SM_Weapon_KnightLongsword_01.SM_Weapon_KnightLongsword_01");
}

// Calibrated hang on SK_Ashen_MetaHuman's outer-left front hip socket (scabbard_hip_l holds neutral pose; pendulum adds live sway)
const FVector UAshenEquipmentComponent::BaseHipScabbardLoc(0.0f, 0.0f, 0.0f);
const FRotator UAshenEquipmentComponent::BaseHipScabbardRot(0.0f, 0.0f, 0.0f);

UAshenEquipmentComponent::UAshenEquipmentComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

void UAshenEquipmentComponent::BeginPlay()
{
	Super::BeginPlay();
	if (AActor* Owner = GetOwner())
	{
		PrevOwnerYaw = Owner->GetActorRotation().Yaw;
	}
}

void UAshenEquipmentComponent::InitializeForBodyMesh(USkeletalMeshComponent* InBodyMesh, const FAshenEquipmentLoadout& InitialLoadout, USkeletalMeshComponent* InArms1PMesh, USkeletalMeshComponent* InBody1PMesh)
{
	if (!InBodyMesh)
	{
		return;
	}

	BodyMeshRef = InBodyMesh;
	Arms1PMeshRef = InArms1PMesh;
	Body1PMeshRef = InBody1PMesh;
	LastObservedBodyMesh = InBodyMesh->GetSkeletalMeshAsset();
	LastObservedArms1PMesh = InArms1PMesh ? InArms1PMesh->GetSkeletalMeshAsset() : nullptr;
	LastObservedBody1PMesh = InBody1PMesh ? InBody1PMesh->GetSkeletalMeshAsset() : nullptr;
	BasePostProcessAnimBP = LastObservedBodyMesh.IsValid() ? LastObservedBodyMesh->GetPostProcessAnimBlueprint().Get() : nullptr;
	bMutableDroppedPostProcessAnimBP = false;
	ActiveLoadout = InitialLoadout;
	if (ActiveLoadout.Chest != EAshenChestGear::None)
	{
		SavedChestBeforeStrip = ActiveLoadout.Chest;
	}

	bInitialized = true;
	bMutableActive = TrySetupMutable();
	ApplyLoadout(ActiveLoadout);
}

void UAshenEquipmentComponent::RegisterFirstPersonArmsMesh(USkeletalMeshComponent* InArms1PMesh)
{
	if (Arms1PMeshRef.Get() != InArms1PMesh)
	{
		TeardownArms1PBindings();
	}
	Arms1PMeshRef = InArms1PMesh;
	LastObservedArms1PMesh = InArms1PMesh ? InArms1PMesh->GetSkeletalMeshAsset() : nullptr;
	if (!bInitialized || !InArms1PMesh)
	{
		return;
	}
	if (bMutableActive)
	{
		SetupArms1PMutableBinding();
		RefreshMutableInstance();
	}
	else
	{
		RefreshArms1PFallbackSlots();
	}
}

void UAshenEquipmentComponent::RegisterFirstPersonBodyMesh(USkeletalMeshComponent* InBody1PMesh)
{
	if (Body1PMeshRef.Get() != InBody1PMesh)
	{
		TeardownBody1PBindings();
	}
	Body1PMeshRef = InBody1PMesh;
	LastObservedBody1PMesh = InBody1PMesh ? InBody1PMesh->GetSkeletalMeshAsset() : nullptr;
	if (!bInitialized || !InBody1PMesh)
	{
		return;
	}
	// Body1P copies the leader's already-post-processed pose via SetLeaderPoseComponent(GetMesh()):
	// disable its own PostProcessAnimBP so twist bones are never applied twice.
	InBody1PMesh->SetDisablePostProcessBlueprint(true);
	if (bMutableActive)
	{
		SetupBody1PMutableBinding();
		RefreshMutableInstance();
	}
	else
	{
		RefreshBody1PFallbackSlots();
	}
}

void UAshenEquipmentComponent::SetBodyFallbackOwnerNoSee(bool bInOwnerNoSee)
{
	USkeletalMeshComponent* BodyFallbackSlots[] = {
		FallbackChestComp.Get(), FallbackPantsComp.Get(), FallbackBootsComp.Get(),
		FallbackGlovesComp.Get(), FallbackBeltComp.Get(), FallbackShouldersComp.Get(),
		FallbackHelmComp.Get(), CloakMeshComp.Get()
	};
	for (USkeletalMeshComponent* SlotComp : BodyFallbackSlots)
	{
		if (SlotComp)
		{
			SlotComp->SetOwnerNoSee(bInOwnerNoSee);
		}
	}
}

void UAshenEquipmentComponent::TeardownEquipment()
{
	if (MutableSkeletalComp)
	{
		MutableSkeletalComp->SetCustomizableObjectInstance(nullptr);
		MutableSkeletalComp->DetachFromComponent(FDetachmentTransformRules::KeepRelativeTransform);
		MutableSkeletalComp->DestroyComponent();
		MutableSkeletalComp = nullptr;
	}
	TeardownArms1PBindings();
	TeardownBody1PBindings();
	MutableInstance = nullptr;
	MutableObjectAsset = nullptr;
	BodyMeshRef.Reset();
	Arms1PMeshRef.Reset();
	Body1PMeshRef.Reset();
	LastObservedBodyMesh.Reset();
	LastObservedArms1PMesh.Reset();
	LastObservedBody1PMesh.Reset();
	bMutableActive = false;
	bInitialized = false;

	USkeletalMeshComponent* FallbackSlots[] = {
		FallbackChestComp.Get(), FallbackPantsComp.Get(), FallbackBootsComp.Get(),
		FallbackGlovesComp.Get(), FallbackBeltComp.Get(), FallbackShouldersComp.Get(),
		FallbackHelmComp.Get(), CloakMeshComp.Get()
	};
	for (USkeletalMeshComponent* SlotComp : FallbackSlots)
	{
		if (SlotComp)
		{
			SlotComp->SetLeaderPoseComponent(nullptr);
			SlotComp->SetSkeletalMeshAsset(nullptr);
			SlotComp->SetVisibility(false);
		}
	}
	if (HipScabbardComp)
	{
		HipScabbardComp->SetVisibility(false);
	}
	if (SheathedSwordComp)
	{
		SheathedSwordComp->SetVisibility(false);
	}
}

void UAshenEquipmentComponent::TeardownArms1PBindings()
{
	if (MutableArms1PComp)
	{
		MutableArms1PComp->SetCustomizableObjectInstance(nullptr);
		MutableArms1PComp->DetachFromComponent(FDetachmentTransformRules::KeepRelativeTransform);
		MutableArms1PComp->DestroyComponent();
		MutableArms1PComp = nullptr;
	}
	for (USkeletalMeshComponent* FallbackComp : { FallbackArms1PChestComp.Get(), FallbackArms1PGlovesComp.Get(), FallbackArms1PShouldersComp.Get() })
	{
		if (FallbackComp)
		{
			FallbackComp->SetVisibility(false);
		}
	}
}

void UAshenEquipmentComponent::SetupArms1PMutableBinding()
{
	USkeletalMeshComponent* ArmsMesh = Arms1PMeshRef.Get();
	AActor* Owner = GetOwner();
	if (!ArmsMesh || !Owner || !MutableInstance)
	{
		return;
	}
	if (!MutableArms1PComp)
	{
		const FName UniqueName = MakeUniqueObjectName(Owner, UCustomizableSkeletalComponent::StaticClass(), TEXT("AshenMutableArms1PComp"));
		MutableArms1PComp = NewObject<UCustomizableSkeletalComponent>(Owner, UniqueName);
		if (MutableArms1PComp)
		{
			MutableArms1PComp->SetupAttachment(ArmsMesh);
			MutableArms1PComp->SetComponentName(TEXT("Arms1P"));
			MutableArms1PComp->SetSkipSetReferenceSkeletalMesh(true);
			MutableArms1PComp->SetCustomizableObjectInstance(MutableInstance);
			MutableArms1PComp->RegisterComponent();
		}
	}
	else
	{
		if (MutableArms1PComp->GetAttachParent() != ArmsMesh)
		{
			MutableArms1PComp->AttachToComponent(ArmsMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		}
		MutableArms1PComp->SetComponentName(TEXT("Arms1P"));
		MutableArms1PComp->SetCustomizableObjectInstance(MutableInstance);
	}
}

void UAshenEquipmentComponent::TeardownBody1PBindings()
{
	if (MutableBody1PComp)
	{
		MutableBody1PComp->SetCustomizableObjectInstance(nullptr);
		MutableBody1PComp->DetachFromComponent(FDetachmentTransformRules::KeepRelativeTransform);
		MutableBody1PComp->DestroyComponent();
		MutableBody1PComp = nullptr;
	}
	for (USkeletalMeshComponent* FallbackComp : { FallbackBody1PChestComp.Get(), FallbackBody1PPantsComp.Get(), FallbackBody1PBootsComp.Get(), FallbackBody1PBeltComp.Get() })
	{
		if (FallbackComp)
		{
			FallbackComp->SetVisibility(false);
		}
	}
}

void UAshenEquipmentComponent::SetupBody1PMutableBinding()
{
	USkeletalMeshComponent* Body1PMesh = Body1PMeshRef.Get();
	AActor* Owner = GetOwner();
	if (!Body1PMesh || !Owner || !MutableInstance)
	{
		return;
	}
	Body1PMesh->SetDisablePostProcessBlueprint(true);
	if (!MutableBody1PComp)
	{
		const FName UniqueName = MakeUniqueObjectName(Owner, UCustomizableSkeletalComponent::StaticClass(), TEXT("AshenMutableBody1PComp"));
		MutableBody1PComp = NewObject<UCustomizableSkeletalComponent>(Owner, UniqueName);
		if (MutableBody1PComp)
		{
			MutableBody1PComp->SetupAttachment(Body1PMesh);
			MutableBody1PComp->SetComponentName(TEXT("Body1P"));
			MutableBody1PComp->SetSkipSetReferenceSkeletalMesh(true);
			MutableBody1PComp->SetCustomizableObjectInstance(MutableInstance);
			MutableBody1PComp->RegisterComponent();
		}
	}
	else
	{
		if (MutableBody1PComp->GetAttachParent() != Body1PMesh)
		{
			MutableBody1PComp->AttachToComponent(Body1PMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		}
		MutableBody1PComp->SetComponentName(TEXT("Body1P"));
		MutableBody1PComp->SetCustomizableObjectInstance(MutableInstance);
	}
}

bool UAshenEquipmentComponent::TrySetupMutable()
{
	USkeletalMeshComponent* BodyMesh = BodyMeshRef.Get();
	AActor* Owner = GetOwner();
	if (!BodyMesh || !Owner)
	{
		return false;
	}

	// Skip async Mutable runtime generation under -NullRHI headless unit tests (use deterministic modular fallback)
	if (!FApp::CanEverRender())
	{
		return false;
	}

	UCustomizableObject* CO = LoadObject<UCustomizableObject>(nullptr, AshenEquipmentPaths::MutableHeroCO);
	if (!CO)
	{
		UE_LOG(LogTemp, Error, TEXT("UAshenEquipmentComponent::TrySetupMutable: Failed to load CustomizableObject %s."), AshenEquipmentPaths::MutableHeroCO);
		return false;
	}
#if WITH_EDITOR
	if (!CO->IsCompiled())
	{
		FCompileParams CompileParams;
		CompileParams.bSkipIfCompiled = true;
		CompileParams.bAsync = false;
		CO->Compile(CompileParams);
	}
#endif
	if (!CO->IsCompiled())
	{
		UE_LOG(LogTemp, Error, TEXT("UAshenEquipmentComponent::TrySetupMutable: CustomizableObject %s is not compiled."), AshenEquipmentPaths::MutableHeroCO);
		return false;
	}

	MutableObjectAsset = CO;
	MutableInstance = CO->CreateInstance();
	if (!MutableInstance)
	{
		UE_LOG(LogTemp, Error, TEXT("UAshenEquipmentComponent::TrySetupMutable: CreateInstance() returned null for %s."), AshenEquipmentPaths::MutableHeroCO);
		return false;
	}

	if (!MutableSkeletalComp)
	{
		MutableSkeletalComp = NewObject<UCustomizableSkeletalComponent>(Owner, TEXT("AshenMutableSkeletalComp"));
		if (MutableSkeletalComp)
		{
			MutableSkeletalComp->SetupAttachment(BodyMesh);
			MutableSkeletalComp->SetComponentName(TEXT("Body"));
			MutableSkeletalComp->SetSkipSetReferenceSkeletalMesh(true);
			MutableSkeletalComp->SetCustomizableObjectInstance(MutableInstance);
			MutableSkeletalComp->RegisterComponent();
		}
	}
	else
	{
		MutableSkeletalComp->SetCustomizableObjectInstance(MutableInstance);
	}

	if (Arms1PMeshRef.IsValid())
	{
		SetupArms1PMutableBinding();
	}
	if (Body1PMeshRef.IsValid())
	{
		SetupBody1PMutableBinding();
	}

	return MutableSkeletalComp != nullptr;
}

void UAshenEquipmentComponent::ApplyLoadout(const FAshenEquipmentLoadout& NewLoadout)
{
	ActiveLoadout = NewLoadout;
	if (ActiveLoadout.Chest != EAshenChestGear::None)
	{
		SavedChestBeforeStrip = ActiveLoadout.Chest;
	}

	if (!bInitialized || !BodyMeshRef.IsValid())
	{
		return;
	}

	if (bMutableActive)
	{
		RefreshMutableInstance();
	}
	else
	{
		RefreshFallbackModularSlots();
		RefreshArms1PFallbackSlots();
		RefreshBody1PFallbackSlots();
	}

	RefreshCloakAndScabbard();
	OnEquipmentChanged.Broadcast(ActiveLoadout);
}

FName UAshenEquipmentComponent::ResolveActiveChestRow() const
{
	if (!ActiveLoadout.ChestOption.IsNone())
	{
		return ActiveLoadout.ChestOption;
	}
	switch (ActiveLoadout.Chest)
	{
	case EAshenChestGear::MeshyGambeson: return FName(TEXT("Meshy_Gambeson"));
	case EAshenChestGear::GothicPlate:   return FName(TEXT("Gothic_Plate_Chest"));
	default:                             return NAME_None;
	}
}

FName UAshenEquipmentComponent::ResolveSlotRow(const FString& GroupName, const FName ExplicitOption, bool bEnabled, const FName FallbackRow)
{
	if (!bEnabled)
	{
		return NAME_None;
	}
	if (!ExplicitOption.IsNone())
	{
		return ExplicitOption;
	}
	return ResolveDefaultGearRowForGroup(GroupName, FallbackRow);
}

void UAshenEquipmentComponent::RefreshMutableInstance()
{
	if (!MutableInstance || !MutableSkeletalComp)
	{
		return;
	}

	if (!GearDataTable)
	{
		GearDataTable = LoadObject<UDataTable>(nullptr, AshenEquipmentPaths::GearDataTable);
	}
	auto HasGroupInCatalog = [this](const FString& GroupName) -> bool
	{
		if (!GearDataTable)
		{
			return GroupName != TEXT("Shoulders") && GroupName != TEXT("Helm");
		}
		for (const TPair<FName, uint8*>& Pair : GearDataTable->GetRowMap())
		{
			const FAshenGearTableRow* Row = reinterpret_cast<const FAshenGearTableRow*>(Pair.Value);
			if (Row && Row->MutableGroupName == GroupName)
			{
				return true;
			}
		}
		return false;
	};
	auto SafeSetOpt = [this, &HasGroupInCatalog](const FString& GroupName, const FString& OptionName)
	{
		if (MutableInstance && HasGroupInCatalog(GroupName))
		{
			MutableInstance->SetIntParameterSelectedOption(GroupName, OptionName);
		}
	};

	auto RowToMutableOption = [this](const FName RowName) -> FString
	{
		if (RowName.IsNone())
		{
			return TEXT("None");
		}
		if (GearDataTable)
		{
			if (const FAshenGearTableRow* Row = GearDataTable->FindRow<FAshenGearTableRow>(RowName, TEXT("AshenEquipmentMutableOpt"), false))
			{
				if (!Row->MutableOptionName.IsEmpty())
				{
					return Row->MutableOptionName;
				}
			}
		}
		return RowName.ToString();
	};

	const FName ChestRow = ResolveActiveChestRow();
	const FName LegsRow  = ResolveSlotRow(TEXT("Legs"),  ActiveLoadout.LegsOption,  ActiveLoadout.bPants,  TEXT("Starter_Trousers"));
	const FName FeetRow  = ResolveSlotRow(TEXT("Feet"),  ActiveLoadout.FeetOption,  ActiveLoadout.bBoots,  TEXT("Starter_Boots"));
	const FName HandsRow = ResolveSlotRow(TEXT("Hands"), ActiveLoadout.HandsOption, ActiveLoadout.bGloves, TEXT("Starter_Gloves"));
	const FName WaistRow = ResolveSlotRow(TEXT("Waist"), ActiveLoadout.WaistOption, ActiveLoadout.bBelt,   TEXT("Starter_Belt"));
	const FName ShldRow  = ResolveSlotRow(TEXT("Shoulders"), NAME_None,             ActiveLoadout.bShoulders, NAME_None);
	const FName HelmRow  = ActiveLoadout.HelmOption;

	SafeSetOpt(TEXT("Chest"),     RowToMutableOption(ChestRow));
	SafeSetOpt(TEXT("Legs"),      RowToMutableOption(LegsRow));
	SafeSetOpt(TEXT("Feet"),      RowToMutableOption(FeetRow));
	SafeSetOpt(TEXT("Hands"),     RowToMutableOption(HandsRow));
	SafeSetOpt(TEXT("Waist"),     RowToMutableOption(WaistRow));
	SafeSetOpt(TEXT("Shoulders"), RowToMutableOption(ShldRow));
	SafeSetOpt(TEXT("Helm"),      RowToMutableOption(HelmRow));

	MutableSkeletalComp->UpdateSkeletalMeshAsync(true);
}

USkeletalMeshComponent* UAshenEquipmentComponent::EnsureFallbackSlot(TObjectPtr<USkeletalMeshComponent>& SlotComp, const FName CompName, USkeletalMeshComponent* TargetLeaderMesh)
{
	USkeletalMeshComponent* LeaderMesh = TargetLeaderMesh ? TargetLeaderMesh : BodyMeshRef.Get();
	AActor* Owner = GetOwner();
	if (!LeaderMesh || !Owner)
	{
		return nullptr;
	}

	if (!SlotComp)
	{
		SlotComp = NewObject<USkeletalMeshComponent>(Owner, CompName);
		SlotComp->SetupAttachment(LeaderMesh);
		SlotComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		SlotComp->SetCastShadow(LeaderMesh->CastShadow);
		SlotComp->SetOnlyOwnerSee(LeaderMesh->bOnlyOwnerSee);
		SlotComp->SetOwnerNoSee(LeaderMesh->bOwnerNoSee);
		SlotComp->SetFirstPersonPrimitiveType(LeaderMesh->FirstPersonPrimitiveType);
		SlotComp->bUseAttachParentBound = true;
		SlotComp->RegisterComponent();
		SlotComp->SetLeaderPoseComponent(LeaderMesh);
	}
	else if (SlotComp->GetAttachParent() != LeaderMesh)
	{
		SlotComp->AttachToComponent(LeaderMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		SlotComp->SetCastShadow(LeaderMesh->CastShadow);
		SlotComp->SetOnlyOwnerSee(LeaderMesh->bOnlyOwnerSee);
		SlotComp->SetOwnerNoSee(LeaderMesh->bOwnerNoSee);
		SlotComp->SetFirstPersonPrimitiveType(LeaderMesh->FirstPersonPrimitiveType);
		SlotComp->SetLeaderPoseComponent(LeaderMesh, true);
	}
	return SlotComp;
}

USkeletalMesh* UAshenEquipmentComponent::ResolveGearRowMesh(const FName RowName)
{
	if (!GearDataTable)
	{
		GearDataTable = LoadObject<UDataTable>(nullptr, AshenEquipmentPaths::GearDataTable);
	}
	if (GearDataTable && !RowName.IsNone())
	{
		if (const FAshenGearTableRow* Row = GearDataTable->FindRow<FAshenGearTableRow>(RowName, TEXT("AshenEquipmentFallback")))
		{
			return Row->EquippedMesh.LoadSynchronous();
		}
	}
	return nullptr;
}

FName UAshenEquipmentComponent::ResolveDefaultGearRowForGroup(const FString& GroupName, const FName FallbackRow)
{
	if (!GearDataTable)
	{
		GearDataTable = LoadObject<UDataTable>(nullptr, AshenEquipmentPaths::GearDataTable);
	}
	if (GearDataTable)
	{
		for (const TPair<FName, uint8*>& Pair : GearDataTable->GetRowMap())
		{
			const FAshenGearTableRow* Row = reinterpret_cast<const FAshenGearTableRow*>(Pair.Value);
			if (Row && Row->MutableGroupName == GroupName && Row->bDefaultOption)
			{
				return Pair.Key;
			}
		}
	}
	return FallbackRow;
}

void UAshenEquipmentComponent::ApplyFallbackModularSlot(TObjectPtr<USkeletalMeshComponent>& SlotComp, const FName CompName, USkeletalMeshComponent* LeaderMesh, const FName RowName, bool bEnable)
{
	if (bEnable && LeaderMesh && !RowName.IsNone())
	{
		if (USkeletalMesh* Mesh = ResolveGearRowMesh(RowName))
		{
			if (USkeletalMeshComponent* Comp = EnsureFallbackSlot(SlotComp, CompName, LeaderMesh))
			{
				Comp->SetSkeletalMeshAsset(Mesh);
				Comp->SetLeaderPoseComponent(LeaderMesh);
				Comp->SetVisibility(true);
				return;
			}
		}
	}
	if (SlotComp)
	{
		SlotComp->SetVisibility(false);
	}
}

void UAshenEquipmentComponent::RefreshFallbackModularSlots()
{
	USkeletalMeshComponent* BodyMesh = BodyMeshRef.Get();
	const FName ChestRow = ResolveActiveChestRow();
	const FName LegsRow  = ResolveSlotRow(TEXT("Legs"),  ActiveLoadout.LegsOption,  ActiveLoadout.bPants,  TEXT("Starter_Trousers"));
	const FName FeetRow  = ResolveSlotRow(TEXT("Feet"),  ActiveLoadout.FeetOption,  ActiveLoadout.bBoots,  TEXT("Starter_Boots"));
	const FName HandsRow = ResolveSlotRow(TEXT("Hands"), ActiveLoadout.HandsOption, ActiveLoadout.bGloves, TEXT("Starter_Gloves"));
	const FName WaistRow = ResolveSlotRow(TEXT("Waist"), ActiveLoadout.WaistOption, ActiveLoadout.bBelt,   TEXT("Starter_Belt"));
	const FName ShldRow  = ResolveSlotRow(TEXT("Shoulders"), NAME_None,             ActiveLoadout.bShoulders, NAME_None);
	const FName HelmRow  = ActiveLoadout.HelmOption;

	ApplyFallbackModularSlot(FallbackChestComp,     TEXT("GearSlot_Chest"),     BodyMesh, ChestRow, !ChestRow.IsNone());
	ApplyFallbackModularSlot(FallbackPantsComp,     TEXT("GearSlot_Pants"),     BodyMesh, LegsRow,  !LegsRow.IsNone());
	ApplyFallbackModularSlot(FallbackBootsComp,     TEXT("GearSlot_Boots"),     BodyMesh, FeetRow,  !FeetRow.IsNone());
	ApplyFallbackModularSlot(FallbackGlovesComp,    TEXT("GearSlot_Gloves"),    BodyMesh, HandsRow, !HandsRow.IsNone());
	ApplyFallbackModularSlot(FallbackBeltComp,      TEXT("GearSlot_Belt"),      BodyMesh, WaistRow, !WaistRow.IsNone());
	ApplyFallbackModularSlot(FallbackShouldersComp, TEXT("GearSlot_Shoulders"), BodyMesh, ShldRow,  !ShldRow.IsNone());
	ApplyFallbackModularSlot(FallbackHelmComp,      TEXT("GearSlot_Helm"),      BodyMesh, HelmRow,  !HelmRow.IsNone());
}

void UAshenEquipmentComponent::RefreshArms1PFallbackSlots()
{
	USkeletalMeshComponent* ArmsMesh = Arms1PMeshRef.Get();
	if (!ArmsMesh)
	{
		return;
	}
	const FName ChestRow = ResolveActiveChestRow();
	const FName HandsRow = ResolveSlotRow(TEXT("Hands"), ActiveLoadout.HandsOption, ActiveLoadout.bGloves, TEXT("Starter_Gloves"));
	const FName ShldRow  = ResolveSlotRow(TEXT("Shoulders"), NAME_None,             ActiveLoadout.bShoulders, NAME_None);
	ApplyFallbackModularSlot(FallbackArms1PChestComp,     TEXT("GearSlot_Arms1P_Chest"),     ArmsMesh, ChestRow, !ChestRow.IsNone());
	ApplyFallbackModularSlot(FallbackArms1PGlovesComp,    TEXT("GearSlot_Arms1P_Gloves"),    ArmsMesh, HandsRow, !HandsRow.IsNone());
	ApplyFallbackModularSlot(FallbackArms1PShouldersComp, TEXT("GearSlot_Arms1P_Shoulders"), ArmsMesh, ShldRow,  !ShldRow.IsNone());
}

void UAshenEquipmentComponent::RefreshBody1PFallbackSlots()
{
	USkeletalMeshComponent* Body1PMesh = Body1PMeshRef.Get();
	USkeletalMeshComponent* LeaderMesh = BodyMeshRef.Get();
	if (!Body1PMesh || !LeaderMesh)
	{
		return;
	}
	const FName ChestRow = ResolveActiveChestRow();
	const FName LegsRow  = ResolveSlotRow(TEXT("Legs"),  ActiveLoadout.LegsOption,  ActiveLoadout.bPants,  TEXT("Starter_Trousers"));
	const FName FeetRow  = ResolveSlotRow(TEXT("Feet"),  ActiveLoadout.FeetOption,  ActiveLoadout.bBoots,  TEXT("Starter_Boots"));
	const FName WaistRow = ResolveSlotRow(TEXT("Waist"), ActiveLoadout.WaistOption, ActiveLoadout.bBelt,   TEXT("Starter_Belt"));
	ApplyFallbackModularSlot(FallbackBody1PChestComp, TEXT("GearSlot_Body1P_Chest"), Body1PMesh, ChestRow, !ChestRow.IsNone());
	ApplyFallbackModularSlot(FallbackBody1PPantsComp, TEXT("GearSlot_Body1P_Pants"), Body1PMesh, LegsRow,  !LegsRow.IsNone());
	ApplyFallbackModularSlot(FallbackBody1PBootsComp, TEXT("GearSlot_Body1P_Boots"), Body1PMesh, FeetRow,  !FeetRow.IsNone());
	ApplyFallbackModularSlot(FallbackBody1PBeltComp,  TEXT("GearSlot_Body1P_Belt"),  Body1PMesh, WaistRow, !WaistRow.IsNone());
	// Fallback Body1P slots follow canonical BodyMesh's animation pose directly (since Body1PMesh itself has no AnimInstance).
	for (USkeletalMeshComponent* SlotComp : { FallbackBody1PChestComp.Get(), FallbackBody1PPantsComp.Get(), FallbackBody1PBootsComp.Get(), FallbackBody1PBeltComp.Get() })
	{
		if (SlotComp)
		{
			SlotComp->SetLeaderPoseComponent(LeaderMesh, true);
		}
	}
}

void UAshenEquipmentComponent::RefreshCloakAndScabbard()
{
	USkeletalMeshComponent* BodyMesh = BodyMeshRef.Get();
	AActor* Owner = GetOwner();
	if (!BodyMesh || !Owner)
	{
		return;
	}

	// 1. Cloak slot is deferred to Phase 2D (no ROG placeholder cloak asset).
	if (CloakMeshComp)
	{
		CloakMeshComp->SetVisibility(false);
	}

	// 2. Physical Forma Hip Scabbard attached to scabbard_hip_l socket (no silent pelvis fallback)
	if (ActiveLoadout.bHipScabbard)
	{
		if (!BodyMesh->DoesSocketExist(TEXT("scabbard_hip_l")))
		{
			UE_LOG(LogTemp, Error, TEXT("UAshenEquipmentComponent: Missing required socket 'scabbard_hip_l' on %s. Run tools/ue5_apply_socket_contract.py."), *GetNameSafe(BodyMesh->GetSkeletalMeshAsset()));
			if (HipScabbardComp) { HipScabbardComp->SetVisibility(false); }
			if (SheathedSwordComp) { SheathedSwordComp->SetVisibility(false); }
			return;
		}
		if (!HipScabbardComp)
		{
			HipScabbardComp = NewObject<UStaticMeshComponent>(Owner, TEXT("GearSlot_HipScabbard"));
			HipScabbardComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			HipScabbardComp->SetCastShadow(true);
			HipScabbardComp->SetupAttachment(BodyMesh, TEXT("scabbard_hip_l"));
			HipScabbardComp->SetRelativeLocation(BaseHipScabbardLoc);
			HipScabbardComp->SetRelativeRotation(BaseHipScabbardRot);
			HipScabbardComp->RegisterComponent();
		}
		if (UStaticMesh* ScabMesh = LoadObject<UStaticMesh>(nullptr, AshenEquipmentPaths::FormaScabbard))
		{
			HipScabbardComp->SetStaticMesh(ScabMesh);
		}
		HipScabbardComp->SetVisibility(true);

		// Sheathed Longsword seated flush inside the Forma scabbard mouth (exact millimeter fit!)
		if (!SheathedSwordComp)
		{
			SheathedSwordComp = NewObject<UStaticMeshComponent>(Owner, TEXT("GearSlot_SheathedSword"));
			SheathedSwordComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			SheathedSwordComp->SetCastShadow(true);
			SheathedSwordComp->SetupAttachment(HipScabbardComp);
			SheathedSwordComp->SetRelativeLocation(FVector(0.f, 0.f, 14.8f));
			SheathedSwordComp->SetRelativeRotation(FRotator(180.f, 0.f, 0.f));
			SheathedSwordComp->RegisterComponent();
		}
		if (UStaticMesh* SwordMesh = LoadObject<UStaticMesh>(nullptr, AshenEquipmentPaths::FormaLongsword))
		{
			SheathedSwordComp->SetStaticMesh(SwordMesh);
		}
		SheathedSwordComp->SetVisibility(bWeaponSheathed);
	}
	else
	{
		if (HipScabbardComp)
		{
			HipScabbardComp->SetVisibility(false);
		}
		if (SheathedSwordComp)
		{
			SheathedSwordComp->SetVisibility(false);
		}
	}
}

EAshenChestGear UAshenEquipmentComponent::CycleChestAB()
{
	FAshenEquipmentLoadout Next = ActiveLoadout;
	Next.ChestOption = NAME_None;
	if (ActiveLoadout.Chest != EAshenChestGear::None)
	{
		Next.Chest = EAshenChestGear::None;
		Next.bShoulders = false;
	}
	else
	{
		Next.Chest = EAshenChestGear::MeshyGambeson;
		Next.bShoulders = false;
	}
	ApplyLoadout(Next);
	return ActiveLoadout.Chest;
}

bool UAshenEquipmentComponent::ToggleFullStarterSet()
{
	const bool bAnyEquipped = (ActiveLoadout.Chest != EAshenChestGear::None) || !ActiveLoadout.ChestOption.IsNone()
		|| ActiveLoadout.bPants || ActiveLoadout.bBoots || ActiveLoadout.bCloak || !ActiveLoadout.HelmOption.IsNone();
	FAshenEquipmentLoadout Next = ActiveLoadout;
	if (bAnyEquipped)
	{
		SavedLoadoutBeforeStrip = ActiveLoadout;
		bHasSavedLoadoutBeforeStrip = true;
		Next.Chest = EAshenChestGear::None;
		Next.ChestOption = NAME_None;
		Next.LegsOption = NAME_None;
		Next.FeetOption = NAME_None;
		Next.HandsOption = NAME_None;
		Next.WaistOption = NAME_None;
		Next.HelmOption = NAME_None;
		Next.bPants = false;
		Next.bBoots = false;
		Next.bGloves = false;
		Next.bBelt = false;
		Next.bShoulders = false;
		Next.bCloak = false;
		Next.bHipScabbard = false;
	}
	else if (bHasSavedLoadoutBeforeStrip)
	{
		Next = SavedLoadoutBeforeStrip;
	}
	else
	{
		Next.Chest = (SavedChestBeforeStrip != EAshenChestGear::None) ? SavedChestBeforeStrip : EAshenChestGear::MeshyGambeson;
		Next.bPants = true;
		Next.bBoots = true;
		Next.bGloves = true;
		Next.bBelt = true;
		Next.bShoulders = false;
		Next.bCloak = false;
		Next.bHipScabbard = true;
	}
	ApplyLoadout(Next);
	return !bAnyEquipped;
}

void UAshenEquipmentComponent::SetWeaponSheathed(bool bInSheathed)
{
	if (bWeaponSheathed == bInSheathed)
	{
		return;
	}
	bWeaponSheathed = bInSheathed;
	if (SheathedSwordComp)
	{
		SheathedSwordComp->SetVisibility(bWeaponSheathed && ActiveLoadout.bHipScabbard);
	}
	// Subtle impulse kick when sheathing/drawing sword from scabbard
	ScabbardSwayPitchVel += bWeaponSheathed ? -65.f : 85.f;
	OnEquipmentChanged.Broadcast(ActiveLoadout);
}

bool UAshenEquipmentComponent::ToggleWeaponSheathed()
{
	SetWeaponSheathed(!bWeaponSheathed);
	return bWeaponSheathed;
}

FString UAshenEquipmentComponent::GetChestDisplayName() const
{
	if (!ActiveLoadout.ChestOption.IsNone())
	{
		if (ActiveLoadout.ChestOption == TEXT("Gothic_Plate_Chest")) { return TEXT("Fluted Gothic Plate"); }
		if (ActiveLoadout.ChestOption == TEXT("Pyro_Gambeson"))      { return TEXT("Charred Pyromancer Gambeson"); }
	}
	switch (ActiveLoadout.Chest)
	{
	case EAshenChestGear::MeshyGambeson: return TEXT("Meshy Quilted Gambeson");
	case EAshenChestGear::GothicPlate:   return TEXT("Fluted Gothic Plate");
	default:                             return TEXT("Bare Torso");
	}
}

bool UAshenEquipmentComponent::ShouldHideBaseHead() const
{
	if (ActiveLoadout.HelmOption.IsNone())
	{
		return false;
	}
	const UDataTable* Table = GearDataTable ? GearDataTable.Get() : LoadObject<UDataTable>(nullptr, AshenEquipmentPaths::GearDataTable);
	if (Table)
	{
		if (const FAshenGearTableRow* Row = Table->FindRow<FAshenGearTableRow>(ActiveLoadout.HelmOption, TEXT("ShouldHideBaseHead"), false))
		{
			return Row->bHideBaseHead;
		}
	}
	return ActiveLoadout.HelmOption == TEXT("Gothic_Plate_Helm") || ActiveLoadout.HelmOption == TEXT("Pyro_Mask_Hood");
}

bool UAshenEquipmentComponent::HasMetalArmorEquipped() const
{
	const FName ChestRow = ResolveActiveChestRow();
	return ActiveLoadout.Chest == EAshenChestGear::GothicPlate
		|| ChestRow.ToString().Contains(TEXT("Plate"));
}

bool UAshenEquipmentComponent::HasMetalHelmEquipped() const
{
	if (ActiveLoadout.HelmOption.IsNone())
	{
		return false;
	}
	const FString H = ActiveLoadout.HelmOption.ToString();
	return H.Contains(TEXT("Helm")) || H.Contains(TEXT("Mask")) || H.Contains(TEXT("Plate"));
}

float UAshenEquipmentComponent::GetShoulderClearanceBulk() const
{
	float Bulk = 0.f;
	const FName ChestRow = ResolveActiveChestRow();
	if (!ChestRow.IsNone())
	{
		const UDataTable* Table = GearDataTable ? GearDataTable.Get() : LoadObject<UDataTable>(nullptr, AshenEquipmentPaths::GearDataTable);
		if (Table)
		{
			if (const FAshenGearTableRow* Row = Table->FindRow<FAshenGearTableRow>(ChestRow, TEXT("GetShoulderClearanceBulk"), false))
			{
				Bulk = FMath::Max(Bulk, Row->ShoulderBulk);
			}
		}
	}
	if (ActiveLoadout.Chest == EAshenChestGear::GothicPlate || ChestRow == TEXT("Gothic_Plate_Chest"))
	{
		Bulk = FMath::Max(Bulk, 0.78f);
	}
	else if (ActiveLoadout.Chest == EAshenChestGear::MeshyGambeson)
	{
		Bulk = FMath::Max(Bulk, 0.55f);
	}
	if (ActiveLoadout.bShoulders)
	{
		Bulk = 1.0f;
	}
	else if (ActiveLoadout.bCloak)
	{
		Bulk = FMath::Max(Bulk, 0.65f);
	}
	return Bulk;
}

void UAshenEquipmentComponent::EnsurePostProcessAnimBP(USkeletalMeshComponent* TargetMesh, bool bRecordDroppedOnBody)
{
	if (!TargetMesh)
	{
		return;
	}
	USkeletalMesh* CurrentMesh = TargetMesh->GetSkeletalMeshAsset();
	if (!CurrentMesh || !BasePostProcessAnimBP)
	{
		return;
	}

	UClass* MeshPP = CurrentMesh->GetPostProcessAnimBlueprint().Get();
	const bool bMissingOnGeneratedMesh = (MeshPP == nullptr);
	const bool bMissingInstance = (TargetMesh->GetPostProcessInstance() == nullptr);
	if (bMissingOnGeneratedMesh || bMissingInstance)
	{
		if (bRecordDroppedOnBody)
		{
			bMutableDroppedPostProcessAnimBP = bMissingOnGeneratedMesh;
		}
		UE_LOG(LogTemp, Display, TEXT("[MUTABLE_POSTPROCESS] Generated mesh '%s' post_process_abp=%s instance=%s -> applying override '%s' so forearm/arm twist bones remain active."),
			*GetNameSafe(CurrentMesh),
			*GetNameSafe(MeshPP),
			*GetNameSafe(TargetMesh->GetPostProcessInstance()),
			*GetNameSafe(BasePostProcessAnimBP));
		TargetMesh->SetOverridePostProcessAnimBP(BasePostProcessAnimBP, /*bReinitAnimInstances=*/true);
	}
	else
	{
		UE_LOG(LogTemp, Display, TEXT("[MUTABLE_POSTPROCESS] Generated mesh '%s' inherited post_process_abp='%s' (instance active)."),
			*GetNameSafe(CurrentMesh), *GetNameSafe(MeshPP));
	}
}

bool UAshenEquipmentComponent::IsPostProcessAnimBPActive() const
{
	if (USkeletalMeshComponent* BodyMesh = BodyMeshRef.Get())
	{
		return BodyMesh->GetPostProcessInstance() != nullptr;
	}
	return false;
}

void UAshenEquipmentComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// When UE 5.9 Mutable finishes async mesh generation and swaps BodyMesh's SkeletalMeshAsset,
	// ensure ABP_Body_PostProcess (forearm/arm twist solver) survives the swap, re-sync LeaderPose followers, and notify listeners!
	bool bAnyMeshSwapped = false;
	if (USkeletalMeshComponent* BodyMesh = BodyMeshRef.Get())
	{
		USkeletalMesh* CurrentMesh = BodyMesh->GetSkeletalMeshAsset();
		if (CurrentMesh && CurrentMesh != LastObservedBodyMesh.Get())
		{
			LastObservedBodyMesh = CurrentMesh;
			EnsurePostProcessAnimBP(BodyMesh, /*bRecordDroppedOnBody=*/true);
			if (AActor* Owner = GetOwner())
			{
				TInlineComponentArray<USkeletalMeshComponent*> OwnerSkels(Owner);
				for (USkeletalMeshComponent* Skel : OwnerSkels)
				{
					if (Skel && Skel != BodyMesh && Skel->LeaderPoseComponent.Get() == BodyMesh)
					{
						Skel->SetLeaderPoseComponent(BodyMesh, true);
					}
				}
			}
			bAnyMeshSwapped = true;
		}
	}

	if (USkeletalMeshComponent* ArmsMesh = Arms1PMeshRef.Get())
	{
		USkeletalMesh* CurrentArmsMesh = ArmsMesh->GetSkeletalMeshAsset();
		if (CurrentArmsMesh && CurrentArmsMesh != LastObservedArms1PMesh.Get())
		{
			LastObservedArms1PMesh = CurrentArmsMesh;
			EnsurePostProcessAnimBP(ArmsMesh, /*bRecordDroppedOnBody=*/false);
			if (AActor* Owner = GetOwner())
			{
				TInlineComponentArray<USkeletalMeshComponent*> OwnerSkels(Owner);
				for (USkeletalMeshComponent* Skel : OwnerSkels)
				{
					if (Skel && Skel != ArmsMesh && Skel->LeaderPoseComponent.Get() == ArmsMesh)
					{
						Skel->SetLeaderPoseComponent(ArmsMesh, true);
					}
				}
			}
			bAnyMeshSwapped = true;
		}
	}

	if (USkeletalMeshComponent* Body1PMesh = Body1PMeshRef.Get())
	{
		USkeletalMesh* CurrentBody1PMesh = Body1PMesh->GetSkeletalMeshAsset();
		if (CurrentBody1PMesh && CurrentBody1PMesh != LastObservedBody1PMesh.Get())
		{
			LastObservedBody1PMesh = CurrentBody1PMesh;
			// Body1P copies the leader's already-post-processed pose via SetLeaderPoseComponent(BodyMesh):
			// keep PostProcessAnimBP disabled so twist bones are never double-applied, and re-bind LeaderPose
			// after Mutable swaps the generated SkeletalMeshAsset.
			Body1PMesh->SetDisablePostProcessBlueprint(true);
			if (USkeletalMeshComponent* BodyMesh = BodyMeshRef.Get())
			{
				Body1PMesh->SetLeaderPoseComponent(BodyMesh, true);
			}
			bAnyMeshSwapped = true;
		}
	}

	if (bAnyMeshSwapped)
	{
		OnEquipmentChanged.Broadcast(ActiveLoadout);
	}

	if (DeltaTime > KINDA_SMALL_NUMBER && HipScabbardComp && HipScabbardComp->IsVisible())
	{
		UpdateScabbardPendulum(DeltaTime);
	}
}

void UAshenEquipmentComponent::UpdateScabbardPendulum(float DeltaTime)
{
	AActor* Owner = GetOwner();
	if (!Owner || !HipScabbardComp)
	{
		return;
	}

	const float ClampedDT = FMath::Clamp(DeltaTime, 0.001f, 0.05f);
	const FVector Vel = Owner->GetVelocity();
	const FVector Accel = (Vel - PrevOwnerVelocity) / ClampedDT;
	PrevOwnerVelocity = Vel;

	const FVector Fwd = Owner->GetActorForwardVector();
	const FVector Right = Owner->GetActorRightVector();
	const float FwdSpeed = FVector::DotProduct(Vel, Fwd);
	const float LatSpeed = FVector::DotProduct(Vel, Right);
	const float FwdAccel = FMath::Clamp(FVector::DotProduct(Accel, Fwd), -1800.f, 1800.f);
	const float LatAccel = FMath::Clamp(FVector::DotProduct(Accel, Right), -1800.f, 1800.f);

	const float CurYaw = Owner->GetActorRotation().Yaw;
	const float YawRate = FMath::Clamp(FMath::FindDeltaAngleDegrees(PrevOwnerYaw, CurYaw) / ClampedDT, -360.f, 360.f);
	PrevOwnerYaw = CurYaw;

	// Stride cadence bounce when moving (left hip kicks scabbard gently on each step)
	const float HorizSpeed = FVector2D(Vel.X, Vel.Y).Size();
	if (HorizSpeed > 25.f)
	{
		ScabbardStridePhase += ClampedDT * FMath::Clamp(HorizSpeed / 145.f, 2.0f, 5.2f) * PI;
	}
	const float StrideKickPitch = (HorizSpeed > 25.f) ? (FMath::Sin(ScabbardStridePhase) * FMath::Clamp(HorizSpeed / 430.f, 0.f, 1.4f) * 5.5f) : 0.f;
	const float StrideKickRoll  = (HorizSpeed > 25.f) ? (FMath::Cos(ScabbardStridePhase * 0.5f) * FMath::Clamp(HorizSpeed / 430.f, 0.f, 1.4f) * 3.8f) : 0.f;

	// Target equilibrium angles driven by drag + acceleration + angular inertia (heavier when sword is sheathed!)
	const float MassDampScale = bWeaponSheathed ? 0.82f : 1.05f;
	const float TargetPitch = FMath::Clamp(-FwdSpeed * 0.018f - FwdAccel * 0.0085f + StrideKickPitch, -24.f, 18.f);
	const float TargetRoll  = FMath::Clamp(LatSpeed * 0.015f + LatAccel * 0.008f + YawRate * 0.045f + StrideKickRoll, -14.f, 22.f);

	// 2nd-order damped harmonic oscillator (omega = 8.5 rad/s, zeta = 0.52 -> lively physical weight!)
	const float Omega = 8.5f * MassDampScale;
	const float Zeta = 0.52f;
	const float PitchAcc = Omega * Omega * (TargetPitch - ScabbardSwayPitch) - 2.f * Zeta * Omega * ScabbardSwayPitchVel;
	const float RollAcc  = Omega * Omega * (TargetRoll  - ScabbardSwayRoll)  - 2.f * Zeta * Omega * ScabbardSwayRollVel;

	ScabbardSwayPitchVel += PitchAcc * ClampedDT;
	ScabbardSwayPitch = FMath::Clamp(ScabbardSwayPitch + ScabbardSwayPitchVel * ClampedDT, -26.f, 20.f);
	ScabbardSwayRollVel += RollAcc * ClampedDT;
	// Clamp inward roll so scabbard never penetrates the left thigh (-6 deg min inward)
	ScabbardSwayRoll = FMath::Clamp(ScabbardSwayRoll + ScabbardSwayRollVel * ClampedDT, -6.f, 24.f);

	FRotator FinalRot = BaseHipScabbardRot;
	FinalRot.Pitch += ScabbardSwayPitch;
	FinalRot.Roll += ScabbardSwayRoll;
	HipScabbardComp->SetRelativeRotation(FinalRot);
}
