// Copyright Ashen Spire. All Rights Reserved.

#include "AshenHUD.h"
#include "Engine/UserInterfaceSettings.h"
#include "Math/ScaleMatrix.h"
#include "CanvasTypes.h"
#include "AshenAttributeSet.h"
#include "AshenCharacter.h"
#include "AshenCombatComponent.h"
#include "AshenEnemyCharacter.h"
#include "AshenSkillComponent.h"
#include "AshenTestRoomGameMode.h"
#include "Camera/CameraComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "AshenCombatModule.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

bool AAshenHUD::DevOverlaysDefaultFor(const TCHAR* CommandLine)
{
	return !(CommandLine && FParse::Param(CommandLine, TEXT("ReviewHub")));
}

void AAshenHUD::BeginPlay()
{
	Super::BeginPlay();
	bShowDevOverlays = DevOverlaysDefaultFor(FCommandLine::Get());
	if (!bShowDevOverlays)
	{
		UE_LOG(LogAshenCombat, Log, TEXT("[AshenHUD] dev overlays hidden (-ReviewHub): controls legend + test-room banner off"));
	}
}

void AAshenHUD::BeginHudScale()
{
	if (Canvas && Canvas->Canvas)
	{
		Canvas->Canvas->PushRelativeTransform(FScaleMatrix(FVector(HudDpiScale, HudDpiScale, 1.f)));
	}
}

void AAshenHUD::EndHudScale()
{
	if (Canvas && Canvas->Canvas)
	{
		Canvas->Canvas->PopTransform();
	}
}

