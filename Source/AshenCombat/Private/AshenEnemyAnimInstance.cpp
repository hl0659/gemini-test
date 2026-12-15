// Copyright Ashen Spire. All Rights Reserved.

#include "AshenEnemyAnimInstance.h"
#include "Animation/AnimMontage.h"
#include "AshenCombatComponent.h"
#include "AshenEnemyCharacter.h"

void UAshenEnemyAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);

	const APawn* OwnerPawn = TryGetPawnOwner();
	if (!OwnerPawn)
	{
		return;
	}

	const FVector Vel = OwnerPawn->GetVelocity();
	const FVector Vel2D(Vel.X, Vel.Y, 0.f);
	const float RawSpeed = Vel2D.Size();
	const float SafeDt = FMath::Clamp(DeltaSeconds, 0.f, 0.1f);

	// Smooth GroundSpeed (eliminates 1-frame idle<->sprint BlendSpace pops)
	if (!bHasSmoothedLocomotion || SafeDt <= 0.f)
	{
		GroundSpeed = RawSpeed;
	}
	else
	{
		GroundSpeed = FMath::FInterpTo(GroundSpeed, RawSpeed, SafeDt, 10.0f);
	}

	// Hysteresis prevents rapid moving/idle chatter around a hard 8 cm/s cutoff
	bIsMoving = bIsMoving ? (RawSpeed > 10.f) : (RawSpeed > 18.f);

	// Wrap-safe shortest-angle interpolation; hold last heading when nearly stationary instead of snapping to 0 deg!
	if (RawSpeed > 18.f)
	{
		const FVector LocalVel = OwnerPawn->GetActorTransform().InverseTransformVectorNoScale(Vel2D);
		const float TargetDir = FMath::RadiansToDegrees(FMath::Atan2(LocalVel.Y, LocalVel.X));
		if (!bHasSmoothedLocomotion || SafeDt <= 0.f)
		{
			DirectionDeg = FRotator::NormalizeAxis(TargetDir);
		}
		else
		{
			const float DeltaAng = FMath::FindDeltaAngleDegrees(DirectionDeg, TargetDir);
			const float Alpha = 1.f - FMath::Exp(-12.0f * SafeDt);
			DirectionDeg = FRotator::NormalizeAxis(DirectionDeg + DeltaAng * Alpha);
		}
	}
	bHasSmoothedLocomotion = true;

	// Bounded play-rate scaling: above the top blend-space sample, hold the blend at that sample and speed the feet up
	// (at most LocoMaxPlayRate <= 1.5x) instead of letting the capsule outrun a clip clamped at the top of the axis.
	LocoPlayRate = 1.f;
	if (LocoTopSampleSpeedByHeading.Num() > 0)
	{
		const float Top = TopSampleSpeedAtHeading(LocoTopSampleSpeedByHeading, DirectionDeg);
		if (Top <= 0.f && !bLoggedBadLocoTable)
		{
			bLoggedBadLocoTable = true;
			UE_LOG(LogTemp, Error, TEXT("%s: LocoTopSampleSpeedByHeading must hold 8 positive speeds (has %d); play-rate scaling off"),
				*GetNameSafe(GetClass()), LocoTopSampleSpeedByHeading.Num());
		}
		LocoPlayRate = ComputeBoundedLocoPlayRate(GroundSpeed, Top, LocoMaxPlayRate);
	}
	LocoBlendSpeed = GroundSpeed / LocoPlayRate;

	if (const AAshenEnemyCharacter* Enemy = Cast<AAshenEnemyCharacter>(OwnerPawn))
	{
		bIsDead = Enemy->IsDefeated();
		if (const UAshenCombatComponent* Combat = Enemy->GetCombatComponent())
		{
			CombatPhase = Combat->GetPhase();
			bIsBlocking = Combat->IsBlocking();
			// Only drop into kneeling Groggy loop on true posture/guard break (Timed Parry recoils standing up).
			bIsPostureBroken = Combat->IsKneelingPostureBreak();
		}
		else
		{
			CombatPhase = EAshenCombatPhase::Idle;
			bIsBlocking = false;
			bIsPostureBroken = false;
		}
	}

	// Scale down upper-body idle weapon-ready blend while sprinting/staggered so running arms swing naturally
	float TargetUpperWeight = 0.78f;
	if (bIsDead || bIsPostureBroken || CombatPhase == EAshenCombatPhase::Staggered)
	{
		TargetUpperWeight = 0.f;
	}
	else
	{
		const float SprintFrac = FMath::GetMappedRangeValueClamped(FVector2D(140.f, 360.f), FVector2D(0.f, 1.f), GroundSpeed);
		TargetUpperWeight = FMath::Lerp(0.78f, 0.08f, SprintFrac);
	}
	UpperReadyWeight = (SafeDt > 0.f) ? FMath::FInterpTo(UpperReadyWeight, TargetUpperWeight, SafeDt, 8.0f) : TargetUpperWeight;
}

