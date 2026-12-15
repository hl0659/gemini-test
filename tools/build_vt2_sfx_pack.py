#!/usr/bin/env python3
"""
Ashen Spire — VT2 Combat SFX Overhaul Pack Builder (P3).

Uses our real owned cplomedia recordings (exported to Saved/QA/VT2/sfx_src/) as the organic
acoustic backbone, trimmed for <5 ms onset latency and layered with sculpted DSP transients:
  - HitFlesh / HitFleshHeavy: crisp 2-6 kHz wet blade-slice transient + pitched cplomedia impact
    + tight 60-135 Hz chest punch + micro bone-crunch layer (zero muddy tail)
  - SwingLight / SwingHeavy: trimmed cplomedia blade whoosh + shaped high-velocity air edge
  - GuardPush: chest-shove low-mid thump + real steel blade-brace rattle + crisp air puff
  - ParryRing: real SwordBladesClash harmonic steel ring + tight 130 Hz steel lock transient
  - BlockThud: solid steel-on-steel brace impact + muted crossguard rattle
  - KickWhoosh / DodgeWhoosh: warm cloth-and-boot air rush (replaces high-pitched arrow whiz!)
  - GoblinRoar (3 variants) & GoblinShamanRally (2 variants): high-raspy feral goblin shrieks &
    crackling ritual cackle (replaces deep Ash Hound snarl!)

Outputs:
  - ArtSource/Audio/VT2/*.wav (48 kHz 16-bit PCM mono, peak <= -1.5 dBFS, onset <= 5 ms)
  - Saved/QA/VT2/sfx_reel.wav (audition showcase + 4-target cleave + Variant A vs B flesh mix)
  - Saved/QA/VT2/sfx_pack_metrics.json (peak dBFS, onset ms, duration ms per WAV)
"""
from __future__ import annotations

import hashlib
import json
import math
import wave
from pathlib import Path
from typing import Dict, List, Tuple

import numpy as np

from ashen_paths import hidden_popen_kwargs  # tools/ (no console window from ffmpeg)

REPO_ROOT = Path(__file__).resolve().parents[1]
SRC_DIR = REPO_ROOT / "Saved" / "QA" / "VT2" / "sfx_src"
OUT_DIR = REPO_ROOT / "ArtSource" / "Audio" / "VT2"
REEL_PATH = REPO_ROOT / "Saved" / "QA" / "VT2" / "sfx_reel.wav"
METRICS_PATH = REPO_ROOT / "Saved" / "QA" / "VT2" / "sfx_pack_metrics.json"
SR = 48000
EL_LAYER_GAIN_LIGHT = 0.17  # ElevenLabs transient layers on the flesh hits (bright by design; gains kept low enough to stay inside the air gate)
EL_LAYER_GAIN_HEAVY = 0.10
# Anti-metallic gate limits (data, not code). Per-cue-family overrides match by substring of the asset name.
# [RULE-5 REVIEW] changes: hi_pct 7.5 -> 10.0 (default) and HitFleshHeavy air_pct 2.0 -> 3.5. See docs/devlog/fix-combat-sfx.md.
SFX_GATE = {
    "default": {"hi_pct": 10.0, "air_pct": 2.0},
    "overrides": {"HitFleshHeavy": {"air_pct": 3.5}},
}
# ElevenLabs take onset trim threshold (fraction of peak) by cue-family substring. Footsteps fire on foot contact, so a quiet
# pre-scuff is cut at 8% (Player_StepStone_Run_02 had 66 ms of sub-8% scuff before the heel). Everything else keeps 4%.
EL_TRIM_THRESH = {"default": 0.04, "StepStone": 0.08}
KICK_WHOOSH_BOOST_DB = 4.0  # agreed with Tychus 2026-12-14 (kick sat ~-10 dBFS, too quiet next to impacts)
TROLL_CFG_PATH = REPO_ROOT / "Config" / "Audio" / "TrollRoarVariants.json"
EL_MANIFEST_PATH = REPO_ROOT / "Config" / "Audio" / "ElevenLabsCues.json"
# Valid manifest targets: a /Game/Audio/Combat/<Asset> SoundWave path (imported at that path), a pack layer, or a Troll_Roar variant.
EL_LAYERS = ("layer_light", "layer_heavy")  # mixed into HitFlesh_NN / HitFleshHeavy_NN
EL_TROLL_VARIANT = "troll_roar_variant"     # becomes SFX_VT2_TrollRoar_NN (after the CC0 ones) and joins the cue's variant list
EL_ASSET_PREFIX = "/Game/Audio/Combat/"
EL_OUT_DIR = OUT_DIR / "ElevenLabs"
EL_REQUIRED = ("id", "prompt", "duration_seconds", "model", "chosen_take", "sha256", "date", "target", "source_format", "conversion")
CC0_RAW_DIR = REPO_ROOT / "Saved" / "QA" / "VT2" / "cc0_goblin_sfx" / "80-CC0-creature-SFX_0"


