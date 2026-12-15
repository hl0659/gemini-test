// Copyright Ashen Spire. All Rights Reserved.

#include "AshenFirstPersonRigComponent.h"
#include "Animation/AnimSequence.h"
#include "AshenAnimInstance.h"
#include "AshenAudioSubsystem.h"
#include "AshenCharacter.h"
#include "AshenCombatModule.h"
#include "AshenEquipmentComponent.h"
#include "AshenHeadAnimInstance.h"
#include "AshenSkillComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Misc/PackageName.h"
#include "WeaponDataAsset.h"

UAshenFirstPersonRigComponent::UAshenFirstPersonRigComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

AAshenCharacter* UAshenFirstPersonRigComponent::GetCharacterOwner() const
{
	return Cast<AAshenCharacter>(GetOwner());
}

float UAshenFirstPersonRigComponent::ComputePhaseLockedComboAnimTime(
	const FAshenComboNode& Node,
	EAshenCombatPhase Phase,
	float PhaseAlpha,
	float AnimLen,
	bool bIsHeavy,
	float HoldSec)
{
	// When a heavy windup holds at HoldSec < (Windup/Total)*AnimLen, Active remaps smoothly from HoldSec -> ActiveEnd
	// so transitioning Windup -> Active produces zero 1-frame animation pop.
	const float SafeLen = FMath::Max(0.01f, AnimLen);
	const float TotalNodeDur = FMath::Max(0.05f, Node.WindupTime + Node.ActiveTime + Node.RecoveryTime);
	const float Alpha = FMath::Clamp(PhaseAlpha, 0.f, 1.f);
	const float RawWindupEnd = (Node.WindupTime / TotalNodeDur) * SafeLen;
	const float WindupEnd = bIsHeavy ? FMath::Min(RawWindupEnd, FMath::Clamp(HoldSec, 0.f, SafeLen)) : RawWindupEnd;
	const float ActiveEnd = FMath::Max(WindupEnd, ((Node.WindupTime + Node.ActiveTime) / TotalNodeDur) * SafeLen);

	if (Phase == EAshenCombatPhase::Windup)
	{
		const float RawTime = Alpha * RawWindupEnd;
		return bIsHeavy ? FMath::Min(RawTime, WindupEnd) : RawTime;
	}
	if (Phase == EAshenCombatPhase::Active)
	{
		return FMath::Lerp(WindupEnd, ActiveEnd, Alpha);
	}
	return FMath::Lerp(ActiveEnd, SafeLen, Alpha);
}

void UAshenFirstPersonRigComponent::Set1PGuardHeightOverrideCm(float InOffsetCm)
{
	if (AAshenCharacter* C = GetCharacterOwner())
	{
		C->bHas1PGuardHeightOverride = true;
		C->Override1PGuardHeightCm = InOffsetCm;
		UpdateFirstPersonBodyState(0.f, true);
	}
}

void UAshenFirstPersonRigComponent::Clear1PGuardHeightOverride()
{
	if (AAshenCharacter* C = GetCharacterOwner())
	{
		C->bHas1PGuardHeightOverride = false;
		C->Override1PGuardHeightCm = 0.f;
		UpdateFirstPersonBodyState(0.f, true);
	}
}

void UAshenFirstPersonRigComponent::SyncArms1PEquipmentBinding()
{
	AAshenCharacter* C = GetCharacterOwner();
	if (!C || !C->EquipmentComponent || !C->bHasFullBodyMesh)
	{
		return;
	}
	const bool bLocalOwner = C->IsLocallyOwnedCharacter();
	C->EquipmentComponent->RegisterFirstPersonArmsMesh(bLocalOwner ? C->FirstPersonArmsMesh.Get() : nullptr);
	C->EquipmentComponent->RegisterFirstPersonBodyMesh(bLocalOwner ? C->FirstPersonBodyMesh.Get() : nullptr);
}

bool UAshenFirstPersonRigComponent::PlayCompatibleAnimOnMesh(USkeletalMeshComponent* TargetMesh, UAnimSequence* AnimSeq, float BlendIn, float BlendOut, bool bLoop, float PlayRate) const
{
	if (!TargetMesh || !AnimSeq || !TargetMesh->GetSkeletalMeshAsset())
	{
		return false;
	}
	USkeleton* MeshSkel = TargetMesh->GetSkeletalMeshAsset()->GetSkeleton();
	USkeleton* AnimSkel = AnimSeq->GetSkeleton();
	if (!MeshSkel || !AnimSkel)
	{
		return false;
	}
#if WITH_EDITOR
	if (!MeshSkel->IsCompatibleForEditor(AnimSkel))
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenCharacter::PlayCompatibleAnimOnMesh: Incompatible skeleton for '%s' (%s vs mesh %s)."),
			*GetNameSafe(AnimSeq), *GetNameSafe(AnimSkel), *GetNameSafe(MeshSkel));
		return false;
	}
#else
	if (MeshSkel != AnimSkel)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenCharacter::PlayCompatibleAnimOnMesh: Mismatched skeleton for '%s' (%s vs mesh %s)."),
			*GetNameSafe(AnimSeq), *GetNameSafe(AnimSkel), *GetNameSafe(MeshSkel));
		return false;
	}
#endif
	if (UAshenAnimInstance* AnimInst = Cast<UAshenAnimInstance>(TargetMesh->GetAnimInstance()))
	{
		TargetMesh->bPauseAnims = false;
		AnimInst->SetHoldAtApex(false);
		AnimInst->PlayCombatAction(AnimSeq, BlendIn, BlendOut, bLoop, PlayRate, false);
		return true;
	}
	return false;
}

bool UAshenFirstPersonRigComponent::PlayCompatibleBodyAnim(UAnimSequence* AnimSeq, float BlendIn, float BlendOut, bool bLoop, float PlayRate) const
{
	const AAshenCharacter* C = GetCharacterOwner();
	return C && PlayCompatibleAnimOnMesh(C->GetMesh(), AnimSeq, BlendIn, BlendOut, bLoop, PlayRate);
}

bool UAshenFirstPersonRigComponent::PlayCompatibleFirstPersonArmsAnim(UAnimSequence* AnimSeq, float BlendIn, float BlendOut, bool bLoop, float PlayRate) const
{
	const AAshenCharacter* C = GetCharacterOwner();
	return C && PlayCompatibleAnimOnMesh(C->FirstPersonArmsMesh, AnimSeq, BlendIn, BlendOut, bLoop, PlayRate);
}

