// Copyright Ashen Spire. All Rights Reserved.

#include "AshenCombatDirectorSubsystem.h"
#include "AshenCombatModule.h"
#include "AshenEnemyCharacter.h"
#include "AshenGameplayTags.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "NavigationData.h"
#include "NavigationSystem.h"

const TCHAR* UAshenCombatDirectorSubsystem::SquadBarksTablePath = TEXT("/Game/Data/AI/DT_AshenSquadBarks.DT_AshenSquadBarks");

namespace
{
	int32 TokenKindIndex(EAshenTokenKind Kind)
	{
		return static_cast<int32>(Kind);
	}

	float SafeNormalizeYawDelta(float TargetYaw, float CurrentYaw)
	{
		return FRotator::NormalizeAxis(TargetYaw - CurrentYaw);
	}

	uint32 DeterministicFnv1a32(const FString& Str)
	{
		uint32 Hash = 2166136261u;
		for (const TCHAR Ch : Str)
		{
			Hash ^= static_cast<uint32>(Ch & 0xFF);
			Hash *= 16777619u;
		}
		return Hash;
	}

	uint32 SplitMix32(uint32 X)
	{
		X += 0x9E3779B9u;
		X = (X ^ (X >> 16)) * 0x85EBCA6Bu;
		X = (X ^ (X >> 13)) * 0xC2B2AE35u;
		return X ^ (X >> 16);
	}
}

bool UAshenCombatDirectorSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UAshenCombatDirectorSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.GetNetMode() == NM_Client)
	{
		bDisabledOnClient = true;
		// Expected on every client (world subsystems exist in all worlds): informational. A real misuse still logs an Error in EnsureServerAuthority.
		UE_LOG(LogAshenCombat, Log, TEXT("UAshenCombatDirectorSubsystem: NM_Client world - director disabled (server-only)."));
	}
}

TStatId UAshenCombatDirectorSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UAshenCombatDirectorSubsystem, STATGROUP_Tickables);
}

bool UAshenCombatDirectorSubsystem::EnsureServerAuthority(const TCHAR* CallerName) const
{
	const UWorld* World = GetWorld();
	if (!World || bDisabledOnClient || World->GetNetMode() == NM_Client)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("UAshenCombatDirectorSubsystem::%s called without server authority (NetMode=%d)."),
			CallerName, World ? static_cast<int32>(World->GetNetMode()) : -1);
		return false;
	}
	return true;
}

double UAshenCombatDirectorSubsystem::GetDirectorTimeSec() const
{
	const UWorld* World = GetWorld();
	return World ? static_cast<double>(World->GetTimeSeconds()) : 0.0;
}

void UAshenCombatDirectorSubsystem::SetTuning(const FAshenDirectorTuning& InTuning)
{
	Tuning = InTuning;
	Tuning.MaxConcurrentAttackers_K = FMath::Max(1, Tuning.MaxConcurrentAttackers_K);
	Tuning.MaxConcurrentHeavy_H = FMath::Clamp(Tuning.MaxConcurrentHeavy_H, 0, Tuning.MaxConcurrentAttackers_K);
	Tuning.MaxConcurrentSpecial_S = FMath::Clamp(Tuning.MaxConcurrentSpecial_S, 0, Tuning.MaxConcurrentAttackers_K);
	Tuning.MinAttackStartGapSec = FMath::Max(0.f, Tuning.MinAttackStartGapSec);
	Tuning.MaxTokenLeaseSec = FMath::Clamp(Tuning.MaxTokenLeaseSec, 0.2f, 3.0f);
	Tuning.SlotLeaseTimeoutSec = FMath::Clamp(Tuning.SlotLeaseTimeoutSec, 0.2f, 3.0f);
}

bool UAshenCombatDirectorSubsystem::RegisterSquad(FName SquadId, const FAshenSquadConfig& Config)
{
	if (!EnsureServerAuthority(TEXT("RegisterSquad")) || SquadId.IsNone())
	{
		return false;
	}

	FSquadState& State = Squads.FindOrAdd(SquadId);
	State.SquadId = SquadId;
	State.Config = Config;
	State.Config.MaxConcurrentAttackers = FMath::Max(1, State.Config.MaxConcurrentAttackers);
	State.Config.MaxConcurrentHeavy = FMath::Clamp(State.Config.MaxConcurrentHeavy, 0, State.Config.MaxConcurrentAttackers);
	State.Config.MaxConcurrentSpecial = FMath::Clamp(State.Config.MaxConcurrentSpecial, 0, State.Config.MaxConcurrentAttackers);
	State.Config.SharedEncounterCapSolo = FMath::Max(0, State.Config.SharedEncounterCapSolo);
	State.Config.SharedEncounterCapCoop = FMath::Max(0, State.Config.SharedEncounterCapCoop);
	return true;
}

void UAshenCombatDirectorSubsystem::ResetSquad(FName SquadId)
{
	if (SquadId.IsNone())
	{
		return;
	}
	// Release all active token leases & ring slots belonging to SquadId BEFORE zeroing squad state so stale
	// leases from the cleared pack can never later decrement the newly spawned pack's InUse counters (S4).
	for (int32 i = ActiveLeases.Num() - 1; i >= 0; --i)
	{
		if (ActiveLeases[i].SquadId == SquadId)
		{
			ReleaseLeaseInternal(i, false);
		}
	}
	for (auto& RingPair : TargetRings)
	{
		for (FRingSlot& Slot : RingPair.Value.Slots)
		{
			if (AActor* Occ = Slot.Occupant.Get())
			{
				if (const FAgentRecord* Rec = RegisteredAgents.Find(TObjectKey<AActor>(Occ)))
				{
					if (Rec->SquadId == SquadId)
					{
						Slot.Occupant.Reset();
						Slot.LastRenewTime = 0.0;
					}
				}
			}
		}
	}
	if (FSquadState* State = Squads.Find(SquadId))
	{
		const FAshenSquadConfig SavedCfg = State->Config;
		*State = FSquadState{};
		State->SquadId = SquadId;
		State->Config = SavedCfg;
	}
}

bool UAshenCombatDirectorSubsystem::GetSquadConfig(FName SquadId, FAshenSquadConfig& OutConfig) const
{
	if (const FSquadState* State = SquadId.IsNone() ? nullptr : Squads.Find(SquadId))
	{
		OutConfig = State->Config;
		return true;
	}
	return false;
}

bool UAshenCombatDirectorSubsystem::ComputeSeededMoraleRegroupFlip(FName SquadId, int32 EncounterSeed)
{
	const uint32 NameHash = DeterministicFnv1a32(SquadId.ToString());
	const uint32 Mixed = SplitMix32(static_cast<uint32>(EncounterSeed) ^ NameHash);
	return (Mixed & 1u) != 0u;
}

bool UAshenCombatDirectorSubsystem::TryClaimInitialDetectRoar(FName SquadId)
{
	if (!EnsureServerAuthority(TEXT("TryClaimInitialDetectRoar")) || SquadId.IsNone())
	{
		return false;
	}
	FSquadState* Squad = Squads.Find(SquadId);
	if (!Squad || Squad->bInitialDetectRoarClaimed)
	{
		return false;
	}
	Squad->bInitialDetectRoarClaimed = true;
	Squad->LastWaitTauntTime = GetDirectorTimeSec();
	return true;
}

void UAshenCombatDirectorSubsystem::NotifySquadMeleeEngagement(FName SquadId)
{
	if (SquadId.IsNone())
	{
		return;
	}
	if (FSquadState* Squad = Squads.Find(SquadId))
	{
		if (!Squad->bSquadWasInCloseMelee)
		{
			Squad->bSquadWasInCloseMelee = true;
			Squad->LastWaitTauntTime = GetDirectorTimeSec();
		}
	}
}

bool UAshenCombatDirectorSubsystem::TryClaimChaseRallyRoar(FName SquadId, float CooldownSec)
{
	if (!EnsureServerAuthority(TEXT("TryClaimChaseRallyRoar")) || SquadId.IsNone())
	{
		return false;
	}
	FSquadState* Squad = Squads.Find(SquadId);
	if (!Squad || !Squad->bSquadWasInCloseMelee)
	{
		return false;
	}
	const double Now = GetDirectorTimeSec();
	if ((Now - Squad->LastChaseRallyRoarTime) < static_cast<double>(FMath::Max(1.f, CooldownSec)))
	{
		return false;
	}
	Squad->LastChaseRallyRoarTime = Now;
	return true;
}

bool UAshenCombatDirectorSubsystem::TryClaimWaitTaunt(FName SquadId, float CooldownSec)
{
	if (!EnsureServerAuthority(TEXT("TryClaimWaitTaunt")) || SquadId.IsNone())
	{
		return false;
	}
	FSquadState* Squad = Squads.Find(SquadId);
	if (!Squad || !Squad->bSquadWasInCloseMelee)
	{
		return false;
	}
	const double Now = GetDirectorTimeSec();
	if ((Now - Squad->LastWaitTauntTime) < FMath::Max(1.0f, CooldownSec))
	{
		return false;
	}
	Squad->LastWaitTauntTime = Now;
	return true;
}

bool UAshenCombatDirectorSubsystem::IsFarthestLivingSquadMember(FName SquadId, const AActor* Agent, const AActor* Target) const
{
	if (SquadId.IsNone() || !Agent || !Target)
	{
		return false;
	}
	const FVector TargetLoc = Target->GetActorLocation();
	const float MyDistSq = FVector::DistSquared2D(Agent->GetActorLocation(), TargetLoc);
	for (const auto& Pair : RegisteredAgents)
	{
		const FAgentRecord& Rec = Pair.Value;
		const AActor* Other = Rec.Agent.Get();
		if (!Other || Other == Agent || Rec.SquadId != SquadId)
		{
			continue;
		}
		if (const AAshenEnemyCharacter* Enemy = Cast<AAshenEnemyCharacter>(Other))
		{
			if (Enemy->IsDefeated())
			{
				continue;
			}
		}
		if (FVector::DistSquared2D(Other->GetActorLocation(), TargetLoc) > MyDistSq + 100.f)
		{
			return false;
		}
	}
	return true;
}

