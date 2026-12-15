// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "AshenCombatDirectorSubsystem.h"
#include "AshenEnemyArchetype.h"
#include "AshenAIController.generated.h"

class AAshenCharacter;
class AAshenEnemyCharacter;
class UAshenCombatComponent;
class UAIPerceptionComponent;
class UStateTree;
class UStateTreeAIComponent;

/** Which StateTree task currently owns the agent (telemetry/debug only; the StateTree decides). */
UENUM(BlueprintType)
enum class EAshenAIBrainTask : uint8
{
	None,
	StaggeredWait,
	FleeOrRegroup,
	FeralRoar,
	MoveToSlot,
	MeleeAttack,
	ReactiveGuard,
	RangedCast
};

/**
 * Per-agent runtime combat context written by FAshenST_CombatContextEvaluator and read/written by the
 * ST_Ashen_HumanoidCombat tasks/conditions (AshenEnemyStateTree.h). Server-only.
 */
struct ASHENCOMBAT_API FAshenAICombatContext
{
	// Target (any live AAshenCharacter; never assumes Player 0)
	TWeakObjectPtr<AAshenCharacter> Target;
	float DistanceCm = 0.f;
	float HeightDeltaCm = 0.f;
	bool bSameElevation = true;
	bool bHasLineOfSight = true;
	float LosRecheckTimer = 0.f;
	/** Angle (deg) of this agent off the target's facing; > Director ViewHalfAngleDeg means off-screen. */
	float AngleOffTargetViewDeg = 0.f;
	bool bOffScreen = false;
	/** Angle (deg) between this agent's facing and the direction to the target. */
	float SelfFacingErrorDeg = 0.f;

	// Human-like windup perception (reaction delay >= ReactionDelayMinSec >= 0.15 s; never frame-1 input reading)
	bool bTargetSwinging = false;
	bool bWindupReactionPending = false;
	float WindupReactionDelaySec = 0.f;
	float WindupReactionElapsedSec = 0.f;
	bool bPerceivedTargetWindup = false;
	bool bReactiveGuardRolled = false;

	// Temperament
	FAshenEffectiveTemperament Temperament;

	// Director
	bool bRegisteredWithDirector = false;
	int32 SlotIndex = INDEX_NONE;
	EAshenSlotKind SlotKind = EAshenSlotKind::Wait;
	FVector SlotLocation = FVector::ZeroVector;
	uint32 HeldTokenHandle = 0;
	EAshenTokenKind HeldTokenKind = EAshenTokenKind::Light;

	// Squad state
	bool bSquadRushedBackliner = false;
	TWeakObjectPtr<AActor> RushedBackliner;
	TWeakObjectPtr<AActor> Rusher;
	bool bSquadTargetOpened = false;
	bool bTargetWasStaggered = false;
	/** Frontliner currently peeling toward a rushed backliner's attacker. */
	bool bPeeling = false;
	/** Living registered teammates in the same squad (excluding self). 0 => solo / last survivor. */
	int32 LivingOtherAllies = 0;
	/** True when this squad ever had >= 2 members (distinguishes a panicked last survivor from a 1v1 duelist). */
	bool bSquadHadAllies = false;

	// Feral pack roar & morale state (A3 Branch 3)
	bool bHadEverAcquiredTarget = false;
	bool bPendingFeralRoar = false;
	bool bPlayedPanicScreech = false;
	bool bPlayedRegroupRallyScreech = false;
	bool bAlertedRefugeSquad = false;
	bool bReachedFleeRefuge = false;
	bool bInChokeAmbush = false;
	bool bIsDoorwayFlanker = false;
	FVector AmbushSpot = FVector::ZeroVector;
	FVector AmbushFacingPoint = FVector::ZeroVector;
	EAshenSquadMoraleState SquadMoraleState = EAshenSquadMoraleState::Steady;

