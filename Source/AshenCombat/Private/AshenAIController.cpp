// Copyright Ashen Spire. All Rights Reserved.

#include "AshenAIController.h"
#include "AshenCharacter.h"
#include "AshenCombatComponent.h"
#include "AshenCombatModule.h"
#include "AshenEnemyCharacter.h"
#include "Components/StateTreeAIComponent.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Navigation/CrowdFollowingComponent.h"
#include "NavigationSystem.h"
#include "NavigationData.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISenseConfig_Damage.h"
#include "Perception/AISenseConfig_Sight.h"
#include "StateTree.h"

const TCHAR* AAshenAIController::HumanoidCombatStateTreePath = TEXT("/Game/Data/AI/ST_Ashen_HumanoidCombat.ST_Ashen_HumanoidCombat");
const FName AAshenAIController::DefaultSquadId(TEXT("AshenEncounter_Default"));

AAshenAIController::AAshenAIController(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UCrowdFollowingComponent>(TEXT("PathFollowingComponent")))
{
	PrimaryActorTick.bCanEverTick = true;

	StateTreeAIComponent = CreateDefaultSubobject<UStateTreeAIComponent>(TEXT("StateTreeAIComponent"));
	StateTreeAIComponent->SetStartLogicAutomatically(false);
	BrainComponent = StateTreeAIComponent;

	UAIPerceptionComponent* Perception = CreateDefaultSubobject<UAIPerceptionComponent>(TEXT("AIPerception"));
	UAISenseConfig_Sight* Sight = CreateDefaultSubobject<UAISenseConfig_Sight>(TEXT("SightConfig"));
	Sight->SightRadius = 1800.f;
	Sight->LoseSightRadius = 2400.f;
	Sight->PeripheralVisionAngleDegrees = 80.f;
	Sight->DetectionByAffiliation.bDetectEnemies = true;
	Sight->DetectionByAffiliation.bDetectNeutrals = true;
	Sight->DetectionByAffiliation.bDetectFriendlies = true;
	Sight->SetMaxAge(6.f);
	Perception->ConfigureSense(*Sight);

	UAISenseConfig_Damage* Damage = CreateDefaultSubobject<UAISenseConfig_Damage>(TEXT("DamageConfig"));
	Damage->SetMaxAge(8.f);
	Perception->ConfigureSense(*Damage);
	Perception->SetDominantSense(Sight->GetSenseImplementation());
	SetPerceptionComponent(*Perception);
}

void AAshenAIController::BeginPlay()
{
	Super::BeginPlay();
	ReinitializeAIRng();
	if (GetPawn() && !IsBrainRunning())
	{
		StartBrain();
	}
}

void AAshenAIController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ReleaseHeldToken(true);
	if (UAshenCombatDirectorSubsystem* Director = GetDirector())
	{
		if (APawn* MyPawn = GetPawn())
		{
			Director->UnregisterAgent(MyPawn);
		}
	}
	UnbindPawnDelegates();
	Super::EndPlay(EndPlayReason);
}

void AAshenAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	CombatContext = FAshenAICombatContext();
	BindPawnDelegates(InPawn);

	if (!Cast<AAshenEnemyCharacter>(InPawn))
	{
		return;
	}

	LoadedStateTree = LoadObject<UStateTree>(nullptr, HumanoidCombatStateTreePath);
	if (!LoadedStateTree)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenAIController: missing required StateTree '%s' (run tools/ue5_build_enemy_ai_assets.py). Enemy '%s' has no brain; no legacy fallback."),
			HumanoidCombatStateTreePath, *GetNameSafe(InPawn));
		return;
	}
	if (!LoadedStateTree->IsReadyToRun())
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenAIController: StateTree '%s' is not ready to run (compile failed or stale). Enemy '%s' has no brain."),
			HumanoidCombatStateTreePath, *GetNameSafe(InPawn));
		LoadedStateTree = nullptr;
		return;
	}

	StateTreeAIComponent->SetStateTree(LoadedStateTree);
	if (HasActorBegunPlay())
	{
		StartBrain();
	}
}

void AAshenAIController::OnUnPossess()
{
	ReleaseHeldToken(true);
	if (UAshenCombatDirectorSubsystem* Director = GetDirector())
	{
		if (APawn* MyPawn = GetPawn())
		{
			Director->UnregisterAgent(MyPawn);
		}
	}
	if (StateTreeAIComponent && StateTreeAIComponent->IsRunning())
	{
		StateTreeAIComponent->StopLogic(TEXT("Unpossessed"));
	}
	UnbindPawnDelegates();
	CombatContext = FAshenAICombatContext();
	Super::OnUnPossess();
}

