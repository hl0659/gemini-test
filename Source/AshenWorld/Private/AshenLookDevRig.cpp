// Copyright Ashen Spire. All Rights Reserved.

#include "AshenLookDevRig.h"

#include "AIController.h"
#include "AshenCharacter.h"
#include "AshenEnemyCharacter.h"
#include "AshenTorchActor.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/GameViewportClient.h"
#include "Engine/PointLight.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "InputCoreTypes.h"
#include "Misc/App.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSeparator.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

// ============================================================================
// Built-In Floor 1 Color & Value Bible Defaults
// ============================================================================

TArray<FAshenLookDevPreset> FAshenLookDevPreset::MakeBuiltInDefaults()
{
	TArray<FAshenLookDevPreset> Out;

	// 0. Mood B: Subterranean Dungeon (Default in L_DungeonGym)
	{
		FAshenLookDevPreset P;
		P.PresetId = TEXT("Floor1_MoodB_SubterraneanDungeon");
		P.DisplayName = TEXT("Mood B: Subterranean Dungeon");
		P.MoodLayer = TEXT("MoodB_Dungeon");
		P.bOpenSkyRoof = false;
		P.ExposureBias = 0.10f;
		P.FilmSlope = 0.90f;
		P.FilmToe = 0.56f;
		P.AmbientOcclusionIntensity = 0.78f;
		P.BloomIntensity = 0.30f;
		P.VignetteIntensity = 0.36f;
		P.WhiteTempK = 6500.f;
		P.WhiteTint = 0.00f;
		P.GlobalSaturation = 0.96f;
		P.GlobalContrast = 1.02f;
		P.ShadowCoolness = 0.05f;
		P.HighlightWarmth = 0.02f;
		P.FogDensity = 0.019f;
		P.FogStartDistanceCm = 90.f;
		P.VolumetricExtinction = 1.80f;
		P.VolumetricScattering = 0.66f;
		P.FogInscatterBrightness = 0.016f;
		P.TorchIntensityScale = 1.00f;
		P.TorchTemperatureK = 2040.f;
		P.TorchVolScatterScale = 1.00f;
		P.ColdSeepageCd = 0.0f;
		P.SunIntensityLux = 0.0f;
		P.SunPitchDeg = -26.f;
		P.SunYawDeg = -38.f;
		P.SunTemperatureK = 5800.f;
		P.SkyLightIntensity = 0.0f;
		Out.Add(P);
	}

	// 1. Mood A1: Highland Overland
	{
		FAshenLookDevPreset P;
		P.PresetId = TEXT("Floor1_MoodA_HighlandOverland");
		P.DisplayName = TEXT("Mood A: Highland Overland");
		P.MoodLayer = TEXT("MoodA_Overland");
		P.bOpenSkyRoof = true;
		P.ExposureBias = 0.25f;
		P.FilmSlope = 0.86f;
		P.FilmToe = 0.44f;
		P.AmbientOcclusionIntensity = 0.55f;
		P.BloomIntensity = 0.22f;
		P.VignetteIntensity = 0.18f;
		P.WhiteTempK = 6400.f;
		P.WhiteTint = 0.00f;
		P.GlobalSaturation = 0.94f;
		P.GlobalContrast = 1.03f;
		P.ShadowCoolness = 0.06f;
		P.HighlightWarmth = 0.05f;
		P.FogDensity = 0.0045f;
		P.FogStartDistanceCm = 420.f;
		P.VolumetricExtinction = 0.70f;
		P.VolumetricScattering = 0.58f;
		P.FogInscatterBrightness = 0.045f;
		P.TorchIntensityScale = 0.45f;
		P.TorchTemperatureK = 2100.f;
		P.TorchVolScatterScale = 0.35f;
		P.ColdSeepageCd = 0.0f;
		P.SunIntensityLux = 7.5f;
		P.SunPitchDeg = -48.f;
		P.SunYawDeg = -148.f;
		P.SunTemperatureK = 5900.f;
		P.SkyLightIntensity = 1.65f;
		Out.Add(P);
	}

	// 2. Mood A2: Village Hearth / Highland Dusk
	{
		FAshenLookDevPreset P;
		P.PresetId = TEXT("Floor1_MoodA_VillageDusk");
		P.DisplayName = TEXT("Mood A: Village Hearth / Dusk");
		P.MoodLayer = TEXT("MoodA_VillageDusk");
		P.bOpenSkyRoof = true;
		P.ExposureBias = 0.15f;
		P.FilmSlope = 0.88f;
		P.FilmToe = 0.50f;
		P.AmbientOcclusionIntensity = 0.68f;
		P.BloomIntensity = 0.28f;
		P.VignetteIntensity = 0.26f;
		P.WhiteTempK = 6150.f;
		P.WhiteTint = 0.02f;
		P.GlobalSaturation = 0.93f;
		P.GlobalContrast = 1.05f;
		P.ShadowCoolness = 0.12f;
		P.HighlightWarmth = 0.08f;
		P.FogDensity = 0.011f;
		P.FogStartDistanceCm = 210.f;
		P.VolumetricExtinction = 1.25f;
		P.VolumetricScattering = 0.64f;
		P.FogInscatterBrightness = 0.024f;
		P.TorchIntensityScale = 1.05f;
		P.TorchTemperatureK = 2180.f;
		P.TorchVolScatterScale = 1.15f;
		P.ColdSeepageCd = 0.0f;
		P.SunIntensityLux = 2.2f;
		P.SunPitchDeg = -28.f;
		P.SunYawDeg = -142.f;
		P.SunTemperatureK = 3700.f;
		P.SkyLightIntensity = 0.95f;
		Out.Add(P);
	}

	// 3. Reference: Neutral 6500K PBR Studio
	{
		FAshenLookDevPreset P;
		P.PresetId = TEXT("Floor1_Neutral_6500K");
		P.DisplayName = TEXT("Ref: Neutral 6500K Studio");
		P.MoodLayer = TEXT("Neutral_Studio");
		P.bOpenSkyRoof = false;
		P.ExposureBias = 0.00f;
		P.FilmSlope = 0.88f;
		P.FilmToe = 0.50f;
		P.AmbientOcclusionIntensity = 0.40f;
		P.BloomIntensity = 0.10f;
		P.VignetteIntensity = 0.00f;
		P.WhiteTempK = 6500.f;
		P.WhiteTint = 0.00f;
		P.GlobalSaturation = 1.00f;
		P.GlobalContrast = 1.00f;
		P.ShadowCoolness = 0.00f;
		P.HighlightWarmth = 0.00f;
		P.FogDensity = 0.0f;
		P.FogStartDistanceCm = 500.f;
		P.VolumetricExtinction = 0.50f;
		P.VolumetricScattering = 0.50f;
		P.FogInscatterBrightness = 0.0f;
		P.TorchIntensityScale = 1.00f;
		P.TorchTemperatureK = 2040.f;
		P.TorchVolScatterScale = 0.0f;
		P.ColdSeepageCd = 0.0f;
		P.SunIntensityLux = 0.0f;
		P.SunPitchDeg = -26.f;
		P.SunYawDeg = -38.f;
		P.SunTemperatureK = 6500.f;
		P.SkyLightIntensity = 0.0f;
		Out.Add(P);
	}

	return Out;
}

// ============================================================================
// JSON Helpers
// ============================================================================

namespace AshenLookDevJson
{
	static void ReadFloat(const TSharedPtr<FJsonObject>& Obj, const TCHAR* Field, float& Target)
	{
		double Val = 0.0;
		if (Obj.IsValid() && Obj->TryGetNumberField(Field, Val))
		{
			Target = static_cast<float>(Val);
		}
	}

	static void ReadBool(const TSharedPtr<FJsonObject>& Obj, const TCHAR* Field, bool& Target)
	{
		bool Val = false;
		if (Obj.IsValid() && Obj->TryGetBoolField(Field, Val))
		{
			Target = Val;
		}
	}