	// Timers & pending decisions
	float AttackCooldownRemaining = 0.5f;
	float RangedCastCooldownRemaining = 1.0f;
	float RallyCooldownRemaining = 0.f;
	float RushEventCooldownRemaining = 0.f;
	bool bWantsGapCloser = false;
	float GapCloserRerollTimer = 1.5f;
	float GapCloserCooldownRemaining = 0.f;
	bool bPendingPostAttackGuard = false;
	bool bPendingBlockCounter = false;
	bool bPendingComboBreaker = false;
	bool bFeintedLastAttack = false;
	uint8 LastAttackVector = 0; // EAshenAttackVector
	float StrafeSign = 1.f;
	float StrafeFlipTimer = 1.2f;
	float ApproachArcSign = 1.f;

	EAshenAIBrainTask ActiveTask = EAshenAIBrainTask::None;

	// Pack skirmish (archetype PackSkirmish; goblins). Lives here, not in task instance data: MoveToSlot re-enters every 0.15 s.
	bool bSkirmishInitialized = false;
	float SkirmishRingCm = 380.f;
	float SkirmishRingTimer = 0.f;
	float OrbitSign = 1.f;
	float OrbitFlipTimer = 0.f;
	float FeintTimer = 0.f;            // until the next feint
	float FeintRemainingSec = 0.f;     // > 0 while darting in
	float FacingOffsetDeg = 0.f;       // this creature's own yaw offset from dead-on
	float FacingOffsetTimer = 0.f;
	/** Last nav path query to the target was partial or failed (AAshenAIController::UpdateTargetReachability). */
	bool bTargetUnreachable = false;
	float ReachCheckTimer = 0.f;
	float OrbitFlipCooldown = 0.f;     // min gap between wall/partial-path flips
	float OrbitStillSec = 0.f;         // time spent nearly still while orbiting (stuck breaker)
	/** True while MoveToSlot circles on the skirmish ring (telemetry/debug). */
	bool bOrbiting = false;
	// Engage claim (Director RequestEngage): fighting from StrikeLocation until EngageStrikeBudget strikes or EngageMaxSec.
	bool bEngaged = false;
	FVector StrikeLocation = FVector::ZeroVector;
	float EngageHeldSec = 0.f;
	int32 EngageStrikes = 0;
	int32 EngageStrikeBudget = 1;
	float EngageCooldown = 0.f;        // after pulling back, circle at least this long before asking again
	// Orbit sector (Director RequestOrbitSector) and the sway round it.
	float OrbitSectorYawDeg = 0.f;
	float OrbitSectorHalfDeg = 30.f;
	float OrbitRadiusAlpha = 0.5f;
	float OrbitSwayDeg = 0.f;
	float OrbitEscapeSec = 0.f;        // > 0 while walking to a nearby reachable point after the stuck breaker fired
	FVector OrbitEscapeGoal = FVector::ZeroVector;
};

/** Counters that let headless tests prove behaviour instead of trusting summaries. */
struct ASHENCOMBAT_API FAshenAIBrainTelemetry
{
	int32 TokensGranted = 0;
	int32 TokenDenials = 0;
	int32 TokensReleased = 0;
	int32 TokensReleasedOnInterrupt = 0;
	int32 MeleeAttacksStarted = 0;
	int32 GapCloserAttacksStarted = 0;
	int32 ComboFollowupsQueued = 0;
	int32 FeintsStarted = 0;
	int32 ReactiveBlocks = 0;
	int32 BlockCounters = 0;
	int32 OffScreenAttacksStarted = 0;
	float LastOffScreenExtraWindupSec = 0.f;
	float MinObservedReactionDelaySec = TNumericLimits<float>::Max();
	int32 RangedCastsStarted = 0;
	int32 RangedCastsHeldForFriendlyFire = 0;
	int32 RangedSightlineRepositions = 0;
	int32 PackRalliesCast = 0;
	int32 RushedBacklinerEventsPublished = 0;
	int32 TargetOpenedEventsPublished = 0;
	int32 PeelResponses = 0;
	int32 DirectMoveFallbackTicks = 0;
	int32 CrowdMoveRequests = 0;
	int32 MoveRecoveryFallbacks = 0;
	/** Continuous moves toward a far goal that made < 20 cm in 1.5 s, accepted or not (e.g. agent off the navmesh). */
	int32 MoveStalls = 0;
	int32 FeralRoarsPlayed = 0;
	int32 FleeTicks = 0;
	int32 RegroupTicks = 0;
	int32 TargetSwitches = 0;
	/** Crowd move requests whose path ended short of the goal (bAllowPartialPath). */
	int32 PartialPathMoves = 0;
	/** Reachability checks that found no full path to the target. */
	int32 UnreachableTargetChecks = 0;
	int32 SkirmishFeints = 0;
	int32 SkirmishOrbitFlips = 0;
	int32 SkirmishEngages = 0;
	int32 SkirmishEngageReleases = 0;
};

