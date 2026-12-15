#!/usr/bin/env python3
"""
Ashen Spire — Local RTX 4080 Combat Foley & Audio Generator CLI
---------------------------------------------------------------
Generates 44.1 kHz / 48 kHz `.wav` sound effects locally on the RTX 4080 ($0)
for UE 5.8 MetaSounds & the Hearing sensory stat:
  - `--engine tangoflux`    : Fast high-fidelity text-to-SFX (declare-lab/TangoFlux)
  - `--engine stable_audio` : Commercial-friendly foley/ambience (stabilityai/stable-audio-open-1.0)
  - `--engine mmaudio`      : Video-synchronized audio from our 60 FPS .mp4 reels (hkchengrex/MMAudio)

Usage:
  tools/local_ai/.venv/Scripts/python.exe tools/local_ai/sfx_gen.py \
      --engine tangoflux \
      --prompt "heavy steel longsword clashing on medieval iron shield, crisp metallic parry ring, dry dungeon acoustics" \
      --duration 3 \
      --out ArtSource/Audio/SFX_Parry_SteelRing_01.wav
"""

from __future__ import annotations

import argparse
import json
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))  # tools/
from ashen_paths import hidden_popen_kwargs, local_ai_repos  # noqa: E402  (ASHEN_LOCAL_AI_REPOS env var)

REPOS_ROOT = local_ai_repos()


def run_tangoflux(prompt: str, out_path: Path, duration: float, steps: int, seed: int) -> None:
    sys.path.insert(0, str(REPOS_ROOT / "tangoflux"))
    import torch
    import soundfile as sf
    from tangoflux import TangoFluxInference

    if seed >= 0:
        torch.manual_seed(seed)
    model = TangoFluxInference(name="declare-lab/TangoFlux")
    audio = model.generate(prompt, steps=steps, duration=int(max(1, min(30, round(duration)))))
    wav = audio.detach().cpu().numpy()
    if wav.ndim == 2 and wav.shape[0] <= 2:
        wav = wav.T
    out_path.parent.mkdir(parents=True, exist_ok=True)
    sf.write(str(out_path), wav, 44100)


def run_stable_audio(prompt: str, negative: str, out_path: Path, duration: float, steps: int, seed: int) -> None:
    import torch
    import soundfile as sf
    from diffusers import StableAudioPipeline

    pipe = StableAudioPipeline.from_pretrained(
        "stabilityai/stable-audio-open-1.0",
        torch_dtype=torch.float16,
    ).to("cuda")
    gen = torch.Generator("cuda").manual_seed(seed if seed >= 0 else 42)
    audios = pipe(
        prompt,
        negative_prompt=negative or "low quality, muddy, music, singing, speech",
        num_inference_steps=steps,
        audio_end_in_s=float(duration),
        num_waveforms_per_prompt=1,
        generator=gen,
    ).audios
    wav = audios[0].T.float().cpu().numpy()
    out_path.parent.mkdir(parents=True, exist_ok=True)
    sf.write(str(out_path), wav, pipe.vae.sampling_rate)


def run_mmaudio(prompt: str, video: Path | None, out_path: Path, duration: float, steps: int, seed: int) -> None:
    repo = REPOS_ROOT / "mmaudio"
    out_path.parent.mkdir(parents=True, exist_ok=True)
    cmd = [
        sys.executable,
        str(repo / "demo.py"),
        "--duration", str(duration),
        "--prompt", prompt,
        "--num_steps", str(steps),
        "--output", str(out_path.parent),
    ]
    if video is not None:
        cmd += ["--video", str(video.resolve())]
    if seed >= 0:
        cmd += ["--seed", str(seed)]
    proc = subprocess.run(cmd, cwd=str(repo), capture_output=True, text=True, **hidden_popen_kwargs())
    if proc.returncode != 0:
        raise RuntimeError(f"MMAudio failed ({proc.returncode}): {proc.stderr[-500:]}")


def main() -> int:
    ap = argparse.ArgumentParser(description="Local RTX 4080 SFX generator for UE 5.8 MetaSounds")
    ap.add_argument("--engine", choices=["tangoflux", "stable_audio", "mmaudio"], default="tangoflux")
    ap.add_argument("--prompt", type=str, required=True)
    ap.add_argument("--negative", type=str, default="")
    ap.add_argument("--video", type=Path, default=None, help="Input .mp4 reel for --engine mmaudio")
    ap.add_argument("--duration", type=float, default=4.0)
    ap.add_argument("--steps", type=int, default=50)
    ap.add_argument("--seed", type=int, default=42)
    ap.add_argument("--out", type=Path, required=True)
    args = ap.parse_args()

    if args.engine == "tangoflux":
        run_tangoflux(args.prompt, args.out, args.duration, args.steps, args.seed)
    elif args.engine == "stable_audio":
        run_stable_audio(args.prompt, args.negative, args.out, args.duration, args.steps, args.seed)
    elif args.engine == "mmaudio":
        run_mmaudio(args.prompt, args.video, args.out, args.duration, args.steps, args.seed)

    print(json.dumps({
        "status": "PASS",
        "engine": args.engine,
        "prompt": args.prompt,
        "duration_s": args.duration,
        "output": str(args.out),
    }, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