EAshenSquadMoraleState UAshenCombatDirectorSubsystem::EvaluateSquadMoraleOnCasualty(FName SquadId, AActor* ThreatActor, const FVector& CasualtyLoc)
{
	if (!EnsureServerAuthority(TEXT("EvaluateSquadMoraleOnCasualty")) || SquadId.IsNone())
	{
		return EAshenSquadMoraleState::Steady;
	}
	FSquadState* Squad = Squads.Find(SquadId);
	if (!Squad)
	{
		return EAshenSquadMoraleState::Steady;
	}
	if (Squad->bMoraleResolved)
	{
		return Squad->MoraleState;
	}
	if (Squad->PeakMemberCount < 3)
	{
		return EAshenSquadMoraleState::Steady;
	}

	int32 LivingCount = 0;
	bool bAnyMoraleCheckedMember = false;
	FVector SurvivorCenter = FVector::ZeroVector;
	for (const auto& Pair : RegisteredAgents)
	{
		const FAgentRecord& Rec = Pair.Value;
		const AActor* Member = Rec.Agent.Get();
		if (!Member || Rec.SquadId != SquadId || !Rec.Archetype.IsValid())
		{
			continue;
		}
		if (const AAshenEnemyCharacter* Enemy = Cast<AAshenEnemyCharacter>(Member))
		{
			if (Enemy->IsDefeated())
			{
				continue;
			}
		}
		LivingCount++;
		SurvivorCenter += Member->GetActorLocation();
		if (Rec.Archetype->bChecksPackMorale)
		{
			bAnyMoraleCheckedMember = true;
		}
	}

	if (!bAnyMoraleCheckedMember || LivingCount <= 0 || LivingCount * 2 > Squad->PeakMemberCount)
	{
		return EAshenSquadMoraleState::Steady;
	}

	SurvivorCenter /= static_cast<float>(LivingCount);
	Squad->bMoraleResolved = true;

	const bool bRegroup = ComputeSeededMoraleRegroupFlip(SquadId, Squad->Config.EncounterSeed);
	if (!bRegroup)
	{
		Squad->MoraleState = EAshenSquadMoraleState::FleePermanently;
		const FVector ThreatLoc = ThreatActor ? ThreatActor->GetActorLocation() : CasualtyLoc;
		OnSquadFleeStarted.Broadcast(SquadId, ThreatLoc);
		return Squad->MoraleState;
	}

	// RegroupWithReinforcements: compute rally point away from ThreatActor, mark Regrouping, and request reinforcements synchronously.
	FVector RetreatDir = FVector::ForwardVector;
	if (ThreatActor)
	{
		RetreatDir = (SurvivorCenter - ThreatActor->GetActorLocation()).GetSafeNormal2D();
	}
	else
	{
		RetreatDir = (SurvivorCenter - CasualtyLoc).GetSafeNormal2D();
	}
	if (RetreatDir.IsNearlyZero())
	{
		RetreatDir = FVector::ForwardVector;
	}
	Squad->RegroupRallyLocation = SurvivorCenter + RetreatDir * 480.f;
	Squad->RegroupRallyLocation.Z = SurvivorCenter.Z;
	Squad->MoraleState = EAshenSquadMoraleState::Regrouping;
	Squad->RegroupEndTime = GetDirectorTimeSec() + 2.0;

	if (!Squad->bReinforcementsSpawned)
	{
		Squad->bReinforcementsSpawned = true;
		const uint32 CountHash = SplitMix32(static_cast<uint32>(Squad->Config.EncounterSeed) ^ 0x51A7u);
		const int32 ReinforceCount = 2 + static_cast<int32>(CountHash & 1u); // deterministic 2 or 3 reinforcements
		OnSquadReinforcementsRequested.Broadcast(SquadId, Squad->RegroupRallyLocation, ReinforceCount, Squad->Config.EncounterSeed + 101);
	}
	return Squad->MoraleState;
}

EAshenSquadMoraleState UAshenCombatDirectorSubsystem::GetSquadMoraleState(FName SquadId) const
{
	const FSquadState* Squad = SquadId.IsNone() ? nullptr : Squads.Find(SquadId);
	return Squad ? Squad->MoraleState : EAshenSquadMoraleState::Steady;
}

FVector UAshenCombatDirectorSubsystem::GetSquadRallyLocation(FName SquadId) const
{
	const FSquadState* Squad = SquadId.IsNone() ? nullptr : Squads.Find(SquadId);
	return Squad ? Squad->RegroupRallyLocation : FVector::ZeroVector;
}

bool UAshenCombatDirectorSubsystem::HasSquadMoraleResolved(FName SquadId) const
{
	const FSquadState* Squad = SquadId.IsNone() ? nullptr : Squads.Find(SquadId);
	return Squad ? Squad->bMoraleResolved : false;
}

void UAshenCombatDirectorSubsystem::SetSquadFleeDestination(
	FName SquadId,
	const FVector& Destination,
	FName JoinSquadId,
	const FVector& ChokePointLocation,
	const FVector& ChokeInwardDir)
{
	if (!EnsureServerAuthority(TEXT("SetSquadFleeDestination")) || SquadId.IsNone())
	{
		return;
	}
	if (FSquadState* Squad = Squads.Find(SquadId))
	{
		Squad->bHasFleeDestination = true;
		Squad->FleeDestination = Destination;
		Squad->FleeJoinSquadId = JoinSquadId;
		Squad->FleeChokePoint = ChokePointLocation;
		Squad->FleeChokeInwardDir = ChokeInwardDir.GetSafeNormal2D();
		if (Squad->MoraleState == EAshenSquadMoraleState::Regrouping && !JoinSquadId.IsNone())
		{
			// Give dungeon regrouping survivors enough time to sprint down the corridor into the next room's ambush choke point.
			Squad->RegroupEndTime = FMath::Max(Squad->RegroupEndTime, GetDirectorTimeSec() + 14.0);
		}
	}
}

bool UAshenCombatDirectorSubsystem::GetSquadFleeDestination(
	FName SquadId,
	FVector& OutDestination,
	FName& OutJoinSquadId,
	FVector* OutChokePoint,
	FVector* OutChokeInwardDir) const
{
	OutDestination = FVector::ZeroVector;
	OutJoinSquadId = NAME_None;
	if (OutChokePoint) { *OutChokePoint = FVector::ZeroVector; }
	if (OutChokeInwardDir) { *OutChokeInwardDir = FVector::ZeroVector; }
	if (const FSquadState* Squad = SquadId.IsNone() ? nullptr : Squads.Find(SquadId))
	{
		if (Squad->bHasFleeDestination)
		{
			OutDestination = Squad->FleeDestination;
			OutJoinSquadId = Squad->FleeJoinSquadId;
			if (OutChokePoint) { *OutChokePoint = Squad->FleeChokePoint; }
			if (OutChokeInwardDir) { *OutChokeInwardDir = Squad->FleeChokeInwardDir; }
			return true;
		}
	}
	return false;
}

bool UAshenCombatDirectorSubsystem::RegisterAgent(AActor* Agent, const UAshenEnemyArchetype* Archetype, FName SquadId)
{
	if (!EnsureServerAuthority(TEXT("RegisterAgent")) || !Agent)
	{
		return false;
	}
	if (!Archetype)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("UAshenCombatDirectorSubsystem::RegisterAgent: null Archetype for '%s'."), *GetNameSafe(Agent));
		return false;
	}

	FString ValidationErr;
	if (!Archetype->Validate(ValidationErr))
	{
		UE_LOG(LogAshenCombat, Error, TEXT("UAshenCombatDirectorSubsystem::RegisterAgent: invalid Archetype '%s' for '%s': %s"),
			*GetNameSafe(Archetype), *GetNameSafe(Agent), *ValidationErr);
		return false;
	}

	if (!SquadId.IsNone() && !Squads.Contains(SquadId))
	{
		UE_LOG(LogAshenCombat, Error, TEXT("UAshenCombatDirectorSubsystem::RegisterAgent: unknown SquadId '%s' for '%s' (call RegisterSquad first)."),
			*SquadId.ToString(), *GetNameSafe(Agent));
		return false;
	}

	FAgentRecord& Rec = RegisteredAgents.FindOrAdd(TObjectKey<AActor>(Agent));
	Rec.Agent = Agent;
	Rec.Archetype = Archetype;
	Rec.SquadId = SquadId;
	Rec.WaitingSinceTime = -1.0;
	Rec.LastRequestTime = -1.0;
	if (!SquadId.IsNone())
	{
		if (FSquadState* Squad = Squads.Find(SquadId))
		{
			const int32 LivingNow = GetLivingSquadMemberCount(SquadId);
			Squad->PeakMemberCount = FMath::Max(Squad->PeakMemberCount, LivingNow);
		}
	}
	return true;
}

void UAshenCombatDirectorSubsystem::UnregisterAgent(AActor* Agent)
{
	if (!Agent)
	{
		return;
	}

	const TObjectKey<AActor> Key(Agent);
	RegisteredAgents.Remove(Key);

	for (int32 i = ActiveLeases.Num() - 1; i >= 0; --i)
	{
		if (ActiveLeases[i].Agent.Get() == Agent)
		{
			ReleaseLeaseInternal(i, false);
		}
	}

	for (auto& Pair : TargetRings)
	{
		for (FRingSlot& Slot : Pair.Value.Slots)
		{
			if (Slot.Occupant.Get() == Agent)
			{
				Slot.Occupant.Reset();
				Slot.LastRenewTime = 0.0;
			}
		}
	}
}

bool UAshenCombatDirectorSubsystem::IsAgentRegistered(const AActor* Agent) const
{
	if (!Agent)
	{
		return false;
	}
	const FAgentRecord* Rec = RegisteredAgents.Find(TObjectKey<AActor>(Agent));
	return Rec && Rec->Agent.IsValid() && Rec->Archetype.IsValid();
}

