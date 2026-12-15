// Copyright Ashen Spire. All Rights Reserved.

#include "AshenProjectileVfxSettings.h"
#include "NiagaraSystem.h"

UAshenProjectileVfxSettings::UAshenProjectileVfxSettings()
{
	// Clearly temporary placeholders (built by tools/ue5_build_combat_foundations_assets.py); art replaces them via DefaultGame.ini.
	const TSoftObjectPtr<UNiagaraSystem> TempTrail(FSoftObjectPath(TEXT("/Game/Art/VFX/Niagara/NS_TEMP_Projectile_Trail.NS_TEMP_Projectile_Trail")));
	const TSoftObjectPtr<UNiagaraSystem> TempImpact(FSoftObjectPath(TEXT("/Game/Art/VFX/Niagara/NS_TEMP_Projectile_Impact.NS_TEMP_Projectile_Impact")));
	Fireball.TrailNiagara = TempTrail;
	Fireball.ImpactNiagara = TempImpact;
	Cinderball.TrailNiagara = TempTrail;
	Cinderball.ImpactNiagara = TempImpact;
	Cinderball.CoreScale = 0.26f;
	Cinderball.LightIntensityCd = 1500.f;
	Cinderball.ImpactLightIntensityCd = 2000.f;
	Cinderball.LightColor = FLinearColor(1.0f, 0.42f, 0.16f);
}