	static void ReadString(const TSharedPtr<FJsonObject>& Obj, const TCHAR* Field, FString& Target)
	{
		FString Val;
		if (Obj.IsValid() && Obj->TryGetStringField(Field, Val))
		{
			Target = Val;
		}
	}

	static FAshenLookDevPreset PresetFromJson(const TSharedPtr<FJsonObject>& Obj)
	{
		FAshenLookDevPreset P;
		ReadString(Obj, TEXT("preset_id"), P.PresetId);
		ReadString(Obj, TEXT("display_name"), P.DisplayName);
		ReadString(Obj, TEXT("mood_layer"), P.MoodLayer);
		ReadBool(Obj, TEXT("open_sky_roof"), P.bOpenSkyRoof);

		ReadFloat(Obj, TEXT("exposure_bias"), P.ExposureBias);
		ReadFloat(Obj, TEXT("film_slope"), P.FilmSlope);
		ReadFloat(Obj, TEXT("film_toe"), P.FilmToe);
		ReadFloat(Obj, TEXT("ambient_occlusion_intensity"), P.AmbientOcclusionIntensity);
		ReadFloat(Obj, TEXT("bloom_intensity"), P.BloomIntensity);
		ReadFloat(Obj, TEXT("vignette_intensity"), P.VignetteIntensity);

		ReadFloat(Obj, TEXT("white_temp_k"), P.WhiteTempK);
		ReadFloat(Obj, TEXT("white_tint"), P.WhiteTint);
		ReadFloat(Obj, TEXT("global_saturation"), P.GlobalSaturation);
		ReadFloat(Obj, TEXT("global_contrast"), P.GlobalContrast);
		ReadFloat(Obj, TEXT("shadow_coolness"), P.ShadowCoolness);
		ReadFloat(Obj, TEXT("highlight_warmth"), P.HighlightWarmth);

		ReadFloat(Obj, TEXT("fog_density"), P.FogDensity);
		ReadFloat(Obj, TEXT("fog_start_distance_cm"), P.FogStartDistanceCm);
		ReadFloat(Obj, TEXT("volumetric_extinction"), P.VolumetricExtinction);
		ReadFloat(Obj, TEXT("volumetric_scattering"), P.VolumetricScattering);
		ReadFloat(Obj, TEXT("fog_inscatter_brightness"), P.FogInscatterBrightness);

		ReadFloat(Obj, TEXT("torch_intensity_scale"), P.TorchIntensityScale);
		ReadFloat(Obj, TEXT("torch_temperature_k"), P.TorchTemperatureK);
		ReadFloat(Obj, TEXT("torch_vol_scatter_scale"), P.TorchVolScatterScale);
		ReadFloat(Obj, TEXT("cold_seepage_cd"), P.ColdSeepageCd);
		ReadFloat(Obj, TEXT("sun_intensity_lux"), P.SunIntensityLux);
		ReadFloat(Obj, TEXT("sun_pitch_deg"), P.SunPitchDeg);
		ReadFloat(Obj, TEXT("sun_yaw_deg"), P.SunYawDeg);
		ReadFloat(Obj, TEXT("sun_temperature_k"), P.SunTemperatureK);
		ReadFloat(Obj, TEXT("skylight_intensity"), P.SkyLightIntensity);
		return P;
	}

	static TSharedPtr<FJsonObject> PresetToJson(const FAshenLookDevPreset& P)
	{
		TSharedPtr<FJsonObject> Obj = MakeShared<FJsonObject>();
		Obj->SetStringField(TEXT("preset_id"), P.PresetId);
		Obj->SetStringField(TEXT("display_name"), P.DisplayName);
		Obj->SetStringField(TEXT("mood_layer"), P.MoodLayer);
		Obj->SetBoolField(TEXT("open_sky_roof"), P.bOpenSkyRoof);

		Obj->SetNumberField(TEXT("exposure_bias"), FMath::RoundToDouble(P.ExposureBias * 1000.0) / 1000.0);
		Obj->SetNumberField(TEXT("film_slope"), FMath::RoundToDouble(P.FilmSlope * 1000.0) / 1000.0);
		Obj->SetNumberField(TEXT("film_toe"), FMath::RoundToDouble(P.FilmToe * 1000.0) / 1000.0);
		Obj->SetNumberField(TEXT("ambient_occlusion_intensity"), FMath::RoundToDouble(P.AmbientOcclusionIntensity * 1000.0) / 1000.0);
		Obj->SetNumberField(TEXT("bloom_intensity"), FMath::RoundToDouble(P.BloomIntensity * 1000.0) / 1000.0);
		Obj->SetNumberField(TEXT("vignette_intensity"), FMath::RoundToDouble(P.VignetteIntensity * 1000.0) / 1000.0);

		Obj->SetNumberField(TEXT("white_temp_k"), FMath::RoundToDouble(P.WhiteTempK * 10.0) / 10.0);
		Obj->SetNumberField(TEXT("white_tint"), FMath::RoundToDouble(P.WhiteTint * 1000.0) / 1000.0);
		Obj->SetNumberField(TEXT("global_saturation"), FMath::RoundToDouble(P.GlobalSaturation * 1000.0) / 1000.0);
		Obj->SetNumberField(TEXT("global_contrast"), FMath::RoundToDouble(P.GlobalContrast * 1000.0) / 1000.0);
		Obj->SetNumberField(TEXT("shadow_coolness"), FMath::RoundToDouble(P.ShadowCoolness * 1000.0) / 1000.0);
		Obj->SetNumberField(TEXT("highlight_warmth"), FMath::RoundToDouble(P.HighlightWarmth * 1000.0) / 1000.0);

		Obj->SetNumberField(TEXT("fog_density"), FMath::RoundToDouble(P.FogDensity * 100000.0) / 100000.0);
		Obj->SetNumberField(TEXT("fog_start_distance_cm"), FMath::RoundToDouble(P.FogStartDistanceCm * 10.0) / 10.0);
		Obj->SetNumberField(TEXT("volumetric_extinction"), FMath::RoundToDouble(P.VolumetricExtinction * 1000.0) / 1000.0);
		Obj->SetNumberField(TEXT("volumetric_scattering"), FMath::RoundToDouble(P.VolumetricScattering * 1000.0) / 1000.0);
		Obj->SetNumberField(TEXT("fog_inscatter_brightness"), FMath::RoundToDouble(P.FogInscatterBrightness * 10000.0) / 10000.0);

		Obj->SetNumberField(TEXT("torch_intensity_scale"), FMath::RoundToDouble(P.TorchIntensityScale * 1000.0) / 1000.0);
		Obj->SetNumberField(TEXT("torch_temperature_k"), FMath::RoundToDouble(P.TorchTemperatureK * 10.0) / 10.0);
		Obj->SetNumberField(TEXT("torch_vol_scatter_scale"), FMath::RoundToDouble(P.TorchVolScatterScale * 1000.0) / 1000.0);
		Obj->SetNumberField(TEXT("cold_seepage_cd"), FMath::RoundToDouble(P.ColdSeepageCd * 100.0) / 100.0);
		Obj->SetNumberField(TEXT("sun_intensity_lux"), FMath::RoundToDouble(P.SunIntensityLux * 1000.0) / 1000.0);
		Obj->SetNumberField(TEXT("sun_pitch_deg"), FMath::RoundToDouble(P.SunPitchDeg * 10.0) / 10.0);
		Obj->SetNumberField(TEXT("sun_yaw_deg"), FMath::RoundToDouble(P.SunYawDeg * 10.0) / 10.0);
		Obj->SetNumberField(TEXT("sun_temperature_k"), FMath::RoundToDouble(P.SunTemperatureK * 10.0) / 10.0);
		Obj->SetNumberField(TEXT("skylight_intensity"), FMath::RoundToDouble(P.SkyLightIntensity * 1000.0) / 1000.0);
		return Obj;
	}
}

// ============================================================================
// Pure Slate PIE Look-Dev Status Pill & Side-Docked Slider Panel
// ============================================================================

