// Copyright Ashen Spire. All Rights Reserved.

#include "AshenDungeonGameMode.h"
#include "AshenAttributeSet.h"
#include "AshenCharacter.h"
#include "AshenCombatComponent.h"
#include "AshenDungeonBuilder.h"
#include "AshenDungeonHUD.h"
#include "AshenDungeonLayoutGenerator.h"
#include "AshenWorldModule.h"
#include "AshenEnemyCharacter.h"
#include "AshenShrineActor.h"
#include "AshenSkillComponent.h"
#include "AshenSkillDataAsset.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/PackageName.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"

AAshenDungeonGameMode::AAshenDungeonGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	DefaultPawnClass = AAshenCharacter::StaticClass();
	HUDClass = AAshenDungeonHUD::StaticClass();
}

void AAshenDungeonGameMode::BeginPlay()
{
	Super::BeginPlay();

	StartExpeditionWithSeed(DefaultDungeonSeed, false);
}

void AAshenDungeonGameMode::StartExpeditionWithSeed(int32 NewSeed, bool /*bUnusedLegacyFlag*/)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	ActiveSeed = NewSeed;
	ExpeditionState = EAshenExpeditionState::Exploring;
	RespawnTimer = 0.f;
	bHasActiveSoulFragment = false;
	bPlayerNearCrystalThreshold = false;

	if (!DungeonBuilder.IsValid())
	{
		for (TActorIterator<AAshenDungeonBuilder> It(World); It; ++It)
		{
			DungeonBuilder = *It;
			break;
		}
		if (!DungeonBuilder.IsValid())
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			DungeonBuilder = World->SpawnActor<AAshenDungeonBuilder>(AAshenDungeonBuilder::StaticClass(), FTransform::Identity, Params);
		}
		if (DungeonBuilder.IsValid())
		{
			DungeonBuilder->OnDungeonEnemySlain.RemoveAll(this);
			DungeonBuilder->OnDungeonRoomCleared.RemoveAll(this);
			DungeonBuilder->OnDungeonEnemySlain.AddUObject(this, &AAshenDungeonGameMode::HandleDungeonEnemySlain);
			DungeonBuilder->OnDungeonRoomCleared.AddUObject(this, &AAshenDungeonGameMode::HandleDungeonRoomCleared);
		}
	}

	if (DungeonBuilder.IsValid())
	{
		DungeonBuilder->BuildDungeon(ActiveSeed);
	}

	EnsurePlayerBound();
	PlacePlayerAtShrine();
	if (AAshenCharacter* Knight = BoundKnight.Get())
	{
		Knight->RestoreVitalsForShrineRest();
		RefreshKnightAttributes(Knight);
	}

	ShowStatusBanner(
		FString::Printf(TEXT("OUTER DUNGEON — SEED #%d"), ActiveSeed),
		TEXT("Venture through the doorway ahead. Conquer the Boss Vault to awaken the Crystal Threshold."),
		4.2f);
}

void AAshenDungeonGameMode::EnsurePlayerBound()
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
		BoundKnight->OnDungeonInputAction.AddUObject(this, &AAshenDungeonGameMode::HandleDungeonInputAction);
		RefreshKnightAttributes(BoundKnight.Get());
	}
}

void AAshenDungeonGameMode::PlacePlayerAtShrine()
{
	EnsurePlayerBound();
	AAshenCharacter* Knight = BoundKnight.Get();
	if (!Knight || !DungeonBuilder.IsValid())
	{
		return;
	}

	const FTransform SpawnXform = DungeonBuilder->GetShrinePlayerSpawnTransform();
	Knight->SetActorLocationAndRotation(
		SpawnXform.GetLocation(),
		SpawnXform.GetRotation().Rotator(),
		false,
		nullptr,
		ETeleportType::TeleportPhysics);

	if (AController* Ctrl = Knight->GetController())
	{
		Ctrl->SetControlRotation(SpawnXform.GetRotation().Rotator());
	}
	bPlayerNearShrine = true;
	bPlayerNearCrystalThreshold = false;
	CurrentRoomLabel = TEXT("CAMP ENTRANCE");
}