/**
 * Thin server-only enemy controller (A2 Branch 2). Hosts:
 * - UStateTreeAIComponent running /Game/Data/AI/ST_Ashen_HumanoidCombat (fail-loud if missing, Rule 6),
 * - UAIPerceptionComponent (Sight + Damage) for any-player targeting (co-op: never assumes Player 0),
 * - UCrowdFollowingComponent (Detour Crowd) as the PathFollowingComponent.
 * All decisions live in the StateTree nodes (AshenEnemyStateTree.h); this class only owns state & helpers.
 */
UCLASS()
class ASHENCOMBAT_API AAshenAIController : public AAIController
{
	GENERATED_BODY()

public:
	AAshenAIController(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	static const TCHAR* HumanoidCombatStateTreePath;
	static const FName DefaultSquadId;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;

	// --- Setup / external hooks ---
	void SetAISeed(int32 InSeed);
	int32 GetAISeed() const { return AISeed; }
	void SetRequireLineOfSightToAggro(bool bRequireLOS) { bRequireLineOfSightToAggro = bRequireLOS; }
	/** Assigns this agent to a Director squad (registers/updates the squad config). */
	void SetSquad(FName InSquadId, const FAshenSquadConfig& Config);
	/** Joins an already-registered Director squad without overwriting its FAshenSquadConfig (used by reinforcements). */
	void JoinExistingSquad(FName InSquadId);
	FName GetSquadId() const { return SquadId; }
	/** Optional arena/room home area bounds so fleeing pack members stay killable inside their chamber. */
	void SetHomeArea(const FVector& InCenter, float InRadiusCm);
	bool HasHomeArea() const { return HomeAreaRadiusCm > 10.f; }
	FVector ClampPointToHomeArea(const FVector& Point) const;
	/** Co-op-safe check: true when NO living player in the world is within MinDistCm of this pawn. */
	bool AreAllPlayersFartherThan(float MinDistCm) const;
	/** Aggro this agent (and nearby allies) immediately, e.g. after being hit. */
	void AlertAggro(bool bAlertAllies = true, AActor* InInstigator = nullptr, bool bFromDamage = false);
	bool HasAggroed() const { return bHasAggroed; }
	/** Releases choke-point ambush hold on this enemy (and optionally all allies in the same room squad). */
	void SpringChokeAmbush(bool bIncludeSquad = true, AActor* InInstigator = nullptr);
	/** Called by AAshenEnemyCharacter when one of our blocks absorbed a hit (counter-attack opportunity). */
	void NotifyBlockedHit();
	/** Re-applies archetype, resets runtime context & RNG (after RespawnForNewDuel / ApplyArchetype). */
	void ResetBrain();

	// --- StateTree-facing accessors ---
	FAshenAICombatContext& GetCombatContext() { return CombatContext; }
	const FAshenAICombatContext& GetCombatContext() const { return CombatContext; }
	FAshenAIBrainTelemetry& GetBrainTelemetry() { return Telemetry; }
	const FAshenAIBrainTelemetry& GetBrainTelemetry() const { return Telemetry; }
	FRandomStream& GetAIRng() { return AIRng; }
	AAshenEnemyCharacter* GetEnemyPawn() const;
	UAshenCombatComponent* GetEnemyCombat() const;
	const UAshenEnemyArchetype* GetArchetype() const;
	UAshenCombatDirectorSubsystem* GetDirector() const;
	UStateTreeAIComponent* GetStateTreeAIComponent() const;
	const UStateTree* GetLoadedStateTree() const;
	bool IsBrainRunning() const;
	bool IsUsingCrowdFollowing() const;

	// --- Helpers used by the StateTree nodes ---
	/** Picks the best live AAshenCharacter (perception first, world-iterator fallback for headless tests). */
	AAshenCharacter* SelectBestTarget();
	/** Ensures the pawn is registered with the Director (squad + archetype). */
	bool EnsureDirectorRegistration();
	/** Requests an attack token for the current target; stores the handle in the context on grant. */
	bool RequestAttackToken(EAshenTokenKind Kind, EAshenTokenDenial& OutDenial);
	/** Releases a held token (no-op when none). bInterrupt marks stagger/death/cancel releases for telemetry. */
	bool ReleaseHeldToken(bool bInterrupt);
	/** Crowd/NavMesh move with a logged-once direct-steer fallback when no NavMesh exists (headless tests). */
	void MoveTowardLocation(const FVector& Goal, float AcceptanceRadiusCm, float SpeedCmPerSec);
	void HaltMovement();
	void FaceActorSmoothly(const AActor* Target, float DeltaTime, float InterpSpeed = 14.f);
	void FaceDirectionSmoothly(const FVector& WorldDir2D, float DeltaTime, float InterpSpeed = 14.f);
	/**
	 * Loose facing (archetype PackSkirmish): body yaw = direction to Target + this creature's own offset + part of the
	 * movement direction, turned with lag. Never locks dead-on; attack windups use FaceActorSmoothly instead.
	 */
	void FaceTargetLoosely(const AActor* Target, float DeltaTime, const FAshenPackSkirmishTuning& Tuning);
	/** Every Tuning.ReachCheckSec: nav path query to the target; partial/failed sets CombatContext.bTargetUnreachable. */
	void UpdateTargetReachability(float DeltaTime, const FAshenPackSkirmishTuning& Tuning);
	/** True when a crowd move request in the last WithinSec seconds got a partial path. */
	bool HadRecentPartialPath(double WithinSec = 1.0) const;
	void SetDesiredMoveSpeed(float SpeedCmPerSec) const;
	bool HasLineOfSightTo(const AActor* Other) const;

protected:
	bool StartBrain();
	void BindPawnDelegates(APawn* InPawn);
	void UnbindPawnDelegates();
	void HandlePoiseTriggered(AActor* LastAttacker);
	void ReinitializeAIRng();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AI|StateTree")
	TObjectPtr<UStateTreeAIComponent> StateTreeAIComponent;

	UPROPERTY(Transient)
	TObjectPtr<UStateTree> LoadedStateTree;

	/** Server-owned deterministic seed passed from an encounter/dungeon seed (AI controllers are server-only). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AI|Determinism")
	int32 AISeed = 1337;

	UPROPERTY(EditAnywhere, Category = "AI|Perception")
	float AggroRadiusCm = 1450.f;

	UPROPERTY(EditAnywhere, Category = "AI|Perception")
	float LoseAggroRadiusCm = 2600.f;

	/** Extended tracking radius used ONLY while holding a choke-point ambush or routing across dungeon rooms. */
	UPROPERTY(EditAnywhere, Category = "AI|Perception")
	float AmbushAlertTrackingRadiusCm = 5200.f;

	FName SquadId = NAME_None;
	FRandomStream AIRng;
	int32 RespawnCount = 0;
	bool bRequireLineOfSightToAggro = false;
	bool bHasAggroed = false;
	bool bLoggedDirectMoveFallback = false;
	bool bDirectMoveActive = false;
	FVector LastCrowdGoal = FVector(TNumericLimits<float>::Max());
	double LastCrowdRequestTime = -1000.0;
	// Stall watchdog (MoveTowardLocation): progress anchor, last call time, and the direct-steer recovery window.
	FVector StallAnchorLoc = FVector::ZeroVector;
	double StallAnchorTime = -1000.0;
	double LastMoveCallTime = -1000.0;
	double StallRecoveryUntil = -1000.0;
	bool bLoggedMoveStall = false;
	double LastPartialPathTime = -1000.0;
	FVector HomeAreaCenter = FVector::ZeroVector;
	float HomeAreaRadiusCm = 0.f;
	TWeakObjectPtr<AActor> LastInstigator;

	FAshenAICombatContext CombatContext;
	FAshenAIBrainTelemetry Telemetry;

	TWeakObjectPtr<UAshenCombatComponent> PoiseBoundCombat;
	FDelegateHandle PoiseTriggeredHandle;
};