void UAshenFirstPersonRigComponent::SyncCombatAnimationState()
{
	AAshenCharacter* Owner = GetCharacterOwner();
	if (!Owner || !Owner->CombatComponent)
	{
		return;
	}
	AAshenCharacter& C = *Owner;

	// Freeze skeletal animation frames cleanly during Hitstop micro-freeze, OR poise-hold at peak Heavy Windup on BOTH Split-Rig meshes
	const FAshenComboNode* HoldNode = C.CombatComponent->GetActiveComboNode();
	const float HoldSec = HoldNode ? HoldNode->HeavyApexHoldSeconds : 0.30f;
	const bool bHitstopNow = C.CombatComponent->IsInHitstop();
	auto SyncHoldAndHitstop = [&](USkeletalMeshComponent* MeshComp)
	{
		if (!MeshComp) { return; }
		if (UAshenAnimInstance* AnimInst = Cast<UAshenAnimInstance>(MeshComp->GetAnimInstance()))
		{
			const bool bHoldingHeavyApex = C.CombatComponent->IsHeavyAttack()
				&& C.CombatComponent->GetPhase() == EAshenCombatPhase::Windup
				&& AnimInst->GetActiveActionTime() >= HoldSec;
			AnimInst->SetHoldAtApex(bHoldingHeavyApex);
		}
		MeshComp->bPauseAnims = bHitstopNow;
	};
	SyncHoldAndHitstop(C.GetMesh());
	SyncHoldAndHitstop(C.FirstPersonArmsMesh);

	// Phase-lock Split-Rig FirstPersonArmsMesh combo clips directly to CombatComponent's authoritative
	// (Phase, PhaseAlpha) clock so variable-FPS transitions, Chill slow, Battle Surge haste, and heavy-apex
	// holds never drift or pop the visible 1P blade away from the server-authoritative T2 hit sweep.
	if (C.FirstPersonArmsMesh && C.IsLocallyOwnedCharacter())
	{
		if (UAshenAnimInstance* ArmsAnim = Cast<UAshenAnimInstance>(C.FirstPersonArmsMesh->GetAnimInstance()))
		{
			const EAshenCombatPhase Phase = C.CombatComponent->GetPhase();
			const UWeaponDataAsset* Weapon = C.CombatComponent->GetEquippedWeapon();
			UAnimSequence* ActiveSeq = ArmsAnim->GetActiveActionSequence();
			const bool bInComboPhase = (Phase == EAshenCombatPhase::Windup
				|| Phase == EAshenCombatPhase::Active
				|| Phase == EAshenCombatPhase::Recovery);
			if (bInComboPhase && HoldNode && Weapon && ActiveSeq
				&& ActiveSeq == Weapon->ResolveFirstPersonAnimForNode(*HoldNode))
			{
				const float TargetAnimTime = ComputePhaseLockedComboAnimTime(
					*HoldNode, Phase, C.CombatComponent->GetPhaseAlpha(), ActiveSeq->GetPlayLength(),
					C.CombatComponent->IsHeavyAttack(), HoldSec);
				ArmsAnim->SetPrimaryActionTimeLocked(TargetAnimTime);
			}
			else
			{
				ArmsAnim->UnlockPrimaryActionTime();
				// Keep held RMB guard seamlessly on BlockLoop after ParrySnap or BlockHit react finishes
				if (Phase == EAshenCombatPhase::Blocking && Weapon)
				{
					UAnimSequence* BlockLoop1P = Weapon->Anim1P_BlockLoop.LoadSynchronous();
					const bool bReactFinished = !ActiveSeq
						|| (ActiveSeq != BlockLoop1P && ArmsAnim->GetActiveActionTime() >= FMath::Max(0.02f, ActiveSeq->GetPlayLength() - 0.02f));
					if (bReactFinished)
					{
						if (BlockLoop1P)
						{
							PlayCompatibleFirstPersonArmsAnim(BlockLoop1P, 0.08f, 0.12f, true, 1.0f);
						}
						else
						{
							UE_LOG(LogTemp, Error, TEXT("AAshenCharacter: Missing 1P BlockLoop animation on weapon '%s' while resuming held block"), *GetNameSafe(Weapon));
						}
					}
				}
			}
		}
	}
}

