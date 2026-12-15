// Copyright Ashen Spire. All Rights Reserved.

#include "AshenAudioSubsystem.h"
#include "AshenCombatModule.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundConcurrency.h"
#include "Sound/SoundMix.h"
#include "WeaponDataAsset.h"

const TCHAR* UAshenAudioSubsystem::DefaultAudioConfigPath = TEXT("/Game/Data/Audio/DA_CombatAudioConfig.DA_CombatAudioConfig");

void UAshenAudioSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	LoadAndCacheConfig();
}

void UAshenAudioSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (!bConfigLoaded)
	{
		LoadAndCacheConfig();
	}
	if (CachedDefaultMix && !bSoundMixPushed && !IsRunningCommandlet())
	{
		UGameplayStatics::PushSoundMixModifier(&InWorld, CachedDefaultMix);
		bSoundMixPushed = true;
	}
}

void UAshenAudioSubsystem::Deinitialize()
{
	if (bSoundMixPushed && CachedDefaultMix && GetWorld() && !IsRunningCommandlet())
	{
		UGameplayStatics::PopSoundMixModifier(GetWorld(), CachedDefaultMix);
	}
	bSoundMixPushed = false;
	bConfigLoaded = false;
	CachedDefaultEventSounds.Empty();
	CachedSoftSounds.Empty();
	LastEventPlayTimeSec.Empty();
	LastGroupPlayTimeSec.Empty();
	FalloffAttenuations.Empty();
	VoiceConcurrency = nullptr;
	TelemetryEvents.Empty();
	bRecordTelemetry = false;
	AudioConfig = nullptr;
	CachedDefaultMix = nullptr;
	CachedAttenuation3D = nullptr;
	CachedSwingConcurrency = nullptr;
	CachedImpactConcurrency = nullptr;
	Super::Deinitialize();
}

void UAshenAudioSubsystem::LoadAndCacheConfig()
{
	bConfigLoaded = true;
	AudioConfig = LoadObject<UAshenCombatAudioConfig>(nullptr, DefaultAudioConfigPath);
	if (!AudioConfig)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("UAshenAudioSubsystem: Missing required CombatAudioConfig at '%s'."), DefaultAudioConfigPath);
		return;
	}

	if (!AudioConfig->DefaultSoundMix.IsNull())
	{
		CachedDefaultMix = AudioConfig->DefaultSoundMix.LoadSynchronous();
		if (!CachedDefaultMix)
		{
			UE_LOG(LogAshenCombat, Error, TEXT("UAshenAudioSubsystem: Failed to load DefaultSoundMix '%s'."), *AudioConfig->DefaultSoundMix.ToString());
		}
	}
	if (!AudioConfig->CombatAttenuation3D.IsNull())
	{
		CachedAttenuation3D = AudioConfig->CombatAttenuation3D.LoadSynchronous();
		if (!CachedAttenuation3D)
		{
			UE_LOG(LogAshenCombat, Error, TEXT("UAshenAudioSubsystem: Failed to load CombatAttenuation3D '%s'."), *AudioConfig->CombatAttenuation3D.ToString());
		}
	}
	if (!AudioConfig->SwingConcurrency.IsNull())
	{
		CachedSwingConcurrency = AudioConfig->SwingConcurrency.LoadSynchronous();
		if (!CachedSwingConcurrency)
		{
			UE_LOG(LogAshenCombat, Error, TEXT("UAshenAudioSubsystem: Failed to load SwingConcurrency '%s'."), *AudioConfig->SwingConcurrency.ToString());
		}
	}
	if (!AudioConfig->ImpactConcurrency.IsNull())
	{
		CachedImpactConcurrency = AudioConfig->ImpactConcurrency.LoadSynchronous();
		if (!CachedImpactConcurrency)
		{
			UE_LOG(LogAshenCombat, Error, TEXT("UAshenAudioSubsystem: Failed to load ImpactConcurrency '%s'."), *AudioConfig->ImpactConcurrency.ToString());
		}
	}

	for (const TPair<EAshenCombatSoundEvent, TSoftObjectPtr<USoundBase>>& Pair : AudioConfig->DefaultEventSounds)
	{
		if (USoundBase* Loaded = CacheSoftSound(Pair.Value, TEXT("DA_CombatAudioConfig")))
		{
			CachedDefaultEventSounds.Add(Pair.Key, Loaded);
		}
	}
}

