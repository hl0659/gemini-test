"""Build BS_Enemy3P_CombatLocomotion, 14 AM_Enemy3P_* AnimMontages (with phase & Windup MotionWarping
notifies), and compiled ABP_Ashen_Enemy3P on SK_Ashen_MetaHuman via UAshenEnemyAnimBuilder."""
import unreal


def main() -> None:
    ok = unreal.AshenEnemyAnimBuilder.build_enemy3p_anim_foundation()
    if not ok:
        raise RuntimeError("UAshenEnemyAnimBuilder.build_enemy3p_anim_foundation() returned False")
    unreal.log("UE5_BUILD_ENEMY3P_ANIM_ASSETS_OK")


if __name__ == "__main__":
    main()