bool UAshenCombatDirectorSubsystem::GetActiveSquadEvent(FName SquadId, EAshenSquadEventKind Kind, AActor*& OutSubject, AActor*& OutTarget) const
{
	OutSubject = nullptr;
	OutTarget = nullptr;
	const FSquadState* Squad = SquadId.IsNone() ? nullptr : Squads.Find(SquadId);
	if (!Squad)
	{
		return false;
	}
	const double Now = GetDirectorTimeSec();
	for (int32 i = Squad->Events.Num() - 1; i >= 0; --i)
	{
		const FSquadEvent& Ev = Squad->Events[i];
		if (Ev.Kind == Kind && Ev.ExpireTime > Now && Ev.TargetActor.IsValid())
		{
			OutSubject = Ev.SubjectActor.Get();
			OutTarget = Ev.TargetActor.Get();
			return true;
		}
	}
	return false;
}

bool UAshenCombatDirectorSubsystem::PublishSquadEvent(FName SquadId, EAshenSquadEventKind Kind, AActor* SubjectActor, AActor* TargetActor, float DurationSec)
{
	if (!EnsureServerAuthority(TEXT("PublishSquadEvent")) || SquadId.IsNone())
	{
		return false;
	}

	FSquadState* Squad = Squads.Find(SquadId);
	if (!Squad)
	{
		return false;
	}

	const double Now = GetDirectorTimeSec();
	FSquadEvent Ev;
	Ev.Kind = Kind;
	Ev.SubjectActor = SubjectActor;
	Ev.TargetActor = TargetActor;
	Ev.ExpireTime = Now + FMath::Clamp(DurationSec, 0.1f, 5.0f);
	Squad->Events.Add(Ev);
	return true;
}

const UDataTable* UAshenCombatDirectorSubsystem::LoadSquadBarksTable()
{
	static bool bLoggedMissingTable = false;
	const UDataTable* Table = LoadObject<UDataTable>(nullptr, SquadBarksTablePath);
	if (!Table && !bLoggedMissingTable)
	{
		bLoggedMissingTable = true;
		UE_LOG(LogAshenCombat, Error, TEXT("UAshenCombatDirectorSubsystem: missing required squad barks DataTable '%s' (run tools/ue5_build_enemy_ai_assets.py; no silent fallback)."),
			SquadBarksTablePath);
	}
	return Table;
}

bool UAshenCombatDirectorSubsystem::TrySelectSquadBarkRow(FName SquadId, EAshenSquadEventKind Kind, const FGameplayTag& SpeakerRoleTag, FName& OutRowName, bool bBypassCooldown)
{
	OutRowName = NAME_None;
	if (!EnsureServerAuthority(TEXT("TrySelectSquadBarkRow")) || SquadId.IsNone())
	{
		return false;
	}
	FSquadState* Squad = Squads.Find(SquadId);
	if (!Squad)
	{
		return false;
	}
	const UDataTable* Table = LoadSquadBarksTable();
	if (!Table || Table->GetRowStruct() != FAshenSquadBarkRow::StaticStruct())
	{
		return false;
	}

	const double Now = GetDirectorTimeSec();
	TArray<TPair<FName, const FAshenSquadBarkRow*>, TInlineAllocator<8>> ExactMatches;
	TArray<TPair<FName, const FAshenSquadBarkRow*>, TInlineAllocator<8>> WildcardMatches;
	for (const FName& RowName : Table->GetRowNames())
	{
		const FAshenSquadBarkRow* Row = Table->FindRow<FAshenSquadBarkRow>(RowName, TEXT("TrySelectSquadBarkRow"), false);
		if (!Row || Row->EventKind != Kind || Row->SubtitleText.IsEmpty())
		{
			continue;
		}
		if (Row->SpeakerRoleTag.IsValid())
		{
			if (SpeakerRoleTag.IsValid() && Row->SpeakerRoleTag == SpeakerRoleTag)
			{
				ExactMatches.Emplace(RowName, Row);
			}
		}
		else
		{
			WildcardMatches.Emplace(RowName, Row);
		}
	}

	const auto& Pool = (ExactMatches.Num() > 0) ? ExactMatches : WildcardMatches;
	if (Pool.Num() == 0)
	{
		return false;
	}

	const int32 PickIdx = Squad->BarkPickCursor % Pool.Num();
	const auto& Picked = Pool[PickIdx];
	const float Cooldown = FMath::Max(0.5f, Picked.Value->SquadCooldownSec);
	if (!bBypassCooldown && Now - Squad->LastBarkTime < static_cast<double>(Cooldown))
	{
		return false;
	}

	Squad->LastBarkTime = Now;
	Squad->BarkPickCursor++;
	OutRowName = Picked.Key;
	return true;
}

int32 UAshenCombatDirectorSubsystem::GetLivingSquadMemberCount(FName SquadId, const AActor* ExcludeActor) const
{
	if (SquadId.IsNone())
	{
		return 0;
	}
	int32 Count = 0;
	for (const auto& Pair : RegisteredAgents)
	{
		const FAgentRecord& Rec = Pair.Value;
		const AActor* Agent = Rec.Agent.Get();
		if (!Agent || Agent == ExcludeActor || Rec.SquadId != SquadId)
		{
			continue;
		}
		if (const AAshenEnemyCharacter* Enemy = Cast<AAshenEnemyCharacter>(Agent))
		{
			if (Enemy->IsDefeated())
			{
				continue;
			}
		}
		Count++;
	}
	return Count;
}

int32 UAshenCombatDirectorSubsystem::GetSquadPeakMemberCount(FName SquadId) const
{
	const FSquadState* Squad = SquadId.IsNone() ? nullptr : Squads.Find(SquadId);
	return Squad ? Squad->PeakMemberCount : 0;
}

bool UAshenCombatDirectorSubsystem::CanSquadUseGapCloser(FName SquadId, float MinGapSec) const
{
	const FSquadState* Squad = SquadId.IsNone() ? nullptr : Squads.Find(SquadId);
	if (!Squad)
	{
		return true;
	}
	return (GetDirectorTimeSec() - Squad->LastGapCloserTime) >= static_cast<double>(FMath::Max(0.f, MinGapSec));
}

void UAshenCombatDirectorSubsystem::RecordSquadGapCloser(FName SquadId)
{
	if (FSquadState* Squad = SquadId.IsNone() ? nullptr : Squads.Find(SquadId))
	{
		Squad->LastGapCloserTime = GetDirectorTimeSec();
	}
}

void UAshenCombatDirectorSubsystem::BuildDefaultSlotsForRing(FTargetRing& Ring) const
{
	Ring.Slots.Reset();

	auto AddBand = [&Ring](EAshenSlotKind Kind, int32 Count, float RadiusCm, const TArray<float>& Angles)
	{
		for (int32 i = 0; i < Count && i < Angles.Num(); ++i)
		{
			FRingSlot Slot;
			Slot.Kind = Kind;
			Slot.LocalYawDeg = Angles[i];
			Slot.RadiusCm = RadiusCm;
			Ring.Slots.Add(Slot);
		}
	};

	// Front cone: within +-35 deg of target view
	TArray<float> FrontAngles;
	if (Tuning.FrontSlotCount == 1)
	{
		FrontAngles.Add(0.f);
	}
	else if (Tuning.FrontSlotCount > 1)
	{
		for (int32 i = 0; i < Tuning.FrontSlotCount; ++i)
		{
			const float Alpha = static_cast<float>(i) / static_cast<float>(Tuning.FrontSlotCount - 1);
			FrontAngles.Add(FMath::Lerp(-35.f, 35.f, Alpha));
		}
	}
	AddBand(EAshenSlotKind::Front, Tuning.FrontSlotCount, Tuning.FrontRadiusCm, FrontAngles);

	// Flank slots: true wide flanks at +-115..145 deg (genuinely beside/behind the player's view cone, not dead-center)
	TArray<float> FlankAngles;
	for (int32 i = 0; i < Tuning.FlankSlotCount; ++i)
	{
		const float Sign = (i % 2 == 0) ? -1.f : 1.f;
		const int32 PairIdx = i / 2;
		FlankAngles.Add(Sign * (115.f + PairIdx * 30.f));
	}
	AddBand(EAshenSlotKind::Flank, Tuning.FlankSlotCount, Tuning.FlankRadiusCm, FlankAngles);

	// Ranged slots: behind front cone (-45..+45 deg at 900 cm)
	TArray<float> RangedAngles;
	if (Tuning.RangedSlotCount == 1)
	{
		RangedAngles.Add(0.f);
	}
	else if (Tuning.RangedSlotCount > 1)
	{
		for (int32 i = 0; i < Tuning.RangedSlotCount; ++i)
		{
			const float Alpha = static_cast<float>(i) / static_cast<float>(Tuning.RangedSlotCount - 1);
			RangedAngles.Add(FMath::Lerp(-45.f, 45.f, Alpha));
		}
	}
	AddBand(EAshenSlotKind::Ranged, Tuning.RangedSlotCount, Tuning.RangedRadiusCm, RangedAngles);

	// Outer wait ring evenly distributed around 360 deg
	TArray<float> WaitAngles;
	for (int32 i = 0; i < Tuning.WaitSlotCount; ++i)
	{
		WaitAngles.Add(-180.f + (360.f * static_cast<float>(i) / static_cast<float>(FMath::Max(1, Tuning.WaitSlotCount))));
	}
	AddBand(EAshenSlotKind::Wait, Tuning.WaitSlotCount, Tuning.WaitRadiusCm, WaitAngles);
}

