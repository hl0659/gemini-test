// Copyright Ashen Spire. All Rights Reserved.

#include "AshenTestRoomGameMode.h"
#include "AshenAIController.h"
#include "AshenAttributeSet.h"
#include "AshenCharacter.h"
#include "AshenCombatComponent.h"
#include "AshenCombatDirectorSubsystem.h"
#include "AshenCombatModule.h"
#include "AshenEnemyArchetype.h"
#include "AshenEnemyCharacter.h"
#include "AshenHUD.h"
#include "AshenTrainingDummy.h"
#include "EngineUtils.h"
#include "GameFramework/Controller.h"

const FVector AAshenTestRoomGameMode::StationDPadLocation(420.f, -460.f, 0.f);
const FVector AAshenTestRoomGameMode::StationEPadLocation(420.f,  460.f, 0.f);

AAshenTestRoomGameMode::AAshenTestRoomGameMode()
{
	PrimaryActorTick.bCanEverTick = false;
	DefaultPawnClass = AAshenCharacter::StaticClass();
	HUDClass = AAshenHUD::StaticClass();
}

void AAshenTestRoomGameMode::BeginPlay()
{
	Super::BeginPlay();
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
	Knight->OnDungeonInputAction.AddUObject(this, &AAshenTestRoomGameMode::HandleTestRoomInputAction, TWeakObjectPtr<AAshenCharacter>(Knight));
}

AAshenCharacter* AAshenTestRoomGameMode::FindPrimaryTestRoomPlayer() const
{
	for (const TWeakObjectPtr<AAshenCharacter>& Entry : BoundKnights)
	{
		if (AAshenCharacter* K = Entry.Get())
		{
			return K;
		}
	}
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<AAshenCharacter> It(World); It; ++It)
		{
			if (*It)
			{
				return *It;
			}
		}
	}
	return nullptr;
}

void AAshenTestRoomGameMode::HandleTestRoomInputAction(EAshenDungeonInputAction Action, TWeakObjectPtr<AAshenCharacter> ActingKnight)
{
	if (Action == EAshenDungeonInputAction::QuickReset)
	{
		ResetTestRoom();
	}
	else if (Action == EAshenDungeonInputAction::ShrineSwapLoadout)
	{
		StartLive1v1Duel();
	}
	else if (Action == EAshenDungeonInputAction::ShrineRerollSeed)
	{
		StartLive1v3Party();
	}
	else if (Action == EAshenDungeonInputAction::GoblinPreview)
	{
		StartLiveGoblinPreview(ActiveArenaMode == EAshenTestRoomArenaMode::Goblin1v1);
	}
	else if (Action == EAshenDungeonInputAction::ShrineInteract)
	{
		const AAshenCharacter* Knight = ActingKnight.IsValid() ? ActingKnight.Get() : FindPrimaryTestRoomPlayer();
		if (Knight)
		{
			const FVector Loc = Knight->GetActorLocation();
			const float DistD = FVector::Dist2D(Loc, StationDPadLocation);
			const float DistE = FVector::Dist2D(Loc, StationEPadLocation);
			if (DistD <= ArenaPadTriggerRadiusCm && DistD <= DistE)
			{
				StartLive1v1Duel();
			}
			else if (DistE <= ArenaPadTriggerRadiusCm)
			{
				StartLive1v3Party();
			}
		}
	}
}

void AAshenTestRoomGameMode::ClearLiveArenaEnemies()
{
	for (const TWeakObjectPtr<AAshenEnemyCharacter>& WeakEnemy : SpawnedArenaEnemies)
	{
		if (AAshenEnemyCharacter* Enemy = WeakEnemy.Get())
		{
			if (AController* Ctrl = Enemy->GetController())
			{
				Ctrl->UnPossess();
				Ctrl->Destroy();
			}
			Enemy->Destroy();
		}
	}
	SpawnedArenaEnemies.Reset();
	ActiveArenaMode = EAshenTestRoomArenaMode::None;
}