void UAshenFirstPersonRigComponent::UpdateCameraAndFootsteps(float DeltaTime)
{
	AAshenCharacter* Owner = GetCharacterOwner();
	if (!Owner)
	{
		return;
	}
	AAshenCharacter& C = *Owner;

	const float ClampedDt = FMath::Min(DeltaTime, 0.05f);
	const UWeaponDataAsset* Weapon = C.CombatComponent ? C.CombatComponent->GetEquippedWeapon() : nullptr;
	const FAshenComboNode* ActiveNode = C.CombatComponent ? C.CombatComponent->GetActiveComboNode() : nullptr;

	const float SwayWeight = (Weapon ? Weapon->ProceduralSwayWeight : 1.0f) * (ActiveNode ? ActiveNode->ProceduralWeightScale : 1.0f);
	const bool bInCombatAction = C.CombatComponent && (C.CombatComponent->GetPhase() != EAshenCombatPhase::Idle);
	const bool bIsBlocking = C.CombatComponent && C.CombatComponent->IsBlocking();

	// 1. Heavy, Smooth Critically-Damped Weapon-Weighted Mouse-Turn Sway & Inertia
	{
		const float InvDt = (ClampedDt > KINDA_SMALL_NUMBER) ? (1.f / ClampedDt) : 60.f;
		// Normalize mouse delta to a smooth angular rate and soft-clamp via Tanh so fast flicks feel weighty, never twitchy
		const FVector2D SoftLookRate(
			FMath::Tanh((C.PendingLookDelta.X * InvDt) / 90.f),
			FMath::Tanh((C.PendingLookDelta.Y * InvDt) / 90.f)
		);
		C.PendingLookDelta = FVector2D::ZeroVector;

		const float BlockDampen = bIsBlocking ? 0.45f : 1.0f;
		const FVector2D TargetSway = SoftLookRate * (2.35f * SwayWeight * BlockDampen);

		const float Stiffness = 38.f / FMath::Clamp(SwayWeight, 0.70f, 1.75f);
		const float Damping = 12.2f;
		const FVector2D Accel = Stiffness * (TargetSway - C.SwayPos) - Damping * C.SwayVel;
		C.SwayVel += Accel * ClampedDt;
		C.SwayPos += C.SwayVel * ClampedDt;
		C.SwayPos.X = FMath::Clamp(C.SwayPos.X, -3.2f, 3.2f);
		C.SwayPos.Y = FMath::Clamp(C.SwayPos.Y, -2.4f, 2.4f);
	}

	// 2. Grounded / Jump Lift / Heavy Landing Dip Spring
	const bool bGrounded = C.GetCharacterMovement() ? C.GetCharacterMovement()->IsMovingOnGround() : true;
	const float VelZ = C.GetVelocity().Z;
	if (!bGrounded)
	{
		C.LastAirborneVelZ = VelZ;
		const float TargetAirLift = FMath::Clamp(-VelZ * 0.0065f, -2.4f, 2.4f);
		C.AirborneLiftZ = FMath::FInterpTo(C.AirborneLiftZ, TargetAirLift, ClampedDt, 8.f);
	}
	else
	{
		if (!C.bWasGrounded && C.LastAirborneVelZ < -180.f)
		{
			const float ImpactNorm = FMath::Clamp((-C.LastAirborneVelZ - 180.f) / 520.f, 0.25f, 1.35f);
			C.LandingDipVelZ -= 46.f * ImpactNorm;
			C.CameraPunchPitch -= 2.6f * ImpactNorm;
			// Landing: a hard run-step plus the heavy armor settle (no pitch-down: it made the old landing sound muffled).
			C.PlayMovementSFX(C.SFX_FootstepRun, C.LastFootstepSfxIndex, 0.70f + 0.20f * FMath::Min(ImpactNorm, 1.f), 0.95f, 1.0f, TEXT("Player.Step.Land"));
			C.PlayHeavyFoley();
			// Prevent stride bob from firing a duplicate step on the landing frame
			C.LastFootstepHalfCycle = FMath::FloorToInt(C.WalkBobPhase / PI);
		}
		C.LastAirborneVelZ = 0.f;
		C.AirborneLiftZ = FMath::FInterpTo(C.AirborneLiftZ, 0.f, ClampedDt, 14.f);
	}
	C.bWasGrounded = bGrounded;

	// Spring-damper for LandingDipZ
	{
		const float LandAccel = -140.f * C.LandingDipZ - 15.5f * C.LandingDipVelZ;
		C.LandingDipVelZ += LandAccel * ClampedDt;
		C.LandingDipZ = FMath::Clamp(C.LandingDipZ + C.LandingDipVelZ * ClampedDt, -5.5f, 2.5f);
	}

	// 3. Organic Breathing Idle Drift + Grounded Walk/Sprint Stride Bob + Footstep Cadence
	C.BreathPhase += ClampedDt * 1.65f;
	const float BreathY = FMath::Sin(C.BreathPhase * 0.7f) * 0.18f;
	const float BreathZ = FMath::Sin(C.BreathPhase * 1.4f) * 0.28f;
	const float BreathPitch = FMath::Cos(C.BreathPhase * 1.4f) * 0.28f;

	const float Speed2D = bGrounded ? C.GetVelocity().Size2D() : 0.f;
	const float MoveNorm = FMath::Clamp(Speed2D / FMath::Max(100.f, C.WalkSpeed), 0.f, 1.55f);
	const bool bActuallySprinting = bGrounded && C.bIsSprinting && C.LastMoveInput.Y > 0.2f && !bInCombatAction && Speed2D > C.WalkSpeed * 0.85f;

	// Armor foley layered on movement start and stop, from the move input (hit knockback and stagger slides are not the player
	// starting to walk), debounced so stutter-stepping doesn't rattle every frame.
	// Rare by design (RB4 mix): MoveStart only once a start turns brisk (sprint or run-speed), MoveStop only after >= 1.5 s of
	// movement, both behind a 2.8 s cooldown; Heavy is limited in PlayHeavyFoley.
	C.FoleyMoveCooldown = FMath::Max(0.f, C.FoleyMoveCooldown - ClampedDt);
	C.FoleyHeavyCooldown = FMath::Max(0.f, C.FoleyHeavyCooldown - ClampedDt);
	const bool bFoleyMoving = bGrounded && !C.LastMoveInput.IsNearlyZero(0.2f);
	if (bFoleyMoving != C.bFoleyWasMoving)
	{
		C.bFoleyWasMoving = bFoleyMoving;
		const bool bHadMovedLong = C.FoleyMovingTimeSec >= 1.5f;
		C.FoleyMovingTimeSec = 0.f;
		C.bFoleyStartPending = bFoleyMoving;
		if (!bFoleyMoving && bHadMovedLong && C.FoleyMoveCooldown <= 0.f)
		{
			C.FoleyMoveCooldown = 2.8f;
			C.PlayMovementSFX(C.SFX_ArmorFoleyMove, C.LastArmorMoveSfxIndex, 0.25f, 0.97f, 1.03f, TEXT("Player.Foley.MoveStop"));
		}
	}
	if (bFoleyMoving)
	{
		C.FoleyMovingTimeSec += ClampedDt;
		if (C.bFoleyStartPending && (bActuallySprinting || Speed2D > C.WalkSpeed * 1.15f))
		{
			C.bFoleyStartPending = false;
			if (C.FoleyMoveCooldown <= 0.f)
			{
				C.FoleyMoveCooldown = 2.8f;
				C.PlayMovementSFX(C.SFX_ArmorFoleyMove, C.LastArmorMoveSfxIndex, 0.35f, 0.97f, 1.03f, TEXT("Player.Foley.MoveStart"));
			}
		}
	}

	if (MoveNorm > 0.12f)
	{
		const float BobRate = bActuallySprinting ? 11.2f : (6.8f + MoveNorm * 2.4f);
		C.WalkBobPhase += ClampedDt * BobRate;

		// Trigger crisp stone footsteps at each foot-strike trough
		const int32 HalfCycle = FMath::FloorToInt(C.WalkBobPhase / PI);
		if (HalfCycle != C.LastFootstepHalfCycle)
		{
			C.LastFootstepHalfCycle = HalfCycle;
			// Armored boots: run set when sprinting or clearly above walk speed, else walk set. Pitch stays near 1.0 (crisp, not dulled).
			const bool bRunStep = bActuallySprinting || Speed2D > C.WalkSpeed * 1.15f;
			C.PlayMovementSFX(bRunStep ? C.SFX_FootstepRun : C.SFX_FootstepWalk, C.LastFootstepSfxIndex, bRunStep ? 0.715f : 0.75f, 0.97f, 1.04f,
				bRunStep ? TEXT("Player.Step.Run") : TEXT("Player.Step.Walk"));
		}
	}
	else
	{
		// Decay phase softly so idle hands rest without abrupt jump
		C.WalkBobPhase = FMath::FInterpTo(C.WalkBobPhase, FMath::RoundToFloat(C.WalkBobPhase / PI) * PI, ClampedDt, 6.f);
	}

	const float BobScale = bInCombatAction ? 0.38f : 1.0f;
	const float BobY = FMath::Cos(C.WalkBobPhase) * (MoveNorm * 0.92f) * BobScale;
	const float BobZ = -FMath::Abs(FMath::Sin(C.WalkBobPhase)) * (MoveNorm * 0.95f) * BobScale;

	// 4. Strafe Banking, Real Sprint Weapon Tuck, Dodge Bank & Push Forward Punch
	const float TargetStrafe = FMath::Clamp(C.LastMoveInput.X, -1.f, 1.f) * (bGrounded ? 1.f : 0.35f);
	C.SmoothedStrafeBank = FMath::FInterpTo(C.SmoothedStrafeBank, TargetStrafe, ClampedDt, 9.5f);

	C.SprintTuckAlpha = FMath::FInterpTo(C.SprintTuckAlpha, bActuallySprinting ? 1.f : 0.f, ClampedDt, bActuallySprinting ? 7.5f : 12.f);
	C.BashPunchAlpha = FMath::FInterpTo(C.BashPunchAlpha, 0.f, ClampedDt, 14.f);
	C.DodgeBankRoll = FMath::FInterpTo(C.DodgeBankRoll, 0.f, ClampedDt, 10.f);
	C.DodgeFOVImpulse = FMath::FInterpTo(C.DodgeFOVImpulse, 0.f, ClampedDt, 9.f);

	C.CameraPunchPitch = FMath::FInterpTo(C.CameraPunchPitch, 0.f, ClampedDt, 13.f);
	C.CameraPunchRoll = FMath::FInterpTo(C.CameraPunchRoll, 0.f, ClampedDt, 13.f);
	C.CombatCameraFOVImpulse = FMath::FInterpTo(C.CombatCameraFOVImpulse, 0.f, ClampedDt, 12.f);
	C.CombatCameraLungeImpulseCm = FMath::FInterpTo(C.CombatCameraLungeImpulseCm, 0.f, ClampedDt, 14.f);
	C.HitConfirmRattleAlpha = FMath::FInterpTo(C.HitConfirmRattleAlpha, 0.f, ClampedDt, 24.f);

	// 4b. Stage 2 Pillar 2 — Weapon Inspect & Organic Living Idle Fidget Scheduler
	if (C.bIsInspectingWeapon)
	{
		if (bActuallySprinting || bInCombatAction)
		{
			C.CancelInspectOrFidget(0.08f);
		}
		else
		{
			C.InspectRemainingSeconds -= ClampedDt;
			if (C.InspectRemainingSeconds <= 0.f)
			{
				C.bIsInspectingWeapon = false;
				C.InspectRemainingSeconds = 0.f;
			}
		}
	}
	else if (C.bIsPlayingIdleFidget)
	{
		if (bActuallySprinting || bInCombatAction)
		{
			C.CancelInspectOrFidget(0.08f);
		}
		else
		{
			C.IdleFidgetRemainingSeconds -= ClampedDt;
			if (C.IdleFidgetRemainingSeconds <= 0.f)
			{
				C.bIsPlayingIdleFidget = false;
				C.IdleFidgetRemainingSeconds = 0.f;
			}
		}
	}
	else
	{
		const bool bSkillBusy = C.SkillComponent && C.SkillComponent->IsAnyBlockingSkillActive();
		// Never play 3P body idle fidgets underneath the local 1P viewer (keeps look-down stable; co-op/3P still fidgets).
		const bool bCalmIdle = !C.IsLocalFirstPersonViewer() && bGrounded && !bInCombatAction && !bActuallySprinting && !bSkillBusy && MoveNorm < 0.35f;
		if (bCalmIdle)
		{
			C.CalmIdleSeconds += ClampedDt;
			if (C.CalmIdleSeconds >= C.NextIdleFidgetThreshold)
			{
				C.CalmIdleSeconds = 0.f;
				C.NextIdleFidgetThreshold = FMath::RandRange(8.5f, 13.5f);
				if (Weapon)
				{
					if (UAnimSequence* FidgetAnim = Weapon->AnimIdleFidget.LoadSynchronous())
					{
						if (PlayCompatibleBodyAnim(FidgetAnim, 0.14f, 0.18f, false, 1.0f))
						{
							C.bIsPlayingIdleFidget = true;
							C.IdleFidgetRemainingSeconds = FMath::Max(0.4f, FidgetAnim->GetPlayLength());
							if (UAshenAudioSubsystem* AudioSub = GetWorld() ? GetWorld()->GetSubsystem<UAshenAudioSubsystem>() : nullptr)
							{
								AudioSub->PlayAttachedCombatSound(Weapon, EAshenCombatSoundEvent::IdleFidget, C.GetRootComponent(), 0.42f, 0.94f, 1.06f, 0, true);
							}
						}
					}
				}
			}
		}
		else
		{
			C.CalmIdleSeconds = 0.f;
		}
	}

	const FAshenSkillPresentationState SkillPres = C.SkillComponent ? C.SkillComponent->GetPresentationState() : FAshenSkillPresentationState();
	const float OverheadRaise = SkillPres.bOverheadWindingUp ? FMath::Clamp(SkillPres.OverheadAlpha * 2.1f, 0.f, 1.f) : 0.f;

	// Subtle dynamic FOV (Sprint widen + Dodge pulse + Skill charge focus / ram surge)
	if (C.FirstPersonCamera)
	{
		float SkillFOV = 0.f;
		if (SkillPres.bOverheadWindingUp)
		{
			SkillFOV = -5.2f * OverheadRaise;
		}
		else if (SkillPres.bFireballGathering)
		{
			SkillFOV = -4.0f * SkillPres.FireballGatherAlpha;
		}
		const float TargetFOV = C.BaseFOV + (C.SprintTuckAlpha * 4.5f) + C.DodgeFOVImpulse + SkillFOV;
		C.FirstPersonCamera->FieldOfView = FMath::FInterpTo(C.FirstPersonCamera->FieldOfView, TargetFOV, ClampedDt, 10.f);
	}

	// S2 (Hayden 2026-12-07): ease all passive 1P pivot motion (sway, bob, breath, dip, airborne lift, strafe/dodge bank, sprint tuck)
	// cleanly to 0 over ~40ms during Active sword swings for tight blade-to-trace alignment; keep impact rattle & push punch.
	const bool bIsActiveSwordSwing = C.CombatComponent
		&& (C.CombatComponent->GetPhase() == EAshenCombatPhase::Active)
		&& (C.CombatComponent->GetCurrentAttack() != EAshenAttackVector::Kick);
	C.ActivePivotMotionScale = FMath::FInterpTo(C.ActivePivotMotionScale, bIsActiveSwordSwing ? 0.f : 1.f, ClampedDt, 34.f);

	// Drive camera-attached Split-Rig Arms1PRigPivot with critically-damped sway, stride bob, landing dip & guard height override
	if (C.Arms1PRigPivot)
	{
		// Local-viewer-only data-driven 1P Arms1PRigPivot framing clearance (authored per weapon combo node on FAshenComboCameraFeel).
		// Strictly zero at Idle/Block/remote proxies/server.
		FVector TargetSwingFrameCm = FVector::ZeroVector;
		if (C.IsLocalFirstPersonViewer() && C.CombatComponent)
		{
			if (const FAshenComboNode* FramingNode = C.CombatComponent->GetActiveComboNode())
			{
				const FVector& NodeOffset = FramingNode->CameraFeel.Arms1PFramingOffsetCm;
				if (!NodeOffset.IsNearlyZero())
				{
					const EAshenCombatPhase CPhase = C.CombatComponent->GetPhase();
					const float CAlpha = C.CombatComponent->GetPhaseAlpha();
					const bool bHoldActive = FramingNode->CameraFeel.bHoldArms1PFramingThroughActive;
					float Env = 0.f;
					if (CPhase == EAshenCombatPhase::Windup)
					{
						Env = FMath::InterpEaseOut(0.f, 1.f, FMath::Clamp(CAlpha * 1.25f, 0.f, 1.f), 1.8f);
					}
					else if (CPhase == EAshenCombatPhase::Active)
					{
						Env = bHoldActive
							? 1.0f
							: FMath::Clamp(1.0f - CAlpha * 1.35f, 0.f, 1.f);
					}
					else if (CPhase == EAshenCombatPhase::Recovery && bHoldActive)
					{
						Env = FMath::Clamp(1.0f - CAlpha * 2.2f, 0.f, 1.f);
					}
					TargetSwingFrameCm = NodeOffset * Env;
				}
			}
		}
		C.SmoothedSwingFramingOffsetCm = FMath::VInterpTo(C.SmoothedSwingFramingOffsetCm, TargetSwingFrameCm, ClampedDt, 24.f);
		if (C.SmoothedSwingFramingOffsetCm.SizeSquared() < 0.0004f && TargetSwingFrameCm.IsZero())
		{
			C.SmoothedSwingFramingOffsetCm = FVector::ZeroVector;
		}

		const float P = C.ActivePivotMotionScale;
		const float HeightOverrideCm = C.bHas1PGuardHeightOverride ? C.Override1PGuardHeightCm : 0.f;
		const float RattleZ = (C.HitConfirmRattleAlpha > KINDA_SMALL_NUMBER)
			? (FMath::Sin(GetWorld() ? GetWorld()->GetTimeSeconds() * 95.f : 0.f) * C.HitConfirmRattleAlpha * 0.9f)
			: 0.f;
		const FVector PivotLoc(
			C.BashPunchAlpha * 3.8f - (C.SprintTuckAlpha * 2.5f * P) + C.SmoothedSwingFramingOffsetCm.X,
			((-C.SwayPos.X * 1.15f) + BobY + BreathY) * P + C.SmoothedSwingFramingOffsetCm.Y,
			(((-C.SwayPos.Y * 0.90f) + BobZ + BreathZ + C.LandingDipZ * 0.85f + C.AirborneLiftZ * 0.65f - C.SprintTuckAlpha * 2.8f) * P) + RattleZ + HeightOverrideCm + C.SmoothedSwingFramingOffsetCm.Z
		);
		const FRotator PivotRot(
			(BreathPitch + (-C.SwayPos.Y * 1.10f) + (C.LandingDipZ * 0.55f) - (C.SprintTuckAlpha * 4.5f)) * P,
			((-C.SwayPos.X * 1.45f) + (C.SprintTuckAlpha * 5.0f)) * P,
			((-C.SmoothedStrafeBank * 2.2f) + (-C.SwayPos.X * 1.25f) + (C.DodgeBankRoll * 0.35f) - (C.SprintTuckAlpha * 6.0f)) * P
		);
		C.Arms1PRigPivot->SetRelativeLocationAndRotation(PivotLoc, PivotRot);
	}
}

