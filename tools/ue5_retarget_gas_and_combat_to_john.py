"""UE 5.9 Native IKRig Retargeting + PoseSearch Motion Matching Builder for John AshenSpire (SK_Ashen_MetaHuman).

1. Builds IK_Ashen_MetaHuman (on MHC_JohnAshenSpire_Body), IK_UEFN_Mannequin (on SKM_UEFN_Mannequin),
   and RTG_UEFN_To_AshenMetaHuman in /Game/MetaHumans/Common/Rigs/.
2. Batch-retargets 27 curated Game Animation Sample locomotion & ragdoll optical mocap clips
   onto SK_Ashen_MetaHuman -> /Game/Art/Animations/JohnAshenSpire/Locomotion/ (A_John_*).
3. Builds RTG_Mixamo_To_AshenMetaHuman (IK_Mixamo_XBot -> IK_Ashen_MetaHuman) and batch-retargets
   our 24 vetted 1H Sword & Shield Pro Pack optical mocap clips directly onto 6'4" SK_Ashen_MetaHuman
   -> /Game/Art/Animations/JohnAshenSpire/Combat/ (A_John_Combat_*).
4. Builds UE 5.9 PoseSearchSchema (PSS_Ashen_Locomotion) + PoseSearchDatabase (PSD_Ashen_Locomotion)
   populated with the retargeted SK_Ashen_MetaHuman locomotion clips in
   /Game/Art/Animations/JohnAshenSpire/MotionMatching/.
5. Applies exact verified weapon_r_socket & shield_l_socket transforms onto MHC_JohnAshenSpire_Body.
"""
import json
import math
import os
import unreal

JOHN_BODY_PATH = "/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Body.MHC_JohnAshenSpire_Body"
JOHN_SKEL_PATH = "/Game/MetaHumans/Common/SK_Ashen_MetaHuman.SK_Ashen_MetaHuman"
UEFN_MESH_PATH = "/Game/Characters/UEFN_Mannequin/Meshes/SKM_UEFN_Mannequin.SKM_UEFN_Mannequin"
XBOT_MESH_PATH = "/Game/Art/Motion/MixamoSource/X_Bot.X_Bot"
XBOT_IKRIG_PATH = "/Game/Art/Characters/Mannequins/Rigs/IK_Mixamo_XBot.IK_Mixamo_XBot"

RIG_PKG = "/Game/MetaHumans/Common/Rigs"
OUT_LOCO_PKG = "/Game/Art/Animations/JohnAshenSpire/Locomotion"
OUT_COMBAT_PKG = "/Game/Art/Animations/JohnAshenSpire/Combat"
OUT_MM_PKG = "/Game/Art/Animations/JohnAshenSpire/MotionMatching"

OUT_JSON = r"e:\AshenSpire\Saved\QA\JohnAshenSpire\john_retarget_report.json"

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
report = {"steps": [], "locomotion": [], "combat": [], "motion_matching": {}, "errors": []}


def ensure_ikrig(name, skm):
    pkg = f"{RIG_PKG}/{name}"
    obj = f"{pkg}.{name}"
    rig = unreal.load_asset(obj) if eal.does_asset_exist(pkg) else None
    if not rig:
        eal.make_directory(RIG_PKG)
        rig = asset_tools.create_asset(name, RIG_PKG, unreal.IKRigDefinition, unreal.IKRigDefinitionFactory())
    ctrl = unreal.IKRigController.get_controller(rig)
    ctrl.set_skeletal_mesh(skm)
    ok = ctrl.apply_auto_generated_retarget_definition()
    chains = [str(c.chain_name) for c in ctrl.get_retarget_chains()]
    eal.save_asset(pkg, only_if_is_dirty=False)
    report["steps"].append(f"IKRig {name}: auto={ok}, root={ctrl.get_retarget_root()}, chains={len(chains)}")
    return rig


