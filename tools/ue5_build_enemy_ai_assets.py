"""Build the A2 Branch 2 enemy AI assets via UAshenEnemyAIBuilder (fail-closed):
/Game/Data/AI/DA_Archetype_{Frontliner,Skirmisher,FireballMage,PackSwarmer,HeavyBrute,DungeonMiniBoss}
and the compiled /Game/Data/AI/ST_Ashen_HumanoidCombat StateTree (UStateTreeAIComponentSchema)."""
import unreal

EXPECTED_ASSETS = (
    "/Game/Data/AI/DA_Archetype_Frontliner",
    "/Game/Data/AI/DA_Archetype_Skirmisher",
    "/Game/Data/AI/DA_Archetype_FireballMage",
    "/Game/Data/AI/DA_Archetype_PackSwarmer",
    "/Game/Data/AI/DA_Archetype_HeavyBrute",
    "/Game/Data/AI/DA_Archetype_DungeonMiniBoss",
    "/Game/Data/AI/DA_Archetype_GoblinSwarmer",
    "/Game/Data/AI/DA_Archetype_GoblinShaman",
    "/Game/Data/AI/VP_Ashen_Goblin_Floor1",
    "/Game/Data/AI/VP_Ashen_Goblin_Shaman",
    "/Game/Data/AI/VP_Ashen_HighlandTroll",
    "/Game/Data/AI/DA_LootTable_Goblin_Floor1",
    "/Game/Data/AI/DA_LootTable_RivalClimber",
    "/Game/Data/AI/DA_LootTable_Floor1Beast",
    "/Game/Data/AI/DA_LootTable_HighlandTroll",
    "/Game/Data/AI/DT_AshenSquadBarks",
    "/Game/Data/AI/ST_Ashen_HumanoidCombat",
)


def main() -> None:
    ok = unreal.AshenEnemyAIBuilder.build_enemy_ai_assets()
    if not ok:
        raise RuntimeError("UAshenEnemyAIBuilder.build_enemy_ai_assets() returned False (see ENEMY_AI_* log lines)")
    missing = [path for path in EXPECTED_ASSETS if not unreal.EditorAssetLibrary.does_asset_exist(path)]
    if missing:
        raise RuntimeError(f"Enemy AI builder reported success but assets are missing on disk: {missing}")
    unreal.log(f"UE5_BUILD_ENEMY_AI_ASSETS_OK assets={len(EXPECTED_ASSETS)}")


if __name__ == "__main__":
    main()