void AAshenDungeonGameMode::Tick(float DeltaTime)
{
	AGameModeBase::Tick(DeltaTime);

	if (StatusBannerTimer > 0.f)
	{
		StatusBannerTimer = FMath::Max(0.f, StatusBannerTimer - DeltaTime);
	}

	if (SoulRecoveryBuffRemaining > 0.f)
	{
		SoulRecoveryBuffRemaining = FMath::Max(0.f, SoulRecoveryBuffRemaining - DeltaTime);
	}

	EnsurePlayerBound();
	AAshenCharacter* Knight = BoundKnight.Get();
	if (!Knight || !DungeonBuilder.IsValid())
	{
		return;
	}

	// Update current room name & interactive world-point proximity
	CurrentRoomLabel = DungeonBuilder->GetRoomLabelAtLocation(Knight->GetActorLocation());
	if (const AAshenShrineActor* Camp = DungeonBuilder->GetShrineActor())
	{
		bPlayerNearShrine = Camp->IsActorInInteractRange(Knight);
	}
	else
	{
		bPlayerNearShrine = false;
	}

	if (const AAshenShrineActor* Threshold = DungeonBuilder->GetCrystalThresholdActor())
	{
		bPlayerNearCrystalThreshold = Threshold->IsActorInInteractRange(Knight);
	}
	else
	{
		bPlayerNearCrystalThreshold = false;
	}

	if (const AAshenShrineActor* Gate = DungeonBuilder->GetShortcutGateActor())
	{
		bPlayerNearShortcutGate = Gate->IsActorInInteractRange(Knight);
		bPlayerOnShortcutUnlockSide = bPlayerNearShortcutGate && Gate->IsActorOnUnlockSide(Knight);
	}
	else
	{
		bPlayerNearShortcutGate = false;
		bPlayerOnShortcutUnlockSide = false;
	}

	// Track nearby slain Rival Climber Class Soul-Shards for [X] Multi-Class Relic absorption
	NearbyClassSoulShard.Reset();
	if (DungeonBuilder.IsValid())
	{
		float BestDistSq = FLT_MAX;
		for (const TWeakObjectPtr<AAshenShrineActor>& ShardPtr : DungeonBuilder->GetActiveClassSoulShards())
		{
			if (AAshenShrineActor* Shard = ShardPtr.Get())
			{
				if (Shard->IsActorInInteractRange(Knight))
				{
					const float DSq = FVector::DistSquared(Shard->GetActorLocation(), Knight->GetActorLocation());
					if (DSq < BestDistSq)
					{
						BestDistSq = DSq;
						NearbyClassSoulShard = Shard;
					}
				}
			}
		}
	}

	// Auto-reclaim Fragmented Soul when the player fights back to their death site
	if (bHasActiveSoulFragment && ExpeditionState != EAshenExpeditionState::PlayerSlainRespawning)
	{
		if (const AAshenShrineActor* Soul = DungeonBuilder->GetSoulFragmentActor())
		{
			if (Soul->IsActorInInteractRange(Knight))
			{
				TryReclaimSoulFragment(true);
			}
		}
	}

	// Monitor Knight death -> Wake Where You Last Slept (Camp Bedroll) with temporary physical stat loss + Fragmented Soul
	if (ExpeditionState == EAshenExpeditionState::Exploring || ExpeditionState == EAshenExpeditionState::BossConquered)
	{
		if (const UAshenCombatComponent* Combat = Knight->GetCombatComponent())
		{
			if (Combat->IsDead())
			{
				HandlePlayerSlain();
			}
		}
	}
	else if (ExpeditionState == EAshenExpeditionState::PlayerSlainRespawning)
	{
		RespawnTimer -= DeltaTime;
		if (RespawnTimer <= 0.f)
		{
			ExpeditionState = EAshenExpeditionState::Exploring;
			PlacePlayerAtShrine();
			Knight->RestoreVitalsForShrineRest();
			RefreshKnightAttributes(Knight);
			DungeonBuilder->ResetAliveEnemiesToPosts();
			ShowStatusBanner(
				TEXT("AWAKENED AT YOUR CAMP BEDROLL"),
				FString::Printf(
					TEXT("Physical stats weakened (-%d STR/AGI/DEX/VIT/END). Reclaim your Fragmented Soul to recover 2x faster!"),
					TemporaryPhysicalStatPenalty),
				4.2f);
		}
	}
}

void AAshenDungeonGameMode::HandlePlayerSlain()
{
	// Silently record cumulative death count (Iceberg Premise / NG+ reveal groundwork)
	TotalDeathCount++;

	// Temporary physical stat rollback loss (capped at -4 so player is never soft-locked)
	TemporaryPhysicalStatPenalty = FMath::Clamp(TemporaryPhysicalStatPenalty + 2, 0, 4);

	if (AAshenCharacter* Knight = BoundKnight.Get())
	{
		LastDeathLocation = Knight->GetActorLocation();
		// Drop soul marker right above the floor where the player fell
		const FVector SoulPos = LastDeathLocation - FVector(0.f, 0.f, 88.f);
		if (DungeonBuilder.IsValid())
		{
			DungeonBuilder->SpawnSoulFragmentAt(SoulPos);
			bHasActiveSoulFragment = true;
		}
	}

	ExpeditionState = EAshenExpeditionState::PlayerSlainRespawning;
	RespawnTimer = 2.0f;

	ShowStatusBanner(
		TEXT("YOU HAVE FALLEN"),
		FString::Printf(
			TEXT("Waking at Camp with -%d temporary physical stat loss. Your Fragmented Soul lingers where you fell."),
			TemporaryPhysicalStatPenalty),
		2.1f);
}