class SAshenLookDevStatusPill : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SAshenLookDevStatusPill) {}
		SLATE_ARGUMENT(TWeakObjectPtr<AAshenLookDevRig>, Rig)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		Rig = InArgs._Rig;
		const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");

		ChildSlot
		.HAlign(HAlign_Right)
		.VAlign(VAlign_Top)
		.Padding(FMargin(0.f, 14.f, 16.f, 0.f))
		[
			SNew(SBorder)
			.BorderImage(WhiteBrush)
			.BorderBackgroundColor(FLinearColor(0.04f, 0.055f, 0.08f, 0.78f))
			.Padding(FMargin(12.f, 6.f))
			.Visibility_Lambda([this]() -> EVisibility
			{
				return (Rig.IsValid() && !Rig->IsPanelOpen()) ? EVisibility::Visible : EVisibility::Collapsed;
			})
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
				.ColorAndOpacity(FLinearColor(0.90f, 0.84f, 0.72f, 1.f))
				.Text_Lambda([this]() -> FText
				{
					if (!Rig.IsValid()) { return FText::GetEmpty(); }
					const FAshenLookDevPreset* P = Rig->GetActivePreset();
					const FString Name = P ? P->DisplayName : TEXT("None");
					return FText::FromString(FString::Printf(TEXT("[F6 / L] Look-Dev Panel  |  %s"), *Name));
				})
			]
		];
	}

private:
	TWeakObjectPtr<AAshenLookDevRig> Rig;
};

class SAshenLookDevPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SAshenLookDevPanel) {}
		SLATE_ARGUMENT(TWeakObjectPtr<AAshenLookDevRig>, Rig)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		Rig = InArgs._Rig;
		const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");

		TSharedRef<SVerticalBox> SlidersBox = SNew(SVerticalBox);

		// Section 1: Exposure & ACES Filmic
		AddSectionHeader(SlidersBox, TEXT("EXPOSURE & ACES FILMIC"));
		AddFloatRow(SlidersBox, TEXT("Exposure Bias"), -2.0f, 3.0f, 0.05f,
			[](const FAshenLookDevPreset& P) { return P.ExposureBias; },
			[](FAshenLookDevPreset& P, float V) { P.ExposureBias = V; });
		AddFloatRow(SlidersBox, TEXT("Film Slope"), 0.50f, 1.25f, 0.01f,
			[](const FAshenLookDevPreset& P) { return P.FilmSlope; },
			[](FAshenLookDevPreset& P, float V) { P.FilmSlope = V; });
		AddFloatRow(SlidersBox, TEXT("Film Toe (Black Crush)"), 0.20f, 0.85f, 0.01f,
			[](const FAshenLookDevPreset& P) { return P.FilmToe; },
			[](FAshenLookDevPreset& P, float V) { P.FilmToe = V; });
		AddFloatRow(SlidersBox, TEXT("Ambient Occlusion"), 0.00f, 1.00f, 0.02f,
			[](const FAshenLookDevPreset& P) { return P.AmbientOcclusionIntensity; },
			[](FAshenLookDevPreset& P, float V) { P.AmbientOcclusionIntensity = V; });
		AddFloatRow(SlidersBox, TEXT("Bloom Intensity"), 0.00f, 1.20f, 0.02f,
			[](const FAshenLookDevPreset& P) { return P.BloomIntensity; },
			[](FAshenLookDevPreset& P, float V) { P.BloomIntensity = V; });
		AddFloatRow(SlidersBox, TEXT("Vignette Intensity"), 0.00f, 0.85f, 0.02f,
			[](const FAshenLookDevPreset& P) { return P.VignetteIntensity; },
			[](FAshenLookDevPreset& P, float V) { P.VignetteIntensity = V; });

		// Section 2: Color Grading (Cool-Slate vs. Warm-Fire DNA)
		AddSectionHeader(SlidersBox, TEXT("COLOR DNA (COOL SLATE / WARM FIRE)"));
		AddFloatRow(SlidersBox, TEXT("White Balance (K)"), 3500.f, 9500.f, 50.f,
			[](const FAshenLookDevPreset& P) { return P.WhiteTempK; },
			[](FAshenLookDevPreset& P, float V) { P.WhiteTempK = V; });
		AddFloatRow(SlidersBox, TEXT("White Tint"), -0.50f, 0.50f, 0.01f,
			[](const FAshenLookDevPreset& P) { return P.WhiteTint; },
			[](FAshenLookDevPreset& P, float V) { P.WhiteTint = V; });
		AddFloatRow(SlidersBox, TEXT("Global Saturation"), 0.40f, 1.40f, 0.02f,
			[](const FAshenLookDevPreset& P) { return P.GlobalSaturation; },
			[](FAshenLookDevPreset& P, float V) { P.GlobalSaturation = V; });
		AddFloatRow(SlidersBox, TEXT("Global Contrast"), 0.75f, 1.35f, 0.01f,
			[](const FAshenLookDevPreset& P) { return P.GlobalContrast; },
			[](FAshenLookDevPreset& P, float V) { P.GlobalContrast = V; });
		AddFloatRow(SlidersBox, TEXT("Shadow Slate Coolness"), 0.00f, 0.30f, 0.01f,
			[](const FAshenLookDevPreset& P) { return P.ShadowCoolness; },
			[](FAshenLookDevPreset& P, float V) { P.ShadowCoolness = V; });
		AddFloatRow(SlidersBox, TEXT("Highlight Fire Warmth"), -0.15f, 0.25f, 0.01f,
			[](const FAshenLookDevPreset& P) { return P.HighlightWarmth; },
			[](FAshenLookDevPreset& P, float V) { P.HighlightWarmth = V; });

		// Section 3: Volumetric Fog & Atmosphere
		AddSectionHeader(SlidersBox, TEXT("ATMOSPHERE & VOLUMETRIC FOG"));
		AddFloatRow(SlidersBox, TEXT("Fog Density"), 0.000f, 0.060f, 0.001f,
			[](const FAshenLookDevPreset& P) { return P.FogDensity; },
			[](FAshenLookDevPreset& P, float V) { P.FogDensity = V; });
		AddFloatRow(SlidersBox, TEXT("Fog Start Dist (cm)"), 0.f, 1200.f, 15.f,
			[](const FAshenLookDevPreset& P) { return P.FogStartDistanceCm; },
			[](FAshenLookDevPreset& P, float V) { P.FogStartDistanceCm = V; });
		AddFloatRow(SlidersBox, TEXT("Volumetric Extinction"), 0.10f, 4.00f, 0.05f,
			[](const FAshenLookDevPreset& P) { return P.VolumetricExtinction; },
			[](FAshenLookDevPreset& P, float V) { P.VolumetricExtinction = V; });
		AddFloatRow(SlidersBox, TEXT("Volumetric Scattering"), 0.00f, 0.95f, 0.02f,
			[](const FAshenLookDevPreset& P) { return P.VolumetricScattering; },
			[](FAshenLookDevPreset& P, float V) { P.VolumetricScattering = V; });
		AddFloatRow(SlidersBox, TEXT("Fog Inscatter Luma"), 0.000f, 0.200f, 0.002f,
			[](const FAshenLookDevPreset& P) { return P.FogInscatterBrightness; },
			[](FAshenLookDevPreset& P, float V) { P.FogInscatterBrightness = V; });

		// Section 4: Key Lights (Mood B Torches & Seepage / Mood A Sun & Sky)
		AddSectionHeader(SlidersBox, TEXT("TORCHES, SEEPAGE & HIGHLAND SKY"));
		AddFloatRow(SlidersBox, TEXT("Torch Intensity Scale"), 0.00f, 2.50f, 0.05f,
			[](const FAshenLookDevPreset& P) { return P.TorchIntensityScale; },
			[](FAshenLookDevPreset& P, float V) { P.TorchIntensityScale = V; });
		AddFloatRow(SlidersBox, TEXT("Torch Temp (K)"), 1600.f, 3400.f, 25.f,
			[](const FAshenLookDevPreset& P) { return P.TorchTemperatureK; },
			[](FAshenLookDevPreset& P, float V) { P.TorchTemperatureK = V; });
		AddFloatRow(SlidersBox, TEXT("Torch Fog Scatter x"), 0.00f, 3.00f, 0.05f,
			[](const FAshenLookDevPreset& P) { return P.TorchVolScatterScale; },
			[](FAshenLookDevPreset& P, float V) { P.TorchVolScatterScale = V; });
		AddFloatRow(SlidersBox, TEXT("Cold Seepage (cd)"), 0.f, 120.f, 2.f,
			[](const FAshenLookDevPreset& P) { return P.ColdSeepageCd; },
			[](FAshenLookDevPreset& P, float V) { P.ColdSeepageCd = V; });
		AddFloatRow(SlidersBox, TEXT("Sun Lux (Mood A)"), 0.0f, 12.0f, 0.2f,
			[](const FAshenLookDevPreset& P) { return P.SunIntensityLux; },
			[](FAshenLookDevPreset& P, float V) { P.SunIntensityLux = V; });
		AddFloatRow(SlidersBox, TEXT("Sun Pitch (deg)"), -75.f, -5.f, 1.f,
			[](const FAshenLookDevPreset& P) { return P.SunPitchDeg; },
			[](FAshenLookDevPreset& P, float V) { P.SunPitchDeg = V; });
		AddFloatRow(SlidersBox, TEXT("Sun Yaw (deg)"), -180.f, 180.f, 2.f,
			[](const FAshenLookDevPreset& P) { return P.SunYawDeg; },
			[](FAshenLookDevPreset& P, float V) { P.SunYawDeg = V; });
		AddFloatRow(SlidersBox, TEXT("Sun Temp (K)"), 3200.f, 7500.f, 50.f,
			[](const FAshenLookDevPreset& P) { return P.SunTemperatureK; },
			[](FAshenLookDevPreset& P, float V) { P.SunTemperatureK = V; });
		AddFloatRow(SlidersBox, TEXT("SkyLight Intensity"), 0.00f, 3.00f, 0.05f,
			[](const FAshenLookDevPreset& P) { return P.SkyLightIntensity; },
			[](FAshenLookDevPreset& P, float V) { P.SkyLightIntensity = V; });

		ChildSlot
		.HAlign(HAlign_Right)
		.VAlign(VAlign_Fill)
		.Padding(FMargin(0.f, 10.f, 10.f, 10.f))
		[
			SNew(SBox)
			.WidthOverride(385.f)
			.Visibility_Lambda([this]() -> EVisibility
			{
				return (Rig.IsValid() && Rig->IsPanelOpen()) ? EVisibility::Visible : EVisibility::Collapsed;
			})
			[
				SNew(SBorder)
				.BorderImage(WhiteBrush)
				.BorderBackgroundColor(FLinearColor(0.035f, 0.045f, 0.065f, 0.90f))
				.Padding(FMargin(10.f))
				[
					SNew(SVerticalBox)

					// Header Row
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.f, 0.f, 0.f, 6.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot()
						.FillWidth(1.f)
						.VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
							.ColorAndOpacity(FLinearColor(0.95f, 0.78f, 0.45f, 1.f))
							.Text(FText::FromString(TEXT("ASHEN SPIRE — FLOOR 1 LOOK-DEV")))
						]
						+ SHorizontalBox::Slot()
						.AutoWidth()
						[
							SNew(SButton)
							.ButtonColorAndOpacity(FLinearColor(0.28f, 0.14f, 0.14f, 1.f))
							.OnClicked_Lambda([this]() -> FReply
							{
								if (Rig.IsValid()) { Rig->SetPanelOpen(false); }
								return FReply::Handled();
							})
							[
								SNew(STextBlock)
								.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
								.ColorAndOpacity(FLinearColor::White)
								.Text(FText::FromString(TEXT("Close [F6]")))
							]
						]
					]

					// 2x2 Preset Switcher Buttons
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.f, 0.f, 0.f, 4.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 3.f, 0.f)
						[
							MakePresetButton(0, TEXT("Mood B: Dungeon"))
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f, 0.f, 0.f)
						[
							MakePresetButton(1, TEXT("Mood A: Overland"))
						]
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.f, 0.f, 0.f, 6.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 3.f, 0.f)
						[
							MakePresetButton(2, TEXT("Mood A: Village Dusk"))
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f, 0.f, 0.f)
						[
							MakePresetButton(3, TEXT("Ref: 6500K Studio"))
						]
					]

					// Gym Inspection Helper Row (Warps + Roof + AI Freeze)
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.f, 0.f, 0.f, 4.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 2.f, 0.f)
						[
							MakeActionButton(TEXT("Warp: Chamber"), FLinearColor(0.14f, 0.19f, 0.27f, 1.f), [this]()
							{
								if (Rig.IsValid()) { Rig->WarpPlayerToViewpoint(0); }
							})
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).Padding(2.f, 0.f)
						[
							MakeActionButton(TEXT("Warp: Corridor"), FLinearColor(0.14f, 0.19f, 0.27f, 1.f), [this]()
							{
								if (Rig.IsValid()) { Rig->WarpPlayerToViewpoint(1); }
							})
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).Padding(2.f, 0.f, 0.f, 0.f)
						[
							MakeActionButton(TEXT("Warp: 6500K"), FLinearColor(0.14f, 0.19f, 0.27f, 1.f), [this]()
							{
								if (Rig.IsValid()) { Rig->WarpPlayerToViewpoint(2); }
							})
						]
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.f, 0.f, 0.f, 6.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 3.f, 0.f)
						[
							SNew(SCheckBox)
							.IsChecked_Lambda([this]() -> ECheckBoxState
							{
								const FAshenLookDevPreset* P = Rig.IsValid() ? Rig->GetActivePreset() : nullptr;
								return (P && P->bOpenSkyRoof) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
							})
							.OnCheckStateChanged_Lambda([this](ECheckBoxState NewState)
							{
								if (FAshenLookDevPreset* P = Rig.IsValid() ? Rig->GetActivePresetMutable() : nullptr)
								{
									P->bOpenSkyRoof = (NewState == ECheckBoxState::Checked);
									Rig->ApplyCurrentPreset();
								}
							})
							[
								SNew(STextBlock)
								.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
								.ColorAndOpacity(FLinearColor(0.84f, 0.89f, 0.96f, 1.f))
								.Text(FText::FromString(TEXT(" Open Sky Roof")))
							]
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f, 0.f, 0.f)
						[
							SNew(SCheckBox)
							.IsChecked_Lambda([this]() -> ECheckBoxState
							{
								return (Rig.IsValid() && Rig->IsRivalAIFrozen()) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
							})
							.OnCheckStateChanged_Lambda([this](ECheckBoxState NewState)
							{
								if (Rig.IsValid())
								{
									Rig->SetRivalAIFrozen(NewState == ECheckBoxState::Checked);
								}
							})
							[
								SNew(STextBlock)
								.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
								.ColorAndOpacity(FLinearColor(0.84f, 0.89f, 0.96f, 1.f))
								.Text(FText::FromString(TEXT(" Freeze Rival AI")))
							]
						]
					]

					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.f, 0.f, 0.f, 4.f)
					[
						SNew(SSeparator)
					]

					// Scrollable Sliders Body
					+ SVerticalBox::Slot()
					.FillHeight(1.f)
					[
						SNew(SScrollBox)
						+ SScrollBox::Slot()
						[
							SlidersBox
						]
					]

					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.f, 6.f, 0.f, 4.f)
					[
						SNew(SSeparator)
					]

					// Pinned Save / Reload / Reset Action Row
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.35f).Padding(0.f, 0.f, 3.f, 0.f)
						[
							MakeActionButton(TEXT("SAVE JSON"), FLinearColor(0.16f, 0.44f, 0.24f, 1.f), [this]()
							{
								if (Rig.IsValid())
								{
									Rig->SavePresetsToJson(AAshenLookDevRig::GetDefaultPresetsFilePath(), true);
								}
							})
						]
						+ SHorizontalBox::Slot().FillWidth(0.85f).Padding(2.f, 0.f)
						[
							MakeActionButton(TEXT("Reload"), FLinearColor(0.18f, 0.22f, 0.30f, 1.f), [this]()
							{
								if (Rig.IsValid())
								{
									Rig->LoadPresetsFromJson(AAshenLookDevRig::GetDefaultPresetsFilePath());
									Rig->ApplyCurrentPreset();
								}
							})
						]
						+ SHorizontalBox::Slot().FillWidth(0.80f).Padding(3.f, 0.f, 0.f, 0.f)
						[
							MakeActionButton(TEXT("Reset"), FLinearColor(0.32f, 0.20f, 0.14f, 1.f), [this]()
							{
								if (Rig.IsValid())
								{
									Rig->ResetCurrentPresetToDefault();
								}
							})
						]
					]

					// Live Status Line
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.f, 5.f, 0.f, 0.f)
					[
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
						.AutoWrapText(true)
						.ColorAndOpacity(FLinearColor(0.70f, 0.88f, 0.74f, 1.f))
						.Text_Lambda([this]() -> FText
						{
							return Rig.IsValid() ? FText::FromString(Rig->GetLastStatusMessage()) : FText::GetEmpty();
						})
					]
				]
			]
		];
	}

	virtual bool SupportsKeyboardFocus() const override { return true; }

	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override
	{
		if (InKeyEvent.GetKey() == EKeys::F6 && Rig.IsValid())
		{
			Rig->SetPanelOpen(false);
			return FReply::Handled();
		}
		return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
	}

