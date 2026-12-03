// Copyright Ashen Spire. All Rights Reserved.

#include "AshenHUD.h"
#include "AshenAttributeSet.h"
#include "AshenCharacter.h"
#include "AshenCombatComponent.h"
#include "AshenEnemyCharacter.h"
#include "AshenGameMode.h"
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

	const float CX = Canvas->ClipX * 0.5f;
	const float CY = Canvas->ClipY * 0.5f;

	// 1. Central Directional Combat Reticle
	FLinearColor ReticleColor = FLinearColor(0.84f, 0.80f, 0.72f, 0.78f);
	float Gap = 8.f;
	float TickLen = 7.f;

	if (Combat)
	{
		if (Combat->IsInParryWindow())
		{
			// Bright amber-gold ring flash during deterministic Perception-scaled Timed Parry window
			ReticleColor = FLinearColor(1.0f, 0.78f, 0.22f, 0.96f);
			Gap = 5.f;
			TickLen = 11.f;
		}
		else if (Combat->IsBlocking())
		{
			ReticleColor = FLinearColor(0.60f, 0.72f, 0.85f, 0.85f);
			Gap = 6.f;
		}
		else if (Combat->GetPhase() == EAshenCombatPhase::Active)
		{
			ReticleColor = FLinearColor(1.0f, 0.95f, 0.85f, 0.95f);
			Gap = 12.f;
		}
		else if (Combat->IsHeavyAttack())
		{
			ReticleColor = FLinearColor(0.95f, 0.42f, 0.16f, 0.95f);
			Gap = FMath::Lerp(11.f, 4.f, Combat->GetHeavyChargeAlpha());
		}

		// Draw directional vector chevron indicator (shows next/active slash side or thrust/overhead)
		const EAshenAttackVector Vec = (Combat->GetCurrentAttack() != EAshenAttackVector::None)
			? Combat->GetCurrentAttack()
			: Combat->GetNextSlashVector();

		const float ArcDist = Gap + TickLen + 6.f;
		if (Vec == EAshenAttackVector::SlashLeft)
		{
			DrawLine(CX - ArcDist, CY - 6.f, CX - ArcDist - 6.f, CY, ReticleColor, 2.f);
			DrawLine(CX - ArcDist - 6.f, CY, CX - ArcDist, CY + 6.f, ReticleColor, 2.f);
		}
		else if (Vec == EAshenAttackVector::SlashRight)
		{
			DrawLine(CX + ArcDist, CY - 6.f, CX + ArcDist + 6.f, CY, ReticleColor, 2.f);
			DrawLine(CX + ArcDist + 6.f, CY, CX + ArcDist, CY + 6.f, ReticleColor, 2.f);
		}
		else if (Vec == EAshenAttackVector::Overhead)
		{
			DrawLine(CX - 6.f, CY - ArcDist, CX, CY - ArcDist - 6.f, ReticleColor, 2.f);
			DrawLine(CX, CY - ArcDist - 6.f, CX + 6.f, CY - ArcDist, ReticleColor, 2.f);
		}
		else if (Vec == EAshenAttackVector::Thrust)
		{
			DrawRect(ReticleColor, CX - 2.5f, CY - 2.5f, 5.f, 5.f);
		}
	}

	// Minimalist 4-tick steel cross-reticle
	DrawLine(CX - Gap - TickLen, CY, CX - Gap, CY, ReticleColor, 1.5f);
	DrawLine(CX + Gap, CY, CX + Gap + TickLen, CY, ReticleColor, 1.5f);
	DrawLine(CX, CY - Gap - TickLen, CX, CY - Gap, ReticleColor, 1.5f);
	DrawLine(CX, CY + Gap, CX, CY + Gap + TickLen, ReticleColor, 1.5f);

	// 2. Combat Event Feedback Text (below reticle, fades cleanly)
	if (Combat && Combat->GetLastEventAge() < 1.35f && !Combat->GetLastCombatEventText().IsEmpty())
	{
		const float Fade = FMath::Clamp(1.0f - (Combat->GetLastEventAge() / 1.35f), 0.f, 1.f);
		const FString& Evt = Combat->GetLastCombatEventText();
		const FLinearColor EvtCol = Combat->IsInParryWindow()
			? FLinearColor(1.0f, 0.80f, 0.25f, Fade)
			: FLinearColor(0.92f, 0.88f, 0.80f, Fade);
		DrawText(Evt, EvtCol, CX - 85.f, CY + 36.f, GEngine->GetSmallFont(), 1.15f);
	}

	// 3. Bottom-Left Vitals & Posture Bars
	if (Attrs)
	{
		const float BX = 36.f;
		const float BY = Canvas->ClipY - 122.f;
		const float BW = 260.f;

		const float HpPct = Attrs->GetMaxHealth() > 0.f ? Attrs->GetHealth() / Attrs->GetMaxHealth() : 0.f;
		const float StPct = Attrs->GetMaxStamina() > 0.f ? Attrs->GetStamina() / Attrs->GetMaxStamina() : 0.f;
		const float PoPct = Attrs->GetMaxPosture() > 0.f ? Attrs->GetPosture() / Attrs->GetMaxPosture() : 0.f;

		DrawBar(BX, BY,        BW, 16.f, HpPct, FLinearColor(0.58f, 0.12f, 0.12f, 0.92f),
			FString::Printf(TEXT("HP  %.0f / %.0f"), Attrs->GetHealth(), Attrs->GetMaxHealth()));
		DrawBar(BX, BY + 26.f, BW, 14.f, StPct, FLinearColor(0.32f, 0.50f, 0.28f, 0.92f),
			FString::Printf(TEXT("STA %.0f / %.0f"), Attrs->GetStamina(), Attrs->GetMaxStamina()));
		DrawBar(BX, BY + 50.f, BW, 11.f, PoPct, FLinearColor(0.58f, 0.56f, 0.48f, 0.90f),
			FString::Printf(TEXT("POS %.0f / %.0f"), Attrs->GetPosture(), Attrs->GetMaxPosture()));
	}

	// 4. Compact Top-Left Pure-Mouse Sword Controls Legend (Keyboard kept free for Skills!)
	const FLinearColor LegendBg(0.03f, 0.03f, 0.035f, 0.52f);
	const FLinearColor LegendTxt(0.82f, 0.80f, 0.74f, 0.88f);
	DrawRect(LegendBg, 24.f, 22.f, 385.f, 192.f);
	DrawText(TEXT("ASHEN SPIRE — KNIGHT COMBAT GAUNTLET"), FLinearColor(0.95f, 0.78f, 0.45f, 0.95f), 36.f, 30.f, GEngine->GetSmallFont(), 1.05f);
	DrawText(TEXT("LMB (Tap/Hold): Slash (Follows Chevron) / Heavy"), LegendTxt, 36.f, 52.f, GEngine->GetSmallFont(), 0.95f);
	DrawText(TEXT("Wheel Up / Thumb 1: Thrust  |  Wheel Dn / Thumb 2: Overhead"), LegendTxt, 36.f, 70.f, GEngine->GetSmallFont(), 0.95f);
	DrawText(TEXT("RMB (Tap/Hold): Timed Parry / Shield Block"), LegendTxt, 36.f, 88.f, GEngine->GetSmallFont(), 0.95f);
	DrawText(TEXT("Middle Mouse: Feint  |  C: Guard-Break Kick"), LegendTxt, 36.f, 106.f, GEngine->GetSmallFont(), 0.95f);
	DrawText(TEXT("Left Alt: Dodge-Step  |  Shift: Sprint  |  G: Reset Wave / Restart"), LegendTxt, 36.f, 124.f, GEngine->GetSmallFont(), 0.95f);
	DrawText(TEXT("Keyboard (Q/E/1-5): Reserved for Skills & Senses"), FLinearColor(0.62f, 0.72f, 0.78f, 0.85f), 36.f, 144.f, GEngine->GetSmallFont(), 0.92f);
	const bool bFormaSword = Knight->IsUsingFormaSword();
	const FString SwordLabel = bFormaSword
		? TEXT("[T] Sword A/B: FORMA 0.4.4 (.glb)")
		: TEXT("[T] Sword A/B: BLENDER 5.2 (.fbx)");
	const FLinearColor SwordColor = bFormaSword
		? FLinearColor(0.45f, 0.92f, 1.0f, 0.98f)
		: FLinearColor(0.98f, 0.82f, 0.45f, 0.98f);
	DrawText(SwordLabel, SwordColor, 36.f, 166.f, GEngine->GetSmallFont(), 1.0f);

	// 4b. Top-Center Gauntlet Wave Status & Transition / Victory Banners
	AAshenGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<AAshenGameMode>() : nullptr;
	if (!GM && GetWorld())
	{
		for (TActorIterator<AAshenGameMode> It(GetWorld()); It; ++It)
		{
			GM = *It;
			break;
		}
	}
	if (GM && GM->GetTotalWaves() > 0)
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

		if (ECombat->IsPostureBroken())
		{
			DrawText(TEXT("POSTURE BROKEN — RIPOSTE!"), FLinearColor(1.0f, 0.76f, 0.22f, 0.98f), EX - 12.f, EY - 34.f, GEngine->GetSmallFont(), 1.0f);
		}
		else if (ECombat->IsInParryableTell())
		{
			DrawText(TEXT("[!] PARRY TELL"), FLinearColor(1.0f, 0.42f, 0.18f, 0.98f), EX + 32.f, EY - 34.f, GEngine->GetSmallFont(), 0.95f);
		}
		else if (ECombat->IsBlocking())
		{
			DrawText(TEXT("GUARDING (C: KICK)"), FLinearColor(0.62f, 0.78f, 0.95f, 0.92f), EX + 14.f, EY - 34.f, GEngine->GetSmallFont(), 0.90f);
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
