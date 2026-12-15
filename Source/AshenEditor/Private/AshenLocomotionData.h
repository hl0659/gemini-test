// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * The one C++ reader of Config/Animation/<CreatureId>_Locomotion.json (measured by tools/measure_locomotion.py).
 * Used by the anim builder (blend-space samples + bounded play-rate table) and the AI builder (rally multiplier).
 */
namespace AshenLocomotion
{
	struct FBlendSampleSpec
	{
		FString Clip;
		float DirDeg;
		float Speed;
	};

	/** Optional turn_in_place block: when the target is ThresholdDeg+ off facing at idle/prowl speed, play a root-motion turn. */
	struct FTurnInPlaceSpec
	{
		bool bPresent = false;
		float ThresholdDeg = 0.f;
		float Use180AboveDeg = 0.f;
		float MaxSpeedFracOfProwl = 0.f;
		float CooldownSec = 0.f;
		float BlendInSec = 0.f;
		float BlendOutSec = 0.f;
		FString MontageDir;
		/** Clip package paths (clip_dir/<name>), order: left_90, right_90, left_180, right_180. */
		FString Clips[4];
	};

	struct FLocomotionData
	{
		TArray<FBlendSampleSpec> Specs;
		TArray<float> TopSpeedByHeading; // 8 entries at -180, -135, ..., +135 deg
		float MaxSpeed = 0.f;
		float MaxPlayRate = 1.f;
		/** ai_speed_reference.rally_move_speed_multiplier; 0 when the creature's data has none (it does not rally). */
		float RallyMoveSpeedMultiplier = 0.f;
		/** ai_speed_reference.prowl / .chase clip speed_cm_s: the AI WalkSpeed / ChaseSpeed at play rate 1.0 (0 = no reference). */
		float ProwlSpeed = 0.f;
		float ChaseSpeed = 0.f;
		FTurnInPlaceSpec TurnInPlace;
	};

	/**
	 * Loads and validates <CreatureId>_Locomotion.json. Fails closed (logs an Error, returns false) on a missing or
	 * unparsable file, missing clip_dir/clips/samples/max_play_rate, max_play_rate outside [1, MaxAllowedLocoPlayRate],
	 * a sample whose clip has no speed_cm_s, a sample off the 45 deg ring, a heading with no moving sample, an
	 * ai_speed_reference whose prowl/chase clip has no positive speed, or a malformed turn_in_place block.
	 */
	bool LoadLocomotionData(const FString& CreatureId, FLocomotionData& Out);

	/** Montage package path built for turn clip i (A_<Name> -> <montage_dir>/AM_<Name>); both builders use this one name. */
	FString TurnMontagePackage(const FTurnInPlaceSpec& Spec, int32 ClipIndex);
}
