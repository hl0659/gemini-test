// Copyright Ashen Spire. All Rights Reserved.

#include "AshenLootTypes.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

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

void UAshenLootComponent::PopulateForEnemyRole(EAshenEnemyRole Role, int32 Seed)
{
	if (GetOwner() && !GetOwner()->HasAuthority())
	{
		return;
	}
	LootItems.Reset();
	FRandomStream Rng(Seed);

	auto AddItem = [&](FName Id, const TCHAR* Name, EAshenLootCategory Cat, int32 Qty, int32 Val)
	{
		FAshenLootItem It;
		It.EntryId = NextEntryId++;
		It.ItemId = Id;
		It.DisplayName = FText::FromString(Name);
		It.Category = Cat;
		It.Quantity = FMath::Max(1, Qty);
		It.ValueCoin = Val;
		LootItems.Add(It);
	};

	if (Role == EAshenEnemyRole::Goblin)
	{
		AddItem(TEXT("Floor1_Coin"), TEXT("Floor 1 Coin"), EAshenLootCategory::Coin, Rng.RandRange(3, 8), 1);
		if (Rng.FRand() <= 0.55f)
		{
			AddItem(TEXT("Goblin_MinorCore"), TEXT("Dim Goblin Core"), EAshenLootCategory::MonsterCore, 1, 12);
		}
		if (Rng.FRand() <= 0.25f)
		{
			AddItem(TEXT("Spire_CrystalShard"), TEXT("Spire Crystal Shard"), EAshenLootCategory::Crystal, 1, 18);
		}
		AddItem(TEXT("Goblin_Ear"), TEXT("Nocturnal Goblin Ear"), EAshenLootCategory::Trophy, 1, 4);
		if (Rng.FRand() <= 0.65f)
		{
			AddItem(TEXT("Ragged_HideScrap"), TEXT("Ragged Hide Scraps"), EAshenLootCategory::Material, Rng.RandRange(1, 2), 3);
		}
		else
		{
			AddItem(TEXT("Crude_BoneCharm"), TEXT("Crude Bone Charm"), EAshenLootCategory::Trophy, 1, 7);
		}
	}
	else if (Role == EAshenEnemyRole::RivalSwordsman || Role == EAshenEnemyRole::RivalPyromancer)
	{
		AddItem(TEXT("Floor1_Coin"), TEXT("Floor 1 Coin"), EAshenLootCategory::Coin, Rng.RandRange(12, 24), 1);
		AddItem(TEXT("Spire_CrystalShard"), TEXT("Spire Crystal Shard"), EAshenLootCategory::Crystal, 1, 18);
		AddItem(TEXT("Rival_GambesonScrap"), TEXT("Quilted Gambeson (Worn)"), EAshenLootCategory::Armor, 1, 22);
		AddItem(TEXT("Linen_Bandage"), TEXT("Linen Bandage"), EAshenLootCategory::Consumable, Rng.RandRange(1, 2), 6);
	}
	else
	{
		AddItem(TEXT("Floor1_Coin"), TEXT("Floor 1 Coin"), EAshenLootCategory::Coin, Rng.RandRange(6, 15), 1);
		AddItem(TEXT("Monster_Core"), TEXT("Monster Core"), EAshenLootCategory::MonsterCore, 1, 15);
		AddItem(TEXT("Beast_Hide"), TEXT("Tough Hide"), EAshenLootCategory::Material, 1, 8);
	}

	bLootPopulated = true;
	OnLootChanged.Broadcast();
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
