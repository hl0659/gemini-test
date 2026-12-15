// Copyright Ashen Spire. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AshenCombatAudioConfig.h"
#include "Subsystems/WorldSubsystem.h"
#include "AshenAudioSubsystem.generated.h"

class AActor;
class USceneComponent;
class USoundAttenuation;
class USoundBase;
class USoundConcurrency;
class USoundMix;
class UWeaponDataAsset;

/** Lightweight telemetry record emitted when Harness v2 audio recording is enabled. */
struct ASHENCOMBAT_API FAshenAudioTelemetryEvent
{
	double TimeSec = 0.0;
	EAshenCombatSoundEvent Event = EAshenCombatSoundEvent::HitFlesh;
	FString EventName;
	FString SoundAssetPath;
	FVector Location = FVector::ZeroVector;
	float Volume = 1.f;
	float Pitch = 1.f;
	bool bThrottled = false;
	bool bPlayed = false;
};

/**
 * World-scoped combat audio router.
 * - Preloads DA_CombatAudioConfig + weapon sound overrides on init/equip (zero runtime LoadSynchronous during combat).
 * - Applies SoundMix, CombatAttenuation3D (NonSpatializedRadiusStart for unified 1P/3P swing playback), and per-owner/global Concurrency.
 * - Fails loudly (UE_LOG Error) on missing assets (AGENTS.md Honesty rule 6 — never silently drops broken audio).
 */
UCLASS()
class ASHENCOMBAT_API UAshenAudioSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static const TCHAR* DefaultAudioConfigPath;

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/** Preloads a weapon's SFX_* soft references into the strong cache (call on BeginPlay / weapon equip). */
	void PreloadWeaponAudio(const UWeaponDataAsset* Weapon);

	/** Plays a combat sound attached to AttachComp (weapon or owner root) using unified 1P/3P attenuation + swing concurrency. */
	bool PlayAttachedCombatSound(
		const UWeaponDataAsset* Weapon,
		EAshenCombatSoundEvent Event,
		USceneComponent* AttachComp,
		float Volume = 1.0f,
		float PitchMin = 0.94f,
		float PitchMax = 1.06f,
		int32 RandomSeed = 0,
		bool bUseSwingConcurrency = true);

	/** Plays a spatialized combat sound at WorldLocation with attenuation + concurrency. */
	bool PlayCombatSoundAtLocation(
		const UWeaponDataAsset* Weapon,
		EAshenCombatSoundEvent Event,
		const FVector& WorldLocation,
		float Volume = 1.0f,
		float PitchMin = 0.94f,
		float PitchMax = 1.06f,
		int32 RandomSeed = 0,
		bool bUseSwingConcurrency = false);

	/** Plays a preloaded spatial SoundBase at WorldLocation routed through CombatAttenuation3D (optionally sharing ImpactConcurrency). */
	bool PlaySpatialSoundDirect(
		USoundBase* Sound,
		const FVector& WorldLocation,
		float Volume = 1.0f,
		float PitchMin = 0.94f,
		float PitchMax = 1.06f,
		int32 RandomSeed = 0,
		bool bUseImpactConcurrency = false);

	/**
	 * Plays a preloaded SoundBase at WorldLocation through CombatAttenuation3D and records it in telemetry under Label
	 * (e.g. "Creature.Vocal.Hurt", "Creature.Step", "Player.Step"). With VoiceOwner set, the sound uses the per-owner voice
	 * concurrency (one voice per creature, newest wins), so a windup hiss is cut by the attack bark instead of stacking.
	 */
	bool PlayLabeledSound(
		USoundBase* Sound,
		const FVector& WorldLocation,
		const TCHAR* Label,
		float Volume = 1.0f,
		float PitchMin = 0.96f,
		float PitchMax = 1.04f,
		int32 RandomSeed = 0,
		AActor* VoiceOwner = nullptr,
		float FalloffCmOverride = 0.f);

	/** CombatAttenuation3D copy with FalloffDistance = FalloffCm (cached per value, transient). Null without a base attenuation. */
	USoundAttenuation* GetAttenuationWithFalloff(float FalloffCm);

	/**
	 * World-wide limiter for a sound group shared by many creatures (pack chatter, pack hurt vocals): returns true and claims
	 * the slot when at least MinGapSec passed since the group last played, else false. Keeps an 8-goblin pack from a choir.
	 */
	bool TryClaimGroupSlot(FName Group, float MinGapSec);

	/** Same test as TryClaimGroupSlot without claiming (server-side pre-check before a multicast that claims on play). */
	bool IsGroupSlotFree(FName Group, float MinGapSec) const;

	/** Random index in [0, Num) that never equals LastIndex when Num > 1 (no immediate repeat). Returns INDEX_NONE for Num <= 0. */
	static int32 PickNoRepeat(int32 Num, int32 LastIndex, FRandomStream& Stream);

	/** Plays a replicable impact cue (ready for NetMulticast callers). */
	bool PlayImpactCue(const UWeaponDataAsset* Weapon, const FAshenImpactCue& Cue);

	/** Resolves sound event from hit physical material when available, falling back cleanly to armor/flesh. */
	static EAshenCombatSoundEvent ResolveSurfaceImpactEvent(const FHitResult& Hit, bool bPreferArmor);

	/** Deterministic pitch helper using RandomSeed when > 0, else runtime FMath::FRandRange. */
	static float ComputeSeededPitch(float PitchMin, float PitchMax, int32 RandomSeed);

	/** Per-event minimum retrigger cooldown (seconds) preventing simultaneous multi-prop/cleave audio blowouts. */
	static float GetEventMinCooldownSeconds(EAshenCombatSoundEvent Event);

	const UAshenCombatAudioConfig* GetAudioConfig() const { return AudioConfig; }
	USoundBase* ResolveSound(const UWeaponDataAsset* Weapon, EAshenCombatSoundEvent Event) const;

	// --- Optional Harness Telemetry Recording (zero cost when disabled) ---
	void SetTelemetryRecordingEnabled(bool bEnable) { bRecordTelemetry = bEnable; }
	bool IsTelemetryRecordingEnabled() const { return bRecordTelemetry; }
	void ResetTelemetryLog() { TelemetryEvents.Reset(); }
	const TArray<FAshenAudioTelemetryEvent>& GetTelemetryLog() const { return TelemetryEvents; }

