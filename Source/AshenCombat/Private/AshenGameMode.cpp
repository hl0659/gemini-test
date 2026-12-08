// Copyright Ashen Spire. All Rights Reserved.

#include "AshenGameMode.h"
#include "AshenCharacter.h"
#include "AshenCombatComponent.h"
#include "AshenEnemyCharacter.h"
#include "AshenHUD.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"

AAshenGameMode::AAshenGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	DefaultPawnClass = AAshenCharacter::StaticClass();
	HUDClass = AAshenHUD::StaticClass();
}

void AAshenGameMode::EnsureDuelWaveData()
{
	if (!DuelWaveData)
	{
		DuelWaveData = NewObject<UAshenDuelWaveDataAsset>(this, TEXT("DefaultDuelWaveData"));
	}
}

AAshenEnemyCharacter* AAshenGameMode::FindOrSpawnDuelist()
{
	if (ActiveDuelist.IsValid())
	{
		return ActiveDuelist.Get();
	}

	if (!GetWorld())
	{
		return nullptr;
	}

	for (TActorIterator<AAshenEnemyCharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsTrainingDummy())
		{
			continue;
		}
		ActiveDuelist = *It;
		return ActiveDuelist.Get();
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	ActiveDuelist = GetWorld()->SpawnActor<AAshenEnemyCharacter>(
		AAshenEnemyCharacter::StaticClass(),
		FVector(0.f, 60.f, 94.f),
		FRotator(0.f, -90.f, 0.f),
		Params
	);
	return ActiveDuelist.Get();
}

void AAshenGameMode::BeginPlay()
{
	Super::BeginPlay();

	EnsureDuelWaveData();
	FindOrSpawnDuelist();
	StartWave(0, false);
}

void AAshenGameMode::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (BannerTimer > 0.f)
	{
		BannerTimer = FMath::Max(0.f, BannerTimer - DeltaTime);
	}

	if (GauntletState == EAshenGauntletState::WaveActive)
	{
		if (ActiveDuelist.IsValid() && ActiveDuelist->IsDefeated())
		{
			OnCurrentWaveDefeated();
		}
	}
	else if (GauntletState == EAshenGauntletState::WaveTransition)
	{
		TransitionTimer -= DeltaTime;
		if (TransitionTimer <= 0.f)
		{
			StartWave(CurrentWaveIndex + 1, true);
		}
	}
}

void AAshenGameMode::OnCurrentWaveDefeated()
{
	EnsureDuelWaveData();
	const int32 TotalWaves = GetTotalWaves();
	if (CurrentWaveIndex + 1 < TotalWaves)
	{
		GauntletState = EAshenGauntletState::WaveTransition;
		TransitionTimer = DuelWaveData ? FMath::Max(0.05f, DuelWaveData->WaveTransitionDelaySeconds) : 2.2f;
		BannerTimer = TransitionTimer;
	}
	else
	{
		GauntletState = EAshenGauntletState::GauntletVictory;
		TransitionTimer = 0.f;
		BannerTimer = 0.f;
	}
}

void AAshenGameMode::StartWave(int32 WaveIndex, bool bForceRespawn)
{
	EnsureDuelWaveData();
	const int32 TotalWaves = GetTotalWaves();
	if (TotalWaves <= 0)
	{
		return;
	}

	CurrentWaveIndex = FMath::Clamp(WaveIndex, 0, TotalWaves - 1);
	GauntletState = EAshenGauntletState::WaveActive;
	TransitionTimer = 0.f;
	BannerTimer = DuelWaveData ? DuelWaveData->WaveBannerDurationSeconds : 3.0f;

	AAshenEnemyCharacter* Duelist = FindOrSpawnDuelist();
	const FAshenDuelWaveConfig* Config = DuelWaveData->GetWaveConfig(CurrentWaveIndex);
	if (Duelist && Config)
	{
		if (bForceRespawn || Duelist->IsDefeated() || CurrentWaveIndex > 0)
		{
			Duelist->RespawnForNewDuel();
		}
		Duelist->ApplyWaveConfig(*Config, Config->WaveNumber);
	}
}

void AAshenGameMode::ResetPlayerKnightForDuel()
{
	if (!GetWorld())
	{
		return;
	}

	if (AAshenCharacter* Knight = Cast<AAshenCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0)))
	{
		if (UAshenCombatComponent* Combat = Knight->GetCombatComponent())
		{
			Combat->ResetCombatState();
		}
		return;
	}

	for (TActorIterator<AAshenCharacter> It(GetWorld()); It; ++It)
	{
		if (UAshenCombatComponent* Combat = It->GetCombatComponent())
		{
			Combat->ResetCombatState();
		}
		break;
	}
}

void AAshenGameMode::RestartCurrentWave()
{
	ResetPlayerKnightForDuel();
	StartWave(CurrentWaveIndex, true);
}

void AAshenGameMode::RestartGauntlet()
{
	ResetPlayerKnightForDuel();
	StartWave(0, true);
}

const FAshenDuelWaveConfig* AAshenGameMode::GetCurrentWaveConfig() const
{
	return DuelWaveData ? DuelWaveData->GetWaveConfig(CurrentWaveIndex) : nullptr;
}
