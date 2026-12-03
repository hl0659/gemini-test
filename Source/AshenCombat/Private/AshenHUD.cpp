// Copyright Ashen Spire. All Rights Reserved.

#include "AshenHUD.h"
#include "AshenAttributeSet.h"
#include "AshenCharacter.h"
#include "AshenCombatComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"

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
	DrawRect(LegendBg, 24.f, 22.f, 360.f, 152.f);
	DrawText(TEXT("ASHEN SPIRE — KNIGHT COMBAT GAUNTLET"), FLinearColor(0.95f, 0.78f, 0.45f, 0.95f), 36.f, 30.f, GEngine->GetSmallFont(), 1.05f);
	DrawText(TEXT("LMB (Tap/Hold): Slash (Follows Chevron) / Heavy"), LegendTxt, 36.f, 52.f, GEngine->GetSmallFont(), 0.95f);
	DrawText(TEXT("Wheel Up / Thumb 1: Thrust  |  Wheel Dn / Thumb 2: Overhead"), LegendTxt, 36.f, 70.f, GEngine->GetSmallFont(), 0.95f);
	DrawText(TEXT("RMB (Tap/Hold): Timed Parry / Shield Block"), LegendTxt, 36.f, 88.f, GEngine->GetSmallFont(), 0.95f);
	DrawText(TEXT("Middle Mouse: Feint Cancel"), LegendTxt, 36.f, 106.f, GEngine->GetSmallFont(), 0.95f);
	DrawText(TEXT("C: Kick  |  Left Alt: Dodge-Step  |  Shift: Sprint"), LegendTxt, 36.f, 124.f, GEngine->GetSmallFont(), 0.95f);
	DrawText(TEXT("Keyboard (Q/E/1-5): Reserved for Skills & Senses"), FLinearColor(0.62f, 0.72f, 0.78f, 0.85f), 36.f, 142.f, GEngine->GetSmallFont(), 0.92f);
}

void AAshenHUD::DrawBar(float X, float Y, float W, float H, float Pct, const FLinearColor& FillColor, const FString& Label)
{
	const float Clamped = FMath::Clamp(Pct, 0.f, 1.f);
	DrawRect(FLinearColor(0.02f, 0.02f, 0.025f, 0.78f), X - 2.f, Y - 2.f, W + 4.f, H + 4.f);
	DrawRect(FillColor, X, Y, W * Clamped, H);
	DrawText(Label, FLinearColor(0.92f, 0.90f, 0.86f, 0.92f), X + W + 10.f, Y - 1.f, GEngine->GetSmallFont(), 0.92f);
}
