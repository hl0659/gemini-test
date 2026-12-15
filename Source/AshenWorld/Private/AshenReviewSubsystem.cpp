// Copyright Ashen Spire. All Rights Reserved.

#include "AshenReviewSubsystem.h"

#include "AshenAIController.h"
#include "AshenAudioSubsystem.h"
#include "AshenSkillComponent.h"
#include "AshenSkillDataAsset.h"
#include "AudioMixerBlueprintLibrary.h"
#include "AshenCharacter.h"
#include "AshenAttributeSet.h"
#include "AshenCombatComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "AshenEnemyArchetype.h"
#include "AshenEnemyCharacter.h"
#include "AshenHUD.h"
#include "AshenLookDevRig.h"
#include "AshenWorldModule.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Dom/JsonObject.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformOutputDevices.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "NavigationSystem.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "NavMesh/RecastNavMesh.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Styling/CoreStyle.h"
#include "UnrealClient.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace AshenReviewUI
{
	constexpr double PawnWaitSeconds = 15.0;   // a map without a possessed pawn is set up anyway after this
	constexpr double SettleSeconds = 1.0;      // let GameMode BeginPlay work (dungeon build, arena reset) finish first
	constexpr double AutoPressDelay = 2.0;
	constexpr double ShotDelay = 4.0;
	constexpr int32 OverlayZOrder = 80;        // under the lookdev panel (90/100)

	constexpr float PanelWidth = 430.f;
	constexpr float PanelTop = 140.f;          // Slate units; clears the HUD currency strip, lookdev pill and MiniDungeon expedition box
	const FLinearColor Panel(0.015f, 0.015f, 0.02f, 0.80f);
	const FLinearColor Edge(0.36f, 0.27f, 0.14f, 0.90f);   // 1 px dark-amber edge so the card reads over dark stone
	const FLinearColor TitleColor(0.96f, 0.93f, 0.86f, 1.f);
	const FLinearColor BodyColor(0.86f, 0.85f, 0.82f, 1.f);
	const FLinearColor DimColor(0.60f, 0.60f, 0.62f, 1.f);
	const FLinearColor JudgeColor(1.00f, 0.78f, 0.35f, 1.f);
	const FLinearColor BrokenColor(0.95f, 0.47f, 0.40f, 1.f);
	const FLinearColor ProblemColor(1.00f, 0.30f, 0.25f, 1.f);

	TSharedRef<STextBlock> Text(const FString& S, int32 Size, const FLinearColor& Color, bool bBold = false)
	{
		return SNew(STextBlock)
			.Text(FText::FromString(S))
			.Font(FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size))
			.ColorAndOpacity(FSlateColor(Color))
			.ShadowOffset(FVector2D(1.f, 1.f))
			.AutoWrapText(true);
	}

	void AddLine(const TSharedRef<SVerticalBox>& Box, const TSharedRef<SWidget>& W, float Top = 2.f)
	{
		Box->AddSlot().AutoHeight().Padding(0.f, Top, 0.f, 0.f)[W];
	}

	FString MapShortName(const FString& Map)
	{
		return FPackageName::GetShortName(Map);
	}
}

namespace AshenReviewProbe { int32 LogNavEvidence(UWorld* World, const FString& StationId); }  // behaviour probe section below

bool UAshenReviewSubsystem::IsReviewHubLaunch()
{
	return FParse::Param(FCommandLine::Get(), TEXT("ReviewHub"));
}

bool UAshenReviewSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return IsReviewHubLaunch() && Super::ShouldCreateSubsystem(Outer);
}

void UAshenReviewSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	FString Path = AshenReview::GetManifestPath();
	FParse::Value(FCommandLine::Get(), TEXT("ReviewManifest="), Path);
	if (AshenReview::LoadManifestFile(Path, Manifest, ManifestErrors))
	{
		UE_LOG(LogAshenWorld, Log, TEXT("[ReviewHub] manifest %s: %d station(s), build '%s'"), *Path, Manifest.Stations.Num(), *Manifest.Build);
	}
	for (const FString& E : ManifestErrors)
	{
		UE_LOG(LogAshenWorld, Error, TEXT("[ReviewHub] %s"), *E);
	}
	if (HubMap.IsEmpty())
	{
		UE_LOG(LogAshenWorld, Error, TEXT("[ReviewHub] HubMap is not set in [/Script/AshenWorld.AshenReviewSubsystem]"));
	}

	MappingContext = NewObject<UInputMappingContext>(this, TEXT("IMC_AshenReviewHub"));
	// [0..9] = number keys, [10] = I (hide/show the card; F1 is the engine's wireframe debug key in Development builds).
	static const FKey Keys[11] = { EKeys::Zero, EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six,
		EKeys::Seven, EKeys::Eight, EKeys::Nine, EKeys::I };
	for (int32 i = 0; i < 11; ++i)
	{
		UInputAction* Action = NewObject<UInputAction>(this, *FString::Printf(TEXT("IA_AshenReview_%d"), i));
		KeyActions.Add(Action);
		MappingContext->MapKey(Action, Keys[i]);
	}

	int32 Auto = INDEX_NONE;
	if (FParse::Value(FCommandLine::Get(), TEXT("ReviewAutoStation="), Auto) && Auto >= 0 && Auto <= 9) { AutoStation = Auto; }
	FParse::Value(FCommandLine::Get(), TEXT("ReviewShot="), ShotPath);
	bAutoHide = FParse::Param(FCommandLine::Get(), TEXT("ReviewAutoHide"));
	bProbeArmed = FParse::Param(FCommandLine::Get(), TEXT("ReviewProbe"));
	FParse::Value(FCommandLine::Get(), TEXT("ReviewFrames="), FramesDir);
	FString FramesView;
	FParse::Value(FCommandLine::Get(), TEXT("ReviewFramesView="), FramesView);
	bFramesInspect = FramesView.Equals(TEXT("inspect"), ESearchCase::IgnoreCase);
	FParse::Value(FCommandLine::Get(), TEXT("ReviewAudio="), AudioWavPath);
	FParse::Value(FCommandLine::Get(), TEXT("ReviewDemo="), DemoName);
	// -ReviewFramesSec=<s>: a capture run records that long instead of the station's probe length (graded over it too).
	float FramesSec = 0.f;
	if (!FramesDir.IsEmpty() && FParse::Value(FCommandLine::Get(), TEXT("ReviewFramesSec="), FramesSec) && FramesSec > 0.f)
	{
		for (FAshenReviewStation& Station : Manifest.Stations) { Station.Probe.DurationSec = FramesSec; }
		UE_LOG(LogAshenWorld, Display, TEXT("[ReviewHub] capture run: probe length %.1f s on every station (-ReviewFramesSec)"), FramesSec);
	}

	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UAshenReviewSubsystem::TickReview), 0.0f);
	UE_LOG(LogAshenWorld, Log, TEXT("[ReviewHub] active (hub %s, %d allow-listed spawner(s))"), *HubMap, AllowedSpawners.Num());
}

void UAshenReviewSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	RemoveOverlay();
	Super::Deinitialize();
}

void UAshenReviewSubsystem::GoToStation(int32 Index)
{
	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	if (!World) { return; }
	if (Index != INDEX_NONE && !Manifest.Stations.IsValidIndex(Index))
	{
		UE_LOG(LogAshenWorld, Warning, TEXT("[ReviewHub] key %d: this build has no station %d"), Index + 1, Index + 1);
		return;
	}
	const FString Map = (Index == INDEX_NONE) ? HubMap : Manifest.Stations[Index].Map;
	PendingStation = Index;
	TravelStartSeconds = FPlatformTime::Seconds();
	UE_LOG(LogAshenWorld, Log, TEXT("[ReviewHub] opening %s (%s)"),
		Index == INDEX_NONE ? TEXT("hub") : *FString::Printf(TEXT("station %d '%s'"), Index + 1, *Manifest.Stations[Index].Id), *Map);
	UGameplayStatics::OpenLevel(World, FName(*Map), true);
}

void UAshenReviewSubsystem::OnReviewKey(const FInputActionInstance& Instance)
{
	const int32 KeyIndex = KeyActions.IndexOfByKey(Instance.GetSourceAction());
	if (KeyIndex == INDEX_NONE) { return; }
	if (KeyIndex == HideKeyIndex)
	{
		bPanelHidden = !bPanelHidden;
		UE_LOG(LogAshenWorld, Log, TEXT("[ReviewHub] review card %s"), bPanelHidden ? TEXT("hidden") : TEXT("shown"));
		RebuildOverlay();
		return;
	}
	GoToStation(KeyIndex == 0 ? INDEX_NONE : KeyIndex - 1);
}

void UAshenReviewSubsystem::ResetForNewWorld(UWorld* World)
{
	RemoveOverlay();
	CurrentWorld = World;
	BoundController.Reset();
	StationProblems.Reset();
	bStationReady = false;
	bProbeRunning = false;
	bProbeDone = false;
	ProbeCreatures.Reset();
	WorldStartSeconds = FPlatformTime::Seconds();

	const FString Loaded = UWorld::RemovePIEPrefix(World->GetOutermost()->GetName());
	ActiveStation = INDEX_NONE;
	if (PendingStation != INDEX_NONE)
	{
		const FAshenReviewStation& S = Manifest.Stations[PendingStation];
		if (Loaded.Equals(S.Map, ESearchCase::IgnoreCase)) { ActiveStation = PendingStation; }
		else { ReportProblem(FString::Printf(TEXT("station %d expected map %s but %s loaded"), PendingStation + 1, *S.Map, *Loaded)); }
	}
	else if (!Loaded.Equals(HubMap, ESearchCase::IgnoreCase))
	{
		UE_LOG(LogAshenWorld, Warning, TEXT("[ReviewHub] %s is neither the hub nor a station map; showing the station list"), *Loaded);
	}
	PendingStation = INDEX_NONE;
	RebuildOverlay();
}

void UAshenReviewSubsystem::BindInput(APlayerController* PC)
{
	BoundController = PC;
	UEnhancedInputLocalPlayerSubsystem* EIS = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer());
	if (!EIS)
	{
		ReportProblem(TEXT("no Enhanced Input subsystem on the local player; keys 0-9 will not work"));
		return;
	}
	if (!EIS->HasMappingContext(MappingContext)) { EIS->AddMappingContext(MappingContext, 100); }

	InputComponent = NewObject<UEnhancedInputComponent>(PC, TEXT("AshenReviewInput"));
	InputComponent->RegisterComponent();
	for (UInputAction* Action : KeyActions)
	{
		InputComponent->BindAction(Action, ETriggerEvent::Started, this, &UAshenReviewSubsystem::OnReviewKey);
	}
	PC->PushInputComponent(InputComponent);
	UE_LOG(LogAshenWorld, Log, TEXT("[ReviewHub] keys 0-9 bound on %s"), *PC->GetName());
}

