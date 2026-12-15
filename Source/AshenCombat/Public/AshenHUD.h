// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "AshenHUD.generated.h"

class UAshenSkillComponent;
struct FAshenSkillSlotHUDState;

/** Screen edge classification for VT2-style directional off-screen attack warning. */
UENUM(BlueprintType)
enum class EAshenThreatEdge : uint8
{
	Front,
	Right,
	Rear,
	Left
};

struct ASHENCOMBAT_API FAshenHUDSubtitleEntry
{
	FString Speaker;
	FText Text;
	double ExpireWorldTime = 0.0;
	float TotalDuration = 2.6f;
};

/**
 * Clean, diegetic dark-fantasy combat HUD displaying:
 * - Minimalist Vermintide flow reticle + Timed Parry / Heavy Charge / Skill Charge feedback
 * - VT2-style directional screen-edge dimming warning for off-screen incoming attacks
 * - Bottom-center squad bark subtitles (resolved from /Game/Data/AI/DT_AshenSquadBarks)
 * - Health, Stamina, Mana, and Posture pools
 * - 4-Slot GAS Active Skill Bar (Q / E Main, R Subclass, F Combo) with live cooldowns
 * - Compact combat controls legend & projected enemy status bars
 */
UCLASS()
class ASHENCOMBAT_API AAshenHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;
	virtual void DrawHUD() override;

	/** Developer overlays = the top-left controls legend and the test-room arena banner/pad prompt.
	 *  Gameplay HUD (reticle, vitals, skill bar, enemy bars, loot) is always drawn. */
	bool AreDevOverlaysShown() const { return bShowDevOverlays; }
	void SetDevOverlaysShown(bool bShown) { bShowDevOverlays = bShown; }
	/** Default for a launch: hidden under -ReviewHub (review stations show only the subject), shown otherwise. */
	static bool DevOverlaysDefaultFor(const TCHAR* CommandLine);

	/** Appends a squad bark subtitle line to the bottom-center stack (max 3 visible). */
	void PushSquadBarkSubtitle(const FString& Speaker, const FText& Text, float DurationSec = 2.6f);
	int32 GetActiveSubtitleCount() const;

	/** Pure directional classifier for off-screen threat indicators (+angle = right, -angle = left, |angle|>=135 = rear). */
	static EAshenThreatEdge ClassifyOffScreenThreatEdge(
		const FVector& ViewerLoc, const FVector& ViewerFwd, const FVector& ViewerRight,
		const FVector& ThreatLoc, float& OutSignedAngleDeg);

	/** Top-right stack: the currency strip sits on top; anything else on that edge draws from TopRightStackBottom.
	 *  Valid after Super::DrawHUD(); derived HUDs (AAshenDungeonHUD) read these instead of hard-coding offsets. */
	float GetTopRightStackX() const { return TopRightStackX; }
	float GetTopRightStackWidth() const { return TopRightStackWidth; }
	float GetTopRightStackBottom() const { return TopRightStackBottom; }
	/** Engine DPI scale for the canvas size (same curve the project's UI settings use); 1.0 at 1080p. */
	/** Right edge (incl. value labels) of the bottom-left vitals; bottom-center elements keep clear of it. Valid after Super::DrawHUD(). */
	float GetBottomLeftVitalsRight() const { return BottomLeftVitalsRight; }
	/** Bottom HUD and top-right stack share HudDpiScale. Between Begin/EndHudScale, draw in virtual coords
	 *  (real pixels / GetHudDpiScale()): Canvas->ClipX / S, Canvas->ClipY / S. */
	void BeginHudScale();
	void EndHudScale();
	float GetHudDpiScale() const { return HudDpiScale; }

private:
	void DrawBar(float X, float Y, float W, float H, float Pct, const FLinearColor& FillColor, const FString& Label);
	void DrawSkillSlotCard(float X, float Y, float W, float H, const FAshenSkillSlotHUDState& SlotState);
	void DrawOffScreenThreatWarnings(class AAshenCharacter* Knight);
	void DrawDirectionalEdgeVignette(EAshenThreatEdge Edge, float Intensity);
	void DrawSquadBarkSubtitles();
	void DrawTestRoomArenaPrompt(class AAshenCharacter* Knight);
	void DrawLootPromptsAndPouch(class AAshenCharacter* Knight);

	TArray<FAshenHUDSubtitleEntry> ActiveSubtitles;
	bool bShowDevOverlays = true;
	float HudDpiScale = 1.f;
	float BottomLeftVitalsRight = 0.f;
	float TopRightStackX = 0.f;
	float TopRightStackWidth = 0.f;
	float TopRightStackBottom = 0.f;
};
