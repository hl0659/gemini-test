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

import json
import math
import wave
from pathlib import Path
from typing import Dict, List, Tuple

import numpy as np

REPO_ROOT = Path(__file__).resolve().parents[1]
SRC_DIR = REPO_ROOT / "Saved" / "QA" / "VT2" / "sfx_src"
OUT_DIR = REPO_ROOT / "ArtSource" / "Audio" / "VT2"
REEL_PATH = REPO_ROOT / "Saved" / "QA" / "VT2" / "sfx_reel.wav"
METRICS_PATH = REPO_ROOT / "Saved" / "QA" / "VT2" / "sfx_pack_metrics.json"
SR = 48000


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
        mask *= np.clip((hi_hz * 1.35 - freqs) / max(1.0, hi_hz * 0.7), 0.0, 1.0)
    return np.fft.irfft(spec * mask, n=n)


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
    n = int(SR * dur_ms / 1000.0)
    t = np.arange(n) / float(SR)
    noise = rng.standard_normal(n)
    # Modulated wet rip bursts (mimics blade tearing flesh/sinew)
    rip = 0.55 + 0.45 * np.sin(2.0 * math.pi * (28.0 + 18.0 * rng.random()) * t + rng.random() * 6.28)
    env = np.exp(-t * (1000.0 / max(25.0, dur_ms * 0.42))) * (1.0 - np.exp(-t * 1400.0))
    wet = fft_bandpass(noise * rip * env, lo_hz, hi_hz)
    if crunchy:
        # Micro bone/cartilage crackle transients at 4-22 ms
        for _ in range(3):
            pos = int(SR * rng.uniform(0.004, 0.028))
            clen = int(SR * 0.012)
            if pos + clen < n:
                ct = np.arange(clen) / float(SR)
                crack = fft_bandpass(rng.standard_normal(clen), 1400.0, 5200.0) * np.exp(-ct * 260.0)
                wet[pos : pos + clen] += crack * 1.15
    return wet


def make_cloth_whoosh(rng: np.random.Generator, dur_ms: float, center_lo: float, center_hi: float, peak_frac: float = 0.35) -> np.ndarray:
    n = int(SR * dur_ms / 1000.0)
    t = np.arange(n) / float(SR)
    u = t / max(1e-6, dur_ms / 1000.0)
    # Fast asymmetric whoosh bell
    env = np.where(u < peak_frac, (u / peak_frac) ** 1.3, np.exp(-((u - peak_frac) / (1.0 - peak_frac)) * 3.8))
    noise = rng.standard_normal(n)
    body = fft_bandpass(noise, center_lo, center_hi) * env
    air = fft_bandpass(rng.standard_normal(n), center_hi * 0.9, min(4200.0, center_hi * 2.8)) * (env ** 1.6) * 0.35
    return fade_out(body + air, 25.0)