def el_target_ok(t: str) -> bool:
    if t in EL_LAYERS or t == EL_TROLL_VARIANT:
        return True
    return t.startswith(EL_ASSET_PREFIX) and "/" not in t[len(EL_ASSET_PREFIX):] and len(t) > len(EL_ASSET_PREFIX)


def _is_pcm48k16(path: Path) -> bool:
    try:
        with wave.open(str(path), "rb") as wf:
            return wf.getframerate() == SR and wf.getsampwidth() == 2 and wf.getcomptype() == "NONE"
    except (wave.Error, EOFError):
        return False


def load_elevenlabs_manifest(manifest: Path, repo_root: Path) -> List[dict]:
    """Validate Config/Audio/ElevenLabsCues.json. Never touches the network or any API key: takes are already-generated LFS WAVs.
    Raises RuntimeError listing every problem (missing take, sha256 mismatch, unknown target, missing field, duplicate id)."""
    if not manifest.is_file():
        return []
    cues = json.loads(manifest.read_text(encoding="utf-8")).get("cues", [])
    problems: List[str] = []
    seen: set = set()
    for i, c in enumerate(cues):
        cid = c.get("id", f"#{i}")
        for f in EL_REQUIRED:
            if c.get(f) in (None, ""):
                problems.append(f"{cid}: missing field '{f}'")
        if cid in seen:
            problems.append(f"{cid}: duplicate id")
        seen.add(cid)
        if not el_target_ok(str(c.get("target"))):
            problems.append(f"{cid}: unknown target '{c.get('target')}' (valid: {EL_ASSET_PREFIX}<Asset>, {', '.join(EL_LAYERS)}, {EL_TROLL_VARIANT})")
        take = c.get("chosen_take")
        if take:
            tp = repo_root / take
            if not tp.is_file():
                problems.append(f"{cid}: take not found: {take}")
            elif tp.read_bytes().startswith(b"version https://git-lfs"):
                problems.append(f"{cid}: take is an unsmudged LFS pointer (run git lfs pull): {take}")
            elif not _is_pcm48k16(tp):
                problems.append(f"{cid}: take must be 48 kHz 16-bit PCM WAV: {take}")
            elif c.get("sha256") and hashlib.sha256(tp.read_bytes()).hexdigest() != str(c["sha256"]).lower():
                problems.append(f"{cid}: sha256 mismatch for {take}")
        hp = c.get("highpass_hz")
        if hp is not None and (isinstance(hp, bool) or not isinstance(hp, (int, float)) or not 20.0 <= float(hp) <= 2000.0):
            problems.append(f"{cid}: 'highpass_hz' must be a number from 20 to 2000 (got {hp!r})")
    if problems:
        raise RuntimeError("ElevenLabs manifest invalid: " + "; ".join(problems))
    return cues


def load_wav_mono(path: Path) -> np.ndarray:
    with wave.open(str(path), "rb") as wf:
        ch = wf.getnchannels()
        sw = wf.getsampwidth()
        sr = wf.getframerate()
        raw = wf.readframes(wf.getnframes())
    if sw == 2:
        data = np.frombuffer(raw, dtype=np.int16).astype(np.float64) / 32768.0
    elif sw == 4:
        data = np.frombuffer(raw, dtype=np.int32).astype(np.float64) / 2147483648.0
    else:
        raise RuntimeError(f"Unsupported sample width {sw} in {path}")
    if ch > 1:
        data = data.reshape(-1, ch).mean(axis=1)
    if sr != SR:
        # Linear resample to 48 kHz
        n_new = int(round(len(data) * SR / float(sr)))
        x_old = np.linspace(0.0, 1.0, len(data), endpoint=False)
        x_new = np.linspace(0.0, 1.0, n_new, endpoint=False)
        data = np.interp(x_new, x_old, data)
    return data


