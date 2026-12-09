// Copyright Ashen Spire. All Rights Reserved.

#include "SAshenLootMenuWidget.h"

#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

void SAshenLootMenuWidget::Construct(const FArguments& InArgs)
{
	CorpseDisplayName = InArgs._CorpseName;
	LootComp = InArgs._LootComponent;
	OnTakeItemDelegate = InArgs._OnTakeItem;
	OnTakeAllDelegate = InArgs._OnTakeAll;
	OnTakeCurrenciesDelegate = InArgs._OnTakeCurrencies;
	OnCloseDelegate = InArgs._OnCloseRequested;

	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");

	ChildSlot
	.HAlign(HAlign_Right)
	.VAlign(VAlign_Center)
	.Padding(FMargin(0.f, 0.f, 72.f, 0.f))
	[
		SNew(SBorder)
		.BorderImage(WhiteBrush)
		.BorderBackgroundColor(FLinearColor(0.28f, 0.24f, 0.18f, 0.92f))
		.Padding(FMargin(2.f))
		[
			SNew(SBorder)
			.BorderImage(WhiteBrush)
			.BorderBackgroundColor(FLinearColor(0.05f, 0.05f, 0.06f, 0.94f))
			.Padding(FMargin(18.f, 16.f))
			[
				SNew(SBox)
				.WidthOverride(420.f)
				[
					SNew(SVerticalBox)

					// Header
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.f, 0.f, 0.f, 10.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot()
						.FillWidth(1.f)
						.VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Text(FText::FromString(FString::Printf(TEXT("LOOT  —  %s"), *CorpseDisplayName.ToString().ToUpper())))
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 15))
							.ColorAndOpacity(FLinearColor(0.94f, 0.88f, 0.74f, 1.f))
						]
						+ SHorizontalBox::Slot()
						.AutoWidth()
						[
							SNew(SButton)
							.ButtonColorAndOpacity(FLinearColor(0.22f, 0.14f, 0.14f, 0.95f))
							.OnClicked_Lambda([this]() -> FReply
							{
								OnCloseDelegate.ExecuteIfBound();
								return FReply::Handled();
							})
							[
								SNew(STextBlock)
								.Text(FText::FromString(TEXT(" [X] Close ")))
								.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
								.ColorAndOpacity(FLinearColor(0.92f, 0.82f, 0.80f, 1.f))
							]
						]
					]

					// Divider
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.f, 0.f, 0.f, 10.f)
					[
						SNew(SBox)
						.HeightOverride(1.f)
						[
							SNew(SBorder)
							.BorderImage(WhiteBrush)
							.BorderBackgroundColor(FLinearColor(0.35f, 0.30f, 0.22f, 0.8f))
						]
					]

					// Item Rows
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(SBox)
						.MaxDesiredHeight(320.f)
						[
							SNew(SScrollBox)
							+ SScrollBox::Slot()
							[
								SAssignNew(ItemListBox, SVerticalBox)
							]
						]
					]

					// Footer actions
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.f, 14.f, 0.f, 0.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot()
						.FillWidth(1.f)
						.Padding(0.f, 0.f, 6.f, 0.f)
						[
							SNew(SButton)
							.ButtonColorAndOpacity(FLinearColor(0.24f, 0.21f, 0.14f, 0.98f))
							.OnClicked_Lambda([this]() -> FReply
							{
								OnTakeAllDelegate.ExecuteIfBound();
								return FReply::Handled();
							})
							[
								SNew(STextBlock)
								.Justification(ETextJustify::Center)
								.Text(FText::FromString(TEXT("[R] Take All")))
								.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
								.ColorAndOpacity(FLinearColor(0.98f, 0.91f, 0.68f, 1.f))
							]
						]
						+ SHorizontalBox::Slot()
						.FillWidth(1.f)
						.Padding(6.f, 0.f, 0.f, 0.f)
						[
							SNew(SButton)
							.ButtonColorAndOpacity(FLinearColor(0.16f, 0.20f, 0.24f, 0.98f))
							.OnClicked_Lambda([this]() -> FReply
							{
								OnTakeCurrenciesDelegate.ExecuteIfBound();
								return FReply::Handled();
							})
							[
								SNew(STextBlock)
								.Justification(ETextJustify::Center)
								.Text(FText::FromString(TEXT("[Z] Coin / Cores")))
								.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
								.ColorAndOpacity(FLinearColor(0.76f, 0.90f, 0.98f, 1.f))
							]
						]
					]

					// Hint line
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.f, 8.f, 0.f, 0.f)
					[
						SNew(STextBlock)
						.Justification(ETextJustify::Center)
						.Text(FText::FromString(TEXT("Click item to take   |   [R] Take All   |   [Z] Coin/Cores   |   [X / Esc] Close")))
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
						.ColorAndOpacity(FLinearColor(0.65f, 0.63f, 0.58f, 0.9f))
					]
				]
			]
		]
	];

	RefreshItems();
}