bool UAshenReviewSubsystem::TickReview(float DeltaTime)
{
	UGameInstance* GI = GetGameInstance();
	UWorld* World = GI ? GI->GetWorld() : nullptr;
	if (!World || !World->HasBegunPlay()) { return true; }
	if (World != CurrentWorld.Get()) { ResetForNewWorld(World); }

	APlayerController* PC = GI->GetFirstLocalPlayerController(World);
	if (!PC) { return true; }
	if (PC != BoundController.Get()) { BindInput(PC); }
	if (!Overlay.IsValid()) { RebuildOverlay(); }

	const double Now = FPlatformTime::Seconds();
	if (!bStationReady)
	{
		const bool bPawn = PC->GetPawn() != nullptr;
		if (!bPawn && Now - WorldStartSeconds < AshenReviewUI::PawnWaitSeconds) { return true; }
		if (Now - WorldStartSeconds < AshenReviewUI::SettleSeconds) { return true; }
		if (ActiveStation != INDEX_NONE) { ApplyStation(World); }
		if (ActiveStation != INDEX_NONE)
		{
			// Review stations show only the subject: the controls legend and test-room banner must be off.
			if (const AAshenHUD* HUD = Cast<AAshenHUD>(PC->GetHUD()); HUD && HUD->AreDevOverlaysShown())
			{
				ReportProblem(TEXT("developer HUD overlays (controls legend / test-room banner) are showing on a review station"));
			}
		}
		if (bProbeArmed && ActiveStation != INDEX_NONE && !Manifest.Stations[ActiveStation].bHasProbe)
		{
			// Stations without a probe still get the nav evidence; a zero-size nav volume is a setup problem.
			if (const int32 Zero = AshenReviewProbe::LogNavEvidence(World, Manifest.Stations[ActiveStation].Id))
			{
				ReportProblem(FString::Printf(TEXT("%d NavMeshBoundsVolume(s) with zero-size bounds (no navmesh can be built)"), Zero));
			}
		}
		bStationReady = true;
		ReadySeconds = Now;
		const double LoadSeconds = TravelStartSeconds > 0.0 ? Now - TravelStartSeconds : Now - WorldStartSeconds;
		UE_LOG(LogAshenWorld, Log, TEXT("[ReviewHub] READY %s on %s in %.1f s (%d problem(s))"),
			ActiveStation == INDEX_NONE ? TEXT("hub") : *FString::Printf(TEXT("station %d '%s'"), ActiveStation + 1, *Manifest.Stations[ActiveStation].Id),
			*UWorld::RemovePIEPrefix(World->GetOutermost()->GetName()), LoadSeconds, StationProblems.Num());
		RebuildOverlay();
	}
	if (bProbeArmed && !bProbeDone && ActiveStation != INDEX_NONE && Manifest.Stations[ActiveStation].bHasProbe)
	{
		if (!bProbeRunning) { StartProbe(World); }
		TickProbe(World);
	}

	// Unattended checks: press a key once from the hub, then take one screenshot where the run settles.
	if (AutoStation != INDEX_NONE && !bAutoStationDone && ActiveStation == INDEX_NONE && Now - ReadySeconds >= AshenReviewUI::AutoPressDelay)
	{
		bAutoStationDone = true;
		if (UEnhancedInputLocalPlayerSubsystem* EIS = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
		{
			const UInputAction* Action = KeyActions[AutoStation];
			const TArray<FKey> Mapped = EIS->QueryKeysMappedToAction(Action);
			UE_LOG(LogAshenWorld, Log, TEXT("[ReviewHub] auto-press key %d (mapped keys: %s)"), AutoStation,
				Mapped.Num() ? *Mapped[0].ToString() : TEXT("none"));
			if (Mapped.Num() == 0) { ReportProblem(FString::Printf(TEXT("key %d is not mapped (review mapping context missing)"), AutoStation)); }
			EIS->InjectInputForAction(Action, FInputActionValue(true), {}, {});
		}
		return true;
	}
	const bool bAutoPending = AutoStation != INDEX_NONE && AutoStation != 0 && ActiveStation == INDEX_NONE;
	if (bAutoHide && !bAutoHideDone && !bAutoPending && Now - ReadySeconds >= AshenReviewUI::AutoPressDelay)
	{
		bAutoHideDone = true;
		if (UEnhancedInputLocalPlayerSubsystem* EIS = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
		{
			const TArray<FKey> Mapped = EIS->QueryKeysMappedToAction(KeyActions[HideKeyIndex]);
			UE_LOG(LogAshenWorld, Log, TEXT("[ReviewHub] auto-press hide key (mapped keys: %s)"), Mapped.Num() ? *Mapped[0].ToString() : TEXT("none"));
			if (Mapped.Num() == 0) { ReportProblem(TEXT("hide key is not mapped (review mapping context missing)")); }
			EIS->InjectInputForAction(KeyActions[HideKeyIndex], FInputActionValue(true), {}, {});
		}
		return true;
	}
	if (!ShotPath.IsEmpty() && !bShotTaken && !bAutoPending && Now - ReadySeconds >= AshenReviewUI::ShotDelay)
	{
		bShotTaken = true;
		FScreenshotRequest::RequestScreenshot(ShotPath, /*bShowUI*/ true, /*bAddFilenameSuffix*/ false);
		UE_LOG(LogAshenWorld, Log, TEXT("[ReviewHub] screenshot requested: %s"), *ShotPath);
	}
	return true;
}

void UAshenReviewSubsystem::ApplyStation(UWorld* World)
{
	const FAshenReviewStation& S = Manifest.Stations[ActiveStation];
	AAshenLookDevRig* Rig = nullptr;
	for (TActorIterator<AAshenLookDevRig> It(World); It; ++It) { Rig = *It; break; }

	if (!S.LookDevPreset.IsEmpty())
	{
		if (!Rig) { ReportProblem(FString::Printf(TEXT("preset '%s' needs an AAshenLookDevRig in %s"), *S.LookDevPreset, *S.Map)); }
		else if (!Rig->SelectPresetById(S.LookDevPreset)) { ReportProblem(FString::Printf(TEXT("lookdev preset '%s' not found"), *S.LookDevPreset)); }
		else { Rig->SetRivalAIFrozen(true); }  // lighting stations: rivals stand still instead of attacking the camera
	}

	if (S.Viewpoint.Kind == FAshenReviewViewpoint::EKind::LookDev)
	{
		const int32 Index = AAshenLookDevRig::FindViewpointIndexByName(S.Viewpoint.LookDevName);
		if (Index == INDEX_NONE) { ReportProblem(FString::Printf(TEXT("unknown lookdev viewpoint '%s'"), *S.Viewpoint.LookDevName)); }
		else if (!Rig) { ReportProblem(FString::Printf(TEXT("viewpoint '%s' needs an AAshenLookDevRig in %s"), *S.Viewpoint.LookDevName, *S.Map)); }
		else { Rig->WarpPlayerToViewpoint(Index); }
	}
	else if (S.Viewpoint.Kind == FAshenReviewViewpoint::EKind::Transform)
	{
		APlayerController* PC = World->GetFirstPlayerController();
		APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		if (!Pawn) { ReportProblem(TEXT("viewpoint: no possessed pawn to move")); }
		else
		{
			Pawn->SetActorLocationAndRotation(S.Viewpoint.Location, FRotator(0.f, S.Viewpoint.Rotation.Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
			PC->SetControlRotation(S.Viewpoint.Rotation);
		}
	}

	if (S.bHasSpawner)
	{
		FString Error;
		if (!AshenReview::CallSpawner(World->GetAuthGameMode(), S.Spawner, AllowedSpawners, Error)) { ReportProblem(Error); }
		else { UE_LOG(LogAshenWorld, Log, TEXT("[ReviewHub] spawner %s called"), *S.Spawner.Function); }
	}
}

void UAshenReviewSubsystem::ReportProblem(const FString& Message)
{
	UE_LOG(LogAshenWorld, Error, TEXT("[ReviewHub] %s"), *Message);
	StationProblems.Add(Message);
}

void UAshenReviewSubsystem::RemoveOverlay()
{
	if (Overlay.IsValid() && OverlayViewport.IsValid())
	{
		OverlayViewport->RemoveViewportWidgetContent(Overlay.ToSharedRef());
	}
	Overlay.Reset();
	OverlayViewport.Reset();
}

void UAshenReviewSubsystem::RebuildOverlay()
{
	RemoveOverlay();
	UGameViewportClient* Viewport = GetGameInstance() ? GetGameInstance()->GetGameViewportClient() : nullptr;
	if (!Viewport || !FApp::CanEverRender()) { return; }

	Overlay = SNew(SBox)
		.HAlign(HAlign_Right)
		.VAlign(VAlign_Top)
		.Padding(FMargin(0.f, AshenReviewUI::PanelTop, 28.f, 0.f))
		[
			SNew(SBox)
			.WidthOverride(bPanelHidden ? FOptionalSize() : FOptionalSize(AshenReviewUI::PanelWidth))
			[
				SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(AshenReviewUI::Edge)
				.Padding(1.f)
				[
					SNew(SBorder)
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor(AshenReviewUI::Panel)
					.Padding(bPanelHidden ? FMargin(12.f, 6.f) : FMargin(20.f, 16.f))
					[
						bPanelHidden ? BuildHiddenPill() : (ActiveStation == INDEX_NONE ? BuildHubPanel() : BuildStationPanel())
					]
				]
			]
		];
	Viewport->AddViewportWidgetContent(Overlay.ToSharedRef(), AshenReviewUI::OverlayZOrder);
	OverlayViewport = Viewport;
}

TSharedRef<SWidget> UAshenReviewSubsystem::BuildHubPanel() const
{
	using namespace AshenReviewUI;
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	AddLine(Box, Text(TEXT("ASHEN SPIRE REVIEW"), 22, TitleColor, true), 0.f);
	if (!Manifest.Build.IsEmpty()) { AddLine(Box, Text(Manifest.Build, 12, DimColor)); }
	AddLine(Box, Text(TEXT("Press a number to open a station."), 14, BodyColor), 12.f);
	for (int32 i = 0; i < Manifest.Stations.Num(); ++i)
	{
		const FAshenReviewStation& S = Manifest.Stations[i];
		AddLine(Box,
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 12.f, 0.f)[Text(FString::Printf(TEXT("[%d]"), i + 1), 16, JudgeColor, true)]
			+ SHorizontalBox::Slot().FillWidth(1.f)[Text(S.Title, 16, TitleColor)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(12.f, 3.f, 0.f, 0.f)[Text(MapShortName(S.Map), 11, DimColor)],
			8.f);
	}
	for (const FString& E : ManifestErrors) { AddLine(Box, Text(TEXT("Manifest: ") + E, 13, ProblemColor), 6.f); }
	for (const FString& E : StationProblems) { AddLine(Box, Text(E, 13, ProblemColor), 6.f); }
	AddLine(Box, Text(TEXT("[0] Back to this hub from any station     [I] Hide"), 12, DimColor), 14.f);
	return Box;
}

TSharedRef<SWidget> UAshenReviewSubsystem::BuildHiddenPill() const
{
	TSharedRef<STextBlock> Pill = AshenReviewUI::Text(TEXT("[I] Show review card     [0] Hub"), 12, AshenReviewUI::DimColor);
	Pill->SetAutoWrapText(false);  // the pill has no fixed width; wrapping would split "[0] Hub"
	return Pill;
}

TSharedRef<SWidget> UAshenReviewSubsystem::BuildStationPanel() const
{
	using namespace AshenReviewUI;
	const FAshenReviewStation& S = Manifest.Stations[ActiveStation];
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	AddLine(Box, Text(FString::Printf(TEXT("STATION %d OF %d  |  %s"), ActiveStation + 1, Manifest.Stations.Num(), *MapShortName(S.Map)), 12, DimColor), 0.f);
	AddLine(Box, Text(S.Title, 22, TitleColor, true), 4.f);
	if (!bStationReady) { AddLine(Box, Text(TEXT("Setting up..."), 14, DimColor), 8.f); }
	AddLine(Box, Text(TEXT("JUDGE ONLY"), 14, JudgeColor, true), 12.f);
	for (const FString& L : S.JudgeOnly) { AddLine(Box, Text(TEXT("-  ") + L, 15, BodyColor)); }
	if (S.KnownBroken.Num() > 0)
	{
		AddLine(Box, Text(TEXT("KNOWN BROKEN (ignore)"), 14, BrokenColor, true), 12.f);
		for (const FString& L : S.KnownBroken) { AddLine(Box, Text(TEXT("-  ") + L, 15, BodyColor)); }
	}
	if (!S.Notes.IsEmpty()) { AddLine(Box, Text(S.Notes, 13, DimColor), 12.f); }
	for (const FString& E : StationProblems) { AddLine(Box, Text(TEXT("Setup problem: ") + E, 13, ProblemColor), 6.f); }
	AddLine(Box, Text(TEXT("[0] Hub     [1-9] Other stations     [I] Hide"), 12, DimColor), 14.f);
	return Box;
}

// --- Behaviour probe (-ReviewProbe) ---------------------------------------------------------------------------------
// READY only proves the spawner ran. The probe proves the creatures behave: each one moved, closed on the player (or
// attacked), started on the navmesh, and stayed on its feet. Fails closed: a missing head bone, a missing AI controller,
// fewer creatures than expected or a creature that vanished all fail the station.

namespace AshenReviewProbe
{
	/** "player", "<archetype>:melee" / "<archetype>:spell" for enemies (a goblin hit by a packmate or a shaman), else the class. */
	FString HitSource(const FAshenMeleeHitInfo& Info, const UWorld* World)
	{
		const AActor* Attacker = Info.Attacker.Get();
		if (!Attacker)
		{
			return TEXT("unknown");
		}
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		if (PC && Attacker == PC->GetPawn())
		{
			return TEXT("player");
		}
		if (const AAshenEnemyCharacter* E = Cast<AAshenEnemyCharacter>(Attacker))
		{
			const AAshenAIController* AI = Cast<AAshenAIController>(E->GetController());
			const UAshenEnemyArchetype* Arch = AI ? AI->GetArchetype() : nullptr;
			return (Arch ? Arch->GetName() : FString(TEXT("enemy"))) + (Info.bIsMagical ? TEXT(":spell") : TEXT(":melee"));
		}
		return Attacker->GetClass()->GetName();
	}

	constexpr double SampleSeconds = 0.1;
	constexpr double FrameSeconds = 1.0 / 30.0;   // frame runs: one 1/30 s sim step per frame (the offline audio device renders one tick of audio per frame)
	constexpr double RefillSeconds = 1.0;   // the idle player would otherwise die mid-probe and the pack would stop
	constexpr double StillSpeedCmS = 25.0;  // slower than this counts as standing still (max_idle_s)

	/** First bone whose name contains Fragment (case-insensitive), skipping twist/IK/virtual helpers. */
	FName FindBoneLike(USkeletalMeshComponent* Mesh, const TCHAR* Fragment)
	{
		if (!Mesh) { return NAME_None; }
		TArray<FName> Bones;
		Mesh->GetBoneNames(Bones);
		for (const FName& B : Bones) { if (B.ToString().Equals(Fragment, ESearchCase::IgnoreCase)) { return B; } }
		for (const FName& B : Bones)
		{
			const FString S = B.ToString();
			if (S.Contains(Fragment, ESearchCase::IgnoreCase) && !S.Contains(TEXT("twist")) && !S.StartsWith(TEXT("ik_")) && !S.StartsWith(TEXT("VB "))) { return B; }
		}
		return NAME_None;
	}

	/** Q-quantile (0..1) of Values, nearest-rank on a sorted copy; 0 for an empty list. */
	double Quantile(TArray<double> Values, double Q)
	{
		if (Values.Num() == 0) { return 0.0; }
		Values.Sort();
		return Values[FMath::Clamp(FMath::FloorToInt32(Q * (Values.Num() - 1) + 0.5), 0, Values.Num() - 1)];
	}

	FString JsonPathFor(const FString& StationId)
	{
		const FString LogFile = FPlatformOutputDevices::GetAbsoluteLogFilename();
		const FString Dir = LogFile.IsEmpty() ? FPaths::ProjectLogDir() : FPaths::GetPath(LogFile);
		return FPaths::Combine(Dir, FString::Printf(TEXT("ReviewProbe_%s.json"), *StationId));
	}

	FName FindHeadBone(USkeletalMeshComponent* Mesh)
	{
		if (!Mesh) { return NAME_None; }
		TArray<FName> Bones;
		Mesh->GetBoneNames(Bones);
		for (const FName& B : Bones) { if (B.ToString().Equals(TEXT("head"), ESearchCase::IgnoreCase)) { return B; } }
		for (const FName& B : Bones)
		{
			const FString S = B.ToString();
			if (S.Contains(TEXT("head"), ESearchCase::IgnoreCase) && !S.Contains(TEXT("end"), ESearchCase::IgnoreCase)) { return B; }
		}
		return NAME_None;
	}

	/**
	 * Logs REVIEW_PROBE_NAV (nav data, tile capacity, every NavMeshBoundsVolume's runtime bounds) and returns how many
	 * volumes have zero-size bounds. Review Build #2: the cooked L_CombatTestRoom volume had size 0, so the baked tiles
	 * were dropped ("Recreating dtNavMesh ... calculated required (3, 2 bits)") and no enemy could path.
	 */
	int32 LogNavEvidence(UWorld* World, const FString& StationId)
	{
		UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
		FString Volumes;
		int32 Zero = 0;
		for (TActorIterator<ANavMeshBoundsVolume> It(World); It; ++It)
		{
			const FBox B = It->GetComponentsBoundingBox(true);
			Zero += (!B.IsValid || B.GetSize().GetMin() < 1.0) ? 1 : 0;
			Volumes += FString::Printf(TEXT("%s[%s size=%s] "), *It->GetName(), *B.GetCenter().ToCompactString(), *B.GetSize().ToCompactString());
		}
		const ANavigationData* NavData = NavSys ? NavSys->GetDefaultNavDataInstance(FNavigationSystem::DontCreate) : nullptr;
		const ARecastNavMesh* Recast = Cast<ARecastNavMesh>(NavData);
		UE_LOG(LogAshenWorld, Display, TEXT("REVIEW_PROBE_NAV station=%s navdata=%d tile_capacity=%d zero_volumes=%d volumes=%s"),
			*StationId, NavData ? 1 : 0, Recast ? Recast->GetNavMeshTilesCount() : -1, Zero, Volumes.IsEmpty() ? TEXT("none") : *Volumes);
		return Zero;
	}

	int32 AttacksStarted(const FAshenAIBrainTelemetry& T)
	{
		return T.MeleeAttacksStarted + T.GapCloserAttacksStarted + T.RangedCastsStarted;
	}
}

void UAshenReviewSubsystem::StartProbe(UWorld* World)
{
	const FAshenReviewStation& S = Manifest.Stations[ActiveStation];
	bProbeRunning = true;
	ProbeCreatures.Reset();
	ProbeProblems.Reset();
	ProbeStartGameSeconds = World->GetTimeSeconds();
	ProbeNextSampleGameSeconds = ProbeStartGameSeconds;
	ProbeLastPackSampleSeconds = ProbeStartGameSeconds;
	ProbeSpacingCm.Reset();
	ProbeCrowded.Reset();
	ProbeFacingDeg.Reset();
	ProbeExcludedCreatures = 0;
	ProbeSpawnSlopeDeg = -1.0;
	ProbeSpawnEnemyMinCm = -1.0;
	ProbeSpawnNearest.Reset();
	ProbeEngagerCounts.Reset();
	ProbeCrowdedByState.Reset();
	FrameIndex = 0;
	NextFrameSeconds = 0.0;
	IFileManager::Get().Delete(*AshenReviewProbe::JsonPathFor(S.Id), false, true, true);  // never grade a stale file
	if (UAshenAudioSubsystem* Audio = World->GetSubsystem<UAshenAudioSubsystem>())
	{
		Audio->ResetTelemetryLog();
		Audio->SetTelemetryRecordingEnabled(true);
	}
	else if (S.Probe.MinSoundEvents > 0)
	{
		ProbeProblems.Add(TEXT("no UAshenAudioSubsystem in the world to count sound events"));
	}
	if (!FramesDir.IsEmpty())
	{
		IFileManager::Get().MakeDirectory(*FramesDir, true);
		// Frame runs simulate on a fixed step of one frame period and take a frame every step, so the frames are a true
		// 30 fps of game time however slow the screenshots are, and -DeterministicAudio (one tick of audio per frame) stays
		// on the same clock: RB3 clips at 1/30 s gave 421 frames = 14.03 s against a 14.0 s WAV (at ~10 fps wall-clock frames
		// the WAV was 4.5-5 s of a 14 s probe).
		FApp::SetFixedDeltaTime(AshenReviewProbe::FrameSeconds);
		FApp::SetUseFixedTimeStep(true);
		NextFrameSeconds = ProbeStartGameSeconds;
		UE_LOG(LogAshenWorld, Log, TEXT("[ReviewHub] probe frames: fixed %.3f s sim step, a frame every %.2f s of game time"), AshenReviewProbe::FrameSeconds, AshenReviewProbe::FrameSeconds);
	}
	APlayerController* PC = World->GetFirstPlayerController();
	APawn* Player = PC ? PC->GetPawn() : nullptr;
	if (bFramesInspect && PC && Player)
	{
		// Fixed external inspection camera, placed from the idle player (the 1P camera only sees the front).
		const FVector Fwd = Player->GetActorForwardVector().GetSafeNormal2D();
		const FVector Right = FVector::CrossProduct(FVector::UpVector, Fwd);
		const FVector PlayerLoc = Player->GetActorLocation();
		// High and steep over the player so a pack that wraps round (flanks, rear) is all in frame.
		FVector CamLoc = PlayerLoc - Fwd * 420.f - Right * 150.f + FVector(0.f, 0.f, 1150.f);
		FVector LookAt = PlayerLoc + Fwd * 120.f;
		float Fov = 80.f;
		FCollisionQueryParams CamTrace(SCENE_QUERY_STAT(AshenReviewInspectCam), false, Player);
		FHitResult CamHit;
		if (World->LineTraceSingleByChannel(CamHit, PlayerLoc + FVector(0.f, 0.f, 80.f), CamLoc, ECC_Visibility, CamTrace))
		{
			// A ceiling or walls in the way (a room doorway): hang the camera high just inside the room, under the ceiling,
			// looking forward and down across the room instead.
			const FVector Up = PlayerLoc + FVector(0.f, 0.f, 600.f);
			const float CeilingZ = World->LineTraceSingleByChannel(CamHit, PlayerLoc, Up, ECC_Visibility, CamTrace) ? CamHit.ImpactPoint.Z : Up.Z;
			CamLoc = PlayerLoc + Fwd * 80.f;
			CamLoc.Z = FMath::Min(PlayerLoc.Z + 420.f, CeilingZ - 50.f);
			LookAt = PlayerLoc + Fwd * 520.f - FVector(0.f, 0.f, 80.f);
			Fov = 95.f;
		}
		FActorSpawnParameters SpawnParams;
		SpawnParams.ObjectFlags |= RF_Transient;
		if (ACameraActor* Cam = World->SpawnActor<ACameraActor>(CamLoc, (LookAt - CamLoc).Rotation(), SpawnParams))
		{
			Cam->GetCameraComponent()->SetFieldOfView(Fov);
			Cam->GetCameraComponent()->bConstrainAspectRatio = false;
			PC->SetViewTarget(Cam);
			UE_LOG(LogAshenWorld, Log, TEXT("[ReviewHub] probe frames from the external inspection camera at %s"), *CamLoc.ToCompactString());
		}
	}
	if (Player) { UE_LOG(LogAshenWorld, Log, TEXT("[ReviewHub] probe: player is idle; its vitals are refilled every %.1f s so the probe outlives the pack"), AshenReviewProbe::RefillSeconds); }
	NextRefillGameSeconds = ProbeStartGameSeconds;
	bDemoFireballDone = false;
	DemoNextHeavySeconds = 0.0;
	DemoDodges = 0;
	if (!AudioWavPath.IsEmpty())
	{
		IFileManager::Get().Delete(*AudioWavPath, false, true, true);  // never grade a stale recording
		UAudioMixerBlueprintLibrary::StartRecordingOutput(World, S.Probe.DurationSec + 1.f, nullptr);
		bAudioRecording = true;
		UE_LOG(LogAshenWorld, Display, TEXT("[ReviewHub] recording the master submix to %s"), *AudioWavPath);
	}
	if (!DemoName.IsEmpty()) { UE_LOG(LogAshenWorld, Display, TEXT("[ReviewHub] scripted player demo '%s' during the probe"), *DemoName); }
	UE_LOG(LogAshenWorld, Log, TEXT("[ReviewHub] probe started on station %d '%s' for %.1f s (player gets no input)"),
		ActiveStation + 1, *S.Id, S.Probe.DurationSec);
}

void UAshenReviewSubsystem::TickDemo(UWorld* World)
{
	APlayerController* PC = World->GetFirstPlayerController();
	AAshenCharacter* Knight = PC ? Cast<AAshenCharacter>(PC->GetPawn()) : nullptr;
	if (!Knight || DemoName.IsEmpty()) { return; }
	const double T = World->GetTimeSeconds() - ProbeStartGameSeconds;
	AAshenEnemyCharacter* Nearest = nullptr;
	double NearestDist = TNumericLimits<double>::Max();
	for (TActorIterator<AAshenEnemyCharacter> It(World); It; ++It)
	{
		if (It->IsTrainingDummy() || It->IsDefeated()) { continue; }
		const double D = FVector::Dist2D(It->GetActorLocation(), Knight->GetActorLocation());
		if (D < NearestDist) { NearestDist = D; Nearest = *It; }
	}
	auto Face = [&](const AActor* Target)
	{
		if (Target) { PC->SetControlRotation(FRotator(-6.f, (Target->GetActorLocation() - Knight->GetActorLocation()).Rotation().Yaw, 0.f)); }
	};
	if (DemoName == TEXT("move"))
	{
		// 0.5-3.5 s walk, 3.5-6.5 s sprint, stop, then two dodges (armor foley Move on start/stop, Heavy on dodge).
		const bool bWalk = T >= 0.5 && T < 6.5;
		Knight->SetScriptedSprintHeld(T >= 3.5 && T < 6.5);
		Knight->ApplyScriptedMoveInput(bWalk ? FVector2D(0.f, 1.f) : FVector2D::ZeroVector);
		if ((T >= 7.4 && DemoDodges == 0) || (T >= 8.6 && DemoDodges == 1))
		{
			Knight->ScriptedDodge(DemoDodges == 0 ? FVector2D(-1.f, 0.f) : FVector2D(1.f, 0.f));
			++DemoDodges;
		}
	}
	else if (DemoName == TEXT("taps"))
	{
		// Coin-purse check: six 0.4 s taps (one per second from 0.5 s), then one 3.5 s sprint-start move (7.0-10.5 s), stop, one dodge.
		const bool bTap = T >= 0.5 && T < 6.0 && FMath::Fmod(T - 0.5, 1.0) < 0.4;
		const bool bLong = T >= 7.0 && T < 10.5;
		Knight->SetScriptedSprintHeld(bLong);
		Knight->ApplyScriptedMoveInput((bTap || bLong) ? FVector2D(0.f, 1.f) : FVector2D::ZeroVector);
		if (T >= 11.0 && DemoDodges == 0)
		{
			Knight->ScriptedDodge(FVector2D(-1.f, 0.f));
			++DemoDodges;
		}
	}
	else if (DemoName == TEXT("fireball"))
	{
		Face(Nearest);
		if (T >= 1.0 && !bDemoFireballDone && Knight->GetSkillComponent())
		{
			bDemoFireballDone = true;
			const bool bCast = Knight->GetSkillComponent()->HandleSkillPressed(EAshenSkillSlot::SubclassSkill);
			UE_LOG(LogAshenWorld, Display, TEXT("[ReviewHub] demo: fireball cast=%d at %s (%.0f cm)"), bCast, *GetNameSafe(Nearest), NearestDist);
		}
	}
	else if (DemoName == TEXT("strafe"))
	{
		// Slow sideways walk (half stick) facing the nearest enemy, switching side every 3 s, so the pack has to turn to follow.
		Face(Nearest);
		const bool bRight = FMath::Fmod(FMath::Max(0.0, T - 0.5), 6.0) < 3.0;
		Knight->ApplyScriptedMoveInput(T >= 0.5 ? FVector2D(bRight ? 0.5f : -0.5f, 0.f) : FVector2D::ZeroVector);
	}
	else if (DemoName == TEXT("advance"))
	{
		// Walk at the nearest enemy for the whole probe, stopping at arm's length (a player walking into the pack).
		Face(Nearest);
		Knight->ApplyScriptedMoveInput(Nearest && NearestDist > 150.0 ? FVector2D(0.f, 1.f) : FVector2D::ZeroVector);
	}
	else if (DemoName == TEXT("heavy"))
	{
		// Close to ~1.7 m of the duelist, then a heavy swing every 1.8 s (H1 heavy on its gambeson: flesh, not armor).
		Face(Nearest);
		Knight->ApplyScriptedMoveInput(Nearest && NearestDist > 170.0 ? FVector2D(0.f, 1.f) : FVector2D::ZeroVector);
		if (Nearest && NearestDist <= 230.0 && T >= DemoNextHeavySeconds && Knight->GetCombatComponent())
		{
			DemoNextHeavySeconds = T + 1.8;
			const bool bSwing = Knight->GetCombatComponent()->RequestHeavyAttack();
			UE_LOG(LogAshenWorld, Display, TEXT("[ReviewHub] demo: heavy attack requested=%d at %.0f cm"), bSwing, NearestDist);
		}
	}
}

void UAshenReviewSubsystem::TickProbe(UWorld* World)
{
	const FAshenReviewProbe& P = Manifest.Stations[ActiveStation].Probe;
	const double Now = World->GetTimeSeconds();
	TickDemo(World);

	if (!FramesDir.IsEmpty() && Now >= NextFrameSeconds - 1e-4 && !FScreenshotRequest::IsScreenshotRequested())
	{
		NextFrameSeconds += AshenReviewProbe::FrameSeconds;
		FScreenshotRequest::RequestScreenshot(FPaths::Combine(FramesDir, FString::Printf(TEXT("frame_%04d.png"), FrameIndex++)),
			/*bShowUI*/ false, /*bAddFilenameSuffix*/ false);
	}
	if (ProbeNextSampleGameSeconds > ProbeStartGameSeconds)  // creatures are picked at the first sample
	{
		for (FProbeCreature& C : ProbeCreatures) { SampleProbePosture(World, C, Now); }
	}
	if (Now < ProbeNextSampleGameSeconds) { return; }
	const bool bFirstSample = ProbeNextSampleGameSeconds == ProbeStartGameSeconds;
	ProbeNextSampleGameSeconds = Now + AshenReviewProbe::SampleSeconds;

	APlayerController* PC = World->GetFirstPlayerController();
	APawn* Player = PC ? PC->GetPawn() : nullptr;
	if (AAshenCharacter* Knight = Cast<AAshenCharacter>(Player); Knight && Now >= NextRefillGameSeconds)
	{
		NextRefillGameSeconds = Now + AshenReviewProbe::RefillSeconds;
		UAshenAttributeSet* Attrs = Knight->GetAttributeSet();
		if (!DemoName.IsEmpty() && Attrs)
		{
			// A scripted demo is acting: top up the bars only. The full shrine reset would cancel its fireball, cut its
			// swings and stop its walk every second (RB3 capture: the demo fireball never fired).
			Attrs->SetHealth(Attrs->GetMaxHealth());
			Attrs->SetStamina(Attrs->GetMaxStamina());
			Attrs->SetMana(Attrs->GetMaxMana());
			Attrs->SetPosture(Attrs->GetMaxPosture());
		}
		else
		{
			Knight->RestoreVitalsForShrineRest();
		}
	}
	UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);

	if (bFirstSample)
	{
		// The creatures the station spawned: every live, non-dummy enemy at the first sample (with creature_radius_cm: only those
		// near the player, on its floor and in its sight, so a dungeon's other rooms don't count).
		for (TActorIterator<AAshenEnemyCharacter> It(World); It; ++It)
		{
			AAshenEnemyCharacter* E = *It;
			if (!E || E->IsTrainingDummy() || E->IsDefeated()) { continue; }
			if (P.CreatureRadiusCm > 0.0 && Player)
			{
				const FVector PL = Player->GetActorLocation();
				const FVector EL = E->GetActorLocation();
				FHitResult Block;
				FCollisionQueryParams LosParams(SCENE_QUERY_STAT(AshenReviewProbeLos), false, Player);
				LosParams.AddIgnoredActor(E);
				const bool bSight = !World->LineTraceSingleByObjectType(Block, PL + FVector(0.f, 0.f, 60.f), EL + FVector(0.f, 0.f, 40.f),
					FCollisionObjectQueryParams(ECC_WorldStatic), LosParams);
				if (FVector::Dist2D(PL, EL) > P.CreatureRadiusCm || FMath::Abs(PL.Z - EL.Z) > 150.0 || !bSight)
				{
					++ProbeExcludedCreatures;
					continue;
				}
			}
			FProbeCreature& C = ProbeCreatures.AddDefaulted_GetRef();
			C.Pawn = E;
			C.Name = E->GetName();
			C.StartLoc = E->GetActorLocation();
			if (UAshenCombatComponent* HitCombat = E->GetCombatComponent())
			{
				TWeakObjectPtr<APawn> WeakE(E);
				HitCombat->OnReceivedHit.AddWeakLambda(this, [this, WeakE](const FAshenMeleeHitInfo& Info, EAshenHitOutcome)
				{
					for (FProbeCreature& Hit : ProbeCreatures)
					{
						if (Hit.Pawn == WeakE)
						{
							Hit.LastHitSource = AshenReviewProbe::HitSource(Info, Hit.Pawn.IsValid() ? Hit.Pawn->GetWorld() : nullptr);
							Hit.HitsBySource.FindOrAdd(Hit.LastHitSource)++;
							break;
						}
					}
				});
			}
			FNavLocation Projected;
			C.bStartOnNav = NavSys && NavSys->ProjectPointToNavigation(C.StartLoc, Projected, FVector(50.f, 50.f, 250.f));
			USkeletalMeshComponent* Mesh = E->GetMesh();
			C.HeadBone = AshenReviewProbe::FindHeadBone(Mesh);
			if (C.HeadBone.IsNone()) { ProbeProblems.Add(FString::Printf(TEXT("%s: no head bone on %s"), *C.Name, *GetNameSafe(Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr))); }
			C.PelvisBone = AshenReviewProbe::FindBoneLike(Mesh, TEXT("pelvis"));
			if (C.PelvisBone.IsNone()) { C.PelvisBone = AshenReviewProbe::FindBoneLike(Mesh, TEXT("hips")); }
			if (C.PelvisBone.IsNone()) { ProbeProblems.Add(FString::Printf(TEXT("%s: no pelvis/hips bone on %s"), *C.Name, *GetNameSafe(Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr))); }
			if (const USkinnedAsset* Skinned = Mesh ? Mesh->GetSkinnedAsset() : nullptr; Skinned && Skinned->GetRefSkeleton().GetNum() > 0)
			{
				C.RootBoneIndex = 0;  // the root has no parent: its local ref pose is its component-space ref pose
				C.RootRefQuat = Skinned->GetRefSkeleton().GetRefBonePose()[0].GetRotation();
			}
			else { ProbeProblems.Add(FString::Printf(TEXT("%s: no skeleton to read the root bone from"), *C.Name)); }
			if (const AAshenAIController* AI = Cast<AAshenAIController>(E->GetController()))
			{
				C.StartAttacks = AshenReviewProbe::AttacksStarted(AI->GetBrainTelemetry());
				C.StartStalls = AI->GetBrainTelemetry().MoveStalls;
				C.StartRangedHolds = AI->GetBrainTelemetry().RangedCastsHeldForFriendlyFire;
				if (const UAshenEnemyArchetype* Arch = AI->GetArchetype())
				{
					// A caster is in its attack range at RangedCastMaxCm (the shaman holds a 900 cm ranged slot).
					C.OwnRangeCm = Arch->bIsRangedCaster ? Arch->RangedCastMaxCm : 0.0;
				}
			}
			else { ProbeProblems.Add(FString::Printf(TEXT("%s: not driven by an AAshenAIController"), *C.Name)); }
		}
		if (const int32 Zero = AshenReviewProbe::LogNavEvidence(World, Manifest.Stations[ActiveStation].Id))
		{
			ProbeProblems.Add(FString::Printf(TEXT("%d NavMeshBoundsVolume(s) with zero-size bounds (no navmesh can be built)"), Zero));
		}
		if (Player)
		{
			FNavLocation Projected;
			if (!(NavSys && NavSys->ProjectPointToNavigation(Player->GetActorLocation(), Projected, FVector(50.f, 50.f, 250.f))))
			{
				ProbeProblems.Add(FString::Printf(TEXT("player start %s is not on the navmesh"), *Player->GetActorLocation().ToCompactString()));
			}
			// Player start: the floor slope under the player (the spawner may have dropped it a little above the floor) and
			// the nearest living enemy, any room, any floor.
			const FVector PL = Player->GetActorLocation();
			FHitResult Floor;
			FCollisionQueryParams FloorParams(SCENE_QUERY_STAT(AshenReviewProbeSpawn), false, Player);
			if (World->LineTraceSingleByObjectType(Floor, PL, PL - FVector(0.f, 0.f, 400.f), FCollisionObjectQueryParams(ECC_WorldStatic), FloorParams))
			{
				ProbeSpawnSlopeDeg = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(static_cast<double>(Floor.ImpactNormal.Z), -1.0, 1.0)));
			}
			for (TActorIterator<AAshenEnemyCharacter> It(World); It; ++It)
			{
				if (It->IsTrainingDummy() || It->IsDefeated()) { continue; }
				const double D = FVector::Dist(It->GetActorLocation(), PL);
				if (ProbeSpawnEnemyMinCm < 0.0 || D < ProbeSpawnEnemyMinCm)
				{
					ProbeSpawnEnemyMinCm = D;
					ProbeSpawnNearest = It->GetName();
				}
			}
			UE_LOG(LogAshenWorld, Display, TEXT("REVIEW_PROBE_SPAWN station=%s player=%s floor=%s slope_deg=%.1f nearest_enemy=%s nearest_enemy_cm=%.0f"),
				*Manifest.Stations[ActiveStation].Id, *PL.ToCompactString(), Floor.GetActor() ? *Floor.GetActor()->GetName() : TEXT("None"),
				ProbeSpawnSlopeDeg, ProbeSpawnNearest.IsEmpty() ? TEXT("-") : *ProbeSpawnNearest, ProbeSpawnEnemyMinCm);
		}
		else { ProbeProblems.Add(TEXT("no player pawn")); }
	}

	for (FProbeCreature& C : ProbeCreatures)
	{
		AAshenEnemyCharacter* E = Cast<AAshenEnemyCharacter>(C.Pawn.Get());
		if (!E) { C.bLost |= !C.bSeenDefeated; continue; }  // a pawn that vanished without being seen defeated
		if (E->IsDefeated())
		{
			if (!C.bSeenDefeated) { C.KilledBy = C.LastHitSource.IsEmpty() ? TEXT("no-hit") : C.LastHitSource; }
			C.bSeenDefeated = true;
			continue;
		}
		++C.Samples;
		const FVector Loc = E->GetActorLocation();
		C.MaxMovedCm = FMath::Max(C.MaxMovedCm, FVector::Dist2D(Loc, C.StartLoc));
		C.PeakSpeed = FMath::Max(C.PeakSpeed, static_cast<double>(E->GetVelocity().Size2D()));
		if (Player) { C.MinPlayerDistCm = FMath::Min(C.MinPlayerDistCm, FVector::Dist2D(Loc, Player->GetActorLocation())); }
		if (const AAshenAIController* AI = Cast<AAshenAIController>(E->GetController()))
		{
			C.Attacks = AshenReviewProbe::AttacksStarted(AI->GetBrainTelemetry()) - C.StartAttacks;
			C.Stalls = AI->GetBrainTelemetry().MoveStalls - C.StartStalls;
			C.RangedHolds = AI->GetBrainTelemetry().RangedCastsHeldForFriendlyFire - C.StartRangedHolds;
		}
		if (E->IsKnockedDown() || E->IsRagdolling()) { continue; }

		const float Half = E->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(AshenReviewProbe), false, E);
		if (World->LineTraceSingleByObjectType(Hit, Loc, Loc - FVector(0.f, 0.f, Half + 200.f), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
		{
			const UCharacterMovementComponent* CMC = E->GetCharacterMovement();
			if (CMC && CMC->IsMovingOnGround())
			{
				++C.GroundSamples;
				const double Gap = FMath::Abs((Loc.Z - Half) - Hit.ImpactPoint.Z);
				if (Gap > C.MaxFloorGapCm)
				{
					C.MaxFloorGapCm = Gap;
					const AActor* Base = CMC->CurrentFloor.HitResult.GetActor();
					C.FloorGapAt = FString::Printf(TEXT("%s@%.2fs"), Base ? *Base->GetName() : TEXT("None"), World->GetTimeSeconds() - ProbeStartGameSeconds);
				}
			}
		}
	}
	if (bFirstSample)
	{
		for (FProbeCreature& C : ProbeCreatures) { SampleProbePosture(World, C, Now); }
	}
	SampleProbePack(World, Player, Now - ProbeLastPackSampleSeconds);
	ProbeLastPackSampleSeconds = Now;

	if (Now - ProbeStartGameSeconds >= P.DurationSec) { FinishProbe(World); }
}

void UAshenReviewSubsystem::SampleProbePosture(UWorld* World, FProbeCreature& C, double Now)
{
	AAshenEnemyCharacter* E = Cast<AAshenEnemyCharacter>(C.Pawn.Get());
	USkeletalMeshComponent* Mesh = E ? E->GetMesh() : nullptr;
	// Declared knockdown, posture-break (groggy collapse), ragdoll and death poses are allowed to slump or lie on the floor.
	const UAshenCombatComponent* PostureCombat = E ? E->GetCombatComponent() : nullptr;
	if (!E || !Mesh || E->IsDefeated() || E->IsKnockedDown() || E->IsRagdolling() || (PostureCombat && PostureCombat->IsPostureBroken())) { return; }
	const UAnimInstance* Anim = Mesh->GetAnimInstance();
	const UAnimMontage* Montage = Anim ? Anim->GetCurrentActiveMontage() : nullptr;
	// The same groggy kneel also plays on a guard bash that does not break posture (GuardBroken outcome, 0.85 s stagger),
	// where IsPostureBroken() is false; it is the declared collapse pose either way.
	if (Montage && Montage->GetName().Contains(TEXT("Groggy"))) { return; }
	const double T = Now - ProbeStartGameSeconds;

	// Mesh pitch: the component (actor + root-motion rotation) and the root bone's tilt against its reference pose.
	const FRotator R = Mesh->GetComponentRotation();
	double Pitch = FMath::Max(FMath::Abs(R.Pitch), FMath::Abs(R.Roll));
	const TArray<FTransform>& CS = Mesh->GetComponentSpaceTransforms();
	if (CS.IsValidIndex(C.RootBoneIndex))
	{
		const FQuat Delta = CS[C.RootBoneIndex].GetRotation() * C.RootRefQuat.Inverse();
		const double Tilt = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Delta.RotateVector(FVector::UpVector).Z, -1.0, 1.0)));
		C.MaxRootTiltDeg = FMath::Max(C.MaxRootTiltDeg, Tilt);
		Pitch = FMath::Max(Pitch, Tilt);
	}
	if (Pitch > C.MaxPitchDeg)
	{
		C.MaxPitchDeg = Pitch;
		C.PitchMontage = GetNameSafe(Montage);
	}
	if (C.HeadBone.IsNone()) { return; }
	const FVector Head = Mesh->GetSocketLocation(C.HeadBone);
	if (!C.PelvisBone.IsNone())
	{
		const FVector Spine = Head - Mesh->GetSocketLocation(C.PelvisBone);
		if (!Spine.IsNearlyZero())
		{
			const double Lean = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Spine.Z / Spine.Size(), -1.0, 1.0)));
			if (Lean > C.MaxBodyPitchDeg)
			{
				C.MaxBodyPitchDeg = Lean;
				C.BodyPitchMontage = Montage ? FString::Printf(TEXT("%s@%.2fs"), *Montage->GetName(), Anim->Montage_GetPosition(Montage)) : TEXT("None");
				C.BodyPitchTimeS = T;
			}
		}
	}
	const FVector Loc = E->GetActorLocation();
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AshenReviewProbeHead), false, E);
	const float Half = E->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	if (World->LineTraceSingleByObjectType(Hit, Loc, Loc - FVector(0.f, 0.f, Half + 200.f), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
	{
		const double HeadCm = Head.Z - Hit.ImpactPoint.Z;
		if (HeadCm < C.MinHeadHeightCm)
		{
			C.MinHeadHeightCm = HeadCm;
			C.HeadMinMontage = Montage ? FString::Printf(TEXT("%s@%.2fs"), *Montage->GetName(), Anim->Montage_GetPosition(Montage)) : TEXT("None");
			C.HeadMinTimeS = T;
			C.bHeadMinStaggered = E->GetCombatComponent() && E->GetCombatComponent()->IsStaggered();
		}
	}
}

void UAshenReviewSubsystem::SampleProbePack(UWorld* World, const APawn* Player, double DeltaSec)
{
	const FAshenReviewProbe& P = Manifest.Stations[ActiveStation].Probe;
	struct FLive { FProbeCreature* C; const AAshenEnemyCharacter* E; bool bEligible; };
	TArray<FLive, TInlineAllocator<16>> Live;
	for (FProbeCreature& C : ProbeCreatures)
	{
		const AAshenEnemyCharacter* E = Cast<AAshenEnemyCharacter>(C.Pawn.Get());
		if (!E || E->IsDefeated()) { continue; }
		const AAshenAIController* AI = Cast<AAshenAIController>(E->GetController());
		const UAshenCombatComponent* Combat = E->GetCombatComponent();
		bool bEligible = Player && AI && Combat && AI->HasAggroed() && AI->GetCombatContext().Target.IsValid()
			&& Combat->GetPhase() == EAshenCombatPhase::Idle && !E->IsKnockedDown() && !E->IsRagdolling() && !E->IsCastingEmber();
		if (bEligible)
		{
			// Attacks, casts, the stagger wait and the 0.8 s feral roar are deliberate stops, not a line-up.
			const EAshenAIBrainTask Task = AI->GetCombatContext().ActiveTask;
			bEligible = Task != EAshenAIBrainTask::MeleeAttack && Task != EAshenAIBrainTask::RangedCast
				&& Task != EAshenAIBrainTask::StaggeredWait && Task != EAshenAIBrainTask::FeralRoar;
		}
		Live.Add({ &C, E, bEligible });
	}
	int32 Eligible = 0, Crowded = 0, Engagers = 0;
	for (const FLive& L : Live)
	{
		const AAshenAIController* EngAI = Cast<AAshenAIController>(L.E->GetController());
		Engagers += (EngAI && EngAI->GetCombatContext().bEngaged) ? 1 : 0;
		FProbeCreature& C = *L.C;
		if (!L.bEligible)
		{
			C.IdleRunSec = 0.0;
			continue;
		}
		++Eligible;
		++C.PackSamples;
		const FVector Loc = L.E->GetActorLocation();
		double Nearest = TNumericLimits<double>::Max();
		for (const FLive& O : Live)
		{
			if (O.E != L.E) { Nearest = FMath::Min(Nearest, FVector::Dist2D(Loc, O.E->GetActorLocation())); }
		}
		if (Nearest < TNumericLimits<double>::Max())
		{
			ProbeSpacingCm.Add(Nearest);
			C.NearestCm.Add(Nearest);
			if (Nearest < P.CrowdRadiusCm)
			{
				++Crowded;
				FString Key = TEXT("?");
				if (EngAI)
				{
					const FAshenAICombatContext& CC = EngAI->GetCombatContext();
					Key = FString::Printf(TEXT("%s%s"), *StaticEnum<EAshenAIBrainTask>()->GetNameStringByValue(static_cast<int64>(CC.ActiveTask)),
						CC.bEngaged ? TEXT("/engaged") : (CC.FeintRemainingSec > 0.f ? TEXT("/feint") : TEXT("/orbit")));
				}
				ProbeCrowdedByState.FindOrAdd(Key) += 1;
			}
		}
		const FVector ToPlayer = (Player->GetActorLocation() - Loc).GetSafeNormal2D();
		const FVector Fwd = L.E->GetActorForwardVector().GetSafeNormal2D();
		if (!ToPlayer.IsNearlyZero())
		{
			const double Err = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Fwd, ToPlayer), -1.0, 1.0)));
			ProbeFacingDeg.Add(Err);
			C.FacingErrDeg.Add(Err);
		}
		if (L.E->GetVelocity().Size2D() < AshenReviewProbe::StillSpeedCmS)
		{
			C.IdleRunSec += DeltaSec;
			if (C.IdleRunSec > C.MaxIdleSec)
			{
				C.MaxIdleSec = C.IdleRunSec;
				const AAshenAIController* AI = Cast<AAshenAIController>(L.E->GetController());
				C.MaxIdleTask = AI ? FString::Printf(TEXT("%s%s@%.0fcm"), *StaticEnum<EAshenAIBrainTask>()->GetNameStringByValue(static_cast<int64>(AI->GetCombatContext().ActiveTask)),
					AI->GetCombatContext().bOrbiting ? TEXT("/orbit") : TEXT("/slot"), AI->GetCombatContext().DistanceCm) : TEXT("?");
			}
		}
		else { C.IdleRunSec = 0.0; }
	}
	if (Eligible > 0) { ProbeCrowded.Add(Crowded); }
	ProbeEngagerCounts.Add(Engagers);
}

