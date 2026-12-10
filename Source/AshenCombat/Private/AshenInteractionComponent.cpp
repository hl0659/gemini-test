// Copyright Ashen Spire. All Rights Reserved.

#include "AshenInteractionComponent.h"
#include "AshenCharacter.h"
#include "AshenCombatComponent.h"
#include "AshenEnemyCharacter.h"
#include "AshenLootTypes.h"
#include "SAshenLootMenuWidget.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"

UAshenInteractionComponent::UAshenInteractionComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

AAshenCharacter* UAshenInteractionComponent::GetCharacterOwner() const
{
	return Cast<AAshenCharacter>(GetOwner());
}

void UAshenInteractionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CloseCorpseLootMenu();
	Super::EndPlay(EndPlayReason);
}

void UAshenInteractionComponent::TickInteraction(float DeltaTime)
{
	AAshenCharacter* Owner = GetCharacterOwner();
	if (!Owner)
	{
		return;
	}
	LastLootToastAge += DeltaTime;
	if (Owner->IsLocallyOwnedCharacter())
	{
		UpdateLootAndPickupFocus();
	}

	// Auto-close Skyrim loot menu if corpse becomes invalid or player walks out of reach (> 300 cm)
	if (bLootMenuOpen)
	{
		AAshenEnemyCharacter* Corpse = ActiveLootCorpse.Get();
		if (!Corpse || !Corpse->IsDefeated() || (Owner->CombatComponent && Owner->CombatComponent->IsDead()))
		{
			CloseCorpseLootMenu();
		}
		else
		{
			const FVector CorpsePos = (Corpse->GetMesh() && Corpse->GetMesh()->GetBoneIndex(TEXT("pelvis")) != INDEX_NONE)
				? Corpse->GetMesh()->GetBoneLocation(TEXT("pelvis"))
				: Corpse->GetActorLocation();
			if (FVector::Dist(Owner->GetActorLocation(), CorpsePos) > 300.f)
			{
				CloseCorpseLootMenu();
			}
		}
	}
}

bool UAshenInteractionComponent::HandleInteractPressed()
{
	// Unified [X] Interact: close open loot menu -> pick up physical dropped weapon -> open Skyrim corpse loot menu -> (caller) shrine/arena interact.
	AAshenCharacter* Owner = GetCharacterOwner();
	if (!Owner)
	{
		return false;
	}
	if (bLootMenuOpen)
	{
		CloseCorpseLootMenu();
		return true;
	}
	UpdateLootAndPickupFocus();
	if (AAshenDroppedWeaponPickup* WeaponPickup = FocusedWeaponPickup.Get())
	{
		Owner->ServerTryPickupDroppedWeapon(WeaponPickup);
		return true;
	}
	if (AAshenEnemyCharacter* Corpse = FocusedLootCorpse.Get())
	{
		OpenCorpseLootMenu(Corpse);
		return true;
	}
	return false;
}

void UAshenInteractionComponent::HandleQuickLootPressed()
{
	AAshenCharacter* Owner = GetCharacterOwner();
	if (!Owner)
	{
		return;
	}
	// [Z] Quick-Loot currencies (Coin, Monster Cores, Crystals) when loot menu is open or aiming at a lootable corpse.
	if (bLootMenuOpen)
	{
		if (AAshenEnemyCharacter* Corpse = ActiveLootCorpse.Get())
		{
			Owner->ServerQuickLootCorpseCurrencies(Corpse);
		}
		return;
	}
	UpdateLootAndPickupFocus();
	if (AAshenEnemyCharacter* Corpse = FocusedLootCorpse.Get())
	{
		if (const UAshenLootComponent* LootComp = Corpse->GetLootComponent())
		{
			if (LootComp->HasQuickLootCurrencies())
			{
				Owner->ServerQuickLootCorpseCurrencies(Corpse);
			}
		}
	}
}

