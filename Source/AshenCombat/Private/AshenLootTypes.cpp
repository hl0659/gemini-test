// Copyright Ashen Spire. All Rights Reserved.

#include "AshenLootTypes.h"

#include "AshenCombatModule.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

const TCHAR* UAshenLootTableDataAsset::GoblinFloor1Path  = TEXT("/Game/Data/AI/DA_LootTable_Goblin_Floor1.DA_LootTable_Goblin_Floor1");
const TCHAR* UAshenLootTableDataAsset::RivalClimberPath  = TEXT("/Game/Data/AI/DA_LootTable_RivalClimber.DA_LootTable_RivalClimber");
const TCHAR* UAshenLootTableDataAsset::Floor1BeastPath   = TEXT("/Game/Data/AI/DA_LootTable_Floor1Beast.DA_LootTable_Floor1Beast");
const TCHAR* UAshenLootTableDataAsset::HighlandTrollPath = TEXT("/Game/Data/AI/DA_LootTable_HighlandTroll.DA_LootTable_HighlandTroll");

bool UAshenLootTableDataAsset::Validate(FString& OutError) const
{
	if (Entries.Num() == 0)
	{
		OutError = TEXT("LootTable has zero Entries");
		return false;
	}
	for (int32 i = 0; i < Entries.Num(); ++i)
	{
		const FAshenLootTableEntry& E = Entries[i];
		if (E.ItemId.IsNone() || E.DisplayName.IsEmpty())
		{
			OutError = FString::Printf(TEXT("Entry[%d] missing ItemId or DisplayName"), i);
			return false;
		}
		if (E.MinQuantity < 1 || E.MaxQuantity < E.MinQuantity)
		{
			OutError = FString::Printf(TEXT("Entry[%d] '%s' invalid quantity range [%d..%d]"), i, *E.ItemId.ToString(), E.MinQuantity, E.MaxQuantity);
			return false;
		}
		if (E.DropChance < 0.f || E.DropChance > 1.f)
		{
			OutError = FString::Printf(TEXT("Entry[%d] '%s' DropChance %.2f out of [0,1]"), i, *E.ItemId.ToString(), E.DropChance);
			return false;
		}
	}
	OutError.Empty();
	return true;
}

FPrimaryAssetId UAshenLootTableDataAsset::GetPrimaryAssetId() const
{
	return FPrimaryAssetId(TEXT("LootTable"), GetFName());
}

const TCHAR* UAshenLootTableDataAsset::GetDefaultPathForRole(EAshenEnemyRole Role)
{
	switch (Role)
	{
	case EAshenEnemyRole::Goblin:
		return GoblinFloor1Path;
	case EAshenEnemyRole::HeavyBrute:
		return HighlandTrollPath;
	case EAshenEnemyRole::RivalSwordsman:
	case EAshenEnemyRole::RivalPyromancer:
		return RivalClimberPath;
	default:
		return Floor1BeastPath;
	}
}

UAshenLootTableDataAsset* UAshenLootTableDataAsset::LoadDefaultForRole(EAshenEnemyRole Role)
{
	const TCHAR* Path = GetDefaultPathForRole(Role);
	UAshenLootTableDataAsset* Table = LoadObject<UAshenLootTableDataAsset>(nullptr, Path);
	if (!Table)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("UAshenLootTableDataAsset::LoadDefaultForRole: missing required loot table '%s' (run tools/ue5_build_enemy_ai_assets.py; no hardcoded fallback)."), Path);
		return nullptr;
	}
	FString Err;
	if (!Table->Validate(Err))
	{
		UE_LOG(LogAshenCombat, Error, TEXT("UAshenLootTableDataAsset::LoadDefaultForRole: '%s' failed Validate(): %s"), Path, *Err);
		return nullptr;
	}
	return Table;
}

