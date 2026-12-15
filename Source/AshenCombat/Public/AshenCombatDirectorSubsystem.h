// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "Subsystems/WorldSubsystem.h"
#include "AshenEnemyArchetype.h"
#include "AshenCombatDirectorSubsystem.generated.h"

/** How a squad governs attack tokens inside UAshenCombatDirectorSubsystem. */
UENUM(BlueprintType)
enum class EAshenTokenPolicy : uint8
{
	/** Strict per-target cap (goblin packs: K/H/S per player). */
	PerTargetPool UMETA(DisplayName = "Per-Target Pool"),
	/** Squad-owned role budget that sequences elite attacks cleanly, still bounded by per-target caps. */
	SquadBudget   UMETA(DisplayName = "Squad Budget")
};

/** Exact reason a token request was denied (for telemetry and fail-closed tests). */
UENUM(BlueprintType)
enum class EAshenTokenDenial : uint8
{
	None              UMETA(DisplayName = "None"),
	PoolEmpty         UMETA(DisplayName = "Pool Empty"),
	StartGap          UMETA(DisplayName = "Start Gap"),
	OffScreenNoTell   UMETA(DisplayName = "Off-Screen Without Tell"),
	NotAuthority      UMETA(DisplayName = "Not Authority"),
	Unregistered      UMETA(DisplayName = "Unregistered"),
	AlreadyHolding    UMETA(DisplayName = "Already Holding"),
	YieldedToPriority UMETA(DisplayName = "Yielded To Priority")
};

/** Lightweight expiring server-only squad synergy event (never bypasses K). */
UENUM(BlueprintType)
enum class EAshenSquadEventKind : uint8
{
	RushedBackliner UMETA(DisplayName = "Rushed Backliner (Peel)"),
	TargetOpened    UMETA(DisplayName = "Target Opened (Follow-up)"),
	GapCloser       UMETA(DisplayName = "Gap Closer Charge"),
	AllyFell        UMETA(DisplayName = "Squadmate Fell"),
	LastSurvivor    UMETA(DisplayName = "Last Survivor (Panic)")
};

/** DataTable row for /Game/Data/AI/DT_AshenSquadBarks (server multicasts only the RowName; clients resolve localized FText). */
USTRUCT(BlueprintType)
struct ASHENCOMBAT_API FAshenSquadBarkRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bark")
	EAshenSquadEventKind EventKind = EAshenSquadEventKind::RushedBackliner;

	/** Optional role filter (AI.Role.Frontliner / Skirmisher / Ranged). Invalid tag matches any role. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bark")
	FGameplayTag SpeakerRoleTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bark")
	FText SubtitleText;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bark", meta = (ClampMin = "0.8", ClampMax = "6.0"))
	float DisplayDurationSec = 2.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bark", meta = (ClampMin = "0.5", ClampMax = "15.0"))
	float SquadCooldownSec = 3.2f;
};

/**
 * Director tuning parameters.
 * NOTE: K, H, S, gap, lease, and view-cone defaults are PLACEHOLDERS awaiting Hayden's PIE sign-off.
 */
USTRUCT(BlueprintType)
struct ASHENCOMBAT_API FAshenDirectorTuning
{
	GENERATED_BODY()