int32 UAshenCombatDirectorSubsystem::AppendOverflowWaitSlot(FTargetRing& Ring) const
{
	int32 WaitCount = 0;
	for (const FRingSlot& S : Ring.Slots)
	{
		if (S.Kind == EAshenSlotKind::Wait)
		{
			WaitCount++;
		}
	}
	FRingSlot Overflow;
	Overflow.Kind = EAshenSlotKind::Wait;
	Overflow.LocalYawDeg = FRotator::NormalizeAxis(22.5f + WaitCount * 37.5f);
	Overflow.RadiusCm = Tuning.WaitRadiusCm + 90.f;
	return Ring.Slots.Add(Overflow);
}

FVector UAshenCombatDirectorSubsystem::GetRawSlotLocation(const FTargetRing& Ring, const FRingSlot& Slot, const FVector& TargetLoc) const
{
	const float WorldYawRad = FMath::DegreesToRadians(Ring.AnchorYawDeg + Slot.LocalYawDeg);
	return TargetLoc + FVector(FMath::Cos(WorldYawRad), FMath::Sin(WorldYawRad), 0.f) * Slot.RadiusCm;
}

void UAshenCombatDirectorSubsystem::RefreshRingSlotNav(FTargetRing& Ring, double Now)
{
	if (Now - Ring.LastNavRefreshTime < Tuning.SlotNavRefreshSec)
	{
		return;
	}
	Ring.LastNavRefreshTime = Now;
	const AActor* Target = Ring.Target.Get();
	UWorld* World = GetWorld();
	UNavigationSystemV1* NavSys = World ? FNavigationSystem::GetCurrent<UNavigationSystemV1>(World) : nullptr;
	const ANavigationData* NavData = NavSys ? NavSys->GetDefaultNavDataInstance(FNavigationSystem::DontCreate) : nullptr;
	if (!Target || !NavData)
	{
		// No navmesh (headless tests): pure ring geometry, every slot usable.
		for (FRingSlot& S : Ring.Slots)
		{
			S.bNavValid = true;
			S.bHasNavLocation = false;
		}
		return;
	}
	const FVector TargetLoc = Target->GetActorLocation();
	FNavLocation TargetNav;
	const bool bTargetOnNav = NavSys->ProjectPointToNavigation(TargetLoc, TargetNav, FVector(80.f, 80.f, 250.f));
	TArray<FVector, TInlineAllocator<24>> Accepted;
	for (FRingSlot& S : Ring.Slots)
	{
		const bool bWasValid = S.bNavValid;
		FNavLocation Proj;
		bool bValid = NavSys->ProjectPointToNavigation(GetRawSlotLocation(Ring, S, TargetLoc), Proj, FVector(100.f, 100.f, 250.f));
		if (bValid && bTargetOnNav)
		{
			// A wall between the target and the slot (doorway, corridor): the slot is not a place to fight from.
			FVector HitLoc;
			if (NavData->Raycast(TargetNav.Location, Proj.Location, HitLoc, NavData->GetDefaultQueryFilter()))
			{
				bValid = FVector::Dist2D(HitLoc, Proj.Location) < 60.f;
			}
		}
		if (bValid)
		{
			// Projection can pull several slots onto the same strip of floor (corridors): keep only the first.
			for (const FVector& A : Accepted)
			{
				if (FVector::Dist2D(A, Proj.Location) < Tuning.MinSlotSpacingCm)
				{
					bValid = false;
					break;
				}
			}
		}
		S.bNavValid = bValid;
		S.bHasNavLocation = bValid;
		if (bValid)
		{
			S.NavLocation = Proj.Location;
			Accepted.Add(Proj.Location);
		}
		else if (bWasValid)
		{
			Stats.SlotsNavRejected++;
		}
	}
}

// --- Pack skirmish: engage cap + orbit sectors ------------------------------------------------------------------

UAshenCombatDirectorSubsystem::FSkirmishBoard& UAshenCombatDirectorSubsystem::FindOrCreateSkirmishBoard(AActor* Target)
{
	return SkirmishBoards.FindOrAdd(TObjectKey<AActor>(Target));
}

void UAshenCombatDirectorSubsystem::PruneSkirmishBoard(FSkirmishBoard& Board, double Now)
{
	const auto IsGone = [&](const TWeakObjectPtr<AActor>& Agent, double RenewTime)
	{
		const AAshenEnemyCharacter* Enemy = Cast<AAshenEnemyCharacter>(Agent.Get());
		return !Agent.IsValid() || Now - RenewTime > Tuning.SkirmishLeaseSec || (Enemy && Enemy->IsDefeated());
	};
	Board.Engagers.RemoveAll([&](const FSkirmishEngager& E) { return IsGone(E.Agent, E.RenewTime); });
	const int32 Before = Board.Orbiters.Num();
	Board.Orbiters.RemoveAll([&](const FSkirmishOrbiter& O) { return IsGone(O.Agent, O.RenewTime); });
	Board.bOrbitDirty |= Board.Orbiters.Num() != Before;
}

void UAshenCombatDirectorSubsystem::RefreshSkirmishNav(FSkirmishBoard& Board, AActor* Target, double Now)
{
	const int32 NumStrike = FMath::Max(4, Tuning.SkirmishStrikePositions);
	const int32 NumSectors = FMath::Max(8, Tuning.SkirmishOrbitSectors);
	if (Now - Board.LastNavRefresh < Tuning.SkirmishNavRefreshSec && Board.StrikeValid.Num() == NumStrike && Board.SectorValid.Num() == NumSectors)
	{
		return;
	}
	Board.LastNavRefresh = Now;
	Board.StrikeLocations.SetNum(NumStrike);
	Board.StrikeValid.Init(true, NumStrike);
	const TArray<bool> OldSectors = Board.SectorValid;
	Board.SectorValid.Init(true, NumSectors);
	const FVector TargetLoc = Target->GetActorLocation();
	UWorld* World = GetWorld();
	UNavigationSystemV1* NavSys = World ? FNavigationSystem::GetCurrent<UNavigationSystemV1>(World) : nullptr;
	const ANavigationData* NavData = NavSys ? NavSys->GetDefaultNavDataInstance(FNavigationSystem::DontCreate) : nullptr;
	FNavLocation TargetNav;
	const bool bNav = NavData && NavSys->ProjectPointToNavigation(TargetLoc, TargetNav, FVector(80.f, 80.f, 250.f));
	// A point is open when it projects onto the navmesh near where it was asked for and nothing blocks the way from the
	// target to it (a doorway wall, the room edge).
	const auto Probe = [&](const FVector& Raw, float MinReachFraction, FVector& OutLoc) -> bool
	{
		OutLoc = Raw;
		if (!bNav)
		{
			return true;  // no navmesh (headless tests): pure geometry, everything open
		}
		FNavLocation Proj;
		if (!NavSys->ProjectPointToNavigation(Raw, Proj, FVector(100.f, 100.f, 250.f)) || FVector::Dist2D(Proj.Location, Raw) > 100.f)
		{
			return false;
		}
		FVector Hit;
		if (NavData->Raycast(TargetNav.Location, Proj.Location, Hit, NavData->GetDefaultQueryFilter())
			&& FVector::Dist2D(Hit, TargetNav.Location) < MinReachFraction * FVector::Dist2D(Raw, TargetLoc))
		{
			return false;
		}
		OutLoc = Proj.Location;
		return true;
	};
	for (int32 i = 0; i < NumStrike; ++i)
	{
		const FVector Dir = FRotator(0.f, i * 360.f / NumStrike, 0.f).Vector();
		Board.StrikeValid[i] = Probe(TargetLoc + Dir * Board.StrikeRadiusCm, 0.9f, Board.StrikeLocations[i]);
	}
	for (int32 i = 0; i < NumSectors; ++i)
	{
		const FVector Dir = FRotator(0.f, i * 360.f / NumSectors, 0.f).Vector();
		FVector Unused;
		Board.SectorValid[i] = Probe(TargetLoc + Dir * Board.ProbeRadiusCm, 0.8f, Unused);
	}
	Board.bOrbitDirty |= OldSectors != Board.SectorValid;
}

bool UAshenCombatDirectorSubsystem::RequestEngage(AActor* Agent, AActor* Target, int32 MaxEngagers, float StrikeRadiusCm, FVector& OutStrikeLocation)
{
	if (!EnsureServerAuthority(TEXT("RequestEngage")) || !Agent || !Target || MaxEngagers <= 0)
	{
		return false;
	}
	const double Now = GetDirectorTimeSec();
	FSkirmishBoard& Board = FindOrCreateSkirmishBoard(Target);
	PruneSkirmishBoard(Board, Now);
	if (!FMath::IsNearlyEqual(Board.StrikeRadiusCm, StrikeRadiusCm, 5.f))
	{
		Board.StrikeRadiusCm = StrikeRadiusCm;
		Board.LastNavRefresh = -1000.0;
	}
	if (Board.ProbeRadiusCm <= 0.f)
	{
		Board.ProbeRadiusCm = 550.f;
	}
	RefreshSkirmishNav(Board, Target, Now);
	const int32 NumStrike = Board.StrikeValid.Num();
	const float Step = 360.f / NumStrike;
	const auto PosYaw = [&](int32 i) { return i * Step; };

	FSkirmishEngager* Mine = Board.Engagers.FindByPredicate([&](const FSkirmishEngager& E) { return E.Agent.Get() == Agent; });
	if (Mine && Board.StrikeValid.IsValidIndex(Mine->Position) && Board.StrikeValid[Mine->Position])
	{
		Mine->RenewTime = Now;
		OutStrikeLocation = Board.StrikeLocations[Mine->Position];
		return true;
	}
	int32 OpenCount = 0;
	for (bool bValid : Board.StrikeValid) { OpenCount += bValid ? 1 : 0; }
	const int32 Cap = FMath::Min(MaxEngagers, FMath::Max(1, OpenCount / 2));
	const int32 Others = Board.Engagers.Num() - (Mine ? 1 : 0);
	if (Others >= Cap)
	{
		if (Mine) { Board.Engagers.RemoveAll([&](const FSkirmishEngager& E) { return E.Agent.Get() == Agent; }); }
		Stats.SkirmishEngageDenials++;
		return false;
	}
	// Free open position, as far (by angle) from the other engagers as possible but close to where this agent stands.
	const float AgentYaw = (Agent->GetActorLocation() - Target->GetActorLocation()).Rotation().Yaw;
	int32 Best = INDEX_NONE;
	float BestScore = -TNumericLimits<float>::Max();
	for (int32 i = 0; i < NumStrike; ++i)
	{
		if (!Board.StrikeValid[i]) { continue; }
		float MinGap = 180.f;
		bool bTaken = false;
		for (const FSkirmishEngager& E : Board.Engagers)
		{
			if (E.Agent.Get() == Agent) { continue; }
			bTaken |= E.Position == i;
			MinGap = FMath::Min(MinGap, FMath::Abs(FMath::FindDeltaAngleDegrees(PosYaw(i), PosYaw(E.Position))));
		}
		if (bTaken || MinGap < Step * 1.5f) { continue; }  // never next to another engager
		const float Score = MinGap - 0.5f * FMath::Abs(FMath::FindDeltaAngleDegrees(AgentYaw, PosYaw(i)));
		if (Score > BestScore) { BestScore = Score; Best = i; }
	}
	if (Best == INDEX_NONE)
	{
		if (Mine) { Board.Engagers.RemoveAll([&](const FSkirmishEngager& E) { return E.Agent.Get() == Agent; }); }
		Stats.SkirmishEngageDenials++;
		return false;
	}
	if (!Mine)
	{
		Mine = &Board.Engagers.AddDefaulted_GetRef();
		Mine->Agent = Agent;
		Stats.SkirmishEngageGrants++;
		// An engager leaves the circling pack: re-spread the rest.
		Board.bOrbitDirty |= Board.Orbiters.RemoveAll([&](const FSkirmishOrbiter& O) { return O.Agent.Get() == Agent; }) > 0;
	}
	Mine->Position = Best;
	Mine->RenewTime = Now;
	OutStrikeLocation = Board.StrikeLocations[Best];
	return true;
}

