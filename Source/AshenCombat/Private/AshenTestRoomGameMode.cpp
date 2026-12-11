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
#include "AshenGoreTypes.h"
#include "AshenHUD.h"
#include "AshenLootTypes.h"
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
		if (UAshenCombatDirectorSubsystem* Director = World->GetSubsystem<UAshenCombatDirectorSubsystem>())
		{
			ReinforceDelegateHandle = Director->OnSquadReinforcementsRequested.AddUObject(
				this, &AAshenTestRoomGameMode::HandleSquadReinforcementsRequested);
		}
	}
}

void AAshenTestRoomGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		if (UAshenCombatDirectorSubsystem* Director = World->GetSubsystem<UAshenCombatDirectorSubsystem>())
		{
			Director->OnSquadReinforcementsRequested.Remove(ReinforceDelegateHandle);
		}
	}
	ReinforceDelegateHandle.Reset();
	Super::EndPlay(EndPlayReason);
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
		if (ActiveArenaMode == EAshenTestRoomArenaMode::Troll1v1)
		{
			StartLiveTrollWarband(1347);
		}
		else if (ActiveArenaMode == EAshenTestRoomArenaMode::TrollWarband)
		{
			StartLiveGoblinPreview(false);
		}
		else if (ActiveArenaMode == EAshenTestRoomArenaMode::Goblin1v1)
		{
			StartLiveGoblinPreview(true);
		}
		else if (ActiveArenaMode == EAshenTestRoomArenaMode::Goblin1v3)
		{
			StartLiveGoblinPack(8, 1337);
		}
		else if (ActiveArenaMode == EAshenTestRoomArenaMode::GoblinPack8)
		{
			StartLiveGoblinPack(12, 1341);
		}
		else
		{
			StartLiveTroll1v1(1343);
		}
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
	// Sweep prior-round severed gibs & dropped weapons so resetting / cycling arenas starts on a clean floor.
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<AAshenSeveredGibActor> It(World); It; ++It)
		{
			if (*It) { It->Destroy(); }
		}
		for (TActorIterator<AAshenDroppedWeaponPickup> It(World); It; ++It)
		{
			if (*It) { It->Destroy(); }
		}
		if (!ActiveArenaSquadId.IsNone())
		{
			if (UAshenCombatDirectorSubsystem* Director = World->GetSubsystem<UAshenCombatDirectorSubsystem>())
			{
				Director->ResetSquad(ActiveArenaSquadId);
			}
		}
	}
	ActiveArenaSquadId = NAME_None;
	ActiveArenaMode = EAshenTestRoomArenaMode::None;
}

AAshenEnemyCharacter* AAshenTestRoomGameMode::SpawnArenaEnemy(
	const TCHAR* ArchetypePath, const FVector& Loc, const FRotator& Rot,
	FName SquadId, const FAshenSquadConfig& SquadCfg, AAshenCharacter* TargetPlayer,
	int32 WeaponVariantIdx, int32 EnemySeed)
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
	// Apply weapon variant & archetype BEFORE BeginPlay so VisualProfile creatures (e.g. Goblin) never touch MetaHuman/Mutable!
	Enemy->SetWeaponVariantIndex(WeaponVariantIdx);
	Enemy->ApplyArchetype(Arch, 0);
	Enemy->FinishSpawning(SpawnTM);
	if (AAshenAIController* AI = Cast<AAshenAIController>(Enemy->GetController()))
	{
		AI->SetAISeed(EnemySeed);
		AI->SetHomeArea(FVector::ZeroVector, 1080.f);
		AI->SetRequireLineOfSightToAggro(false);
		AI->SetSquad(SquadId, SquadCfg);
		AI->AlertAggro(false, TargetPlayer);
	}
	SpawnedArenaEnemies.Add(Enemy);
	return Enemy;
}

