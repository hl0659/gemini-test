// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AshenReviewManifest.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "AshenReviewSubsystem.generated.h"

class APlayerController;
class SWidget;
class UEnhancedInputComponent;
class UGameViewportClient;
class UInputAction;
class UInputMappingContext;
struct FInputActionInstance;

/**
 * Review hub for the packaged Review Build. Exists only when the game is launched with -ReviewHub (the desktop
 * shortcut passes it), so normal play never sees it.
 * - Reads Config/Review/review_manifest.json (AshenReviewManifest.h).
 * - Binds keys 1-9 (stations), 0 (hub) and I (hide/show the card) through its own Enhanced Input mapping context on each new PlayerController.
 * - A key OpenLevel()s the station map; after load it applies the lookdev preset (needs an AAshenLookDevRig in the
 *   map), the viewpoint and the allow-listed GameMode spawner call.
 * - Draws a Slate overlay on the game viewport (works under any GameMode/HUD): the station list in the hub, the
 *   station's Judge ONLY / Known broken lines elsewhere.
 * Unattended checks: -ReviewAutoStation=<0-9> presses that key once (Enhanced Input injection) when the hub is ready;
 * -ReviewShot=<file.png> takes one screenshot with UI a few seconds after the hub or station is ready;
 * -ReviewAutoHide presses I (hide the card) first.
 * -ReviewProbe: on a station with a "probe" block, samples every live enemy for the probe duration after READY (the player
 * pawn gets no input and stands still) and logs one `REVIEW_PROBE station=<id> pass=<0|1> ...` line plus
 * ReviewProbe_<id>.json next to the log. The idle player's vitals are refilled every 1 s so it outlives the pack.
 * Besides moving/engaging/grounding it grades posture every frame (mesh pitch, root-bone tilt, pelvis->head lean, head
 * height) and the pack every 0.1 s (nearest-neighbour spacing, crowding, stand-still time, yaw error to the player).
 * -ReviewFrames=<dir> saves a PNG every 0.05 s of game time while the probe runs (for an mp4); -ReviewFramesView=inspect takes
 * them from a fixed high external camera over the player (in-room under a ceiling) instead of the 1P camera;
 * -ReviewFramesSec=<s> sets the capture run's probe length.
 * -ReviewManifest=<file> reads that manifest instead of Config/Review/review_manifest.json (unattended checks only).
 * -ReviewDemo=advance walks the player at the nearest enemy for the whole probe (a player who walks into the pack).
 */
UCLASS(Config = Game)
class ASHENWORLD_API UAshenReviewSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** True when the command line holds -ReviewHub. */
	static bool IsReviewHubLaunch();

	/** GameMode UFUNCTION names a station may call ([/Script/AshenWorld.AshenReviewSubsystem] in DefaultGame.ini). */
	UPROPERTY(Config)
	TArray<FString> AllowedSpawners;

	/** Map that key 0 returns to; the shortcut opens it too. */
	UPROPERTY(Config)
	FString HubMap;

	/** Opens station Index (0-based) or the hub (INDEX_NONE). */
	void GoToStation(int32 Index);

	const FAshenReviewManifest& GetManifest() const { return Manifest; }
	int32 GetActiveStation() const { return ActiveStation; }

