# Claude note — 1P sword reads as "holding it to inspect" (Hayden PIE 2026-12-06)

Hayden: finger squeeze is "definitely better", but the sword still looks presented for inspection, not held ready (VT2 ref).

## What the screenshot shows (vs VT2 ref)
| | Ours now | VT2 |
|---|---|---|
| Which side of the hand faces the camera | fingers/palm side curl toward the camera | back of the fist/knuckles; fingers hidden behind the grip |
| Grip in hand | hilt lies across the finger pads, at the edge of the fist | hilt buried in the fist, diagonal from index knuckle to heel of palm |
| Blade lean | top leans outward (right, `RightBladeUpCam.Y = +0.46`) | top leans in toward screen centre |
| Blade facing | flat of blade + hilt profile toward camera | edge toward the enemy, flat seen at a glancing angle |
| Hand on screen | whole hand visible, mid-right | fist half off the bottom-right edge |

## Suggested changes (data first, `FAshen1PGuardPose`)
1. Rotate the hand so the palm faces away from the camera: edge toward forward/target, flat faced sideways.
   Start from `RightBladeEdgeCam ≈ (0.9, 0.2, -0.35)` (normalise; keep orthogonal to Up).
2. Lean the blade top inward: `RightBladeUpCam ≈ (0.25, -0.20, 0.95)`.
3. Drop/push the idle target so the fist sits half off the bottom-right edge: `RightHandIdleTargetCm` ~5 cm lower and ~3 cm further right.
4. Socket depth: if the hilt still sits on the finger pads after 1–3, move `weapon_r_socket` ~1–1.5 cm toward the palm
   (via `socket_contract.json` + `ue5_apply_socket_contract.py` only). The contact solve then closes the fingers around it.

## Make it measurable (so this stops being taste ping-pong)
Add to `A0GripAndReadability`, idle + block, 1P camera:
- `palm_facing_cam` = dot(palm normal, direction palm→camera). The inspect look is > 0; the target is < −0.3.
- `blade_lean_inward` = sign of the blade-up vector's screen-space X (top moves toward the screen centre): must be inward.
- `grip_depth_cm` = distance from the palm centre (mid `middle_metacarpal_r`) to the grip axis; report it, gate later.
Then one still per change for Hayden. Two-attempt cap applies. If it still reads as "inspect" after that, the clip pose
itself is the limit and high-guard idle mocap (A2) is the fix.

## Correction (Claude, 2026-12-05, after Hayden's PIE shot of attempt 1)
Attempt 1 (`2fcb1c2`) followed the table above and was wrong on two rows. The VT2 ref shows:
- **Blade facing:** flat + crossguard toward the camera (crossguard runs across the screen), not edge-on. Edge-forward made the blade a thin pole.
- **Blade lean:** top leans **out**, exiting the right edge ~25–35% from the top, not inward. Inward made it cross the view.
- **Hand:** gauntlet in the bottom-right corner, on screen; forearm comes from lower-left (back of fist toward camera).
Attempt 2 (data only): `RightBladeUpCam (0.10,0.35,0.93)`, `RightBladeEdgeCam (0.25,0.90,-0.36)`,
`RightHandIdleTargetCm (34,27,-15)`, `RightElbowPoleCamCm (5,22,-60)`. Expected: `palm_facing_cam ≈ -0.4`,
`blade_lean_inward = 0`. This is the 2nd attempt: if Hayden still rejects it, stop and go to an authored idle pose.