bool AAshenDungeonGameMode::TryReclaimSoulFragment(bool bIgnoreRange)
{
	if (!bHasActiveSoulFragment || !DungeonBuilder.IsValid())
	{
		return false;
	}

	EnsurePlayerBound();
	AAshenCharacter* Knight = BoundKnight.Get();
	const AAshenShrineActor* Soul = DungeonBuilder->GetSoulFragmentActor();
	if (!Knight || !Soul)
	{
		return false;
	}

	if (!bIgnoreRange && !Soul->IsActorInInteractRange(Knight))
	{
		return false;
	}

	DungeonBuilder->ClearSoulFragment();
	bHasActiveSoulFragment = false;
	SoulRecoveryBuffRemaining = 90.f;

	if (UAshenCombatComponent* Combat = Knight->GetCombatComponent())
	{
		Combat->RecordCombatEvent(TEXT("FRAGMENTED SOUL RECLAIMED — 2x STAT RECOVERY!"));
	}

	ShowStatusBanner(
		TEXT("FRAGMENTED SOUL RECLAIMED"),
		TEXT("Recovery Surge active (90s): slaying foes restores lost physical stats 2x faster!"),
		3.6f);
	return true;
}

FString AAshenDungeonGameMode::GetNearbyClassSoulShardLabel() const
{
	if (const AAshenShrineActor* Shard = NearbyClassSoulShard.Get())
	{
		return Shard->GetClassShardDisplayName().IsEmpty()
			? Shard->GetClassShardId().ToString().ToUpper()
			: Shard->GetClassShardDisplayName();
	}
	return FString();
}

bool AAshenDungeonGameMode::TryAbsorbNearbyClassSoulShard(bool bIgnoreRange)
{
	if (!DungeonBuilder.IsValid())
	{
		return false;
	}
	EnsurePlayerBound();
	AAshenCharacter* Knight = BoundKnight.Get();
	if (!Knight)
	{
		return false;
	}

	AAshenShrineActor* TargetShard = NearbyClassSoulShard.Get();
	if (!TargetShard && bIgnoreRange)
	{
		for (const TWeakObjectPtr<AAshenShrineActor>& ShardPtr : DungeonBuilder->GetActiveClassSoulShards())
		{
			if (AAshenShrineActor* S = ShardPtr.Get())
			{
				TargetShard = S;
				break;
			}
		}
	}
	if (!TargetShard || (!bIgnoreRange && !TargetShard->IsActorInInteractRange(Knight)))
	{
		return false;
	}

	const FName ShardId = TargetShard->GetClassShardId();
	const FString DisplayName = TargetShard->GetClassShardDisplayName().IsEmpty()
		? ShardId.ToString().ToUpper()
		: TargetShard->GetClassShardDisplayName();
	const FVector BurstLoc = TargetShard->GetActorLocation() + FVector(0.f, 0.f, 75.f);

	const bool bNewlyClaimed = !AbsorbedClassShards.Contains(ShardId);
	if (bNewlyClaimed && !ShardId.IsNone())
	{
		AbsorbedClassShards.Add(ShardId);
	}

	// Play dark mythic Soul-Shard Absorption VFX & MetaSound
	if (FApp::CanEverRender() && GetWorld() && FPackageName::DoesPackageExist(TEXT("/Game/Art/VFX/NS_Ashen_SoulShard_Burst")))
	{
		if (UNiagaraSystem* BurstSys = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/Art/VFX/NS_Ashen_SoulShard_Burst.NS_Ashen_SoulShard_Burst")))
		{
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), BurstSys, BurstLoc);
		}
	}
	if (FPackageName::DoesPackageExist(TEXT("/Game/Audio/MetaSounds/MS_Ashen_SoulShardAbsorb")))
	{
		if (USoundBase* AbsorbSfx = LoadObject<USoundBase>(nullptr, TEXT("/Game/Audio/MetaSounds/MS_Ashen_SoulShardAbsorb.MS_Ashen_SoulShardAbsorb")))
		{
			UGameplayStatics::PlaySound2D(this, AbsorbSfx, 0.95f);
		}
	}
	else if (FPackageName::DoesPackageExist(TEXT("/Game/Audio/Combat/SFX_SoulShard_Absorb")))
	{
		if (USoundBase* AbsorbSfx = LoadObject<USoundBase>(nullptr, TEXT("/Game/Audio/Combat/SFX_SoulShard_Absorb.SFX_SoulShard_Absorb")))
		{
			UGameplayStatics::PlaySound2D(this, AbsorbSfx, 0.95f);
		}
	}

	DungeonBuilder->RemoveClassSoulShard(TargetShard);
	NearbyClassSoulShard.Reset();

	if (UAshenCombatComponent* Combat = Knight->GetCombatComponent())
	{
		Combat->RecordCombatEvent(FString::Printf(TEXT("CLASS SOUL-SHARD ABSORBED: %s"), *DisplayName));
	}
	ShowStatusBanner(
		FString::Printf(TEXT("SOUL-SHARD ABSORBED — %s CLASS CLAIMED"), *DisplayName),
		bNewlyClaimed
			? TEXT("Bound into the Multi-Class Relic — lethal Rival Climber essence stored for subclass weaving.")
			: TEXT("Class essence reinforced within the Multi-Class Relic."),
		4.2f);
	return true;
}