bool AAshenAIController::StartBrain()
{
	if (!StateTreeAIComponent || !LoadedStateTree || !GetPawn())
	{
		return false;
	}
	if (!StateTreeAIComponent->IsRunning())
	{
		StateTreeAIComponent->StartLogic();
	}
	if (!StateTreeAIComponent->IsRunning())
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenAIController: StateTree '%s' failed to start on '%s'."),
			*GetNameSafe(LoadedStateTree), *GetNameSafe(GetPawn()));
		return false;
	}
	return true;
}

UStateTreeAIComponent* AAshenAIController::GetStateTreeAIComponent() const
{
	return StateTreeAIComponent;
}

const UStateTree* AAshenAIController::GetLoadedStateTree() const
{
	return LoadedStateTree;
}

bool AAshenAIController::IsBrainRunning() const
{
	return StateTreeAIComponent && StateTreeAIComponent->IsRunning();
}

bool AAshenAIController::IsUsingCrowdFollowing() const
{
	return Cast<UCrowdFollowingComponent>(GetPathFollowingComponent()) != nullptr;
}

void AAshenAIController::BindPawnDelegates(APawn* InPawn)
{
	UnbindPawnDelegates();
	if (const AAshenEnemyCharacter* Enemy = Cast<AAshenEnemyCharacter>(InPawn))
	{
		if (UAshenCombatComponent* Combat = Enemy->GetCombatComponent())
		{
			PoiseTriggeredHandle = Combat->OnPoiseTriggered.AddUObject(this, &AAshenAIController::HandlePoiseTriggered);
			PoiseBoundCombat = Combat;
		}
	}
}

void AAshenAIController::UnbindPawnDelegates()
{
	if (UAshenCombatComponent* PrevCombat = PoiseBoundCombat.Get())
	{
		PrevCombat->OnPoiseTriggered.Remove(PoiseTriggeredHandle);
	}
	PoiseBoundCombat.Reset();
	PoiseTriggeredHandle.Reset();
}

void AAshenAIController::HandlePoiseTriggered(AActor* /*LastAttacker*/)
{
	CombatContext.bPendingComboBreaker = true;
}

void AAshenAIController::SetAISeed(int32 InSeed)
{
	AISeed = InSeed;
	RespawnCount = 0;
	ReinitializeAIRng();
}

void AAshenAIController::ReinitializeAIRng()
{
	const uint32 Mixed = (static_cast<uint32>(AISeed) * 2654435761u) ^ (static_cast<uint32>(FMath::Max(0, RespawnCount)) * 2246822519u);
	AIRng.Initialize(static_cast<int32>(Mixed));
}

void AAshenAIController::SetSquad(FName InSquadId, const FAshenSquadConfig& Config)
{
	SquadId = InSquadId.IsNone() ? DefaultSquadId : InSquadId;
	if (UAshenCombatDirectorSubsystem* Director = GetDirector())
	{
		Director->RegisterSquad(SquadId, Config);
		if (APawn* MyPawn = GetPawn())
		{
			if (Director->IsAgentRegistered(MyPawn))
			{
				CombatContext.bRegisteredWithDirector = Director->RegisterAgent(MyPawn, GetArchetype(), SquadId);
			}
		}
	}
}

void AAshenAIController::JoinExistingSquad(FName InSquadId)
{
	SquadId = InSquadId.IsNone() ? DefaultSquadId : InSquadId;
	CombatContext.bAlertedRefugeSquad = false;
	CombatContext.bReachedFleeRefuge = false;
	CombatContext.bInChokeAmbush = false;
	CombatContext.bIsDoorwayFlanker = false;
	if (UAshenCombatDirectorSubsystem* Director = GetDirector())
	{
		if (!Director->IsSquadRegistered(SquadId))
		{
			Director->RegisterSquad(SquadId, FAshenSquadConfig{});
		}
		if (APawn* MyPawn = GetPawn())
		{
			if (Director->IsAgentRegistered(MyPawn))
			{
				CombatContext.bRegisteredWithDirector = Director->RegisterAgent(MyPawn, GetArchetype(), SquadId);
			}
		}
	}
}

void AAshenAIController::SetHomeArea(const FVector& InCenter, float InRadiusCm)
{
	HomeAreaCenter = InCenter;
	HomeAreaRadiusCm = FMath::Max(0.f, InRadiusCm);
}

FVector AAshenAIController::ClampPointToHomeArea(const FVector& Point) const
{
	if (HomeAreaRadiusCm <= 10.f)
	{
		return Point;
	}
	const FVector Delta = Point - HomeAreaCenter;
	const float Dist2D = Delta.Size2D();
	if (Dist2D <= HomeAreaRadiusCm)
	{
		return Point;
	}
	const FVector Clamped2D = HomeAreaCenter + Delta.GetSafeNormal2D() * HomeAreaRadiusCm;
	return FVector(Clamped2D.X, Clamped2D.Y, Point.Z);
}

