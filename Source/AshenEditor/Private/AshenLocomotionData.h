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

	struct FLocomotionData
	{
		TArray<FBlendSampleSpec> Specs;
		TArray<float> TopSpeedByHeading; // 8 entries at -180, -135, ..., +135 deg
		float MaxSpeed = 0.f;
		float MaxPlayRate = 1.f;
		/** ai_speed_reference.rally_move_speed_multiplier; 0 when the creature's data has none (it does not rally). */
		float RallyMoveSpeedMultiplier = 0.f;
	};

	/**
	 * Loads and validates <CreatureId>_Locomotion.json. Fails closed (logs an Error, returns false) on a missing or
	 * unparsable file, missing clip_dir/clips/samples/max_play_rate, max_play_rate outside [1, MaxAllowedLocoPlayRate],
	 * a sample whose clip has no speed_cm_s, a sample off the 45 deg ring, or a heading with no moving sample.
	 */
	bool LoadLocomotionData(const FString& CreatureId, FLocomotionData& Out);
}