	/** PLACEHOLDER FOR HAYDEN (K): Max total simultaneous attackers per target (Light + Heavy + Special). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tokens|Placeholders", meta = (ClampMin = "1"))
	int32 MaxConcurrentAttackers_K = 2;

	/** PLACEHOLDER FOR HAYDEN (H): Max simultaneous Heavy attackers per target (always clamped <= K). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tokens|Placeholders", meta = (ClampMin = "0"))
	int32 MaxConcurrentHeavy_H = 1;

	/** PLACEHOLDER FOR HAYDEN (S): Max simultaneous Special attackers per target (always clamped <= K). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tokens|Placeholders", meta = (ClampMin = "0"))
	int32 MaxConcurrentSpecial_S = 1;

	/** Minimum time (seconds) between two attack starts on the same target. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tokens|Placeholders", meta = (ClampMin = "0.0"))
	float MinAttackStartGapSec = 0.35f;

	/** Maximum token hold duration (Windup -> Active) before forced expiry (clamped <= 3.0 s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tokens|Placeholders", meta = (ClampMin = "0.2", ClampMax = "3.0"))
	float MaxTokenLeaseSec = 3.0f;

	/** Maximum slot reservation age without renewal before forced reclaim (clamped <= 3.0 s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slots|Placeholders", meta = (ClampMin = "0.2", ClampMax = "3.0"))
	float SlotLeaseTimeoutSec = 3.0f;

	/** Half-angle of first-person target view cone (degrees); outside requires an off-screen tell. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Readability|Placeholders", meta = (ClampMin = "15.0", ClampMax = "90.0"))
	float ViewHalfAngleDeg = 45.f;

	/** Extra windup required when starting an attack outside the target's view cone (seconds). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Readability|Placeholders", meta = (ClampMin = "0.0"))
	float OffScreenExtraWindupSec = 0.15f;

	/** Ring anchor yaw slew limit (deg/s) so head turns do not spin the whole pack or cancel flanking. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slots|Placeholders", meta = (ClampMin = "10.0"))
	float AnchorFollowMaxDegPerSec = 45.f;

	/** Ring anchor yaw deadband (degrees) before the ring begins following target rotation. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slots|Placeholders", meta = (ClampMin = "0.0"))
	float AnchorDeadbandDeg = 35.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slots")
	int32 FrontSlotCount = 3;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slots")
	int32 FlankSlotCount = 2;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slots")
	int32 RangedSlotCount = 3;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slots")
	int32 WaitSlotCount = 8;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slots")
	float FrontRadiusCm = 175.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slots")
	float FlankRadiusCm = 225.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slots")
	float RangedRadiusCm = 900.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slots")
	float WaitRadiusCm = 380.f;

	/** Active-waiter recency window (seconds) for oldest-waiter priority (prevents idle deadlock). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fairness")
	float WaiterActiveWindowSec = 0.25f;

	/** Minimum wait-time lead (seconds) for an older active waiter to preempt a newer requester. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fairness")
	float FairnessLeadSec = 0.50f;

	/**
	 * Slot nav validation (only when the world has a navmesh): every SlotNavRefreshSec each ring slot is projected onto
	 * the navmesh; a slot that does not project, sits behind a wall from the target (nav raycast), or lands closer than
	 * MinSlotSpacingCm to an earlier valid slot after projection is skipped, and its occupant re-picks.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slots|Nav", meta = (ClampMin = "0.1"))
	float SlotNavRefreshSec = 0.4f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slots|Nav", meta = (ClampMin = "0.0"))
	float MinSlotSpacingCm = 80.f;

	/** A slot an agent reported unreachable (partial path) is skipped for this long. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slots|Nav", meta = (ClampMin = "0.0"))
	float SlotUnreachableBlockSec = 2.5f;

	/** Pack skirmish: close-in strike positions round each target (engagers), checked on the navmesh. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skirmish", meta = (ClampMin = "4", ClampMax = "16"))
	int32 SkirmishStrikePositions = 8;
	/** Pack skirmish: angular sectors round each target that circling agents are spread over. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skirmish", meta = (ClampMin = "8", ClampMax = "48"))
	int32 SkirmishOrbitSectors = 24;
	/** An engage / orbit claim lapses if its agent stops renewing it this long (pulled back, died, lost the target). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skirmish", meta = (ClampMin = "0.1"))
	float SkirmishLeaseSec = 0.6f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skirmish", meta = (ClampMin = "0.05"))
	float SkirmishNavRefreshSec = 0.4f;
	/** Circling agents are re-spread over the open sectors this often (and whenever one joins or leaves). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skirmish", meta = (ClampMin = "0.1"))
	float SkirmishOrbitAssignSec = 0.5f;
};

/** Squad-level morale state (server-authoritative, resolved once per pack via deterministic seeded 50/50 coin flip). */
UENUM(BlueprintType)
enum class EAshenSquadMoraleState : uint8
{
	Steady          UMETA(DisplayName = "Steady"),
	FleePermanently UMETA(DisplayName = "Flee Permanently"),
	Regrouping      UMETA(DisplayName = "Regrouping With Reinforcements"),
	Regrouped       UMETA(DisplayName = "Regrouped (Morale Locked)")
};

/** Broadcast synchronously on the server when a broken pack rolls RegroupWithReinforcements (handled by level spawner). */
DECLARE_MULTICAST_DELEGATE_FourParams(
	FAshenSquadReinforcementsRequestedEvent,
	FName /*SquadId*/,
	const FVector& /*RallyLocation*/,
	int32 /*RequestedCount*/,
	int32 /*EncounterSeed*/);

/** Broadcast synchronously on the server when a broken pack rolls FleePermanently so dungeon builders can route survivors to another room or exit. */
DECLARE_MULTICAST_DELEGATE_TwoParams(
	FAshenSquadFleeStartedEvent,
	FName /*SquadId*/,
	const FVector& /*ThreatLocation*/);

/** Squad configuration (Goblin Pack vs Rival Climber Squad). */
USTRUCT(BlueprintType)
struct ASHENCOMBAT_API FAshenSquadConfig
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squad")
	EAshenTokenPolicy Policy = EAshenTokenPolicy::PerTargetPool;

