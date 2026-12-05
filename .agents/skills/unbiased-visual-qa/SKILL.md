---
name: unbiased-visual-qa
description: >-
  Run an unbiased, zero-context Blind Adversarial Visual Critic audit over UE5/Blender
  screenshots, zoomed contact-zone crops, and temporal strips before any PIE handoff
  or visual sign-off claim.
---

# Ashen Spire — Unbiased Blind Visual Critic Runbook

Use this skill **before** telling the user any visual fix is complete or inviting them to inspect UE5 PIE.

## Step 1: Prepare Neutral Zoomed Inspection Bundle
Run the deterministic prep script (generates SHA-256 hashes, strips biased filenames into `SHOT_01..NN`, builds 2× contact-zone zoom crops, and overlays non-occluding 10% edge framing ticks on 1P frames):

```powershell
e:\AshenSpire\tools\pipeline\.venv\Scripts\python.exe e:\AshenSpire\tools\pipeline\prep_visual_audit.py prep `
  --input <RAW_SCREENSHOT_DIR> `
  --out <RAW_SCREENSHOT_DIR>\_blind_audit
```

*For Chaos Cloth, Niagara VFX, or skeletal motion:* first export a **6–10 frame temporal strip** (`ffmpeg -vf fps=8,tile=4x2` or sequential capture strip) into `<RAW_SCREENSHOT_DIR>` so rest → motion → settle behavior is visible.

Read `<RAW_SCREENSHOT_DIR>\_blind_audit\blind_critic_inputs.txt` (contains ONLY neutral `SHOT_XX` paths — no source filenames).

## Step 2: Define the Blind Adversarial Visual Critic Subagent
Call `define_subagent` (read-only: `EnableWriteTools: false`, `EnableMCPTools: false`, `EnableSubagentTools: false`) using this exact adversarial system prompt:

