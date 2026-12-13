"""Build Ash Hound AnimBP, BlendSpace, Montages, VisualProfile, and updated DA_Archetype_PackSwarmer (fail-closed)."""
import unreal

EXPECTED_ASSETS = (
    "/Game/Art/Animations/AshHound/BS_AshHound_Locomotion",
    "/Game/Art/Animations/AshHound/ABP_Ashen_AshHound",
    "/Game/Art/Animations/AshHound/Montages/AM_AshHound_Bite",
    "/Game/Art/Animations/AshHound/Montages/AM_AshHound_RunBite",
    "/Game/Art/Animations/AshHound/Montages/AM_AshHound_JumpBite",
    "/Game/Art/Animations/AshHound/Montages/AM_AshHound_Howl",
    "/Game/Art/Animations/AshHound/Montages/AM_AshHound_Hit_Front",
    "/Game/Art/Animations/AshHound/Montages/AM_AshHound_Hit_Left",
    "/Game/Art/Animations/AshHound/Montages/AM_AshHound_Hit_Right",
    "/Game/Art/Animations/AshHound/Montages/AM_AshHound_Groggy_Start",
    "/Game/Data/AI/VP_Ashen_AshHound",
    "/Game/Data/AI/DA_Archetype_PackSwarmer",
)


def main() -> None:
    if not unreal.AshenEnemyAnimBuilder.build_ash_hound_anim_foundation():
        raise RuntimeError("UAshenEnemyAnimBuilder.build_ash_hound_anim_foundation() failed")
    if not unreal.AshenEnemyAIBuilder.build_enemy_archetypes():
        raise RuntimeError("UAshenEnemyAIBuilder.build_enemy_archetypes() failed")
    missing = [p for p in EXPECTED_ASSETS if not unreal.EditorAssetLibrary.does_asset_exist(p)]
    if missing:
        raise RuntimeError(f"Ash Hound foundation assets missing on disk: {missing}")
    unreal.log(f"UE5_BUILD_ASHHOUND_FOUNDATION_OK assets={len(EXPECTED_ASSETS)}")


if __name__ == "__main__":
    main()