void AAshenHUD::DrawHUD()
{
	Super::DrawHUD();

	if (!Canvas)
	{
		return;
	}

	// Top-right stack defaults (no pouch drawn): full-DPI-scaled column starting at the safe margin.
	HudDpiScale = FMath::Clamp(GetDefault<UUserInterfaceSettings>()->GetDPIScaleBasedOnSize(
		FIntPoint(FMath::RoundToInt(Canvas->ClipX), FMath::RoundToInt(Canvas->ClipY))), 0.5f, 2.0f);
	TopRightStackWidth = 332.f * HudDpiScale;
	TopRightStackX = Canvas->ClipX - TopRightStackWidth - 24.f * HudDpiScale;
	TopRightStackBottom = 18.f * HudDpiScale;
	BottomLeftVitalsRight = 0.f;

	AAshenCharacter* Knight = Cast<AAshenCharacter>(GetOwningPawn());
	if (!Knight)
	{
		return;
	}

	const UAshenCombatComponent* Combat = Knight->GetCombatComponent();
	const UAshenAttributeSet* Attrs = Knight->GetAttributeSet();
	const UAshenSkillComponent* Skills = Knight->GetSkillComponent();
	const FAshenSkillPresentationState SkillPres = Skills ? Skills->GetPresentationState() : FAshenSkillPresentationState();

	const float CX = Canvas->ClipX * 0.5f;
	const float CY = Canvas->ClipY * 0.5f;

	// 0. VT2-style directional screen-edge dimming warning for off-screen incoming attacks (drawn under HUD text)
	DrawOffScreenThreatWarnings(Knight);

	// 1. Clean Vermintide Flow Reticle (Parry flash, Block blue, Heavy/Skill Charge tighten, Active flare)
	FLinearColor ReticleColor = FLinearColor(0.86f, 0.82f, 0.74f, 0.80f);
	float Gap = 7.f;
	float TickLen = 6.f;

	if (SkillPres.bFireballGathering)
	{
		ReticleColor = FLinearColor(1.0f, 0.44f, 0.10f, 0.98f);
		Gap = FMath::Lerp(13.f, 3.f, SkillPres.FireballGatherAlpha);
		TickLen = FMath::Lerp(6.f, 11.f, SkillPres.FireballGatherAlpha);
		DrawRect(ReticleColor, CX - 2.5f, CY - 2.5f, 5.f, 5.f);
	}
	else if (Combat)
	{
		if (Combat->IsInParryWindow())
		{
			ReticleColor = FLinearColor(1.0f, 0.78f, 0.22f, 0.96f);
			Gap = 4.f;
			TickLen = 11.f;
		}
		else if (Combat->IsBlocking())
		{
			ReticleColor = FLinearColor(0.58f, 0.74f, 0.90f, 0.88f);
			Gap = 5.f;
			TickLen = 8.f;
		}
		else if (Combat->GetPhase() == EAshenCombatPhase::Active)
		{
			ReticleColor = FLinearColor(1.0f, 0.95f, 0.85f, 0.95f);
			Gap = 11.f;
		}
		else if (Combat->IsHeavyAttack())
		{
			ReticleColor = FLinearColor(0.96f, 0.45f, 0.16f, 0.96f);
			Gap = FMath::Lerp(11.f, 3.5f, Combat->GetHeavyChargeAlpha());
			TickLen = FMath::Lerp(7.f, 10.f, Combat->GetHeavyChargeAlpha());
		}

		// Subtle center pip on Thrust / Push-Attack stabs for precision headshots
		if (Combat->GetCurrentAttack() == EAshenAttackVector::Thrust)
		{
			DrawRect(ReticleColor, CX - 2.f, CY - 2.f, 4.f, 4.f);
		}
	}

	// Minimalist 4-tick steel cross-reticle
	DrawLine(CX - Gap - TickLen, CY, CX - Gap, CY, ReticleColor, 1.5f);
	DrawLine(CX + Gap, CY, CX + Gap + TickLen, CY, ReticleColor, 1.5f);
	DrawLine(CX, CY - Gap - TickLen, CX, CY - Gap, ReticleColor, 1.5f);
	DrawLine(CX, CY + Gap, CX, CY + Gap + TickLen, ReticleColor, 1.5f);

	// Sub-reticle momentum meter while gathering [R] Fireball
	if (SkillPres.bFireballGathering)
	{
		const float MeterW = 110.f;
		const float MeterAlpha = SkillPres.FireballGatherAlpha;
		const FLinearColor MeterCol(1.0f, 0.44f, 0.12f, 0.95f);
		DrawRect(FLinearColor(0.02f, 0.02f, 0.025f, 0.80f), CX - MeterW * 0.5f - 2.f, CY + 20.f, MeterW + 4.f, 8.f);
		DrawRect(MeterCol, CX - MeterW * 0.5f, CY + 22.f, MeterW * FMath::Clamp(MeterAlpha, 0.f, 1.f), 4.f);
	}

	// 2. Combat Event & Active Combo Node Feedback Text (below reticle)
	if (Combat && Combat->GetLastEventAge() < 1.35f && !Combat->GetLastCombatEventText().IsEmpty())
	{
		const float Fade = FMath::Clamp(1.0f - (Combat->GetLastEventAge() / 1.35f), 0.f, 1.f);
		const FString& Evt = Combat->GetLastCombatEventText();
		const FLinearColor EvtCol = Combat->IsInParryWindow()
			? FLinearColor(1.0f, 0.80f, 0.25f, Fade)
			: (Combat->IsHeavyAttack()
				? FLinearColor(0.98f, 0.58f, 0.28f, Fade)
				: FLinearColor(0.92f, 0.88f, 0.80f, Fade));
		DrawText(Evt, EvtCol, CX - 95.f, CY + 34.f, GEngine->GetSmallFont(), 1.12f);
	}

	// 3. Bottom-Left Vitals (HP, Stamina, Mana, Posture)
	if (Attrs)
	{
		BeginHudScale();
		const float BX = 36.f;
		const float BY = Canvas->ClipY / HudDpiScale - 144.f;
		const float BW = 250.f;

		if (SkillPres.bFrostAuraActive)
		{
			DrawRect(FLinearColor(0.06f, 0.18f, 0.24f, 0.76f), BX - 2.f, BY - 26.f, 254.f, 20.f);
			DrawText(FString::Printf(TEXT("FROST AURA WARD (-25%% DMG)  %.1fs"), SkillPres.FrostAuraRemaining),
				FLinearColor(0.50f, 0.90f, 1.0f, 0.98f), BX + 6.f, BY - 23.f, GEngine->GetSmallFont(), 0.90f);
		}

		const float HpPct = Attrs->GetMaxHealth() > 0.f ? Attrs->GetHealth() / Attrs->GetMaxHealth() : 0.f;
		const float StPct = Attrs->GetMaxStamina() > 0.f ? Attrs->GetStamina() / Attrs->GetMaxStamina() : 0.f;
		const float MpPct = Attrs->GetMaxMana() > 0.f ? Attrs->GetMana() / Attrs->GetMaxMana() : 0.f;
		const float PoPct = Attrs->GetMaxPosture() > 0.f ? Attrs->GetPosture() / Attrs->GetMaxPosture() : 0.f;

		{
			float LabW = 0.f, LabH = 0.f;
			GetTextSize(FString::Printf(TEXT("STA %.0f / %.0f"), Attrs->GetMaxStamina(), Attrs->GetMaxStamina()), LabW, LabH, GEngine->GetSmallFont(), 0.92f);
			BottomLeftVitalsRight = (BX + BW + 10.f + LabW + 16.f) * HudDpiScale;
		}
		DrawBar(BX, BY,        BW, 16.f, HpPct, FLinearColor(0.58f, 0.12f, 0.12f, 0.92f),
			FString::Printf(TEXT("HP  %.0f / %.0f"), Attrs->GetHealth(), Attrs->GetMaxHealth()));
		DrawBar(BX, BY + 25.f, BW, 13.f, StPct, FLinearColor(0.32f, 0.50f, 0.28f, 0.92f),
			FString::Printf(TEXT("STA %.0f / %.0f"), Attrs->GetStamina(), Attrs->GetMaxStamina()));
		DrawBar(BX, BY + 47.f, BW, 13.f, MpPct, FLinearColor(0.18f, 0.42f, 0.78f, 0.94f),
			FString::Printf(TEXT("MP  %.0f / %.0f"), Attrs->GetMana(), Attrs->GetMaxMana()));
		DrawBar(BX, BY + 69.f, BW, 10.f, PoPct, FLinearColor(0.58f, 0.56f, 0.48f, 0.90f),
			FString::Printf(TEXT("POS %.0f / %.0f"), Attrs->GetPosture(), Attrs->GetMaxPosture()));
		EndHudScale();
	}

	// 3b. Bottom-Center 4-Slot GAS Active Skill Bar ([Q] [E] [R] [F])
	if (Skills)
	{
		const EAshenSkillSlot Slots[4] =
		{
			EAshenSkillSlot::MainSkill1,
			EAshenSkillSlot::MainSkill2,
			EAshenSkillSlot::SubclassSkill,
			EAshenSkillSlot::ComboSkill
		};
		const float CardW = 132.f;
		const float CardH = 68.f;
		const float CardGap = 12.f;
		const float TotalW = CardW * 4.f + CardGap * 3.f;
		// Centered, but never over the vitals' value labels (narrow windows): shift right instead.
		BeginHudScale();
		const float StartX = FMath::Max(CX / HudDpiScale - TotalW * 0.5f, BottomLeftVitalsRight / HudDpiScale);
		const float CardY = Canvas->ClipY / HudDpiScale - 94.f;

		for (int32 i = 0; i < 4; ++i)
		{
			const FAshenSkillSlotHUDState SlotState = Skills->GetSlotHUDState(Slots[i]);
			DrawSkillSlotCard(StartX + i * (CardW + CardGap), CardY, CardW, CardH, SlotState);
		}
		EndHudScale();
	}

	// 4. Compact Top-Left one-handed sword + 4-Slot Skill Legend (developer overlay)
	if (bShowDevOverlays)
	{
		const FLinearColor LegendBg(0.03f, 0.03f, 0.035f, 0.55f);
		const FLinearColor LegendTxt(0.84f, 0.82f, 0.76f, 0.90f);
		DrawRect(LegendBg, 24.f, 22.f, 455.f, 196.f);
		DrawText(TEXT("ASHEN SPIRE — VERTICAL SLICE (STAGE 2)"), FLinearColor(0.95f, 0.78f, 0.45f, 0.96f), 36.f, 30.f, GEngine->GetSmallFont(), 1.05f);
		DrawText(TEXT("LMB Tap: Light (L1 -> L2 -> L3 Overhead AP)  |  LMB Hold: Heavy (H1 <-> H2 Sweeps)"), LegendTxt, 36.f, 52.f, GEngine->GetSmallFont(), 0.92f);
		DrawText(TEXT("Mixups: L1->H2 | L2->H1 | H1->L2 | H2->L3  |  RMB: Block / Timed Parry"), FLinearColor(0.95f, 0.75f, 0.48f, 0.92f), 36.f, 70.f, GEngine->GetSmallFont(), 0.92f);
		DrawText(TEXT("RMB + LMB Tap: Open-Palm Push  |  Hold: Push-Attack -> L3 / H1"), LegendTxt, 36.f, 88.f, GEngine->GetSmallFont(), 0.92f);
		DrawText(TEXT("Shift: Sprint | Alt: Dodge | [X]: Loot/Take | [Z]: Quick-Loot | [C]: Push | [H]: Inspect"),
			LegendTxt, 36.f, 106.f, GEngine->GetSmallFont(), 0.90f);
		DrawText(TEXT("[Q]: Kick (guard-break)   |   [E]: Battle Surge (meter -> speed + poise)"), FLinearColor(0.98f, 0.76f, 0.34f, 0.95f), 36.f, 128.f, GEngine->GetSmallFont(), 0.92f);
		DrawText(TEXT("[R] Subclass: Blade Fireball  |   [F] Combo: Frost Aura (Chill + Ward)"), FLinearColor(0.55f, 0.88f, 1.0f, 0.95f), 36.f, 146.f, GEngine->GetSmallFont(), 0.92f);
		DrawText(TEXT("[Tab/MMB] 3P Orbit  |  [J] Chest A/B  |  [K] Armor  |  [U] Scabbard  |  [F6] LookDev"), FLinearColor(0.60f, 0.94f, 0.82f, 0.98f), 36.f, 170.f, GEngine->GetSmallFont(), 0.90f);
	}

	// 5. Projected Enemy Health / Posture / Parry-Tell / Posture-Break Bars
	for (TActorIterator<AAshenEnemyCharacter> It(GetWorld()); It; ++It)
	{
		AAshenEnemyCharacter* Enemy = *It;
		if (!Enemy || Enemy->IsDefeated())
		{
			continue;
		}
		const UAshenAttributeSet* EAttrs = Enemy->GetAttributeSet();
		const UAshenCombatComponent* ECombat = Enemy->GetCombatComponent();
		if (!EAttrs || !ECombat)
		{
			continue;
		}
		// Keep distant dungeon rooms cleanly uncluttered until the player nears them,
		// and don't spoil enemies hidden behind solid walls/doorway cheeks with floating healthbars!
		if (FVector::DistSquared(Knight->GetActorLocation(), Enemy->GetActorLocation()) > FMath::Square(2100.f))
		{
			continue;
		}
		{
			FVector EyeLoc;
			FRotator EyeRot;
			Knight->GetActorEyesViewPoint(EyeLoc, EyeRot);
			FHitResult VisHit;
			FCollisionObjectQueryParams ObjParams;
			ObjParams.AddObjectTypesToQuery(ECC_WorldStatic);
			ObjParams.AddObjectTypesToQuery(ECC_WorldDynamic);
			FCollisionQueryParams VisParams(SCENE_QUERY_STAT(AshenHUDEnemyLOS), false, Knight);
			VisParams.AddIgnoredActor(Enemy);
			if (GetWorld()->LineTraceSingleByObjectType(VisHit, EyeLoc, Enemy->GetActorLocation() + FVector(0.f, 0.f, 55.f), ObjParams, VisParams))
			{
				continue;
			}
		}

		const FVector HeadWorld = Enemy->GetActorLocation() + FVector(0.f, 0.f, 124.f * Enemy->GetActorScale3D().Z);
		const FVector Proj = Project(HeadWorld);
		if (Proj.Z <= 0.f)
		{
			continue;
		}

		const float EW = 156.f;
		const float EX = Proj.X - EW * 0.5f;
		const float EY = Proj.Y - 26.f;

		const float EHpPct = EAttrs->GetMaxHealth() > 0.f ? EAttrs->GetHealth() / EAttrs->GetMaxHealth() : 0.f;
		const float EPoPct = EAttrs->GetMaxPosture() > 0.f ? EAttrs->GetPosture() / EAttrs->GetMaxPosture() : 0.f;

		DrawText(Enemy->EnemyDisplayName, FLinearColor(0.92f, 0.88f, 0.80f, 0.92f), EX, EY - 16.f, GEngine->GetSmallFont(), 0.88f);
		DrawRect(FLinearColor(0.02f, 0.02f, 0.025f, 0.78f), EX - 2.f, EY - 2.f, EW + 4.f, 12.f);
		DrawRect(FLinearColor(0.65f, 0.14f, 0.14f, 0.95f), EX, EY, EW * FMath::Clamp(EHpPct, 0.f, 1.f), 8.f);

		DrawRect(FLinearColor(0.02f, 0.02f, 0.025f, 0.78f), EX - 2.f, EY + 11.f, EW + 4.f, 8.f);
		const FLinearColor PosCol = ECombat->IsPostureBroken()
			? FLinearColor(1.0f, 0.32f, 0.12f, 0.95f)
			: FLinearColor(0.84f, 0.72f, 0.36f, 0.92f);
		DrawRect(PosCol, EX, EY + 12.f, EW * FMath::Clamp(EPoPct, 0.f, 1.f), 5.f);

		if (Enemy->IsKnockedDown())
		{
			DrawText(TEXT("KNOCKED DOWN — EXECUTE!"), FLinearColor(1.0f, 0.52f, 0.16f, 0.98f), EX - 12.f, EY - 34.f, GEngine->GetSmallFont(), 1.0f);
		}
		else if (ECombat->IsPostureBroken())
		{
			DrawText(TEXT("POSTURE BROKEN — RIPOSTE!"), FLinearColor(1.0f, 0.76f, 0.22f, 0.98f), EX - 12.f, EY - 34.f, GEngine->GetSmallFont(), 1.0f);
		}
		else if (ECombat->IsInParryableTell())
		{
			DrawText(TEXT("[!] PARRY TELL"), FLinearColor(1.0f, 0.42f, 0.18f, 0.98f), EX + 32.f, EY - 34.f, GEngine->GetSmallFont(), 0.95f);
		}
		else if (ECombat->IsBlocking())
		{
			DrawText(TEXT("GUARDING (RMB+LMB: PUSH)"), FLinearColor(0.62f, 0.78f, 0.95f, 0.92f), EX - 4.f, EY - 34.f, GEngine->GetSmallFont(), 0.90f);
		}
		else if (ECombat->IsChilled())
		{
			DrawText(TEXT("[CHILLED — SLOWED]"), FLinearColor(0.42f, 0.88f, 1.0f, 0.96f), EX + 14.f, EY - 34.f, GEngine->GetSmallFont(), 0.90f);
		}
	}

	// 6. Squad bark subtitles, Test Room arena prompt, and Corpse Loot / Weapon Pickup HUD
	DrawSquadBarkSubtitles();
	if (bShowDevOverlays)
	{
		DrawTestRoomArenaPrompt(Knight);
	}
	DrawLootPromptsAndPouch(Knight);
}

