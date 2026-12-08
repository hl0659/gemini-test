// Copyright Ashen Spire. All Rights Reserved.

#include "AshenTestRoomGameMode.h"
#include "AshenCharacter.h"
#include "AshenCombatComponent.h"
#include "AshenHUD.h"
#include "AshenTrainingDummy.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"

AAshenTestRoomGameMode::AAshenTestRoomGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	DefaultPawnClass = AAshenCharacter::StaticClass();
	HUDClass = AAshenHUD::StaticClass();
}

void AAshenTestRoomGameMode::BeginPlay()
{
	// Skip AAshenGameMode::BeginPlay() so NO Gauntlet wave duelist is spawned in the Combat Test Room!
	AGameModeBase::BeginPlay();
	DuelWaveData = nullptr;
	EnsurePlayerBound();
}

void AAshenTestRoomGameMode::Tick(float DeltaTime)
{
	AGameModeBase::Tick(DeltaTime);
	EnsurePlayerBound();
}

void AAshenTestRoomGameMode::EnsurePlayerBound()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	AAshenCharacter* Knight = Cast<AAshenCharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
	if (!Knight)
	{
		for (TActorIterator<AAshenCharacter> It(World); It; ++It)
		{
			Knight = *It;
			break;
		}
	}

	if (Knight && Knight != BoundKnight.Get())
	{
		if (BoundKnight.IsValid())
		{
			BoundKnight->OnDungeonInputAction.RemoveAll(this);
		}
		BoundKnight = Knight;
		BoundKnight->OnDungeonInputAction.AddUObject(this, &AAshenTestRoomGameMode::HandleTestRoomInputAction);
	}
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
	ResetPlayerKnightForDuel();
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<AAshenTrainingDummy> It(World); It; ++It)
		{
			It->ResetToStation();
		}
	}
}