void UAshenInteractionComponent::UpdateLootAndPickupFocus()
{
	FocusedWeaponPickup.Reset();
	FocusedLootCorpse.Reset();

	AAshenCharacter* Owner = GetCharacterOwner();
	UWorld* World = GetWorld();
	if (!Owner || !World || (Owner->CombatComponent && Owner->CombatComponent->IsDead()))
	{
		return;
	}

	FVector EyeLoc;
	FRotator EyeRot;
	Owner->GetActorEyesViewPoint(EyeLoc, EyeRot);
	const FVector ViewDir = EyeRot.Vector().GetSafeNormal();
	const FVector OwnerLoc = Owner->GetActorLocation();

	// 1. Direct crosshair visibility trace (255 cm reach) hits physical dropped weapons and ragdoll corpses first.
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AshenLootFocusTrace), false, Owner);
	if (World->LineTraceSingleByChannel(Hit, EyeLoc, EyeLoc + ViewDir * 255.f, ECC_Visibility, Params))
	{
		if (AAshenDroppedWeaponPickup* WeaponPickup = Cast<AAshenDroppedWeaponPickup>(Hit.GetActor()))
		{
			if (FVector::Dist(OwnerLoc, WeaponPickup->GetActorLocation()) <= 260.f)
			{
				FocusedWeaponPickup = WeaponPickup;
				return;
			}
		}
		if (AAshenEnemyCharacter* Enemy = Cast<AAshenEnemyCharacter>(Hit.GetActor()))
		{
			if (Enemy->IsDefeated() && !Enemy->IsTrainingDummy() && Enemy->GetLootComponent())
			{
				FocusedLootCorpse = Enemy;
				return;
			}
		}
	}

	// 2. Generous cone fallback (dot >= 0.80, <= 245 cm) so thin weapons & slumped goblin ragdolls on the floor stay effortless to target.
	float BestWeaponScore = -1.f;
	for (TActorIterator<AAshenDroppedWeaponPickup> It(World); It; ++It)
	{
		AAshenDroppedWeaponPickup* Pickup = *It;
		if (!Pickup || Pickup->IsActorBeingDestroyed())
		{
			continue;
		}
		const FVector Loc = Pickup->GetActorLocation();
		const float Dist = FVector::Dist(OwnerLoc, Loc);
		if (Dist > 245.f)
		{
			continue;
		}
		const float Dot = FVector::DotProduct(ViewDir, (Loc - EyeLoc).GetSafeNormal());
		if (Dot >= 0.80f)
		{
			const float Score = Dot - (Dist / 1000.f);
			if (Score > BestWeaponScore)
			{
				BestWeaponScore = Score;
				FocusedWeaponPickup = Pickup;
			}
		}
	}
	if (FocusedWeaponPickup.IsValid())
	{
		return;
	}

	float BestCorpseScore = -1.f;
	for (TActorIterator<AAshenEnemyCharacter> It(World); It; ++It)
	{
		AAshenEnemyCharacter* Enemy = *It;
		if (!Enemy || !Enemy->IsDefeated() || Enemy->IsTrainingDummy() || !Enemy->GetLootComponent()
			|| Enemy->IsDissolvingIntoAsh() || Enemy->HasDissolvedIntoAsh())
		{
			continue;
		}
		const FVector CorpsePos = (Enemy->GetMesh() && Enemy->GetMesh()->GetBoneIndex(TEXT("pelvis")) != INDEX_NONE)
			? Enemy->GetMesh()->GetBoneLocation(TEXT("pelvis"))
			: Enemy->GetActorLocation();
		const float Dist = FVector::Dist(OwnerLoc, CorpsePos);
		if (Dist > 250.f)
		{
			continue;
		}
		const float Dot = FVector::DotProduct(ViewDir, (CorpsePos - EyeLoc).GetSafeNormal());
		if (Dot >= 0.78f)
		{
			const float Score = Dot - (Dist / 1000.f);
			if (Score > BestCorpseScore)
			{
				BestCorpseScore = Score;
				FocusedLootCorpse = Enemy;
			}
		}
	}
}