void AAshenHUD::PushSquadBarkSubtitle(const FString& Speaker, const FText& Text, float DurationSec)
{
	if (Text.IsEmpty())
	{
		return;
	}
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	ActiveSubtitles.RemoveAll([Now](const FAshenHUDSubtitleEntry& E) { return E.ExpireWorldTime <= Now; });

	FAshenHUDSubtitleEntry Entry;
	Entry.Speaker = Speaker;
	Entry.Text = Text;
	Entry.TotalDuration = FMath::Clamp(DurationSec, 0.8f, 6.0f);
	Entry.ExpireWorldTime = Now + static_cast<double>(Entry.TotalDuration);
	if (ActiveSubtitles.Num() >= 3)
	{
		ActiveSubtitles.RemoveAt(0);
	}
	ActiveSubtitles.Add(MoveTemp(Entry));
}

int32 AAshenHUD::GetActiveSubtitleCount() const
{
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	int32 Count = 0;
	for (const FAshenHUDSubtitleEntry& E : ActiveSubtitles)
	{
		if (E.ExpireWorldTime > Now)
		{
			Count++;
		}
	}
	return Count;
}

EAshenThreatEdge AAshenHUD::ClassifyOffScreenThreatEdge(
	const FVector& ViewerLoc, const FVector& ViewerFwd, const FVector& ViewerRight,
	const FVector& ThreatLoc, float& OutSignedAngleDeg)
{
	OutSignedAngleDeg = 0.f;
	FVector ToThreat = ThreatLoc - ViewerLoc;
	ToThreat.Z = 0.f;
	if (!ToThreat.Normalize())
	{
		return EAshenThreatEdge::Front;
	}
	FVector Fwd = ViewerFwd;
	Fwd.Z = 0.f;
	if (!Fwd.Normalize())
	{
		Fwd = FVector::ForwardVector;
	}
	FVector Right = ViewerRight;
	Right.Z = 0.f;
	if (!Right.Normalize())
	{
		Right = FVector::CrossProduct(FVector::UpVector, Fwd).GetSafeNormal();
	}

	const float FwdDot = FVector::DotProduct(Fwd, ToThreat);
	const float RightDot = FVector::DotProduct(Right, ToThreat);
	OutSignedAngleDeg = FMath::RadiansToDegrees(FMath::Atan2(RightDot, FwdDot));
	const float AbsAngle = FMath::Abs(OutSignedAngleDeg);
	if (AbsAngle >= 135.f)
	{
		return EAshenThreatEdge::Rear;
	}
	if (AbsAngle >= 40.f)
	{
		return (OutSignedAngleDeg >= 0.f) ? EAshenThreatEdge::Right : EAshenThreatEdge::Left;
	}
	return EAshenThreatEdge::Front;
}