void AAshenTestRoomGameMode::HandleSquadReinforcementsRequested(FName SquadId, const FVector& RallyLocation, int32 RequestedCount, int32 EncounterSeed)
{
	if (SquadId.IsNone() || SquadId != ActiveArenaSquadId || RequestedCount <= 0)
	{
		return;
	}
	if (ActiveArenaMode != EAshenTestRoomArenaMode::Goblin1v3
		&& ActiveArenaMode != EAshenTestRoomArenaMode::GoblinPack8
		&& ActiveArenaMode != EAshenTestRoomArenaMode::GoblinPack12)
	{
		return;
	}
	AAshenCharacter* Player = FindPrimaryTestRoomPlayer();
	FAshenSquadConfig SquadCfg;
	SquadCfg.Policy = EAshenTokenPolicy::PerTargetPool;
	SquadCfg.SharedEncounterCapSolo = 2;
	SquadCfg.SharedEncounterCapCoop = 3;
	SquadCfg.EncounterSeed = EncounterSeed;
	if (UWorld* World = GetWorld())
	{
		if (UAshenCombatDirectorSubsystem* Director = World->GetSubsystem<UAshenCombatDirectorSubsystem>())
		{
			// Preserve the squad's original config (EncounterSeed, MaxConcurrent*) without clobbering it (S5).
			Director->GetSquadConfig(SquadId, SquadCfg);
		}
	}

	const FRotator FaceWest(0.f, 180.f, 0.f);
	for (int32 i = 0; i < RequestedCount; ++i)
	{
		const float OffsetY = (static_cast<float>(i) - 0.5f * static_cast<float>(RequestedCount - 1)) * 130.f;
		FVector Loc(FMath::Clamp(RallyLocation.X, -980.f, 980.f), FMath::Clamp(RallyLocation.Y + OffsetY, -980.f, 980.f), 75.f);
		SpawnArenaEnemy(UAshenEnemyArchetype::GoblinSwarmerPath, Loc, FaceWest, SquadId, SquadCfg, Player, i + 1, EncounterSeed + i * 17);
	}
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
	SquadCfg.SharedEncounterCapSolo = 2;
	SquadCfg.SharedEncounterCapCoop = 3;
	SquadCfg.EncounterSeed = bPackOfThree ? 1339 : 1337;
	ActiveArenaSquadId = SquadId;
	const FRotator FaceWest(0.f, 180.f, 0.f);
	if (bPackOfThree)
	{
		AAshenEnemyCharacter* G1 = SpawnArenaEnemy(UAshenEnemyArchetype::GoblinSwarmerPath, FVector(740.f, -180.f, 75.f), FaceWest, SquadId, SquadCfg, Player, 0, 1337);
		AAshenEnemyCharacter* G2 = SpawnArenaEnemy(UAshenEnemyArchetype::GoblinSwarmerPath, FVector(740.f,  180.f, 75.f), FaceWest, SquadId, SquadCfg, Player, 1, 1354);
		AAshenEnemyCharacter* G3 = SpawnArenaEnemy(UAshenEnemyArchetype::GoblinShamanPath,  FVector(960.f,    0.f, 75.f), FaceWest, SquadId, SquadCfg, Player, 0, 1371);
		if (!G1 || !G2 || !G3)
		{
			ClearLiveArenaEnemies();
			return false;
		}
		ActiveArenaMode = EAshenTestRoomArenaMode::Goblin1v3;
		return true;
	}

	AAshenEnemyCharacter* Goblin = SpawnArenaEnemy(UAshenEnemyArchetype::GoblinSwarmerPath, FVector(800.f, -200.f, 75.f), FaceWest, SquadId, SquadCfg, Player, 0, 1337);
	if (!Goblin)
	{
		ActiveArenaSquadId = NAME_None;
		return false;
	}
	ActiveArenaMode = EAshenTestRoomArenaMode::Goblin1v1;
	return true;
}