private:
	void RecordTelemetryEvent(EAshenCombatSoundEvent Event, const USoundBase* Sound, const FVector& Location, float Volume, float Pitch, bool bThrottled, bool bPlayed, const TCHAR* DirectLabel = nullptr);
	void LoadAndCacheConfig();
	bool ShouldThrottleEvent(EAshenCombatSoundEvent Event);
	USoundBase* CacheSoftSound(const TSoftObjectPtr<USoundBase>& SoundPtr, const TCHAR* ContextLabel);
	const TSoftObjectPtr<USoundBase>* FindWeaponOverride(const UWeaponDataAsset* Weapon, EAshenCombatSoundEvent Event) const;

	UPROPERTY(Transient)
	TObjectPtr<UAshenCombatAudioConfig> AudioConfig = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundMix> CachedDefaultMix = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> CachedAttenuation3D = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundConcurrency> CachedSwingConcurrency = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundConcurrency> CachedImpactConcurrency = nullptr;

	UPROPERTY(Transient)
	TMap<EAshenCombatSoundEvent, TObjectPtr<USoundBase>> CachedDefaultEventSounds;

	UPROPERTY(Transient)
	TMap<FSoftObjectPath, TObjectPtr<USoundBase>> CachedSoftSounds;

	/** Transient per-owner voice concurrency (MaxCount 1, limit to owner, stop oldest) for PlayLabeledSound VoiceOwner calls. */
	UPROPERTY(Transient)
	TObjectPtr<USoundConcurrency> VoiceConcurrency = nullptr;

	TMap<FName, double> LastGroupPlayTimeSec;

	UPROPERTY(Transient)
	TMap<int32, TObjectPtr<USoundAttenuation>> FalloffAttenuations;

	TMap<EAshenCombatSoundEvent, double> LastEventPlayTimeSec;
	TArray<FAshenAudioTelemetryEvent> TelemetryEvents;

	bool bConfigLoaded = false;
	bool bSoundMixPushed = false;
	bool bRecordTelemetry = false;
};