def ensure_retargeter(name, src_rig, dst_rig, copy_source_root=False):
    pkg = f"{RIG_PKG}/{name}"
    obj = f"{pkg}.{name}"
    rtg = unreal.load_asset(obj) if eal.does_asset_exist(pkg) else None
    if not rtg:
        eal.make_directory(RIG_PKG)
        rtg = asset_tools.create_asset(name, RIG_PKG, unreal.IKRetargeter, unreal.IKRetargetFactory())
    ctrl = unreal.IKRetargeterController.get_controller(rtg)
    if hasattr(ctrl, "remove_all_ops"):
        ctrl.remove_all_ops()
    ctrl.set_ik_rig(unreal.RetargetSourceOrTarget.SOURCE, src_rig)
    ctrl.set_ik_rig(unreal.RetargetSourceOrTarget.TARGET, dst_rig)
    ctrl.add_default_ops()
    ctrl.assign_ik_rig_to_all_ops(unreal.RetargetSourceOrTarget.SOURCE, src_rig)
    ctrl.assign_ik_rig_to_all_ops(unreal.RetargetSourceOrTarget.TARGET, dst_rig)
    ctrl.auto_map_chains(unreal.AutoMapChainType.FUZZY, True)
    ctrl.auto_align_all_bones(unreal.RetargetSourceOrTarget.TARGET)

    rm_configured = False
    for i in range(ctrl.get_num_retarget_ops()):
        oname = str(ctrl.get_op_name(i))
        if "Root Motion" in oname:
            op_ctrl = ctrl.get_op_controller(i)
            if op_ctrl and hasattr(op_ctrl, "get_settings"):
                s = op_ctrl.get_settings()
                rms_cur = s.get_editor_property("root_motion_source")
                rms_enum = type(rms_cur)
                rms_vals = [k for k in dir(rms_enum) if k.isupper()]
                rhs_cur = s.get_editor_property("root_height_source")
                rhs_enum = type(rhs_cur)
                rhs_vals = [k for k in dir(rhs_enum) if k.isupper()]

                if copy_source_root:
                    src_key = next((k for k in rms_vals if "COPY" in k or "SOURCE" in k), None)
                    if src_key:
                        s.set_editor_property("root_motion_source", getattr(rms_enum, src_key))
                else:
                    gen_key = next((k for k in rms_vals if "PELVIS" in k or "GENERATE" in k), None)
                    if gen_key:
                        s.set_editor_property("root_motion_source", getattr(rms_enum, gen_key))

                gnd_key = next((k for k in rhs_vals if "GROUND" in k or "SNAP" in k), None)
                if gnd_key:
                    s.set_editor_property("root_height_source", getattr(rhs_enum, gnd_key))

                for prop, val in (
                    ("target_root_bone", "root"),
                    ("target_pelvis_bone", "pelvis"),
                    ("rotate_with_pelvis", False),
                    ("maintain_offset_from_pelvis", True),
                ):
                    try:
                        s.set_editor_property(prop, val)
                    except Exception:
                        pass
                op_ctrl.set_settings(s)
                rm_configured = True
                break

    eal.save_asset(pkg, only_if_is_dirty=False)
    report["steps"].append(f"RTG {name}: ops={ctrl.get_num_retarget_ops()}, copy_src_root={copy_source_root}, rm={rm_configured}")
    return rtg


def build_pose_search_db(john_skel, loco_anims):
    """Build UE 5.9 UPoseSearchSchema + UPoseSearchDatabase for SK_Ashen_MetaHuman locomotion."""
    eal.make_directory(OUT_MM_PKG)
    schema_pkg = f"{OUT_MM_PKG}/PSS_Ashen_Locomotion"
    db_pkg = f"{OUT_MM_PKG}/PSD_Ashen_Locomotion"

    try:
        schema = unreal.load_asset(schema_pkg) if eal.does_asset_exist(schema_pkg) else None
        if not schema and hasattr(unreal, "PoseSearchSchema"):
            factory = unreal.PoseSearchSchemaFactory() if hasattr(unreal, "PoseSearchSchemaFactory") else None
            if factory:
                schema = asset_tools.create_asset("PSS_Ashen_Locomotion", OUT_MM_PKG, unreal.PoseSearchSchema, factory)
        if schema:
            for prop in ("skeleton",):
                try:
                    schema.set_editor_property(prop, john_skel)
                except Exception:
                    pass
            eal.save_loaded_asset(schema, only_if_is_dirty=False)
            report["motion_matching"]["schema"] = schema.get_path_name()

        db = unreal.load_asset(db_pkg) if eal.does_asset_exist(db_pkg) else None
        if not db and hasattr(unreal, "PoseSearchDatabase"):
            factory = unreal.PoseSearchDatabaseFactory() if hasattr(unreal, "PoseSearchDatabaseFactory") else None
            if factory:
                db = asset_tools.create_asset("PSD_Ashen_Locomotion", OUT_MM_PKG, unreal.PoseSearchDatabase, factory)
        if db:
            if schema:
                try:
                    db.set_editor_property("schema", schema)
                except Exception as ex:
                    report["motion_matching"]["schema_warn"] = str(ex)
            # Populate animation assets into PoseSearchDatabase if Python exposes add_animation / animation_assets
            added = 0
            if hasattr(db, "add_animation"):
                for a in loco_anims:
                    if "Loop" in a.get_name():
                        try:
                            db.add_animation(a)
                            added += 1
                        except Exception:
                            pass
            elif hasattr(unreal, "PoseSearchDatabaseSequence"):
                try:
                    entries = []
                    for a in loco_anims:
                        if "Loop" in a.get_name():
                            seq_entry = unreal.PoseSearchDatabaseSequence()
                            seq_entry.set_editor_property("sequence", a)
                            entries.append(seq_entry)
                    if entries:
                        db.set_editor_property("animation_assets", entries)
                        added = len(entries)
                except Exception as ex:
                    report["motion_matching"]["populate_warn"] = str(ex)
            eal.save_loaded_asset(db, only_if_is_dirty=False)
            report["motion_matching"]["database"] = db.get_path_name()
            report["motion_matching"]["indexed_loops"] = added
    except Exception as ex:
        report["motion_matching"]["error"] = str(ex)