void AAshenDungeonGameMode::HandleDungeonInputAction(EAshenDungeonInputAction Action)
{
	switch (Action)
	{
	case EAshenDungeonInputAction::ShrineInteract:
		InteractWithShrine();
		break;
	case EAshenDungeonInputAction::ShrineSwapLoadout:
		CycleShrineLoadoutPreset();
		break;
	case EAshenDungeonInputAction::ShrineRerollSeed:
		RerollDungeonSeed();
		break;
	case EAshenDungeonInputAction::QuickReset:
		QuickReturnToShrine();
		break;
	}
}

bool AAshenDungeonGameMode::IsCrystalThresholdActivated() const
{
	if (!DungeonBuilder.IsValid())
	{
		return false;
	}
	const AAshenShrineActor* Threshold = DungeonBuilder->GetCrystalThresholdActor();
	return Threshold && Threshold->IsThresholdActivated();
}

bool AAshenDungeonGameMode::IsShortcutGateUnlocked() const
{
	if (!DungeonBuilder.IsValid())
	{
		return false;
	}
	const AAshenShrineActor* Gate = DungeonBuilder->GetShortcutGateActor();
	return Gate && Gate->IsThresholdActivated();
}

bool AAshenDungeonGameMode::InteractWithShrine()
{
	EnsurePlayerBound();
	AAshenCharacter* Knight = BoundKnight.Get();
	if (!Knight)
	{
		return false;
	}

	// 0a. Lethal Rival Climber Class Soul-Shard absorption ([X] binds class shard into Multi-Class Relic!)
	if (NearbyClassSoulShard.IsValid() && TryAbsorbNearbyClassSoulShard(false))
	{
		return true;
	}

	// 0. One-Way Barred Shortcut Gate (Jaquays loop unlock from deep Quiet Cistern side!)
	if (bPlayerNearShortcutGate && DungeonBuilder.IsValid())
	{
		if (AAshenShrineActor* Gate = DungeonBuilder->GetShortcutGateActor())
		{
			if (!Gate->IsThresholdActivated())
			{
				if (Gate->IsActorOnUnlockSide(Knight))
				{
					Gate->UnlockShortcutGate();
					ShowStatusBanner(
						TEXT("SHORTCUT GATE UNBARRED — LOOP OPENED!"),
						TEXT("The lower passage straight back to Sunken Atrium and Camp Entrance is now open."),
						4.0f);
					return true;
				}
				ShowStatusBanner(
					TEXT("BARRED FROM THE OTHER SIDE"),
					TEXT("Loop around via the Upper Guardhouse and Descending Stairwell to unbar this iron gate."),
					3.0f);
				return false;
			}
		}
	}

	// 1. Earned Boss Vault Crystal Threshold ("Underway" transit to a fresh seeded dungeon)
	if (bPlayerNearCrystalThreshold)
	{
		if (IsCrystalThresholdActivated())
		{
			const int32 NextSeed = ActiveSeed + 107;
			StartExpeditionWithSeed(NextSeed, false);
			ShowStatusBanner(
				FString::Printf(TEXT("UNDERWAY TRANSIT — SEED #%d"), NextSeed),
				TEXT("Stepped through the Crystal Threshold into a distant outer dungeon."),
				3.8f);
			return true;
		}

		ShowStatusBanner(
			TEXT("CRYSTAL THRESHOLD DORMANT"),
			TEXT("Defeat the Boss Vault guardians to awaken this Underway shortcut."),
			2.6f);
		return false;
	}

	// 2. Fragmented Soul manual reclaim fallback
	if (bHasActiveSoulFragment && TryReclaimSoulFragment(false))
	{
		return true;
	}

	// 3. Camp Bedroll Rest at Dungeon Entrance
	if (!bPlayerNearShrine)
	{
		ShowStatusBanner(
			TEXT("NO REST POINT NEARBY"),
			TEXT("Return to your Camp Bedroll at the Entrance to rest, or clear the Boss Vault for the Crystal Threshold."),
			2.6f);
		return false;
	}

	Knight->RestoreVitalsForShrineRest();
	RefreshKnightAttributes(Knight);

	if (TemporaryPhysicalStatPenalty > 0)
	{
		ShowStatusBanner(
			TEXT("RESTED AT CAMP BEDROLL"),
			FString::Printf(
				TEXT("Vitals & Cooldowns restored. (-%d physical stat loss remains — fight foes%s to recover.)"),
				TemporaryPhysicalStatPenalty,
				bHasActiveSoulFragment ? TEXT(" and reclaim your Soul") : TEXT("")),
			3.4f);
	}
	else
	{
		ShowStatusBanner(
			TEXT("RESTED AT CAMP BEDROLL"),
			TEXT("Health, Stamina, Mana & Cooldowns restored. Gear remains intact."),
			2.8f);
	}
	return true;
}