bool AAshenTestRoomGameMode::StartLiveGoblinPack(int32 PackSize, int32 EncounterSeed)
{
	ClearLiveArenaEnemies();
	AAshenCharacter* Player = FindPrimaryTestRoomPlayer();

	const int32 ClampedSize = FMath::Clamp(PackSize, 3, 12);
	FAshenSquadConfig SquadCfg;
	SquadCfg.Policy = EAshenTokenPolicy::PerTargetPool;
	SquadCfg.MaxConcurrentAttackers = 2;
	SquadCfg.MaxConcurrentHeavy = 1;
	SquadCfg.MaxConcurrentSpecial = 1;
	SquadCfg.SharedEncounterCapSolo = 2;
	SquadCfg.SharedEncounterCapCoop = 3;
	SquadCfg.EncounterSeed = EncounterSeed;

	const FName SquadId = (ClampedSize >= 12) ? FName(TEXT("TestRoom_GoblinPack12")) : FName(TEXT("TestRoom_GoblinPack8"));
	ActiveArenaSquadId = SquadId;
	const FRotator FaceWest(0.f, 180.f, 0.f);

	// Staggered crescent ranks (4 per rank) on the north arena ring; back-rank Shaman(s) rally & lob reckless cinderballs!
	const int32 ShamanCount = (ClampedSize >= 12) ? 2 : 1;
	for (int32 i = 0; i < ClampedSize; ++i)
	{
		const int32 Row = i / 4;
		const int32 Col = i % 4;
		const float PosX = 620.f + Row * 165.f + ((Col == 0 || Col == 3) ? -55.f : 20.f);
		const float PosY = -360.f + Col * 240.f + ((Row % 2 == 0) ? -25.f : 25.f);
		const bool bIsShamanSlot = (i >= ClampedSize - ShamanCount);
		const TCHAR* ArchPath = bIsShamanSlot ? UAshenEnemyArchetype::GoblinShamanPath : UAshenEnemyArchetype::GoblinSwarmerPath;
		AAshenEnemyCharacter* G = SpawnArenaEnemy(
			ArchPath,
			FVector(bIsShamanSlot ? (PosX + 90.f) : PosX, PosY, 75.f),
			FaceWest,
			SquadId,
			SquadCfg,
			Player,
			i,
			EncounterSeed + i * 29);
		if (!G)
		{
			ClearLiveArenaEnemies();
			return false;
		}
	}
	ActiveArenaMode = (ClampedSize >= 12) ? EAshenTestRoomArenaMode::GoblinPack12 : EAshenTestRoomArenaMode::GoblinPack8;
	return true;
}

bool AAshenTestRoomGameMode::StartLiveTroll1v1(int32 EncounterSeed)
{
	ClearLiveArenaEnemies();
	AAshenCharacter* Player = FindPrimaryTestRoomPlayer();

	FAshenSquadConfig SquadCfg;
	SquadCfg.Policy = EAshenTokenPolicy::PerTargetPool;
	SquadCfg.MaxConcurrentAttackers = 1;
	SquadCfg.MaxConcurrentHeavy = 1;
	SquadCfg.MaxConcurrentSpecial = 1;
	SquadCfg.EncounterSeed = EncounterSeed;

	const FName SquadId(TEXT("TestRoom_Troll1v1"));
	ActiveArenaSquadId = SquadId;
	const FRotator FaceWest(0.f, 180.f, 0.f);
	AAshenEnemyCharacter* Troll = SpawnArenaEnemy(UAshenEnemyArchetype::HeavyBrutePath, FVector(840.f, 0.f, 118.f), FaceWest, SquadId, SquadCfg, Player, 0, EncounterSeed);
	if (!Troll)
	{
		ActiveArenaSquadId = NAME_None;
		return false;
	}
	ActiveArenaMode = EAshenTestRoomArenaMode::Troll1v1;
	return true;
}