void UAshenCombatDirectorSubsystem::ReleaseEngage(AActor* Agent, AActor* Target)
{
	if (FSkirmishBoard* Board = (Agent && Target) ? SkirmishBoards.Find(TObjectKey<AActor>(Target)) : nullptr)
	{
		Board->Engagers.RemoveAll([&](const FSkirmishEngager& E) { return E.Agent.Get() == Agent; });
	}
}

int32 UAshenCombatDirectorSubsystem::GetEngagerCount(AActor* Target) const
{
	const FSkirmishBoard* Board = Target ? SkirmishBoards.Find(TObjectKey<AActor>(Target)) : nullptr;
	if (!Board)
	{
		return 0;
	}
	const double Now = GetDirectorTimeSec();
	int32 Count = 0;
	for (const FSkirmishEngager& E : Board->Engagers)
	{
		Count += (E.Agent.IsValid() && Now - E.RenewTime <= Tuning.SkirmishLeaseSec) ? 1 : 0;
	}
	return Count;
}

void UAshenCombatDirectorSubsystem::AssignOrbitSectors(FSkirmishBoard& Board, AActor* Target, float FrontConeDeg, double Now)
{
	Board.LastOrbitAssign = Now;
	Board.bOrbitDirty = false;
	const int32 N = Board.Orbiters.Num();
	if (N == 0)
	{
		return;
	}
	// Open angles at 5 deg resolution from the nav-checked sectors.
	const int32 NumSectors = Board.SectorValid.Num();
	const float FacingYaw = Target->GetActorRotation().Yaw;
	TArray<float> Open;
	TArray<float> OpenNoFront;
	for (int32 k = 0; k < 72; ++k)
	{
		const float Yaw = k * 5.f;
		const int32 Sector = NumSectors > 0 ? FMath::RoundToInt(Yaw / (360.f / NumSectors)) % NumSectors : 0;
		if (NumSectors > 0 && !Board.SectorValid[Sector]) { continue; }
		Open.Add(Yaw);
		if (FMath::Abs(FMath::FindDeltaAngleDegrees(FacingYaw, Yaw)) > FrontConeDeg)
		{
			OpenNoFront.Add(Yaw);
		}
	}
	// Skip the target's front cone when the rest still gives every circler >= 25 deg (the engagers come from the front).
	const TArray<float>& Use = (OpenNoFront.Num() * 5.f >= N * 25.f) ? OpenNoFront : (Open.Num() > 0 ? Open : OpenNoFront);
	TArray<float> Centres;
	if (Use.Num() == 0)
	{
		for (int32 i = 0; i < N; ++i) { Centres.Add(i * 360.f / N); }
	}
	else
	{
		for (int32 i = 0; i < N; ++i)
		{
			Centres.Add(Use[FMath::Clamp(FMath::FloorToInt((i + 0.5f) * Use.Num() / N), 0, Use.Num() - 1)]);
		}
	}
	const float HalfWidth = FMath::Clamp(0.5f * FMath::Max(Use.Num(), 1) * 5.f / N, 6.f, 35.f);
	// Keep each circler's order round the target (no crossing through the middle): sort by current bearing, then pick
	// the rotation of the centre list that moves the pack least.
	const FVector TargetLoc = Target->GetActorLocation();
	TArray<int32> Order;
	TArray<float> Bearing;
	for (int32 j = 0; j < N; ++j)
	{
		Order.Add(j);
		const AActor* A = Board.Orbiters[j].Agent.Get();
		Bearing.Add(A ? FRotator::ClampAxis((A->GetActorLocation() - TargetLoc).Rotation().Yaw) : 0.f);
	}
	Order.Sort([&](int32 A, int32 B) { return Bearing[A] < Bearing[B]; });
	int32 BestRot = 0;
	float BestCost = TNumericLimits<float>::Max();
	for (int32 r = 0; r < N; ++r)
	{
		float Cost = 0.f;
		for (int32 j = 0; j < N; ++j)
		{
			Cost += FMath::Abs(FMath::FindDeltaAngleDegrees(Bearing[Order[j]], Centres[(j + r) % N]));
		}
		if (Cost < BestCost) { BestCost = Cost; BestRot = r; }
	}
	for (int32 j = 0; j < N; ++j)
	{
		const int32 Slot = (j + BestRot) % N;
		FSkirmishOrbiter& O = Board.Orbiters[Order[j]];
		O.YawDeg = Centres[Slot];
		O.HalfWidthDeg = HalfWidth;
		O.RadiusAlpha = (Slot % 2 == 0) ? 0.2f : 0.8f;  // neighbours alternate inner and outer ring
	}
}

bool UAshenCombatDirectorSubsystem::RequestOrbitSector(AActor* Agent, AActor* Target, float ProbeRadiusCm, float FrontConeDeg,
	float& OutYawDeg, float& OutHalfWidthDeg, float& OutRadiusAlpha)
{
	if (!EnsureServerAuthority(TEXT("RequestOrbitSector")) || !Agent || !Target)
	{
		return false;
	}
	const double Now = GetDirectorTimeSec();
	FSkirmishBoard& Board = FindOrCreateSkirmishBoard(Target);
	PruneSkirmishBoard(Board, Now);
	if (!FMath::IsNearlyEqual(Board.ProbeRadiusCm, ProbeRadiusCm, 5.f))
	{
		Board.ProbeRadiusCm = ProbeRadiusCm;
		Board.LastNavRefresh = -1000.0;
	}
	if (Board.StrikeRadiusCm <= 0.f)
	{
		Board.StrikeRadiusCm = 130.f;
	}
	RefreshSkirmishNav(Board, Target, Now);
	Board.Engagers.RemoveAll([&](const FSkirmishEngager& E) { return E.Agent.Get() == Agent; });
	FSkirmishOrbiter* Mine = Board.Orbiters.FindByPredicate([&](const FSkirmishOrbiter& O) { return O.Agent.Get() == Agent; });
	if (!Mine)
	{
		Mine = &Board.Orbiters.AddDefaulted_GetRef();
		Mine->Agent = Agent;
		Board.bOrbitDirty = true;
	}
	Mine->RenewTime = Now;
	if (Board.bOrbitDirty || Now - Board.LastOrbitAssign >= Tuning.SkirmishOrbitAssignSec)
	{
		AssignOrbitSectors(Board, Target, FrontConeDeg, Now);
		Mine = Board.Orbiters.FindByPredicate([&](const FSkirmishOrbiter& O) { return O.Agent.Get() == Agent; });
	}
	OutYawDeg = Mine->YawDeg;
	OutHalfWidthDeg = Mine->HalfWidthDeg;
	OutRadiusAlpha = Mine->RadiusAlpha;
	return true;
}

void UAshenCombatDirectorSubsystem::ReportSlotUnreachable(AActor* Agent, AActor* Target)
{
	FTargetRing* Ring = (Agent && Target) ? TargetRings.Find(TObjectKey<AActor>(Target)) : nullptr;
	if (!Ring)
	{
		return;
	}
	for (FRingSlot& S : Ring->Slots)
	{
		if (S.Occupant.Get() == Agent)
		{
			S.Occupant.Reset();
			S.LastRenewTime = 0.0;
			S.BlockedUntil = GetDirectorTimeSec() + Tuning.SlotUnreachableBlockSec;
			Stats.SlotRepicks++;
		}
	}
}

bool UAshenCombatDirectorSubsystem::IsSlotNavValid(AActor* Target, int32 SlotIndex) const
{
	const FTargetRing* Ring = Target ? TargetRings.Find(TObjectKey<AActor>(Target)) : nullptr;
	return Ring && Ring->Slots.IsValidIndex(SlotIndex) && Ring->Slots[SlotIndex].bNavValid;
}

UAshenCombatDirectorSubsystem::FTargetRing& UAshenCombatDirectorSubsystem::FindOrCreateRing(AActor* Target)
{
	const TObjectKey<AActor> Key(Target);
	if (FTargetRing* Existing = TargetRings.Find(Key))
	{
		return *Existing;
	}

	FTargetRing& Created = TargetRings.Add(Key);
	Created.Target = Target;
	Created.AnchorYawDeg = Target ? Target->GetActorRotation().Yaw : 0.f;
	Created.bAnchorInitialized = true;
	BuildDefaultSlotsForRing(Created);
	return Created;
}