float UAshenFirstPersonRigComponent::ComputeKickCameraPitchDipDeg() const
{
	const AAshenCharacter* C = GetCharacterOwner();
	if (!C || !C->IsLocalFirstPersonViewer() || C->KickCameraPitchDipDeg <= 0.f)
	{
		return 0.f;
	}
	const USkeletalMeshComponent* BodyMesh = C->GetMesh();
	const UAshenAnimInstance* AnimInst = BodyMesh ? Cast<UAshenAnimInstance>(BodyMesh->GetAnimInstance()) : nullptr;
	const UWeaponDataAsset* Weapon = C->CombatComponent ? C->CombatComponent->GetEquippedWeapon() : nullptr;
	if (!AnimInst || !Weapon)
	{
		return 0.f;
	}
	const UAnimSequence* ActiveSeq = AnimInst->GetActiveActionSequence();
	const UAnimSequence* KickSeq = Weapon->Anim1P_Kick.Get();
	if (!ActiveSeq || !KickSeq || ActiveSeq != KickSeq)
	{
		return 0.f;
	}
	const float Weight = FMath::Clamp(AnimInst->GetActiveActionWeight(), 0.f, 1.f);
	if (Weight <= KINDA_SMALL_NUMBER)
	{
		return 0.f;
	}
	const float PlayLen = FMath::Max(0.05f, ActiveSeq->GetPlayLength());
	const float U = FMath::Clamp(AnimInst->GetActiveActionTime() / PlayLen, 0.f, 1.f);
	if (U < 0.06f || U > 0.87f)
	{
		return 0.f;
	}
	float DipAlpha = 1.f;
	if (U < 0.24f)
	{
		DipAlpha = FMath::SmoothStep(0.06f, 0.24f, U);
	}
	else if (U > 0.54f)
	{
		DipAlpha = 1.f - FMath::SmoothStep(0.54f, 0.87f, U);
	}
	return C->KickCameraPitchDipDeg * DipAlpha * Weight;
}