bool AAshenTestRoomGameMode::StartLiveTrollWarband(int32 EncounterSeed)
{
	ClearLiveArenaEnemies();
	AAshenCharacter* Player = FindPrimaryTestRoomPlayer();

	FAshenSquadConfig SquadCfg;
	SquadCfg.Policy = EAshenTokenPolicy::PerTargetPool;
	SquadCfg.MaxConcurrentAttackers = 2;
	SquadCfg.MaxConcurrentHeavy = 1;
	SquadCfg.MaxConcurrentSpecial = 1;
	SquadCfg.SharedEncounterCapSolo = 2;
	SquadCfg.SharedEncounterCapCoop = 3;
	SquadCfg.EncounterSeed = EncounterSeed;

	const FName SquadId(TEXT("TestRoom_TrollWarband"));
	ActiveArenaSquadId = SquadId;
	const FRotator FaceWest(0.f, 180.f, 0.f);
	AAshenEnemyCharacter* Troll = SpawnArenaEnemy(UAshenEnemyArchetype::HeavyBrutePath,    FVector(820.f,    0.f, 118.f), FaceWest, SquadId, SquadCfg, Player, 0, EncounterSeed);
	AAshenEnemyCharacter* G1    = SpawnArenaEnemy(UAshenEnemyArchetype::GoblinSwarmerPath, FVector(700.f, -230.f,  75.f), FaceWest, SquadId, SquadCfg, Player, 0, EncounterSeed + 17);
	AAshenEnemyCharacter* G2    = SpawnArenaEnemy(UAshenEnemyArchetype::GoblinSwarmerPath, FVector(700.f,  230.f,  75.f), FaceWest, SquadId, SquadCfg, Player, 1, EncounterSeed + 34);
	AAshenEnemyCharacter* G3    = SpawnArenaEnemy(UAshenEnemyArchetype::GoblinSwarmerPath, FVector(920.f, -210.f,  75.f), FaceWest, SquadId, SquadCfg, Player, 0, EncounterSeed + 51);
	AAshenEnemyCharacter* Sham  = SpawnArenaEnemy(UAshenEnemyArchetype::GoblinShamanPath,  FVector(1040.f, 160.f,  75.f), FaceWest, SquadId, SquadCfg, Player, 0, EncounterSeed + 68);
	if (!Troll || !G1 || !G2 || !G3 || !Sham)
	{
		ClearLiveArenaEnemies();
		return false;
	}
	ActiveArenaMode = EAshenTestRoomArenaMode::TrollWarband;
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
	else if ((ActiveArenaMode == EAshenTestRoomArenaMode::Troll1v1
		|| ActiveArenaMode == EAshenTestRoomArenaMode::TrollWarband) && Total > 0)
	{
		const TCHAR* ModeLabel = (ActiveArenaMode == EAshenTestRoomArenaMode::TrollWarband)
			? TEXT("TROLL + GOBLIN WARBAND (1 TROLL + 3 SWARMERS + 1 SHAMAN)")
			: TEXT("1v1 HIGHLAND TROLL (HEAVY BRUTE)");
		OutHeaderLine = FString::Printf(TEXT("TEST ROOM ARENA: %s (%d/%d ALIVE)  |  [B] Cycle Troll/Goblins  [V] Knight  [N] Party  [G] Reset"),
			ModeLabel, Alive, Total);
	}
	else if ((ActiveArenaMode == EAshenTestRoomArenaMode::Goblin1v1
		|| ActiveArenaMode == EAshenTestRoomArenaMode::Goblin1v3
		|| ActiveArenaMode == EAshenTestRoomArenaMode::GoblinPack8
		|| ActiveArenaMode == EAshenTestRoomArenaMode::GoblinPack12) && Total > 0)
	{
		const TCHAR* ModeLabel = (ActiveArenaMode == EAshenTestRoomArenaMode::GoblinPack12)
			? TEXT("1v12 GOBLIN HORDE (10 SWARMERS + 2 SHAMANS)")
			: ((ActiveArenaMode == EAshenTestRoomArenaMode::GoblinPack8)
				? TEXT("1v8 GOBLIN PACK (7 SWARMERS + 1 SHAMAN)")
				: (ActiveArenaMode == EAshenTestRoomArenaMode::Goblin1v3 ? TEXT("1v3 GOBLIN PACK (2 SWARMERS + 1 SHAMAN)") : TEXT("1v1 GOBLIN")));
		OutHeaderLine = FString::Printf(TEXT("TEST ROOM ARENA: %s (%d/%d ALIVE)  |  [B] Cycle Troll/Goblins  [V] Knight  [N] Party  [G] Reset"),
			ModeLabel, Alive, Total);
	}
	else
	{
		OutHeaderLine = TEXT("TEST ROOM ARENAS:  [V] 1v1 Knight  |  [N] 1v3 Party  |  [B] Highland Troll / Goblins  |  [G] Reset");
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