private:
	TSharedRef<SWidget> MakePresetButton(int32 Index, const TCHAR* Label)
	{
		return SNew(SButton)
			.ButtonColorAndOpacity_Lambda([this, Index]() -> FSlateColor
			{
				const bool bActive = Rig.IsValid() && Rig->GetActivePresetIndex() == Index;
				return bActive
					? FSlateColor(FLinearColor(0.76f, 0.44f, 0.14f, 1.f))
					: FSlateColor(FLinearColor(0.14f, 0.18f, 0.25f, 1.f));
			})
			.OnClicked_Lambda([this, Index]() -> FReply
			{
				if (Rig.IsValid()) { Rig->SelectPresetByIndex(Index); }
				return FReply::Handled();
			})
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
				.Justification(ETextJustify::Center)
				.ColorAndOpacity(FLinearColor::White)
				.Text(FText::FromString(Label))
			];
	}

	TSharedRef<SWidget> MakeActionButton(const TCHAR* Label, const FLinearColor& BgColor, TFunction<void()> OnClick)
	{
		return SNew(SButton)
			.ButtonColorAndOpacity(BgColor)
			.OnClicked_Lambda([OnClick]() -> FReply
			{
				if (OnClick) { OnClick(); }
				return FReply::Handled();
			})
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
				.Justification(ETextJustify::Center)
				.ColorAndOpacity(FLinearColor::White)
				.Text(FText::FromString(Label))
			];
	}

	void AddSectionHeader(TSharedRef<SVerticalBox>& Parent, const TCHAR* Title)
	{
		Parent->AddSlot()
		.AutoHeight()
		.Padding(0.f, 7.f, 0.f, 3.f)
		[
			SNew(STextBlock)
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
			.ColorAndOpacity(FLinearColor(0.58f, 0.74f, 0.94f, 1.f))
			.Text(FText::FromString(Title))
		];
	}

	void AddFloatRow(
		TSharedRef<SVerticalBox>& Parent,
		const TCHAR* Label,
		float MinVal,
		float MaxVal,
		float Delta,
		TFunction<float(const FAshenLookDevPreset&)> Getter,
		TFunction<void(FAshenLookDevPreset&, float)> Setter)
	{
		Parent->AddSlot()
		.AutoHeight()
		.Padding(0.f, 1.5f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.FillWidth(0.56f)
			.VAlign(VAlign_Center)
			.Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
				.ColorAndOpacity(FLinearColor(0.86f, 0.88f, 0.92f, 1.f))
				.Text(FText::FromString(Label))
			]
			+ SHorizontalBox::Slot()
			.FillWidth(0.44f)
			[
				SNew(SSpinBox<float>)
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
				.MinValue(MinVal)
				.MaxValue(MaxVal)
				.MinSliderValue(MinVal)
				.MaxSliderValue(MaxVal)
				.Delta(Delta)
				.Value_Lambda([this, Getter]() -> float
				{
					const FAshenLookDevPreset* P = Rig.IsValid() ? Rig->GetActivePreset() : nullptr;
					return P ? Getter(*P) : 0.f;
				})
				.OnValueChanged_Lambda([this, Setter](float NewVal)
				{
					if (FAshenLookDevPreset* P = Rig.IsValid() ? Rig->GetActivePresetMutable() : nullptr)
					{
						Setter(*P, NewVal);
						Rig->ApplyCurrentPreset();
					}
				})
			]
		];
	}

	TWeakObjectPtr<AAshenLookDevRig> Rig;
};

// ============================================================================
// AAshenLookDevRig Implementation
// ============================================================================

AAshenLookDevRig::AAshenLookDevRig()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	Presets = FAshenLookDevPreset::MakeBuiltInDefaults();
	ActivePresetIndex = 0;
}

FString AAshenLookDevRig::GetDefaultPresetsFilePath()
{
	return FPaths::Combine(FPaths::ProjectConfigDir(), TEXT("LookDev"), TEXT("Floor1_ArtDirection_Presets.json"));
}

FAshenLookDevPreset* AAshenLookDevRig::GetActivePresetMutable()
{
	return Presets.IsValidIndex(ActivePresetIndex) ? &Presets[ActivePresetIndex] : nullptr;
}

const FAshenLookDevPreset* AAshenLookDevRig::GetActivePreset() const
{
	return Presets.IsValidIndex(ActivePresetIndex) ? &Presets[ActivePresetIndex] : nullptr;
}

void AAshenLookDevRig::BeginPlay()
{
	Super::BeginPlay();

	RefreshSceneTargets();

	const FString DefaultJsonPath = GetDefaultPresetsFilePath();
	if (FPaths::FileExists(DefaultJsonPath))
	{
		LoadPresetsFromJson(DefaultJsonPath);
	}
	else
	{
		Presets = FAshenLookDevPreset::MakeBuiltInDefaults();
		ActivePresetIndex = 0;
	}

	ApplyCurrentPreset();

	if (bMountViewportUI && FApp::CanEverRender() && !IsRunningCommandlet())
	{
		MountViewportWidgets();
	}
}

void AAshenLookDevRig::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (bPanelOpen)
	{
		SetPanelOpen(false);
	}
	UnmountViewportWidgets();
	Super::EndPlay(EndPlayReason);
}

void AAshenLookDevRig::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!bMountViewportUI || IsRunningCommandlet())
	{
		return;
	}

	if (UWorld* World = GetWorld())
	{
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			if (PC->WasInputKeyJustPressed(EKeys::F6))
			{
				TogglePanel();
			}
			else if (PC->WasInputKeyJustPressed(EKeys::L))
			{
				// Allow [L] quick toggle whenever user is not typing inside a numeric SpinBox
				const bool bTypingInSlate = FSlateApplication::IsInitialized()
					&& FSlateApplication::Get().HasAnyMouseCaptor();
				if (!bTypingInSlate)
				{
					TogglePanel();
				}
			}
		}
	}
}

