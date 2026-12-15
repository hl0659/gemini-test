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
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/PackageName.h"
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
	if (!Knight || !DungeonBuilder.IsValid())
	{
		UE_LOG(LogAshenWorld, Error, TEXT("ReviewStartAtGoblinRoom: no player or no dungeon builder"));
		return false;
	}
	const FAshenPlacedRoomNode* Best = nullptr;
	int32 BestGoblins = 0;
	for (const FAshenPlacedRoomNode& Room : DungeonBuilder->GetLayout().Rooms)
	{
		int32 Goblins = 0;
		bool bSameFloor = true;
		for (const FAshenEncounterSpawnSpec& Spawn : Room.EncounterSpawns)
		{
			Goblins += (Spawn.Role == EAshenEnemyRole::Goblin) ? 1 : 0;
			bSameFloor &= FMath::IsNearlyZero(Spawn.LocalOffset.Z, 1.f);
		}
		if (Goblins >= MinGoblins && bSameFloor && (!Best || Room.DepthFromShrine < Best->DepthFromShrine))
		{
			Best = &Room;
			BestGoblins = Goblins;
		}
	}
	if (!Best)
	{
		UE_LOG(LogAshenWorld, Error, TEXT("ReviewStartAtGoblinRoom: seed %d has no same-floor room with >= %d goblins"), ActiveSeed, MinGoblins);
		return false;
	}
	// Socket 0 is the entry doorway (South, -X); the room's +X points inward toward the spawns.
	FVector DoorPos;
	float DoorYaw = 0.f;
	FAshenDungeonLayoutGenerator::GetSocketWorldTransform(FAshenDungeonLayoutGenerator::GetArchetypeSpec(Best->Archetype), Best->WorldTransform, 0, DoorPos, DoorYaw);
	const FVector Inward = Best->WorldTransform.GetRotation().GetForwardVector().GetSafeNormal2D();
	const FVector PlayerLoc = DoorPos + Inward * 60.f + FVector(0.f, 0.f, 100.f);
	const FRotator Facing(0.f, Inward.Rotation().Yaw, 0.f);
	Knight->SetActorLocationAndRotation(PlayerLoc, Facing, false, nullptr, ETeleportType::TeleportPhysics);
	if (AController* Ctrl = Knight->GetController())
	{
		Ctrl->SetControlRotation(Facing);
	}
	UE_LOG(LogAshenWorld, Display, TEXT("ReviewStartAtGoblinRoom: seed %d room %d '%s' (%d goblins, depth %d); player at its entry doorway %s"),
		ActiveSeed, Best->RoomIndex, *Best->RoomLabel, BestGoblins, Best->DepthFromShrine, *PlayerLoc.ToCompactString());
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