AAshenEnemyCharacter* AAshenTestRoomGameMode::SpawnArenaEnemy(
	const TCHAR* ArchetypePath, const FVector& Loc, const FRotator& Rot,
	FName SquadId, const FAshenSquadConfig& SquadCfg, AAshenCharacter* TargetPlayer)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}
	UAshenEnemyArchetype* Arch = LoadObject<UAshenEnemyArchetype>(nullptr, ArchetypePath);
	if (!Arch)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenTestRoomGameMode: missing required archetype '%s' (run tools/ue5_build_enemy_ai_assets.py)."), ArchetypePath);
		return nullptr;
	}

	const FTransform SpawnTM(Rot, Loc);
	AAshenEnemyCharacter* Enemy = World->SpawnActorDeferred<AAshenEnemyCharacter>(
		AAshenEnemyCharacter::StaticClass(),
		SpawnTM,
		nullptr,
		nullptr,
		ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	if (!Enemy)
	{
		return nullptr;
	}
	// Apply archetype BEFORE BeginPlay so VisualProfile creatures (e.g. Goblin) never touch MetaHuman/Mutable!
	Enemy->ApplyArchetype(Arch, 0);
	Enemy->FinishSpawning(SpawnTM);
	if (AAshenAIController* AI = Cast<AAshenAIController>(Enemy->GetController()))
	{
		AI->SetRequireLineOfSightToAggro(false);
		AI->SetSquad(SquadId, SquadCfg);
		AI->AlertAggro(false, TargetPlayer);
	}
	SpawnedArenaEnemies.Add(Enemy);
	return Enemy;
}

bool AAshenTestRoomGameMode::StartLive1v1Duel()
{
	ClearLiveArenaEnemies();
	AAshenCharacter* Player = FindPrimaryTestRoomPlayer();

	FAshenSquadConfig SquadCfg;
	SquadCfg.Policy = EAshenTokenPolicy::PerTargetPool;
	SquadCfg.MaxConcurrentAttackers = 2;
	SquadCfg.MaxConcurrentHeavy = 1;
	SquadCfg.MaxConcurrentSpecial = 1;

	const FVector SpawnLoc(820.f, -240.f, 96.f);
	const FRotator SpawnRot(0.f, 180.f, 0.f);
	AAshenEnemyCharacter* Duelist = SpawnArenaEnemy(UAshenEnemyArchetype::FrontlinerPath, SpawnLoc, SpawnRot, FName(TEXT("TestRoom_1v1")), SquadCfg, Player);
	if (!Duelist)
	{
		return false;
	}
	ActiveArenaMode = EAshenTestRoomArenaMode::Duel1v1;
	return true;
}

bool AAshenTestRoomGameMode::StartLive1v3Party()
{
	ClearLiveArenaEnemies();
	AAshenCharacter* Player = FindPrimaryTestRoomPlayer();

	FAshenSquadConfig SquadCfg;
	SquadCfg.Policy = EAshenTokenPolicy::PerTargetPool;
	SquadCfg.MaxConcurrentAttackers = 2;
	SquadCfg.MaxConcurrentHeavy = 1;
	SquadCfg.MaxConcurrentSpecial = 1;

	const FName SquadId(TEXT("TestRoom_1v3"));
	const FRotator FaceWest(0.f, 180.f, 0.f);
	AAshenEnemyCharacter* Front = SpawnArenaEnemy(UAshenEnemyArchetype::FrontlinerPath,   FVector(760.f, -150.f, 96.f), FaceWest, SquadId, SquadCfg, Player);
	AAshenEnemyCharacter* Skirm = SpawnArenaEnemy(UAshenEnemyArchetype::SkirmisherPath,   FVector(760.f,  170.f, 96.f), FaceWest, SquadId, SquadCfg, Player);
	AAshenEnemyCharacter* Mage  = SpawnArenaEnemy(UAshenEnemyArchetype::FireballMagePath, FVector(1040.f,   0.f, 96.f), FaceWest, SquadId, SquadCfg, Player);
	if (!Front || !Skirm || !Mage)
	{
		ClearLiveArenaEnemies();
		return false;
	}
	ActiveArenaMode = EAshenTestRoomArenaMode::Party1v3;
	return true;
}

bool AAshenTestRoomGameMode::StartLiveGoblinPreview(bool bPackOfThree)
{
	ClearLiveArenaEnemies();
	AAshenCharacter* Player = FindPrimaryTestRoomPlayer();

	FAshenSquadConfig SquadCfg;
	SquadCfg.Policy = EAshenTokenPolicy::PerTargetPool;
	SquadCfg.MaxConcurrentAttackers = 2;
	SquadCfg.MaxConcurrentHeavy = 1;
	SquadCfg.MaxConcurrentSpecial = 1;

	const FName SquadId(bPackOfThree ? TEXT("TestRoom_Goblin1v3") : TEXT("TestRoom_Goblin1v1"));
	const FRotator FaceWest(0.f, 180.f, 0.f);
	if (bPackOfThree)
	{
		AAshenEnemyCharacter* G1 = SpawnArenaEnemy(UAshenEnemyArchetype::GoblinSwarmerPath, FVector(740.f, -180.f, 75.f), FaceWest, SquadId, SquadCfg, Player);
		AAshenEnemyCharacter* G2 = SpawnArenaEnemy(UAshenEnemyArchetype::GoblinSwarmerPath, FVector(780.f,    0.f, 75.f), FaceWest, SquadId, SquadCfg, Player);
		AAshenEnemyCharacter* G3 = SpawnArenaEnemy(UAshenEnemyArchetype::GoblinSwarmerPath, FVector(740.f,  180.f, 75.f), FaceWest, SquadId, SquadCfg, Player);
		if (!G1 || !G2 || !G3)
		{
			ClearLiveArenaEnemies();
			return false;
		}
		ActiveArenaMode = EAshenTestRoomArenaMode::Goblin1v3;
		return true;
	}

	AAshenEnemyCharacter* Goblin = SpawnArenaEnemy(UAshenEnemyArchetype::GoblinSwarmerPath, FVector(800.f, -200.f, 75.f), FaceWest, SquadId, SquadCfg, Player);
	if (!Goblin)
	{
		return false;
	}
	ActiveArenaMode = EAshenTestRoomArenaMode::Goblin1v1;
	return true;
}