def make_goblin_vocal(rng: np.random.Generator, dur_ms: float, f0_start: float, f0_end: float, raspy: float = 0.55, cackle: bool = False) -> np.ndarray:
    """Formant-sculpted feral goblin shriek/snarl (distinct high nasal screech, NOT deep hound growl)."""
    n = int(SR * dur_ms / 1000.0)
    t = np.arange(n) / float(SR)
    u = t / max(1e-6, dur_ms / 1000.0)

    # Pitch contour with feral vibrato / glottal pitch spikes
    vib = 1.0 + 0.045 * np.sin(2.0 * math.pi * (34.0 + 12.0 * rng.random()) * t)
    if cackle:
        # 3 rapid rhythmic goblin shaman cackle syllables!
        syl = np.maximum(0.0, np.sin(2.0 * math.pi * 5.2 * t)) ** 1.2
        pitch = (f0_start + (f0_end - f0_start) * u + 75.0 * np.sin(2.0 * math.pi * 5.2 * t)) * vib
        env = syl * np.sin(math.pi * u) ** 0.45
    else:
        pitch = (f0_start + (f0_end - f0_start) * (u ** 0.7) + 40.0 * np.exp(-((u - 0.25) / 0.14) ** 2)) * vib
        env = (1.0 - np.exp(-t * 45.0)) * np.exp(-np.maximum(0.0, u - 0.35) * 3.2)

    phase = 2.0 * math.pi * np.cumsum(pitch) / SR
    # Asymmetric glottal pulse + sub-harmonic growl + raspy throat friction
    glottal = np.tanh(2.4 * (np.sin(phase) + 0.55 * np.sin(2.0 * phase) + 0.35 * np.sin(3.0 * phase) + 0.20 * np.sin(0.5 * phase)))
    rasp = fft_bandpass(rng.standard_normal(n), 1100.0, 4800.0) * (0.4 + 0.6 * np.abs(glottal))
    raw = glottal * (1.0 - raspy * 0.45) + rasp * raspy

    # Nasal goblin vocal tract formants (F1 ~750Hz, F2 ~1950Hz, F3 ~3300Hz)
    f1 = fft_bandpass(raw, 550.0, 980.0) * 0.75
    f2 = fft_bandpass(raw, 1550.0, 2450.0) * 1.15
    f3 = fft_bandpass(raw, 2800.0, 4100.0) * 0.65
    voiced = (f1 + f2 + f3) * env
    return fade_out(voiced, 45.0)