void UAshenReviewSubsystem::FinishProbe(UWorld* World)
{
	const FAshenReviewStation& S = Manifest.Stations[ActiveStation];
	const FAshenReviewProbe& P = S.Probe;
	bProbeRunning = false;
	bProbeDone = true;
	if (APlayerController* DemoPC = DemoName.IsEmpty() ? nullptr : World->GetFirstPlayerController())
	{
		if (AAshenCharacter* Knight = Cast<AAshenCharacter>(DemoPC->GetPawn()))
		{
			Knight->SetScriptedSprintHeld(false);
			Knight->ApplyScriptedMoveInput(FVector2D::ZeroVector);
		}
	}
	if (bAudioRecording)
	{
		bAudioRecording = false;
		UAudioMixerBlueprintLibrary::StopRecordingOutputToAnyPath(World, EAudioRecordingExportType::WavFile, FPaths::GetBaseFilename(AudioWavPath),
			FPaths::GetPath(AudioWavPath), nullptr, nullptr);
		UE_LOG(LogAshenWorld, Display, TEXT("[ReviewHub] stopped the master submix recording (%s)"), *AudioWavPath);
	}

	// Creature sounds only (labels from UAshenEnemyAudioComponent): weapon swings/impacts and the player's own foley don't count,
	// so a silent pack can't pass on combat SFX. With the check on, the pack must have been heard both talking and walking.
	int32 Sounds = 0, Vocals = 0, Steps = 0, AllSounds = 0;
	TMap<FString, int32> SoundsByName;  // every played event by name (HitFleshHeavy vs HitArmor, Player.Step.Run, ...) for the JSON
	if (UAshenAudioSubsystem* Audio = World->GetSubsystem<UAshenAudioSubsystem>())
	{
		for (const FAshenAudioTelemetryEvent& Ev : Audio->GetTelemetryLog())
		{
			if (!Ev.bPlayed) { continue; }
			++AllSounds;
			// Direct plays (skill casts, roars, projectile impacts) are named by their asset so the fireball takes show up by name.
			SoundsByName.FindOrAdd(Ev.EventName == TEXT("DirectSpatial") ? Ev.EventName + TEXT(":") + FPackageName::GetShortName(Ev.SoundAssetPath) : Ev.EventName)++;
			if (Ev.EventName.StartsWith(TEXT("Creature.Vocal"))) { ++Vocals; }
			else if (Ev.EventName.StartsWith(TEXT("Creature.Step"))) { ++Steps; }
		}
		Sounds = Vocals + Steps;
		Audio->SetTelemetryRecordingEnabled(false);
	}
	if (P.MinSoundEvents > 0 && Vocals == 0) { ProbeProblems.Add(TEXT("sound check on: no creature vocal (Creature.Vocal.*) played")); }
	if (P.MinSoundEvents > 0 && Steps == 0) { ProbeProblems.Add(TEXT("sound check on: no creature footstep (Creature.Step) played")); }

	const int32 N = ProbeCreatures.Num();
	int32 MovedOk = 0, Engaged = 0, OnNav = 0, Grounded = 0, Attacks = 0, Stalls = 0, Passed = 0;
	double MovedMin = N ? TNumericLimits<double>::Max() : 0.0, DistMin = TNumericLimits<double>::Max();
	double GapMax = 0.0, PitchMax = 0.0, HeadMin = TNumericLimits<double>::Max(), BodyPitchMax = 0.0, IdleMax = 0.0;
	FString IdleMaxWho;
	int32 Deaths = 0;                 // reported, not judged (who kills goblins while the player stands idle)
	TMap<FString, int32> KilledBy;
	TMap<FString, int32> HitsAll;
	TArray<TSharedPtr<FJsonValue>> JsonCreatures;
	for (const FProbeCreature& C : ProbeCreatures)
	{
		const bool bMoved = C.MaxMovedCm >= P.MinMovedCm;
		const bool bEngaged = C.MinPlayerDistCm <= FMath::Max(P.EngageCm, C.OwnRangeCm) || C.Attacks > 0;
		const bool bGrounded = C.GroundSamples > 0 && C.MaxFloorGapCm <= P.FloorToleranceCm && C.MaxPitchDeg <= P.MaxPitchDeg
			&& C.MinHeadHeightCm >= P.MinHeadHeightCm && C.MaxBodyPitchDeg <= P.MaxBodyPitchDeg;
		const bool bNotIdle = C.MaxIdleSec <= P.MaxIdleSec;
		const bool bPass = bMoved && bEngaged && C.bStartOnNav && bGrounded && bNotIdle && !C.bLost;
		const double FacingMedian = AshenReviewProbe::Quantile(C.FacingErrDeg, 0.5);
		const double NearestMedian = AshenReviewProbe::Quantile(C.NearestCm, 0.5);
		BodyPitchMax = FMath::Max(BodyPitchMax, C.MaxBodyPitchDeg);
		if (C.MaxIdleSec > IdleMax) { IdleMax = C.MaxIdleSec; IdleMaxWho = C.Name + TEXT(":") + C.MaxIdleTask; }
		MovedOk += bMoved; Engaged += bEngaged; OnNav += C.bStartOnNav; Grounded += bGrounded; Passed += bPass;
		Attacks += C.Attacks; Stalls += C.Stalls;
		MovedMin = FMath::Min(MovedMin, C.MaxMovedCm); DistMin = FMath::Min(DistMin, C.MinPlayerDistCm);
		GapMax = FMath::Max(GapMax, C.MaxFloorGapCm); PitchMax = FMath::Max(PitchMax, C.MaxPitchDeg); HeadMin = FMath::Min(HeadMin, C.MinHeadHeightCm);
		UE_LOG(LogAshenWorld, Display, TEXT("REVIEW_PROBE_CREATURE station=%s name=%s pass=%d moved_cm=%.0f player_dist_min_cm=%.0f own_range_cm=%.0f attacks=%d ranged_holds=%d stalls=%d on_nav=%d ground_samples=%d floor_gap_max_cm=%.1f pitch_max_deg=%.1f root_tilt_max_deg=%.1f pitch_montage=%s body_pitch_max_deg=%.1f body_pitch_montage=%s body_pitch_t=%.2f head_min_cm=%.0f head_min_montage=%s head_min_t=%.2f head_min_staggered=%d peak_speed=%.0f pack_samples=%d idle_max_s=%.1f idle_task=%s facing_median_deg=%.1f nearest_median_cm=%.0f lost=%d defeated=%d"),
			*S.Id, *C.Name, bPass, C.MaxMovedCm, C.MinPlayerDistCm, C.OwnRangeCm, C.Attacks, C.RangedHolds, C.Stalls, C.bStartOnNav, C.GroundSamples, C.MaxFloorGapCm,
			C.MaxPitchDeg, C.MaxRootTiltDeg, *C.PitchMontage, C.MaxBodyPitchDeg, *C.BodyPitchMontage, C.BodyPitchTimeS, C.MinHeadHeightCm, *C.HeadMinMontage, C.HeadMinTimeS,
			C.bHeadMinStaggered, C.PeakSpeed, C.PackSamples, C.MaxIdleSec, *C.MaxIdleTask, FacingMedian, NearestMedian, C.bLost, C.bSeenDefeated);
		TSharedRef<FJsonObject> J = MakeShared<FJsonObject>();
		J->SetStringField(TEXT("name"), C.Name);
		J->SetBoolField(TEXT("pass"), bPass);
		J->SetNumberField(TEXT("moved_cm"), C.MaxMovedCm);
		J->SetNumberField(TEXT("player_dist_min_cm"), C.MinPlayerDistCm);
		J->SetNumberField(TEXT("attacks"), C.Attacks);
		J->SetNumberField(TEXT("own_range_cm"), C.OwnRangeCm);
		J->SetNumberField(TEXT("ranged_holds"), C.RangedHolds);
		J->SetNumberField(TEXT("stalls"), C.Stalls);
		J->SetBoolField(TEXT("on_nav"), C.bStartOnNav);
		J->SetNumberField(TEXT("ground_samples"), C.GroundSamples);
		J->SetNumberField(TEXT("floor_gap_max_cm"), C.MaxFloorGapCm);
		J->SetStringField(TEXT("floor_gap_at"), C.FloorGapAt);
		J->SetNumberField(TEXT("pitch_max_deg"), C.MaxPitchDeg);
		J->SetNumberField(TEXT("root_tilt_max_deg"), C.MaxRootTiltDeg);
		J->SetStringField(TEXT("pitch_montage"), C.PitchMontage);
		J->SetNumberField(TEXT("body_pitch_max_deg"), C.MaxBodyPitchDeg);
		J->SetStringField(TEXT("body_pitch_montage"), C.BodyPitchMontage);
		J->SetNumberField(TEXT("body_pitch_t"), C.BodyPitchTimeS);
		J->SetNumberField(TEXT("pack_samples"), C.PackSamples);
		J->SetNumberField(TEXT("idle_max_s"), C.MaxIdleSec);
		J->SetStringField(TEXT("idle_task"), C.MaxIdleTask);
		J->SetNumberField(TEXT("facing_median_deg"), FacingMedian);
		J->SetNumberField(TEXT("nearest_median_cm"), NearestMedian);
		J->SetNumberField(TEXT("head_min_cm"), C.MinHeadHeightCm);
		J->SetStringField(TEXT("head_min_montage"), C.HeadMinMontage);
		J->SetNumberField(TEXT("head_min_t"), C.HeadMinTimeS);
		J->SetBoolField(TEXT("head_min_staggered"), C.bHeadMinStaggered);
		J->SetNumberField(TEXT("peak_speed"), C.PeakSpeed);
		J->SetNumberField(TEXT("samples"), C.Samples);
		J->SetBoolField(TEXT("lost"), C.bLost);
		J->SetBoolField(TEXT("defeated"), C.bSeenDefeated);
		J->SetStringField(TEXT("killed_by"), C.KilledBy);
		TSharedRef<FJsonObject> Hits = MakeShared<FJsonObject>();
		for (const TPair<FString, int32>& Pair : C.HitsBySource) { Hits->SetNumberField(Pair.Key, Pair.Value); HitsAll.FindOrAdd(Pair.Key) += Pair.Value; }
		J->SetObjectField(TEXT("hits_by_source"), Hits);
		if (C.bSeenDefeated) { ++Deaths; KilledBy.FindOrAdd(C.KilledBy)++; }
		JsonCreatures.Add(MakeShared<FJsonValueObject>(J));
	}
	if (N < P.MinCreatures) { ProbeProblems.Add(FString::Printf(TEXT("%d creature(s) at the first sample, expected at least %d"), N, P.MinCreatures)); }
	// Pack metrics over every eligible (aggroed, not attacking/staggered/down/casting) creature sample.
	const double SpacingMedian = AshenReviewProbe::Quantile(ProbeSpacingCm, 0.5);
	TArray<double> CrowdedD;
	for (const int32 Cn : ProbeCrowded) { CrowdedD.Add(Cn); }
	const double CrowdedP90 = AshenReviewProbe::Quantile(CrowdedD, 0.9);
	const double FacingMedianAll = AshenReviewProbe::Quantile(ProbeFacingDeg, 0.5);
	const bool bPackChecked = P.MinSpacingMedianCm > 0.0 || P.MinFacingMedianDeg > 0.0 || P.MaxCrowded < 32;
	if (bPackChecked && ProbeSpacingCm.Num() == 0) { ProbeProblems.Add(TEXT("pack check on: no pack sample (no aggroed creature outside an attack)")); }
	const bool bSpacingOk = P.MinSpacingMedianCm <= 0.0 || SpacingMedian >= P.MinSpacingMedianCm;
	const bool bCrowdOk = CrowdedP90 <= P.MaxCrowded;
	const bool bFacingOk = P.MinFacingMedianDeg <= 0.0 || FacingMedianAll >= P.MinFacingMedianDeg;
	// Player start: no floor under the player fails a slope check; no living enemy at all passes the distance check (the
	// creature counts catch an empty station).
	const bool bSpawnSlopeOk = P.SpawnMaxSlopeDeg >= 90.0 || (ProbeSpawnSlopeDeg >= 0.0 && ProbeSpawnSlopeDeg <= P.SpawnMaxSlopeDeg);
	const bool bSpawnEnemyOk = P.SpawnMinEnemyCm <= 0.0 || ProbeSpawnEnemyMinCm < 0.0 || ProbeSpawnEnemyMinCm >= P.SpawnMinEnemyCm;
	const bool bPass = N >= P.MinCreatures && Passed == N && Attacks >= P.MinAttacks && Sounds >= P.MinSoundEvents
		&& bSpacingOk && bCrowdOk && bFacingOk && bSpawnSlopeOk && bSpawnEnemyOk && ProbeProblems.Num() == 0;
	const double Elapsed = World->GetTimeSeconds() - ProbeStartGameSeconds;
	TArray<double> EngagerSamples;
	for (int32 Count : ProbeEngagerCounts) { EngagerSamples.Add(Count); }
	const double EngagersMedian = AshenReviewProbe::Quantile(EngagerSamples, 0.5);
	const double EngagersMax = AshenReviewProbe::Quantile(EngagerSamples, 1.0);
	FString KilledByText;
	for (const TPair<FString, int32>& Pair : KilledBy) { KilledByText += FString::Printf(TEXT("%s%s:%d"), KilledByText.IsEmpty() ? TEXT("") : TEXT(","), *Pair.Key, Pair.Value); }

	const FString Line = FString::Printf(TEXT("REVIEW_PROBE station=%s pass=%d creatures=%d/%d moved_ok=%d/%d engaged=%d/%d on_nav=%d/%d grounded=%d/%d attacks=%d/%d sounds=%d/%d vocals=%d steps=%d all_sounds=%d moved_min_cm=%.0f player_dist_min_cm=%.0f floor_gap_max_cm=%.1f pitch_max_deg=%.1f head_min_cm=%.0f body_pitch_max_deg=%.1f/%.0f spacing_median_cm=%.0f/%.0f crowded_p90=%.0f/%d idle_max_s=%.1f/%.1f(%s) facing_median_deg=%.1f/%.0f pack_samples=%d excluded=%d stalls=%d problems=%d frames=%d duration_s=%.1f engagers_median=%.0f engagers_max=%.0f deaths=%d killed_by=%s spawn_slope_deg=%.1f/%.0f spawn_enemy_min_cm=%.0f/%.0f(%s)"),
		*S.Id, bPass, N, P.MinCreatures, MovedOk, N, Engaged, N, OnNav, N, Grounded, N, Attacks, P.MinAttacks, Sounds, P.MinSoundEvents, Vocals, Steps, AllSounds,
		MovedMin, DistMin, GapMax, PitchMax, HeadMin, BodyPitchMax, P.MaxBodyPitchDeg, SpacingMedian, P.MinSpacingMedianCm, CrowdedP90, P.MaxCrowded,
		IdleMax, P.MaxIdleSec, IdleMaxWho.IsEmpty() ? TEXT("-") : *IdleMaxWho, FacingMedianAll, P.MinFacingMedianDeg, ProbeSpacingCm.Num(), ProbeExcludedCreatures,
		Stalls, ProbeProblems.Num(), FrameIndex, Elapsed, EngagersMedian, EngagersMax, Deaths, KilledByText.IsEmpty() ? TEXT("-") : *KilledByText,
		ProbeSpawnSlopeDeg, P.SpawnMaxSlopeDeg, ProbeSpawnEnemyMinCm, P.SpawnMinEnemyCm, ProbeSpawnNearest.IsEmpty() ? TEXT("-") : *ProbeSpawnNearest);
	for (const FString& Problem : ProbeProblems) { UE_LOG(LogAshenWorld, Error, TEXT("[ReviewHub] probe: %s"), *Problem); }
	if (bPass) { UE_LOG(LogAshenWorld, Display, TEXT("%s"), *Line); }
	else { UE_LOG(LogAshenWorld, Error, TEXT("%s"), *Line); }

	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetStringField(TEXT("station"), S.Id);
	Root->SetStringField(TEXT("map"), S.Map);
	Root->SetBoolField(TEXT("pass"), bPass);
	Root->SetStringField(TEXT("line"), Line);
	Root->SetNumberField(TEXT("duration_s"), Elapsed);
	Root->SetNumberField(TEXT("attacks"), Attacks);
	Root->SetNumberField(TEXT("sounds"), Sounds);
	Root->SetNumberField(TEXT("sound_vocals"), Vocals);
	Root->SetNumberField(TEXT("sound_steps"), Steps);
	Root->SetNumberField(TEXT("sound_all"), AllSounds);
	TSharedRef<FJsonObject> ByName = MakeShared<FJsonObject>();
	for (const TPair<FString, int32>& Pair : SoundsByName) { ByName->SetNumberField(Pair.Key, Pair.Value); }
	Root->SetObjectField(TEXT("sound_events"), ByName);
	Root->SetNumberField(TEXT("frames"), FrameIndex);
	Root->SetNumberField(TEXT("spacing_median_cm"), SpacingMedian);
	Root->SetNumberField(TEXT("crowded_p90"), CrowdedP90);
	Root->SetNumberField(TEXT("idle_max_s"), IdleMax);
	Root->SetNumberField(TEXT("facing_median_deg"), FacingMedianAll);
	Root->SetNumberField(TEXT("body_pitch_max_deg"), BodyPitchMax);
	Root->SetNumberField(TEXT("pack_samples"), ProbeSpacingCm.Num());
	Root->SetNumberField(TEXT("excluded_creatures"), ProbeExcludedCreatures);
	Root->SetNumberField(TEXT("engagers_median"), EngagersMedian);
	Root->SetNumberField(TEXT("engagers_max"), EngagersMax);
	Root->SetNumberField(TEXT("spawn_slope_deg"), ProbeSpawnSlopeDeg);
	Root->SetNumberField(TEXT("spawn_enemy_min_cm"), ProbeSpawnEnemyMinCm);
	Root->SetStringField(TEXT("spawn_nearest_enemy"), ProbeSpawnNearest);
	{
		TSharedRef<FJsonObject> ByState = MakeShared<FJsonObject>();
		for (const TPair<FString, int32>& Pair : ProbeCrowdedByState) { ByState->SetNumberField(Pair.Key, Pair.Value); }
		Root->SetObjectField(TEXT("crowded_by_state"), ByState);
	}
	Root->SetNumberField(TEXT("deaths"), Deaths);
	TSharedRef<FJsonObject> KilledByJson = MakeShared<FJsonObject>();
	for (const TPair<FString, int32>& Pair : KilledBy) { KilledByJson->SetNumberField(Pair.Key, Pair.Value); }
	Root->SetObjectField(TEXT("killed_by"), KilledByJson);
	TSharedRef<FJsonObject> HitsJson = MakeShared<FJsonObject>();
	for (const TPair<FString, int32>& Pair : HitsAll) { HitsJson->SetNumberField(Pair.Key, Pair.Value); }
	Root->SetObjectField(TEXT("hits_on_creatures_by_source"), HitsJson);
	TSharedRef<FJsonObject> Expect = MakeShared<FJsonObject>();
	Expect->SetNumberField(TEXT("min_creatures"), P.MinCreatures);
	Expect->SetNumberField(TEXT("min_moved_cm"), P.MinMovedCm);
	Expect->SetNumberField(TEXT("engage_cm"), P.EngageCm);
	Expect->SetNumberField(TEXT("min_attacks"), P.MinAttacks);
	Expect->SetNumberField(TEXT("floor_tolerance_cm"), P.FloorToleranceCm);
	Expect->SetNumberField(TEXT("max_pitch_deg"), P.MaxPitchDeg);
	Expect->SetNumberField(TEXT("min_head_height_cm"), P.MinHeadHeightCm);
	Expect->SetNumberField(TEXT("min_sound_events"), P.MinSoundEvents);
	Expect->SetNumberField(TEXT("creature_radius_cm"), P.CreatureRadiusCm);
	Expect->SetNumberField(TEXT("max_body_pitch_deg"), P.MaxBodyPitchDeg);
	Expect->SetNumberField(TEXT("min_spacing_median_cm"), P.MinSpacingMedianCm);
	Expect->SetNumberField(TEXT("crowd_radius_cm"), P.CrowdRadiusCm);
	Expect->SetNumberField(TEXT("max_crowded"), P.MaxCrowded);
	Expect->SetNumberField(TEXT("max_idle_s"), P.MaxIdleSec);
	Expect->SetNumberField(TEXT("min_facing_median_deg"), P.MinFacingMedianDeg);
	Expect->SetNumberField(TEXT("spawn_max_slope_deg"), P.SpawnMaxSlopeDeg);
	Expect->SetNumberField(TEXT("spawn_min_enemy_cm"), P.SpawnMinEnemyCm);
	Root->SetObjectField(TEXT("expect"), Expect);
	TArray<TSharedPtr<FJsonValue>> JsonProblems;
	for (const FString& Problem : ProbeProblems) { JsonProblems.Add(MakeShared<FJsonValueString>(Problem)); }
	Root->SetArrayField(TEXT("problems"), JsonProblems);
	Root->SetArrayField(TEXT("creatures"), JsonCreatures);
	FString Out;
	FJsonSerializer::Serialize(Root, TJsonWriterFactory<>::Create(&Out));
	const FString JsonPath = AshenReviewProbe::JsonPathFor(S.Id);
	if (!FFileHelper::SaveStringToFile(Out, *JsonPath)) { UE_LOG(LogAshenWorld, Error, TEXT("[ReviewHub] probe: cannot write %s"), *JsonPath); }
	else { UE_LOG(LogAshenWorld, Log, TEXT("[ReviewHub] probe JSON: %s"), *JsonPath); }
}