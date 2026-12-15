"""Rebuild the goblin anim foundation from data (fail-closed), without re-importing or retargeting any clip:
BS_Goblin_CombatLocomotion + ABP_Ashen_Goblin (Config/Animation/Goblin_Locomotion.json speeds and play-rate ring),
every montage in Config/Animation/Goblin_MontageTimings.json, and the turn-in-place montages (turn_in_place block).
Run after tools/ue5_import_goblin_skitter_loco.py, tools/measure_locomotion.py --write and
tools/ue5_apply_locomotion_markers.py; then tools/ue5_build_enemy_ai_assets.py binds the archetypes to the same data.
  UnrealEditor-Cmd.exe AshenSpire.uproject -ExecutePythonScript=tools/ue5_build_goblin_anim_foundation.py -Unattended -NoSplash -NullRHI -NoSound
Success line: UE5_BUILD_GOBLIN_ANIM_FOUNDATION_OK
"""
import unreal


def main() -> None:
    if not unreal.AshenEnemyAnimBuilder.build_goblin_anim_foundation():
        raise RuntimeError("UAshenEnemyAnimBuilder.build_goblin_anim_foundation() returned False (see LogAshenEnemyAnimBuilder errors)")
    unreal.log("UE5_BUILD_GOBLIN_ANIM_FOUNDATION_OK")


if __name__ == "__main__":
    main()
