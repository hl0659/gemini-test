# Asset Sources

Source files a rebuild depends on that are **not in git** (Hayden decision 2026-12-06: they may stay on Hayden's PC).
`tools/check_repo.py` fails if a file referenced by `GearCatalog.json` / `socket_contract.json` is neither in git nor
listed here in backticks. Paths are relative to the repo root on Hayden's PC (folders are gitignored).

| File | Kind | Made by / from | Used by | Licence | Approved |
|---|---|---|---|---|---|
| `ArtSource/Exports/SM_StarterGambeson_Meshy.fbx` | source mesh | Meshy (task id: unrecorded) | `onboard_gear.py` (`Meshy_Gambeson`) | Meshy terms, non-commercial | — |
| `ArtSource/Meshy/starter_gambeson_v1/SKM_Gear_Meshy_Gambeson_John.fbx` | generated | `onboard_gear.py` `meshy_upper` | `ue5_sync_gear_catalog.py` import | derived | — |
| `ArtSource/Gear/Starter/SKM_Gear_Starter_Trousers_John.fbx` | generated | `onboard_gear.py` `native_trousers` | UE import | derived | — |
| `ArtSource/ROG_Starter/RawFBX/ROG_Boots_Medium.fbx` | source mesh | origin unrecorded (temporary boots) | `onboard_gear.py` (`Starter_Boots`) | **unknown — check** | — |
| `ArtSource/Gear/Starter/SKM_Gear_Starter_Boots_John.fbx` | generated | `onboard_gear.py` `rigid_boots` | UE import | derived | — |
| `ArtSource/Gear/Starter/SKM_Gear_Starter_Gloves_John.fbx` | generated | `onboard_gear.py` `native_gauntlets` | UE import | derived | — |
| `ArtSource/Gear/SKM_Gear_StarterBelt_John.fbx` | generated | `onboard_gear.py` `native_belt` | UE import | derived | — |
| `ArtSource/Characters/MasterRig/Ashen_MasterMale_Mannequin.blend` | source rig | origin unrecorded | `socket_contract.json` master mannequin | unknown | — |

Gaps to fill on the PC lane (not blocking): Meshy task id for the gambeson, origin + licence of `ROG_Boots_Medium.fbx`
and the master mannequin `.blend`, and whether the John base body FBX
(`ArtSource/Characters/JohnAshenSpire/MHC_JohnAshenSpire_Body.fbx`, used by `tools/blender/build_mutable_clip_hulls.py`)
can be re-exported from UE.