AAshenDroppedWeaponPickup::AAshenDroppedWeaponPickup()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	SetReplicateMovement(true);

	PickupMeshComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PickupMesh"));
	SetRootComponent(PickupMeshComp);
	PickupMeshComp->SetMobility(EComponentMobility::Movable);
	PickupMeshComp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	PickupMeshComp->SetCollisionObjectType(ECC_PhysicsBody);
	PickupMeshComp->SetCollisionResponseToAllChannels(ECR_Block);
	PickupMeshComp->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	PickupMeshComp->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	PickupMeshComp->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	PickupMeshComp->SetSimulatePhysics(true);
	PickupMeshComp->SetEnableGravity(true);
}

void AAshenDroppedWeaponPickup::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AAshenDroppedWeaponPickup, ReplicatedWeaponMesh);
	DOREPLIFETIME(AAshenDroppedWeaponPickup, WeaponId);
	DOREPLIFETIME(AAshenDroppedWeaponPickup, WeaponDisplayName);
	DOREPLIFETIME(AAshenDroppedWeaponPickup, ValueCoin);
}

void AAshenDroppedWeaponPickup::OnRep_WeaponMeshAsset()
{
	if (PickupMeshComp && ReplicatedWeaponMesh)
	{
		PickupMeshComp->SetStaticMesh(ReplicatedWeaponMesh);
	}
}

void AAshenDroppedWeaponPickup::EnforceWorldDropCap(UWorld* World)
{
	if (!World)
	{
		return;
	}
	TArray<AAshenDroppedWeaponPickup*> Existing;
	for (TActorIterator<AAshenDroppedWeaponPickup> It(World); It; ++It)
	{
		if (*It && !(*It)->IsActorBeingDestroyed())
		{
			Existing.Add(*It);
		}
	}
	Existing.Sort([](const AAshenDroppedWeaponPickup& A, const AAshenDroppedWeaponPickup& B)
	{
		return A.GetGameTimeSinceCreation() > B.GetGameTimeSinceCreation();
	});
	while (Existing.Num() >= MaxWorldDroppedWeapons)
	{
		AAshenDroppedWeaponPickup* Oldest = Existing[0];
		Existing.RemoveAt(0);
		if (Oldest)
		{
			Oldest->Destroy();
		}
	}
}

AAshenDroppedWeaponPickup* AAshenDroppedWeaponPickup::SpawnDroppedWeapon(
	UWorld* World,
	UStaticMesh* WeaponMesh,
	const FName& InWeaponId,
	const FText& InDisplayName,
	int32 InValueCoin,
	const FTransform& SocketWorldTransform,
	const FVector& LinearVelocity,
	const FVector& HitImpulse)
{
	if (!World || !WeaponMesh)
	{
		return nullptr;
	}
	EnforceWorldDropCap(World);

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAshenDroppedWeaponPickup* Pickup = World->SpawnActor<AAshenDroppedWeaponPickup>(
		AAshenDroppedWeaponPickup::StaticClass(), SocketWorldTransform, Params);
	if (!Pickup || !Pickup->PickupMeshComp)
	{
		return nullptr;
	}

	Pickup->ReplicatedWeaponMesh = WeaponMesh;
	Pickup->WeaponId = InWeaponId;
	Pickup->WeaponDisplayName = InDisplayName;
	Pickup->ValueCoin = FMath::Max(1, InValueCoin);
	Pickup->PickupMeshComp->SetStaticMesh(WeaponMesh);
	Pickup->PickupMeshComp->SetPhysicsLinearVelocity(LinearVelocity);
	Pickup->PickupMeshComp->AddImpulse(HitImpulse + FVector(0.f, 0.f, 115.f), NAME_None, true);
	Pickup->PickupMeshComp->SetPhysicsAngularVelocityInDegrees(FVector(140.f, -210.f, 95.f));
	Pickup->SetLifeSpan(120.0f);
	return Pickup;
}

