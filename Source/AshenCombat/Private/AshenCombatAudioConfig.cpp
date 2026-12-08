// Copyright Ashen Spire. All Rights Reserved.

#include "AshenCombatAudioConfig.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundConcurrency.h"
#include "Sound/SoundMix.h"

FPrimaryAssetId UAshenCombatAudioConfig::GetPrimaryAssetId() const
{
	return FPrimaryAssetId(TEXT("CombatAudioConfig"), GetFName());
}

bool UAshenCombatAudioConfig::ValidateAssetReferences(TArray<FString>& OutErrors) const
{
	bool bAllOk = true;
	auto CheckRef = [&](const TCHAR* FieldName, const FSoftObjectPath& Path, UObject* Loaded)
	{
		if (Path.IsNull())
		{
			OutErrors.Add(FString::Printf(TEXT("DA_CombatAudioConfig.%s is unset"), FieldName));
			bAllOk = false;
		}
		else if (!Loaded)
		{
			OutErrors.Add(FString::Printf(TEXT("DA_CombatAudioConfig.%s failed to load: %s"), FieldName, *Path.ToString()));
			bAllOk = false;
		}
	};

	CheckRef(TEXT("DefaultSoundMix"), DefaultSoundMix.ToSoftObjectPath(), DefaultSoundMix.LoadSynchronous());
	CheckRef(TEXT("MasterSoundClass"), MasterSoundClass.ToSoftObjectPath(), MasterSoundClass.LoadSynchronous());
	CheckRef(TEXT("CombatSoundClass"), CombatSoundClass.ToSoftObjectPath(), CombatSoundClass.LoadSynchronous());
	CheckRef(TEXT("FoleySoundClass"), FoleySoundClass.ToSoftObjectPath(), FoleySoundClass.LoadSynchronous());
	CheckRef(TEXT("AmbienceSoundClass"), AmbienceSoundClass.ToSoftObjectPath(), AmbienceSoundClass.LoadSynchronous());
	CheckRef(TEXT("UISoundClass"), UISoundClass.ToSoftObjectPath(), UISoundClass.LoadSynchronous());
	CheckRef(TEXT("CombatAttenuation3D"), CombatAttenuation3D.ToSoftObjectPath(), CombatAttenuation3D.LoadSynchronous());
	CheckRef(TEXT("SwingConcurrency"), SwingConcurrency.ToSoftObjectPath(), SwingConcurrency.LoadSynchronous());
	CheckRef(TEXT("ImpactConcurrency"), ImpactConcurrency.ToSoftObjectPath(), ImpactConcurrency.LoadSynchronous());

	const UEnum* EventEnum = StaticEnum<EAshenCombatSoundEvent>();
	for (const TPair<EAshenCombatSoundEvent, TSoftObjectPtr<USoundBase>>& Pair : DefaultEventSounds)
	{
		const FString Label = EventEnum ? EventEnum->GetNameStringByValue(static_cast<int64>(Pair.Key)) : FString::FromInt(static_cast<int32>(Pair.Key));
		CheckRef(*FString::Printf(TEXT("DefaultEventSounds[%s]"), *Label), Pair.Value.ToSoftObjectPath(), Pair.Value.LoadSynchronous());
	}

	return bAllOk;
}