bool AAshenAIController::AreAllPlayersFartherThan(float MinDistCm) const
{
	const APawn* MyPawn = GetPawn();
	UWorld* World = GetWorld();
	if (!MyPawn || !World)
	{
		return false;
	}
	const FVector MyLoc = MyPawn->GetActorLocation();
	const float MinDistSq = FMath::Square(FMath::Max(0.f, MinDistCm));
	bool bSawAnyLivingPlayer = false;
	for (TActorIterator<AAshenCharacter> It(World); It; ++It)
	{
		const AAshenCharacter* Player = *It;
		const UAshenCombatComponent* PlayerCombat = Player ? Player->GetCombatComponent() : nullptr;
		if (!Player || !PlayerCombat || PlayerCombat->IsDead())
		{
			continue;
		}
		bSawAnyLivingPlayer = true;
		if (FVector::DistSquared2D(MyLoc, Player->GetActorLocation()) <= MinDistSq)
		{
			return false;
		}
	}
	return bSawAnyLivingPlayer;
}

void AAshenAIController::ResetBrain()
{
	ReleaseHeldToken(true);
	// Unregister so the evaluator re-registers with the (possibly new) archetype on the next tick.
	if (UAshenCombatDirectorSubsystem* Director = GetDirector())
	{
		if (APawn* MyPawn = GetPawn())
		{
			Director->UnregisterAgent(MyPawn);
		}
	}
	CombatContext = FAshenAICombatContext();
	StallRecoveryUntil = -1000.0;
	bHasAggroed = false;
	LastInstigator.Reset();
	RespawnCount++;
	ReinitializeAIRng();
	if (IsBrainRunning())
	{
		StateTreeAIComponent->RestartLogic();
	}
	else if (GetPawn() && HasActorBegunPlay())
	{
		StartBrain();
	}
}

void AAshenAIController::AlertAggro(bool bAlertAllies, AActor* InInstigator, bool bFromDamage)
{
	bHasAggroed = true;
	CombatContext.bInChokeAmbush = false;
	CombatContext.bIsDoorwayFlanker = false;
	if (AAshenEnemyCharacter* MyEnemy = GetEnemyPawn())
	{
		MyEnemy->ClearPreAggroAmbientPose(0.20f);
	}
	if (bFromDamage && Cast<AAshenCharacter>(InInstigator))
	{
		LastInstigator = InInstigator;
	}
	if (!bAlertAllies || !GetWorld() || !GetPawn())
	{
		return;
	}

	const FVector MyLoc = GetPawn()->GetActorLocation();
	for (TActorIterator<AAshenEnemyCharacter> It(GetWorld()); It; ++It)
	{
		AAshenEnemyCharacter* Ally = *It;
		if (!Ally || Ally == GetPawn() || Ally->IsDefeated() || Ally->IsTrainingDummy())
		{
			continue;
		}
		if (AAshenAIController* AllyAI = Cast<AAshenAIController>(Ally->GetController()))
		{
			const float DistSq = FVector::DistSquared(Ally->GetActorLocation(), MyLoc);
			const bool bSameSquad = !SquadId.IsNone() && AllyAI->GetSquadId() == SquadId;
			// Alert every same-room squadmate in direct LOS within 1800 cm (covers large halls without waking cross-map DefaultSquad)
			// OR within 680 cm earshot, plus any adjacent-squad witness within 480 cm with clear LOS.
			const bool bShouldAlert = bSameSquad
				? (DistSq <= FMath::Square(680.f) || (DistSq <= FMath::Square(1800.f) && AllyAI->HasLineOfSightTo(GetPawn())))
				: (DistSq <= FMath::Square(480.f) && AllyAI->HasLineOfSightTo(GetPawn()));
			if (bShouldAlert && (!AllyAI->HasAggroed() || AllyAI->GetCombatContext().bInChokeAmbush))
			{
				AllyAI->AlertAggro(false, InInstigator, false);
			}
		}
	}
}

void AAshenAIController::SpringChokeAmbush(bool bIncludeSquad, AActor* InInstigator)
{
	CombatContext.bInChokeAmbush = false;
	CombatContext.bIsDoorwayFlanker = false;
	AlertAggro(false, InInstigator);
	if (!bIncludeSquad || SquadId.IsNone() || !GetWorld())
	{
		return;
	}
	for (TActorIterator<AAshenEnemyCharacter> It(GetWorld()); It; ++It)
	{
		AAshenEnemyCharacter* Ally = *It;
		if (!Ally || Ally == GetPawn() || Ally->IsDefeated() || Ally->IsTrainingDummy())
		{
			continue;
		}
		if (AAshenAIController* AllyAI = Cast<AAshenAIController>(Ally->GetController()))
		{
			if (AllyAI->GetSquadId() == SquadId)
			{
				AllyAI->GetCombatContext().bInChokeAmbush = false;
				AllyAI->GetCombatContext().bIsDoorwayFlanker = false;
				AllyAI->AlertAggro(false, InInstigator);
			}
		}
	}
}

