#!/usr/bin/env python3
"""Pure-Python test for the ElevenLabs manifest validation in tools/build_vt2_sfx_pack.py.
Each failure mode must raise; the clean case must pass. Run: python tools/test_build_vt2_sfx_pack.py"""
from __future__ import annotations

import hashlib
import json
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import build_vt2_sfx_pack as b  # noqa: E402


def entry(**kw):
    e = {"id": "a", "prompt": "p", "duration_seconds": 1.0, "model": "m", "chosen_take": "t.wav",
         "sha256": "", "date": "2026-12-14", "target": "/Game/Audio/Combat/SFX_Ashen_Fireball_Cast",
         "source_format": "mp3", "conversion": "wav_48k_16"}
    e.update(kw)
    return e


def make_wav(rate=48000, width=2):
    import io, wave
    buf = io.BytesIO()
    with wave.open(buf, "wb") as w:
        w.setnchannels(1); w.setsampwidth(width); w.setframerate(rate)
        w.writeframes(b"\0" * width * 480)
    return buf.getvalue()


def run(cues, wav_bytes=None):
    wav_bytes = make_wav() if wav_bytes is None else wav_bytes
    with tempfile.TemporaryDirectory() as d:
        root = Path(d)
        if wav_bytes is not None:
            (root / "t.wav").write_bytes(wav_bytes)
        for c in cues:
            if c["sha256"] == "":
                c["sha256"] = hashlib.sha256(wav_bytes or b"").hexdigest()
        (root / "m.json").write_text(json.dumps({"cues": cues}), encoding="utf-8")
        return b.load_elevenlabs_manifest(root / "m.json", root)


def expect_fail(name, needle, *a, **k):
    try:
        run(*a, **k)
    except RuntimeError as ex:
        assert needle in str(ex), f"{name}: wrong error: {ex}"
        print(f"ok  {name}")
        return
    raise AssertionError(f"{name}: expected failure, got pass")


assert run([entry()])[0]["id"] == "a"; print("ok  clean manifest passes")
assert run([]) == []; print("ok  empty manifest passes")
expect_fail("missing take", "take not found", [entry(chosen_take="nope.wav", sha256="00")])
expect_fail("sha mismatch", "sha256 mismatch", [entry(sha256="00" * 32)])
expect_fail("unknown target", "unknown target", [entry(target="Bogus")])
expect_fail("missing field", "missing field 'prompt'", [entry(prompt="")])
expect_fail("duplicate id", "duplicate id", [entry(), entry()])
expect_fail("lfs pointer", "unsmudged LFS pointer", [entry()], wav_bytes=b"version https://git-lfs.github.com/spec/v1\n")
expect_fail("wrong sample rate", "48 kHz 16-bit", [entry()], wav_bytes=make_wav(rate=44100))
expect_fail("wrong bit depth", "48 kHz 16-bit", [entry()], wav_bytes=make_wav(width=3))
expect_fail("missing source_format", "missing field 'source_format'", [entry(source_format="")])
assert b.el_target_ok("layer_light") and b.el_target_ok("troll_roar_variant") and b.el_target_ok("/Game/Audio/Combat/" + "X")
assert not b.el_target_ok("/Game/Audio/Combat/") and not b.el_target_ok("/Game/" + "Other/X") and not b.el_target_ok("/Game/Audio/Combat/" + "a/b")
assert b.el_target_ok("layer_light") and b.el_target_ok("troll_roar_variant") and b.el_target_ok("/Game/Audio/Combat/" + "X")
assert not b.el_target_ok("/Game/Audio/Combat/") and not b.el_target_ok("/Game/" + "Other/X") and not b.el_target_ok("/Game/Audio/Combat/" + "a/b")
print("ok  target rules")
assert run([entry(highpass_hz=200)])[0]["highpass_hz"] == 200; print("ok  highpass_hz accepted")
expect_fail("highpass too low", "'highpass_hz' must be a number", [entry(highpass_hz=5)])
expect_fail("highpass not a number", "'highpass_hz' must be a number", [entry(highpass_hz="200")])
import numpy as np  # noqa: E402
t = np.arange(48000) / 48000.0
lo, hi = np.sin(2 * np.pi * 50 * t), np.sin(2 * np.pi * 2000 * t)
g = lambda x: float(np.sqrt(np.mean(b.highpass_12db(x, 200.0) ** 2)) / np.sqrt(np.mean(x ** 2)))
assert g(lo) < 0.08 and g(hi) > 0.99, (g(lo), g(hi)); print(f"ok  highpass_12db: 50 Hz x{g(lo):.3f}, 2 kHz x{g(hi):.3f}")
print("TEST_BUILD_VT2_SFX_PACK_OK")