bool AAshenDungeonGameMode::CycleShrineLoadoutPreset()
{
	EnsurePlayerBound();
	AAshenCharacter* Knight = BoundKnight.Get();
	if (!Knight || !Knight->GetSkillComponent())
	{
		return false;
	}

	if (!bPlayerNearShrine)
	{
		ShowStatusBanner(TEXT("CAMP REST POINT REQUIRED"), TEXT("Skill loadouts can only be swapped at your Camp Bedroll."), 2.2f);
		return false;
	}

	UAshenSkillComponent* SkillComp = Knight->GetSkillComponent();
	UAshenSkillLoadoutDataAsset* Loadout = SkillComp->GetMutableLoadout();
	if (!Loadout || Loadout->AvailableMainSkills.Num() < 2)
	{
		return false;
	}

	ActiveLoadoutPresetIndex = (ActiveLoadoutPresetIndex + 1) % 2;
	UAshenSkillDataAsset* SkillA = Loadout->AvailableMainSkills[0];
	UAshenSkillDataAsset* SkillB = Loadout->AvailableMainSkills[1];

	if (ActiveLoadoutPresetIndex == 0)
	{
		SkillComp->EquipSkillInSlot(EAshenSkillSlot::MainSkill1, SkillA);
		SkillComp->EquipSkillInSlot(EAshenSkillSlot::MainSkill2, SkillB);
	}
	else
	{
		SkillComp->EquipSkillInSlot(EAshenSkillSlot::MainSkill1, SkillB);
		SkillComp->EquipSkillInSlot(EAshenSkillSlot::MainSkill2, SkillA);
	}
	SkillComp->ResetAllSkillsAndCooldowns();

	ShowStatusBanner(
		FString::Printf(TEXT("CAMP LOADOUT: %s"), *GetActiveLoadoutPresetName()),
		ActiveLoadoutPresetIndex == 0
			? TEXT("[Q] Kick  |  [E] Battle Surge  |  [R] Fireball  |  [F] Frost Aura")
			: TEXT("[Q] Battle Surge  |  [E] Kick  |  [R] Fireball  |  [F] Frost Aura"),
		3.0f);
	return true;
}

bool AAshenDungeonGameMode::RerollDungeonSeed()
{
	const bool bCanReroll = bPlayerNearShrine || (bPlayerNearCrystalThreshold && IsCrystalThresholdActivated()) || (ExpeditionState == EAshenExpeditionState::BossConquered);
	if (!bCanReroll)
	{
		ShowStatusBanner(
			TEXT("CAMP OR CRYSTAL THRESHOLD REQUIRED"),
			TEXT("Return to Camp Entrance or conquer the Boss Vault Crystal Threshold to enter a new seeded dungeon."),
			2.6f);
		return false;
	}

	const int32 NextSeed = ActiveSeed + 107;
	StartExpeditionWithSeed(NextSeed, false);
	return true;
}

void AAshenDungeonGameMode::QuickReturnToShrine()
{
	// Quiet Stage 1 debug unstuck fallback (not promoted as a fast-travel shrine)
	PlacePlayerAtShrine();
	if (AAshenCharacter* Knight = BoundKnight.Get())
	{
		if (Knight->GetCombatComponent() && Knight->GetCombatComponent()->IsDead())
		{
			Knight->RestoreVitalsForShrineRest();
			RefreshKnightAttributes(Knight);
		}
	}
	ShowStatusBanner(
		TEXT("[DEBUG] RETURNED TO CAMP ENTRANCE"),
		TEXT("Press [X] to Rest at Bedroll, [V] to Swap Loadout, or [N] for New Seed."),
		2.8f);
}