void AAshenAIController::NotifyBlockedHit()
{
	if (CombatContext.ActiveTask == EAshenAIBrainTask::ReactiveGuard)
	{
		CombatContext.bPendingBlockCounter = true;
	}
}

AAshenEnemyCharacter* AAshenAIController::GetEnemyPawn() const
{
	return Cast<AAshenEnemyCharacter>(GetPawn());
}

UAshenCombatComponent* AAshenAIController::GetEnemyCombat() const
{
	const AAshenEnemyCharacter* Enemy = GetEnemyPawn();
	return Enemy ? Enemy->GetCombatComponent() : nullptr;
}

const UAshenEnemyArchetype* AAshenAIController::GetArchetype() const
{
	AAshenEnemyCharacter* Enemy = GetEnemyPawn();
	return Enemy ? Enemy->ResolveBrainArchetype() : nullptr;
}

UAshenCombatDirectorSubsystem* AAshenAIController::GetDirector() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetSubsystem<UAshenCombatDirectorSubsystem>() : nullptr;
}

bool AAshenAIController::EnsureDirectorRegistration()
{
	UAshenCombatDirectorSubsystem* Director = GetDirector();
	APawn* MyPawn = GetPawn();
	const UAshenEnemyArchetype* Archetype = GetArchetype();
	if (!Director || !MyPawn || !Archetype)
	{
		CombatContext.bRegisteredWithDirector = false;
		return false;
	}
	if (SquadId.IsNone())
	{
		SquadId = DefaultSquadId;
	}
	if (!Director->IsSquadRegistered(SquadId))
	{
		Director->RegisterSquad(SquadId, FAshenSquadConfig());
	}
	if (!Director->IsAgentRegistered(MyPawn))
	{
		CombatContext.bRegisteredWithDirector = Director->RegisterAgent(MyPawn, Archetype, SquadId);
	}
	else
	{
		CombatContext.bRegisteredWithDirector = true;
	}
	return CombatContext.bRegisteredWithDirector;
}

bool AAshenAIController::HasLineOfSightTo(const AActor* Other) const
{
	const APawn* MyPawn = GetPawn();
	if (!MyPawn || !Other || !GetWorld())
	{
		return false;
	}
	FHitResult Hit;
	FCollisionObjectQueryParams ObjParams;
	ObjParams.AddObjectTypesToQuery(ECC_WorldStatic);
	ObjParams.AddObjectTypesToQuery(ECC_WorldDynamic);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AshenAISight), false, MyPawn);
	Params.AddIgnoredActor(Other);
	const FVector Eye = MyPawn->GetActorLocation() + FVector(0.f, 0.f, 62.f);
	const FVector Goal = Other->GetActorLocation() + FVector(0.f, 0.f, 62.f);
	// Query ONLY world geometry (walls, pillars, floors, doors) so other goblins/corpses never block vision
	// AND never prematurely terminate a visibility trace in front of a solid wall!
	return !GetWorld()->LineTraceSingleByObjectType(Hit, Eye, Goal, ObjParams, Params);
}

