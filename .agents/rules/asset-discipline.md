# Ashen Spire — Asset Guardrails

1. **No Unapproved Assets:** Never sculpt, generate, recolor, or import any player-visible 3D mesh, armor piece, weapon, or character variant unless explicitly approved by the user.
2. **Shared Player / Rival Gear:** Rival Climbers only wear/wield real shared Gear Assets usable by the player—never throwaway enemy-only props.
3. **Tool Boundary:** `Forma-Pipe` is strictly for hard-surface geometry (blades, hardware, modular architecture, furniture)—never draped cloth, organic armor, or creatures.
4. **One Asset at a Time:** Verify one hero asset cleanly in live UE 5.9 PIE with the user before batching more.
5. **One Data-Driven Pipeline:** All modular armor onboards through `Config/Equipment/GearCatalog.json` → `tools/blender/onboard_gear.py` → `tools/ue5_sync_gear_catalog.py`. Never add per-item hack scripts or band-aids onto broken third-party meshes; delete abandoned scripts immediately.
6. **Human Visual Sign-Off:** `ashen_normalize_qa.py` only checks mechanical hygiene (bounds, UVs, weights, naming) and blocks FBX export on failure. Visual quality is signed off only by the user in live PIE.
