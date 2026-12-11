// Copyright Ashen Spire. All Rights Reserved.

#include "AshenGameMode.h"
#include "AshenAIController.h"
#include "AshenCharacter.h"
#include "AshenCombatDirectorSubsystem.h"
#include "AshenCombatModule.h"
#include "AshenEnemyArchetype.h"
#include "AshenEnemyCharacter.h"
#include "AshenGoreTypes.h"
#include "AshenHUD.h"
#include "AshenLootTypes.h"
#include "EngineUtils.h"
#include "NavigationSystem.h"

namespace
{
	/** Projects a candidate gym spawn point onto walkable NavMesh (or floor trace) so uneven corridors never spawn floating/buried goblins (S7). */
	FVector ResolveGymFloorSpawnLocation(UWorld* World, const FVector& Candidate, float FallbackZ, float CapsuleHalfHeight = 72.f)
	{
		FVector OutLoc(Candidate.X, Candidate.Y, FallbackZ);
		if (!World)
		{
			return OutLoc;
		}
		if (UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World))
		{
			FNavLocation NavLoc;
			if (NavSys->ProjectPointToNavigation(FVector(Candidate.X, Candidate.Y, FallbackZ), NavLoc, FVector(220.f, 220.f, 260.f)))
			{
				OutLoc = NavLoc.Location + FVector(0.f, 0.f, CapsuleHalfHeight + 2.f);
				return OutLoc;
			}
		}
		FHitResult GroundHit;
		FCollisionQueryParams TraceParams(SCENE_QUERY_STAT(AshenGymGoblinSpawn), false);
		const FVector TraceStart(Candidate.X, Candidate.Y, FallbackZ + 180.f);
		const FVector TraceEnd(Candidate.X, Candidate.Y, FallbackZ - 320.f);
		if (World->LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, ECC_WorldStatic, TraceParams))
		{
			OutLoc.Z = GroundHit.ImpactPoint.Z + CapsuleHalfHeight + 2.f;
		}
		return OutLoc;
	}
}

const FName AAshenGameMode::GymGoblinSquadId(TEXT("DungeonGym_GoblinPack"));

AAshenGameMode::AAshenGameMode()
{
	DefaultPawnClass = AAshenCharacter::StaticClass();
	HUDClass = AAshenHUD::StaticClass();
}

void AAshenGameMode::BeginPlay()
{
	Super::BeginPlay();
	// Only bind on-demand [B] Goblin Pack spawning when running directly as AAshenGameMode (L_DungeonGym),
	// never interfering with subclasses (AAshenTestRoomGameMode / AAshenDungeonGameMode).
	if (GetClass() != AAshenGameMode::StaticClass())
	{
		return;
	}
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<AAshenCharacter> It(World); It; ++It)
		{
			BindGymPlayer(*It);
		}
		if (UAshenCombatDirectorSubsystem* Director = World->GetSubsystem<UAshenCombatDirectorSubsystem>())
		{
			GymReinforceHandle = Director->OnSquadReinforcementsRequested.AddUObject(
				this, &AAshenGameMode::HandleGymSquadReinforcements);
		}
	}
}

void AAshenGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (GymReinforceHandle.IsValid())
	{
		if (UWorld* World = GetWorld())
		{
			if (UAshenCombatDirectorSubsystem* Director = World->GetSubsystem<UAshenCombatDirectorSubsystem>())
			{
				Director->OnSquadReinforcementsRequested.Remove(GymReinforceHandle);
			}
		}
		GymReinforceHandle.Reset();
	}
	Super::EndPlay(EndPlayReason);
}

void AAshenGameMode::RestartPlayer(AController* NewPlayer)
{
	Super::RestartPlayer(NewPlayer);
	if (GetClass() == AAshenGameMode::StaticClass() && NewPlayer)
	{
		BindGymPlayer(Cast<AAshenCharacter>(NewPlayer->GetPawn()));
	}
}

void AAshenGameMode::BindGymPlayer(AAshenCharacter* Knight)
{
	if (!Knight)
	{
		return;
	}
	GymBoundPlayers.RemoveAll([](const TWeakObjectPtr<AAshenCharacter>& P) { return !P.IsValid(); });
	for (const TWeakObjectPtr<AAshenCharacter>& P : GymBoundPlayers)
	{
		if (P.Get() == Knight)
		{
			return;
		}
	}
	GymBoundPlayers.Add(Knight);
	Knight->OnDungeonInputAction.AddUObject(this, &AAshenGameMode::HandleGymInputAction);
}

