// Copyright Ashen Spire. All Rights Reserved.

#include "AshenReviewSubsystem.h"

#include "AshenLookDevRig.h"
#include "AshenWorldModule.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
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

	const FString Path = AshenReview::GetManifestPath();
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
		bStationReady = true;
		ReadySeconds = Now;
		const double LoadSeconds = TravelStartSeconds > 0.0 ? Now - TravelStartSeconds : Now - WorldStartSeconds;
		UE_LOG(LogAshenWorld, Log, TEXT("[ReviewHub] READY %s on %s in %.1f s (%d problem(s))"),
			ActiveStation == INDEX_NONE ? TEXT("hub") : *FString::Printf(TEXT("station %d '%s'"), ActiveStation + 1, *Manifest.Stations[ActiveStation].Id),
			*UWorld::RemovePIEPrefix(World->GetOutermost()->GetName()), LoadSeconds, StationProblems.Num());
		RebuildOverlay();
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
