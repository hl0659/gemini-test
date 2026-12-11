// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AshenGameMode.h"
#include "AshenTestRoomGameMode.generated.h"

class AAshenCharacter;
class AAshenEnemyCharacter;
enum class EAshenDungeonInputAction : uint8;

UENUM(BlueprintType)
enum class EAshenTestRoomArenaMode : uint8
{
	None,
	Duel1v1,
	Party1v3,
	Goblin1v1,
	Goblin1v3,
	GoblinPack8,
	GoblinPack12,
	Troll1v1,
	TrollWarband
};

/**
 * Clean Combat Test Room GameMode (/Game/Maps/L_CombatTestRoom).
 * Spawns no enemies on BeginPlay (stations are placed by tools/ue5_build_combat_test_room.py).
 * Supports on-demand live StateTree arena stations:
 *   - Station D (pad + [X], or [V]): 1v1 Live Duel (Frontliner Rival Knight)
 *   - Station E (pad + [X], or [N]): 1v3 RPG Party (Frontliner + Skirmisher + Fireball Mage)
 *   - [G]: Clears live arena enemies, resets player vitals, and resets Stations A & B training dummies.
 */
UCLASS()
class ASHENCOMBAT_API AAshenTestRoomGameMode : public AAshenGameMode
{
	GENERATED_BODY()

public:
	AAshenTestRoomGameMode();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void RestartPlayer(AController* NewPlayer) override;

	/** Clears live arena enemies and resets all players' vitals and training dummies in the test room. */
	UFUNCTION(BlueprintCallable, Category = "TestRoom")
	void ResetTestRoom();

	/** Spawns Station D: 1v1 live Duel (DA_Archetype_Frontliner) on the north arena ring. */
	UFUNCTION(BlueprintCallable, Category = "TestRoom")
	bool StartLive1v1Duel();

	/** Spawns Station E: 1v3 live RPG Party (Frontliner + Skirmisher + FireballMage) registered in one Director squad. */
	UFUNCTION(BlueprintCallable, Category = "TestRoom")
	bool StartLive1v3Party();

	/** Spawns live Floor 1 Goblin preview (1v1 or 1v3 pack) on the arena ring via [B]. */
	UFUNCTION(BlueprintCallable, Category = "TestRoom")
	bool StartLiveGoblinPreview(bool bPackOfThree = false);

	/** Spawns a full nocturnal Goblin pack (default 8) with Cleaver/Shiv mix, Director tokens, and seeded 50/50 morale break. */
	UFUNCTION(BlueprintCallable, Category = "TestRoom")
	bool StartLiveGoblinPack(int32 PackSize = 8, int32 EncounterSeed = 1337);

	/** Spawns a 1v1 Floor 1 Highland Troll Heavy Brute on the Test Room arena ring. */
	UFUNCTION(BlueprintCallable, Category = "TestRoom")
	bool StartLiveTroll1v1(int32 EncounterSeed = 1343);

	/** Spawns a Highland Troll + Goblin Warband (1 Troll + 3 Swarmers + 1 Shaman) on the Test Room arena ring. */
	UFUNCTION(BlueprintCallable, Category = "TestRoom")
	bool StartLiveTrollWarband(int32 EncounterSeed = 1347);

	/** Destroys any currently spawned live arena enemies (leaves Stations A & B dummies untouched). */
	UFUNCTION(BlueprintCallable, Category = "TestRoom")
	void ClearLiveArenaEnemies();

	EAshenTestRoomArenaMode GetActiveArenaMode() const { return ActiveArenaMode; }
	int32 GetSpawnedArenaEnemyCount() const;
	int32 GetAliveArenaEnemyCount() const;
	void GetArenaHUDLines(const AAshenCharacter* Knight, FString& OutHeaderLine, FString& OutPadPrompt) const;

	static const FVector StationDPadLocation;
	static const FVector StationEPadLocation;
	static constexpr float ArenaPadTriggerRadiusCm = 190.f;

protected:
	void BindPlayerCharacter(AAshenCharacter* Knight);
	void HandleTestRoomInputAction(EAshenDungeonInputAction Action, TWeakObjectPtr<AAshenCharacter> ActingKnight);
	AAshenCharacter* FindPrimaryTestRoomPlayer() const;
	AAshenEnemyCharacter* SpawnArenaEnemy(const TCHAR* ArchetypePath, const FVector& Loc, const FRotator& Rot, FName SquadId, const struct FAshenSquadConfig& SquadCfg, AAshenCharacter* TargetPlayer, int32 WeaponVariantIdx = 0, int32 EnemySeed = 1337);
	void HandleSquadReinforcementsRequested(FName SquadId, const FVector& RallyLocation, int32 RequestedCount, int32 EncounterSeed);

	UPROPERTY(Transient)
	TArray<TWeakObjectPtr<AAshenCharacter>> BoundKnights;

	UPROPERTY(Transient)
	TArray<TWeakObjectPtr<AAshenEnemyCharacter>> SpawnedArenaEnemies;

	EAshenTestRoomArenaMode ActiveArenaMode = EAshenTestRoomArenaMode::None;
	FName ActiveArenaSquadId = NAME_None;
	FDelegateHandle ReinforceDelegateHandle;
};