AAshenCharacter* AAshenAIController::SelectBestTarget()
{
	const APawn* MyPawn = GetPawn();
	UWorld* World = GetWorld();
	if (!MyPawn || !World)
	{
		return nullptr;
	}
	const FVector MyLoc = MyPawn->GetActorLocation();

	TArray<AAshenCharacter*> Candidates;
	if (UAIPerceptionComponent* Perception = GetPerceptionComponent())
	{
		TArray<AActor*> Perceived;
		Perception->GetKnownPerceivedActors(nullptr, Perceived);
		for (AActor* Actor : Perceived)
		{
			if (AAshenCharacter* Player = Cast<AAshenCharacter>(Actor))
			{
				Candidates.AddUnique(Player);
			}
		}
	}

	const bool bWasAggroed = bHasAggroed;
	// World-iterator fallback: perception has not produced anything yet (NullRHI tests / first frames), or we are
	// already aggroed and must keep tracking every live player in range (co-op: never assume Player 0).
	if (Candidates.Num() == 0 || bHasAggroed)
	{
		for (TActorIterator<AAshenCharacter> It(World); It; ++It)
		{
			AAshenCharacter* Player = *It;
			const float Dist = FVector::Dist(MyLoc, Player->GetActorLocation());
			const bool bCrossRoomTracking = CombatContext.bInChokeAmbush
				|| CombatContext.SquadMoraleState == EAshenSquadMoraleState::FleePermanently
				|| CombatContext.SquadMoraleState == EAshenSquadMoraleState::Regrouping;
			const float MaxRange = bHasAggroed
				? (bCrossRoomTracking ? AmbushAlertTrackingRadiusCm : LoseAggroRadiusCm)
				: AggroRadiusCm;
			if (Dist > MaxRange)
			{
				continue;
			}
			if (!bHasAggroed && bRequireLineOfSightToAggro)
			{
				const bool bCloseSameFloor = Dist <= 310.f && FMath::Abs(Player->GetActorLocation().Z - MyLoc.Z) <= 115.f;
				if (!bCloseSameFloor && !HasLineOfSightTo(Player))
				{
					continue;
				}
			}
			Candidates.AddUnique(Player);
		}
	}

	AAshenCharacter* Current = CombatContext.Target.Get();
	AAshenCharacter* Best = nullptr;
	float BestScore = TNumericLimits<float>::Max();
	for (AAshenCharacter* Player : Candidates)
	{
		const UAshenCombatComponent* PlayerCombat = Player ? Player->GetCombatComponent() : nullptr;
		if (!Player || !PlayerCombat || PlayerCombat->IsDead())
		{
			continue;
		}
		const FVector Delta = Player->GetActorLocation() - MyLoc;
		float Score = Delta.Size2D() + FMath::Abs(Delta.Z) * 1.5f;
		if (Player == LastInstigator.Get())
		{
			Score -= 250.f; // threat: whoever hit us last
		}
		if (Player == Current)
		{
			Score -= 120.f; // hysteresis: no flip-flopping between equidistant players
		}
		if (Score < BestScore)
		{
			BestScore = Score;
			Best = Player;
		}
	}

	if (Best)
	{
		if (!bWasAggroed)
		{
			// First visual/proximity contact alerts all living room squadmates in LOS (or earshot) immediately
			// without applying a fake damage-threat bias to passive sight!
			AlertAggro(true, Best, /*bFromDamage=*/false);
		}
		else
		{
			bHasAggroed = true;
		}
	}
	return Best;
}

bool AAshenAIController::RequestAttackToken(EAshenTokenKind Kind, EAshenTokenDenial& OutDenial)
{
	OutDenial = EAshenTokenDenial::None;
	if (CombatContext.HeldTokenHandle != 0)
	{
		return true;
	}
	UAshenCombatDirectorSubsystem* Director = GetDirector();
	AActor* Target = CombatContext.Target.Get();
	if (!Director || !GetPawn() || !Target || !EnsureDirectorRegistration())
	{
		OutDenial = EAshenTokenDenial::Unregistered;
		Telemetry.TokenDenials++;
		return false;
	}
	// We always supply the off-screen tell (directional audio + OffScreenExtraWindupSec) when the director deems us
	// off-screen, so pass the flag that matches the geometry computed this frame.
	const uint32 Handle = Director->RequestToken(GetPawn(), Target, Kind, CombatContext.bOffScreen, OutDenial);
	if (Handle == 0)
	{
		Telemetry.TokenDenials++;
		return false;
	}
	CombatContext.HeldTokenHandle = Handle;
	CombatContext.HeldTokenKind = Kind;
	Telemetry.TokensGranted++;
	return true;
}

bool AAshenAIController::ReleaseHeldToken(bool bInterrupt)
{
	const uint32 Handle = CombatContext.HeldTokenHandle;
	if (Handle == 0)
	{
		return false;
	}
	CombatContext.HeldTokenHandle = 0;
	if (UAshenCombatDirectorSubsystem* Director = GetDirector())
	{
		Director->ReleaseToken(Handle); // false when the lease already auto-expired: still cleared locally
	}
	Telemetry.TokensReleased++;
	if (bInterrupt)
	{
		Telemetry.TokensReleasedOnInterrupt++;
	}
	return true;
}

void AAshenAIController::SetDesiredMoveSpeed(float SpeedCmPerSec) const
{
	if (AAshenEnemyCharacter* Enemy = GetEnemyPawn())
	{
		Enemy->SetAIDesiredMoveSpeed(SpeedCmPerSec);
	}
}

void AAshenAIController::HaltMovement()
{
	// Preserve active Push/Kick knockback launch velocity so entering StaggeredWait never cancels a shove on the next frame!
	bool bPreserveKnockback = false;
	if (const ACharacter* CharPawn = Cast<ACharacter>(GetPawn()))
	{
		if (const UCharacterMovementComponent* CMC = CharPawn->GetCharacterMovement())
		{
			bPreserveKnockback = (!CMC->IsMovingOnGround()) || (CMC->Velocity.Size2D() > 140.f && GetEnemyCombat() && GetEnemyCombat()->IsStaggered());
		}
	}
	if (bPreserveKnockback)
	{
		if (UPathFollowingComponent* PFC = GetPathFollowingComponent())
		{
			PFC->AbortMove(*this, FPathFollowingResultFlags::ForcedScript, FAIRequestID::CurrentRequest, EPathFollowingVelocityMode::Keep);
		}
	}
	else
	{
		StopMovement();
	}
	bDirectMoveActive = false;
	LastCrowdGoal = FVector(TNumericLimits<float>::Max());
}