bool UAshenInteractionComponent::OpenCorpseLootMenu(AAshenEnemyCharacter* Corpse)
{
	AAshenCharacter* Owner = GetCharacterOwner();
	if (!Owner || !Corpse || !Corpse->IsDefeated() || Corpse->IsTrainingDummy() || !Corpse->GetLootComponent()
		|| Corpse->IsDissolvingIntoAsh() || Corpse->HasDissolvedIntoAsh())
	{
		return false;
	}

	CloseCorpseLootMenu();

	ActiveLootCorpse = Corpse;
	bLootMenuOpen = true;
	Owner->ServerNotifyCorpseLootMenuState(Corpse, true);

	UAshenLootComponent* LootComp = Corpse->GetLootComponent();
	ActiveLootChangedHandle = LootComp->OnLootChanged.AddWeakLambda(this, [this]()
	{
		if (LootMenuWidget.IsValid())
		{
			LootMenuWidget->RefreshItems();
		}
	});

	if (GEngine && GEngine->GameViewport && Owner->IsLocallyOwnedCharacter())
	{
		TWeakObjectPtr<UAshenInteractionComponent> WeakSelf(this);
		TWeakObjectPtr<AAshenCharacter> WeakOwner(Owner);
		TWeakObjectPtr<AAshenEnemyCharacter> WeakCorpse(Corpse);

		LootMenuWidget = SNew(SAshenLootMenuWidget)
			.CorpseName(FText::FromString(Corpse->EnemyDisplayName))
			.LootComponent(LootComp)
			.OnTakeItem_Lambda([WeakOwner, WeakCorpse](int32 EntryId)
			{
				if (AAshenCharacter* Self = WeakOwner.Get())
				{
					if (AAshenEnemyCharacter* C = WeakCorpse.Get())
					{
						Self->ServerTakeCorpseLootItem(C, EntryId);
					}
				}
			})
			.OnTakeAll_Lambda([WeakSelf, WeakOwner, WeakCorpse]()
			{
				if (AAshenCharacter* Self = WeakOwner.Get())
				{
					if (AAshenEnemyCharacter* C = WeakCorpse.Get())
					{
						Self->ServerTakeAllCorpseLoot(C);
						if (UAshenInteractionComponent* Comp = WeakSelf.Get())
						{
							Comp->CloseCorpseLootMenu();
						}
					}
				}
			})
			.OnTakeCurrencies_Lambda([WeakOwner, WeakCorpse]()
			{
				if (AAshenCharacter* Self = WeakOwner.Get())
				{
					if (AAshenEnemyCharacter* C = WeakCorpse.Get())
					{
						Self->ServerQuickLootCorpseCurrencies(C);
					}
				}
			})
			.OnCloseRequested_Lambda([WeakSelf]()
			{
				if (UAshenInteractionComponent* Comp = WeakSelf.Get())
				{
					Comp->CloseCorpseLootMenu();
				}
			});

		GEngine->GameViewport->AddViewportWidgetContent(LootMenuWidget.ToSharedRef(), 40);

		if (APlayerController* PC = Cast<APlayerController>(Owner->GetController()))
		{
			FInputModeGameAndUI Mode;
			Mode.SetWidgetToFocus(LootMenuWidget);
			Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			Mode.SetHideCursorDuringCapture(false);
			PC->SetInputMode(Mode);
			PC->SetShowMouseCursor(true);
		}
		if (FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().SetKeyboardFocus(LootMenuWidget, EFocusCause::SetDirectly);
		}
	}

	return true;
}

