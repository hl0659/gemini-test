# Review Build: manifest, package, shortcut

For the Review Build worker (John's step). Hayden double-clicks **Ashen Spire Review** on the desktop, which opens the
review hub. Keys **1-9** open a station, key **0** returns to the hub, and **I** hides or shows the card. Each station shows what to judge on screen.

## 1. Write the manifest: `Config/Review/review_manifest.json`
Rewrite it for every build. Up to 9 stations; station N is key N.

```json
{
  "schema_version": 1,
  "build": "2026-12-15 Review Build (dev @ abc1234)",
  "stations": [
    {
      "id": "goblin_pack",                       // a-z 0-9 _ - ; unique
      "title": "Goblin pack of 8",               // shown in the hub list and as the station heading
      "map": "/Game/Maps/L_CreatureArena",       // must exist as Content/Maps/<name>.umap; not the hub map
      "lookdev_preset": "Floor1_MoodB_SubterraneanDungeon",   // optional; map must hold an AAshenLookDevRig
      "viewpoint": { "lookdev": "Chamber Torchlight" },       // optional; or {"location":[x,y,z],"rotation":[pitch,yaw,roll]}
      "spawner": { "function": "StartLiveGoblinPack", "args": [8, 1337] },  // optional
      "probe": { "duration_s": 10, "min_creatures": 8, "min_moved_cm": 300, "engage_cm": 450, "min_attacks": 1,
                 "floor_tolerance_cm": 20, "max_pitch_deg": 35, "min_head_height_cm": 30, "min_sound_events": 0 },  // creature stations
      "judge_only": ["How the pack closes in"],  // required, at least 1 line
      "known_broken": ["Goblin anims are placeholder"],       // required list, may be []
      "notes": "LMB attack, RMB block."          // optional, one line
    }
  ]
}
```
(Real JSON has no `//` comments; the sample in the repo is valid.)
- **Spawners:** only names in `AllowedSpawners` under `[/Script/AshenWorld.AshenReviewSubsystem]` in
  `Config/DefaultGame.ini`. Today these are `StartLive1v1Duel`, `StartLive1v3Party`, `StartLiveGoblinPreview` (one arg, 0/1)
  and `StartLiveGoblinPack` (pack size, seed). Each is a public UFUNCTION on `AAshenTestRoomGameMode`, so use them only on
  maps with that GameMode: `L_CreatureArena` (empty 40 m arena, built by `tools/ue5_build_creature_arena.py`; use it for
  creature stations) or `L_CombatTestRoom`. Adding a name to the allow-list is a code-lane change (Kael).
- **Matched environments:** never judge an exterior or open-sky mood inside a dungeon map, so don't put the `Floor1_MoodA_*`
  presets on `L_DungeonGym` (AGENTS.md, Review Build rule).
- **Lookdev:** preset ids come from `Config/LookDev/Floor1_ArtDirection_Presets.json`. The viewpoint names are
  `Chamber Torchlight`, `16m Backlit Corridor` and `Neutral 6500K Studio`. Only `L_DungeonGym` has the rig.
- **Probe (every creature station):** all keys required. Sampled for `duration_s` after READY: every enemy must move
  `min_moved_cm`, get within `engage_cm` of the idle player (casters: within their `RangedCastMaxCm`) or start an attack,
  start on the navmesh, and stay grounded (capsule vs floor trace, mesh pitch/roll, head bone above the floor); the station
  needs `min_attacks` attacks in total and `min_sound_events` played sounds (0 = off). Thresholds are lane-gate numbers.
- **Validate before packaging:** `python tools/review_manifest.py` must print `[REVIEW_MANIFEST] OK`. CI runs it too.

## 2. Package
`powershell -NoProfile -ExecutionPolicy Bypass -File tools\package_review_build.ps1`
- Leave out `-Maps`. The map list is every station map plus `HubMap` (`/Game/Maps/L_ReviewHub`), so the manifest is
  the one source. A new map in the manifest gets cooked automatically.
- The script stops before building (exit 2) if the manifest is invalid, or if Hayden has the current build open.
- On success it swaps the build into `ASHEN_REVIEW_DIR`, keeping the old one in `Previous`. It also sets the shortcut
  target to `AshenSpire.exe /Game/Maps/L_ReviewHub -ReviewHub`.

## 3. What the shortcut does
- `-ReviewHub` turns on `UAshenReviewSubsystem`. Without it, normal play never sees the hub.
- The hub lists the stations. A key loads that station's map, then applies its preset, viewpoint and spawner after the
  pawn spawns. On lookdev stations the rival AI is frozen. The panel on the right shows the title, the **Judge ONLY** lines and the **Known broken** lines.
- Setup problems (for example, a missing rig) are shown in red on the panel and logged as `Error:` lines.

## 4. Checking a build unattended (no window)
**Launch check (required before a build goes to Hayden):**
`powershell -NoProfile -ExecutionPolicy Bypass -File tools\review_probe_check.ps1 -ExePath <build>\AshenSpire.exe`
- Opens every station hidden and offscreen, one at a time (`Start-AshenPackagedGame`), with `-ReviewProbe` on probe stations.
- A station passes only with `READY ... (0 problem(s))`, no `Error:` line and, on probe stations, `REVIEW_PROBE station=<id> pass=1`
  plus `ReviewProbe_<id>.json` next to the log. READY alone is not a pass: Review Build #2 had READY and 0 errors while
  every goblin stood still. Exit 1 on any failed station. Output: `Saved\QA\ReviewProbe\<nn>_<id>\`.
- `-FramesStations 1,2 -FramesView inspect` also saves a PNG every 0.1 s of the probe from a fixed external camera
  (`-FramesView 1p` = gameplay camera); turn them into an mp4 with ffmpeg.

**Single station by hand:** `AshenSpire.exe /Game/Maps/L_ReviewHub -ReviewHub -ReviewAutoStation=N -ReviewShot=<abs path>.png
-RenderOffscreen -unattended -nosplash -log`
- Add `-ReviewAutoHide` to press I (hide the card) before the shot, `-ReviewProbe` to run the station's probe.
- This presses key N once from the hub and saves one screenshot with the UI about 4 s after the station is ready.
- Leave out `-ReviewAutoStation` for a hub shot. Grep the log for `[ReviewHub] READY` (it includes the load time) and for `Error:`.
