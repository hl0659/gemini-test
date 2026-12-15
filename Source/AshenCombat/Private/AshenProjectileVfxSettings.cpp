// Copyright Ashen Spire. All Rights Reserved.

#include "AshenProjectileVfxSettings.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraSystem.h"

float FAshenProjectileLightPhase::Envelope(float T) const
{
	if (!IsActive() || T < 0.f)
	{
		return 0.f;
	}
	if (PeakSeconds > 0.f && T < PeakSeconds)
	{
		return T / PeakSeconds;
	}
	if (EndSeconds <= 0.f)
	{
		return 1.f;  // travel: holds at peak
	}
	if (T >= EndSeconds)
	{
		return 0.f;
	}
	const bool bMid = MidSeconds > PeakSeconds && MidSeconds < EndSeconds;
	if (bMid && T < MidSeconds)
	{
		return FMath::Lerp(1.f, MidFraction, (T - PeakSeconds) / (MidSeconds - PeakSeconds));
	}
	const float From = bMid ? MidSeconds : PeakSeconds;
	return FMath::Lerp(bMid ? MidFraction : 1.f, 0.f, (T - From) / FMath::Max(KINDA_SMALL_NUMBER, EndSeconds - From));
}

namespace
{
	FAshenProjectileLightPhase MakePhase(float PeakCd, float RadiusCm, float Flicker, float PeakS, float MidS, float MidFrac, float EndS)
	{
		FAshenProjectileLightPhase P;
		P.PeakCd = PeakCd;
		P.RadiusCm = RadiusCm;
		P.FlickerFraction = Flicker;
		P.PeakSeconds = PeakS;
		P.MidSeconds = MidS;
		P.MidFraction = MidFrac;
		P.EndSeconds = EndS;
		return P;
	}

	TSoftObjectPtr<UNiagaraSystem> Ns(const TCHAR* Name)
	{
		return TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(FString::Printf(TEXT("/Game/Art/VFX/Niagara/%s.%s"), Name, Name)));
	}
}

UAshenProjectileVfxSettings::UAshenProjectileVfxSettings()
{
	// Notch B systems (tools/ue5_build_wave1_vfx.py). Config/DefaultGame.ini carries the same values; tune there.
	const TSoftObjectPtr<UMaterialInterface> Scorch(FSoftObjectPath(TEXT("/Game/Art/VFX/Materials/M_Decal_Scorch_Mark.M_Decal_Scorch_Mark")));

	Fireball.TrailNiagara = Ns(TEXT("NS_Ashen_Fireball_Trail"));
	Fireball.ImpactNiagara = Ns(TEXT("NS_Ashen_Fireball_Impact"));
	Fireball.CastFlashNiagara = Ns(TEXT("NS_Ashen_Fireball_CastFlash"));
	Fireball.ImpactDecal = Scorch;
	Fireball.bUseCoreSphere = false;
	Fireball.CastLight = MakePhase(100.f, 320.f, 0.15f, 0.08f, 0.f, 1.f, 0.22f);
	Fireball.TravelLight = MakePhase(75.f, 420.f, 0.18f, 0.06f, 0.f, 1.f, 0.f);
	Fireball.ImpactLight = MakePhase(250.f, 600.f, 0.f, 0.f, 0.15f, 0.2f, 0.35f);

	Cinderball.TrailNiagara = Ns(TEXT("NS_Ashen_Cinderball_Trail"));
	Cinderball.ImpactNiagara = Ns(TEXT("NS_Ashen_Cinderball_Impact"));
	Cinderball.ImpactDecal = Scorch;
	Cinderball.bUseCoreSphere = false;
	Cinderball.CoreScale = 0.26f;
	Cinderball.LightColor = FLinearColor(1.0f, 0.36f, 0.12f);
	Cinderball.LightDecayColor = FLinearColor(0.56f, 0.12f, 0.03f);
	Cinderball.TravelLight = MakePhase(60.f, 380.f, 0.18f, 0.06f, 0.f, 1.f, 0.f);
	Cinderball.ImpactLight = MakePhase(200.f, 550.f, 0.f, 0.f, 0.15f, 0.2f, 0.35f);
}