AActor* UAshenCombatDirectorSubsystem::FindRushedBacklinerForSquad(FName SquadId, AActor* Target, double Now) const
{
	if (SquadId.IsNone())
	{
		return nullptr;
	}
	const FSquadState* Squad = Squads.Find(SquadId);
	if (!Squad)
	{
		return nullptr;
	}
	for (const FSquadEvent& Ev : Squad->Events)
	{
		if (Ev.Kind == EAshenSquadEventKind::RushedBackliner && Ev.ExpireTime > Now && Ev.TargetActor.Get() == Target && Ev.SubjectActor.IsValid())
		{
			return Ev.SubjectActor.Get();
		}
	}
	return nullptr;
}

int32 UAshenCombatDirectorSubsystem::RequestSlot(AActor* Agent, AActor* Target)
{
	if (!EnsureServerAuthority(TEXT("RequestSlot")) || !Agent || !Target)
	{
		return INDEX_NONE;
	}

	const FAgentRecord* Rec = RegisteredAgents.Find(TObjectKey<AActor>(Agent));
	if (!Rec || !Rec->Archetype.IsValid())
	{
		return INDEX_NONE;
	}

	const double Now = GetDirectorTimeSec();
	CleanupExpiredAndDead(Now);

	// Release any slot this agent held on a DIFFERENT target so one agent never occupies two rings.
	const TObjectKey<AActor> TargetKey(Target);
	for (auto& Pair : TargetRings)
	{
		if (Pair.Key != TargetKey)
		{
			for (FRingSlot& Slot : Pair.Value.Slots)
			{
				if (Slot.Occupant.Get() == Agent)
				{
					Slot.Occupant.Reset();
					Slot.LastRenewTime = 0.0;
				}
			}
		}
	}

	FTargetRing& Ring = FindOrCreateRing(Target);
	RefreshRingSlotNav(Ring, Now);
	auto IsUsable = [Now](const FRingSlot& S) { return S.bNavValid && S.BlockedUntil <= Now; };
	const EAshenSlotKind Preferred = Rec->Archetype->PreferredSlot;

	const FVector TargetLoc = Target->GetActorLocation();
	const FVector AgentLoc = Agent->GetActorLocation();

	// Frontliner peel intercept: if a friendly backliner is rushed, prefer the Front slot closest to the player->backliner line.
	AActor* RushedBackliner = (Rec->Archetype->RoleTag == AshenGameplayTags::AI_Role_Frontliner)
		? FindRushedBacklinerForSquad(Rec->SquadId, Target, Now)
		: nullptr;
	const FVector ReferencePoint = RushedBackliner ? RushedBackliner->GetActorLocation() : AgentLoc;

	// If already occupying a slot on this target, renew it — promote from Wait or allow peel intercept if a backliner is rushed.
	const bool bAllowFrontFallback = Rec->Archetype->bCanUseFrontSlotsAsFallback && Preferred == EAshenSlotKind::Flank;
	int32 ExistingIdx = INDEX_NONE;
	for (int32 i = 0; i < Ring.Slots.Num(); ++i)
	{
		if (Ring.Slots[i].Occupant.Get() == Agent)
		{
			ExistingIdx = i;
			Ring.Slots[i].LastRenewTime = Now;
			const bool bSatisfied = IsUsable(Ring.Slots[i]) && ((Ring.Slots[i].Kind == Preferred)
				|| (bAllowFrontFallback && Ring.Slots[i].Kind == EAshenSlotKind::Front));
			if (bSatisfied && !RushedBackliner)
			{
				return i;
			}
			break;
		}
	}

	auto PickBestFreeInKind = [&](EAshenSlotKind WantedKind) -> int32
	{
		int32 BestIdx = INDEX_NONE;
		float BestDistSq = TNumericLimits<float>::Max();
		for (int32 i = 0; i < Ring.Slots.Num(); ++i)
		{
			const FRingSlot& S = Ring.Slots[i];
			if (S.Kind != WantedKind || S.Occupant.IsValid() || !IsUsable(S))
			{
				continue;
			}
			const FVector SlotLoc = S.bHasNavLocation ? S.NavLocation : GetRawSlotLocation(Ring, S, TargetLoc);
			const float DistSq = FVector::DistSquared2D(ReferencePoint, SlotLoc);
			if (DistSq < BestDistSq)
			{
				BestDistSq = DistSq;
				BestIdx = i;
			}
		}
		return BestIdx;
	};

	int32 ChosenIdx = PickBestFreeInKind(Preferred);
	// Promote Wait-ring melee pack swarmers into open Front slots BEFORE keeping a Wait slot (prevents 6/8 goblins idling on Wait).
	if (ChosenIdx == INDEX_NONE && bAllowFrontFallback)
	{
		ChosenIdx = PickBestFreeInKind(EAshenSlotKind::Front);
	}
	const bool bExistingUsable = ExistingIdx != INDEX_NONE && IsUsable(Ring.Slots[ExistingIdx]);
	if (ChosenIdx == INDEX_NONE && bExistingUsable)
	{
		// Keep existing Wait slot rather than thrashing
		return ExistingIdx;
	}
	if (ChosenIdx == INDEX_NONE)
	{
		ChosenIdx = PickBestFreeInKind(EAshenSlotKind::Wait);
	}
	if (ChosenIdx == INDEX_NONE)
	{
		// Overflow only when every Wait slot is taken; free Wait slots that failed the nav check mean the floor around the
		// target is full (corridor, doorway): no slot, the agent circles on its own (an overflow slot would land in the wall too).
		const bool bFreeButBlockedWait = Ring.Slots.ContainsByPredicate([&IsUsable](const FRingSlot& S)
			{ return S.Kind == EAshenSlotKind::Wait && !S.Occupant.IsValid() && !IsUsable(S); });
		if (bFreeButBlockedWait)
		{
			if (ExistingIdx != INDEX_NONE)
			{
				Ring.Slots[ExistingIdx].Occupant.Reset();
				Ring.Slots[ExistingIdx].LastRenewTime = 0.0;
				Stats.SlotRepicks++;
			}
			return INDEX_NONE;
		}
		ChosenIdx = AppendOverflowWaitSlot(Ring);
	}

	if (ExistingIdx != INDEX_NONE && ExistingIdx != ChosenIdx)
	{
		Ring.Slots[ExistingIdx].Occupant.Reset();
		Ring.Slots[ExistingIdx].LastRenewTime = 0.0;
		Stats.SlotRepicks += IsUsable(Ring.Slots[ExistingIdx]) ? 0 : 1;
	}

	Ring.Slots[ChosenIdx].Occupant = Agent;
	Ring.Slots[ChosenIdx].LastRenewTime = Now;
	return ChosenIdx;
}

bool UAshenCombatDirectorSubsystem::GetSlotWorldLocation(AActor* Target, int32 SlotIndex, FVector& OutWorldLocation, EAshenSlotKind* OutKind) const
{
	if (!Target)
	{
		return false;
	}
	const FTargetRing* Ring = TargetRings.Find(TObjectKey<AActor>(Target));
	if (!Ring || !Ring->Slots.IsValidIndex(SlotIndex))
	{
		return false;
	}

	const FRingSlot& S = Ring->Slots[SlotIndex];
	OutWorldLocation = GetRawSlotLocation(*Ring, S, Target->GetActorLocation());
	if (S.bHasNavLocation)
	{
		// Live projection (the ring follows a moving target between nav refreshes), falling back to the last validated point.
		UWorld* World = GetWorld();
		UNavigationSystemV1* NavSys = World ? FNavigationSystem::GetCurrent<UNavigationSystemV1>(World) : nullptr;
		FNavLocation Proj;
		OutWorldLocation = (NavSys && NavSys->ProjectPointToNavigation(OutWorldLocation, Proj, FVector(100.f, 100.f, 250.f))) ? Proj.Location : S.NavLocation;
	}
	if (OutKind)
	{
		*OutKind = S.Kind;
	}
	return true;
}

void UAshenCombatDirectorSubsystem::ReleaseSlot(AActor* Agent, AActor* Target)
{
	if (!Agent || !Target)
	{
		return;
	}
	if (FTargetRing* Ring = TargetRings.Find(TObjectKey<AActor>(Target)))
	{
		for (FRingSlot& S : Ring->Slots)
		{
			if (S.Occupant.Get() == Agent)
			{
				S.Occupant.Reset();
				S.LastRenewTime = 0.0;
			}
		}
	}
}

bool UAshenCombatDirectorSubsystem::CanAcceptKindForTarget(const FTargetRing& Ring, EAshenTokenKind Kind) const
{
	const int32 Total = Ring.InUse[0] + Ring.InUse[1] + Ring.InUse[2];
	if (Total >= Tuning.MaxConcurrentAttackers_K)
	{
		return false;
	}
	if (Kind == EAshenTokenKind::Heavy && Ring.InUse[TokenKindIndex(Kind)] >= FMath::Min(Tuning.MaxConcurrentHeavy_H, Tuning.MaxConcurrentAttackers_K))
	{
		return false;
	}
	if (Kind == EAshenTokenKind::Special && Ring.InUse[TokenKindIndex(Kind)] >= FMath::Min(Tuning.MaxConcurrentSpecial_S, Tuning.MaxConcurrentAttackers_K))
	{
		return false;
	}
	return true;
}

