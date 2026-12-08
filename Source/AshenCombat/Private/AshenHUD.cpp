// Copyright Ashen Spire. All Rights Reserved.

#include "AshenHUD.h"
#include "AshenAttributeSet.h"
#include "AshenCharacter.h"
#include "AshenCombatComponent.h"
#include "AshenEnemyCharacter.h"
#include "AshenGameMode.h"
#include "AshenSkillComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"

void AAshenHUD::DrawHUD()
{
	Super::DrawHUD();

	if (!Canvas)
	{
		return;
	}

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
		const float BX = 36.f;
		const float BY = Canvas->ClipY - 144.f;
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

		DrawBar(BX, BY,        BW, 16.f, HpPct, FLinearColor(0.58f, 0.12f, 0.12f, 0.92f),
			FString::Printf(TEXT("HP  %.0f / %.0f"), Attrs->GetHealth(), Attrs->GetMaxHealth()));
		DrawBar(BX, BY + 25.f, BW, 13.f, StPct, FLinearColor(0.32f, 0.50f, 0.28f, 0.92f),
			FString::Printf(TEXT("STA %.0f / %.0f"), Attrs->GetStamina(), Attrs->GetMaxStamina()));
		DrawBar(BX, BY + 47.f, BW, 13.f, MpPct, FLinearColor(0.18f, 0.42f, 0.78f, 0.94f),
			FString::Printf(TEXT("MP  %.0f / %.0f"), Attrs->GetMana(), Attrs->GetMaxMana()));
		DrawBar(BX, BY + 69.f, BW, 10.f, PoPct, FLinearColor(0.58f, 0.56f, 0.48f, 0.90f),
			FString::Printf(TEXT("POS %.0f / %.0f"), Attrs->GetPosture(), Attrs->GetMaxPosture()));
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
		const float StartX = CX - TotalW * 0.5f;
		const float CardY = Canvas->ClipY - 94.f;

		for (int32 i = 0; i < 4; ++i)
		{
			const FAshenSkillSlotHUDState SlotState = Skills->GetSlotHUDState(Slots[i]);
			DrawSkillSlotCard(StartX + i * (CardW + CardGap), CardY, CardW, CardH, SlotState);
		}
	}

	AAshenGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<AAshenGameMode>() : nullptr;
	if (!GM && GetWorld())
	{
		for (TActorIterator<AAshenGameMode> It(GetWorld()); It; ++It)
		{
			GM = *It;
			break;
		}
	}
	const bool bIsGauntletMode = (GM && GM->GetTotalWaves() > 0);

	// 4. Compact Top-Left one-handed sword + 4-Slot Skill Legend
	const FLinearColor LegendBg(0.03f, 0.03f, 0.035f, 0.55f);
	const FLinearColor LegendTxt(0.84f, 0.82f, 0.76f, 0.90f);
	DrawRect(LegendBg, 24.f, 22.f, 455.f, bIsGauntletMode ? 224.f : 196.f);
	DrawText(TEXT("ASHEN SPIRE — VERTICAL SLICE (STAGE 2)"), FLinearColor(0.95f, 0.78f, 0.45f, 0.96f), 36.f, 30.f, GEngine->GetSmallFont(), 1.05f);
	DrawText(TEXT("LMB Tap: Light (L1 -> L2 -> L3 Overhead AP)  |  LMB Hold: Heavy (H1 <-> H2 Sweeps)"), LegendTxt, 36.f, 52.f, GEngine->GetSmallFont(), 0.92f);
	DrawText(TEXT("Mixups: L1->H2 | L2->H1 | H1->L2 | H2->L3  |  RMB: Block / Timed Parry"), FLinearColor(0.95f, 0.75f, 0.48f, 0.92f), 36.f, 70.f, GEngine->GetSmallFont(), 0.92f);
	DrawText(TEXT("RMB + LMB Tap: Open-Palm Push  |  Hold: Push-Attack -> L3 / H1"), LegendTxt, 36.f, 88.f, GEngine->GetSmallFont(), 0.92f);
	DrawText(
		bIsGauntletMode
			? TEXT("Shift: Sprint  |  L-Alt: Dodge  |  C: Push  |  H: Inspect  |  G: Reset")
			: TEXT("Shift: Sprint  |  L-Alt: Dodge-Step  |  C: Quick Push  |  H: Inspect"),
		LegendTxt, 36.f, 106.f, GEngine->GetSmallFont(), 0.92f);
	DrawText(TEXT("[Q]: Kick (guard-break)   |   [E]: Battle Surge (meter -> speed + poise)"), FLinearColor(0.98f, 0.76f, 0.34f, 0.95f), 36.f, 128.f, GEngine->GetSmallFont(), 0.92f);
	DrawText(TEXT("[R] Subclass: Blade Fireball  |   [F] Combo: Frost Aura (Chill + Ward)"), FLinearColor(0.55f, 0.88f, 1.0f, 0.95f), 36.f, 146.f, GEngine->GetSmallFont(), 0.92f);
	if (bIsGauntletMode)
	{
		DrawText(TEXT("Press [G] to Reset Enemy & Refresh Cooldowns / Mana"), FLinearColor(0.75f, 0.80f, 0.84f, 0.88f), 36.f, 166.f, GEngine->GetSmallFont(), 0.90f);
	}

	DrawText(TEXT("[Tab/MMB] 3P Orbit  |  [J] Chest A/B  |  [K] Armor  |  [U] Scabbard  |  [F6] LookDev"), FLinearColor(0.60f, 0.94f, 0.82f, 0.98f), 36.f, bIsGauntletMode ? 190.f : 170.f, GEngine->GetSmallFont(), 0.90f);

	// 4b. Top-Center Gauntlet Wave Status & Transition / Victory Banners
	if (bIsGauntletMode)
	{
		const FAshenDuelWaveConfig* WaveCfg = GM->GetCurrentWaveConfig();
		const FString WaveTitle = WaveCfg ? WaveCfg->WaveTitle : TEXT("CHALLENGER");
		const FString HeaderStr = FString::Printf(TEXT("WAVE %d / %d  —  %s"), GM->GetCurrentWaveNumber(), GM->GetTotalWaves(), *WaveTitle);

		DrawRect(FLinearColor(0.03f, 0.03f, 0.035f, 0.62f), CX - 210.f, 22.f, 420.f, 48.f);
		DrawText(HeaderStr, FLinearColor(0.95f, 0.78f, 0.45f, 0.98f), CX - 140.f, 29.f, GEngine->GetSmallFont(), 1.15f);

		if (GM->GetGauntletState() == EAshenGauntletState::GauntletVictory)
		{
			DrawRect(FLinearColor(0.04f, 0.035f, 0.03f, 0.78f), CX - 260.f, 92.f, 520.f, 68.f);
			DrawText(TEXT("GAUNTLET CONQUERED — ALL 3 WAVES DEFEATED!"), FLinearColor(1.0f, 0.82f, 0.30f, 1.0f), CX - 215.f, 102.f, GEngine->GetSmallFont(), 1.25f);
			DrawText(TEXT("Press [G] to Restart Gauntlet"), FLinearColor(0.88f, 0.86f, 0.80f, 0.95f), CX - 108.f, 132.f, GEngine->GetSmallFont(), 1.0f);
		}
		else if (GM->GetGauntletState() == EAshenGauntletState::WaveTransition)
		{
			const FString TransStr = FString::Printf(TEXT("WAVE %d CLEARED — NEXT CHALLENGER IN %.1fs..."), GM->GetCurrentWaveNumber(), FMath::Max(0.f, GM->GetTransitionTimeRemaining()));
			DrawRect(FLinearColor(0.03f, 0.03f, 0.035f, 0.70f), CX - 235.f, 92.f, 470.f, 40.f);
			DrawText(TransStr, FLinearColor(0.96f, 0.82f, 0.48f, 0.98f), CX - 195.f, 104.f, GEngine->GetSmallFont(), 1.10f);
		}
		else if (GM->GetBannerTimeRemaining() > 0.f && WaveCfg)
		{
			const float Alpha = FMath::Clamp(GM->GetBannerTimeRemaining() / 0.8f, 0.f, 1.f);
			DrawRect(FLinearColor(0.03f, 0.03f, 0.035f, 0.65f * Alpha), CX - 250.f, 92.f, 500.f, 56.f);
			DrawText(WaveCfg->EnemyDisplayName, FLinearColor(0.98f, 0.78f, 0.38f, Alpha), CX - 125.f, 100.f, GEngine->GetSmallFont(), 1.20f);
			DrawText(WaveCfg->TacticalHint, FLinearColor(0.84f, 0.82f, 0.76f, 0.92f * Alpha), CX - 220.f, 124.f, GEngine->GetSmallFont(), 0.95f);
		}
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
		// Keep distant dungeon rooms cleanly unclutterd until the player nears them
		if (FVector::DistSquared(Knight->GetActorLocation(), Enemy->GetActorLocation()) > FMath::Square(2100.f))
		{
			continue;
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