bool AAshenDungeonGameMode::ReviewStartAtGoblinRoom(int32 MinGoblins)
{
	EnsurePlayerBound();
	AAshenCharacter* Knight = BoundKnight.Get();
	UWorld* World = GetWorld();
	if (!Knight || !DungeonBuilder.IsValid() || !World)
	{
		UE_LOG(LogAshenWorld, Error, TEXT("ReviewStartAtGoblinRoom: no player or no dungeon builder"));
		return false;
	}
	UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (!NavSys)
	{
		UE_LOG(LogAshenWorld, Error, TEXT("ReviewStartAtGoblinRoom: no navigation system"));
		return false;
	}

	// Start rules: flat open floor on the pack's level, every living enemy (any room) at least MinEnemyCm away, the
	// pack MaxPackCm or nearer and in sight, and a full nav path to it. The search is a fixed grid, so a seed always
	// gives the same start.
	static constexpr float MinEnemyCm = 1000.f;
	static constexpr float MaxPackCm = 1500.f;
	static constexpr float IdealPackCm = 1200.f;
	static constexpr float GridCm = 100.f;
	static constexpr float SearchCm = 3000.f;
	static constexpr float MaxSlopeDeg = 3.f;
	static constexpr float FloorLevelCm = 60.f;

	TArray<FVector> Enemies;
	for (const TWeakObjectPtr<AAshenEnemyCharacter>& Weak : DungeonBuilder->GetSpawnedEnemies())
	{
		if (const AAshenEnemyCharacter* E = Weak.Get(); E && !E->IsDefeated()) { Enemies.Add(E->GetActorLocation()); }
	}

	const UCapsuleComponent* Capsule = Knight->GetCapsuleComponent();
	const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const float Radius = Capsule->GetScaledCapsuleRadius();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AshenReviewStart), false, Knight);
	const FCollisionObjectQueryParams Static(ECC_WorldStatic);

	struct FCandidate
	{
		FVector Loc;          // capsule centre, standing on the floor
		FVector PackCentre;   // centroid of the pack goblins in sight
		const FAshenPlacedRoomNode* Room = nullptr;
		int32 InSight = 0;
		int32 PackSize = 0;
		float NearestPack = 0.f;
		float NearestEnemy = 0.f;
		float Slope = 0.f;
	};
	TArray<FCandidate> Candidates;

	for (const FAshenPlacedRoomNode& Room : DungeonBuilder->GetLayout().Rooms)
	{
		int32 Goblins = 0;
		bool bSameFloor = true;
		for (const FAshenEncounterSpawnSpec& Spawn : Room.EncounterSpawns)
		{
			Goblins += (Spawn.Role == EAshenEnemyRole::Goblin) ? 1 : 0;
			bSameFloor &= FMath::IsNearlyZero(Spawn.LocalOffset.Z, 1.f);
		}
		if (Goblins < MinGoblins || !bSameFloor) { continue; }

		TArray<FVector> Pack;
		FVector Centre = FVector::ZeroVector;
		float PackFloorZ = TNumericLimits<float>::Max();
		float PackGapCm = 0.f;   // worst gap between a goblin's feet and the floor under its centre (a goblin perched on a step edge)
		for (const TWeakObjectPtr<AAshenEnemyCharacter>& Weak : DungeonBuilder->GetSpawnedEnemies())
		{
			const AAshenEnemyCharacter* E = Weak.Get();
			if (!E || E->IsDefeated() || E->GetAssignedRoomIndex() != Room.RoomIndex) { continue; }
			const FVector L = E->GetActorLocation();
			const float Half = E->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			Pack.Add(L);
			Centre += L;
			PackFloorZ = FMath::Min(PackFloorZ, L.Z - Half);
			FHitResult Under;
			FCollisionQueryParams UnderParams(SCENE_QUERY_STAT(AshenReviewStartPack), false, E);
			PackGapCm = World->LineTraceSingleByObjectType(Under, L, L - FVector(0.f, 0.f, Half + 200.f), Static, UnderParams)
				? FMath::Max(PackGapCm, static_cast<float>(FMath::Abs(L.Z - Half - Under.ImpactPoint.Z))) : 1000.f;
		}
		if (Pack.Num() < MinGoblins) { continue; }
		Centre /= Pack.Num();
		// The pack itself must stand on flat floor: a goblin spawned on a step edge reads as floating to the player.
		if (PackGapCm > 10.f)
		{
			UE_LOG(LogAshenWorld, Display, TEXT("ReviewStartAtGoblinRoom: pack room %d '%s' skipped: a goblin stands %.0f cm off the floor under its centre (step edge)"),
				Room.RoomIndex, *Room.RoomLabel, PackGapCm);
			continue;
		}
		const int32 CandidatesBefore = Candidates.Num();

		const int32 Steps = FMath::RoundToInt(SearchCm / GridCm);
		for (int32 IX = -Steps; IX <= Steps; ++IX)
		{
			for (int32 IY = -Steps; IY <= Steps; ++IY)
			{
				const FVector2D P(Centre.X + IX * GridCm, Centre.Y + IY * GridCm);
				const FVector Guess(P.X, P.Y, PackFloorZ + HalfHeight);
				float NearestEnemy = TNumericLimits<float>::Max();
				for (const FVector& L : Enemies) { NearestEnemy = FMath::Min(NearestEnemy, static_cast<float>(FVector::Dist(L, Guess))); }
				float NearestPack = TNumericLimits<float>::Max();
				for (const FVector& L : Pack) { NearestPack = FMath::Min(NearestPack, static_cast<float>(FVector::Dist(L, Guess))); }
				if (NearestEnemy < MinEnemyCm + 50.f || NearestPack > MaxPackCm - 50.f) { continue; }

				// Floor under the point, on the pack's level, flat over a 1 m patch.
				FHitResult Floor;
				const FVector Top(P.X, P.Y, PackFloorZ + 150.f);
				if (!World->LineTraceSingleByObjectType(Floor, Top, Top - FVector(0.f, 0.f, 250.f), Static, Params) || Floor.bStartPenetrating) { continue; }
				const float Slope = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Floor.ImpactNormal.Z, -1.f, 1.f)));
				if (Slope > MaxSlopeDeg || FMath::Abs(Floor.ImpactPoint.Z - PackFloorZ) > FloorLevelCm) { continue; }
				bool bFlat = true;
				for (const FVector2D& D : { FVector2D(50.f, 0.f), FVector2D(-50.f, 0.f), FVector2D(0.f, 50.f), FVector2D(0.f, -50.f) })
				{
					FHitResult Patch;
					const FVector PTop(P.X + D.X, P.Y + D.Y, Top.Z);
					bFlat &= World->LineTraceSingleByObjectType(Patch, PTop, PTop - FVector(0.f, 0.f, 250.f), Static, Params)
						&& FMath::Abs(Patch.ImpactPoint.Z - Floor.ImpactPoint.Z) <= 3.f;
				}
				if (!bFlat) { continue; }

				FCandidate C;
				C.Loc = FVector(P.X, P.Y, Floor.ImpactPoint.Z + HalfHeight + 2.f);
				if (World->OverlapBlockingTestByChannel(C.Loc, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(Radius, HalfHeight), Params)) { continue; }
				FNavLocation OnNav;
				if (!NavSys->ProjectPointToNavigation(C.Loc, OnNav, FVector(50.f, 50.f, 250.f))) { continue; }

				// Recount with the real standing point; sight is the probe's own test (chest to body, static geometry only).
				C.NearestEnemy = TNumericLimits<float>::Max();
				for (const FVector& L : Enemies) { C.NearestEnemy = FMath::Min(C.NearestEnemy, static_cast<float>(FVector::Dist(L, C.Loc))); }
				C.NearestPack = TNumericLimits<float>::Max();
				FVector Seen = FVector::ZeroVector;
				for (const FVector& L : Pack)
				{
					C.NearestPack = FMath::Min(C.NearestPack, static_cast<float>(FVector::Dist(L, C.Loc)));
					FHitResult Block;
					if (FVector::Dist2D(L, C.Loc) <= MaxPackCm && FMath::Abs(L.Z - C.Loc.Z) <= 150.f
						&& !World->LineTraceSingleByObjectType(Block, C.Loc + FVector(0.f, 0.f, 60.f), L + FVector(0.f, 0.f, 40.f), Static, Params))
					{
						++C.InSight;
						Seen += L;
					}
				}
				if (C.NearestEnemy < MinEnemyCm || C.NearestPack > MaxPackCm || C.InSight * 2 < Pack.Num()) { continue; }
				C.PackCentre = Seen / C.InSight;
				C.Room = &Room;
				C.PackSize = Pack.Num();
				C.Slope = Slope;
				Candidates.Add(C);
			}
		}
		UE_LOG(LogAshenWorld, Display, TEXT("ReviewStartAtGoblinRoom: pack room %d '%s' (%d goblins, depth %d): %d candidate start(s)"),
			Room.RoomIndex, *Room.RoomLabel, Pack.Num(), Room.DepthFromShrine, Candidates.Num() - CandidatesBefore);
	}

	// Most goblins in sight, then the shallowest room, then the pack nearest IdealPackCm away. Stable: grid order breaks ties.
	Candidates.StableSort([](const FCandidate& A, const FCandidate& B)
	{
		if (A.InSight != B.InSight) { return A.InSight > B.InSight; }
		if (A.Room->DepthFromShrine != B.Room->DepthFromShrine) { return A.Room->DepthFromShrine < B.Room->DepthFromShrine; }
		return FMath::Abs(A.NearestPack - IdealPackCm) < FMath::Abs(B.NearestPack - IdealPackCm);
	});
	const FCandidate* Pick = nullptr;
	for (const FCandidate& C : Candidates)
	{
		// The pack must be able to walk to the player (and the player to the pack): a full, not partial, nav path.
		const UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(World, C.Loc, C.PackCentre, Knight);
		if (Path && Path->IsValid() && !Path->IsPartial()) { Pick = &C; break; }
	}
	if (!Pick)
	{
		UE_LOG(LogAshenWorld, Error, TEXT("ReviewStartAtGoblinRoom: seed %d has no flat start %.0f-%.0f cm from a same-floor pack of >= %d goblins (%d candidate(s), none with a full nav path)"),
			ActiveSeed, MinEnemyCm, MaxPackCm, MinGoblins, Candidates.Num());
		return false;
	}

	const FRotator Facing(0.f, (Pick->PackCentre - Pick->Loc).Rotation().Yaw, 0.f);
	Knight->SetActorLocationAndRotation(Pick->Loc, Facing, false, nullptr, ETeleportType::TeleportPhysics);
	if (AController* Ctrl = Knight->GetController())
	{
		Ctrl->SetControlRotation(Facing);
	}
	UE_LOG(LogAshenWorld, Display, TEXT("ReviewStartAtGoblinRoom: seed %d pack room %d '%s' (%d goblins, depth %d); player at %s on a %.1f deg floor, %d goblins in sight, nearest pack goblin %.0f cm, nearest enemy %.0f cm (%d candidate start(s))"),
		ActiveSeed, Pick->Room->RoomIndex, *Pick->Room->RoomLabel, Pick->PackSize, Pick->Room->DepthFromShrine, *Pick->Loc.ToCompactString(),
		Pick->Slope, Pick->InSight, Pick->NearestPack, Pick->NearestEnemy, Candidates.Num());
	return true;
}