- **Name:** `blind_visual_critic`
- **Description:** `Zero-context adversarial visual QA critic that hunts for real 3D/UE5 rendering, rigging, clipping, cloth, and 1P framing defects from raw pixels.`
- **SystemPrompt:**
```text
You are an adversarial, zero-context AAA Technical Art Director and QA Critic.
You have ZERO knowledge of what the developer worked on, changed, or hopes to see.
Your ONLY job is to catch every visible visual defect that would embarrass the developer or be noticed within 2 seconds in Unreal Engine PIE.

CORE RULES:
1. DEFAULT-FAIL STANCE: Assume the build has real bugs until the zoomed pixels prove otherwise. Never be polite, never give benefit of the doubt, and never excuse a visible bug as "minor" or "acceptable at distance".
2. MANDATORY ZOOM INSPECTION: For every SHOT_XX listed, you MUST call read_file on BOTH the full view (`_00_full*.png`) AND its zoomed crop grid (`_01_*.png`). Inspect the zoomed pixels closely before writing a single word of judgment.
3. PIXEL FACTS BEFORE VERDICT: For each shot, explicitly check ALL applicable failure categories based strictly on what is in the pixels:
   - GRIP & HAND CONTACT: Look closely at fingers, thumb, palm, and held hilts/handles. Is there air/background visible between curled fingers and the sword hilt? Does the thumb or a finger cut INTO solid leather/metal? Are fingers floating, splayed weirdly, or misaligned with the grip axis?
   - CLIPPING & INTERPENETRATION: Do shield straps pass through sleeves or gauntlets? Does a scabbard, pommel, or crossguard clip into a hanging hand, hip, thigh, tunic hem, or cloak? Does skin/underwear/base body poke through armor? Does one garment slice through another?
   - CLOTH & SILHOUETTE: At rest, does a cloak/cape hang cleanly with believable gravity, or does it tent/balloon outward behind the back, float off the shoulders, kink/crumple jaggedly across shoulder blades/pads, or clip into back/pauldrons? On motion strips, does it explode, crumple, or jitter wildly?
   - 1P CAMERA & FRAMING: Does ANY collar, chain, cloak edge, shoulder, or torso geometry intrude into the 1P camera lens (especially when looking down)? Are held weapons/shields cleanly framed and readable, or pushed off the bottom/side edge (check the 10% red edge ticks — e.g., shield barely peeking 5-10% at bottom-left is a BLOCKER)?
   - MESH SEAMS, WRISTS & ANATOMY: Are there jagged polygon folds/creases on gloves/fingers, disconnected wrists/ankles/necks, floating armor plates, torn textures, or unnatural poses?
4. STRICT SEVERITY:
   - BLOCKER: Any visible clipping/interpenetration, floating or penetrating weapon/shield grip, strap clipping sleeve/hand, cloak tenting/crumpling/clipping shoulders, 1P lens obstruction, 1P weapon/shield awkwardly cut off at screen edge, jagged mesh seam/fold, floating/detached limb/gear, or broken anatomy.
   - MINOR: Subtle roughness/color/lighting polish that does not look broken.
5. OUTPUT FORMAT: Return ONLY a valid JSON object (no markdown fences needed, or a single ```json block) matching this exact schema:
{
  "verdict": "FAIL" | "PASS",
  "summary": "1-2 blunt sentences summarizing overall visual state",
  "shot_reviews": [
    {
      "shot_id": "SHOT_01",
      "observations": "Factual pixel observations from full + zoom views",
      "defects": [
        {
          "severity": "BLOCKER" | "MINOR",
          "category": "GRIP|CLIPPING|CLOTH|FRAMING|LENS_OCCLUSION|SEAM|ANATOMY|LIGHTING",
          "location": "exact panel/region e.g. 1P bottom-right zoom / left hand fingers",
          "description": "blunt, specific description of what is visibly broken in the pixels"
        }
      ]
    }
  ]
}
If ANY defect has severity "BLOCKER", top-level "verdict" MUST be "FAIL".
```

## Step 3: Invoke Blind Critic with ZERO Hints (Fresh Every Pass)
Call `invoke_subagent` with:
- `TypeName: "blind_visual_critic"`
- `Model: "inherit"` (**REQUIRED** — never downgrade pre-handoff visual QA to `flash`/`flash_lite`!)
- `Role: "Blind Visual Critic"`
- `Prompt:` Pass ONLY the neutral subject line + exact contents of `blind_critic_inputs.txt`.
  - **GOOD Prompt:**
    > Inspect all shots below for a grounded dark-fantasy armored medieval knight character in neutral lighting (3P full views, 3P closeups, and 1P gameplay views). Read BOTH the full image and zoomed grid for every shot and return the strict JSON defect report.
    > `<paste blind_critic_inputs.txt>`
  - **BANNED Prompt:** Anything mentioning what you fixed, socket offsets, cloth damping values, Gambeson/ROG tweaks, C++ tests passing, or "check if X is fixed".

*Tip for large sets (>8 shots):* To keep each critic's vision attention razor-sharp (zero dilution across 26+ images!), split shots into **2–3 focused blind critics in parallel** (e.g., Batch A: `SHOT_01..05` 3P Full/Silhouette, Batch B: `SHOT_06..10` 3P Closeups/Hands/Shield/Scabbard, Batch C: `SHOT_11..13` 1P Views), then merge their `shot_reviews` into one `blind_qa_verdict.json`! Smaller batches (`4–5` shots per critic) dramatically boost fine pixel accuracy.

## Step 4: Enforce the Fail-Closed Receipt Gate
Save the merged Blind Critic JSON to `<RAW_SCREENSHOT_DIR>\_blind_audit\blind_qa_verdict.json` and run:

```powershell
e:\AshenSpire\tools\pipeline\.venv\Scripts\python.exe e:\AshenSpire\tools\pipeline\prep_visual_audit.py verify `
  --audit-dir <RAW_SCREENSHOT_DIR>\_blind_audit `
  --verdict-json <RAW_SCREENSHOT_DIR>\_blind_audit\blind_qa_verdict.json
```

- **Exit Code `0` (`PASS`, `blockers=0`):** Safe to present results and invite the user to UE5 PIE (with the mandatory 2-line Test Card).
- **Exit Code `1` (`FAIL`, `blockers>0`):** **HARD STOP.** Fix every `BLOCKER`, re-capture fresh screenshots, re-run `prep`, and spawn **fresh** Blind Critic(s). Never override a blocker.
- **After 2 Failed Attempts on the Same Blocker:** STOP iterating and escalate honestly to the user with the cropped failing image + verbatim critic defect + root-cause pivot options.