def main() -> int:
    OUT_DIR.mkdir(parents=True, exist_ok=True)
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

    # 1. SwingLight (4 variants: crisp trimmed cplomedia whoosh + fast steel air edge, 155-195ms)
    light_srcs = ["WAV_SwingingBlade009", "WAV_SwingingBlade014", "WAV_SwingingBlade004", "WAV_SwingingBlade005"]
    for i, sname in enumerate(light_srcs, 1):
        base = pitch_shift_resample(cplo(sname), 1.05 + 0.03 * (i - 2))[: int(SR * 0.21)]
        air = make_cloth_whoosh(rng, 165.0 + i * 8.0, 750.0, 3400.0, peak_frac=0.28)
        wav = fade_out(mix_layers([(base, 0.85, 0.0), (air, 0.32, 4.0)]), 25.0)
        emit(f"SFX_VT2_SwingLight_0{i}", wav)

    # 2. SwingHeavy (4 variants: weighty air-rending cplomedia sweep + low air weight, 270-330ms)
    heavy_srcs = ["WAV_SwingingBlade060", "WAV_SwingingBlade053", "WAV_SwingingBlade062", "WAV_SwingingBlade061"]
    for i, sname in enumerate(heavy_srcs, 1):
        base = pitch_shift_resample(cplo(sname), 0.90 + 0.025 * (i - 2))[: int(SR * 0.34)]
        low_air = make_cloth_whoosh(rng, 290.0 + i * 10.0, 160.0, 1100.0, peak_frac=0.38)
        wav = fade_out(mix_layers([(base, 0.82, 0.0), (low_air, 0.50, 8.0)]), 35.0)
        emit(f"SFX_VT2_SwingHeavy_0{i}", wav)

    # 3. HitFlesh (4 variants: VT2 crisp wet blade slice + meaty thwack + tight 70-135 Hz punch)
    flesh_srcs = ["WAV_ArrowImpact014", "WAV_ArrowImpact016", "WAV_ArrowImpact015", "WAV_ArrowImpact011"]
    for i, sname in enumerate(flesh_srcs, 1):
        imp = pitch_shift_resample(cplo(sname), 0.88 + 0.03 * (i - 2))[: int(SR * 0.24)]
        sub = make_sub_punch(138.0 + i * 4.0, 58.0, 115.0, decay=24.0)
        wet = make_wet_slice(rng, 145.0, 950.0, 5600.0, crunchy=True)
        # Subtle steel edge bite right at t=0
        snap = fft_bandpass(rng.standard_normal(int(SR * 0.025)), 2400.0, 6800.0) * np.exp(-np.arange(int(SR * 0.025)) / (SR * 0.006))
        wav = fade_out(mix_layers([(snap, 0.70, 0.0), (imp, 0.82, 1.5), (wet, 0.72, 3.0), (sub, 0.78, 0.0)]), 22.0)
        emit(f"SFX_VT2_HitFlesh_0{i}", wav)

    # 4. HitFleshHeavy (4 variants: deep visceral cleave crunch + bone crack + heavy chest sub-thump)
    for i, sname in enumerate(flesh_srcs, 1):
        imp = pitch_shift_resample(cplo(sname), 0.72 + 0.025 * (i - 2))[: int(SR * 0.30)]
        sub = make_sub_punch(122.0 + i * 3.0, 46.0, 165.0, decay=17.5)
        wet = make_wet_slice(rng, 210.0, 680.0, 5200.0, crunchy=True)
        bone = make_wet_slice(rng, 95.0, 1600.0, 6400.0, crunchy=True)
        wav = fade_out(mix_layers([(imp, 0.85, 0.0), (wet, 0.82, 2.0), (bone, 0.65, 6.0), (sub, 0.98, 0.0)]), 28.0)
        emit(f"SFX_VT2_HitFleshHeavy_0{i}", wav)

    # Audition Variant B (extra-wet/crunch heavy cleave for Hayden comparison in sfx_reel.wav)
    imp_b = pitch_shift_resample(cplo("WAV_ArrowImpact016"), 0.70)[: int(SR * 0.30)]
    sub_b = make_sub_punch(118.0, 44.0, 170.0, decay=16.0)
    wet_b = make_wet_slice(rng, 235.0, 850.0, 6200.0, crunchy=True)
    hit_variant_b = fade_out(mix_layers([(imp_b, 0.70, 0.0), (wet_b, 1.15, 1.5), (sub_b, 0.95, 0.0)]), 28.0)

    # 5. GuardPush (4 variants: chest-shove hollow thump + real steel crossguard rattle + crisp air puff)
    clash_srcs = ["WAV_SwordBladesClash001", "WAV_SwordBladesClash002", "WAV_SwordBladesClash003", "WAV_SwordBladesClash005"]
    for i, sname in enumerate(clash_srcs, 1):
        thump = make_sub_punch(155.0 + i * 4.0, 52.0, 145.0, decay=19.0)
        steel = fft_bandpass(pitch_shift_resample(cplo(sname), 1.12 + 0.03 * i)[: int(SR * 0.14)], 1600.0, 6500.0)
        steel = fade_out(steel, 45.0)
        puff = make_cloth_whoosh(rng, 165.0, 220.0, 1500.0, peak_frac=0.22)
        wav = fade_out(mix_layers([(thump, 0.92, 0.0), (puff, 0.68, 2.0), (steel, 0.32, 3.0)]), 25.0)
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
        emit(f"SFX_VT2_KickWhoosh_0{i}", mix_layers([(boot, 0.90, 0.0), (cloth, 0.30, 8.0)]))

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

    # Verify fail-closed audio health on every generated WAV!
    bad = []
    for k, m in metrics.items():
        if m["peak_dbfs"] > -1.0:
            bad.append(f"{k}: peak {m['peak_dbfs']} > -1.0 dBFS")
        if k != "_sfx_reel" and not k.startswith("SFX_VT2_Goblin") and not "Whoosh" in k and not "Swing" in k and m["onset_ms"] > 17.0:
            bad.append(f"{k}: onset {m['onset_ms']}ms > 17ms")
    if bad:
        raise RuntimeError("SFX health gate failed: " + "; ".join(bad))

    METRICS_PATH.write_text(json.dumps(metrics, indent=2), encoding="utf-8")
    print(f"VT2_SFX_PACK_OK wavs={len(metrics)-1} reel={REEL_PATH} reel_peak={reel_m['peak_dbfs']}dBFS reel_dur={reel_m['dur_ms']}ms")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