void AAshenLookDevRig::RefreshSceneTargets()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	CachedPostProcess.Reset();
	CachedFog.Reset();
	CachedSunLight.Reset();
	CachedSkyLight.Reset();
	CachedSkyAtmosphere.Reset();
	CachedColdSeepageLight.Reset();
	ExteriorRoofActors.Reset();

	for (TActorIterator<APostProcessVolume> It(World); It; ++It)
	{
		if (!CachedPostProcess.IsValid() || It->bUnbound)
		{
			CachedPostProcess = *It;
			if (It->bUnbound) { break; }
		}
	}

	for (TActorIterator<AExponentialHeightFog> It(World); It; ++It)
	{
		CachedFog = *It;
		break;
	}

	for (TActorIterator<ADirectionalLight> It(World); It; ++It)
	{
		CachedSunLight = *It;
		break;
	}

	for (TActorIterator<ASkyLight> It(World); It; ++It)
	{
		CachedSkyLight = *It;
		break;
	}

	for (TActorIterator<ASkyAtmosphere> It(World); It; ++It)
	{
		CachedSkyAtmosphere = *It;
		break;
	}

	for (TActorIterator<APointLight> It(World); It; ++It)
	{
		APointLight* PL = *It;
		if (!PL) { continue; }
		FString TagOrName = PL->GetName();
#if WITH_EDITOR
		TagOrName = PL->GetActorLabel();
#endif
		if (PL->ActorHasTag(FName(TEXT("LookDevColdSeepage"))) || TagOrName.Contains(TEXT("ColdSeepage")))
		{
			CachedColdSeepageLight = PL;
			break;
		}
	}

	// Capture original torch intensities once so live scaling stays exact and non-destructive
	for (TActorIterator<AAshenTorchActor> It(World); It; ++It)
	{
		AAshenTorchActor* Torch = *It;
		if (Torch && Torch->bLit && !TorchBaselines.Contains(Torch))
		{
			FTorchBaseline Base;
			Base.IntensityCd = Torch->BaseIntensityCd;
			Base.TemperatureK = Torch->BaseTemperatureK;
			Base.VolumetricScatter = Torch->VolumetricScatter;
			TorchBaselines.Add(Torch, Base);
		}
	}

	// Discover Bay B dungeon ceiling & outer roof blockers for Mood A exterior daylight preview
	for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
	{
		AStaticMeshActor* SMA = *It;
		if (!SMA) { continue; }
		FString Label = SMA->GetName();
#if WITH_EDITOR
		Label = SMA->GetActorLabel();
#endif
		if (SMA->ActorHasTag(FName(TEXT("LookDevRoof")))
			|| Label.StartsWith(TEXT("Dungeon_Ceiling"))
			|| Label.StartsWith(TEXT("Dungeon_OuterCeil")))
		{
			ExteriorRoofActors.Add(SMA);
		}
	}

	bTargetsDiscovered = true;
}

bool AAshenLookDevRig::LoadPresetsFromJson(const FString& FilePath)
{
	FString JsonStr;
	if (!FFileHelper::LoadFileToString(JsonStr, *FilePath))
	{
		LastStatusMessage = FString::Printf(TEXT("Could not read %s (using defaults)"), *FPaths::GetCleanFilename(FilePath));
		return false;
	}

	TSharedPtr<FJsonObject> RootObj;
	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonStr);
	if (!FJsonSerializer::Deserialize(Reader, RootObj) || !RootObj.IsValid())
	{
		LastStatusMessage = TEXT("Invalid preset JSON — kept current presets");
		return false;
	}

	const TArray<TSharedPtr<FJsonValue>>* PresetsArray = nullptr;
	if (!RootObj->TryGetArrayField(TEXT("presets"), PresetsArray) || !PresetsArray || PresetsArray->Num() == 0)
	{
		LastStatusMessage = TEXT("Preset JSON has no 'presets' array");
		return false;
	}

	TArray<FAshenLookDevPreset> Loaded;
	for (const TSharedPtr<FJsonValue>& Val : *PresetsArray)
	{
		if (Val.IsValid() && Val->Type == EJson::Object)
		{
			Loaded.Add(AshenLookDevJson::PresetFromJson(Val->AsObject()));
		}
	}

	if (Loaded.Num() == 0)
	{
		return false;
	}

	Presets = MoveTemp(Loaded);

	FString ActiveId;
	if (RootObj->TryGetStringField(TEXT("active_preset"), ActiveId))
	{
		int32 FoundIdx = 0;
		for (int32 i = 0; i < Presets.Num(); ++i)
		{
			if (Presets[i].PresetId.Equals(ActiveId, ESearchCase::IgnoreCase))
			{
				FoundIdx = i;
				break;
			}
		}
		ActivePresetIndex = FoundIdx;
	}
	else
	{
		ActivePresetIndex = FMath::Clamp(ActivePresetIndex, 0, Presets.Num() - 1);
	}

	LastStatusMessage = FString::Printf(TEXT("Loaded %d Floor 1 presets from %s"), Presets.Num(), *FPaths::GetCleanFilename(FilePath));
	return true;
}

bool AAshenLookDevRig::SavePresetsToJson(const FString& FilePath, bool bWriteTimestampedBackup)
{
	if (Presets.Num() == 0)
	{
		return false;
	}

	// Preserve layer1_pbr_anchors if already present on disk
	TSharedPtr<FJsonObject> ExistingAnchors;
	FString ExistingStr;
	if (FFileHelper::LoadFileToString(ExistingStr, *FilePath))
	{
		TSharedPtr<FJsonObject> OldRoot;
		TSharedRef<TJsonReader<>> OldReader = TJsonReaderFactory<>::Create(ExistingStr);
		if (FJsonSerializer::Deserialize(OldReader, OldRoot) && OldRoot.IsValid())
		{
			const TSharedPtr<FJsonObject>* AnchorsPtr = nullptr;
			if (OldRoot->TryGetObjectField(TEXT("layer1_pbr_anchors"), AnchorsPtr) && AnchorsPtr)
			{
				ExistingAnchors = *AnchorsPtr;
			}
		}
	}

	TSharedPtr<FJsonObject> RootObj = MakeShared<FJsonObject>();
	RootObj->SetNumberField(TEXT("schema_version"), 1);
	RootObj->SetStringField(TEXT("floor"), TEXT("Floor1_HighlandFrontier"));
	if (const FAshenLookDevPreset* Active = GetActivePreset())
	{
		RootObj->SetStringField(TEXT("active_preset"), Active->PresetId);
	}
	if (ExistingAnchors.IsValid())
	{
		RootObj->SetObjectField(TEXT("layer1_pbr_anchors"), ExistingAnchors);
	}

	TArray<TSharedPtr<FJsonValue>> Arr;
	for (const FAshenLookDevPreset& P : Presets)
	{
		Arr.Add(MakeShared<FJsonValueObject>(AshenLookDevJson::PresetToJson(P)));
	}
	RootObj->SetArrayField(TEXT("presets"), Arr);

	FString OutJson;
	TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&OutJson);
	if (!FJsonSerializer::Serialize(RootObj.ToSharedRef(), Writer))
	{
		LastStatusMessage = TEXT("Failed to serialize Look-Dev JSON");
		return false;
	}

	IFileManager::Get().MakeDirectory(*FPaths::GetPath(FilePath), true);
	if (!FFileHelper::SaveStringToFile(OutJson, *FilePath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		LastStatusMessage = FString::Printf(TEXT("Failed to save %s"), *FilePath);
		return false;
	}

	if (bWriteTimestampedBackup)
	{
		const FString BackupDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("LookDev"));
		IFileManager::Get().MakeDirectory(*BackupDir, true);
		const FString Stamp = FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S"));
		const FString BackupPath = FPaths::Combine(BackupDir, FString::Printf(TEXT("Floor1_LookDev_%s.json"), *Stamp));
		FFileHelper::SaveStringToFile(OutJson, *BackupPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}

	LastStatusMessage = FString::Printf(TEXT("SAVED %s (%s)"),
		*FPaths::GetCleanFilename(FilePath),
		*FDateTime::Now().ToString(TEXT("%H:%M:%S")));
	UE_LOG(LogTemp, Display, TEXT("[LOOKDEV] Saved presets to %s"), *FilePath);
	return true;
}