void AAshenGameMode::HandleGymInputAction(EAshenDungeonInputAction Action)
{
	if (Action == EAshenDungeonInputAction::GoblinPreview)
	{
		if (bGymNextSpawnIsTroll)
		{
			SpawnDungeonGymTrollWarband(2027);
		}
		else
		{
			SpawnDungeonGymGoblinPack(10, 2026);
		}
		bGymNextSpawnIsTroll = !bGymNextSpawnIsTroll;
	}
	else if (Action == EAshenDungeonInputAction::QuickReset)
	{
		ClearDungeonGymGoblinPack();
	}
}

void AAshenGameMode::ClearDungeonGymGoblinPack()
{
	for (const TWeakObjectPtr<AAshenEnemyCharacter>& WeakG : GymGoblinPack)
	{
		if (AAshenEnemyCharacter* G = WeakG.Get())
		{
			if (AController* Ctrl = G->GetController())
			{
				Ctrl->UnPossess();
				Ctrl->Destroy();
			}
			G->Destroy();
		}
	}
	GymGoblinPack.Reset();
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
		if (UAshenCombatDirectorSubsystem* Director = World->GetSubsystem<UAshenCombatDirectorSubsystem>())
		{
			Director->ResetSquad(GymGoblinSquadId);
		}
	}
}

bool AAshenGameMode::SpawnDungeonGymGoblinPack(int32 PackSize, int32 EncounterSeed)
{
	ClearDungeonGymGoblinPack();
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	UAshenEnemyArchetype* GoblinArch = LoadObject<UAshenEnemyArchetype>(nullptr, UAshenEnemyArchetype::GoblinSwarmerPath);
	if (!GoblinArch)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenGameMode::SpawnDungeonGymGoblinPack: missing '%s'."), UAshenEnemyArchetype::GoblinSwarmerPath);
		return false;
	}
	UAshenEnemyArchetype* ShamanArch = LoadObject<UAshenEnemyArchetype>(nullptr, UAshenEnemyArchetype::GoblinShamanPath);
	if (!ShamanArch)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenGameMode::SpawnDungeonGymGoblinPack: missing '%s'."), UAshenEnemyArchetype::GoblinShamanPath);
		return false;
	}

	AAshenCharacter* TargetPlayer = nullptr;
	for (const TWeakObjectPtr<AAshenCharacter>& P : GymBoundPlayers)
	{
		if (P.IsValid()) { TargetPlayer = P.Get(); break; }
	}
	if (!TargetPlayer)
	{
		for (TActorIterator<AAshenCharacter> It(World); It; ++It)
		{
			TargetPlayer = *It;
			break;
		}
	}

	FAshenSquadConfig SquadCfg;
	SquadCfg.Policy = EAshenTokenPolicy::PerTargetPool;
	SquadCfg.SharedEncounterCapSolo = 2;
	SquadCfg.SharedEncounterCapCoop = 3;
	SquadCfg.EncounterSeed = EncounterSeed;

	// Spawn inside L_DungeonGym Bay B torchlit corridor & chamber, projected onto NavMesh/floor height (S7).
	const float BaseZ = TargetPlayer ? TargetPlayer->GetActorLocation().Z : 75.f;
	const FVector RawAnchor = TargetPlayer
		? (TargetPlayer->GetActorLocation() + TargetPlayer->GetActorForwardVector().GetSafeNormal2D() * 480.f)
		: FVector(-360.f, 2605.f, BaseZ);
	const FVector Anchor = ResolveGymFloorSpawnLocation(World, RawAnchor, BaseZ);
	LastGymPackAnchor = Anchor;
	const int32 ClampedSize = FMath::Clamp(PackSize, 3, 12);
	const FRotator FacePlayer = TargetPlayer
		? (TargetPlayer->GetActorLocation() - Anchor).GetSafeNormal2D().Rotation()
		: FRotator::ZeroRotator;

	const int32 ShamanCount = (ClampedSize >= 10) ? 2 : ((ClampedSize >= 3) ? 1 : 0);
	for (int32 i = 0; i < ClampedSize; ++i)
	{
		const int32 Row = i / 2;
		const float Side = (i % 2 == 0) ? -90.f : 90.f;
		const FVector Forward = FacePlayer.Vector().GetSafeNormal2D();
		const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward).GetSafeNormal2D();
		const FVector RawSpawn = Anchor - Forward * (Row * 140.f) + Right * Side;
		const FVector SpawnLoc = ResolveGymFloorSpawnLocation(World, RawSpawn, Anchor.Z);
		const FTransform SpawnTM(FacePlayer, SpawnLoc);
		AAshenEnemyCharacter* Goblin = World->SpawnActorDeferred<AAshenEnemyCharacter>(
			AAshenEnemyCharacter::StaticClass(), SpawnTM, nullptr, nullptr,
			ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
		if (!Goblin)
		{
			continue;
		}
		const bool bIsShaman = (i >= ClampedSize - ShamanCount);
		Goblin->SetWeaponVariantIndex(i);
		Goblin->ApplyArchetype(bIsShaman ? ShamanArch : GoblinArch, 0);
		Goblin->FinishSpawning(SpawnTM);
		if (AAshenAIController* AI = Cast<AAshenAIController>(Goblin->GetController()))
		{
			AI->SetAISeed(EncounterSeed + i * 31);
			AI->SetHomeArea(Anchor, 780.f);
			AI->SetRequireLineOfSightToAggro(false);
			AI->SetSquad(GymGoblinSquadId, SquadCfg);
			AI->AlertAggro(false, TargetPlayer);
		}
		GymGoblinPack.Add(Goblin);
	}
	return GymGoblinPack.Num() == ClampedSize;
}

