"""
Ashen Spire - Review hub map builder (/Game/Maps/L_ReviewHub)
=============================================================
A small, evenly lit 12m x 12m room the packaged Review Build opens first (shortcut: <exe> /Game/Maps/L_ReviewHub
-ReviewHub). The station list itself is drawn at runtime by UAshenReviewSubsystem from Config/Review/review_manifest.json,
so this map never needs rebuilding when the manifest changes.
Shared helpers: tools/lib/ue5_gym_common.py (clean level, static mesh, rect light). Materials: the Combat Test Room
studio instances (/Game/Art/Materials/TestRoom, made by tools/ue5_build_combat_test_room.py). GameMode: GameModeBase
(default spectator pawn; no hero, no combat).

Run headless (editor closed on this checkout):
  UnrealEditor-Cmd.exe AshenSpire.uproject -ExecutePythonScript=tools/ue5_build_review_hub.py -RenderOffScreen -Unattended
  -NoSplash -NoSound -stdout     (prints REVIEW_HUB_BUILD_PASS on success)
"""

import os
import sys
import unreal

_REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
sys.path.insert(0, os.path.join(_REPO, "tools", "lib"))
import ue5_gym_common as gym  # noqa: E402

MAP_PATH = "/Game/Maps/L_ReviewHub"
MAT_DIR = "/Game/Art/Materials/TestRoom"
HALF = 600.0      # half room width (cm)
HEIGHT = 500.0


def _mat(name: str):
    m = unreal.EditorAssetLibrary.load_asset(f"{MAT_DIR}/{name}")
    if not m:
        raise RuntimeError(f"Missing {MAT_DIR}/{name} (run tools/ue5_build_combat_test_room.py once)")
    return m


def main() -> None:
    world, level_sub, actor_sub = gym.open_or_create_clean_level(MAP_PATH, "L_ReviewHub")
    cube = unreal.EditorAssetLibrary.load_asset("/Engine/BasicShapes/Cube")
    if not cube:
        raise RuntimeError("Missing /Engine/BasicShapes/Cube")
    floor, wall, ceiling, trim = (_mat(n) for n in ("MI_TestRoom_Floor", "MI_TestRoom_Wall", "MI_TestRoom_Ceiling", "MI_TestRoom_Trim"))
    rot0 = unreal.Rotator(0.0, 0.0, 0.0)
    span = HALF * 2.0 / 100.0 + 0.5

    # Room shell (cube is 100cm; floor top at Z=0).
    gym.spawn_sm(actor_sub, cube, unreal.Vector(0, 0, -25), rot0, unreal.Vector(span, span, 0.5), "Hub_Floor", floor)
    gym.spawn_sm(actor_sub, cube, unreal.Vector(0, 0, HEIGHT + 25), rot0, unreal.Vector(span, span, 0.5), "Hub_Ceiling", ceiling)
    for label, x, y, sx, sy in (("Hub_Wall_North", HALF + 25, 0, 0.5, span), ("Hub_Wall_South", -HALF - 25, 0, 0.5, span),
                                ("Hub_Wall_East", 0, HALF + 25, span, 0.5), ("Hub_Wall_West", 0, -HALF - 25, span, 0.5)):
        gym.spawn_sm(actor_sub, cube, unreal.Vector(x, y, HEIGHT / 2), rot0, unreal.Vector(sx, sy, HEIGHT / 100.0), label, wall)
    # A low plinth and wainscot strip on the north wall give the eye a floor line and depth cue.
    gym.spawn_sm(actor_sub, cube, unreal.Vector(HALF - 10, 0, 60), rot0, unreal.Vector(0.2, span, 1.2), "Hub_Wainscot_North", trim)
    gym.spawn_sm(actor_sub, cube, unreal.Vector(300, 0, 30), rot0, unreal.Vector(1.2, 3.0, 0.6), "Hub_Plinth", trim)

    # Title on the north wall (the overlay on the right lists the stations).
    title = actor_sub.spawn_actor_from_class(unreal.TextRenderActor, unreal.Vector(HALF - 2, 0, 330), unreal.Rotator(0, 0, 180))  # Rotator(roll, pitch, yaw): yaw 180 faces the player (-X)
    title.set_actor_label("Hub_Title")
    tc = title.text_render
    tc.set_editor_property("text", "ASHEN SPIRE  -  REVIEW HUB")
    tc.set_editor_property("world_size", 46.0)
    tc.set_editor_property("horizontal_alignment", unreal.HorizTextAligment.EHTA_CENTER)
    tc.set_editor_property("text_render_color", unreal.Color(48, 42, 36, 255))

    # Even, neutral studio light with fixed exposure so the room reads the same on every machine.
    for i, (lx, ly) in enumerate(((-250, -250), (-250, 250), (250, -250), (250, 250))):
        gym.add_rect_light(actor_sub, f"Hub_Softbox_{i + 1}", unreal.Vector(lx, ly, HEIGHT - 20), unreal.Vector(lx, ly, 0),
                           70.0, 300.0, 300.0, (1.0, 0.96, 0.9), radius=1600.0, cast_shadows=(i == 0))
    gym.add_rect_light(actor_sub, "Hub_TitleFill", unreal.Vector(-200, 0, 260), unreal.Vector(HALF, 0, 300),
                       40.0, 260.0, 160.0, (1.0, 0.95, 0.88), radius=1400.0, cast_shadows=False)
    ppv = actor_sub.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 150), rot0)
    ppv.set_actor_label("Hub_PostProcess")
    ppv.set_editor_property("unbound", True)
    pp = ppv.get_editor_property("settings")
    for k, v in (("auto_exposure_method", unreal.AutoExposureMethod.AEM_HISTOGRAM), ("auto_exposure_min_brightness", 1.0),
                 ("auto_exposure_max_brightness", 1.0), ("auto_exposure_bias", -1.2), ("vignette_intensity", 0.0)):
        pp.set_editor_property(f"override_{k}", True)
        pp.set_editor_property(k, v)
    ppv.set_editor_property("settings", pp)

    start = actor_sub.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(-350, 0, 100), rot0)
    start.set_actor_label("Hub_PlayerStart")

    if not level_sub.save_current_level():
        raise RuntimeError(f"Failed to save {MAP_PATH}")
    print("[REVIEW_HUB] REVIEW_HUB_BUILD_PASS - saved " + MAP_PATH)


main()
