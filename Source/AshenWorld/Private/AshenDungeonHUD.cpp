// Copyright Ashen Spire. All Rights Reserved.

#include "AshenDungeonHUD.h"
#include "AshenDungeonBuilder.h"
#include "AshenDungeonGameMode.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"

void AAshenDungeonHUD::DrawHUD()
{
	// Draw all shared combat vitals, reticle, 4-slot GAS skill cards & enemy status bars
	Super::DrawHUD();

	if (!Canvas || !GetWorld())
	{
		return;
	}

	AAshenDungeonGameMode* DGM = GetWorld()->GetAuthGameMode<AAshenDungeonGameMode>();
	if (!DGM)
	{
		for (TActorIterator<AAshenDungeonGameMode> It(GetWorld()); It; ++It)
		{
			DGM = *It;
			break;
		}
	}
	if (!DGM)
	{
		return;
	}

	const float CX = Canvas->ClipX * 0.5f;
	const AAshenDungeonBuilder* Builder = DGM->GetDungeonBuilder();
	const int32 ClearedRooms = Builder ? Builder->GetClearedEncounterRoomCount() : 0;
	const int32 TotalRooms = Builder ? Builder->GetTotalEncounterRoomCount() : 0;
	const bool bBossDone = Builder ? Builder->IsBossDefeated() : false;

	// 1. Top-Center Outer Dungeon Header
	const float TopW = 500.f;
	const float TopX = CX - TopW * 0.5f;
	DrawRect(FLinearColor(0.03f, 0.03f, 0.04f, 0.72f), TopX, 18.f, TopW, 68.f);

	const FString TitleLine = FString::Printf(TEXT("OUTER DUNGEON #%d   |   %s"), DGM->GetActiveSeed(), *DGM->GetCurrentRoomLabel());
	DrawText(TitleLine, FLinearColor(0.98f, 0.80f, 0.44f, 0.98f), TopX + 18.f, 25.f, GEngine->GetSmallFont(), 1.06f);

	const FString RoomLine = FString::Printf(
		TEXT("CHAMBERS CLEARED: %d / %d   |   THRESHOLD: %s"),
		ClearedRooms,
		TotalRooms,
		bBossDone ? TEXT("AWAKENED") : TEXT("DORMANT"));
	DrawText(
		RoomLine,
		bBossDone ? FLinearColor(0.42f, 0.92f, 1.0f, 0.98f) : FLinearColor(0.86f, 0.84f, 0.78f, 0.95f),
		TopX + 18.f, 46.f, GEngine->GetSmallFont(), 0.94f);

	// Soul / Physical Stat Recovery status line (zero sci-fi death counter clutter)
	FString StatusLine;
	FLinearColor StatusCol = FLinearColor(0.76f, 0.82f, 0.88f, 0.92f);
	if (DGM->GetTemporaryPhysicalStatPenalty() > 0)
	{
		if (DGM->IsSoulRecoveryBuffActive())
		{
			StatusLine = FString::Printf(
				TEXT("PHYS STAT LOSS: -%d   |   SOUL RECOVERY SURGE (2x — %.0fs)"),
				DGM->GetTemporaryPhysicalStatPenalty(),
				DGM->GetSoulRecoveryBuffRemaining());
			StatusCol = FLinearColor(0.45f, 0.92f, 1.0f, 0.98f);
		}
		else if (DGM->HasActiveSoulFragment())
		{
			StatusLine = FString::Printf(
				TEXT("PHYS STAT LOSS: -%d   |   FRAGMENTED SOUL WAITING AT DEATH SITE"),
				DGM->GetTemporaryPhysicalStatPenalty());
			StatusCol = FLinearColor(1.0f, 0.56f, 0.24f, 0.98f);
		}
		else
		{
			StatusLine = FString::Printf(
				TEXT("PHYS STAT LOSS: -%d   |   SLAY FOES TO RECOVER"),
				DGM->GetTemporaryPhysicalStatPenalty());
			StatusCol = FLinearColor(1.0f, 0.72f, 0.34f, 0.96f);
		}
	}
	else if (DGM->IsSoulRecoveryBuffActive())
	{
		StatusLine = FString::Printf(
			TEXT("BODY WHOLE   |   SOUL SURGE ACTIVE (%.0fs)   |   DEED GROWTH: +%d"),
			DGM->GetSoulRecoveryBuffRemaining(),
			DGM->GetDeedMilestoneRank());
		StatusCol = FLinearColor(0.55f, 0.96f, 0.72f, 0.96f);
	}
	else
	{
		FString RelicStr = TEXT("NONE");
		if (DGM->GetAbsorbedClassShards().Num() > 0)
		{
			TArray<FString> Names;
			for (const FName& Id : DGM->GetAbsorbedClassShards()) { Names.Add(Id.ToString().ToUpper()); }
			RelicStr = FString::Join(Names, TEXT(" + "));
		}
		StatusLine = FString::Printf(
			TEXT("BODY WHOLE   |   DEED: +%d   |   RELIC SHARDS: %s"),
			DGM->GetDeedMilestoneRank(),
			*RelicStr);
	}
	DrawText(StatusLine, StatusCol, TopX + 18.f, 64.f, GEngine->GetSmallFont(), 0.90f);

	// 2. Top-Right Camp & Dungeon Controls Card: stacked directly under the currency strip, same column and DPI scale
	const float Sc = GetHudDpiScale();
	const float RightX = GetTopRightStackX();
	const float RightW = GetTopRightStackWidth();
	const float RightY = GetTopRightStackBottom();
	const float RightH = 96.f * Sc;
	const float Pad = 14.f * Sc;
	UFont* SmallFont = GEngine->GetSmallFont();
	DrawRect(FLinearColor(0.03f, 0.03f, 0.04f, 0.64f), RightX, RightY, RightW, RightH);
	DrawText(TEXT("DUNGEON EXPEDITION"), FLinearColor(0.98f, 0.78f, 0.42f, 0.98f), RightX + Pad, RightY + 7.f * Sc, SmallFont, 0.98f * Sc);
	DrawText(TEXT("[X] Rest at Camp / Use Crystal Threshold"), FLinearColor(0.90f, 0.88f, 0.82f, 0.94f), RightX + Pad, RightY + 29.f * Sc, SmallFont, 0.90f * Sc);
	DrawText(TEXT("[V] Swap Skill Loadout (at Camp Bedroll)"), FLinearColor(0.90f, 0.88f, 0.82f, 0.94f), RightX + Pad, RightY + 47.f * Sc, SmallFont, 0.90f * Sc);
	DrawText(TEXT("[N] New Dungeon Seed (Camp / Threshold)"), FLinearColor(0.68f, 0.90f, 1.0f, 0.95f), RightX + Pad, RightY + 65.f * Sc, SmallFont, 0.90f * Sc);
	const float RightBottom = RightY + RightH + 6.f * Sc;

	// 3. Contextual World-Point Prompt (Shortcut Gate, Crystal Threshold, or Camp Bedroll)
	if (DGM->GetExpeditionState() != EAshenExpeditionState::PlayerSlainRespawning)
	{
		BeginHudScale();
		const float PromptW = 580.f;
		const float PromptX = FMath::Max(CX / Sc - PromptW * 0.5f, GetBottomLeftVitalsRight() / Sc);
		const float PromptY = Canvas->ClipY / Sc - 154.f;

		if (DGM->IsPlayerNearClassSoulShard())
		{
			DrawRect(FLinearColor(0.06f, 0.03f, 0.08f, 0.90f), PromptX, PromptY, PromptW, 46.f);
			DrawText(
				FString::Printf(TEXT("RIVAL CLASS SOUL-SHARD [%s]  —  [X] ABSORB INTO MULTI-CLASS RELIC"), *DGM->GetNearbyClassSoulShardLabel()),
				FLinearColor(1.0f, 0.72f, 0.28f, 1.0f),
				PromptX + 14.f, PromptY + 8.f, GEngine->GetSmallFont(), 0.92f);
			DrawText(
				TEXT("Claim the fallen Rival Climber's class-bearing soul shard."),
				FLinearColor(0.88f, 0.86f, 0.92f, 0.92f),
				PromptX + 14.f, PromptY + 26.f, GEngine->GetSmallFont(), 0.88f);
		}
		else if (DGM->IsPlayerNearShortcutGate() && !DGM->IsShortcutGateUnlocked())
		{
			DrawRect(FLinearColor(0.07f, 0.04f, 0.02f, 0.88f), PromptX, PromptY, PromptW, 46.f);
			if (DGM->IsPlayerOnShortcutUnlockSide())
			{
				DrawText(
					TEXT("BARRED SHORTCUT GATE  —  [X] UNBAR PORTCULLIS (OPEN LOOP TO CAMP)"),
					FLinearColor(0.54f, 0.98f, 0.64f, 1.0f),
					PromptX + 14.f, PromptY + 8.f, GEngine->GetSmallFont(), 0.92f);
				DrawText(
					TEXT("Permanently links Quiet Cistern directly back to Sunken Atrium & Camp Entrance."),
					FLinearColor(0.86f, 0.88f, 0.90f, 0.92f),
					PromptX + 14.f, PromptY + 26.f, GEngine->GetSmallFont(), 0.88f);
			}
			else
			{
				DrawText(
					TEXT("IRON PORTCULLIS  —  BARRED FROM THE OTHER SIDE"),
					FLinearColor(1.0f, 0.58f, 0.24f, 1.0f),
					PromptX + 14.f, PromptY + 8.f, GEngine->GetSmallFont(), 0.92f);
				DrawText(
					TEXT("Find the lower loop through Upper Guardhouse & Descending Stairwell to unlock."),
					FLinearColor(0.86f, 0.84f, 0.80f, 0.92f),
					PromptX + 14.f, PromptY + 26.f, GEngine->GetSmallFont(), 0.88f);
			}
		}
		else if (DGM->IsPlayerNearCrystalThreshold())
		{
			DrawRect(FLinearColor(0.025f, 0.055f, 0.085f, 0.86f), PromptX, PromptY, PromptW, 46.f);
			if (DGM->IsCrystalThresholdActivated())
			{
				DrawText(
					TEXT("CRYSTAL THRESHOLD AWAKENED  —  [X] STEP THROUGH UNDERWAY (NEW DUNGEON)"),
					FLinearColor(0.45f, 0.92f, 1.0f, 1.0f),
					PromptX + 14.f, PromptY + 8.f, GEngine->GetSmallFont(), 0.92f);
				DrawText(
					TEXT("Earned dungeon-end shortcut to a distant procedural dungeon."),
					FLinearColor(0.84f, 0.88f, 0.94f, 0.92f),
					PromptX + 14.f, PromptY + 26.f, GEngine->GetSmallFont(), 0.88f);
			}
			else
			{
				DrawText(
					TEXT("CRYSTAL THRESHOLD (DORMANT)  —  CONQUER THE BOSS VAULT TO AWAKEN"),
					FLinearColor(0.76f, 0.78f, 0.88f, 0.96f),
					PromptX + 14.f, PromptY + 14.f, GEngine->GetSmallFont(), 0.92f);
			}
		}
		else if (DGM->IsPlayerNearShrine())
		{
			DrawRect(FLinearColor(0.06f, 0.045f, 0.025f, 0.84f), PromptX, PromptY, PromptW, 46.f);
			DrawText(
				TEXT("CAMP BEDROLL  —  [X] SLEEP & RESTORE   |   [V] SWAP LOADOUT   |   [N] NEW SEED"),
				FLinearColor(1.0f, 0.82f, 0.36f, 1.0f),
				PromptX + 14.f, PromptY + 8.f, GEngine->GetSmallFont(), 0.92f);
			DrawText(
				FString::Printf(TEXT("Active Loadout: %s"), *DGM->GetActiveLoadoutPresetName()),
				FLinearColor(0.84f, 0.86f, 0.90f, 0.92f),
				PromptX + 14.f, PromptY + 26.f, GEngine->GetSmallFont(), 0.88f);
		}
		EndHudScale();
	}

	// 4. Event / Recovery / Room Clear / Fallen Banner
	if (DGM->GetStatusBannerRemaining() > 0.f && !DGM->GetStatusBannerTitle().IsEmpty())
	{
		const float Alpha = FMath::Clamp(DGM->GetStatusBannerRemaining() / 0.65f, 0.f, 1.f);
		const float BanW = 600.f;
		const float BanX = CX - BanW * 0.5f;
		// Normally just under the top-center header; if the card column reaches this far left (narrow
		// windows), drop below the column instead of drawing over it.
		const float BanY = (BanX + BanW > RightX - 8.f) ? FMath::Max(98.f, RightBottom) : 98.f;
		DrawRect(FLinearColor(0.03f, 0.03f, 0.04f, 0.78f * Alpha), BanX, BanY, BanW, 56.f);

		const FLinearColor TitleCol = (DGM->GetExpeditionState() == EAshenExpeditionState::PlayerSlainRespawning)
			? FLinearColor(1.0f, 0.28f, 0.22f, Alpha)
			: FLinearColor(1.0f, 0.80f, 0.34f, Alpha);
		DrawText(DGM->GetStatusBannerTitle(), TitleCol, BanX + 20.f, BanY + 8.f, GEngine->GetSmallFont(), 1.12f);
		DrawText(DGM->GetStatusBannerSubtitle(), FLinearColor(0.88f, 0.86f, 0.82f, 0.94f * Alpha), BanX + 20.f, BanY + 32.f, GEngine->GetSmallFont(), 0.92f);
	}
}