void AAshenHUD::DrawDirectionalEdgeVignette(EAshenThreatEdge Edge, float Intensity)
{
	if (!Canvas || Intensity <= 0.01f || Edge == EAshenThreatEdge::Front)
	{
		return;
	}
	const float W = Canvas->ClipX;
	const float H = Canvas->ClipY;
	constexpr int32 Strips = 14;
	const float DepthX = FMath::Clamp(W * 0.11f, 70.f, 150.f);
	const float DepthY = FMath::Clamp(H * 0.12f, 65.f, 130.f);

	for (int32 i = 0; i < Strips; ++i)
	{
		const float T0 = static_cast<float>(i) / static_cast<float>(Strips);
		const float T1 = static_cast<float>(i + 1) / static_cast<float>(Strips);
		const float Falloff = FMath::Square(1.0f - T0);
		// Vermintide-2-style darkened screen-edge shadow with a faint warm-crimson outer rim
		const float DarkAlpha = FMath::Clamp(0.54f * Intensity * Falloff, 0.f, 0.72f);
		const float RimBlend = FMath::Pow(1.0f - T0, 4.f);
		const FLinearColor StripCol(
			FMath::Lerp(0.02f, 0.36f, RimBlend),
			FMath::Lerp(0.01f, 0.04f, RimBlend),
			FMath::Lerp(0.015f, 0.02f, RimBlend),
			DarkAlpha);

		if (Edge == EAshenThreatEdge::Left)
		{
			const float X0 = T0 * DepthX;
			const float SliceW = (T1 - T0) * DepthX + 1.f;
			DrawRect(StripCol, X0, H * 0.08f, SliceW, H * 0.84f);
		}
		else if (Edge == EAshenThreatEdge::Right)
		{
			const float X0 = W - T1 * DepthX;
			const float SliceW = (T1 - T0) * DepthX + 1.f;
			DrawRect(StripCol, X0, H * 0.08f, SliceW, H * 0.84f);
		}
		else if (Edge == EAshenThreatEdge::Rear)
		{
			const float Y0 = H - T1 * DepthY;
			const float SliceH = (T1 - T0) * DepthY + 1.f;
			DrawRect(StripCol, W * 0.10f, Y0, W * 0.80f, SliceH);
		}
	}
}

