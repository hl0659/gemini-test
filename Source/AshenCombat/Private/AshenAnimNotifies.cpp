// Copyright Ashen Spire. All Rights Reserved.

#include "AshenAnimNotifies.h"
#include "AnimNotifyState_MotionWarping.h"
#include "Animation/AnimMontage.h"

FString UAshenANS_AttackPhaseWindow::GetNotifyName_Implementation() const
{
	switch (Phase)
	{
	case EAshenCombatPhase::Windup:   return TEXT("AshenPhase:Windup");
	case EAshenCombatPhase::Active:   return TEXT("AshenPhase:Active");
	case EAshenCombatPhase::Recovery: return TEXT("AshenPhase:Recovery");
	default:                          return TEXT("AshenPhase:Other");
	}
}

bool UAshenANS_AttackPhaseWindow::ExtractMontagePhaseTimings(const UAnimMontage* Montage, FAshenMontagePhaseTimings& OutTimings)
{
	OutTimings = FAshenMontagePhaseTimings();
	if (!Montage)
	{
		return false;
	}

	const float TotalLen = Montage->GetPlayLength();
	if (TotalLen <= KINDA_SMALL_NUMBER)
	{
		return false;
	}
	OutTimings.TotalLengthSec = TotalLen;

	bool bSawWindup = false;
	bool bSawActive = false;
	bool bSawRecovery = false;

	for (const FAnimNotifyEvent& Event : Montage->Notifies)
	{
		if (const UAshenANS_AttackPhaseWindow* PhaseNotify = Cast<UAshenANS_AttackPhaseWindow>(Event.NotifyStateClass))
		{
			const float StartSec = FMath::Clamp(Event.GetTriggerTime(), 0.f, TotalLen);
			const float EndSec = FMath::Clamp(Event.GetEndTriggerTime(), StartSec, TotalLen);
			if (EndSec <= StartSec + KINDA_SMALL_NUMBER)
			{
				continue;
			}

			switch (PhaseNotify->Phase)
			{
			case EAshenCombatPhase::Windup:
				OutTimings.WindupStartSec = StartSec;
				OutTimings.WindupEndSec = EndSec;
				bSawWindup = true;
				break;
			case EAshenCombatPhase::Active:
				OutTimings.ActiveStartSec = StartSec;
				OutTimings.ActiveEndSec = EndSec;
				bSawActive = true;
				break;
			case EAshenCombatPhase::Recovery:
				OutTimings.RecoveryStartSec = StartSec;
				OutTimings.RecoveryEndSec = EndSec;
				bSawRecovery = true;
				break;
			default:
				break;
			}
		}
		else if (Cast<UAnimNotifyState_MotionWarping>(Event.NotifyStateClass) != nullptr)
		{
			OutTimings.bHasMotionWarpWindup = true;
		}
	}

	if (!bSawWindup || !bSawActive)
	{
		return false;
	}
	if (OutTimings.ActiveStartSec < OutTimings.WindupEndSec - 0.02f)
	{
		return false;
	}
	if (!bSawRecovery)
	{
		OutTimings.RecoveryStartSec = OutTimings.ActiveEndSec;
		OutTimings.RecoveryEndSec = FMath::Max(OutTimings.ActiveEndSec + 0.15f, TotalLen);
	}

	OutTimings.bValid = (OutTimings.GetWindupDuration() > 0.05f && OutTimings.GetActiveDuration() > 0.04f);
	return OutTimings.bValid;
}

float UAshenANS_AttackPhaseWindow::ComputeSyncedPlayRate(float AuthoredSegmentSec, float TargetDurationSec)
{
	if (AuthoredSegmentSec <= KINDA_SMALL_NUMBER || TargetDurationSec <= KINDA_SMALL_NUMBER)
	{
		return 1.0f;
	}
	return FMath::Clamp(AuthoredSegmentSec / TargetDurationSec, 0.25f, 3.0f);
}