USoundBase* UAshenAudioSubsystem::CacheSoftSound(const TSoftObjectPtr<USoundBase>& SoundPtr, const TCHAR* ContextLabel)
{
	if (SoundPtr.IsNull())
	{
		return nullptr;
	}
	const FSoftObjectPath Key = SoundPtr.ToSoftObjectPath();
	if (const TObjectPtr<USoundBase>* Existing = CachedSoftSounds.Find(Key))
	{
		return Existing->Get();
	}
	USoundBase* Loaded = SoundPtr.LoadSynchronous();
	if (!Loaded)
	{
		UE_LOG(LogAshenCombat, Error, TEXT("UAshenAudioSubsystem: Failed to preload sound '%s' (%s)."), *Key.ToString(), ContextLabel);
		return nullptr;
	}
	CachedSoftSounds.Add(Key, Loaded);
	return Loaded;
}

void UAshenAudioSubsystem::PreloadWeaponAudio(const UWeaponDataAsset* Weapon)
{
	if (!Weapon)
	{
		return;
	}
	const FString Label = GetNameSafe(Weapon);
	CacheSoftSound(Weapon->SFX_SwingLight, *Label);
	CacheSoftSound(Weapon->SFX_SwingHeavy, *Label);
	CacheSoftSound(Weapon->SFX_HitFlesh, *Label);
	CacheSoftSound(Weapon->SFX_HitArmor, *Label);
	CacheSoftSound(Weapon->SFX_ParryRing, *Label);
	CacheSoftSound(Weapon->SFX_BlockThud, *Label);
	CacheSoftSound(Weapon->SFX_Push, *Label);
	CacheSoftSound(Weapon->SFX_PostureBreak, *Label);
	CacheSoftSound(Weapon->SFX_WeaponInspect, *Label);
	CacheSoftSound(Weapon->SFX_IdleFidget, *Label);
}

const TSoftObjectPtr<USoundBase>* UAshenAudioSubsystem::FindWeaponOverride(const UWeaponDataAsset* Weapon, EAshenCombatSoundEvent Event) const
{
	if (!Weapon)
	{
		return nullptr;
	}
	switch (Event)
	{
	case EAshenCombatSoundEvent::SwingLight:    return &Weapon->SFX_SwingLight;
	case EAshenCombatSoundEvent::SwingHeavy:    return &Weapon->SFX_SwingHeavy;
	case EAshenCombatSoundEvent::HitFlesh:      return &Weapon->SFX_HitFlesh;
	case EAshenCombatSoundEvent::HitArmor:      return &Weapon->SFX_HitArmor;
	case EAshenCombatSoundEvent::ParryRing:     return &Weapon->SFX_ParryRing;
	case EAshenCombatSoundEvent::BlockThud:     return &Weapon->SFX_BlockThud;
	case EAshenCombatSoundEvent::GuardPush:     return &Weapon->SFX_Push;
	case EAshenCombatSoundEvent::PostureBreak:  return &Weapon->SFX_PostureBreak;
	case EAshenCombatSoundEvent::WeaponInspect: return &Weapon->SFX_WeaponInspect;
	case EAshenCombatSoundEvent::IdleFidget:    return &Weapon->SFX_IdleFidget;
	default:                                    return nullptr;
	}
}

USoundBase* UAshenAudioSubsystem::ResolveSound(const UWeaponDataAsset* Weapon, EAshenCombatSoundEvent Event) const
{
	if (const TSoftObjectPtr<USoundBase>* WeaponSlot = FindWeaponOverride(Weapon, Event))
	{
		if (!WeaponSlot->IsNull())
		{
			const FSoftObjectPath Key = WeaponSlot->ToSoftObjectPath();
			if (const TObjectPtr<USoundBase>* Found = CachedSoftSounds.Find(Key))
			{
				if (Found->Get())
				{
					return Found->Get();
				}
			}
			// Fallback to Get() if already loaded in memory without triggering disk LoadSynchronous during combat tick.
			if (USoundBase* AlreadyLoaded = WeaponSlot->Get())
			{
				return AlreadyLoaded;
			}
			UE_LOG(LogAshenCombat, Error, TEXT("UAshenAudioSubsystem::ResolveSound: Weapon sound '%s' was not preloaded (call PreloadWeaponAudio on equip)."), *Key.ToString());
		}
	}

	if (const TObjectPtr<USoundBase>* DefaultFound = CachedDefaultEventSounds.Find(Event))
	{
		if (DefaultFound->Get())
		{
			return DefaultFound->Get();
		}
	}

	const UEnum* EventEnum = StaticEnum<EAshenCombatSoundEvent>();
	const FString EventName = EventEnum ? EventEnum->GetNameStringByValue(static_cast<int64>(Event)) : FString::FromInt(static_cast<int32>(Event));
	UE_LOG(LogAshenCombat, Error, TEXT("UAshenAudioSubsystem::ResolveSound: No valid sound resolved for event '%s' (Weapon=%s)."), *EventName, *GetNameSafe(Weapon));
	return nullptr;
}