void AAshenHUD::DrawOffScreenThreatWarnings(AAshenCharacter* Knight)
{
	if (!Knight || !GetWorld())
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	Knight->PruneExpiredOffScreenThreats(Now);
	const TArray<FAshenOffScreenThreatIndicator>& Threats = Knight->GetActiveOffScreenThreats();
	if (Threats.Num() == 0)
	{
		return;
	}

	const FVector ViewerLoc = Knight->GetActorLocation();
	FVector ViewerFwd = Knight->GetActorForwardVector();
	FVector ViewerRight = Knight->GetActorRightVector();
	if (const UCameraComponent* Cam = Knight->GetFirstPersonCamera())
	{
		ViewerFwd = Cam->GetForwardVector();
		ViewerRight = Cam->GetRightVector();
	}

	float EdgeMax[4] = { 0.f, 0.f, 0.f, 0.f };
	for (const FAshenOffScreenThreatIndicator& Threat : Threats)
	{
		const float Elapsed = static_cast<float>(Now - Threat.StartWorldTime);
		const float Dur = FMath::Max(0.25f, Threat.DurationSeconds);
		const float Alpha = FMath::Clamp(Elapsed / Dur, 0.f, 1.f);
		// Quick rise (0..15%), steady warning (15..65%), smooth fade (65..100%)
		float Env = 1.f;
		if (Alpha < 0.15f)
		{
			Env = Alpha / 0.15f;
		}
		else if (Alpha > 0.65f)
		{
			Env = 1.f - ((Alpha - 0.65f) / 0.35f);
		}

		float SignedDeg = 0.f;
		const EAshenThreatEdge Edge = ClassifyOffScreenThreatEdge(ViewerLoc, ViewerFwd, ViewerRight, Threat.AttackerLocation, SignedDeg);
		EdgeMax[static_cast<int32>(Edge)] = FMath::Max(EdgeMax[static_cast<int32>(Edge)], Env);

		// On rear-flank diagonals (115..155 deg), softly blend adjacent side+rear edges so diagonal threats read naturally
		const float AbsDeg = FMath::Abs(SignedDeg);
		if (AbsDeg >= 115.f && AbsDeg <= 155.f)
		{
			const EAshenThreatEdge SideEdge = (SignedDeg >= 0.f) ? EAshenThreatEdge::Right : EAshenThreatEdge::Left;
			EdgeMax[static_cast<int32>(SideEdge)] = FMath::Max(EdgeMax[static_cast<int32>(SideEdge)], Env * 0.55f);
			EdgeMax[static_cast<int32>(EAshenThreatEdge::Rear)] = FMath::Max(EdgeMax[static_cast<int32>(EAshenThreatEdge::Rear)], Env * 0.55f);
		}
	}

	DrawDirectionalEdgeVignette(EAshenThreatEdge::Left,  EdgeMax[static_cast<int32>(EAshenThreatEdge::Left)]);
	DrawDirectionalEdgeVignette(EAshenThreatEdge::Right, EdgeMax[static_cast<int32>(EAshenThreatEdge::Right)]);
	DrawDirectionalEdgeVignette(EAshenThreatEdge::Rear,  EdgeMax[static_cast<int32>(EAshenThreatEdge::Rear)]);
}

