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

	FTSTicker::FDelegateHandle TickHandle;
};