bool AAshenLookDevRig::SelectPresetById(const FString& PresetId)
{
	for (int32 i = 0; i < Presets.Num(); ++i)
	{
		if (Presets[i].PresetId.Equals(PresetId, ESearchCase::IgnoreCase))
		{
			return SelectPresetByIndex(i);
		}
	}
	return false;
}

bool AAshenLookDevRig::SelectPresetByIndex(int32 Index)
{
	if (!Presets.IsValidIndex(Index))
	{
		return false;
	}
	ActivePresetIndex = Index;
	ApplyCurrentPreset();
	LastStatusMessage = FString::Printf(TEXT("Active: %s"), *Presets[ActivePresetIndex].DisplayName);
	return true;
}

void AAshenLookDevRig::ResetCurrentPresetToDefault()
{
	const FAshenLookDevPreset* Cur = GetActivePreset();
	if (!Cur) { return; }

	const TArray<FAshenLookDevPreset> Defaults = FAshenLookDevPreset::MakeBuiltInDefaults();
	for (const FAshenLookDevPreset& D : Defaults)
	{
		if (D.PresetId.Equals(Cur->PresetId, ESearchCase::IgnoreCase))
		{
			Presets[ActivePresetIndex] = D;
			ApplyCurrentPreset();
			LastStatusMessage = FString::Printf(TEXT("Reset %s to Bible defaults"), *D.DisplayName);
			return;
		}
	}
}

void AAshenLookDevRig::ApplyCurrentPreset()
{
	if (!bTargetsDiscovered)
	{
		RefreshSceneTargets();
	}

	const FAshenLookDevPreset* P = GetActivePreset();
	if (!P)
	{
		return;
	}

	ApplyPostProcess(*P);
	ApplyFog(*P);
	ApplyLightsAndRoof(*P);
}

void AAshenLookDevRig::ApplyPostProcess(const FAshenLookDevPreset& P)
{
	if (!CachedPostProcess.IsValid())
	{
		return;
	}

	FPostProcessSettings& S = CachedPostProcess->Settings;
	S.bOverride_AutoExposureMethod = true;
	S.AutoExposureMethod = EAutoExposureMethod::AEM_Histogram;
	S.bOverride_AutoExposureMinBrightness = true;
	S.AutoExposureMinBrightness = 1.0f;
	S.bOverride_AutoExposureMaxBrightness = true;
	S.AutoExposureMaxBrightness = 1.0f;
	S.bOverride_AutoExposureBias = true;
	S.AutoExposureBias = P.ExposureBias;

	S.bOverride_FilmSlope = true;
	S.FilmSlope = P.FilmSlope;
	S.bOverride_FilmToe = true;
	S.FilmToe = P.FilmToe;

	S.bOverride_AmbientOcclusionIntensity = true;
	S.AmbientOcclusionIntensity = P.AmbientOcclusionIntensity;
	S.bOverride_AmbientOcclusionRadius = true;
	S.AmbientOcclusionRadius = 140.f;

	S.bOverride_BloomIntensity = true;
	S.BloomIntensity = P.BloomIntensity;
	S.bOverride_VignetteIntensity = true;
	S.VignetteIntensity = P.VignetteIntensity;

	S.bOverride_WhiteTemp = true;
	S.WhiteTemp = P.WhiteTempK;
	S.bOverride_WhiteTint = true;
	S.WhiteTint = P.WhiteTint;

	S.bOverride_ColorSaturation = true;
	S.ColorSaturation = FVector4(P.GlobalSaturation, P.GlobalSaturation, P.GlobalSaturation, 1.0);
	S.bOverride_ColorContrast = true;
	S.ColorContrast = FVector4(P.GlobalContrast, P.GlobalContrast, P.GlobalContrast, 1.0);

	// Shared Cool-Slate shadow floor vs. sparse Warm-Fire highlight DNA
	const double Cool = static_cast<double>(FMath::Clamp(P.ShadowCoolness, 0.f, 0.35f));
	S.bOverride_ColorGainShadows = true;
	S.ColorGainShadows = FVector4(1.0 - Cool * 0.45, 1.0 - Cool * 0.08, 1.0 + Cool * 0.65, 1.0);

	const double Warm = static_cast<double>(FMath::Clamp(P.HighlightWarmth, -0.20f, 0.30f));
	S.bOverride_ColorGainHighlights = true;
	S.ColorGainHighlights = FVector4(1.0 + Warm * 0.45, 1.0 + Warm * 0.14, 1.0 - Warm * 0.38, 1.0);
}

void AAshenLookDevRig::ApplyFog(const FAshenLookDevPreset& P)
{
	if (!CachedFog.IsValid())
	{
		return;
	}
	UExponentialHeightFogComponent* FC = CachedFog->GetComponent();
	if (!FC)
	{
		return;
	}

	FC->SetFogDensity(FMath::Max(0.f, P.FogDensity));
	FC->SetStartDistance(FMath::Max(0.f, P.FogStartDistanceCm));
	FC->SetVolumetricFog(P.FogDensity > 0.0001f);
	FC->SetVolumetricFogExtinctionScale(FMath::Clamp(P.VolumetricExtinction, 0.05f, 6.0f));
	FC->SetVolumetricFogScatteringDistribution(FMath::Clamp(P.VolumetricScattering, 0.f, 0.98f));

	// Cool-slate inscattering ratio (0.50, 0.94, 1.62) matches our signed-off (0.008, 0.015, 0.026) at brightness=0.016
	const float B = FMath::Max(0.f, P.FogInscatterBrightness);
	FC->SetFogInscatteringColor(FLinearColor(B * 0.50f, B * 0.94f, B * 1.62f, 1.f));
	FC->MarkRenderStateDirty();
}