void UAshenFirstPersonRigComponent::ApplyCombatCameraFeel(float DeltaTime, FMinimalViewInfo& OutResult)
{
	AAshenCharacter* Owner = GetCharacterOwner();
	if (!Owner || !Owner->FirstPersonCamera || !Owner->FirstPersonCamera->IsActive())
	{
		return;
	}
	AAshenCharacter& C = *Owner;

	const float TargetDip = ComputeKickCameraPitchDipDeg();
	if (TargetDip > KINDA_SMALL_NUMBER)
	{
		// Track the authored smoothstep curve directly while Anim1P_Kick is driving.
		C.SmoothedKickCameraPitchDipDeg = TargetDip;
	}
	else if (!C.IsLocalFirstPersonViewer())
	{
		C.SmoothedKickCameraPitchDipDeg = 0.f;
	}
	else if (C.SmoothedKickCameraPitchDipDeg > KINDA_SMALL_NUMBER)
	{
		// If Kick is interrupted mid-dip (e.g. hit reaction), ease smoothly back to 0 instead of snapping in 1 frame.
		const float ClampedDt = FMath::Clamp(DeltaTime, 0.001f, 0.05f);
		C.SmoothedKickCameraPitchDipDeg = FMath::FInterpTo(C.SmoothedKickCameraPitchDipDeg, 0.f, ClampedDt, 14.f);
		if (C.SmoothedKickCameraPitchDipDeg < 0.05f)
		{
			C.SmoothedKickCameraPitchDipDeg = 0.f;
		}
	}

	if (C.SmoothedKickCameraPitchDipDeg > KINDA_SMALL_NUMBER)
	{
		OutResult.Rotation.Pitch = FMath::Clamp(OutResult.Rotation.Pitch - C.SmoothedKickCameraPitchDipDeg, -89.f, 89.f);
	}

	// Local-only data-driven per-node 1P combat camera feel (windup anticipation -> active whip/lunge/FOV -> hit micro-kick).
	// Strictly 0 at Idle & when not local 1P viewer so external cameras and level-pitch harness checks stay exact!
	float TargetPitchDeg = 0.f;
	float TargetRollDeg = 0.f;
	float TargetLungeCm = 0.f;
	float TargetFOVDeg = 0.f;
	if (C.IsLocalFirstPersonViewer() && C.CombatComponent)
	{
		const EAshenCombatPhase Phase = C.CombatComponent->GetPhase();
		const FAshenComboNode* ActiveNode = C.CombatComponent->GetActiveComboNode();
		const float Alpha = C.CombatComponent->GetPhaseAlpha();

		if (Phase == EAshenCombatPhase::Windup && ActiveNode)
		{
			const float Ease = FMath::InterpEaseInOut(0.f, 1.f, Alpha, 2.f);
			const FAshenComboCameraFeel& Feel = ActiveNode->CameraFeel;
			TargetPitchDeg += Feel.WindupPitchDeg * Ease;
			TargetRollDeg  += Feel.WindupRollDeg * Ease;
			TargetFOVDeg   += Feel.WindupFOVDelta * Ease;
		}

		TargetPitchDeg += FMath::Clamp(C.CameraPunchPitch, -11.5f, 9.0f);
		TargetRollDeg  += FMath::Clamp(C.CameraPunchRoll, -10.0f, 10.0f);
		TargetLungeCm   = FMath::Clamp(FMath::Max(C.CombatCameraLungeImpulseCm, C.BashPunchAlpha * 6.5f), 0.f, 9.5f);
		TargetFOVDeg   += FMath::Clamp(C.CombatCameraFOVImpulse, -6.5f, 7.5f);
	}

	const float ClampedDt = FMath::Clamp(DeltaTime, 0.001f, 0.05f);
	if (!C.IsLocalFirstPersonViewer())
	{
		C.SmoothedCombatCamPitchDeg = 0.f;
		C.SmoothedCombatCamRollDeg = 0.f;
		C.SmoothedCombatCamLungeCm = 0.f;
		C.SmoothedCombatCamFOVDeg = 0.f;
	}
	else
	{
		C.SmoothedCombatCamPitchDeg = FMath::FInterpTo(C.SmoothedCombatCamPitchDeg, TargetPitchDeg, ClampedDt, 18.f);
		C.SmoothedCombatCamRollDeg  = FMath::FInterpTo(C.SmoothedCombatCamRollDeg, TargetRollDeg, ClampedDt, 18.f);
		C.SmoothedCombatCamLungeCm  = FMath::FInterpTo(C.SmoothedCombatCamLungeCm, TargetLungeCm, ClampedDt, 22.f);
		C.SmoothedCombatCamFOVDeg   = FMath::FInterpTo(C.SmoothedCombatCamFOVDeg, TargetFOVDeg, ClampedDt, 16.f);
		if (FMath::Abs(C.SmoothedCombatCamPitchDeg) < 0.02f && FMath::Abs(TargetPitchDeg) < 0.02f) { C.SmoothedCombatCamPitchDeg = 0.f; }
		if (FMath::Abs(C.SmoothedCombatCamRollDeg)  < 0.02f && FMath::Abs(TargetRollDeg)  < 0.02f) { C.SmoothedCombatCamRollDeg  = 0.f; }
		if (FMath::Abs(C.SmoothedCombatCamLungeCm)  < 0.02f && FMath::Abs(TargetLungeCm)  < 0.02f) { C.SmoothedCombatCamLungeCm  = 0.f; }
		if (FMath::Abs(C.SmoothedCombatCamFOVDeg)   < 0.02f && FMath::Abs(TargetFOVDeg)   < 0.02f) { C.SmoothedCombatCamFOVDeg   = 0.f; }
	}

	if (FMath::Abs(C.SmoothedCombatCamPitchDeg) > KINDA_SMALL_NUMBER || FMath::Abs(C.SmoothedCombatCamRollDeg) > KINDA_SMALL_NUMBER)
	{
		OutResult.Rotation.Pitch = FMath::Clamp(OutResult.Rotation.Pitch + C.SmoothedCombatCamPitchDeg, -89.f, 89.f);
		OutResult.Rotation.Roll  = FMath::Clamp(OutResult.Rotation.Roll  + C.SmoothedCombatCamRollDeg, -12.f, 12.f);
	}
	if (C.SmoothedCombatCamLungeCm > KINDA_SMALL_NUMBER)
	{
		OutResult.Location += OutResult.Rotation.Vector() * C.SmoothedCombatCamLungeCm;
	}
	if (FMath::Abs(C.SmoothedCombatCamFOVDeg) > KINDA_SMALL_NUMBER)
	{
		OutResult.FOV = FMath::Clamp(OutResult.FOV + C.SmoothedCombatCamFOVDeg, 75.f, 115.f);
	}
}