	/** Squad-wide concurrent attacker cap (used when Policy == SquadBudget). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squad", meta = (ClampMin = "1"))
	int32 MaxConcurrentAttackers = 2;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squad", meta = (ClampMin = "0"))
	int32 MaxConcurrentHeavy = 1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squad", meta = (ClampMin = "0"))
	int32 MaxConcurrentSpecial = 1;

	/** Optional co-op shared encounter budget (DECISIONS.md: solo K=2, 2+ players K=3; 0 = disabled). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squad", meta = (ClampMin = "0"))
	int32 SharedEncounterCapSolo = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squad", meta = (ClampMin = "0"))
	int32 SharedEncounterCapCoop = 0;

	/** Deterministic encounter seed driving the 50/50 morale break coin flip (server-only). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squad")
	int32 EncounterSeed = 1337;
};

/** Snapshot telemetry emitted by UAshenCombatDirectorSubsystem for soak tests and debugging. */
struct ASHENCOMBAT_API FAshenDirectorStats
{
	int32 TotalGrants = 0;
	int32 TotalDenials = 0;
	int32 DenialsByReason[8] = { 0 };
	int32 ExpiredTokenLeases = 0;
	int32 ExpiredSlotLeases = 0;
	int32 PeakTotalAcrossAllTargets = 0;
	/** Slot nav checks that rejected a slot (no navmesh under it, wall from the target, or collapsed onto another slot). */
	int32 SlotsNavRejected = 0;
	/** Agents moved off a slot that became invalid or that they reported unreachable. */
	int32 SlotRepicks = 0;
	/** Pack skirmish: engage claims granted, and refused because the cap or every free strike position was taken. */
	int32 SkirmishEngageGrants = 0;
	int32 SkirmishEngageDenials = 0;
	double MinObservedStartGapSec = TNumericLimits<double>::Max();
	TMap<TObjectKey<AActor>, int32> PeakConcurrentByTarget;
	TMap<TObjectKey<AActor>, int32> PeakHeavyByTarget;
	TMap<TObjectKey<AActor>, int32> PeakSpecialByTarget;
};

/**
 * Server-only, co-op-ready Combat Director subsystem, driven by the ST_Ashen_HumanoidCombat StateTree nodes
 * (AshenEnemyStateTree.h) running on AAshenAIController.
 * Coordinates per-target spatial rings (Front/Flank/Ranged/Wait), Light/Heavy/Special token pools capped under K,
 * minimum attack-start spacing, off-screen readability tax, oldest-waiter fairness, and automatic lease expiry.
 */
UCLASS()
class ASHENCOMBAT_API UAshenCombatDirectorSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	void SetTuning(const FAshenDirectorTuning& InTuning);
	const FAshenDirectorTuning& GetTuning() const { return Tuning; }

	/** Registers or updates a squad policy (Goblin Pack vs Rival Squad). */
	bool RegisterSquad(FName SquadId, const FAshenSquadConfig& Config);
	/** Clears transient morale, roar, bark, active leases/slots, and peak counters when an arena/room squad is respawned. */
	void ResetSquad(FName SquadId);
	bool GetSquadConfig(FName SquadId, FAshenSquadConfig& OutConfig) const;
	bool IsSquadRegistered(FName SquadId) const { return Squads.Contains(SquadId); }
	bool IsAgentRegistered(const AActor* Agent) const;