void AAshenLookDevRig::ApplyLightsAndRoof(const FAshenLookDevPreset& P)
{
	// 1. Scale lit dungeon torches non-destructively from their captured BeginPlay baseline
	for (const TPair<TWeakObjectPtr<AAshenTorchActor>, FTorchBaseline>& Pair : TorchBaselines)
	{
		if (AAshenTorchActor* Torch = Pair.Key.Get())
		{
			const FTorchBaseline& Base = Pair.Value;
			Torch->BaseIntensityCd = FMath::Max(0.f, Base.IntensityCd * P.TorchIntensityScale);
			Torch->BaseTemperatureK = FMath::Clamp(P.TorchTemperatureK, 1400.f, 6500.f);
			Torch->VolumetricScatter = FMath::Max(0.f, Base.VolumetricScatter * P.TorchVolScatterScale);
			Torch->ApplyTorchSettings();
		}
	}

	// 2. Cold subterranean seepage fill light
	if (CachedColdSeepageLight.IsValid())
	{
		if (UPointLightComponent* PLC = CachedColdSeepageLight->PointLightComponent)
		{
			const bool bOn = P.ColdSeepageCd > 0.05f;
			PLC->SetVisibility(bOn);
			PLC->SetIntensity(FMath::Max(0.f, P.ColdSeepageCd));
		}
	}

	// 3. Exterior Roof Lift (enables true Highland Overland sun + sky bounce inside Bay B without custom meshes!)
	const bool bRoofVisible = !P.bOpenSkyRoof;
	for (const TWeakObjectPtr<AStaticMeshActor>& RoofPtr : ExteriorRoofActors)
	{
		if (AStaticMeshActor* Roof = RoofPtr.Get())
		{
			Roof->SetActorHiddenInGame(!bRoofVisible);
#if WITH_EDITOR
			Roof->SetIsTemporarilyHiddenInEditor(!bRoofVisible);
#endif
			if (UStaticMeshComponent* SMC = Roof->GetStaticMeshComponent())
			{
				SMC->SetVisibility(bRoofVisible, true);
				SMC->MarkRenderStateDirty();
			}
		}
	}

	// 4. Mood A Highland Sun, SkyAtmosphere & SkyLight (zeroed/hidden in Mood B so subterranean vault stays 100% sealed)
	const bool bExteriorLightsActive = P.bOpenSkyRoof && (P.SunIntensityLux > 0.01f || P.SkyLightIntensity > 0.01f);

	if (CachedSkyAtmosphere.IsValid())
	{
		CachedSkyAtmosphere->SetActorHiddenInGame(!bExteriorLightsActive);
#if WITH_EDITOR
		CachedSkyAtmosphere->SetIsTemporarilyHiddenInEditor(!bExteriorLightsActive);
#endif
		if (USkyAtmosphereComponent* SAC = CachedSkyAtmosphere->GetComponent())
		{
			SAC->SetVisibility(bExteriorLightsActive, true);
		}
	}

	if (CachedSunLight.IsValid())
	{
		const bool bSunOn = bExteriorLightsActive && P.SunIntensityLux > 0.01f;
		CachedSunLight->SetActorHiddenInGame(!bSunOn);
#if WITH_EDITOR
		CachedSunLight->SetIsTemporarilyHiddenInEditor(!bSunOn);
#endif
		if (UDirectionalLightComponent* DLC = Cast<UDirectionalLightComponent>(CachedSunLight->GetLightComponent()))
		{
			if (DLC->Mobility != EComponentMobility::Movable)
			{
				DLC->SetMobility(EComponentMobility::Movable);
			}
			CachedSunLight->SetActorRotation(FRotator(P.SunPitchDeg, P.SunYawDeg, 0.f));
			DLC->SetVisibility(bSunOn, true);
			DLC->SetIntensity(bSunOn ? P.SunIntensityLux : 0.f);
			DLC->SetLightColor(FLinearColor::White);
			DLC->SetUseTemperature(true);
			DLC->SetTemperature(FMath::Clamp(P.SunTemperatureK, 2400.f, 9000.f));
			DLC->MarkRenderStateDirty();
		}
	}

	if (CachedSkyLight.IsValid())
	{
		const bool bSkyOn = bExteriorLightsActive && P.SkyLightIntensity > 0.01f;
		CachedSkyLight->SetActorHiddenInGame(!bSkyOn);
#if WITH_EDITOR
		CachedSkyLight->SetIsTemporarilyHiddenInEditor(!bSkyOn);
#endif
		if (USkyLightComponent* SLC = CachedSkyLight->GetLightComponent())
		{
			SLC->SetVisibility(bSkyOn, true);
			SLC->SetIntensity(bSkyOn ? P.SkyLightIntensity : 0.f);
			SLC->SetLightColor(FLinearColor(0.84f, 0.91f, 1.0f, 1.f));
			SLC->bLowerHemisphereIsBlack = false;
			SLC->SetLowerHemisphereColor(FLinearColor(0.08f, 0.10f, 0.13f, 1.f));
			SLC->SetRealTimeCapture(bSkyOn);
			SLC->MarkRenderStateDirty();
			if (bSkyOn)
			{
				SLC->RecaptureSky();
			}
		}
	}
}

void AAshenLookDevRig::SetPanelOpen(bool bOpen)
{
	if (bPanelOpen == bOpen)
	{
		return;
	}
	bPanelOpen = bOpen;

	if (UWorld* World = GetWorld())
	{
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			if (bPanelOpen)
			{
				PC->bShowMouseCursor = true;
				PC->SetIgnoreLookInput(true);
				FInputModeGameAndUI Mode;
				Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
				Mode.SetHideCursorDuringCapture(false);
				if (LookDevPanelWidget.IsValid())
				{
					Mode.SetWidgetToFocus(LookDevPanelWidget);
				}
				PC->SetInputMode(Mode);
			}
			else
			{
				PC->bShowMouseCursor = false;
				PC->SetIgnoreLookInput(false);
				FInputModeGameOnly Mode;
				PC->SetInputMode(Mode);
			}
		}
	}
}

void AAshenLookDevRig::TogglePanel()
{
	SetPanelOpen(!bPanelOpen);
}

const TArray<FString>& AAshenLookDevRig::GetViewpointNames()
{
	static const TArray<FString> Names = { TEXT("Chamber Torchlight"), TEXT("16m Backlit Corridor"), TEXT("Neutral 6500K Studio") };
	return Names;
}

int32 AAshenLookDevRig::FindViewpointIndexByName(const FString& Name)
{
	const TArray<FString>& Names = GetViewpointNames();
	for (int32 i = 0; i < Names.Num(); ++i)
	{
		if (Names[i].Equals(Name, ESearchCase::IgnoreCase)) { return i; }
	}
	return INDEX_NONE;
}

void AAshenLookDevRig::WarpPlayerToViewpoint(int32 ViewpointIndex)
{
	UWorld* World = GetWorld();
	if (!World) { return; }

	APlayerController* PC = World->GetFirstPlayerController();
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn)
	{
		for (TActorIterator<AAshenCharacter> It(World); It; ++It)
		{
			Pawn = *It;
			break;
		}
	}
	if (!Pawn) { return; }

	constexpr float BayBY = 2400.f;
	FVector TargetLoc(460.f, BayBY + 345.f, 96.f);
	FVector LookTarget(28.f, BayBY + 320.f, 175.f);
	const FString& Name = GetViewpointNames()[(ViewpointIndex == 1 || ViewpointIndex == 2) ? ViewpointIndex : 0];

	if (ViewpointIndex == 1)
	{
		TargetLoc = FVector(110.f, BayBY + 205.f, 96.f);
		LookTarget = FVector(-740.f, BayBY + 205.f, 130.f);
	}
	else if (ViewpointIndex == 2)
	{
		TargetLoc = FVector(540.f, 310.f, 96.f);
		LookTarget = FVector(235.f, 255.f, 115.f);
	}

	FRotator AimRot = (LookTarget - (TargetLoc + FVector(0.f, 0.f, 72.f))).Rotation();
	AimRot.Roll = 0.f;
	Pawn->SetActorLocationAndRotation(TargetLoc, FRotator(0.f, AimRot.Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	if (PC)
	{
		PC->SetControlRotation(AimRot);
	}
	LastStatusMessage = FString::Printf(TEXT("Warped to %s"), *Name);
}

void AAshenLookDevRig::SetRivalAIFrozen(bool bFrozen)
{
	bRivalAIFrozen = bFrozen;
	UWorld* World = GetWorld();
	if (!World) { return; }

	int32 Affected = 0;
	for (TActorIterator<AAshenEnemyCharacter> It(World); It; ++It)
	{
		AAshenEnemyCharacter* Enemy = *It;
		if (!Enemy) { continue; }
		if (AAIController* AIC = Cast<AAIController>(Enemy->GetController()))
		{
			if (bFrozen)
			{
				AIC->StopMovement();
			}
			AIC->SetActorTickEnabled(!bFrozen);
			++Affected;
		}
	}

	LastStatusMessage = bFrozen
		? FString::Printf(TEXT("Rival AI Frozen (%d) for lighting inspection"), Affected)
		: FString::Printf(TEXT("Rival AI Resumed (%d)"), Affected);
}

void AAshenLookDevRig::MountViewportWidgets()
{
	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	if (!Viewport)
	{
		return;
	}

	UnmountViewportWidgets();

	StatusPillWidget = SNew(SAshenLookDevStatusPill).Rig(this);
	LookDevPanelWidget = SNew(SAshenLookDevPanel).Rig(this);

	Viewport->AddViewportWidgetContent(StatusPillWidget.ToSharedRef(), 90);
	Viewport->AddViewportWidgetContent(LookDevPanelWidget.ToSharedRef(), 100);
}

void AAshenLookDevRig::UnmountViewportWidgets()
{
	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;

	if (Viewport)
	{
		if (StatusPillWidget.IsValid())
		{
			Viewport->RemoveViewportWidgetContent(StatusPillWidget.ToSharedRef());
		}
		if (LookDevPanelWidget.IsValid())
		{
			Viewport->RemoveViewportWidgetContent(LookDevPanelWidget.ToSharedRef());
		}
	}

	StatusPillWidget.Reset();
	LookDevPanelWidget.Reset();
}