bool UAshenCombatDirectorSubsystem::CanAcceptKindForSquad(const FSquadState& Squad, EAshenTokenKind Kind) const
{
	const int32 Total = Squad.InUse[0] + Squad.InUse[1] + Squad.InUse[2];
	if (Squad.Config.Policy == EAshenTokenPolicy::SquadBudget)
	{
		if (Total >= Squad.Config.MaxConcurrentAttackers)
		{
			return false;
		}
		if (Kind == EAshenTokenKind::Heavy && Squad.InUse[TokenKindIndex(Kind)] >= Squad.Config.MaxConcurrentHeavy)
		{
			return false;
		}
		if (Kind == EAshenTokenKind::Special && Squad.InUse[TokenKindIndex(Kind)] >= Squad.Config.MaxConcurrentSpecial)
		{
			return false;
		}
		return true;
	}

	// Optional co-op shared encounter budget on PerTargetPool squads (DECISIONS.md: solo K=2, 2+ players K=3).
	// Count ONLY TargetRings actively engaged by THIS squad (via an active lease or occupied ring slot),
	// so another squad fighting Player 2 elsewhere in the world never inflates a solo pack's cap (S3).
	if (Squad.Config.SharedEncounterCapSolo > 0)
	{
		int32 ActiveTargets = 0;
		for (const auto& Pair : TargetRings)
		{
			if (!Pair.Value.Target.IsValid())
			{
				continue;
			}
			bool bEngagedByThisSquad = false;
			for (const FTokenLease& Lease : ActiveLeases)
			{
				if (Lease.SquadId == Squad.SquadId && Lease.TargetKey == Pair.Key)
				{
					bEngagedByThisSquad = true;
					break;
				}
			}
			if (!bEngagedByThisSquad)
			{
				for (const FRingSlot& Slot : Pair.Value.Slots)
				{
					if (const AActor* Occ = Slot.Occupant.Get())
					{
						if (const FAgentRecord* OccRec = RegisteredAgents.Find(TObjectKey<AActor>(Occ)))
						{
							if (OccRec->SquadId == Squad.SquadId)
							{
								bEngagedByThisSquad = true;
								break;
							}
						}
					}
				}
			}
			if (bEngagedByThisSquad)
			{
				ActiveTargets++;
			}
		}
		const int32 SharedCap = (ActiveTargets >= 2 && Squad.Config.SharedEncounterCapCoop > 0)
			? Squad.Config.SharedEncounterCapCoop
			: Squad.Config.SharedEncounterCapSolo;
		if (Total >= SharedCap)
		{
			return false;
		}
	}
	return true;
}

bool UAshenCombatDirectorSubsystem::HasPriorityEventForAgent(const FAgentRecord& Record, AActor* Target, double Now) const
{
	if (Record.SquadId.IsNone() || !Record.Archetype.IsValid())
	{
		return false;
	}
	const FSquadState* Squad = Squads.Find(Record.SquadId);
	if (!Squad)
	{
		return false;
	}
	for (const FSquadEvent& Ev : Squad->Events)
	{
		if (Ev.ExpireTime <= Now || Ev.TargetActor.Get() != Target)
		{
			continue;
		}
		if (Ev.Kind == EAshenSquadEventKind::RushedBackliner && Record.Archetype->RoleTag == AshenGameplayTags::AI_Role_Frontliner)
		{
			return true;
		}
		if (Ev.Kind == EAshenSquadEventKind::TargetOpened && Record.Archetype->RoleTag == AshenGameplayTags::AI_Role_Skirmisher)
		{
			return true;
		}
	}
	return false;
}

void UAshenCombatDirectorSubsystem::RecordDenial(EAshenTokenDenial Reason, EAshenTokenDenial& OutDenial)
{
	OutDenial = Reason;
	Stats.TotalDenials++;
	const int32 Idx = static_cast<int32>(Reason);
	if (Idx >= 0 && Idx < UE_ARRAY_COUNT(Stats.DenialsByReason))
	{
		Stats.DenialsByReason[Idx]++;
	}
}

uint32 UAshenCombatDirectorSubsystem::RequestToken(AActor* Agent, AActor* Target, EAshenTokenKind Kind, bool bHasOffScreenTell, EAshenTokenDenial& OutDenial)
{
	OutDenial = EAshenTokenDenial::None;
	if (!EnsureServerAuthority(TEXT("RequestToken")))
	{
		RecordDenial(EAshenTokenDenial::NotAuthority, OutDenial);
		return 0;
	}
	if (!Agent || !Target)
	{
		RecordDenial(EAshenTokenDenial::Unregistered, OutDenial);
		return 0;
	}

	const double Now = GetDirectorTimeSec();
	CleanupExpiredAndDead(Now);

	FAgentRecord* Rec = RegisteredAgents.Find(TObjectKey<AActor>(Agent));
	if (!Rec || !Rec->Archetype.IsValid())
	{
		RecordDenial(EAshenTokenDenial::Unregistered, OutDenial);
		return 0;
	}

	for (const FTokenLease& Lease : ActiveLeases)
	{
		if (Lease.Agent.Get() == Agent)
		{
			RecordDenial(EAshenTokenDenial::AlreadyHolding, OutDenial);
			return 0;
		}
	}

	// Off-screen 1P readability tax: outside target's view cone requires explicit audio tell + extra windup.
	const FVector ToAgent2D = (Agent->GetActorLocation() - Target->GetActorLocation()).GetSafeNormal2D();
	const FVector TargetFwd2D = Target->GetActorForwardVector().GetSafeNormal2D();
	if (!ToAgent2D.IsNearlyZero() && !TargetFwd2D.IsNearlyZero())
	{
		const float CosAngle = FVector::DotProduct(TargetFwd2D, ToAgent2D);
		const float MinCos = FMath::Cos(FMath::DegreesToRadians(Tuning.ViewHalfAngleDeg));
		if (CosAngle < MinCos && !bHasOffScreenTell)
		{
			RecordDenial(EAshenTokenDenial::OffScreenNoTell, OutDenial);
			return 0;
		}
	}

	const TObjectKey<AActor> TargetKey(Target);
	FTargetRing& Ring = FindOrCreateRing(Target);

	// Reset stale queue position if this agent stopped requesting longer than WaiterActiveWindowSec (e.g. retreated).
	if (Rec->WaitingSinceTime >= 0.0 && Rec->LastRequestTime >= 0.0
		&& (Now - Rec->LastRequestTime) > static_cast<double>(Tuning.WaiterActiveWindowSec))
	{
		Rec->WaitingSinceTime = -1.0;
	}

	auto MarkWaiting = [&]()
	{
		if (Rec->WaitingSinceTime < 0.0 || Rec->WaitingTargetKey != TargetKey)
		{
			Rec->WaitingSinceTime = Now;
			Rec->WaitingTargetKey = TargetKey;
		}
		Rec->LastRequestTime = Now;
		Rec->WaitingKind = Kind;
	};

	// Minimum attack-start spacing per target (always enforced).
	const double GapSinceLast = Now - Ring.LastAttackStartTime;
	if (GapSinceLast + KINDA_SMALL_NUMBER < static_cast<double>(Tuning.MinAttackStartGapSec))
	{
		MarkWaiting();
		RecordDenial(EAshenTokenDenial::StartGap, OutDenial);
		return 0;
	}

	// Per-target pool capacity check (K, H, S).
	if (!CanAcceptKindForTarget(Ring, Kind))
	{
		MarkWaiting();
		RecordDenial(EAshenTokenDenial::PoolEmpty, OutDenial);
		return 0;
	}

	// Optional squad budget check (Rival Squad sequencing).
	FSquadState* Squad = (!Rec->SquadId.IsNone()) ? Squads.Find(Rec->SquadId) : nullptr;
	if (Squad && !CanAcceptKindForSquad(*Squad, Kind))
	{
		MarkWaiting();
		RecordDenial(EAshenTokenDenial::PoolEmpty, OutDenial);
		return 0;
	}

	// Priority + active-waiter fairness: never bypasses K; only yields to an active waiter who requested within WaiterActiveWindowSec.
	const bool bSelfHasPriority = HasPriorityEventForAgent(*Rec, Target, Now);
	const double SelfWaitSec = (Rec->WaitingSinceTime >= 0.0 && Rec->WaitingTargetKey == TargetKey) ? (Now - Rec->WaitingSinceTime) : 0.0;
	for (const auto& Pair : RegisteredAgents)
	{
		const FAgentRecord& Other = Pair.Value;
		AActor* OtherActor = Other.Agent.Get();
		if (!OtherActor || OtherActor == Agent)
		{
			continue;
		}
		if (Other.WaitingSinceTime < 0.0 || Other.WaitingTargetKey != TargetKey)
		{
			continue;
		}
		if ((Now - Other.LastRequestTime) > static_cast<double>(Tuning.WaiterActiveWindowSec))
		{
			continue;
		}
		if (!CanAcceptKindForTarget(Ring, Other.WaitingKind))
		{
			continue;
		}
		if (const FSquadState* OtherSquad = (!Other.SquadId.IsNone()) ? Squads.Find(Other.SquadId) : nullptr)
		{
			if (!CanAcceptKindForSquad(*OtherSquad, Other.WaitingKind))
			{
				continue;
			}
		}

		const bool bOtherHasPriority = HasPriorityEventForAgent(Other, Target, Now);
		const double OtherWaitSec = Now - Other.WaitingSinceTime;
		// Strict lexicographic total order (prevents mutual yield livelock):
		// 1. Priority tier strictly beats non-priority (priority agents NEVER yield to non-priority agents on wait time).
		// 2. Within the same priority tier, yield only when Other has waited strictly longer by FairnessLeadSec.
		const bool bShouldYield = (bOtherHasPriority != bSelfHasPriority)
			? bOtherHasPriority
			: (OtherWaitSec > SelfWaitSec + static_cast<double>(Tuning.FairnessLeadSec));
		if (bShouldYield)
		{
			MarkWaiting();
			RecordDenial(EAshenTokenDenial::YieldedToPriority, OutDenial);
			return 0;
		}
	}

	// Grant token lease.
	const uint32 Handle = NextLeaseHandle++;
	if (NextLeaseHandle == 0)
	{
		NextLeaseHandle = 1;
	}

	FTokenLease Lease;
	Lease.Handle = Handle;
	Lease.Agent = Agent;
	Lease.Target = Target;
	Lease.TargetKey = TargetKey;
	Lease.SquadId = Rec->SquadId;
	Lease.Kind = Kind;
	Lease.GrantTime = Now;
	Lease.ExpireTime = Now + static_cast<double>(FMath::Min(Tuning.MaxTokenLeaseSec, 3.0f));
	ActiveLeases.Add(Lease);

	const int32 KIdx = TokenKindIndex(Kind);
	Ring.InUse[KIdx]++;
	if (Squad)
	{
		Squad->InUse[KIdx]++;
	}

	if (Ring.LastAttackStartTime >= 0.0)
	{
		Stats.MinObservedStartGapSec = FMath::Min(Stats.MinObservedStartGapSec, Now - Ring.LastAttackStartTime);
	}
	Ring.LastAttackStartTime = Now;

	Rec->WaitingSinceTime = -1.0;
	Rec->LastRequestTime = Now;

	Stats.TotalGrants++;
	const int32 TargetTotal = Ring.InUse[0] + Ring.InUse[1] + Ring.InUse[2];
	int32& PeakTotal = Stats.PeakConcurrentByTarget.FindOrAdd(TargetKey);
	PeakTotal = FMath::Max(PeakTotal, TargetTotal);
	int32& PeakHeavy = Stats.PeakHeavyByTarget.FindOrAdd(TargetKey);
	PeakHeavy = FMath::Max(PeakHeavy, Ring.InUse[TokenKindIndex(EAshenTokenKind::Heavy)]);
	int32& PeakSpecial = Stats.PeakSpecialByTarget.FindOrAdd(TargetKey);
	PeakSpecial = FMath::Max(PeakSpecial, Ring.InUse[TokenKindIndex(EAshenTokenKind::Special)]);
	Stats.PeakTotalAcrossAllTargets = FMath::Max(Stats.PeakTotalAcrossAllTargets, ActiveLeases.Num());

	return Handle;
}