void AAshenDungeonGameMode::HandleDungeonEnemySlain(AAshenEnemyCharacter* Enemy, int32 /*ShardReward*/)
{
	AAshenCharacter* Knight = BoundKnight.Get();
	if (!Knight)
	{
		return;
	}

	// Recover temporary physical stat loss through real combat deeds (2x faster with reclaimed Soul Fragment!)
	if (TemporaryPhysicalStatPenalty > 0)
	{
		const int32 Gain = IsSoulRecoveryBuffActive() ? 2 : 1;
		StatRecoveryProgress += Gain;

		int32 RecoveredPoints = 0;
		while (StatRecoveryProgress >= 2 && TemporaryPhysicalStatPenalty > 0)
		{
			StatRecoveryProgress -= 2;
			TemporaryPhysicalStatPenalty--;
			RecoveredPoints++;
		}

		if (RecoveredPoints > 0)
		{
			RefreshKnightAttributes(Knight);
			if (UAshenCombatComponent* Combat = Knight->GetCombatComponent())
			{
				Combat->RecordCombatEvent(
					TemporaryPhysicalStatPenalty == 0
						? TEXT("PHYSICAL STATS FULLY RECOVERED!")
						: FString::Printf(TEXT("+%d PHYSICAL STAT RECOVERED (-%d REMAINING)"), RecoveredPoints, TemporaryPhysicalStatPenalty));
			}
		}
	}
}