void AAshenHUD::DrawSquadBarkSubtitles()
{
	if (!Canvas || !GetWorld() || ActiveSubtitles.Num() == 0)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	ActiveSubtitles.RemoveAll([Now](const FAshenHUDSubtitleEntry& E) { return E.ExpireWorldTime <= Now; });
	if (ActiveSubtitles.Num() == 0)
	{
		return;
	}

	UFont* Font = GEngine ? GEngine->GetSmallFont() : nullptr;
	BeginHudScale();
	const float CX = Canvas->ClipX * 0.5f / HudDpiScale;
	float CurY = Canvas->ClipY / HudDpiScale - 124.f;

	for (int32 i = ActiveSubtitles.Num() - 1; i >= 0; --i)
	{
		const FAshenHUDSubtitleEntry& Entry = ActiveSubtitles[i];
		const float Rem = static_cast<float>(Entry.ExpireWorldTime - Now);
		const float Fade = FMath::Clamp(Rem / 0.50f, 0.f, 1.f);
		const FString Line = FString::Printf(TEXT("%s: \"%s\""), *Entry.Speaker, *Entry.Text.ToString());
		float TextW = 0.f;
		float TextH = 0.f;
		GetTextSize(Line, TextW, TextH, Font, 1.0f);

		const float PadX = 14.f;
		const float PadY = 5.f;
		const float BoxW = TextW + PadX * 2.f;
		const float BoxH = FMath::Max(22.f, TextH + PadY * 2.f);
		const float BoxX = FMath::Max(CX - BoxW * 0.5f, BottomLeftVitalsRight / HudDpiScale);
		const float BoxY = CurY - BoxH;

		DrawRect(FLinearColor(0.02f, 0.02f, 0.025f, 0.72f * Fade), BoxX, BoxY, BoxW, BoxH);
		DrawRect(FLinearColor(0.76f, 0.58f, 0.28f, 0.70f * Fade), BoxX, BoxY, 3.f, BoxH);
		DrawText(Line, FLinearColor(0.95f, 0.91f, 0.82f, 0.96f * Fade), BoxX + PadX, BoxY + PadY, Font, 1.0f);
		CurY = BoxY - 6.f;
	}
	EndHudScale();
}

void AAshenHUD::DrawTestRoomArenaPrompt(AAshenCharacter* Knight)
{
	if (!Canvas || !GetWorld())
	{
		return;
	}
	const AAshenTestRoomGameMode* TestGM = GetWorld()->GetAuthGameMode<AAshenTestRoomGameMode>();
	if (!TestGM)
	{
		return;
	}

	FString HeaderLine;
	FString PadPrompt;
	TestGM->GetArenaHUDLines(Knight, HeaderLine, PadPrompt);
	UFont* Font = GEngine ? GEngine->GetSmallFont() : nullptr;

	if (!HeaderLine.IsEmpty())
	{
		float W = 0.f, H = 0.f;
		GetTextSize(HeaderLine, W, H, Font, 0.94f);
		// Position cleanly below the 22..218 controls legend box so the arena status banner never overlaps legend line 1.
		const float BannerY = 226.f;
		DrawRect(FLinearColor(0.02f, 0.02f, 0.03f, 0.78f), 24.f, BannerY, W + 22.f, H + 12.f);
		DrawRect(FLinearColor(0.84f, 0.66f, 0.28f, 0.90f), 24.f, BannerY, 3.f, H + 12.f);
		DrawText(HeaderLine, FLinearColor(0.96f, 0.92f, 0.82f, 0.96f), 35.f, BannerY + 6.f, Font, 0.94f);
	}

	if (!PadPrompt.IsEmpty())
	{
		float W = 0.f, H = 0.f;
		GetTextSize(PadPrompt, W, H, Font, 1.05f);
		const float CX = Canvas->ClipX * 0.5f;
		const float Y = Canvas->ClipY * 0.66f;
		DrawRect(FLinearColor(0.02f, 0.02f, 0.03f, 0.82f), CX - W * 0.5f - 16.f, Y - 6.f, W + 32.f, H + 14.f);
		DrawText(PadPrompt, FLinearColor(1.0f, 0.84f, 0.36f, 0.98f), CX - W * 0.5f, Y, Font, 1.05f);
	}
}

void AAshenHUD::DrawBar(float X, float Y, float W, float H, float Pct, const FLinearColor& FillColor, const FString& Label)
{
	const float Clamped = FMath::Clamp(Pct, 0.f, 1.f);
	DrawRect(FLinearColor(0.02f, 0.02f, 0.025f, 0.78f), X - 2.f, Y - 2.f, W + 4.f, H + 4.f);
	DrawRect(FillColor, X, Y, W * Clamped, H);
	DrawText(Label, FLinearColor(0.92f, 0.90f, 0.86f, 0.92f), X + W + 10.f, Y - 1.f, GEngine->GetSmallFont(), 0.92f);
}