private:
	bool TickReview(float DeltaTime);
	void ResetForNewWorld(UWorld* World);
	void BindInput(APlayerController* PC);
	void OnReviewKey(const FInputActionInstance& Instance);
	void ApplyStation(UWorld* World);
	void RebuildOverlay();
	void RemoveOverlay();
	TSharedRef<SWidget> BuildHubPanel() const;
	TSharedRef<SWidget> BuildStationPanel() const;
	TSharedRef<SWidget> BuildHiddenPill() const;
	void ReportProblem(const FString& Message);
	void StartProbe(UWorld* World);
	void TickProbe(UWorld* World);
	void FinishProbe(UWorld* World);

	/** Per-enemy probe record (REVIEW_PROBE; UAshenReviewSubsystem::TickProbe). */
	struct FProbeCreature
	{
		TWeakObjectPtr<APawn> Pawn;
		FString Name;
		FVector StartLoc = FVector::ZeroVector;
		bool bStartOnNav = false;
		int32 StartAttacks = 0;
		int32 StartStalls = 0;
		int32 Attacks = 0;
		int32 Stalls = 0;
		int32 StartRangedHolds = 0;
		int32 RangedHolds = 0;       // ranged casts held back for friendly fire
		double OwnRangeCm = 0.0;     // archetype RangedCastMaxCm for casters, else 0 (melee uses the station's engage_cm)
		double MaxMovedCm = 0.0;
		double MinPlayerDistCm = TNumericLimits<double>::Max();
		double PeakSpeed = 0.0;
		double MaxFloorGapCm = 0.0;
		FString FloorGapAt;  // "<base actor>@<s>" for the largest gap (reporting only)
		double MaxPitchDeg = 0.0;
		double MinHeadHeightCm = TNumericLimits<double>::Max();
		int32 GroundSamples = 0;
		int32 Samples = 0;
		bool bLost = false;
		bool bSeenDefeated = false;  // defeated during the probe (a corpse cleaned up later is not "lost")
		FName HeadBone = NAME_None;
		FString HeadMinMontage;   // montage playing at the lowest head sample (None = locomotion)
		double HeadMinTimeS = 0.0;
		bool bHeadMinStaggered = false;
		// Posture, sampled every frame outside knockdown/ragdoll/death (the 0.1 s sample misses a 0.3 s dive):
		FName PelvisBone = NAME_None;
		int32 RootBoneIndex = INDEX_NONE;
		FQuat RootRefQuat = FQuat::Identity;   // root bone component-space rotation in the reference pose
		double MaxRootTiltDeg = 0.0;           // root bone up-axis tilt vs its reference pose (a clip that rolls the whole body)
		double MaxBodyPitchDeg = 0.0;          // pelvis->head lean from vertical
		FString BodyPitchMontage;
		double BodyPitchTimeS = 0.0;
		FString PitchMontage;                  // montage at the largest mesh pitch / root tilt
		// Pack behaviour (aggroed, not attacking/staggered/down/casting), sampled every 0.1 s:
		int32 PackSamples = 0;
		double IdleRunSec = 0.0;               // current continuous stand-still time
		double MaxIdleSec = 0.0;
		FString MaxIdleTask;                   // brain task during the longest stand-still
		TArray<double> FacingErrDeg;
		TArray<double> NearestCm;
		// Who hit this creature (FAshenMeleeHitInfo::Attacker, classed by AshenReviewProbe::HitSource), and the last hit
		// before it was defeated.
		TMap<FString, int32> HitsBySource;
		FString LastHitSource;
		FString KilledBy;
	};
	/** Posture sample for one creature (every probe tick). */
	void SampleProbePosture(UWorld* World, FProbeCreature& C, double Now);
	/** Pack spacing / idle / facing sample over all probe creatures (every 0.1 s). */
	void SampleProbePack(UWorld* World, const APawn* Player, double DeltaSec);
	TArray<double> ProbeSpacingCm;    // nearest-neighbour distance per eligible creature per sample
	TArray<int32> ProbeCrowded;       // eligible creatures with a neighbour inside crowd_radius_cm, per sample
	TArray<double> ProbeFacingDeg;    // |yaw error to the player| per eligible creature per sample
	TArray<int32> ProbeEngagerCounts;  // pack skirmish engage claims held at each 0.1 s pack sample
	TMap<FString, int32> ProbeCrowdedByState;  // crowded samples by the crowded creature's brain state (reporting only)
	int32 ProbeExcludedCreatures = 0; // enemies outside creature_radius_cm / sight at the first sample
	// Player start at the first sample (spawn_max_slope_deg / spawn_min_enemy_cm): floor slope under the player and the
	// nearest living enemy in any room (RB3: the mini-dungeon start was inside the pack, with a stair landing behind).
	double ProbeSpawnSlopeDeg = -1.0;          // -1 = no floor under the player
	double ProbeSpawnEnemyMinCm = -1.0;        // -1 = no living enemy
	FString ProbeSpawnNearest;
	double ProbeLastPackSampleSeconds = 0.0;

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> MappingContext;

	/** [0] = key 0 (hub), [1..9] = keys 1-9 (stations), [HideKeyIndex] = I (hide/show the card). */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInputAction>> KeyActions;

	UPROPERTY(Transient)
	TObjectPtr<UEnhancedInputComponent> InputComponent;

	FAshenReviewManifest Manifest;
	TArray<FString> ManifestErrors;
	/** Problems found while setting up the current station (shown on the overlay and logged as errors). */
	TArray<FString> StationProblems;

	TWeakObjectPtr<UWorld> CurrentWorld;
	TWeakObjectPtr<APlayerController> BoundController;
	TWeakObjectPtr<UGameViewportClient> OverlayViewport;
	TSharedPtr<SWidget> Overlay;

	static constexpr int32 HideKeyIndex = 10;
	bool bPanelHidden = false;  // survives station changes, so a hidden card stays hidden

	int32 ActiveStation = INDEX_NONE;
	int32 PendingStation = INDEX_NONE;
	bool bStationReady = false;
	double WorldStartSeconds = 0.0;
	double ReadySeconds = 0.0;
	double TravelStartSeconds = 0.0;  // set by GoToStation; the READY log line reports load time from here

	int32 AutoStation = INDEX_NONE;  // -ReviewAutoStation: key index 0-9, pressed once from the hub
	bool bAutoStationDone = false;
	FString ShotPath;                // -ReviewShot
	bool bShotTaken = false;
	bool bAutoHide = false;          // -ReviewAutoHide: press I once where the run settles (before the shot)
	bool bAutoHideDone = false;

	bool bProbeArmed = false;        // -ReviewProbe
	bool bProbeRunning = false;
	bool bProbeDone = false;
	double ProbeStartGameSeconds = 0.0;
	double ProbeNextSampleGameSeconds = 0.0;
	TArray<FProbeCreature> ProbeCreatures;
	TArray<FString> ProbeProblems;
	FString FramesDir;               // -ReviewFrames
	int32 FrameIndex = 0;
	bool bFramesInspect = false;     // -ReviewFramesView=inspect: frames from a fixed external camera instead of 1P
	double NextRefillGameSeconds = 0.0;
	double NextFrameSeconds = 0.0;
	FString AudioWavPath;            // -ReviewAudio=<file.wav>: record the game's master submix during the probe (needs sound on)
	bool bAudioRecording = false;
	FString DemoName;                // -ReviewDemo=move|taps|fireball|heavy|advance: scripted player input during the probe
	bool bDemoFireballDone = false;
	double DemoNextHeavySeconds = 0.0;
	int32 DemoDodges = 0;
	void TickDemo(UWorld* World);

	FTSTicker::FDelegateHandle TickHandle;
};