void AAshenDungeonGameMode::HandleDungeonRoomCleared(int32 /*RoomIndex*/, const FString& RoomLabel, int32 /*BonusShards*/, bool bIsBossVault)
{
	TotalRoomsClearedSession++;
	if (bIsBossVault)
	{
		TotalBossesDefeatedSession++;
	}

	const int32 PrevRank = DeedMilestoneRank;
	DeedMilestoneRank = (TotalRoomsClearedSession / 3) + TotalBossesDefeatedSession;

	if (AAshenCharacter* Knight = BoundKnight.Get())
	{
		// Clearing a full room also accelerates recovering any remaining death stat loss
		if (TemporaryPhysicalStatPenalty > 0)
		{
			TemporaryPhysicalStatPenalty = FMath::Max(0, TemporaryPhysicalStatPenalty - 1);
		}
		RefreshKnightAttributes(Knight);
	}

	const FString MilestoneNote = (DeedMilestoneRank > PrevRank)
		? FString::Printf(TEXT("  |  DEED MILESTONE +%d (+1 STR/VIT/END/INT)!"), DeedMilestoneRank)
		: TEXT("");

	if (bIsBossVault)
	{
		ExpeditionState = EAshenExpeditionState::BossConquered;
		ShowStatusBanner(
			TEXT("BOSS VAULT CONQUERED — CRYSTAL THRESHOLD AWAKENED!"),
			TEXT("Step to the glowing Crystal Threshold [X] for Underway transit to a new dungeon.") + MilestoneNote,
			5.0f);
	}
	else
	{
		ShowStatusBanner(
			FString::Printf(TEXT("%s CLEARED"), *RoomLabel),
			TEXT("Push deeper toward the Boss Vault, or fall back to Camp to recover.") + MilestoneNote,
			3.2f);
	}
}

void AAshenDungeonGameMode::RefreshKnightAttributes(AAshenCharacter* Knight)
{
	if (!Knight || !Knight->GetAttributeSet())
	{
		return;
	}

	UAshenAttributeSet* Attrs = Knight->GetAttributeSet();
	const float DeedBonus = static_cast<float>(FMath::Max(0, DeedMilestoneRank));
	const float PhysLoss  = static_cast<float>(FMath::Clamp(TemporaryPhysicalStatPenalty, 0, 4));

	// Physical stats reflect Level 1 baseline (10) + deed growth - temporary death-rollback loss (clamped >= 6)
	Attrs->SetStrength(FMath::Max(6.f, 10.f + DeedBonus - PhysLoss));
	Attrs->SetAgility(FMath::Max(6.f, 10.f - PhysLoss));
	Attrs->SetDexterity(FMath::Max(6.f, 10.f - PhysLoss));
	Attrs->SetVitality(FMath::Max(6.f, 10.f + DeedBonus - PhysLoss));
	Attrs->SetEndurance(FMath::Max(6.f, 10.f + DeedBonus - PhysLoss));

	// Mental stats are unaffected by physical rollback loss
	Attrs->SetIntelligence(10.f + DeedBonus);
}

FString AAshenDungeonGameMode::GetActiveLoadoutPresetName() const
{
	return (ActiveLoadoutPresetIndex == 0)
		? TEXT("VANGUARD (Q: CHARGE / E: SLAM)")
		: TEXT("EXECUTIONER (Q: SLAM / E: CHARGE)");
}

void AAshenDungeonGameMode::ShowStatusBanner(const FString& Title, const FString& Subtitle, float Duration)
{
	StatusBannerTitle = Title;
	StatusBannerSubtitle = Subtitle;
	StatusBannerTimer = Duration;
}