void AAshenAIController::MoveTowardLocation(const FVector& Goal, float AcceptanceRadiusCm, float SpeedCmPerSec)
{
	APawn* MyPawn = GetPawn();
	UWorld* World = GetWorld();
	if (!MyPawn || !World)
	{
		return;
	}
	SetDesiredMoveSpeed(SpeedCmPerSec);

	UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	const bool bHasNavData = NavSys && NavSys->GetDefaultNavDataInstance(FNavigationSystem::DontCreate) != nullptr;
	if (bHasNavData)
	{
		bDirectMoveActive = false;
		const double Now = World->GetTimeSeconds();

		// Project Goal onto NavMesh with a wide search extent so ring/orbit/flee goals near walls never stall the AI.
		FVector EffectiveGoal = Goal;
		FNavLocation Projected;
		bool bGoalOnNav = NavSys->ProjectPointToNavigation(Goal, Projected, FVector(220.f, 220.f, 260.f));
		if (bGoalOnNav)
		{
			EffectiveGoal = Projected.Location;
		}
		else
		{
			// Midpoint recovery toward pawn (keeps agent moving along walkable floor instead of freezing in Idle)
			const FVector MidGoal = FMath::Lerp(MyPawn->GetActorLocation(), Goal, 0.5f);
			if (NavSys->ProjectPointToNavigation(MidGoal, Projected, FVector(260.f, 260.f, 260.f)))
			{
				EffectiveGoal = Projected.Location;
				bGoalOnNav = true;
				Telemetry.MoveRecoveryFallbacks++;
			}
		}

		// Stall watchdog: a crowd move (accepted or failing) can still go nowhere (agent off the navmesh, empty tiles),
		// which used to leave enemies "Moving" at 0 cm/s with no error. Under MoveStallMinProgressCm of travel in
		// MoveStallWindowSec while far from the goal counts as a failed move: logged once, counted, and the agent
		// steers directly for one window before it tries the crowd path again.
		constexpr double MoveStallWindowSec = 1.5;
		constexpr float MoveStallMinProgressCm = 20.f;
		constexpr float MoveStallGoalSlackCm = 40.f;
		const FVector PawnLoc = MyPawn->GetActorLocation();
		const bool bFarFromGoal = FVector::Dist2D(PawnLoc, EffectiveGoal) > AcceptanceRadiusCm + MoveStallGoalSlackCm;
		if (Now - LastMoveCallTime > 0.3 || !bFarFromGoal)
		{
			StallAnchorLoc = PawnLoc;  // not a continuous move toward a far goal: restart the window
			StallAnchorTime = Now;
		}
		LastMoveCallTime = Now;
		if (Now < StallRecoveryUntil)
		{
			Telemetry.DirectMoveFallbackTicks++;
			if (bFarFromGoal)
			{
				MyPawn->AddMovementInput((EffectiveGoal - PawnLoc).GetSafeNormal2D(), 1.0f);
			}
			return;
		}
		if (Now - StallAnchorTime >= MoveStallWindowSec)
		{
			const float Progress = FVector::Dist2D(PawnLoc, StallAnchorLoc);
			StallAnchorLoc = PawnLoc;
			StallAnchorTime = Now;
			// Any path status: Review Build #2 agents (off the navmesh) had every crowd request fail, stayed Idle and still
			// barely moved on the old nudge, so the watchdog must not depend on the request being accepted.
			if (Progress < MoveStallMinProgressCm)
			{
				Telemetry.MoveStalls++;
				if (!bLoggedMoveStall)
				{
					bLoggedMoveStall = true;
					FNavLocation SelfProj;
					const bool bSelfOnNav = NavSys->ProjectPointToNavigation(PawnLoc, SelfProj, FVector(50.f, 50.f, 250.f));
					// Display, not Warning: tests that disable an enemy on purpose (AshenPIE.A15 hides it and turns off its collision) stall
					// too, and the fail-closed -Render gate counts warnings. The gate for real stalls is the review probe (MoveStalls).
					UE_LOG(LogAshenCombat, Display, TEXT("AAshenAIController '%s': move stalled (%.0f cm in %.1f s toward %s, pawn on navmesh: %s); treating it as failed and steering directly. Further stalls are counted in BrainTelemetry.MoveStalls."),
						*GetNameSafe(this), Progress, MoveStallWindowSec, *EffectiveGoal.ToCompactString(), bSelfOnNav ? TEXT("yes") : TEXT("NO"));
				}
				StopMovement();
				LastCrowdGoal = FVector(TNumericLimits<float>::Max());
				StallRecoveryUntil = Now + MoveStallWindowSec;
				return;
			}
		}

		const bool bGoalMoved = FVector::DistSquared2D(EffectiveGoal, LastCrowdGoal) > FMath::Square(60.f);
		const bool bStale = (Now - LastCrowdRequestTime) > 0.5;
		if (bGoalMoved || bStale || GetMoveStatus() == EPathFollowingStatus::Idle)
		{
			const EPathFollowingRequestResult::Type ReqResult = MoveToLocation(EffectiveGoal, AcceptanceRadiusCm, true, true, true, true, nullptr, true);
			if (ReqResult != EPathFollowingRequestResult::Failed)
			{
				LastCrowdGoal = EffectiveGoal;
				LastCrowdRequestTime = Now;
				Telemetry.CrowdMoveRequests++;
				// bAllowPartialPath walks to the nearest reachable point and stops there; record it so callers can stop
				// treating that point as a destination (MoveToSlot circles instead of parking at the path end).
				const UPathFollowingComponent* PFC = GetPathFollowingComponent();
				const FNavPathSharedPtr Path = PFC ? PFC->GetPath() : nullptr;
				if (Path.IsValid() && Path->IsPartial())
				{
					LastPartialPathTime = Now;
					Telemetry.PartialPathMoves++;
				}
				return;
			}

			// Request failed (e.g. disconnected island or tight crowd collision): try projecting toward Target, else nudge directly.
			Telemetry.MoveRecoveryFallbacks++;
			if (const AActor* TargetActor = CombatContext.Target.Get())
			{
				FNavLocation TargetProj;
				if (NavSys->ProjectPointToNavigation(TargetActor->GetActorLocation(), TargetProj, FVector(220.f, 220.f, 260.f)))
				{
					const EPathFollowingRequestResult::Type RetryRes = MoveToLocation(TargetProj.Location, AcceptanceRadiusCm, true, true, true, true, nullptr, true);
					if (RetryRes != EPathFollowingRequestResult::Failed)
					{
						LastCrowdGoal = TargetProj.Location;
						LastCrowdRequestTime = Now;
						Telemetry.CrowdMoveRequests++;
						return;
					}
				}
			}
			const FVector DirectDelta = EffectiveGoal - MyPawn->GetActorLocation();
			if (DirectDelta.Size2D() > AcceptanceRadiusCm)
			{
				MyPawn->AddMovementInput(DirectDelta.GetSafeNormal2D(), 1.0f);
			}
		}
		return;
	}

	// No NavMesh at all (headless NullRHI test worlds): steer directly. Logged once per controller.
	if (!bLoggedDirectMoveFallback)
	{
		bLoggedDirectMoveFallback = true;
		UE_LOG(LogAshenCombat, Log, TEXT("AAshenAIController '%s': no NavMesh in world '%s'; using direct-steer movement fallback."),
			*GetNameSafe(this), *GetNameSafe(World));
	}
	if (!bDirectMoveActive && GetMoveStatus() != EPathFollowingStatus::Idle)
	{
		StopMovement();
	}
	bDirectMoveActive = true;
	Telemetry.DirectMoveFallbackTicks++;
	const FVector ToGoal = Goal - MyPawn->GetActorLocation();
	if (ToGoal.Size2D() > AcceptanceRadiusCm)
	{
		MyPawn->AddMovementInput(ToGoal.GetSafeNormal2D(), 1.0f);
	}
}