float UAshenEnemyAnimInstance::TopSampleSpeedAtHeading(const TArray<float>& Table, float HeadingDeg)
{
	if (Table.Num() != 8)
	{
		return 0.f;
	}
	for (const float S : Table)
	{
		if (!(S > 0.f))
		{
			return 0.f;
		}
	}
	// Entry i sits at -180 + 45 * i; +180 wraps onto entry 0.
	const float U = (FRotator::NormalizeAxis(HeadingDeg) + 180.f) / 45.f;
	const int32 I0 = FMath::Clamp(FMath::FloorToInt32(U), 0, 8) % 8;
	const float Alpha = FMath::Clamp(U - FMath::FloorToFloat(U), 0.f, 1.f);
	return FMath::Lerp(Table[I0], Table[(I0 + 1) % 8], Alpha);
}

float UAshenEnemyAnimInstance::ComputeBoundedLocoPlayRate(float GroundSpeed, float TopSampleSpeed, float MaxPlayRate)
{
	if (!(TopSampleSpeed > 0.f) || !(GroundSpeed > TopSampleSpeed))
	{
		return 1.f;
	}
	const float Cap = FMath::Clamp(MaxPlayRate, 1.f, MaxAllowedLocoPlayRate);
	return FMath::Clamp(GroundSpeed / TopSampleSpeed, 1.f, Cap);
}

bool UAshenEnemyAnimInstance::PlayEnemyMontage(UAnimMontage* Montage, float PlayRate, float StartTime)
{
	if (!Montage)
	{
		return false;
	}
	const float AuthoredBlendIn = Montage->BlendIn.GetBlendTime();
	const float EffectiveBlendIn = FMath::Max(0.08f, AuthoredBlendIn);
	return PlayEnemyMontageWithBlend(Montage, PlayRate, StartTime, EffectiveBlendIn, /*bUseInertialization=*/true);
}

bool UAshenEnemyAnimInstance::PlayEnemyMontageWithBlend(UAnimMontage* Montage, float PlayRate, float StartTime, float BlendInSeconds, bool bUseInertialization)
{
	if (!Montage)
	{
		return false;
	}
	FMontageBlendSettings BlendIn;
	BlendIn.Blend.BlendTime = FMath::Max(0.03f, BlendInSeconds);
	BlendIn.Blend.BlendOption = EAlphaBlendOption::HermiteCubic;
	BlendIn.BlendMode = bUseInertialization ? EMontageBlendMode::Inertialization : EMontageBlendMode::Standard;
	const float SafeRate = FMath::Clamp(PlayRate, 0.25f, 3.0f);
	const float Dur = Montage_PlayWithBlendSettings(
		Montage,
		BlendIn,
		SafeRate,
		EMontagePlayReturnType::MontageLength,
		FMath::Max(0.f, StartTime),
		/*bStopAllMontages=*/true);
	return Dur > 0.f;
}

void UAshenEnemyAnimInstance::SetEnemyMontagePlayRate(const UAnimMontage* Montage, float PlayRate)
{
	if (Montage && Montage_IsPlaying(Montage))
	{
		Montage_SetPlayRate(Montage, FMath::Clamp(PlayRate, 0.25f, 3.0f));
	}
}

void UAshenEnemyAnimInstance::SetEnemyMontagePosition(const UAnimMontage* Montage, float PositionSeconds)
{
	if (Montage && Montage_IsPlaying(Montage))
	{
		Montage_SetPosition(Montage, FMath::Clamp(PositionSeconds, 0.f, Montage->GetPlayLength()));
	}
}

void UAshenEnemyAnimInstance::StopEnemyMontages(float BlendOutSeconds)
{
	FMontageBlendSettings BlendOut;
	BlendOut.Blend.BlendTime = FMath::Max(0.12f, BlendOutSeconds);
	BlendOut.Blend.BlendOption = EAlphaBlendOption::HermiteCubic;
	BlendOut.BlendMode = EMontageBlendMode::Inertialization;
	Montage_StopWithBlendSettings(BlendOut, nullptr);
}

float UAshenEnemyAnimInstance::GetEnemyMontagePosition(const UAnimMontage* Montage) const
{
	if (Montage && Montage_IsPlaying(Montage))
	{
		return Montage_GetPosition(Montage);
	}
	return -1.f;
}