void SAshenLootMenuWidget::RefreshItems()
{
	if (!ItemListBox.IsValid())
	{
		return;
	}
	ItemListBox->ClearChildren();

	const UAshenLootComponent* Comp = LootComp.Get();
	if (!Comp || !Comp->HasAnyLoot())
	{
		ItemListBox->AddSlot()
		.AutoHeight()
		.Padding(0.f, 16.f)
		[
			SNew(STextBlock)
			.Justification(ETextJustify::Center)
			.Text(FText::FromString(TEXT("[ EMPTY ]")))
			.Font(FCoreStyle::GetDefaultFontStyle("Italic", 12))
			.ColorAndOpacity(FLinearColor(0.55f, 0.54f, 0.50f, 0.9f))
		];
		return;
	}

	const TArray<FAshenLootItem>& Items = Comp->GetLootItems();
	for (int32 i = 0; i < Items.Num(); ++i)
	{
		const FAshenLootItem& Item = Items[i];
		const int32 CapturedEntryId = Item.EntryId;
		const FString Badge = GetCategoryBadge(Item.Category);
		const FLinearColor BadgeCol = GetCategoryColor(Item.Category);
		const FString QtyStr = (Item.Quantity > 1) ? FString::Printf(TEXT("  x%d"), Item.Quantity) : FString();
		const FString ValStr = (Item.ValueCoin > 0) ? FString::Printf(TEXT("%dg"), Item.ValueCoin * Item.Quantity) : FString();

		ItemListBox->AddSlot()
		.AutoHeight()
		.Padding(0.f, 3.f)
		[
			SNew(SButton)
			.ButtonColorAndOpacity(FLinearColor(0.11f, 0.11f, 0.13f, 0.96f))
			.ContentPadding(FMargin(10.f, 7.f))
			.OnClicked_Lambda([this, CapturedEntryId]() -> FReply
			{
				OnTakeItemDelegate.ExecuteIfBound(CapturedEntryId);
				return FReply::Handled();
			})
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(0.f, 0.f, 10.f, 0.f)
				[
					SNew(STextBlock)
					.Text(FText::FromString(Badge))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
					.ColorAndOpacity(BadgeCol)
				]
				+ SHorizontalBox::Slot()
				.FillWidth(1.f)
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(FText::FromString(Item.DisplayName.ToString() + QtyStr))
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 11))
					.ColorAndOpacity(FLinearColor(0.93f, 0.92f, 0.89f, 1.f))
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(FText::FromString(ValStr))
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
					.ColorAndOpacity(FLinearColor(0.86f, 0.76f, 0.44f, 0.95f))
				]
			]
		];
	}
}

FReply SAshenLootMenuWidget::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::R)
	{
		OnTakeAllDelegate.ExecuteIfBound();
		return FReply::Handled();
	}
	if (Key == EKeys::Z)
	{
		OnTakeCurrenciesDelegate.ExecuteIfBound();
		return FReply::Handled();
	}
	if (Key == EKeys::Escape || Key == EKeys::X || Key == EKeys::Tab)
	{
		OnCloseDelegate.ExecuteIfBound();
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

FString SAshenLootMenuWidget::GetCategoryBadge(EAshenLootCategory Cat)
{
	switch (Cat)
	{
	case EAshenLootCategory::Coin:        return TEXT("[COIN]");
	case EAshenLootCategory::MonsterCore: return TEXT("[CORE]");
	case EAshenLootCategory::Crystal:     return TEXT("[CRYS]");
	case EAshenLootCategory::Weapon:      return TEXT("[WEAP]");
	case EAshenLootCategory::Armor:       return TEXT("[GEAR]");
	case EAshenLootCategory::Trophy:      return TEXT("[TRPH]");
	case EAshenLootCategory::Consumable:  return TEXT("[CONS]");
	default:                              return TEXT("[MAT]");
	}
}

FLinearColor SAshenLootMenuWidget::GetCategoryColor(EAshenLootCategory Cat)
{
	switch (Cat)
	{
	case EAshenLootCategory::Coin:        return FLinearColor(0.96f, 0.82f, 0.34f, 1.f);
	case EAshenLootCategory::MonsterCore: return FLinearColor(0.95f, 0.42f, 0.35f, 1.f);
	case EAshenLootCategory::Crystal:     return FLinearColor(0.45f, 0.82f, 0.98f, 1.f);
	case EAshenLootCategory::Weapon:      return FLinearColor(0.86f, 0.86f, 0.90f, 1.f);
	case EAshenLootCategory::Armor:       return FLinearColor(0.72f, 0.78f, 0.62f, 1.f);
	default:                              return FLinearColor(0.74f, 0.68f, 0.58f, 1.f);
	}
}