bool AAshenAIController::HadRecentPartialPath(double WithinSec) const
{
	const UWorld* World = GetWorld();
	return World && World->GetTimeSeconds() - LastPartialPathTime <= WithinSec;
}

void AAshenAIController::UpdateTargetReachability(float DeltaTime, const FAshenPackSkirmishTuning& Tuning)
{
	FAshenAICombatContext& Ctx = CombatContext;
	Ctx.ReachCheckTimer -= DeltaTime;
	if (Ctx.ReachCheckTimer > 0.f)
	{
		return;
	}
	Ctx.ReachCheckTimer = Tuning.ReachCheckSec * AIRng.FRandRange(0.8f, 1.2f);  // jittered so a pack never queries on one frame
	const APawn* MyPawn = GetPawn();
	const AActor* Target = Ctx.Target.Get();
	UWorld* World = GetWorld();
	UNavigationSystemV1* NavSys = World ? FNavigationSystem::GetCurrent<UNavigationSystemV1>(World) : nullptr;
	const ANavigationData* NavData = NavSys ? NavSys->GetDefaultNavDataInstance(FNavigationSystem::DontCreate) : nullptr;
	if (!MyPawn || !Target || !NavData)
	{
		Ctx.bTargetUnreachable = false;  // no navmesh (headless tests): direct steering always "reaches"
		return;
	}
	FPathFindingQuery Query(this, *NavData, GetNavAgentLocation(), Target->GetActorLocation());
	Query.SetAllowPartialPaths(true);
	const FPathFindingResult Result = NavSys->FindPathSync(Query);
	bool bUnreachable = !Result.IsSuccessful() || !Result.Path.IsValid() || Result.IsPartial();
	if (!bUnreachable)
	{
		// A "full" path can still end on the floor under a target that stands on a ledge or a prop.
		const FVector End = Result.Path->GetEndLocation();
		const FVector TargetLoc = Target->GetActorLocation();
		bUnreachable = FVector::Dist2D(End, TargetLoc) > 150.f || FMath::Abs(End.Z - TargetLoc.Z) > 200.f;
	}
	if (bUnreachable)
	{
		Telemetry.UnreachableTargetChecks++;
	}
	Ctx.bTargetUnreachable = bUnreachable;
}