void UAshenInteractionComponent::CloseCorpseLootMenu()
{
	AAshenEnemyCharacter* OldCorpse = ActiveLootCorpse.Get();
	if (OldCorpse)
	{
		if (UAshenLootComponent* LootComp = OldCorpse->GetLootComponent())
		{
			if (ActiveLootChangedHandle.IsValid())
			{
				LootComp->OnLootChanged.Remove(ActiveLootChangedHandle);
			}
		}
	}
	ActiveLootChangedHandle.Reset();
	ActiveLootCorpse.Reset();
	AAshenCharacter* Owner = GetCharacterOwner();
	if (OldCorpse && Owner)
	{
		Owner->ServerNotifyCorpseLootMenuState(OldCorpse, false);
	}

	if (LootMenuWidget.IsValid())
	{
		if (GEngine && GEngine->GameViewport)
		{
			GEngine->GameViewport->RemoveViewportWidgetContent(LootMenuWidget.ToSharedRef());
		}
		LootMenuWidget.Reset();
	}

	if (bLootMenuOpen)
	{
		bLootMenuOpen = false;
		if (APlayerController* PC = Owner ? Cast<APlayerController>(Owner->GetController()) : nullptr)
		{
			if (PC->IsLocalPlayerController())
			{
				FInputModeGameOnly GameMode;
				PC->SetInputMode(GameMode);
				PC->SetShowMouseCursor(false);
			}
		}
	}
}

void UAshenInteractionComponent::ExecuteTryPickupDroppedWeapon(AAshenDroppedWeaponPickup* Pickup)
{
	AAshenCharacter* Owner = GetCharacterOwner();
	if (!Owner || !Owner->HasAuthority() || !Pickup || Pickup->IsActorBeingDestroyed() || !Owner->InventoryComponent)
	{
		return;
	}
	if (Owner->CombatComponent && Owner->CombatComponent->IsDead())
	{
		return;
	}
	if (FVector::Dist(Owner->GetActorLocation(), Pickup->GetActorLocation()) > 340.f)
	{
		Owner->ClientNotifyLootToast(TEXT("TOO FAR TO PICK UP"));
		return;
	}

	const FAshenLootItem WeaponItem = Pickup->MakeLootItem();
	Owner->InventoryComponent->AddLootItem(WeaponItem);
	const FString Toast = FString::Printf(TEXT("PICKED UP: %s"), *WeaponItem.DisplayName.ToString());
	Pickup->Destroy();
	Owner->ClientNotifyLootToast(Toast);
}

void UAshenInteractionComponent::ExecuteTakeCorpseLootItem(AAshenEnemyCharacter* Corpse, int32 EntryId)
{
	AAshenCharacter* Owner = GetCharacterOwner();
	if (!Owner || !Owner->HasAuthority() || !Corpse || !Corpse->IsDefeated() || !Owner->InventoryComponent)
	{
		return;
	}
	UAshenLootComponent* LootComp = Corpse->GetLootComponent();
	if (!LootComp)
	{
		return;
	}
	const FVector CorpsePos = (Corpse->GetMesh() && Corpse->GetMesh()->GetBoneIndex(TEXT("pelvis")) != INDEX_NONE)
		? Corpse->GetMesh()->GetBoneLocation(TEXT("pelvis"))
		: Corpse->GetActorLocation();
	const float DistToCorpse = FMath::Min(FVector::Dist(Owner->GetActorLocation(), CorpsePos), FVector::Dist(Owner->GetActorLocation(), Corpse->GetActorLocation()));
	if (DistToCorpse > 360.f)
	{
		Owner->ClientNotifyLootToast(TEXT("TOO FAR TO LOOT"));
		return;
	}

	FAshenLootItem Taken;
	if (LootComp->TakeItemByEntryId(EntryId, Taken))
	{
		Owner->InventoryComponent->AddLootItem(Taken);
		TArray<FAshenLootItem> Single;
		Single.Add(Taken);
		Owner->ClientNotifyLootToast(Owner->InventoryComponent->FormatPickupSummary(Single));
	}
}

