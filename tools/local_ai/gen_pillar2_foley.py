#!/usr/bin/env python3
"""
Ashen Spire — Stage 2 Pillar 2 Batch Foley Generator (Local RTX 4080 TangoFlux, $0)
-----------------------------------------------------------------------------------
Loads TangoFlux ONCE on CUDA and generates 8 normalized 44.1 kHz `.wav` clips into
`ArtSource/Audio/Combat/` for UE 5.8 MetaSounds randomization & ambience:
  - Variation B clips: Swing_Light_02, Swing_Heavy_02, Hit_Armor_02, Hit_Flesh_02, Footstep_Stone_02
  - New Pillar 2 clips: Weapon_Inspect, Idle_Fidget, Brazier_FireLoop (seamless crossfaded loop)
"""

import sys
from pathlib import Path
import numpy as np
import soundfile as sf
import torch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))  # tools/
from ashen_paths import local_ai_repos  # noqa: E402  (ASHEN_LOCAL_AI_REPOS env var)

REPOS_ROOT = local_ai_repos()
sys.path.insert(0, str(REPOS_ROOT / "tangoflux"))
from tangoflux import TangoFluxInference
import os
_REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))  # repo root, resolved from this file

OUT_DIR = Path(os.path.join(_REPO, "ArtSource", "Audio", "Combat"))
OUT_DIR.mkdir(parents=True, exist_ok=True)

CLIPS = [
    ("SFX_Swing_Light_02.wav", 2, 101, False,
     "crisp fast medieval steel sword slicing through air, tight metallic whoosh, dry close foley"),
    ("SFX_Swing_Heavy_02.wav", 2, 202, False,
     "heavy two-handed steel greatsword powerful deep air cleave whoosh, weighty medieval combat foley"),
    ("SFX_Hit_Armor_02.wav", 2, 303, False,
     "steel longsword striking medieval iron plate armor, sharp metallic clang impact sparks, dry dungeon acoustics"),
    ("SFX_Hit_Flesh_02.wav", 2, 404, False,
     "heavy medieval blade slashing through leather and flesh, wet punchy melee impact thud, realistic dark fantasy foley"),
    ("SFX_Footstep_Stone_02.wav", 1, 505, False,
     "single armored leather boot footstep on damp medieval dungeon stone flagstone floor, crisp grit"),
    ("SFX_Weapon_Inspect.wav", 3, 606, False,
     "medieval steel sword twirling in leather gloved hand, swift metallic blade flourish whoosh followed by crisp leather grip catch and soft steel ring"),
    ("SFX_Idle_Fidget.wav", 2, 707, False,
     "subtle medieval knight armor leather strap creak and faint iron plate shift, quiet close-up foley"),
    ("SFX_Brazier_FireLoop.wav", 6, 808, True,
     "steady crackling fire burning in an iron dungeon brazier, warm wood embers popping softly, seamless ambient fire loop, no music"),
]


def trim_and_normalize(wav: np.ndarray, sr: int = 44100, make_loop: bool = False) -> np.ndarray:
    if wav.ndim == 2 and wav.shape[0] <= 2:
        wav = wav.T
    if wav.ndim == 2:
        wav = wav.mean(axis=1)
    wav = wav.astype(np.float32)
    wav -= float(np.mean(wav))
    peak = float(np.max(np.abs(wav)))
    if peak > 1e-5:
        wav = wav * (0.88 / peak)

    if make_loop:
        # Seamless 0.45s equal-power crossfade loop
        fade_n = min(int(0.45 * sr), len(wav) // 4)
        if fade_n > 100:
            body = wav[:-fade_n].copy()
            tail = wav[-fade_n:]
            t = np.linspace(0.0, 1.0, fade_n, dtype=np.float32)
            fade_in = np.sin(0.5 * np.pi * t)
            fade_out = np.cos(0.5 * np.pi * t)
            body[:fade_n] = body[:fade_n] * fade_in + tail * fade_out
            wav = body
    else:
        # Trim leading dead silence and apply clean 15ms tail fade-out
        thresh = 0.015
        above = np.where(np.abs(wav) > thresh)[0]
        if len(above) > 0:
            start = max(0, int(above[0]) - int(0.015 * sr))
            end = min(len(wav), int(above[-1]) + int(0.18 * sr))
            wav = wav[start:end]
        fade_out_n = min(int(0.04 * sr), len(wav) // 4)
        if fade_out_n > 10:
            wav[-fade_out_n:] *= np.linspace(1.0, 0.0, fade_out_n, dtype=np.float32)

    return wav


def main():
    model = TangoFluxInference(name="declare-lab/TangoFlux")
    for fname, dur, seed, is_loop, prompt in CLIPS:
        out_path = OUT_DIR / fname
        torch.manual_seed(seed)
        audio = model.generate(prompt, steps=40, duration=dur)
        wav = trim_and_normalize(audio.detach().cpu().numpy(), sr=44100, make_loop=is_loop)
        sf.write(str(out_path), wav, 44100)
        print(f"[FOLEY] Generated {fname} ({len(wav)/44100.0:.2f}s, loop={is_loop})")
    print("PILLAR2_FOLEY_DONE")


if __name__ == "__main__":
    main()