void UAshenFirstPersonRigComponent::SetupCanonicalFullBodyMesh()
{
	AAshenCharacter* Owner = GetCharacterOwner();
	if (!Owner)
	{
		return;
	}
	AAshenCharacter& C = *Owner;

	USkeletalMeshComponent* BodyMesh = C.GetMesh();
	if (!BodyMesh)
	{
		return;
	}

	USkeletalMesh* CanonicalMesh = nullptr;
	C.bUsingSplitBodyHead = false;
	if (FPackageName::DoesPackageExist(TEXT("/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Body")))
	{
		CanonicalMesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Body.MHC_JohnAshenSpire_Body"));
		C.bUsingSplitBodyHead = (CanonicalMesh != nullptr);
	}

	if (!CanonicalMesh)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("AAshenCharacter::SetupCanonicalFullBodyMesh: Missing canonical body mesh /Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Body (no silent Manny fallback)."));
		C.bHasFullBodyMesh = false;
		return;
	}

	BodyMesh->SetSkeletalMeshAsset(CanonicalMesh);
	BodyMesh->SetRelativeLocation(FVector(0.f, 0.f, -96.f));
	BodyMesh->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
	BodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BodyMesh->SetOwnerNoSee(false);
	BodyMesh->SetCastShadow(true);
	BodyMesh->bCastHiddenShadow = true;
	BodyMesh->SetAnimInstanceClass(UAshenAnimInstance::StaticClass());
	C.bHasFullBodyMesh = true;

	// Owner-only clipped 1P look-down body follows GetMesh() via LeaderPose (zero extra AnimInstance cost;
	// leave SkeletalMeshAsset null until Mutable "Body1P" finishes so unclipped head/arms never flash on frame 0).
	if (C.FirstPersonBodyMesh)
	{
		C.FirstPersonBodyMesh->AttachToComponent(BodyMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		C.FirstPersonBodyMesh->SetRelativeLocation(FVector::ZeroVector);
		C.FirstPersonBodyMesh->SetRelativeRotation(FRotator::ZeroRotator);
		C.FirstPersonBodyMesh->SetDisablePostProcessBlueprint(true);
		C.FirstPersonBodyMesh->SetLeaderPoseComponent(BodyMesh, true);
		C.FirstPersonBodyMesh->SetVisibility(false);
	}

	// Attach synchronized MetaHuman Head mesh via SetLeaderPoseComponent (seamless neck, real irises, hidden to owner in 1P!)
	if (C.FullBodyHeadMeshComp)
	{
		USkeletalMesh* HeadSKM = nullptr;
		if (C.bUsingSplitBodyHead && FPackageName::DoesPackageExist(TEXT("/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Head")))
		{
			HeadSKM = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Head.MHC_JohnAshenSpire_Head"));
		}
		if (HeadSKM)
		{
			C.FullBodyHeadMeshComp->SetSkeletalMeshAsset(HeadSKM);
			C.FullBodyHeadMeshComp->AttachToComponent(BodyMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
			C.FullBodyHeadMeshComp->SetRelativeLocation(FVector::ZeroVector);
			C.FullBodyHeadMeshComp->SetRelativeRotation(FRotator::ZeroRotator);
			// Use CopyPoseFromMesh (NOT SetLeaderPoseComponent!) so Face_Archetype_Skeleton's 700+ FACIAL_* child bones stay welded to head during slashes/crouches!
			C.FullBodyHeadMeshComp->SetLeaderPoseComponent(nullptr);
			C.FullBodyHeadMeshComp->SetAnimationMode(EAnimationMode::AnimationBlueprint);
			C.FullBodyHeadMeshComp->SetAnimInstanceClass(UAshenMetaHumanHeadAnimInstance::StaticClass());
			C.FullBodyHeadMeshComp->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			C.FullBodyHeadMeshComp->SetVisibility(true);
			C.FullBodyHeadMeshComp->SetCastShadow(true);
			C.FullBodyHeadMeshComp->bCastHiddenShadow = true;
		}
		else
		{
			C.FullBodyHeadMeshComp->SetVisibility(false);
			C.bUsingSplitBodyHead = false;
		}
	}

	// Step 2: Load upright athletic UE 5.9 Game Animation Sample M_Relaxed_* 8-direction locomotion retargeted onto SK_Ashen_MetaHuman!
	// (M_Neutral_Run/Sprint in GameAnimationSample hunch neck_01 52 deg forward over an upright pelvis; M_Relaxed_* stays natural & upright.)
	auto LoadJohnLoco = [](const TCHAR* Name) -> UAnimSequence*
	{
		const FString Pkg = FString::Printf(TEXT("/Game/Art/Animations/JohnAshenSpire/Locomotion/%s"), Name);
		if (!FPackageName::DoesPackageExist(Pkg))
		{
			return nullptr;
		}
		const FString Obj = FString::Printf(TEXT("%s.%s"), *Pkg, Name);
		return LoadObject<UAnimSequence>(nullptr, *Obj);
	};

	C.FullBodyLocomotionSet = FAshenDirectionalLocomotionSet();
	// Use upright heroic Neutral Stand Idle (Relaxed Stand Idle has slouched forward "computer-neck" posture!),
	// paired with upright athletic Relaxed 8-dir Walk/Run/Sprint loops!
	C.FullBodyLocomotionSet.Idle    = LoadJohnLoco(TEXT("A_John_Neutral_Stand_Idle_Loop"));
	C.FullBodyLocomotionSet.WalkF   = LoadJohnLoco(TEXT("A_John_Relaxed_Walk_Loop_F"));
	C.FullBodyLocomotionSet.WalkFL  = LoadJohnLoco(TEXT("A_John_Relaxed_Walk_Loop_FL"));
	C.FullBodyLocomotionSet.WalkFR  = LoadJohnLoco(TEXT("A_John_Relaxed_Walk_Loop_FR"));
	C.FullBodyLocomotionSet.WalkB   = LoadJohnLoco(TEXT("A_John_Relaxed_Walk_Loop_B"));
	C.FullBodyLocomotionSet.WalkBL  = LoadJohnLoco(TEXT("A_John_Relaxed_Walk_Loop_BL"));
	C.FullBodyLocomotionSet.WalkBR  = LoadJohnLoco(TEXT("A_John_Relaxed_Walk_Loop_BR"));
	C.FullBodyLocomotionSet.WalkL   = LoadJohnLoco(TEXT("A_John_Relaxed_Walk_Loop_LL"));
	C.FullBodyLocomotionSet.WalkR   = LoadJohnLoco(TEXT("A_John_Relaxed_Walk_Loop_RL"));
	C.FullBodyLocomotionSet.RunF    = LoadJohnLoco(TEXT("A_John_Relaxed_Run_Loop_F"));
	C.FullBodyLocomotionSet.RunFL   = LoadJohnLoco(TEXT("A_John_Relaxed_Run_Loop_FL"));
	C.FullBodyLocomotionSet.RunFR   = LoadJohnLoco(TEXT("A_John_Relaxed_Run_Loop_FR"));
	C.FullBodyLocomotionSet.RunB    = LoadJohnLoco(TEXT("A_John_Relaxed_Run_Loop_B"));
	C.FullBodyLocomotionSet.RunBL   = LoadJohnLoco(TEXT("A_John_Relaxed_Run_Loop_BL"));
	C.FullBodyLocomotionSet.RunBR   = LoadJohnLoco(TEXT("A_John_Relaxed_Run_Loop_BR"));
	C.FullBodyLocomotionSet.RunL    = LoadJohnLoco(TEXT("A_John_Relaxed_Run_Loop_LL"));
	C.FullBodyLocomotionSet.RunR    = LoadJohnLoco(TEXT("A_John_Relaxed_Run_Loop_RL"));
	C.FullBodyLocomotionSet.SprintF = LoadJohnLoco(TEXT("A_John_Relaxed_Sprint_Loop_F"));

	C.FullBodyIdleAnim = C.FullBodyLocomotionSet.Idle;
	if (FPackageName::DoesPackageExist(TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Idle_01")))
	{
		C.FullBodyArmedIdleAnim = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Idle_01.A_John_Combat_Idle_01"));
	}
	C.FullBodyWalkAnim = C.FullBodyLocomotionSet.WalkF;
	C.FullBodyTurnLeftAnim  = LoadJohnLoco(TEXT("A_John_Neutral_Stand_Turn_090_L"));
	C.FullBodyTurnRightAnim = LoadJohnLoco(TEXT("A_John_Neutral_Stand_Turn_090_R"));
	if (!C.FullBodyWalkAnim && FPackageName::DoesPackageExist(TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Walk_01")))
	{
		C.FullBodyWalkAnim = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Walk_01.A_John_Combat_Walk_01"));
	}

	if (UAshenAnimInstance* BodyAnim = Cast<UAshenAnimInstance>(BodyMesh->GetAnimInstance()))
	{
		if (C.FullBodyLocomotionSet.IsValid())
		{
			BodyAnim->SetDirectionalLocomotionSet(C.FullBodyLocomotionSet);
		}
		else
		{
			BodyAnim->SetLocomotionState(C.FullBodyIdleAnim, C.FullBodyWalkAnim, 0.f, 1.0f);
		}
		BodyAnim->SetHandPoses(
			C.bBareBodyTestMode ? EAshenHandPose::RelaxedOpen : EAshenHandPose::OffhandReady,
			C.bBareBodyTestMode ? EAshenHandPose::RelaxedOpen : EAshenHandPose::SwordGrip,
			1.0f);
	}

	// Initialize owner-only Split-Rig FirstPersonArmsMesh with canonical skeleton + UAshenAnimInstance
	if (C.FirstPersonArmsMesh)
	{
		C.FirstPersonArmsMesh->SetSkeletalMeshAsset(CanonicalMesh);
		C.FirstPersonArmsMesh->SetRelativeLocation(C.FirstPersonArmsBaseOffsetCm);
		C.FirstPersonArmsMesh->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
		C.FirstPersonArmsMesh->SetAnimInstanceClass(UAshenAnimInstance::StaticClass());
		if (UAshenAnimInstance* ArmsAnim = Cast<UAshenAnimInstance>(C.FirstPersonArmsMesh->GetAnimInstance()))
		{
			ArmsAnim->SetLocomotionState(C.FullBodyIdleAnim, C.FullBodyIdleAnim, 0.f, 1.0f);
			ArmsAnim->SetWeaponClearanceConfig(0.f, !C.bBareBodyTestMode);
			ArmsAnim->SetHandPoses(
				C.bBareBodyTestMode ? EAshenHandPose::RelaxedOpen : EAshenHandPose::OffhandReady,
				C.bBareBodyTestMode ? EAshenHandPose::RelaxedOpen : EAshenHandPose::SwordGrip,
				1.0f);
		}
	}

	// Weapon attachment happens in RefreshWeaponVisuals (from the equipped UWeaponDataAsset), called after this.

	// Initialize shared UE 5.9 Mutable ("Body" + "Arms1P") + Physical Forma Hip Scabbard Equipment
	if (C.EquipmentComponent)
	{
		C.EquipmentComponent->OnEquipmentChanged.RemoveAll(this);
		C.EquipmentComponent->OnEquipmentChanged.AddWeakLambda(this, [this](const FAshenEquipmentLoadout&)
		{
			UpdateFirstPersonBodyState(0.f, /*bForceImmediate=*/true);
		});

		FAshenEquipmentLoadout StarterLoadout;
		StarterLoadout.Chest = EAshenChestGear::MeshyGambeson;
		StarterLoadout.bPants = true;
		StarterLoadout.bBoots = true;
		StarterLoadout.bGloves = true;
		StarterLoadout.bShoulders = false;
		StarterLoadout.bCloak = false;
		StarterLoadout.bHipScabbard = true;
		// Only bind the local-owner Mutable "Arms1P" + "Body1P" components when locally owned (remote co-op proxies
		// and listen-server copies never render local 1P meshes; PossessedBy/OnRep_Controller re-sync on ownership change).
		const bool bLocalOwner = C.IsLocallyOwnedCharacter();
		C.EquipmentComponent->InitializeForBodyMesh(
			BodyMesh,
			StarterLoadout,
			bLocalOwner ? C.FirstPersonArmsMesh.Get() : nullptr,
			bLocalOwner ? C.FirstPersonBodyMesh.Get() : nullptr);
	}
}

void UAshenFirstPersonRigComponent::UpdateFirstPersonBodyState(float DeltaTime, bool bForceImmediate)
{
	AAshenCharacter* Owner = GetCharacterOwner();
	if (!Owner)
	{
		return;
	}
	AAshenCharacter& C = *Owner;

	if (C.FirstPersonCamera)
	{
		C.FirstPersonCamera->SetActive(true);
	}

	const bool bSheathed = C.EquipmentComponent && C.EquipmentComponent->IsWeaponSheathed();
	const bool bArmedNow = !C.bBareBodyTestMode && !bSheathed;
	const bool bLocal1PViewerNow = C.IsLocalFirstPersonViewer();
	const bool bLocalOwner = C.IsLocallyOwnedCharacter();
	if (C.WeaponMeshComp)
	{
		C.WeaponMeshComp->SetOwnerNoSee(bLocal1PViewerNow);
		C.WeaponMeshComp->SetVisibility(bArmedNow && C.WeaponMeshComp->GetStaticMesh() != nullptr, false);
	}
	if (C.FirstPersonArmsMesh)
	{
		C.FirstPersonArmsMesh->SetVisibility(bLocal1PViewerNow, false);
		C.FirstPersonArmsMesh->VisibilityBasedAnimTickOption = bLocal1PViewerNow
			? EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones
			: EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	}
	if (C.FirstPersonWeaponMeshComp)
	{
		C.FirstPersonWeaponMeshComp->SetVisibility(bLocal1PViewerNow && bArmedNow && C.FirstPersonWeaponMeshComp->GetStaticMesh() != nullptr, false);
	}

	if (USkeletalMeshComponent* BodyMesh = C.GetMesh())
	{
		if (C.bHasFullBodyMesh)
		{
			// Split-Rig 3-component Mutable local 1P owner ONLY:
			// Hide intact 3P BodyMesh + Split Head from local owner via OwnerNoSee (preserving bCastHiddenShadow=true
			// for a full armed world shadow, zero HideBoneByName shoulder spikes), and show the cleanly clipped
			// owner-only FirstPersonBodyMesh ("Body1P", LeaderPose follower of BodyMesh) for look-down & 3P Kick.
			// Remote co-op teammates, listen-server copies, and external inspection cameras see intact GetMesh().
			const bool bWantLocal1PBody = bLocal1PViewerNow;
			BodyMesh->SetOwnerNoSee(bWantLocal1PBody);
			if (bWantLocal1PBody)
			{
				if (!C.bSavedBodyAnimTickOption)
				{
					C.SavedBodyAnimTickOption = BodyMesh->VisibilityBasedAnimTickOption;
					C.bSavedBodyAnimTickOption = true;
				}
				BodyMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			}
			else if (C.bSavedBodyAnimTickOption)
			{
				BodyMesh->VisibilityBasedAnimTickOption = C.SavedBodyAnimTickOption;
				C.bSavedBodyAnimTickOption = false;
			}
			if (C.FullBodyHeadMeshComp && C.bUsingSplitBodyHead)
			{
				C.FullBodyHeadMeshComp->SetOwnerNoSee(bWantLocal1PBody);
			}
			if (C.FirstPersonBodyMesh)
			{
				C.FirstPersonBodyMesh->SetVisibility(bWantLocal1PBody, false);
				if (bWantLocal1PBody && C.FirstPersonBodyMesh->LeaderPoseComponent.Get() != BodyMesh)
				{
					C.FirstPersonBodyMesh->SetLeaderPoseComponent(BodyMesh, true);
				}
			}
			if (C.EquipmentComponent)
			{
				C.EquipmentComponent->SetBodyFallbackOwnerNoSee(bWantLocal1PBody);
			}
			if (APlayerController* LocalPC = Cast<APlayerController>(C.GetController()))
			{
				if (LocalPC->IsLocalPlayerController() && LocalPC->PlayerCameraManager)
				{
					if (bWantLocal1PBody)
					{
						if (!C.bAppliedLocal1PViewPitchMin)
						{
							C.SavedNon1PViewPitchMin = LocalPC->PlayerCameraManager->ViewPitchMin;
							C.bAppliedLocal1PViewPitchMin = true;
						}
						LocalPC->PlayerCameraManager->ViewPitchMin = C.LookDownMinPitchDeg;
					}
					else if (C.bAppliedLocal1PViewPitchMin)
					{
						LocalPC->PlayerCameraManager->ViewPitchMin = C.SavedNon1PViewPitchMin;
						C.bAppliedLocal1PViewPitchMin = false;
					}
				}
			}

			// Agility-scaled grounded turn weight & 1P Turn-In-Place footwork
			const float AgiTurnRate = C.ComputeAgilityTurnRateDegPerSec();
			if (UCharacterMovementComponent* MoveComp = C.GetCharacterMovement())
			{
				MoveComp->RotationRate = FRotator(0.f, AgiTurnRate, 0.f);
			}

			const FVector Vel = C.GetVelocity();
			const float Speed2D = Vel.Size2D();
			const float CurActorYaw = C.GetActorRotation().Yaw;
			if (!C.bHasPrevActorYaw || bForceImmediate)
			{
				C.PrevActorYawForTurn = CurActorYaw;
				C.bHasPrevActorYaw = true;
			}

			if (UAshenAnimInstance* BodyAnim = Cast<UAshenAnimInstance>(BodyMesh->GetAnimInstance()))
			{
				if (DeltaTime > 0.f)
				{
					const float DeltaActorYaw = FMath::FindDeltaAngleDegrees(C.PrevActorYawForTurn, CurActorYaw);
					C.BodyRootYawOffset = FMath::Clamp(C.BodyRootYawOffset - DeltaActorYaw, -78.f, 78.f);

					if (Speed2D > 20.f)
					{
						C.BodyRootYawOffset = FMath::FInterpConstantTo(C.BodyRootYawOffset, 0.f, DeltaTime, AgiTurnRate * 1.35f);
						if (C.bTurningInPlace)
						{
							C.bTurningInPlace = false;
							C.ActiveTurnInPlaceDir = 0;
							BodyAnim->ReturnToLocomotion(0.14f);
						}
					}
					else
					{
						if (!C.bTurningInPlace && FMath::Abs(C.BodyRootYawOffset) > 36.f)
						{
							C.bTurningInPlace = true;
							const int32 TurnDir = (C.BodyRootYawOffset < 0.f) ? 1 : -1;
							C.ActiveTurnInPlaceDir = TurnDir;
							UAnimSequence* TurnAnim = (TurnDir > 0) ? C.FullBodyTurnRightAnim.Get() : C.FullBodyTurnLeftAnim.Get();
							if (TurnAnim)
							{
								const float TurnPlayRate = FMath::Clamp(AgiTurnRate / 200.f, 0.85f, 1.55f);
								BodyAnim->PlayCombatAction(TurnAnim, 0.12f, 0.18f, true, TurnPlayRate, false);
							}
						}

						if (C.bTurningInPlace)
						{
							const int32 DesiredDir = (C.BodyRootYawOffset < 0.f) ? 1 : -1;
							if (DesiredDir != C.ActiveTurnInPlaceDir && FMath::Abs(C.BodyRootYawOffset) > 22.f)
							{
								C.ActiveTurnInPlaceDir = DesiredDir;
								UAnimSequence* TurnAnim = (DesiredDir > 0) ? C.FullBodyTurnRightAnim.Get() : C.FullBodyTurnLeftAnim.Get();
								if (TurnAnim)
								{
									const float TurnPlayRate = FMath::Clamp(AgiTurnRate / 200.f, 0.85f, 1.55f);
									BodyAnim->PlayCombatAction(TurnAnim, 0.12f, 0.18f, true, TurnPlayRate, false);
								}
							}

							C.BodyRootYawOffset = FMath::FInterpConstantTo(C.BodyRootYawOffset, 0.f, DeltaTime, AgiTurnRate * 0.92f);
							if (FMath::Abs(C.BodyRootYawOffset) < 3.f)
							{
								C.BodyRootYawOffset = 0.f;
								C.bTurningInPlace = false;
								C.ActiveTurnInPlaceDir = 0;
								BodyAnim->ReturnToLocomotion(0.16f);
							}
						}
					}
				}

				BodyMesh->SetRelativeRotation(FRotator(0.f, -90.f + C.BodyRootYawOffset, 0.f));

				// Split-Rig idle split:
				//   - GetMesh() (3P look-down body + co-op/external): always stays on clean 3P mocap idle/locomotion.
				//   - FirstPersonArmsMesh (owner-only camera-attached 1P arms): plays authored 1P GuardIdle when armed.
				const UWeaponDataAsset* Weapon = C.CombatComponent ? C.CombatComponent->GetEquippedWeapon() : nullptr;
				const bool bLocal1PViewer = C.IsLocalFirstPersonViewer();
				if (Weapon != C.Cached1PGuardWeapon.Get())
				{
					C.Cached1PGuardWeapon = Weapon;
					C.Cached1PGuardIdleAnim = nullptr;
					C.bLoggedMissing1PGuardIdle = false;
				}
				// Local 1P look-down stays on upright Neutral Stand Idle (removes crouched 3P combat idle from 1P view);
				// co-op peers and external cameras still see John in his armed 3P combat stance.
				UAnimSequence* DesiredBodyIdle = (bArmedNow && !bLocal1PViewer) ? C.FullBodyArmedIdleAnim.Get() : C.FullBodyIdleAnim.Get();
				if (!DesiredBodyIdle)
				{
					DesiredBodyIdle = C.FullBodyIdleAnim.Get();
				}
				if (DesiredBodyIdle && DesiredBodyIdle != C.FullBodyLocomotionSet.Idle)
				{
					C.FullBodyLocomotionSet.Idle = DesiredBodyIdle;
					BodyAnim->SetDirectionalLocomotionSet(C.FullBodyLocomotionSet);
				}

				const float FwdSpeed   = FVector::DotProduct(Vel, C.GetActorForwardVector());
				const float RightSpeed = FVector::DotProduct(Vel, C.GetActorRightVector());
				if (C.FullBodyLocomotionSet.IsValid())
				{
					BodyAnim->UpdateDirectionalLocomotion(FwdSpeed, RightSpeed, 220.f, C.WalkSpeed, C.SprintSpeed);
				}
				else
				{
					const float SpeedNorm = FMath::Clamp(Speed2D / FMath::Max(1.f, C.WalkSpeed), 0.f, 1.f);
					const float WalkRate = FMath::Clamp(Speed2D / 190.f, 0.65f, 1.65f);
					BodyAnim->SetLocomotionState(C.FullBodyIdleAnim, C.FullBodyWalkAnim, SpeedNorm, WalkRate);
				}

				const EAshenCombatPhase Phase = C.CombatComponent ? C.CombatComponent->GetPhase() : EAshenCombatPhase::Idle;
				const bool bInActiveCombat = C.CombatComponent && (Phase != EAshenCombatPhase::Idle || C.CombatComponent->IsBlocking());
				const EAshenHandPose LeftPose  = (!bArmedNow) ? (bInActiveCombat ? EAshenHandPose::FistClosed : EAshenHandPose::RelaxedOpen)
					: EAshenHandPose::OffhandReady;
				const EAshenHandPose RightPose = (!bArmedNow) ? (bInActiveCombat ? EAshenHandPose::FistClosed : EAshenHandPose::RelaxedOpen) : EAshenHandPose::SwordGrip;
				BodyAnim->SetHandPoses(LeftPose, RightPose, 1.0f);
				BodyAnim->SetKeepIdleUpperBodyOnMove(false);

				const float ArmorBulk = C.EquipmentComponent ? C.EquipmentComponent->GetShoulderClearanceBulk() : 0.f;
				BodyAnim->SetWeaponClearanceConfig(ArmorBulk, bArmedNow);

				// Sync Split-Rig FirstPersonArmsMesh animation state (locally owned characters only)
				if (C.FirstPersonArmsMesh && bLocalOwner)
				{
					if (UAshenAnimInstance* ArmsAnim = Cast<UAshenAnimInstance>(C.FirstPersonArmsMesh->GetAnimInstance()))
					{
						UAnimSequence* DesiredArmsIdle = C.FullBodyIdleAnim.Get();
						if (bArmedNow)
						{
							if (Weapon && !Weapon->Anim1P_GuardIdle.IsNull())
							{
								if (!C.Cached1PGuardIdleAnim && !C.bLoggedMissing1PGuardIdle)
								{
									C.Cached1PGuardIdleAnim = Weapon->Anim1P_GuardIdle.LoadSynchronous();
									if (!C.Cached1PGuardIdleAnim)
									{
										C.bLoggedMissing1PGuardIdle = true;
										UE_LOG(LogAshenCombat, Error, TEXT("AAshenCharacter::UpdateFirstPersonBodyState: Failed to load Anim1P_GuardIdle (%s) (no silent fallback to 3P combat idle)."),
											*Weapon->Anim1P_GuardIdle.ToString());
									}
								}
								DesiredArmsIdle = C.Cached1PGuardIdleAnim ? C.Cached1PGuardIdleAnim.Get() : C.FullBodyIdleAnim.Get();
							}
							else if (!C.bLoggedMissing1PGuardIdle)
							{
								C.bLoggedMissing1PGuardIdle = true;
								UE_LOG(LogAshenCombat, Error, TEXT("AAshenCharacter::UpdateFirstPersonBodyState: Armed weapon '%s' has unset Anim1P_GuardIdle (no silent fallback to 3P combat idle)."),
									*GetNameSafe(Weapon));
							}
						}
						ArmsAnim->SetLocomotionState(DesiredArmsIdle, DesiredArmsIdle, 0.f, 1.0f);
						ArmsAnim->SetHandPoses(LeftPose, RightPose, 1.0f);
						ArmsAnim->SetWeaponClearanceConfig(0.f, bArmedNow);
						ArmsAnim->SetKeepIdleUpperBodyOnMove(false);
					}
				}

				// Look-down eye blend (local 1P only): the fixed capsule camera floats above and behind the crouched combat
				// stance, so looking down showed the inside of the collar. Blend toward the animated eye point as pitch drops.
				if (C.FirstPersonCamera)
				{
					FVector CamTargetCm = C.FirstPersonCameraBaseCm;
					if (bLocal1PViewer && BodyMesh->GetBoneIndex(TEXT("head")) != INDEX_NONE)
					{
						const FRotator CtrlRot = C.GetControlRotation();
						const float DownDeg = -FRotator::NormalizeAxis(CtrlRot.Pitch);
						const float EyeAlpha = FMath::SmoothStep(C.LookDownStartPitchDeg, C.LookDownFullPitchDeg, DownDeg);
						if (EyeAlpha > 0.f)
						{
							const FVector EyeW = BodyMesh->GetBoneLocation(TEXT("head"), EBoneSpaces::WorldSpace)
								+ FRotator(0.f, CtrlRot.Yaw, 0.f).RotateVector(C.LookDownEyeOffsetCm);
							const FVector EyeCm = C.GetCapsuleComponent()->GetComponentTransform().InverseTransformPosition(EyeW);
							CamTargetCm = FMath::Lerp(C.FirstPersonCameraBaseCm, EyeCm, EyeAlpha);
						}
					}
					C.SmoothedFirstPersonCameraCm = bForceImmediate ? CamTargetCm : FMath::VInterpTo(C.SmoothedFirstPersonCameraCm, CamTargetCm, DeltaTime, 12.f);
					C.FirstPersonCamera->SetRelativeLocation(C.SmoothedFirstPersonCameraCm);
				}

				if (bForceImmediate && C.Arms1PRigPivot)
				{
					const float HeightOverrideCm = C.bHas1PGuardHeightOverride ? C.Override1PGuardHeightCm : 0.f;
					C.Arms1PRigPivot->SetRelativeLocationAndRotation(FVector(0.f, 0.f, HeightOverrideCm), FRotator::ZeroRotator);
				}
			}
			C.PrevActorYawForTurn = CurActorYaw;
		}
	}
}