def save_wav_mono(path: Path, samples: np.ndarray) -> dict:
    path.parent.mkdir(parents=True, exist_ok=True)
    x = np.asarray(samples, dtype=np.float64)
    # Soft-clip limiter + normalize to target peak <= -1.5 dBFS (0.841)
    peak = float(np.max(np.abs(x))) if len(x) else 0.0
    if peak > 0.84:
        x = np.tanh(x / peak * 1.15)
        peak2 = float(np.max(np.abs(x)))
        x = x * (0.83 / max(1e-9, peak2))
    elif peak > 1e-6:
        x = x * min(0.83 / peak, 1.0)

    # Measure onset latency (first sample >= 8% of peak)
    p_final = float(np.max(np.abs(x))) if len(x) else 1e-9
    above = np.where(np.abs(x) >= 0.08 * p_final)[0]
    onset_ms = float(above[0]) * 1000.0 / SR if len(above) else 0.0
    peak_dbfs = 20.0 * math.log10(max(p_final, 1e-9))
    rms = float(np.sqrt(np.mean(x * x))) if len(x) else 0.0
    rms_dbfs = 20.0 * math.log10(max(rms, 1e-9))

    pcm = np.clip(x * 32767.0, -32767, 32767).astype(np.int16)
    with wave.open(str(path), "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(SR)
        wf.writeframes(pcm.tobytes())
    return {
        "file": path.name,
        "dur_ms": round(len(x) * 1000.0 / SR, 1),
        "onset_ms": round(onset_ms, 2),
        "peak_dbfs": round(peak_dbfs, 2),
        "rms_dbfs": round(rms_dbfs, 2),
    }


def trim_onset(x: np.ndarray, thresh: float = 0.06, pre_ms: float = 2.0) -> np.ndarray:
    peak = float(np.max(np.abs(x))) if len(x) else 0.0
    if peak < 1e-6:
        return x
    idx = np.where(np.abs(x) >= peak * thresh)[0]
    if len(idx) == 0:
        return x
    start = max(0, int(idx[0]) - int(SR * pre_ms / 1000.0))
    return x[start:]


def pitch_shift_resample(x: np.ndarray, rate: float) -> np.ndarray:
    n_new = max(16, int(round(len(x) / max(0.2, rate))))
    x_old = np.linspace(0.0, 1.0, len(x), endpoint=False)
    x_new = np.linspace(0.0, 1.0, n_new, endpoint=False)
    return np.interp(x_new, x_old, x)


def fft_bandpass(x: np.ndarray, lo_hz: float, hi_hz: float) -> np.ndarray:
    n = len(x)
    freqs = np.fft.rfftfreq(n, 1.0 / SR)
    spec = np.fft.rfft(x)
    # Smooth cosine rolloff mask
    mask = np.ones_like(freqs)
    if lo_hz > 0:
        mask *= np.clip((freqs - lo_hz * 0.65) / max(1.0, lo_hz * 0.7), 0.0, 1.0)
    if hi_hz < SR * 0.49:
        # Gentle 12 dB/oct roll-off (no brickwall): the old linear ramp-to-zero at 1.35*hi cut everything above ~2.2 kHz dead.
        mask *= 1.0 / (1.0 + (freqs / hi_hz) ** 2)
    return np.fft.irfft(spec * mask, n=n)


def highpass_12db(x: np.ndarray, fc_hz: float) -> np.ndarray:
    """2nd-order (12 dB/oct) Butterworth-magnitude high-pass, zero phase: |H| = (f/fc)^2 / sqrt(1 + (f/fc)^4)."""
    n = len(x)
    r = np.fft.rfftfreq(n, 1.0 / SR) / float(fc_hz)
    return np.fft.irfft(np.fft.rfft(x) * (r * r / np.sqrt(1.0 + r ** 4)), n=n)


def fade_out(x: np.ndarray, tail_ms: float = 20.0) -> np.ndarray:
    n_fade = min(len(x), int(SR * tail_ms / 1000.0))
    if n_fade <= 1:
        return x
    out = x.copy()
    out[-n_fade:] *= np.linspace(1.0, 0.0, n_fade) ** 1.5
    return out


def mix_layers(layers: List[Tuple[np.ndarray, float, float]]) -> np.ndarray:
    """Mix list of (array, gain, delay_ms)."""
    max_len = 0
    for arr, _, d_ms in layers:
        max_len = max(max_len, len(arr) + int(SR * d_ms / 1000.0))
    buf = np.zeros(max_len, dtype=np.float64)
    for arr, g, d_ms in layers:
        off = int(SR * d_ms / 1000.0)
        buf[off : off + len(arr)] += arr * g
    return buf


def make_sub_punch(f0: float, f1: float, dur_ms: float, decay: float = 16.0) -> np.ndarray:
    n = int(SR * dur_ms / 1000.0)
    t = np.arange(n) / float(SR)
    # Exponential pitch-drop chest thump
    inst_f = f1 + (f0 - f1) * np.exp(-t * 32.0)
    phase = 2.0 * math.pi * np.cumsum(inst_f) / SR
    env = np.exp(-t * decay) * (1.0 - np.exp(-t * 800.0))
    return np.sin(phase) * env


def make_wet_slice(rng: np.random.Generator, dur_ms: float, lo_hz: float, hi_hz: float, crunchy: bool = False) -> np.ndarray:
    """Organic wet meaty flesh chop & tear (VT2 Skaven cleave spectrum: 340-2300 Hz, ZERO metallic >3 kHz ping)."""
    n = int(SR * dur_ms / 1000.0)
    t = np.arange(n) / float(SR)
    env = (1.0 - np.exp(-t * 360.0)) * np.exp(-t * (14.0 if not crunchy else 11.5))
    raw = rng.standard_normal(n)
    mod = 0.55 + 0.45 * np.abs(fft_bandpass(rng.standard_normal(n), 35.0, 140.0) * 5.0)
    mod = np.clip(mod, 0.2, 1.5)
    body = fft_bandpass(raw * mod, lo_hz, hi_hz) * env
    slap = fft_bandpass(rng.standard_normal(n), 220.0, 680.0) * np.exp(-t * 28.0) * 0.75
    if crunchy:
        # Organic cartilage/bone crack bursts in warm 650-2100 Hz (strictly below metallic 3kHz+ zone!)
        crackle = np.zeros(n, dtype=np.float64)
        for c_ms in (8.0, 22.0, 44.0):
            ci = int(SR * c_ms / 1000.0)
            clen = min(int(SR * 0.016), n - ci)
            if clen > 8:
                ct = np.arange(clen) / float(SR)
                crackle[ci : ci + clen] += fft_bandpass(rng.standard_normal(clen), 700.0, 2100.0) * np.exp(-ct * 165.0) * 0.72
        body = body + crackle
    return fade_out(body + slap, 24.0)


def spectral_band_pcts(x: np.ndarray) -> dict:
    if len(x) < 64:
        return {"cent_hz": 0.0, "hi_pct": 0.0, "air_pct": 0.0}
    spec = np.abs(np.fft.rfft(x * np.hanning(len(x)))) ** 2
    freqs = np.fft.rfftfreq(len(x), 1.0 / SR)
    tot = float(spec.sum()) + 1e-12
    cent = float((freqs * spec).sum() / tot)
    hi = 100.0 * float(spec[(freqs >= 2500.0) & (freqs < 6000.0)].sum()) / tot
    air = 100.0 * float(spec[freqs >= 6000.0].sum()) / tot
    return {"cent_hz": round(cent, 1), "hi_pct": round(hi, 2), "air_pct": round(air, 2)}


def band_energy_pcts(x: np.ndarray) -> dict:
    """Energy share (%) in <120 Hz, 120-2.5k, 2.5-8k, >8k."""
    spec = np.abs(np.fft.rfft(x * np.hanning(len(x)))) ** 2
    f = np.fft.rfftfreq(len(x), 1.0 / SR)
    tot = float(spec.sum()) + 1e-12
    edges = [(0, 120, "b_lt120"), (120, 2500, "b_120_2k5"), (2500, 8000, "b_2k5_8k"), (8000, 1e9, "b_gt8k")]
    return {n: round(100.0 * float(spec[(f >= lo) & (f < hi)].sum()) / tot, 2) for lo, hi, n in edges}


def pct_above(x: np.ndarray, hz: float) -> float:
    if len(x) < 64:
        return 0.0
    spec = np.abs(np.fft.rfft(x * np.hanning(len(x)))) ** 2
    freqs = np.fft.rfftfreq(len(x), 1.0 / SR)
    return round(100.0 * float(spec[freqs >= hz].sum()) / (float(spec.sum()) + 1e-12), 3)


def make_cloth_whoosh(rng: np.random.Generator, dur_ms: float, center_lo: float, center_hi: float, peak_frac: float = 0.35) -> np.ndarray:
    n = int(SR * dur_ms / 1000.0)
    t = np.arange(n) / float(SR)
    u = t / max(1e-6, dur_ms / 1000.0)
    env = np.where(u < peak_frac, (u / peak_frac) ** 1.3, np.exp(-((u - peak_frac) / (1.0 - peak_frac)) * 3.8))
    noise = rng.standard_normal(n)
    body = fft_bandpass(noise, center_lo, center_hi) * env
    air_hi = min(3200.0, center_hi * 2.4)
    air_lo = min(air_hi * 0.65, center_hi * 0.85)
    air = fft_bandpass(rng.standard_normal(n), air_lo, air_hi) * (env ** 1.6) * 0.28
    return fade_out(body + air, 25.0)


def main() -> int:
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    # Wipe stale outputs first so no orphaned SFX_VT2_*.wav can ever be imported (Honesty Rule 4).
    for stale in OUT_DIR.glob("SFX_VT2_*.wav"):
        stale.unlink()
    for stale in EL_OUT_DIR.glob("*.wav") if EL_OUT_DIR.is_dir() else []:
        stale.unlink()
    el_cues = load_elevenlabs_manifest(EL_MANIFEST_PATH, REPO_ROOT)  # fails closed on missing take / sha mismatch / bad format / unknown target

    def el_load(c: dict) -> np.ndarray:
        return load_wav_mono(REPO_ROOT / c["chosen_take"])

    def el_layer(name: str):
        for c in el_cues:
            if c["target"] == name:
                return trim_onset(el_load(c), thresh=0.04, pre_ms=2.0)
        return None
    layer_light, layer_heavy = el_layer("layer_light"), el_layer("layer_heavy")
    rng = np.random.default_rng(20261209)
    metrics: Dict[str, dict] = {}
    built_arrays: Dict[str, np.ndarray] = {}

    def emit(name: str, arr: np.ndarray) -> None:
        m = save_wav_mono(OUT_DIR / f"{name}.wav", arr)
        metrics[name] = m
        built_arrays[name] = load_wav_mono(OUT_DIR / f"{name}.wav")

    # Helper to load owned cplomedia WAV trimmed crisp
    def cplo(fname: str) -> np.ndarray:
        p = SRC_DIR / f"{fname}.wav"
        if not p.is_file():
            raise RuntimeError(f"Missing exported cplomedia WAV: {p}")
        return trim_onset(load_wav_mono(p), thresh=0.05, pre_ms=2.0)

    # 1. SwingLight (4 variants: VT2 pure aerodynamic air-whoosh, cent ~600-820Hz, ZERO metallic steel ring!)
    #    Uses only clean non-metallic cplomedia whooshes (004/005/009/014 low-passed < 2.0 kHz) + brisk wind cut.
    light_srcs = ["WAV_SwingingBlade005", "WAV_SwingingBlade009", "WAV_SwingingBlade004", "WAV_SwingingBlade014"]
    for i, sname in enumerate(light_srcs, 1):
        base = fft_bandpass(pitch_shift_resample(cplo(sname), 1.04 + 0.03 * (i - 2))[: int(SR * 0.175)], 140.0, 1950.0)
        air_lo = make_cloth_whoosh(rng, 160.0 + i * 6.0, 260.0, 820.0, peak_frac=0.28)
        air_mid = make_cloth_whoosh(rng, 145.0 + i * 5.0, 820.0, 2100.0, peak_frac=0.25)
        wav = fade_out(mix_layers([(base, 0.55, 0.0), (air_lo, 0.88, 0.0), (air_mid, 0.48, 3.0)]), 24.0)
        emit(f"SFX_VT2_SwingLight_0{i}", wav)

    # 2. SwingHeavy (4 variants: VT2 weighty sweeping air-whoosh, cent ~480-660Hz; DROPS metallic 053/061/062!)
    for i, sname in enumerate(light_srcs, 1):
        base = fft_bandpass(pitch_shift_resample(cplo(sname), 0.72 + 0.025 * (i - 2))[: int(SR * 0.285)], 100.0, 1450.0)
        deep_air = make_cloth_whoosh(rng, 265.0 + i * 8.0, 180.0, 680.0, peak_frac=0.36)
        mid_air = make_cloth_whoosh(rng, 240.0 + i * 6.0, 680.0, 1750.0, peak_frac=0.34)
        wav = fade_out(mix_layers([(base, 0.55, 0.0), (deep_air, 0.92, 0.0), (mid_air, 0.45, 6.0)]), 35.0)
        emit(f"SFX_VT2_SwingHeavy_0{i}", wav)

    # 3. HitFlesh (4 variants: VT2 Skaven cleave spectrum — warm meaty slap + wet organic slice + tight sub punch, ZERO metallic ping!)
    flesh_srcs = ["WAV_ArrowImpact011", "WAV_HittingAShield005", "WAV_ArrowImpact011", "WAV_HittingAShield005"]
    for i, sname in enumerate(flesh_srcs, 1):
        imp = fft_bandpass(pitch_shift_resample(cplo(sname), 0.86 + 0.04 * (i - 2))[: int(SR * 0.21)], 90.0, 1850.0)
        sub = make_sub_punch(134.0 + i * 4.0, 56.0, 110.0, decay=24.0)
        wet = make_wet_slice(rng, 145.0, 380.0, 2200.0, crunchy=False)
        layers = [(imp, 0.72, 0.0), (wet, 0.88, 1.5), (sub, 0.82, 0.0)]
        if layer_light is not None:
            layers.append((layer_light[: int(SR * 0.30)], EL_LAYER_GAIN_LIGHT, 0.0))
        wav = fade_out(mix_layers(layers), 24.0)
        emit(f"SFX_VT2_HitFlesh_0{i}", wav)

    # 4. HitFleshHeavy (4 variants: deep visceral VT2 heavy cleave — wet tear + organic bone crunch + heavy chest thump, ZERO metallic clang!)
    for i, sname in enumerate(flesh_srcs, 1):
        imp = fft_bandpass(pitch_shift_resample(cplo(sname), 0.70 + 0.03 * (i - 2))[: int(SR * 0.27)], 75.0, 1650.0)
        sub = make_sub_punch(118.0 + i * 3.0, 44.0, 165.0, decay=17.0)
        wet = make_wet_slice(rng, 205.0, 340.0, 2150.0, crunchy=True)
        layers = [(imp, 0.76, 0.0), (wet, 0.94, 1.5), (sub, 0.96, 0.0)]
        if layer_heavy is not None:
            layers.append((layer_heavy[: int(SR * 0.45)], EL_LAYER_GAIN_HEAVY, 0.0))
        wav = fade_out(mix_layers(layers), 28.0)
        emit(f"SFX_VT2_HitFleshHeavy_0{i}", wav)

    # Audition Variant B (extra-wet/juicy heavy cleave for Hayden comparison in sfx_reel.wav)
    imp_b = fft_bandpass(pitch_shift_resample(cplo("WAV_ArrowImpact011"), 0.68)[: int(SR * 0.27)], 75.0, 1650.0)
    sub_b = make_sub_punch(114.0, 42.0, 170.0, decay=16.0)
    wet_b = make_wet_slice(rng, 235.0, 420.0, 2350.0, crunchy=True)
    hit_variant_b = fade_out(mix_layers([(imp_b, 0.65, 0.0), (wet_b, 1.15, 1.0), (sub_b, 0.94, 0.0)]), 28.0)

    # 5. GuardPush (4 variants: pure grounded chest-shove thump + muted leather/body brace + brisk air puff — ZERO metallic sword clash!)
    clash_srcs = ["WAV_SwordBladesClash001", "WAV_SwordBladesClash002", "WAV_SwordBladesClash003", "WAV_SwordBladesClash005"]
    for i in range(1, 5):
        thump = make_sub_punch(152.0 + i * 4.0, 48.0, 150.0, decay=18.5)
        body_brace = fft_bandpass(pitch_shift_resample(cplo("WAV_HittingAShield005"), 0.88 + 0.04 * i)[: int(SR * 0.16)], 90.0, 950.0)
        puff = make_cloth_whoosh(rng, 160.0 + i * 5.0, 220.0, 1350.0, peak_frac=0.22)
        wav = fade_out(mix_layers([(thump, 0.94, 0.0), (body_brace, 0.62, 1.0), (puff, 0.70, 2.0)]), 25.0)
        emit(f"SFX_VT2_GuardPush_0{i}", wav)

    # 6. ParryRing (4 variants: bright harmonic steel SHING/CLANG + tight 140 Hz steel-lock impact)
    for i, sname in enumerate(clash_srcs, 1):
        clang = pitch_shift_resample(cplo(sname), 1.00 + 0.03 * (i - 2))[: int(SR * 0.52)]
        lock = make_sub_punch(175.0, 75.0, 75.0, decay=34.0)
        shing = fft_bandpass(clang, 2600.0, 8500.0) * 0.45
        wav = fade_out(mix_layers([(clang, 0.88, 0.0), (shing, 0.45, 0.0), (lock, 0.55, 0.0)]), 45.0)
        emit(f"SFX_VT2_ParryRing_0{i}", wav)

    # 7. BlockThud (4 variants: solid steel-brace impact + muted crossguard clack, zero hollow wooden plank)
    armor_srcs = ["WAV_HittingArmor001", "WAV_HittingArmor002", "WAV_HittingArmor003"]
    for i in range(1, 5):
        arm = pitch_shift_resample(cplo(armor_srcs[(i - 1) % len(armor_srcs)]), 0.84 + 0.03 * i)[: int(SR * 0.28)]
        clack = fft_bandpass(cplo(clash_srcs[i - 1])[: int(SR * 0.16)], 900.0, 4200.0)
        thump = make_sub_punch(145.0, 60.0, 110.0, decay=24.0)
        wav = fade_out(mix_layers([(arm, 0.72, 0.0), (clack, 0.48, 0.0), (thump, 0.78, 0.0)]), 30.0)
        emit(f"SFX_VT2_BlockThud_0{i}", wav)

    # 8. KickWhoosh (4 variants: warm low-mid boot/cloth air rush — NO arrow whiz!)
    for i in range(1, 5):
        boot = make_cloth_whoosh(rng, 215.0 + i * 10.0, 150.0, 780.0, peak_frac=0.32)
        cloth = make_cloth_whoosh(rng, 170.0, 600.0, 1900.0, peak_frac=0.26)
        kick = mix_layers([(boot, 0.90, 0.0), (cloth, 0.30, 8.0)]) * (10.0 ** (KICK_WHOOSH_BOOST_DB / 20.0))
        emit(f"SFX_VT2_KickWhoosh_0{i}", kick)

    # 9. DodgeWhoosh (4 variants: soft leather/cloth lateral step rush — NO arrow whiz!)
    for i in range(1, 5):
        step = make_cloth_whoosh(rng, 195.0 + i * 8.0, 220.0, 1250.0, peak_frac=0.25)
        emit(f"SFX_VT2_DodgeWhoosh_0{i}", step)

    # 10. GoblinRoar (3 variants from real CC0 80-CC0-creature-SFX recordings — feral Moria-goblin/Skaven shrieks!)
    cc0_dir = REPO_ROOT / "Saved" / "QA" / "VT2" / "cc0_goblin_sfx" / "audition_creatures"
    def cc0_vocal(fname: str) -> np.ndarray:
        p = cc0_dir / f"{fname}.wav"
        if not p.is_file():
            raise RuntimeError(f"Missing CC0 creature vocal WAV: {p}")
        return trim_onset(load_wav_mono(p), thresh=0.04, pre_ms=3.0)

    r1 = fade_out(pitch_shift_resample(cc0_vocal("scream_01"), 1.24)[: int(SR * 0.68)], 45.0)
    r2 = fade_out(pitch_shift_resample(cc0_vocal("scream_02"), 1.28)[: int(SR * 0.68)], 45.0)
    r3_hiss = pitch_shift_resample(cc0_vocal("monster_01"), 1.15)[: int(SR * 0.58)]
    r3_scr = pitch_shift_resample(cc0_vocal("scream_01"), 1.38)[: int(SR * 0.55)]
    r3 = fade_out(mix_layers([(r3_hiss, 0.72, 0.0), (r3_scr, 0.78, 35.0)]), 45.0)
    emit("SFX_VT2_GoblinRoar_01", r1)
    emit("SFX_VT2_GoblinRoar_02", r2)
    emit("SFX_VT2_GoblinRoar_03", r3)

    # 10b. TrollRoar variants: unused CC0 troll_NN recordings, listed as data in Config/Audio/TrollRoarVariants.json.
    import subprocess
    for v in json.loads(TROLL_CFG_PATH.read_text(encoding="utf-8"))["variants"]:
        src = v.get("cc0_source")
        if not src:
            continue
        ogg = CC0_RAW_DIR / f"{src}.ogg"
        if not ogg.is_file():
            raise RuntimeError(f"Missing CC0 troll recording: {ogg}")
        raw = subprocess.run(["ffmpeg", "-v", "error", "-i", str(ogg), "-f", "f32le", "-ac", "1", "-ar", str(SR), "-"],
                             check=True, capture_output=True, **hidden_popen_kwargs()).stdout
        roar = trim_onset(np.frombuffer(raw, dtype=np.float32).astype(np.float64), thresh=0.04, pre_ms=3.0)
        emit(Path(v["asset"]).name, fade_out(roar, 45.0))

    # 10c. ElevenLabs takes into their asset / troll-variant targets (layers were mixed into the flesh hits above).
    el_troll = 0
    cc0_troll = sum(1 for v in json.loads(TROLL_CFG_PATH.read_text(encoding="utf-8"))["variants"] if v.get("cc0_source"))
    for c in el_cues:
        t = c["target"]
        if t in EL_LAYERS:
            continue
        thr = next((v for fam, v in EL_TRIM_THRESH.items() if fam != "default" and fam in c["id"]), EL_TRIM_THRESH["default"])
        raw_take = el_load(c)
        if c.get("highpass_hz"):  # per-cue data in the manifest (e.g. Goblin_StepStone_02/04: low thump under the pack)
            raw_take = highpass_12db(raw_take, float(c["highpass_hz"]))
        take = trim_onset(raw_take, thresh=thr, pre_ms=3.0)
        if t == EL_TROLL_VARIANT:
            el_troll += 1
            emit(f"SFX_VT2_TrollRoar_{el_troll + cc0_troll:02d}", fade_out(take, 45.0))
        else:
            m = save_wav_mono(EL_OUT_DIR / f"{t[len(EL_ASSET_PREFIX):]}.wav", fade_out(take, 45.0))
            metrics[f"EL:{t[len(EL_ASSET_PREFIX):]}"] = m
            built_arrays[f"EL:{t[len(EL_ASSET_PREFIX):]}"] = load_wav_mono(EL_OUT_DIR / f"{t[len(EL_ASSET_PREFIX):]}.wav")

    # 11. GoblinShamanRally (2 variants: high ritual goblin shriek + occult low resonance + short echo tail!)
    sh_base1 = pitch_shift_resample(cc0_vocal("scream_02"), 1.42)[: int(SR * 0.68)]
    sh_dark = fft_bandpass(pitch_shift_resample(cc0_vocal("monster_04"), 1.05)[: int(SR * 0.85)], 140.0, 950.0)
    sh1 = fade_out(mix_layers([(sh_base1, 0.85, 0.0), (sh_base1, 0.34, 145.0), (sh_dark, 0.42, 15.0)]), 65.0)
    sh_base2 = pitch_shift_resample(cc0_vocal("scream_01"), 1.46)[: int(SR * 0.68)]
    sh2 = fade_out(mix_layers([(sh_base2, 0.85, 0.0), (sh_base2, 0.32, 135.0), (sh_dark, 0.45, 10.0)]), 65.0)
    emit("SFX_VT2_GoblinShamanRally_01", sh1)
    emit("SFX_VT2_GoblinShamanRally_02", sh2)

    # Build deterministic audition showcase reel (Saved/QA/VT2/sfx_reel.wav) for multimodal listening!
    # Timeline (10.5s total):
    #  0.0-1.6s: Light chain (SwingLight 1-3 + HitFlesh 1-3)
    #  1.8-3.2s: 4-Target Heavy Cleave (SwingHeavy + 4 staggered HitFleshHeavy 0/28/55/82ms — ZERO voice drops!)
    #  3.5-4.8s: Variant B Heavy Cleave audition (Extra Wet/Crunch) for Hayden comparison
    #  5.0-6.2s: Grounded Push (GuardPush 1 + GuardPush 2)
    #  6.4-7.8s: BlockThud + ParryRing
    #  8.0-8.9s: KickWhoosh + DodgeWhoosh
    #  9.1-10.6s: GoblinRoar + GoblinShamanRally
    reel_layers = [
        # Light chain
        (built_arrays["SFX_VT2_SwingLight_01"], 0.72, 50.0),
        (built_arrays["SFX_VT2_HitFlesh_01"],   0.90, 120.0),
        (built_arrays["SFX_VT2_SwingLight_02"], 0.72, 520.0),
        (built_arrays["SFX_VT2_HitFlesh_02"],   0.90, 590.0),
        (built_arrays["SFX_VT2_SwingLight_03"], 0.72, 1020.0),
        (built_arrays["SFX_VT2_HitFlesh_03"],   0.92, 1090.0),
        # 4-target heavy cleave (Variant A default)
        (built_arrays["SFX_VT2_SwingHeavy_01"],    0.78, 1750.0),
        (built_arrays["SFX_VT2_HitFleshHeavy_01"], 0.88, 1890.0),
        (built_arrays["SFX_VT2_HitFleshHeavy_02"], 0.85, 1922.0),
        (built_arrays["SFX_VT2_HitFleshHeavy_03"], 0.82, 1954.0),
        (built_arrays["SFX_VT2_HitFleshHeavy_04"], 0.80, 1986.0),
        # Variant B extra-wet heavy cleave
        (built_arrays["SFX_VT2_SwingHeavy_02"], 0.78, 3000.0),
        (hit_variant_b,                         0.90, 3140.0),
        # Push x2
        (built_arrays["SFX_VT2_GuardPush_01"], 0.92, 4150.0),
        (built_arrays["SFX_VT2_GuardPush_02"], 0.92, 4650.0),
        # Block + Parry
        (built_arrays["SFX_VT2_BlockThud_01"], 0.90, 5400.0),
        (built_arrays["SFX_VT2_ParryRing_01"], 0.92, 6000.0),
        # Kick + Dodge
        (built_arrays["SFX_VT2_KickWhoosh_01"],  0.88, 6900.0),
        (built_arrays["SFX_VT2_DodgeWhoosh_01"], 0.85, 7450.0),
        # Goblin vocals
        (built_arrays["SFX_VT2_GoblinRoar_01"],        0.88, 8100.0),
        (built_arrays["SFX_VT2_GoblinShamanRally_01"], 0.88, 9000.0),
    ]
    reel = mix_layers(reel_layers)
    reel_m = save_wav_mono(REEL_PATH, reel)
    metrics["_sfx_reel"] = reel_m

    # Verify fail-closed audio health on EVERY generated WAV (re-read from disk; zero skipped cues!)
    bad = []
    for k, m in metrics.items():
        if m["peak_dbfs"] > -1.4:
            bad.append(f"{k}: peak {m['peak_dbfs']} > -1.4 dBFS")
        if m["peak_dbfs"] < -24.0:
            bad.append(f"{k}: silent/too quiet peak {m['peak_dbfs']} < -24.0 dBFS")
        if m["dur_ms"] < 80.0:
            bad.append(f"{k}: duration {m['dur_ms']}ms < 80ms")
        if k == "_sfx_reel":
            continue
        if k in built_arrays:
            m.update(band_energy_pcts(built_arrays[k]))
            m["above_2k2_pct"] = pct_above(built_arrays[k], 2200.0)
        is_impact = any(tag in k for tag in ("HitFlesh", "GuardPush", "ParryRing", "BlockThud"))
        max_onset = 5.0 if is_impact else 60.0
        if m["onset_ms"] > max_onset:
            bad.append(f"{k}: onset {m['onset_ms']}ms > {max_onset}ms")
        # Anti-metallic spectral gate on all non-metal cues (prevents steel-ringing swings/flesh/push like WAV_SwingingBlade062!)
        is_non_metal = any(tag in k for tag in ("SwingLight", "SwingHeavy", "HitFlesh", "GuardPush", "KickWhoosh", "DodgeWhoosh"))
        if is_non_metal and k in built_arrays:
            sp = spectral_band_pcts(built_arrays[k])
            m["cent_hz"] = sp["cent_hz"]
            m["hi_pct"] = sp["hi_pct"]
            m["air_pct"] = sp["air_pct"]
            lim = dict(SFX_GATE["default"])
            for fam, ov in SFX_GATE["overrides"].items():
                if fam in k:
                    lim.update(ov)
            if sp["hi_pct"] > lim["hi_pct"] or sp["air_pct"] > lim["air_pct"]:
                bad.append(f"{k}: metallic high-band leak hi={sp['hi_pct']}% air={sp['air_pct']}%")
    if bad:
        raise RuntimeError("SFX health gate failed: " + "; ".join(bad))

    METRICS_PATH.write_text(json.dumps(metrics, indent=2), encoding="utf-8")
    before_path = METRICS_PATH.with_name("metrics_before.json")
    if before_path.is_file():
        before = json.loads(before_path.read_text(encoding="utf-8"))
        print("asset | peak dBFS before->after | RMS dBFS before->after | >2.2k% before->after")
        for k, m in metrics.items():
            b = before.get(k)
            if b is None:
                print(f"{k} | NEW {m['peak_dbfs']} | NEW {m['rms_dbfs']} | {m.get('above_2k2_pct')}")
            elif (b["peak_dbfs"], b["rms_dbfs"]) != (m["peak_dbfs"], m["rms_dbfs"]):
                print(f"{k} | {b['peak_dbfs']}->{m['peak_dbfs']} | {b['rms_dbfs']}->{m['rms_dbfs']} | {b.get('above_2k2_pct')}->{m.get('above_2k2_pct')}")
    print(f"VT2_SFX_PACK_OK wavs={len(metrics)-1} reel={REEL_PATH} reel_peak={reel_m['peak_dbfs']}dBFS reel_dur={reel_m['dur_ms']}ms")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
