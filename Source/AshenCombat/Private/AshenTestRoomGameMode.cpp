// Copyright Ashen Spire. All Rights Reserved.

#include "AshenTestRoomGameMode.h"
#include "AshenAttributeSet.h"
#include "AshenCharacter.h"
#include "AshenCombatComponent.h"
#include "AshenHUD.h"
#include "AshenTrainingDummy.h"
#include "EngineUtils.h"
#include "GameFramework/Controller.h"

AAshenTestRoomGameMode::AAshenTestRoomGameMode()
{
	PrimaryActorTick.bCanEverTick = false;
	DefaultPawnClass = AAshenCharacter::StaticClass();
	HUDClass = AAshenHUD::StaticClass();
}

void AAshenTestRoomGameMode::BeginPlay()
{
	// Skip AAshenGameMode::BeginPlay() so NO Gauntlet wave duelist is spawned in the Combat Test Room!
	AGameModeBase::BeginPlay();
	DuelWaveData = nullptr;
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<AAshenCharacter> It(World); It; ++It)
		{
			BindPlayerCharacter(*It);
		}
	}
}

void AAshenTestRoomGameMode::RestartPlayer(AController* NewPlayer)
{
	Super::RestartPlayer(NewPlayer);
	if (NewPlayer)
	{
		BindPlayerCharacter(Cast<AAshenCharacter>(NewPlayer->GetPawn()));
	}
}

void AAshenTestRoomGameMode::BindPlayerCharacter(AAshenCharacter* Knight)
{
	if (!Knight)
	{
		return;
	}
	BoundKnights.RemoveAll([](const TWeakObjectPtr<AAshenCharacter>& Entry) { return !Entry.IsValid(); });
	for (const TWeakObjectPtr<AAshenCharacter>& Entry : BoundKnights)
	{
		if (Entry.Get() == Knight)
		{
			return;
		}
	}
	BoundKnights.Add(Knight);
	Knight->OnDungeonInputAction.AddUObject(this, &AAshenTestRoomGameMode::HandleTestRoomInputAction);
}

void AAshenTestRoomGameMode::HandleTestRoomInputAction(EAshenDungeonInputAction Action)
{
	if (Action == EAshenDungeonInputAction::QuickReset)
	{
		ResetTestRoom();
	}
}

void AAshenTestRoomGameMode::ResetTestRoom()
{
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<AAshenCharacter> It(World); It; ++It)
		{
			AAshenCharacter* Knight = *It;
			if (!Knight)
			{
				continue;
			}
			if (UAshenAttributeSet* Attr = Knight->GetAttributeSet())
			{
				Attr->SetHealth(Attr->GetMaxHealth());
				Attr->SetStamina(Attr->GetMaxStamina());
				Attr->SetMana(Attr->GetMaxMana());
				Attr->SetPosture(Attr->GetMaxPosture());
			}
			if (UAshenCombatComponent* Combat = Knight->GetCombatComponent())
			{
				Combat->ResetCombatState();
			}
		}
		for (TActorIterator<AAshenTrainingDummy> It(World); It; ++It)
		{
			It->ResetToStation();
		}
	}
}
