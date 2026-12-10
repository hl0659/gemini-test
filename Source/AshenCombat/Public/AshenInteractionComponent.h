// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AshenInteractionComponent.generated.h"

class AAshenCharacter;
class AAshenDroppedWeaponPickup;
class AAshenEnemyCharacter;
class SAshenLootMenuWidget;

/**
 * Player interaction for AAshenCharacter (A3 Branch 2): weapon-pickup & corpse-loot focus scanning, the Skyrim-style
 * Slate corpse loot menu lifecycle, loot toast state, and the server-authoritative pickup/loot execution bodies.
 *
 * Not replicated: the Server and Client loot RPCs stay declared on AAshenCharacter (the owning-connection pawn) and forward
 * into the Execute... and ReceiveLootToast methods below, so existing callers and tests keep calling the character.
 * EndPlay closes any open Slate menu (UnPossessed on the character does too).
 */
UCLASS(ClassGroup = (Ashen))
class ASHENCOMBAT_API UAshenInteractionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAshenInteractionComponent();

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	AAshenDroppedWeaponPickup* GetFocusedWeaponPickup() const { return FocusedWeaponPickup.Get(); }
	AAshenEnemyCharacter* GetFocusedLootCorpse() const { return FocusedLootCorpse.Get(); }
	AAshenEnemyCharacter* GetActiveLootCorpse() const { return ActiveLootCorpse.Get(); }
	bool IsLootMenuOpen() const { return bLootMenuOpen; }
	const FString& GetLastLootToastText() const { return LastLootToastText; }
	float GetLastLootToastAge() const { return LastLootToastAge; }

	void UpdateLootAndPickupFocus();
	bool OpenCorpseLootMenu(AAshenEnemyCharacter* Corpse);
	void CloseCorpseLootMenu();

	/** Per-frame (character Tick): ages the toast, refreshes focus for the local owner, auto-closes an invalid/out-of-reach loot menu. */
	void TickInteraction(float DeltaTime);

	/** [X] Interact: closes an open menu / picks up a focused weapon / opens a focused corpse. Returns true if consumed. */
	bool HandleInteractPressed();
	/** [Z] Quick-loot currencies from the open or focused corpse. */
	void HandleQuickLootPressed();

	// Server-authoritative bodies behind AAshenCharacter's Server* RPCs.
	void ExecuteTryPickupDroppedWeapon(AAshenDroppedWeaponPickup* Pickup);
	void ExecuteTakeCorpseLootItem(AAshenEnemyCharacter* Corpse, int32 EntryId);
	void ExecuteTakeAllCorpseLoot(AAshenEnemyCharacter* Corpse);
	void ExecuteQuickLootCorpseCurrencies(AAshenEnemyCharacter* Corpse);
	void ExecuteNotifyCorpseLootMenuState(AAshenEnemyCharacter* Corpse, bool bOpened);
	/** Body behind AAshenCharacter::ClientNotifyLootToast. */
	void ReceiveLootToast(const FString& ToastText);

private:
	AAshenCharacter* GetCharacterOwner() const;

	TWeakObjectPtr<AAshenDroppedWeaponPickup> FocusedWeaponPickup;
	TWeakObjectPtr<AAshenEnemyCharacter> FocusedLootCorpse;
	TWeakObjectPtr<AAshenEnemyCharacter> ActiveLootCorpse;
	TSharedPtr<SAshenLootMenuWidget> LootMenuWidget;
	FDelegateHandle ActiveLootChangedHandle;
	bool bLootMenuOpen = false;
	FString LastLootToastText;
	float LastLootToastAge = 99.f;
};