def calibrate_john_weapon_sockets(john_body_skm):
    """Install verified Manny-contract weapon_r_socket (hand_r) and shield_l_socket (lowerarm_l) onto John Body."""
    ang = math.radians(22.0)
    ca, sa = math.cos(ang), math.sin(ang)
    wep_rot = unreal.MathLibrary.make_rotation_from_axes(
        unreal.Vector(-ca, 0.0, -sa),
        unreal.Vector(0.0, -1.0, 0.0),
        unreal.Vector(-sa, 0.0, ca),
    )
    sh_rot = unreal.MathLibrary.make_rotation_from_axes(
        unreal.Vector(1.0, 0.0, 0.0),
        unreal.Vector(0.0, 0.0, -1.0),
        unreal.Vector(0.0, 1.0, 0.0),
    )
    ok_w = unreal.AshenPillar2AssetBuilder.upsert_skeletal_mesh_socket(
        john_body_skm, "weapon_r_socket", "hand_r",
        unreal.Vector(-8.6, 2.2, 0.2), wep_rot, unreal.Vector(1.0, 1.0, 1.0),
    )
    ok_s = unreal.AshenPillar2AssetBuilder.upsert_skeletal_mesh_socket(
        john_body_skm, "shield_l_socket", "lowerarm_l",
        unreal.Vector(13.2, 0.0, 7.8), sh_rot, unreal.Vector(1.0, 1.0, 1.0),
    )
    eal.save_loaded_asset(john_body_skm, only_if_is_dirty=False)
    report["steps"].append(f"John weapon/shield sockets calibrated: weapon={ok_w}, shield={ok_s}")