void AAshenHUD::DrawSkillSlotCard(float X, float Y, float W, float H, const FAshenSkillSlotHUDState& SlotState)
{
	const bool bOnCooldown = SlotState.CooldownRemaining > 0.05f;
	const bool bReady = SlotState.bHasSkill && !bOnCooldown && SlotState.bHasEnoughResource;

	// Outer accent border (glows brighter while charging or active)
	FLinearColor BorderCol = SlotState.bHasSkill ? SlotState.AccentColor : FLinearColor(0.32f, 0.32f, 0.35f, 0.65f);
	if (SlotState.bIsCharging || SlotState.bIsActive)
	{
		BorderCol.A = 1.0f;
	}
	else if (!bReady)
	{
		BorderCol = FLinearColor(BorderCol.R * 0.42f, BorderCol.G * 0.42f, BorderCol.B * 0.42f, 0.65f);
	}
	else
	{
		BorderCol.A = 0.88f;
	}

	DrawRect(BorderCol, X - 2.f, Y - 2.f, W + 4.f, H + 4.f);
	DrawRect(FLinearColor(0.03f, 0.032f, 0.04f, 0.84f), X, Y, W, H);

	// Top accent header bar
	DrawRect(FLinearColor(BorderCol.R * 0.35f, BorderCol.G * 0.35f, BorderCol.B * 0.35f, 0.60f), X, Y, W, 18.f);

	// Keybind + Role Header
	const FString HeaderText = FString::Printf(TEXT("[%s]  %s"), *SlotState.KeyLabel, *SlotState.RoleLabel);
	DrawText(HeaderText, bReady || SlotState.bIsActive || SlotState.bIsCharging ? FLinearColor(0.98f, 0.95f, 0.88f, 0.98f) : FLinearColor(0.65f, 0.65f, 0.68f, 0.85f),
		X + 6.f, Y + 2.f, GEngine->GetSmallFont(), 0.86f);

	if (!SlotState.bHasSkill)
	{
		DrawText(TEXT("EMPTY"), FLinearColor(0.50f, 0.50f, 0.54f, 0.75f), X + 36.f, Y + 30.f, GEngine->GetSmallFont(), 0.90f);
		return;
	}

	// Skill Name
	const FLinearColor NameCol = bReady || SlotState.bIsActive || SlotState.bIsCharging
		? FLinearColor(0.95f, 0.92f, 0.86f, 0.98f)
		: FLinearColor(0.58f, 0.58f, 0.62f, 0.88f);
	DrawText(SlotState.SkillName, NameCol, X + 6.f, Y + 24.f, GEngine->GetSmallFont(), 0.88f);

	// Resource Cost Badge
	if (SlotState.ResourceCost > 0.f && SlotState.ResourceType != EAshenSkillResourceType::None)
	{
		const FString ResTag = (SlotState.ResourceType == EAshenSkillResourceType::Mana) ? TEXT("MP") : TEXT("STA");
		const FLinearColor ResCol = !SlotState.bHasEnoughResource
			? FLinearColor(0.95f, 0.25f, 0.22f, 0.98f)
			: (SlotState.ResourceType == EAshenSkillResourceType::Mana
				? FLinearColor(0.45f, 0.78f, 1.0f, 0.92f)
				: FLinearColor(0.56f, 0.82f, 0.50f, 0.92f));
		DrawText(FString::Printf(TEXT("%.0f %s"), SlotState.ResourceCost, *ResTag), ResCol, X + 6.f, Y + 46.f, GEngine->GetSmallFont(), 0.84f);
	}

	// Live Hold-to-Charge Bar (any HoldToCharge skill)
	if (SlotState.bIsCharging)
	{
		DrawRect(FLinearColor(0.98f, 0.78f, 0.22f, 0.32f), X, Y + 18.f, W * FMath::Clamp(SlotState.ChargeAlpha, 0.f, 1.f), H - 18.f);
		DrawText(FString::Printf(TEXT("%.0f%%"), SlotState.ChargeAlpha * 100.f), FLinearColor(1.0f, 0.88f, 0.35f, 1.0f), X + W - 40.f, Y + 45.f, GEngine->GetSmallFont(), 0.92f);
		return;
	}

	// Live Active Aura / Duration Bar ([F] Frost Aura, [E] Battle Surge)
	if (SlotState.bIsActive && SlotState.ActiveTotal > 0.5f)
	{
		const float ActivePct = FMath::Clamp(SlotState.ActiveRemaining / SlotState.ActiveTotal, 0.f, 1.f);
		DrawRect(FLinearColor(SlotState.AccentColor.R, SlotState.AccentColor.G, SlotState.AccentColor.B, 0.32f), X, Y + H - 7.f, W * ActivePct, 7.f);
		DrawText(FString::Printf(TEXT("ACTIVE %.1fs"), SlotState.ActiveRemaining), FLinearColor(0.98f, 0.86f, 0.45f, 1.0f), X + W - 68.f, Y + 46.f, GEngine->GetSmallFont(), 0.82f);
		return;
	}

	// Meter-Driven Skill Progress Bar ([E] Battle Surge)
	if (SlotState.bUsesMeter)
	{
		const float MeterPct = FMath::Clamp(SlotState.MeterAlpha, 0.f, 1.f);
		DrawRect(FLinearColor(0.08f, 0.08f, 0.09f, 0.85f), X, Y + H - 7.f, W, 7.f);
		DrawRect(FLinearColor(SlotState.AccentColor.R, SlotState.AccentColor.G, SlotState.AccentColor.B, bReady ? 0.95f : 0.72f), X, Y + H - 7.f, W * MeterPct, 7.f);
		if (bReady)
		{
			DrawText(TEXT("READY"), FLinearColor(0.65f, 0.92f, 0.65f, 0.95f), X + W - 44.f, Y + 46.f, GEngine->GetSmallFont(), 0.82f);
		}
		else
		{
			DrawText(FString::Printf(TEXT("%.0f%%"), MeterPct * 100.f), FLinearColor(0.92f, 0.78f, 0.56f, 0.92f), X + W - 36.f, Y + 46.f, GEngine->GetSmallFont(), 0.82f);
		}
		return;
	}

	// Real-time GAS Cooldown Dark Sweep + Seconds Counter
	if (bOnCooldown)
	{
		const float CdPct = (SlotState.CooldownTotal > KINDA_SMALL_NUMBER)
			? FMath::Clamp(SlotState.CooldownRemaining / SlotState.CooldownTotal, 0.f, 1.f)
			: 1.f;
		const float CoverH = (H - 18.f) * CdPct;
		DrawRect(FLinearColor(0.01f, 0.01f, 0.015f, 0.68f), X, Y + H - CoverH, W, CoverH);
		DrawText(FString::Printf(TEXT("%.1fs"), SlotState.CooldownRemaining), FLinearColor(1.0f, 0.82f, 0.45f, 0.98f), X + W - 38.f, Y + 45.f, GEngine->GetSmallFont(), 0.95f);
	}
	else if (bReady)
	{
		DrawText(TEXT("READY"), FLinearColor(0.65f, 0.92f, 0.65f, 0.88f), X + W - 44.f, Y + 46.f, GEngine->GetSmallFont(), 0.82f);
	}
}