bool AAshenGameMode::SpawnDungeonGymTrollWarband(int32 EncounterSeed)
{
	ClearDungeonGymGoblinPack();
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	UAshenEnemyArchetype* TrollArch  = LoadObject<UAshenEnemyArchetype>(nullptr, UAshenEnemyArchetype::HeavyBrutePath);
	UAshenEnemyArchetype* GoblinArch = LoadObject<UAshenEnemyArchetype>(nullptr, UAshenEnemyArchetype::GoblinSwarmerPath);
	UAshenEnemyArchetype* ShamanArch = LoadObject<UAshenEnemyArchetype>(nullptr, UAshenEnemyArchetype::GoblinShamanPath);
	if (!TrollArch || !GoblinArch || !ShamanArch)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenGameMode::SpawnDungeonGymTrollWarband: missing Troll/Goblin/Shaman archetype."));
		return false;
	}

	AAshenCharacter* TargetPlayer = nullptr;
	for (const TWeakObjectPtr<AAshenCharacter>& P : GymBoundPlayers)
	{
		if (P.IsValid()) { TargetPlayer = P.Get(); break; }
	}
	if (!TargetPlayer)
	{
		for (TActorIterator<AAshenCharacter> It(World); It; ++It)
		{
			TargetPlayer = *It;
			break;
		}
	}

	FAshenSquadConfig SquadCfg;
	SquadCfg.Policy = EAshenTokenPolicy::PerTargetPool;
	SquadCfg.SharedEncounterCapSolo = 2;
	SquadCfg.SharedEncounterCapCoop = 3;
	SquadCfg.EncounterSeed = EncounterSeed;

	const float BaseZ = TargetPlayer ? TargetPlayer->GetActorLocation().Z : 75.f;
	const FVector RawAnchor = TargetPlayer
		? (TargetPlayer->GetActorLocation() + TargetPlayer->GetActorForwardVector().GetSafeNormal2D() * 520.f)
		: FVector(-360.f, 2605.f, BaseZ);
	const FVector Anchor = ResolveGymFloorSpawnLocation(World, RawAnchor, BaseZ);
	LastGymPackAnchor = Anchor;
	const FRotator FacePlayer = TargetPlayer
		? (TargetPlayer->GetActorLocation() - Anchor).GetSafeNormal2D().Rotation()
		: FRotator::ZeroRotator;

	struct FSlotSpec { UAshenEnemyArchetype* Arch; FVector2D Offset; float CapsuleZ; };
	const FSlotSpec Slots[] = {
		{ TrollArch,  FVector2D(   0.f,    0.f), 118.f },
		{ GoblinArch, FVector2D(-130.f, -180.f),  75.f },
		{ GoblinArch, FVector2D(-130.f,  180.f),  75.f },
		{ GoblinArch, FVector2D( 120.f, -210.f),  75.f },
		{ ShamanArch, FVector2D( 200.f,  150.f),  75.f },
	};
	for (int32 i = 0; i < UE_ARRAY_COUNT(Slots); ++i)
	{
		const FVector RawPos = Anchor + FVector(Slots[i].Offset.X, Slots[i].Offset.Y, 0.f);
		const FVector FloorPos = ResolveGymFloorSpawnLocation(World, RawPos, BaseZ);
		const FVector SpawnPos(FloorPos.X, FloorPos.Y, FloorPos.Z + (Slots[i].CapsuleZ - 75.f));
		const FTransform SpawnTM(FacePlayer, SpawnPos);
		AAshenEnemyCharacter* Enemy = World->SpawnActorDeferred<AAshenEnemyCharacter>(
			AAshenEnemyCharacter::StaticClass(),
			SpawnTM,
			nullptr,
			nullptr,
			ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
		if (!Enemy)
		{
			continue;
		}
		Enemy->SetWeaponVariantIndex(i);
		Enemy->ApplyArchetype(Slots[i].Arch, 0);
		Enemy->FinishSpawning(SpawnTM);
		if (AAshenAIController* AI = Cast<AAshenAIController>(Enemy->GetController()))
		{
			AI->SetAISeed(EncounterSeed + i * 31);
			AI->SetHomeArea(Anchor, 780.f);
			AI->SetRequireLineOfSightToAggro(false);
			AI->SetSquad(GymGoblinSquadId, SquadCfg);
			AI->AlertAggro(false, TargetPlayer);
		}
		GymGoblinPack.Add(Enemy);
	}
	return GymGoblinPack.Num() == UE_ARRAY_COUNT(Slots);
}

