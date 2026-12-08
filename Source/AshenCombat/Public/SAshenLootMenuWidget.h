// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "AshenLootTypes.h"

class SVerticalBox;

DECLARE_DELEGATE_OneParam(FOnAshenLootTakeItem, int32 /*ItemIndex*/);
DECLARE_DELEGATE(FOnAshenLootSimpleAction);

/**
 * Skyrim-style corpse loot modal menu (Slate).
 * Opened on [X] over a defeated enemy corpse:
 * - Click any row to take that item immediately
 * - [R] or button: Take All
 * - [C] or button: Quick-Loot Coin / Monster Cores / Crystals
 * - [X] / [Esc] / [Tab] or Close button: Close menu & restore 1P mouse look
 */
class ASHENCOMBAT_API SAshenLootMenuWidget : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SAshenLootMenuWidget) {}
		SLATE_ARGUMENT(FText, CorpseName)
		SLATE_ARGUMENT(TWeakObjectPtr<UAshenLootComponent>, LootComponent)
		SLATE_EVENT(FOnAshenLootTakeItem, OnTakeItem)
		SLATE_EVENT(FOnAshenLootSimpleAction, OnTakeAll)
		SLATE_EVENT(FOnAshenLootSimpleAction, OnTakeCurrencies)
		SLATE_EVENT(FOnAshenLootSimpleAction, OnCloseRequested)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void RefreshItems();

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
	static FString GetCategoryBadge(EAshenLootCategory Cat);
	static FLinearColor GetCategoryColor(EAshenLootCategory Cat);

	FText CorpseDisplayName;
	TWeakObjectPtr<UAshenLootComponent> LootComp;
	TSharedPtr<SVerticalBox> ItemListBox;

	FOnAshenLootTakeItem OnTakeItemDelegate;
	FOnAshenLootSimpleAction OnTakeAllDelegate;
	FOnAshenLootSimpleAction OnTakeCurrenciesDelegate;
	FOnAshenLootSimpleAction OnCloseDelegate;
};