void AAshenHUD::DrawLootPromptsAndPouch(AAshenCharacter* Knight)
{
	if (!Canvas || !Knight)
	{
		return;
	}
	const float CX = Canvas->ClipX * 0.5f;
	const float CY = Canvas->ClipY * 0.5f;

	// Compact top-right loot pouch readout (Coin / Cores / Crystals / Scavenged items)
	if (const UAshenInventoryComponent* Inv = Knight->GetInventoryComponent())
	{
		const float Sc = HudDpiScale;
		const FString PouchLine = FString::Printf(
			TEXT("COIN %d   |   CORES %d   |   CRYSTALS %d   |   PACK %d"),
			Inv->GetCoins(), Inv->GetMonsterCores(), Inv->GetCrystals(), Inv->GetTotalItemCount());
		float TextW = 0.f, TextH = 0.f;
		GetTextSize(PouchLine, TextW, TextH, GEngine->GetSmallFont(), 0.86f * Sc);
		// Column is as wide as the longest line (never clips the counts) and is shared with the expedition card below.
		TopRightStackWidth = FMath::Max(TopRightStackWidth, TextW + 20.f * Sc);
		const float PW = TopRightStackWidth;
		const float PX = Canvas->ClipX - PW - 24.f * Sc;
		const float PY = 18.f * Sc;
		const float PH = FMath::Max(32.f * Sc, TextH + 16.f * Sc);
		TopRightStackX = PX;
		DrawRect(FLinearColor(0.03f, 0.03f, 0.038f, 0.62f), PX, PY, PW, PH);
		DrawRect(FLinearColor(0.74f, 0.58f, 0.28f, 0.50f), PX, PY, PW, 2.f * Sc);
		DrawText(PouchLine, FLinearColor(0.95f, 0.86f, 0.56f, 0.96f), PX + 10.f * Sc, PY + 8.f * Sc, GEngine->GetSmallFont(), 0.86f * Sc);
		TopRightStackBottom = PY + PH + 6.f * Sc;
	}

	// Context-sensitive reticle interact prompt when not already inside the Skyrim loot menu
	if (!Knight->IsLootMenuOpen())
	{
		FString PromptText;
		FLinearColor PromptCol(0.96f, 0.84f, 0.48f, 0.98f);

		if (const AAshenDroppedWeaponPickup* WeaponPickup = Knight->GetFocusedWeaponPickup())
		{
			PromptText = FString::Printf(TEXT("[X] Pick Up %s"), *WeaponPickup->GetWeaponDisplayName().ToString());
			PromptCol = FLinearColor(0.95f, 0.78f, 0.42f, 0.98f);
		}
		else if (const AAshenEnemyCharacter* Corpse = Knight->GetFocusedLootCorpse())
		{
			const UAshenLootComponent* LootComp = Corpse->GetLootComponent();
			if (LootComp && LootComp->HasQuickLootCurrencies())
			{
				PromptText = FString::Printf(TEXT("[X] Loot %s   |   [Z] Quick-Loot Coin / Cores"), *Corpse->EnemyDisplayName);
			}
			else if (LootComp && LootComp->HasAnyLoot())
			{
				PromptText = FString::Printf(TEXT("[X] Loot %s"), *Corpse->EnemyDisplayName);
			}
			else
			{
				PromptText = FString::Printf(TEXT("[X] Search %s  [EMPTY]"), *Corpse->EnemyDisplayName);
				PromptCol = FLinearColor(0.66f, 0.64f, 0.60f, 0.88f);
			}
		}

		if (!PromptText.IsEmpty())
		{
			float TW = 0.f;
			float TH = 0.f;
			GetTextSize(PromptText, TW, TH, GEngine->GetSmallFont(), 1.02f);
			const float BoxW = TW + 28.f;
			const float BoxH = 30.f;
			const float BX = CX - BoxW * 0.5f;
			const float BY = CY + 62.f;
			DrawRect(FLinearColor(0.03f, 0.03f, 0.04f, 0.82f), BX, BY, BoxW, BoxH);
			DrawRect(FLinearColor(0.74f, 0.58f, 0.28f, 0.75f), BX, BY, BoxW, 2.f);
			DrawText(PromptText, PromptCol, BX + 14.f, BY + 7.f, GEngine->GetSmallFont(), 1.02f);
		}
	}

	// Brief gold toast banner above the skill bar when picking up items or quick-looting
	if (Knight->GetLastLootToastAge() < 2.6f && !Knight->GetLastLootToastText().IsEmpty())
	{
		const float Fade = FMath::Clamp(1.0f - FMath::Max(0.f, Knight->GetLastLootToastAge() - 1.6f), 0.f, 1.f);
		const FString& Toast = Knight->GetLastLootToastText();
		float TW = 0.f;
		float TH = 0.f;
		GetTextSize(Toast, TW, TH, GEngine->GetSmallFont(), 0.96f);
		BeginHudScale();
		const float BX = FMath::Max(CX / HudDpiScale - (TW + 24.f) * 0.5f, BottomLeftVitalsRight / HudDpiScale);
		const float BY = Canvas->ClipY / HudDpiScale - 134.f;
		DrawRect(FLinearColor(0.04f, 0.04f, 0.05f, 0.78f * Fade), BX, BY, TW + 24.f, 26.f);
		DrawText(Toast, FLinearColor(0.98f, 0.86f, 0.44f, 0.98f * Fade), BX + 12.f, BY + 5.f, GEngine->GetSmallFont(), 0.96f);
		EndHudScale();
	}
}