	// --- Feral pack roar & seeded 50/50 morale break (A3 Branch 3) ---
	bool TryClaimInitialDetectRoar(FName SquadId);
	void NotifySquadMeleeEngagement(FName SquadId);
	bool TryClaimChaseRallyRoar(FName SquadId, float CooldownSec = 12.f);
	bool TryClaimWaitTaunt(FName SquadId, float CooldownSec = 4.5f);
	bool IsFarthestLivingSquadMember(FName SquadId, const AActor* Agent, const AActor* Target) const;
	/** Evaluates deterministic seeded 50/50 morale break once a pack loses >=50% of its members. */
	EAshenSquadMoraleState EvaluateSquadMoraleOnCasualty(FName SquadId, AActor* ThreatActor, const FVector& CasualtyLoc);
	EAshenSquadMoraleState GetSquadMoraleState(FName SquadId) const;
	FVector GetSquadRallyLocation(FName SquadId) const;
	bool HasSquadMoraleResolved(FName SquadId) const;
	/** Sets an optional map-wide refuge destination (another uncleared room's beasts or dungeon exit) plus choke-point ambush anchor for escaping/regrouping squad survivors. */
	void SetSquadFleeDestination(
		FName SquadId,
		const FVector& Destination,
		FName JoinSquadId = NAME_None,
		const FVector& ChokePointLocation = FVector::ZeroVector,
		const FVector& ChokeInwardDir = FVector::ZeroVector);
	bool GetSquadFleeDestination(
		FName SquadId,
		FVector& OutDestination,
		FName& OutJoinSquadId,
		FVector* OutChokePoint = nullptr,
		FVector* OutChokeInwardDir = nullptr) const;
	static bool ComputeSeededMoraleRegroupFlip(FName SquadId, int32 EncounterSeed);

	/** Broadcast synchronously when a pack rolls RegroupWithReinforcements so the level spawner spawns reinforcements immediately. */
	FAshenSquadReinforcementsRequestedEvent OnSquadReinforcementsRequested;

	/** Broadcast synchronously when a pack rolls FleePermanently so dungeon builders can route fleeing survivors to another room or the exit. */
	FAshenSquadFleeStartedEvent OnSquadFleeStarted;

	/** Newest unexpired squad event of Kind (any target). Returns false when none is active. */
	bool GetActiveSquadEvent(FName SquadId, EAshenSquadEventKind Kind, AActor*& OutSubject, AActor*& OutTarget) const;

	/** Registers an AI agent with its archetype and optional squad id. */
	bool RegisterAgent(AActor* Agent, const UAshenEnemyArchetype* Archetype, FName SquadId = NAME_None);
	void UnregisterAgent(AActor* Agent);

	/** Publishes a short-lived squad synergy event (Peel / OpeningWindow). Never bypasses K. */
	bool PublishSquadEvent(FName SquadId, EAshenSquadEventKind Kind, AActor* SubjectActor, AActor* TargetActor, float DurationSec = 1.2f);

	/** Canonical on-disk squad barks DataTable path (/Game/Data/AI/DT_AshenSquadBarks). */
	static const TCHAR* SquadBarksTablePath;

	/**
	 * Server-only throttled squad bark selector: enforces per-squad cooldown (unless bBypassCooldown for urgent deaths/panic)
	 * and picks a matching RowName from /Game/Data/AI/DT_AshenSquadBarks so only the FName is multicast over the wire.
	 */
	bool TrySelectSquadBarkRow(FName SquadId, EAshenSquadEventKind Kind, const FGameplayTag& SpeakerRoleTag, FName& OutRowName, bool bBypassCooldown = false);
	static const UDataTable* LoadSquadBarksTable();

	/** Living-squadmate queries (drives tactical vs panicked LastSurvivor dialogue & flanking behaviour). */
	int32 GetLivingSquadMemberCount(FName SquadId, const AActor* ExcludeActor = nullptr) const;
	int32 GetSquadPeakMemberCount(FName SquadId) const;

	/** Squad-wide gap-closer spacing so multiple squadmates never spam lunges/dashes together. */
	bool CanSquadUseGapCloser(FName SquadId, float MinGapSec = 2.8f) const;
	void RecordSquadGapCloser(FName SquadId);

	/** Claims or renews a role-appropriate slot on Target's ring (Wait-ring overflow guarantees a slot). */
	int32 RequestSlot(AActor* Agent, AActor* Target);
	bool GetSlotWorldLocation(AActor* Target, int32 SlotIndex, FVector& OutWorldLocation, EAshenSlotKind* OutKind = nullptr) const;
	void ReleaseSlot(AActor* Agent, AActor* Target);

