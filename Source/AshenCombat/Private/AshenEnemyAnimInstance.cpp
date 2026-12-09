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
	GroundSpeed = Vel2D.Size();
	bIsMoving = GroundSpeed > 8.f;

	if (bIsMoving)
	{
		const FVector LocalVel = OwnerPawn->GetActorTransform().InverseTransformVectorNoScale(Vel2D);
		DirectionDeg = FMath::RadiansToDegrees(FMath::Atan2(LocalVel.Y, LocalVel.X));
	}
	else
	{
		DirectionDeg = 0.f;
	}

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
}

bool UAshenEnemyAnimInstance::PlayEnemyMontage(UAnimMontage* Montage, float PlayRate, float StartTime)
{
	if (!Montage)
	{
		return false;
	}
	const float SafeRate = FMath::Clamp(PlayRate, 0.25f, 3.0f);
	const float Dur = Montage_Play(Montage, SafeRate, EMontagePlayReturnType::MontageLength, FMath::Max(0.f, StartTime), /*bStopAllMontages=*/true);
	return Dur > 0.f;
}

bool UAshenEnemyAnimInstance::PlayEnemyMontageWithBlend(UAnimMontage* Montage, float PlayRate, float StartTime, float BlendInSeconds, bool bUseInertialization)
{
	if (!Montage)
	{
		return false;
	}
	FMontageBlendSettings BlendIn;
	BlendIn.Blend.BlendTime = FMath::Max(0.02f, BlendInSeconds);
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
	StopAllMontages(FMath::Max(0.f, BlendOutSeconds));
}

float UAshenEnemyAnimInstance::GetEnemyMontagePosition(const UAnimMontage* Montage) const
{
	if (Montage && Montage_IsPlaying(Montage))
	{
		return Montage_GetPosition(Montage);
	}
	return -1.f;
}