FAshenLootItem AAshenDroppedWeaponPickup::MakeLootItem() const
{
	FAshenLootItem Item;
	Item.ItemId = WeaponId;
	Item.DisplayName = WeaponDisplayName.IsEmpty() ? FText::FromString(TEXT("Scavenged Blade")) : WeaponDisplayName;
	Item.Category = EAshenLootCategory::Weapon;
	Item.Quantity = 1;
	Item.ValueCoin = ValueCoin;
	Item.WorldMesh = ReplicatedWeaponMesh;
	return Item;
}

UAshenLootComponent::UAshenLootComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UAshenLootComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UAshenLootComponent, LootItems);
	DOREPLIFETIME(UAshenLootComponent, bLootPopulated);
}

void UAshenLootComponent::OnRep_LootItems()
{
	OnLootChanged.Broadcast();
}

void UAshenLootComponent::PopulateFromLootTable(const UAshenLootTableDataAsset* Table, int32 Seed)
{
	if (GetOwner() && !GetOwner()->HasAuthority())
	{
		return;
	}
	LootItems.Reset();
	if (!Table)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("UAshenLootComponent::PopulateFromLootTable: null LootTable on '%s' (no silent fallback)."), *GetNameSafe(GetOwner()));
		bLootPopulated = false;
		OnLootChanged.Broadcast();
		return;
	}

	FRandomStream Rng(Seed);
	for (const FAshenLootTableEntry& Entry : Table->Entries)
	{
		if (Entry.ItemId.IsNone() || Entry.DisplayName.IsEmpty())
		{
			continue;
		}
		if (Entry.DropChance < 1.f && Rng.FRand() > Entry.DropChance)
		{
			continue;
		}
		FAshenLootItem It;
		It.EntryId = NextEntryId++;
		It.ItemId = Entry.ItemId;
		It.DisplayName = Entry.DisplayName;
		It.Category = Entry.Category;
		const int32 MinQ = FMath::Max(1, Entry.MinQuantity);
		const int32 MaxQ = FMath::Max(MinQ, Entry.MaxQuantity);
		It.Quantity = (MinQ == MaxQ) ? MinQ : Rng.RandRange(MinQ, MaxQ);
		It.ValueCoin = FMath::Max(0, Entry.ValueCoin);
		LootItems.Add(It);
	}

	bLootPopulated = true;
	OnLootChanged.Broadcast();
}

void UAshenLootComponent::PopulateForEnemyRole(EAshenEnemyRole Role, int32 Seed)
{
	if (GetOwner() && !GetOwner()->HasAuthority())
	{
		return;
	}
	const UAshenLootTableDataAsset* Table = UAshenLootTableDataAsset::LoadDefaultForRole(Role);
	PopulateFromLootTable(Table, Seed);
}

bool UAshenLootComponent::TakeItemByEntryId(int32 EntryId, FAshenLootItem& OutTaken)
{
	if (GetOwner() && !GetOwner()->HasAuthority())
	{
		return false;
	}
	if (EntryId <= 0)
	{
		return false;
	}
	for (int32 i = 0; i < LootItems.Num(); ++i)
	{
		if (LootItems[i].EntryId == EntryId)
		{
			OutTaken = LootItems[i];
			LootItems.RemoveAt(i);
			OnLootChanged.Broadcast();
			return true;
		}
	}
	return false;
}

int32 UAshenLootComponent::TakeAll(TArray<FAshenLootItem>& OutTaken)
{
	OutTaken.Reset();
	if (GetOwner() && !GetOwner()->HasAuthority())
	{
		return 0;
	}
	if (LootItems.Num() == 0)
	{
		return 0;
	}
	OutTaken = MoveTemp(LootItems);
	LootItems.Reset();
	OnLootChanged.Broadcast();
	return OutTaken.Num();
}