void UAshenInteractionComponent::ExecuteTakeAllCorpseLoot(AAshenEnemyCharacter* Corpse)
{
	AAshenCharacter* Owner = GetCharacterOwner();
	if (!Owner || !Owner->HasAuthority() || !Corpse || !Corpse->IsDefeated() || !Owner->InventoryComponent)
	{
		return;
	}
	UAshenLootComponent* LootComp = Corpse->GetLootComponent();
	if (!LootComp)
	{
		return;
	}
	const FVector CorpsePos = (Corpse->GetMesh() && Corpse->GetMesh()->GetBoneIndex(TEXT("pelvis")) != INDEX_NONE)
		? Corpse->GetMesh()->GetBoneLocation(TEXT("pelvis"))
		: Corpse->GetActorLocation();
	const float DistToCorpse = FMath::Min(FVector::Dist(Owner->GetActorLocation(), CorpsePos), FVector::Dist(Owner->GetActorLocation(), Corpse->GetActorLocation()));
	if (DistToCorpse > 360.f)
	{
		Owner->ClientNotifyLootToast(TEXT("TOO FAR TO LOOT"));
		return;
	}

	TArray<FAshenLootItem> Taken;
	if (LootComp->TakeAll(Taken) > 0)
	{
		Owner->InventoryComponent->AddLootItems(Taken);
		Owner->ClientNotifyLootToast(Owner->InventoryComponent->FormatPickupSummary(Taken));
	}
}

void UAshenInteractionComponent::ExecuteQuickLootCorpseCurrencies(AAshenEnemyCharacter* Corpse)
{
	AAshenCharacter* Owner = GetCharacterOwner();
	if (!Owner || !Owner->HasAuthority() || !Corpse || !Corpse->IsDefeated() || !Owner->InventoryComponent)
	{
		return;
	}
	UAshenLootComponent* LootComp = Corpse->GetLootComponent();
	if (!LootComp)
	{
		return;
	}
	const FVector CorpsePos = (Corpse->GetMesh() && Corpse->GetMesh()->GetBoneIndex(TEXT("pelvis")) != INDEX_NONE)
		? Corpse->GetMesh()->GetBoneLocation(TEXT("pelvis"))
		: Corpse->GetActorLocation();
	const float DistToCorpse = FMath::Min(FVector::Dist(Owner->GetActorLocation(), CorpsePos), FVector::Dist(Owner->GetActorLocation(), Corpse->GetActorLocation()));
	if (DistToCorpse > 360.f)
	{
		Owner->ClientNotifyLootToast(TEXT("TOO FAR TO LOOT"));
		return;
	}

	TArray<FAshenLootItem> Taken;
	if (LootComp->TakeCurrenciesOnly(Taken) > 0)
	{
		Owner->InventoryComponent->AddLootItems(Taken);
		Owner->ClientNotifyLootToast(FString::Printf(TEXT("QUICK-LOOT: %s"), *Owner->InventoryComponent->FormatPickupSummary(Taken)));
		if (!LootComp->HasAnyLoot() && ActiveLootCorpse.Get() != Corpse)
		{
			Corpse->BeginAshDissolve(0.25f);
		}
	}
}

void UAshenInteractionComponent::ExecuteNotifyCorpseLootMenuState(AAshenEnemyCharacter* Corpse, bool bOpened)
{
	AAshenCharacter* Owner = GetCharacterOwner();
	if (!Owner || !Owner->HasAuthority() || !Corpse || !Corpse->IsDefeated())
	{
		return;
	}
	if (bOpened)
	{
		Corpse->NotifyLootMenuOpened();
	}
	else
	{
		Corpse->NotifyLootMenuClosed();
	}
}

void UAshenInteractionComponent::ReceiveLootToast(const FString& ToastText)
{
	if (ToastText.IsEmpty())
	{
		return;
	}
	LastLootToastText = ToastText;
	LastLootToastAge = 0.f;
	if (AAshenCharacter* Owner = GetCharacterOwner())
	{
		if (Owner->CombatComponent)
		{
			Owner->CombatComponent->RecordCombatEvent(ToastText);
		}
	}
}
