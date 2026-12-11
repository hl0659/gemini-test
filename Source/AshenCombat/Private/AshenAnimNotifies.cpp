// Copyright Ashen Spire. All Rights Reserved.

#include "AshenAnimNotifies.h"
#include "AnimNotifyState_MotionWarping.h"
#include "Animation/AnimMontage.h"
#include "AshenCombatModule.h"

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
	bool bSawAnyWarp = false;
	float MaxWarpEndSec = 0.f;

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
			bSawAnyWarp = true;
			MaxWarpEndSec = FMath::Max(MaxWarpEndSec, FMath::Clamp(Event.GetEndTriggerTime(), 0.f, TotalLen));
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
		OutTimings.RecoveryEndSec = FMath::Min(TotalLen, OutTimings.ActiveEndSec + 0.45f);
	}

	// Windup-only MotionWarping invariant: warp notify MUST exist and end at or before WindupEndSec (+10ms tolerance)
	OutTimings.MotionWarpEndSec = MaxWarpEndSec;
	OutTimings.bHasMotionWarpWindup = bSawAnyWarp && (MaxWarpEndSec <= OutTimings.WindupEndSec + 0.01f);

	OutTimings.bValid = (OutTimings.GetWindupDuration() > 0.05f && OutTimings.GetActiveDuration() > 0.04f);
	return OutTimings.bValid;
}

float UAshenANS_AttackPhaseWindow::ComputeSyncedPlayRate(float AuthoredSegmentSec, float TargetDurationSec, const TCHAR* Context)
{
	if (AuthoredSegmentSec <= KINDA_SMALL_NUMBER || TargetDurationSec <= KINDA_SMALL_NUMBER)
	{
		return 1.0f;
	}
	const float RawRate = AuthoredSegmentSec / TargetDurationSec;
	const float ClampedRate = FMath::Clamp(RawRate, 0.25f, 3.0f);
	if (!FMath::IsNearlyEqual(RawRate, ClampedRate, 1e-3f))
	{
		UE_LOG(LogAshenCombat, Error,
			TEXT("UAshenANS_AttackPhaseWindow::ComputeSyncedPlayRate clamped out-of-range rate %.3f -> %.3f (authored=%.3fs, target=%.3fs, ctx=%s)."),
			RawRate, ClampedRate, AuthoredSegmentSec, TargetDurationSec, Context ? Context : TEXT("unknown"));
	}
	return ClampedRate;
}