def main():
    os.makedirs(os.path.dirname(OUT_JSON), exist_ok=True)

    john_skm = unreal.load_asset(JOHN_BODY_PATH)
    john_skel = unreal.load_asset(JOHN_SKEL_PATH)
    uefn_skm = unreal.load_asset(UEFN_MESH_PATH)
    xbot_skm = unreal.load_asset(XBOT_MESH_PATH)

    if not john_skm or not john_skel:
        raise RuntimeError(f"Missing John body or skeleton: {JOHN_BODY_PATH}")
    if not uefn_skm:
        raise RuntimeError(f"Missing UEFN Mannequin mesh: {UEFN_MESH_PATH}")

    # 1. Build IKRigs
    john_rig = ensure_ikrig("IK_Ashen_MetaHuman", john_skm)
    uefn_rig = ensure_ikrig("IK_UEFN_Mannequin", uefn_skm)
    rtg_uefn_to_john = ensure_retargeter("RTG_UEFN_To_AshenMetaHuman", uefn_rig, john_rig, copy_source_root=True)

    # 2. Collect all copied GameAnimationSample AnimSequences under /Game/Characters/UEFN_Mannequin/Animations
    uefn_anim_assets = []
    for ap in sorted(eal.list_assets("/Game/Characters/UEFN_Mannequin/Animations", recursive=True)):
        ad = eal.find_asset_data(ap)
        if ad and ad.is_valid():
            obj = ad.get_asset()
            if isinstance(obj, unreal.AnimSequence):
                uefn_anim_assets.append(ad)
    report["steps"].append(f"Found {len(uefn_anim_assets)} GameAnimationSample UEFN AnimSequences")

    eal.make_directory(OUT_LOCO_PKG)
    retargeted_loco = unreal.IKRetargetBatchOperation.duplicate_and_retarget(
        assets_to_retarget=uefn_anim_assets,
        source_mesh=uefn_skm,
        target_mesh=john_skm,
        ik_retarget_asset=rtg_uefn_to_john,
        search="M_",
        replace="A_John_",
        prefix="",
        suffix="",
        target_path=OUT_LOCO_PKG,
        use_source_path=False,
        include_referenced_assets=False,
        overwrite_existing_files=True,
    )

    loco_objs = []
    for ad in retargeted_loco:
        anim = ad.get_asset()
        if isinstance(anim, unreal.AnimSequence):
            aname = anim.get_name()
            is_rm_action = ("Turn_" in aname) or ("ragdoll_getup" in aname.lower())
            want_lock = not is_rm_action
            want_rm = is_rm_action
            try:
                anim.set_editor_property("force_root_lock", want_lock)
                anim.set_editor_property("enable_root_motion", want_rm)
            except Exception as ex:
                report["errors"].append(f"LocoFlag {aname}: {ex}")
            eal.save_loaded_asset(anim, only_if_is_dirty=False)
            loco_objs.append(anim)
            report["locomotion"].append({
                "name": aname,
                "path": anim.get_path_name(),
                "duration_s": round(float(anim.get_play_length()), 3),
                "force_root_lock": want_lock,
                "enable_root_motion": want_rm,
            })

    # 3. Build PoseSearch Motion Matching Schema + Database for SK_Ashen_MetaHuman
    build_pose_search_db(john_skel, loco_objs)

    # 4. Retarget vetted Mixamo 1H Sword & Shield Pro Pack directly onto 6'4" SK_Ashen_MetaHuman
    if xbot_skm:
        xbot_rig = unreal.load_asset(XBOT_IKRIG_PATH)
        if not xbot_rig:
            xbot_rig = ensure_ikrig("IK_Mixamo_XBot", xbot_skm)
        rtg_mix_to_john = ensure_retargeter("RTG_Mixamo_To_AshenMetaHuman", xbot_rig, john_rig, copy_source_root=False)

        mx_anim_datas = []
        for ap in sorted(eal.list_assets("/Game/Art/Motion/MixamoSource/Anims", recursive=True)):
            ad = eal.find_asset_data(ap)
            if ad and ad.is_valid():
                obj = ad.get_asset()
                if isinstance(obj, unreal.AnimSequence):
                    mx_anim_datas.append(ad)
        report["steps"].append(f"Found {len(mx_anim_datas)} Mixamo 1H Sword&Shield AnimSequences")

        eal.make_directory(OUT_COMBAT_PKG)
        retargeted_combat = unreal.IKRetargetBatchOperation.duplicate_and_retarget(
            assets_to_retarget=mx_anim_datas,
            source_mesh=xbot_skm,
            target_mesh=john_skm,
            ik_retarget_asset=rtg_mix_to_john,
            search="MX_",
            replace="A_John_Combat_",
            prefix="",
            suffix="",
            target_path=OUT_COMBAT_PKG,
            use_source_path=False,
            include_referenced_assets=False,
            overwrite_existing_files=True,
        )

        rm_combat = {"A_John_Combat_Slash_01", "A_John_Combat_Slash_03", "A_John_Combat_Slash_05", "A_John_Combat_Attack_04"}
        lock_combat = {
            "A_John_Combat_Idle_01", "A_John_Combat_Idle_02", "A_John_Combat_Idle_03", "A_John_Combat_Idle_04",
            "A_John_Combat_Walk_01", "A_John_Combat_Walk_02", "A_John_Combat_Run_01", "A_John_Combat_Strafe_01",
            "A_John_Combat_BlockIdle", "A_John_Combat_Block_01",
        }
        for ad in retargeted_combat:
            anim = ad.get_asset()
            if isinstance(anim, unreal.AnimSequence):
                aname = anim.get_name()
                want_lock = aname in lock_combat
                want_rm = aname in rm_combat
                try:
                    anim.set_editor_property("force_root_lock", want_lock)
                    anim.set_editor_property("enable_root_motion", want_rm)
                except Exception as ex:
                    report["errors"].append(f"CombatFlag {aname}: {ex}")
                eal.save_loaded_asset(anim, only_if_is_dirty=False)
                report["combat"].append({
                    "name": aname,
                    "path": anim.get_path_name(),
                    "duration_s": round(float(anim.get_play_length()), 3),
                    "force_root_lock": want_lock,
                    "enable_root_motion": want_rm,
                })

    # 5. Calibrate weapon_r_socket & shield_l_socket on MHC_JohnAshenSpire_Body
    calibrate_john_weapon_sockets(john_skm)

    with open(OUT_JSON, "w", encoding="utf-8") as f:
        json.dump(report, f, indent=2)
    unreal.log(f"JOHN_RETARGET_DONE loco={len(report['locomotion'])} combat={len(report['combat'])}")


if __name__ == "__main__":
    main()
