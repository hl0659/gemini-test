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
	static const TCHAR* ROGCloak       = TEXT("/Game/Art/Gear/StarterROG/SKM_Gear_ROG_Cloak_John.SKM_Gear_ROG_Cloak_John");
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

void UAshenEquipmentComponent::InitializeForBodyMesh(USkeletalMeshComponent* InBodyMesh, const FAshenEquipmentLoadout& InitialLoadout)
{
	if (!InBodyMesh)
	{
		return;
	}

	BodyMeshRef = InBodyMesh;
	LastObservedBodyMesh = InBodyMesh->GetSkeletalMeshAsset();
	ActiveLoadout = InitialLoadout;
	if (ActiveLoadout.Chest != EAshenChestGear::None)
	{
		SavedChestBeforeStrip = ActiveLoadout.Chest;
	}

	bInitialized = true;
	bMutableActive = TrySetupMutable();
	ApplyLoadout(ActiveLoadout);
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
	}

	RefreshCloakAndScabbard();
	OnEquipmentChanged.Broadcast(ActiveLoadout);
}

void UAshenEquipmentComponent::RefreshMutableInstance()
{
	if (!MutableInstance || !MutableSkeletalComp)
	{
		return;
	}

	FString ChestOpt = TEXT("None");
	if (ActiveLoadout.Chest == EAshenChestGear::MeshyGambeson)
	{
		ChestOpt = TEXT("Meshy_Gambeson");
	}

	if (!GearDataTable)
	{
		GearDataTable = LoadObject<UDataTable>(nullptr, AshenEquipmentPaths::GearDataTable);
	}
	auto HasGroupInCatalog = [this](const FString& GroupName) -> bool
	{
		if (!GearDataTable)
		{
			return GroupName != TEXT("Shoulders");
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

	auto DefaultOptForGroup = [this](const FString& GroupName, const TCHAR* FallbackName) -> FString
	{
		if (GearDataTable)
		{
			for (const TPair<FName, uint8*>& Pair : GearDataTable->GetRowMap())
			{
				const FAshenGearTableRow* Row = reinterpret_cast<const FAshenGearTableRow*>(Pair.Value);
				if (Row && Row->MutableGroupName == GroupName && Row->bDefaultOption)
				{
					return Row->MutableOptionName;
				}
			}
		}
		return FallbackName;
	};

	SafeSetOpt(TEXT("Chest"),     ChestOpt);
	SafeSetOpt(TEXT("Legs"),      ActiveLoadout.bPants     ? DefaultOptForGroup(TEXT("Legs"),  TEXT("Starter_Trousers")) : TEXT("None"));
	SafeSetOpt(TEXT("Feet"),      ActiveLoadout.bBoots     ? DefaultOptForGroup(TEXT("Feet"),  TEXT("Starter_Boots"))    : TEXT("None"));
	SafeSetOpt(TEXT("Hands"),     ActiveLoadout.bGloves    ? DefaultOptForGroup(TEXT("Hands"), TEXT("Starter_Gloves"))   : TEXT("None"));
	SafeSetOpt(TEXT("Waist"),     ActiveLoadout.bBelt      ? DefaultOptForGroup(TEXT("Waist"), TEXT("Starter_Belt"))     : TEXT("None"));
	SafeSetOpt(TEXT("Shoulders"), ActiveLoadout.bShoulders ? DefaultOptForGroup(TEXT("Shoulders"), TEXT("None"))         : TEXT("None"));

	MutableSkeletalComp->UpdateSkeletalMeshAsync(true);
}

USkeletalMeshComponent* UAshenEquipmentComponent::EnsureFallbackSlot(TObjectPtr<USkeletalMeshComponent>& SlotComp, const FName CompName)
{
	USkeletalMeshComponent* BodyMesh = BodyMeshRef.Get();
	AActor* Owner = GetOwner();
	if (!BodyMesh || !Owner)
	{
		return nullptr;
	}

	if (!SlotComp)
	{
		SlotComp = NewObject<USkeletalMeshComponent>(Owner, CompName);
		SlotComp->SetupAttachment(BodyMesh);
		SlotComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		SlotComp->SetCastShadow(true);
		SlotComp->bUseAttachParentBound = true;
		SlotComp->RegisterComponent();
		SlotComp->SetLeaderPoseComponent(BodyMesh);
	}
	return SlotComp;
}

void UAshenEquipmentComponent::RefreshFallbackModularSlots()
{
	if (!GearDataTable)
	{
		GearDataTable = LoadObject<UDataTable>(nullptr, AshenEquipmentPaths::GearDataTable);
	}

	auto ResolveRowMesh = [this](const FName RowName) -> USkeletalMesh*
	{
		if (GearDataTable && !RowName.IsNone())
		{
			if (const FAshenGearTableRow* Row = GearDataTable->FindRow<FAshenGearTableRow>(RowName, TEXT("AshenEquipmentFallback")))
			{
				return Row->EquippedMesh.LoadSynchronous();
			}
		}
		return nullptr;
	};

	auto ApplySlot = [this, &ResolveRowMesh](TObjectPtr<USkeletalMeshComponent>& SlotComp, const FName Name, const FName RowName, bool bEnable)
	{
		if (bEnable && !RowName.IsNone())
		{
			if (USkeletalMesh* Mesh = ResolveRowMesh(RowName))
			{
				if (USkeletalMeshComponent* Comp = EnsureFallbackSlot(SlotComp, Name))
				{
					Comp->SetSkeletalMeshAsset(Mesh);
					Comp->SetLeaderPoseComponent(BodyMeshRef.Get());
					Comp->SetVisibility(true);
					return;
				}
			}
		}
		if (SlotComp)
		{
			SlotComp->SetVisibility(false);
		}
	};

	FName ChestRow = NAME_None;
	if (ActiveLoadout.Chest == EAshenChestGear::MeshyGambeson)
	{
		ChestRow = TEXT("Meshy_Gambeson");
	}

	auto DefaultRowForGroup = [this](const FString& GroupName, const FName FallbackRow) -> FName
	{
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
	};

	ApplySlot(FallbackChestComp,     TEXT("GearSlot_Chest"),     ChestRow,                                              ActiveLoadout.Chest != EAshenChestGear::None);
	ApplySlot(FallbackPantsComp,     TEXT("GearSlot_Pants"),     DefaultRowForGroup(TEXT("Legs"),  TEXT("Starter_Trousers")), ActiveLoadout.bPants);
	ApplySlot(FallbackBootsComp,     TEXT("GearSlot_Boots"),     DefaultRowForGroup(TEXT("Feet"),  TEXT("Starter_Boots")),    ActiveLoadout.bBoots);
	ApplySlot(FallbackGlovesComp,    TEXT("GearSlot_Gloves"),    DefaultRowForGroup(TEXT("Hands"), TEXT("Starter_Gloves")),   ActiveLoadout.bGloves);
	ApplySlot(FallbackBeltComp,      TEXT("GearSlot_Belt"),      DefaultRowForGroup(TEXT("Waist"), TEXT("Starter_Belt")),     ActiveLoadout.bBelt);
	ApplySlot(FallbackShouldersComp, TEXT("GearSlot_Shoulders"), DefaultRowForGroup(TEXT("Shoulders"), NAME_None),            ActiveLoadout.bShoulders);
}

void UAshenEquipmentComponent::RefreshCloakAndScabbard()
{
	USkeletalMeshComponent* BodyMesh = BodyMeshRef.Get();
	AActor* Owner = GetOwner();
	if (!BodyMesh || !Owner)
	{
		return;
	}

	// 1. Dedicated Heavy-Wool Spring Bone-Chain Cloak (Elden Ring / Vermintide style):
	//    Driven by UAshenCloakAnimInstance (copies John's live spine/shoulder pose in lockstep across Mutable swaps
	//    and simulates the 3x5 cloak bone chain with damped heavy-wool springs + hard forward angle clamp -> ZERO
	//    foil crumpling, ZERO back/leg clipping, ZERO turn explosion!).
	if (ActiveLoadout.bCloak)
	{
		if (USkeletalMesh* CloakMesh = LoadObject<USkeletalMesh>(nullptr, AshenEquipmentPaths::ROGCloak))
		{
			if (!CloakMeshComp)
			{
				CloakMeshComp = NewObject<USkeletalMeshComponent>(Owner, TEXT("GearSlot_ChaosClothCloak"));
				CloakMeshComp->SetupAttachment(BodyMesh);
				CloakMeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				CloakMeshComp->SetCastShadow(true);
				CloakMeshComp->bUseAttachParentBound = false;
				CloakMeshComp->SetBoundsScale(2.5f);
				CloakMeshComp->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
				CloakMeshComp->SetAllowClothActors(false);
				CloakMeshComp->bDisableClothSimulation = true;
				CloakMeshComp->RegisterComponent();
			}
			if (CloakMeshComp->GetSkeletalMeshAsset() != CloakMesh)
			{
				CloakMeshComp->SetSkeletalMeshAsset(CloakMesh);
				CloakMeshComp->SetLeaderPoseComponent(nullptr);
				CloakMeshComp->SetAnimationMode(EAnimationMode::AnimationBlueprint);
				CloakMeshComp->SetAnimInstanceClass(UAshenCloakAnimInstance::StaticClass());
			}
			CloakMeshComp->SetVisibility(true);
		}
	}
	else if (CloakMeshComp)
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
	if (ActiveLoadout.Chest == EAshenChestGear::MeshyGambeson)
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
	const bool bAnyEquipped = (ActiveLoadout.Chest != EAshenChestGear::None) || ActiveLoadout.bPants || ActiveLoadout.bBoots || ActiveLoadout.bCloak;
	FAshenEquipmentLoadout Next = ActiveLoadout;
	if (bAnyEquipped)
	{
		Next.Chest = EAshenChestGear::None;
		Next.bPants = false;
		Next.bBoots = false;
		Next.bGloves = false;
		Next.bBelt = false;
		Next.bShoulders = false;
		Next.bCloak = false;
		Next.bHipScabbard = false;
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
	switch (ActiveLoadout.Chest)
	{
	case EAshenChestGear::MeshyGambeson: return TEXT("Meshy Quilted Gambeson");
	case EAshenChestGear::ROGScoutTunic: return TEXT("ROG Frontier Scout Tunic");
	default:                             return TEXT("Bare Torso");
	}
}

float UAshenEquipmentComponent::GetShoulderClearanceBulk() const
{
	float Bulk = 0.f;
	if (ActiveLoadout.Chest == EAshenChestGear::MeshyGambeson)
	{
		Bulk = FMath::Max(Bulk, 0.55f);
	}
	else if (ActiveLoadout.Chest == EAshenChestGear::ROGScoutTunic)
	{
		Bulk = FMath::Max(Bulk, 0.45f);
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

void UAshenEquipmentComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// When UE 5.9 Mutable finishes async mesh generation and swaps BodyMesh's SkeletalMeshAsset,
	// immediately re-sync all LeaderPose followers (MetaHuman Head + Chaos Cloth Cloak) and notify listeners!
	if (USkeletalMeshComponent* BodyMesh = BodyMeshRef.Get())
	{
		USkeletalMesh* CurrentMesh = BodyMesh->GetSkeletalMeshAsset();
		if (CurrentMesh && CurrentMesh != LastObservedBodyMesh.Get())
		{
			LastObservedBodyMesh = CurrentMesh;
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
			OnEquipmentChanged.Broadcast(ActiveLoadout);
		}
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