	/**
	 * Pack skirmish engage claim: at most MaxEngagers agents fight Target at once, each from its own nav-valid strike
	 * position (StrikeRadiusCm out, spread round the target). The cap drops to half the open positions in tight spots
	 * (a doorway). Renew every tick; false = no claim, keep circling.
	 */
	bool RequestEngage(AActor* Agent, AActor* Target, int32 MaxEngagers, float StrikeRadiusCm, FVector& OutStrikeLocation);
	void ReleaseEngage(AActor* Agent, AActor* Target);
	int32 GetEngagerCount(AActor* Target) const;
	/**
	 * Pack skirmish orbit sector for a circling (not engaged) agent: the circling pack is spread evenly by angle over the
	 * open (nav-valid) sectors round Target at ProbeRadiusCm, skipping the target's front cone (FrontConeDeg half-angle)
	 * when there is room, so the pack wraps the flanks and rear. Neighbours alternate inner/outer ring (OutRadiusAlpha).
	 */
	bool RequestOrbitSector(AActor* Agent, AActor* Target, float ProbeRadiusCm, float FrontConeDeg, float& OutYawDeg, float& OutHalfWidthDeg, float& OutRadiusAlpha);
	/** Agent could not path to its slot: frees it and skips it for SlotUnreachableBlockSec (the next RequestSlot re-picks). */
	void ReportSlotUnreachable(AActor* Agent, AActor* Target);
	/** False when the slot failed its last nav check (tests/debug). */
	bool IsSlotNavValid(AActor* Target, int32 SlotIndex) const;

	/**
	 * Requests an attack token (held from Windup -> Active) against Target.
	 * Returns non-zero handle on grant, or 0 on denial with OutDenial populated.
	 */
	uint32 RequestToken(AActor* Agent, AActor* Target, EAshenTokenKind Kind, bool bHasOffScreenTell, EAshenTokenDenial& OutDenial);
	bool ReleaseToken(uint32 LeaseHandle);

	/** Query helpers for tests and future StateTree evaluators. */
	int32 GetActiveTokenCountForTarget(AActor* Target) const;
	int32 GetActiveTokenCountForTargetByKind(AActor* Target, EAshenTokenKind Kind) const;
	int32 GetActiveTokenCountForSquad(FName SquadId) const;
	int32 GetTotalActiveTokenCount() const { return ActiveLeases.Num(); }
	double GetOldestActiveLeaseAgeSec() const;
	int32 GetSlotOccupantCount(AActor* Target) const;
	bool HasDuplicateSlotOccupants(AActor* Target) const;
	const FAshenDirectorStats& GetStats() const { return Stats; }
	void ResetStats();

private:
	struct FRingSlot
	{
		EAshenSlotKind Kind = EAshenSlotKind::Wait;
		float LocalYawDeg = 0.f;
		float RadiusCm = 380.f;
		TWeakObjectPtr<AActor> Occupant;
		double LastRenewTime = 0.0;
		// Nav validation (RefreshRingSlotNav): projected goal and whether it passed; BlockedUntil from ReportSlotUnreachable.
		FVector NavLocation = FVector::ZeroVector;
		bool bHasNavLocation = false;
		bool bNavValid = true;
		double BlockedUntil = 0.0;
	};

	struct FTargetRing
	{
		TWeakObjectPtr<AActor> Target;
		float AnchorYawDeg = 0.f;
		bool bAnchorInitialized = false;
		TArray<FRingSlot> Slots;
		int32 InUse[3] = { 0, 0, 0 };
		double LastAttackStartTime = -1000.0;
		double LastNavRefreshTime = -1000.0;
	};

	struct FAgentRecord
	{
		TWeakObjectPtr<AActor> Agent;
		TWeakObjectPtr<const UAshenEnemyArchetype> Archetype;
		FName SquadId = NAME_None;
		double WaitingSinceTime = -1.0;
		double LastRequestTime = -1.0;
		TObjectKey<AActor> WaitingTargetKey;
		EAshenTokenKind WaitingKind = EAshenTokenKind::Light;
	};

	struct FSquadEvent
	{
		EAshenSquadEventKind Kind = EAshenSquadEventKind::TargetOpened;
		TWeakObjectPtr<AActor> SubjectActor;
		TWeakObjectPtr<AActor> TargetActor;
		double ExpireTime = 0.0;
	};

	struct FSquadState
	{
		FName SquadId = NAME_None;
		FAshenSquadConfig Config;
		int32 InUse[3] = { 0, 0, 0 };
		TArray<FSquadEvent> Events;
		double LastBarkTime = -1000.0;
		double LastGapCloserTime = -1000.0;
		int32 BarkPickCursor = 0;
		int32 PeakMemberCount = 0;