bool UAshenCombatDirectorSubsystem::ReleaseToken(uint32 LeaseHandle)
{
	if (LeaseHandle == 0)
	{
		return false;
	}
	for (int32 i = 0; i < ActiveLeases.Num(); ++i)
	{
		if (ActiveLeases[i].Handle == LeaseHandle)
		{
			ReleaseLeaseInternal(i, false);
			return true;
		}
	}
	return false;
}

void UAshenCombatDirectorSubsystem::ReleaseLeaseInternal(int32 LeaseIndex, bool bExpired)
{
	if (!ActiveLeases.IsValidIndex(LeaseIndex))
	{
		return;
	}
	const FTokenLease Lease = ActiveLeases[LeaseIndex];
	ActiveLeases.RemoveAtSwap(LeaseIndex);

	const int32 KIdx = TokenKindIndex(Lease.Kind);
	if (FTargetRing* Ring = TargetRings.Find(Lease.TargetKey))
	{
		Ring->InUse[KIdx] = FMath::Max(0, Ring->InUse[KIdx] - 1);
	}
	if (!Lease.SquadId.IsNone())
	{
		if (FSquadState* Squad = Squads.Find(Lease.SquadId))
		{
			Squad->InUse[KIdx] = FMath::Max(0, Squad->InUse[KIdx] - 1);
		}
	}
	if (bExpired)
	{
		Stats.ExpiredTokenLeases++;
		UE_LOG(LogAshenCombat, Verbose, TEXT("UAshenCombatDirectorSubsystem: auto-expired stale token lease %u for agent '%s'."),
			Lease.Handle, *GetNameSafe(Lease.Agent.Get()));
	}
}

void UAshenCombatDirectorSubsystem::CleanupExpiredAndDead(double Now)
{
	for (int32 i = ActiveLeases.Num() - 1; i >= 0; --i)
	{
		const FTokenLease& Lease = ActiveLeases[i];
		const bool bDead = !Lease.Agent.IsValid() || !Lease.Target.IsValid();
		const bool bExpired = Now >= Lease.ExpireTime;
		if (bDead || bExpired)
		{
			ReleaseLeaseInternal(i, bExpired && !bDead);
		}
	}

	for (auto It = RegisteredAgents.CreateIterator(); It; ++It)
	{
		if (!It.Value().Agent.IsValid() || !It.Value().Archetype.IsValid())
		{
			It.RemoveCurrent();
		}
	}

	const double SlotTimeout = static_cast<double>(FMath::Min(Tuning.SlotLeaseTimeoutSec, 3.0f));
	for (auto It = TargetRings.CreateIterator(); It; ++It)
	{
		if (!It.Value().Target.IsValid())
		{
			It.RemoveCurrent();
			continue;
		}
		for (FRingSlot& Slot : It.Value().Slots)
		{
			if (!Slot.Occupant.IsValid())
			{
				Slot.Occupant.Reset();
				Slot.LastRenewTime = 0.0;
			}
			else if ((Now - Slot.LastRenewTime) > SlotTimeout)
			{
				Slot.Occupant.Reset();
				Slot.LastRenewTime = 0.0;
				Stats.ExpiredSlotLeases++;
			}
		}
	}

	for (auto It = SkirmishBoards.CreateIterator(); It; ++It)
	{
		if (!It.Key().ResolveObjectPtr())
		{
			It.RemoveCurrent();
		}
	}

	for (auto& Pair : Squads)
	{
		Pair.Value.Events.RemoveAll([Now](const FSquadEvent& Ev)
		{
			return Now >= Ev.ExpireTime || !Ev.TargetActor.IsValid();
		});
	}
}

void UAshenCombatDirectorSubsystem::Tick(float DeltaTime)
{
	if (bDisabledOnClient || !GetWorld() || GetWorld()->GetNetMode() == NM_Client)
	{
		return;
	}

	const double Now = GetDirectorTimeSec();
	CleanupExpiredAndDead(Now);

	// Advance Regrouping packs -> Regrouped once their brief fallback/rally timer finishes.
	for (auto& Pair : Squads)
	{
		FSquadState& Squad = Pair.Value;
		if (Squad.MoraleState == EAshenSquadMoraleState::Regrouping && Now >= Squad.RegroupEndTime)
		{
			Squad.MoraleState = EAshenSquadMoraleState::Regrouped;
		}
	}

	// Smoothly slew each target ring's anchor yaw (deadband + max deg/s) so head turns don't spin the whole pack.
	const float MaxStep = Tuning.AnchorFollowMaxDegPerSec * FMath::Max(0.f, DeltaTime);
	for (auto& Pair : TargetRings)
	{
		FTargetRing& Ring = Pair.Value;
		AActor* Target = Ring.Target.Get();
		if (!Target)
		{
			continue;
		}
		const float TargetYaw = Target->GetActorRotation().Yaw;
		if (!Ring.bAnchorInitialized)
		{
			Ring.AnchorYawDeg = TargetYaw;
			Ring.bAnchorInitialized = true;
			continue;
		}
		const float DeltaYaw = SafeNormalizeYawDelta(TargetYaw, Ring.AnchorYawDeg);
		if (FMath::Abs(DeltaYaw) > Tuning.AnchorDeadbandDeg)
		{
			const float Excess = FMath::Abs(DeltaYaw) - Tuning.AnchorDeadbandDeg;
			const float Step = FMath::Min(Excess, MaxStep) * FMath::Sign(DeltaYaw);
			Ring.AnchorYawDeg = FRotator::NormalizeAxis(Ring.AnchorYawDeg + Step);
		}
	}
}

int32 UAshenCombatDirectorSubsystem::GetActiveTokenCountForTarget(AActor* Target) const
{
	const FTargetRing* Ring = Target ? TargetRings.Find(TObjectKey<AActor>(Target)) : nullptr;
	return Ring ? (Ring->InUse[0] + Ring->InUse[1] + Ring->InUse[2]) : 0;
}

int32 UAshenCombatDirectorSubsystem::GetActiveTokenCountForTargetByKind(AActor* Target, EAshenTokenKind Kind) const
{
	const FTargetRing* Ring = Target ? TargetRings.Find(TObjectKey<AActor>(Target)) : nullptr;
	return Ring ? Ring->InUse[TokenKindIndex(Kind)] : 0;
}

int32 UAshenCombatDirectorSubsystem::GetActiveTokenCountForSquad(FName SquadId) const
{
	const FSquadState* Squad = Squads.Find(SquadId);
	return Squad ? (Squad->InUse[0] + Squad->InUse[1] + Squad->InUse[2]) : 0;
}

double UAshenCombatDirectorSubsystem::GetOldestActiveLeaseAgeSec() const
{
	const double Now = GetDirectorTimeSec();
	double MaxAge = 0.0;
	for (const FTokenLease& Lease : ActiveLeases)
	{
		MaxAge = FMath::Max(MaxAge, Now - Lease.GrantTime);
	}
	return MaxAge;
}

int32 UAshenCombatDirectorSubsystem::GetSlotOccupantCount(AActor* Target) const
{
	const FTargetRing* Ring = Target ? TargetRings.Find(TObjectKey<AActor>(Target)) : nullptr;
	if (!Ring)
	{
		return 0;
	}
	int32 Count = 0;
	for (const FRingSlot& S : Ring->Slots)
	{
		if (S.Occupant.IsValid())
		{
			Count++;
		}
	}
	return Count;
}

bool UAshenCombatDirectorSubsystem::HasDuplicateSlotOccupants(AActor* Target) const
{
	const FTargetRing* Ring = Target ? TargetRings.Find(TObjectKey<AActor>(Target)) : nullptr;
	if (!Ring)
	{
		return false;
	}
	TSet<const AActor*> Seen;
	for (const FRingSlot& S : Ring->Slots)
	{
		if (const AActor* Occ = S.Occupant.Get())
		{
			if (Seen.Contains(Occ))
			{
				return true;
			}
			Seen.Add(Occ);
		}
	}
	return false;
}

void UAshenCombatDirectorSubsystem::ResetStats()
{
	Stats = FAshenDirectorStats{};
}
