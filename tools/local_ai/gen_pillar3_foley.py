#!/usr/bin/env python3
"""
Ashen Spire — Stage 2 Pillar 3 Monster & Parry-Tell Foley Generator (Local RTX 4080 TangoFlux, $0)
Generates 7 normalized 44.1 kHz `.wav` clips into `ArtSource/Audio/Combat/`:
  - SFX_Monster_Hound_Snarl.wav
  - SFX_Monster_Hound_Bite.wav
  - SFX_Monster_Troll_Roar.wav
  - SFX_Monster_Troll_Slam.wav
  - SFX_Monster_Guardian_Toll.wav
  - SFX_Combat_ParryGlint.wav
  - SFX_SoulShard_Absorb.wav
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
    ("SFX_Monster_Hound_Snarl.wav", 2, 1101,
     "vicious feral dire wolf low guttural snarl and aggressive bark lunge in stone crypt, dark realistic creature vocalization, no music"),
    ("SFX_Monster_Hound_Bite.wav", 1, 1102,
     "heavy snapping wolf jaws crunching bite impact on leather armor, sharp predatory snap foley, dry close recording"),
    ("SFX_Monster_Troll_Roar.wav", 2, 1103,
     "deep massive mountain troll guttural war grunt and heavy exhaling bellow while lifting a huge stone club, grounded dark fantasy creature"),
    ("SFX_Monster_Troll_Slam.wav", 2, 1104,
     "colossal iron-bound stone war maul smashing heavily into damp dungeon flagstone floor, deep sub-bass stone crack and debris crunch"),
    ("SFX_Monster_Guardian_Toll.wav", 2, 1105,
     "ancient colossal iron-armored crypt guardian scraping heavy forged steel halberd with deep hollow resonant iron bell groan, ominous dark fantasy"),
    ("SFX_Combat_ParryGlint.wav", 1, 1106,
     "sharp crisp high-pitched medieval forged steel blade glint chime, brief clean resonant sword telegraph ring, dry foley"),
    ("SFX_SoulShard_Absorb.wav", 3, 1107,
     "dark mythic crystalline soul energy surging inward with deep resonant bass hum and ethereal wind chime shimmer, atmospheric dark fantasy"),
]


def trim_and_normalize(wav: np.ndarray, sr: int = 44100) -> np.ndarray:
    if wav.ndim == 2 and wav.shape[0] <= 2:
        wav = wav.T
    if wav.ndim == 2:
        wav = wav.mean(axis=1)
    wav = wav.astype(np.float32)
    wav -= float(np.mean(wav))
    peak = float(np.max(np.abs(wav)))
    if peak > 1e-5:
        wav = wav * (0.88 / peak)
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
    for fname, dur, seed, prompt in CLIPS:
        out_path = OUT_DIR / fname
        torch.manual_seed(seed)
        audio = model.generate(prompt, steps=40, duration=dur)
        wav = trim_and_normalize(audio.detach().cpu().numpy(), sr=44100)
        sf.write(str(out_path), wav, 44100)
        print(f"[PILLAR3_FOLEY] Generated {fname} ({len(wav)/44100.0:.2f}s)")
    print("PILLAR3_FOLEY_DONE")


if __name__ == "__main__":
    main()