float UAshenAudioSubsystem::GetEventMinCooldownSeconds(EAshenCombatSoundEvent Event)
{
	switch (Event)
	{
	case EAshenCombatSoundEvent::PropShatter:   return 0.09f; // Prevents simultaneous multi-crate Fireball shatter blowouts!
	case EAshenCombatSoundEvent::HitWood:       return 0.04f;
	case EAshenCombatSoundEvent::HitFlesh:
	case EAshenCombatSoundEvent::HitFleshHeavy:
	case EAshenCombatSoundEvent::HitArmor:      return 0.0f;  // Allow 4+ simultaneous cleave hits (bounded by SConc_CombatImpact MaxCount=6)!
	default:                                    return 0.0f;
	}
}

bool UAshenAudioSubsystem::ShouldThrottleEvent(EAshenCombatSoundEvent Event)
{
	const float Cooldown = GetEventMinCooldownSeconds(Event);
	if (Cooldown <= 0.f)
	{
		return false;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	const double Now = World->GetTimeSeconds();
	if (const double* LastTime = LastEventPlayTimeSec.Find(Event))
	{
		if ((Now - *LastTime) < static_cast<double>(Cooldown))
		{
			return true;
		}
	}
	LastEventPlayTimeSec.Add(Event, Now);
	return false;
}

float UAshenAudioSubsystem::ComputeSeededPitch(float PitchMin, float PitchMax, int32 RandomSeed)
{
	const float Lo = FMath::Min(PitchMin, PitchMax);
	const float Hi = FMath::Max(PitchMin, PitchMax);
	if (RandomSeed != 0)
	{
		FRandomStream Stream(RandomSeed);
		return Stream.FRandRange(Lo, Hi);
	}
	return FMath::FRandRange(Lo, Hi);
}

void UAshenAudioSubsystem::RecordTelemetryEvent(
	EAshenCombatSoundEvent Event,
	const USoundBase* Sound,
	const FVector& Location,
	float Volume,
	float Pitch,
	bool bThrottled,
	bool bPlayed,
	const TCHAR* DirectLabel)
{
	if (!bRecordTelemetry)
	{
		return;
	}
	FAshenAudioTelemetryEvent Ev;
	Ev.TimeSec = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	Ev.Event = Event;
	if (DirectLabel && DirectLabel[0] != TEXT('\0'))
	{
		Ev.EventName = DirectLabel;
	}
	else if (const UEnum* EventEnum = StaticEnum<EAshenCombatSoundEvent>())
	{
		Ev.EventName = EventEnum->GetNameStringByValue(static_cast<int64>(Event));
	}
	else
	{
		Ev.EventName = FString::FromInt(static_cast<int32>(Event));
	}
	Ev.SoundAssetPath = Sound ? Sound->GetPathName() : TEXT("");
	Ev.Location = Location;
	Ev.Volume = Volume;
	Ev.Pitch = Pitch;
	Ev.bThrottled = bThrottled;
	Ev.bPlayed = bPlayed;
	TelemetryEvents.Add(MoveTemp(Ev));
}

bool UAshenAudioSubsystem::PlayAttachedCombatSound(
	const UWeaponDataAsset* Weapon,
	EAshenCombatSoundEvent Event,
	USceneComponent* AttachComp,
	float Volume,
	float PitchMin,
	float PitchMax,
	int32 RandomSeed,
	bool bUseSwingConcurrency)
{
	UWorld* World = GetWorld();
	if (!World || IsRunningCommandlet())
	{
		return false;
	}
	const FVector Loc = AttachComp ? AttachComp->GetComponentLocation() : FVector::ZeroVector;
	if (ShouldThrottleEvent(Event))
	{
		RecordTelemetryEvent(Event, ResolveSound(Weapon, Event), Loc, Volume, 1.f, true, false);
		return false;
	}
	USoundBase* Sound = ResolveSound(Weapon, Event);
	if (!Sound)
	{
		RecordTelemetryEvent(Event, nullptr, Loc, Volume, 1.f, false, false);
		return false;
	}
	const float Pitch = ComputeSeededPitch(PitchMin, PitchMax, RandomSeed);
	USoundConcurrency* Concurrency = bUseSwingConcurrency ? CachedSwingConcurrency.Get() : CachedImpactConcurrency.Get();

	if (AttachComp)
	{
		UGameplayStatics::SpawnSoundAttached(
			Sound,
			AttachComp,
			NAME_None,
			FVector::ZeroVector,
			EAttachLocation::KeepRelativeOffset,
			true,
			Volume,
			Pitch,
			0.f,
			CachedAttenuation3D.Get(),
			Concurrency,
			true);
		RecordTelemetryEvent(Event, Sound, Loc, Volume, Pitch, false, true);
		return true;
	}
	return PlayCombatSoundAtLocation(Weapon, Event, FVector::ZeroVector, Volume, PitchMin, PitchMax, RandomSeed, bUseSwingConcurrency);
}

bool UAshenAudioSubsystem::PlayCombatSoundAtLocation(
	const UWeaponDataAsset* Weapon,
	EAshenCombatSoundEvent Event,
	const FVector& WorldLocation,
	float Volume,
	float PitchMin,
	float PitchMax,
	int32 RandomSeed,
	bool bUseSwingConcurrency)
{
	UWorld* World = GetWorld();
	if (!World || IsRunningCommandlet())
	{
		return false;
	}
	if (ShouldThrottleEvent(Event))
	{
		RecordTelemetryEvent(Event, ResolveSound(Weapon, Event), WorldLocation, Volume, 1.f, true, false);
		return false;
	}
	USoundBase* Sound = ResolveSound(Weapon, Event);
	if (!Sound)
	{
		RecordTelemetryEvent(Event, nullptr, WorldLocation, Volume, 1.f, false, false);
		return false;
	}
	const float Pitch = ComputeSeededPitch(PitchMin, PitchMax, RandomSeed);
	USoundConcurrency* Concurrency = bUseSwingConcurrency ? CachedSwingConcurrency.Get() : CachedImpactConcurrency.Get();

	UGameplayStatics::PlaySoundAtLocation(
		World,
		Sound,
		WorldLocation,
		Volume,
		Pitch,
		0.f,
		CachedAttenuation3D.Get(),
		Concurrency);
	RecordTelemetryEvent(Event, Sound, WorldLocation, Volume, Pitch, false, true);
	return true;
}

bool UAshenAudioSubsystem::PlaySpatialSoundDirect(
	USoundBase* Sound,
	const FVector& WorldLocation,
	float Volume,
	float PitchMin,
	float PitchMax,
	int32 RandomSeed,
	bool bUseImpactConcurrency)
{
	UWorld* World = GetWorld();
	if (!World || !Sound || IsRunningCommandlet())
	{
		return false;
	}
	const float Pitch = ComputeSeededPitch(PitchMin, PitchMax, RandomSeed);
	UGameplayStatics::PlaySoundAtLocation(
		World,
		Sound,
		WorldLocation,
		Volume,
		Pitch,
		0.f,
		CachedAttenuation3D.Get(),
		bUseImpactConcurrency ? CachedImpactConcurrency.Get() : nullptr);
	RecordTelemetryEvent(EAshenCombatSoundEvent::IdleFidget, Sound, WorldLocation, Volume, Pitch, false, true, TEXT("DirectSpatial"));
	return true;
}

bool UAshenAudioSubsystem::PlayLabeledSound(
	USoundBase* Sound,
	const FVector& WorldLocation,
	const TCHAR* Label,
	float Volume,
	float PitchMin,
	float PitchMax,
	int32 RandomSeed,
	AActor* VoiceOwner,
	float FalloffCmOverride)
{
	UWorld* World = GetWorld();
	if (!World || !Sound || IsRunningCommandlet())
	{
		return false;
	}
	USoundConcurrency* Concurrency = nullptr;
	if (VoiceOwner)
	{
		if (!VoiceConcurrency)
		{
			// Outer = transient package, not this subsystem: active sounds keep their concurrency alive on the audio device, and a
			// world-outered object would then keep the whole world alive after it ends (leaked test worlds).
			VoiceConcurrency = NewObject<USoundConcurrency>(GetTransientPackage(), NAME_None, RF_Transient);
			VoiceConcurrency->Concurrency.MaxCount = 1;
			VoiceConcurrency->Concurrency.bLimitToOwner = true;
			VoiceConcurrency->Concurrency.ResolutionRule = EMaxConcurrentResolutionRule::StopOldest;
		}
		Concurrency = VoiceConcurrency.Get();
	}
	const float Pitch = ComputeSeededPitch(PitchMin, PitchMax, RandomSeed);
	USoundAttenuation* Attenuation = FalloffCmOverride > 0.f ? GetAttenuationWithFalloff(FalloffCmOverride) : CachedAttenuation3D.Get();
	UGameplayStatics::PlaySoundAtLocation(World, Sound, WorldLocation, FRotator::ZeroRotator, Volume, Pitch, 0.f,
		Attenuation, Concurrency, VoiceOwner);
	RecordTelemetryEvent(EAshenCombatSoundEvent::IdleFidget, Sound, WorldLocation, Volume, Pitch, false, true, Label ? Label : TEXT("DirectSpatial"));
	return true;
}

USoundAttenuation* UAshenAudioSubsystem::GetAttenuationWithFalloff(float FalloffCm)
{
	if (!CachedAttenuation3D || FalloffCm <= 0.f)
	{
		return CachedAttenuation3D.Get();
	}
	const int32 Key = FMath::RoundToInt(FalloffCm);
	if (TObjectPtr<USoundAttenuation>* Found = FalloffAttenuations.Find(Key))
	{
		return Found->Get();
	}
	// Outer = transient package (same reason as VoiceConcurrency: active sounds must not keep the world alive).
	USoundAttenuation* Atten = NewObject<USoundAttenuation>(GetTransientPackage(), NAME_None, RF_Transient);
	Atten->Attenuation = CachedAttenuation3D->Attenuation;
	Atten->Attenuation.FalloffDistance = static_cast<float>(Key);
	FalloffAttenuations.Add(Key, Atten);
	return Atten;
}

bool UAshenAudioSubsystem::IsGroupSlotFree(FName Group, float MinGapSec) const
{
	const UWorld* World = GetWorld();
	const double Now = World ? World->GetTimeSeconds() : 0.0;
	const double* Last = LastGroupPlayTimeSec.Find(Group);
	return !Last || Now - *Last >= static_cast<double>(MinGapSec);
}

bool UAshenAudioSubsystem::TryClaimGroupSlot(FName Group, float MinGapSec)
{
	if (!IsGroupSlotFree(Group, MinGapSec))
	{
		return false;
	}
	const UWorld* World = GetWorld();
	LastGroupPlayTimeSec.Add(Group, World ? World->GetTimeSeconds() : 0.0);
	return true;
}

int32 UAshenAudioSubsystem::PickNoRepeat(int32 Num, int32 LastIndex, FRandomStream& Stream)
{
	if (Num <= 0)
	{
		return INDEX_NONE;
	}
	if (Num == 1)
	{
		return 0;
	}
	if (LastIndex < 0 || LastIndex >= Num)
	{
		return Stream.RandRange(0, Num - 1);
	}
	// Pick among the Num-1 others, then skip over LastIndex: uniform and never the same twice in a row.
	const int32 R = Stream.RandRange(0, Num - 2);
	return R >= LastIndex ? R + 1 : R;
}

bool UAshenAudioSubsystem::PlayImpactCue(const UWeaponDataAsset* Weapon, const FAshenImpactCue& Cue)
{
	const float Vol = FMath::Clamp(0.92f * Cue.IntensityScale, 0.25f, 1.35f);
	const float PitchLo = Cue.bIsHeavy ? 0.90f : 0.94f;
	const float PitchHi = Cue.bIsHeavy ? 1.03f : 1.08f;
	return PlayCombatSoundAtLocation(Weapon, Cue.SoundEvent, Cue.Location, Vol, PitchLo, PitchHi, Cue.RandomSeed, false);
}

EAshenCombatSoundEvent UAshenAudioSubsystem::ResolveSurfaceImpactEvent(const FHitResult& Hit, bool bPreferArmor)
{
	if (const UPhysicalMaterial* PhysMat = Hit.PhysMaterial.Get())
	{
		switch (PhysMat->SurfaceType)
		{
		case SurfaceType1: return EAshenCombatSoundEvent::HitFlesh;
		case SurfaceType2: return EAshenCombatSoundEvent::HitArmor;
		case SurfaceType3: return EAshenCombatSoundEvent::HitWood;
		case SurfaceType4: return EAshenCombatSoundEvent::HitStone;
		default: break;
		}
	}
	return bPreferArmor ? EAshenCombatSoundEvent::HitArmor : EAshenCombatSoundEvent::HitFlesh;
}