		// Feral pack roar & seeded 50/50 morale break state
		bool bInitialDetectRoarClaimed = false;
		bool bSquadWasInCloseMelee = false;
		double LastChaseRallyRoarTime = -1000.0;
		double LastWaitTauntTime = -1000.0;
		EAshenSquadMoraleState MoraleState = EAshenSquadMoraleState::Steady;
		bool bMoraleResolved = false;
		bool bReinforcementsSpawned = false;
		double RegroupEndTime = 0.0;
		FVector RegroupRallyLocation = FVector::ZeroVector;
		bool bHasFleeDestination = false;
		FVector FleeDestination = FVector::ZeroVector;
		FName FleeJoinSquadId = NAME_None;
		FVector FleeChokePoint = FVector::ZeroVector;
		FVector FleeChokeInwardDir = FVector::ZeroVector;
	};

	struct FTokenLease
	{
		uint32 Handle = 0;
		TWeakObjectPtr<AActor> Agent;
		TWeakObjectPtr<AActor> Target;
		TObjectKey<AActor> TargetKey;
		FName SquadId = NAME_None;
		EAshenTokenKind Kind = EAshenTokenKind::Light;
		double GrantTime = 0.0;
		double ExpireTime = 0.0;
	};

	bool EnsureServerAuthority(const TCHAR* CallerName) const;
	double GetDirectorTimeSec() const;
	FTargetRing& FindOrCreateRing(AActor* Target);
	void BuildDefaultSlotsForRing(FTargetRing& Ring) const;
	int32 AppendOverflowWaitSlot(FTargetRing& Ring) const;
	FVector GetRawSlotLocation(const FTargetRing& Ring, const FRingSlot& Slot, const FVector& TargetLoc) const;
	void RefreshRingSlotNav(FTargetRing& Ring, double Now);

	struct FSkirmishEngager
	{
		TWeakObjectPtr<AActor> Agent;
		int32 Position = INDEX_NONE;
		double RenewTime = 0.0;
	};
	struct FSkirmishOrbiter
	{
		TWeakObjectPtr<AActor> Agent;
		float YawDeg = 0.f;
		float HalfWidthDeg = 30.f;
		float RadiusAlpha = 0.5f;
		double RenewTime = 0.0;
	};
	struct FSkirmishBoard
	{
		TArray<FSkirmishEngager> Engagers;
		TArray<FSkirmishOrbiter> Orbiters;
		TArray<FVector> StrikeLocations;
		TArray<bool> StrikeValid;
		TArray<bool> SectorValid;
		float StrikeRadiusCm = 0.f;
		float ProbeRadiusCm = 0.f;
		double LastNavRefresh = -1000.0;
		double LastOrbitAssign = -1000.0;
		bool bOrbitDirty = true;
	};
	FSkirmishBoard& FindOrCreateSkirmishBoard(AActor* Target);
	void PruneSkirmishBoard(FSkirmishBoard& Board, double Now);
	void RefreshSkirmishNav(FSkirmishBoard& Board, AActor* Target, double Now);
	void AssignOrbitSectors(FSkirmishBoard& Board, AActor* Target, float FrontConeDeg, double Now);
	void CleanupExpiredAndDead(double Now);
	void ReleaseLeaseInternal(int32 LeaseIndex, bool bExpired);
	bool HasPriorityEventForAgent(const FAgentRecord& Record, AActor* Target, double Now) const;
	AActor* FindRushedBacklinerForSquad(FName SquadId, AActor* Target, double Now) const;
	bool CanAcceptKindForTarget(const FTargetRing& Ring, EAshenTokenKind Kind) const;
	bool CanAcceptKindForSquad(const FSquadState& Squad, EAshenTokenKind Kind) const;
	void RecordDenial(EAshenTokenDenial Reason, EAshenTokenDenial& OutDenial);

	UPROPERTY()
	FAshenDirectorTuning Tuning;

	bool bDisabledOnClient = false;
	uint32 NextLeaseHandle = 1;

	TMap<TObjectKey<AActor>, FTargetRing> TargetRings;
	TMap<TObjectKey<AActor>, FSkirmishBoard> SkirmishBoards;
	TMap<TObjectKey<AActor>, FAgentRecord> RegisteredAgents;
	TMap<FName, FSquadState> Squads;
	TArray<FTokenLease> ActiveLeases;
	FAshenDirectorStats Stats;
};