void AAshenAIController::FaceTargetLoosely(const AActor* Target, float DeltaTime, const FAshenPackSkirmishTuning& Tuning)
{
	APawn* MyPawn = GetPawn();
	if (!MyPawn || !Target)
	{
		return;
	}
	const FVector ToTarget = (Target->GetActorLocation() - MyPawn->GetActorLocation()).GetSafeNormal2D();
	if (ToTarget.IsNearlyZero())
	{
		return;
	}
	const float TargetYaw = ToTarget.Rotation().Yaw;
	float DesiredYaw = TargetYaw + CombatContext.FacingOffsetDeg;
	// Body follows the feet: turn part of the way toward the movement direction (sideways skitter while circling).
	const FVector Vel = MyPawn->GetVelocity();
	if (Vel.SizeSquared2D() > FMath::Square(60.f))
	{
		const float MoveDelta = FRotator::NormalizeAxis(Vel.Rotation().Yaw - TargetYaw);
		DesiredYaw += FMath::Clamp(MoveDelta * Tuning.MoveFacingWeight, -Tuning.MoveFacingMaxDeg, Tuning.MoveFacingMaxDeg);
	}
	if (AAshenEnemyCharacter* Enemy = Cast<AAshenEnemyCharacter>(MyPawn))
	{
		// Far off the loose facing at idle/prowl: a root-motion turn-in-place montage turns the body; don't spin the capsule
		// meanwhile. Measured against DesiredYaw (not the raw target yaw), which already sits up to offset + move bias off target.
		if (Enemy->IsTurningInPlace() || Enemy->TryStartTurnInPlace(DesiredYaw))
		{
			return;
		}
	}
	const FRotator NewRot = FMath::RInterpTo(MyPawn->GetActorRotation(), FRotator(0.f, DesiredYaw, 0.f), DeltaTime, Tuning.FacingInterpSpeed);
	MyPawn->SetActorRotation(NewRot);
	SetControlRotation(NewRot);
}

void AAshenAIController::FaceActorSmoothly(const AActor* Target, float DeltaTime, float InterpSpeed)
{
	APawn* MyPawn = GetPawn();
	if (!MyPawn || !Target)
	{
		return;
	}
	const FVector ToTarget = Target->GetActorLocation() - MyPawn->GetActorLocation();
	if (AAshenEnemyCharacter* Enemy = Cast<AAshenEnemyCharacter>(MyPawn))
	{
		if (!ToTarget.IsNearlyZero() && Enemy->TryStartTurnInPlace(ToTarget.Rotation().Yaw))
		{
			return;
		}
	}
	FaceDirectionSmoothly(ToTarget, DeltaTime, InterpSpeed);
}

void AAshenAIController::FaceDirectionSmoothly(const FVector& WorldDir2D, float DeltaTime, float InterpSpeed)
{
	APawn* MyPawn = GetPawn();
	if (!MyPawn)
	{
		return;
	}
	FVector Dir = WorldDir2D;
	Dir.Z = 0.f;
	const AAshenEnemyCharacter* Enemy = Cast<AAshenEnemyCharacter>(MyPawn);
	if (Dir.IsNearlyZero() || (Enemy && Enemy->IsTurningInPlace()))
	{
		return;
	}
	const FRotator NewRot = FMath::RInterpTo(MyPawn->GetActorRotation(), FRotator(0.f, Dir.Rotation().Yaw, 0.f), DeltaTime, InterpSpeed);
	MyPawn->SetActorRotation(NewRot);
	SetControlRotation(NewRot);
}