int32 UAshenLootComponent::TakeCurrenciesOnly(TArray<FAshenLootItem>& OutTaken)
{
	OutTaken.Reset();
	if (GetOwner() && !GetOwner()->HasAuthority())
	{
		return 0;
	}
	for (int32 i = LootItems.Num() - 1; i >= 0; --i)
	{
		if (LootItems[i].IsQuickLootCurrency())
		{
			OutTaken.Insert(LootItems[i], 0);
			LootItems.RemoveAt(i);
		}
	}
	if (OutTaken.Num() > 0)
	{
		OnLootChanged.Broadcast();
	}
	return OutTaken.Num();
}

int32 UAshenLootComponent::TakeMonsterCoresOnly(TArray<FAshenLootItem>& OutTaken)
{
	OutTaken.Reset();
	if (GetOwner() && !GetOwner()->HasAuthority())
	{
		return 0;
	}
	for (int32 i = LootItems.Num() - 1; i >= 0; --i)
	{
		if (LootItems[i].Category == EAshenLootCategory::MonsterCore)
		{
			OutTaken.Add(LootItems[i]);
			LootItems.RemoveAt(i);
		}
	}
	if (OutTaken.Num() > 0)
	{
		OnLootChanged.Broadcast();
	}
	return OutTaken.Num();
}

void UAshenLootComponent::ClearAllLoot()
{
	if (GetOwner() && !GetOwner()->HasAuthority())
	{
		return;
	}
	if (LootItems.Num() > 0)
	{
		LootItems.Reset();
		OnLootChanged.Broadcast();
	}
}

void UAshenLootComponent::AddLootItemDirect(const FAshenLootItem& Item)
{
	if (GetOwner() && !GetOwner()->HasAuthority())
	{
		return;
	}
	FAshenLootItem Copy = Item;
	Copy.EntryId = NextEntryId++;
	LootItems.Add(Copy);
	bLootPopulated = true;
	OnLootChanged.Broadcast();
}

bool UAshenLootComponent::HasQuickLootCurrencies() const
{
	for (const FAshenLootItem& It : LootItems)
	{
		if (It.IsQuickLootCurrency())
		{
			return true;
		}
	}
	return false;
}

UAshenInventoryComponent::UAshenInventoryComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UAshenInventoryComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(UAshenInventoryComponent, Coins, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UAshenInventoryComponent, MonsterCores, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UAshenInventoryComponent, Crystals, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UAshenInventoryComponent, Items, COND_OwnerOnly);
}

void UAshenInventoryComponent::AddLootItem(const FAshenLootItem& Item)
{
	if (Item.Category == EAshenLootCategory::Coin)
	{
		Coins += FMath::Max(1, Item.Quantity);
		return;
	}
	if (Item.Category == EAshenLootCategory::MonsterCore)
	{
		MonsterCores += FMath::Max(1, Item.Quantity);
		return;
	}
	if (Item.Category == EAshenLootCategory::Crystal)
	{
		Crystals += FMath::Max(1, Item.Quantity);
		return;
	}
	for (FAshenLootItem& Existing : Items)
	{
		if (Existing.ItemId == Item.ItemId && Existing.Category == Item.Category)
		{
			Existing.Quantity += FMath::Max(1, Item.Quantity);
			return;
		}
	}
	Items.Add(Item);
}

void UAshenInventoryComponent::AddLootItems(const TArray<FAshenLootItem>& InItems)
{
	for (const FAshenLootItem& It : InItems)
	{
		AddLootItem(It);
	}
}

int32 UAshenInventoryComponent::GetTotalItemCount() const
{
	int32 Total = Coins + MonsterCores + Crystals;
	for (const FAshenLootItem& It : Items)
	{
		Total += It.Quantity;
	}
	return Total;
}

FString UAshenInventoryComponent::FormatPickupSummary(const TArray<FAshenLootItem>& Taken) const
{
	TArray<FString> Parts;
	for (const FAshenLootItem& It : Taken)
	{
		Parts.Add(FString::Printf(TEXT("+%d %s"), It.Quantity, *It.DisplayName.ToString()));
	}
	return FString::Join(Parts, TEXT(", "));
}