void AAshenGameMode::HandleGymSquadReinforcements(FName SquadId, const FVector& RallyLocation, int32 RequestedCount, int32 EncounterSeed)
{
	if (SquadId != GymGoblinSquadId || RequestedCount <= 0)
	{
		return;
	}
	UWorld* World = GetWorld();
	UAshenEnemyArchetype* GoblinArch = LoadObject<UAshenEnemyArchetype>(nullptr, UAshenEnemyArchetype::GoblinSwarmerPath);
	if (!World || !GoblinArch)
	{
		return;
	}
	AAshenCharacter* TargetPlayer = GymBoundPlayers.Num() > 0 ? GymBoundPlayers[0].Get() : nullptr;
	const float BaseZ = TargetPlayer ? TargetPlayer->GetActorLocation().Z : LastGymPackAnchor.Z;

	for (int32 i = 0; i < RequestedCount; ++i)
	{
		const FVector RawLoc(RallyLocation.X, RallyLocation.Y + (i - 1) * 110.f, BaseZ);
		const FVector Loc = ResolveGymFloorSpawnLocation(World, RawLoc, BaseZ);
		const FTransform SpawnTM(FRotator::ZeroRotator, Loc);
		AAshenEnemyCharacter* Goblin = World->SpawnActorDeferred<AAshenEnemyCharacter>(
			AAshenEnemyCharacter::StaticClass(), SpawnTM, nullptr, nullptr,
			ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
		if (!Goblin) { continue; }
		Goblin->SetWeaponVariantIndex(i + 1);
		Goblin->ApplyArchetype(GoblinArch, 0);
		Goblin->FinishSpawning(SpawnTM);
		if (AAshenAIController* AI = Cast<AAshenAIController>(Goblin->GetController()))
		{
			AI->SetAISeed(EncounterSeed + i * 19);
			AI->SetHomeArea(LastGymPackAnchor, 780.f);
			AI->SetRequireLineOfSightToAggro(false);
			// Join existing gym squad without overwriting its original FAshenSquadConfig (S5).
			AI->JoinExistingSquad(GymGoblinSquadId);
			AI->AlertAggro(false, TargetPlayer);
		}
		GymGoblinPack.Add(Goblin);
	}
}