int32 AAshenTestRoomGameMode::GetSpawnedArenaEnemyCount() const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<AAshenEnemyCharacter>& WeakEnemy : SpawnedArenaEnemies)
	{
		if (WeakEnemy.IsValid())
		{
			Count++;
		}
	}
	return Count;
}

int32 AAshenTestRoomGameMode::GetAliveArenaEnemyCount() const
{
	int32 Alive = 0;
	for (const TWeakObjectPtr<AAshenEnemyCharacter>& WeakEnemy : SpawnedArenaEnemies)
	{
		if (const AAshenEnemyCharacter* Enemy = WeakEnemy.Get())
		{
			if (!Enemy->IsDefeated())
			{
				Alive++;
			}
		}
	}
	return Alive;
}

void AAshenTestRoomGameMode::GetArenaHUDLines(const AAshenCharacter* Knight, FString& OutHeaderLine, FString& OutPadPrompt) const
{
	OutPadPrompt.Empty();
	const int32 Alive = GetAliveArenaEnemyCount();
	const int32 Total = GetSpawnedArenaEnemyCount();
	if (ActiveArenaMode == EAshenTestRoomArenaMode::Duel1v1 && Total > 0)
	{
		OutHeaderLine = FString::Printf(TEXT("TEST ROOM ARENA: 1v1 DUEL (%d/%d ALIVE)  |  [V] 1v1  [N] 1v3 Party  [G] Reset"), Alive, Total);
	}
	else if (ActiveArenaMode == EAshenTestRoomArenaMode::Party1v3 && Total > 0)
	{
		OutHeaderLine = FString::Printf(TEXT("TEST ROOM ARENA: 1v3 RPG PARTY (%d/%d ALIVE)  |  [V] 1v1  [N] 1v3 Party  [B] Goblin  [G] Reset"), Alive, Total);
	}
	else if ((ActiveArenaMode == EAshenTestRoomArenaMode::Goblin1v1 || ActiveArenaMode == EAshenTestRoomArenaMode::Goblin1v3) && Total > 0)
	{
		OutHeaderLine = FString::Printf(TEXT("TEST ROOM ARENA: %s (%d/%d ALIVE)  |  [B] Cycle 1v1/1v3 Goblin  [V] Knight  [N] Party  [G] Reset"),
			ActiveArenaMode == EAshenTestRoomArenaMode::Goblin1v3 ? TEXT("1v3 GOBLIN PACK") : TEXT("1v1 GOBLIN"), Alive, Total);
	}
	else
	{
		OutHeaderLine = TEXT("TEST ROOM ARENAS:  [V] 1v1 Knight  |  [N] 1v3 Party  |  [B] Floor 1 Goblin (1v1/1v3)  |  [G] Reset");
	}

	if (Knight)
	{
		const FVector Loc = Knight->GetActorLocation();
		const float DistD = FVector::Dist2D(Loc, StationDPadLocation);
		const float DistE = FVector::Dist2D(Loc, StationEPadLocation);
		if (DistD <= ArenaPadTriggerRadiusCm && DistD <= DistE)
		{
			OutPadPrompt = TEXT("[X] START STATION D: 1v1 LIVE DUEL (RIVAL KNIGHT)");
		}
		else if (DistE <= ArenaPadTriggerRadiusCm)
		{
			OutPadPrompt = TEXT("[X] START STATION E: 1v3 RPG PARTY (FRONTLINER + SKIRMISHER + FIREBALL MAGE)");
		}
	}
}

void AAshenTestRoomGameMode::ResetTestRoom()
{
	ClearLiveArenaEnemies();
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
