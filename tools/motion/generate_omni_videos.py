#!/usr/bin/env python3
"""
Ashen Spire — Gemini Omni 1.2 Flash Studio Motion Video Generator
=================================================================
Reads GEMINI_API_KEY exclusively from the gitignored workspace `.env` file,
uses explicit `api_version="v1beta"` for `gemini-omni-1.2-flash` Interactions API,
uploads unique studio start frames once via Files API, and generates locked-camera
motion videos in parallel for NVIDIA GEM-X 77-joint SOMA extraction.
"""

from __future__ import annotations

import argparse
import base64
from concurrent.futures import ThreadPoolExecutor, as_completed
import json
import mimetypes
import sys
import time
from pathlib import Path
from typing import Any

from google import genai
from google.genai import types
import os
_REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))  # repo root, resolved from this file

REPO_ROOT = Path(_REPO)
ENV_FILE = REPO_ROOT / ".env"
DEFAULT_MODEL = "gemini-omni-1.2-flash"


def load_env_key() -> str:
    if not ENV_FILE.exists():
        raise FileNotFoundError(f"Missing gitignored .env file at {ENV_FILE}")
    for raw in ENV_FILE.read_text(encoding="utf-8").splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        if line.startswith("GEMINI_API_KEY="):
            return line.split("=", 1)[1].strip().strip('"').strip("'")
    raise KeyError(f"GEMINI_API_KEY not found in {ENV_FILE}")


def upload_unique_images(client: genai.Client, jobs: list[dict[str, Any]]) -> dict[str, tuple[str, str]]:
    unique_paths: list[str] = []
    for job in jobs:
        for field in ("first_frame", "last_frame"):
            p = job.get(field)
            if p and p not in unique_paths:
                unique_paths.append(p)

    uploaded: dict[str, tuple[str, str]] = {}
    for p_str in unique_paths:
        p = Path(p_str)
        if not p.exists():
            raise FileNotFoundError(f"Input image not found: {p}")
        mime, _ = mimetypes.guess_type(str(p))
        mime = mime or "image/jpeg"
        print(f"[UPLOAD] {p.name} ({p.stat().st_size} bytes, {mime})...", flush=True)
        fobj = client.files.upload(file=str(p), config={"mime_type": mime})
        while getattr(fobj.state, "name", str(fobj.state)) == "PROCESSING":
            time.sleep(1.5)
            fobj = client.files.get(name=fobj.name)
        state = getattr(fobj.state, "name", str(fobj.state))
        if state != "ACTIVE":
            raise RuntimeError(f"File upload failed for {p.name}: state={state}")
        uri = f"https://generativelanguage.googleapis.com/files/{fobj.name.split('/')[-1]}"
        uploaded[p_str] = (uri, mime)
        print(f"[UPLOAD] ACTIVE -> {fobj.name}", flush=True)
    return uploaded


def run_one_job(
    api_key: str,
    job: dict[str, Any],
    uploaded: dict[str, tuple[str, str]],
    model: str,
) -> dict[str, Any]:
    out_path = Path(job["output"])
    out_path.parent.mkdir(parents=True, exist_ok=True)
    name = out_path.name
    t0 = time.time()

    client = genai.Client(
        api_key=api_key,
        http_options=types.HttpOptions(api_version="v1beta", timeout=600_000),
    )

    input_parts: list[dict[str, Any]] = []
    first_f = job.get("first_frame")
    last_f = job.get("last_frame")
    if first_f:
        uri, mime = uploaded[first_f]
        input_parts.append({"type": "image", "uri": uri, "mime_type": mime})
    if last_f and last_f != first_f:
        uri, mime = uploaded[last_f]
        input_parts.append({"type": "image", "uri": uri, "mime_type": mime})
    elif last_f and last_f == first_f:
        uri, mime = uploaded[first_f]
        input_parts.append({"type": "image", "uri": uri, "mime_type": mime})

    input_parts.append({"type": "text", "text": job["prompt"].strip()})

    dur = job.get("duration")
    dur_str = f"{int(dur)}s" if dur is not None else "4s"
    video_config: dict[str, Any] = {
        "type": "video",
        "delivery": "uri",
        "aspect_ratio": job.get("aspect_ratio", "16:9"),
        "resolution": job.get("resolution", "720p"),
        "duration": dur_str,
    }

    print(f"[OMNI] Generating {name} ({dur_str}, {video_config['resolution']})...", flush=True)
    interaction = client.interactions.create(
        model=model,
        input=input_parts,
        response_format=video_config,
    )

    out_vid = getattr(interaction, "output_video", None)
    if not out_vid:
        raise RuntimeError(f"No output_video in interaction {getattr(interaction, 'id', None)}")

    if getattr(out_vid, "data", None):
        raw_bytes = base64.b64decode(out_vid.data)
        out_path.write_bytes(raw_bytes)
    elif getattr(out_vid, "uri", None):
        vid_bytes = client.files.download(file=out_vid.uri)
        out_path.write_bytes(vid_bytes)
    else:
        raise RuntimeError(f"output_video has neither data nor uri for {name}")

    dt = time.time() - t0
    size_kb = out_path.stat().st_size / 1024.0
    print(f"[OMNI] DONE {name} ({size_kb:.1f} KB in {dt:.1f}s) -> {out_path}", flush=True)
    return {
        "output": str(out_path),
        "interaction_id": getattr(interaction, "id", None),
        "size_bytes": out_path.stat().st_size,
        "elapsed_s": round(dt, 1),
    }


def main() -> int:
    ap = argparse.ArgumentParser(description="Generate Gemini Omni 1.2 Flash studio motion videos")
    ap.add_argument("--batch", type=Path, required=True)
    ap.add_argument("--concurrency", type=int, default=3)
    ap.add_argument("--model", type=str, default=DEFAULT_MODEL)
    args = ap.parse_args()

    api_key = load_env_key()
    jobs = json.loads(args.batch.read_text(encoding="utf-8"))
    if not isinstance(jobs, list) or not jobs:
        raise ValueError("Batch JSON must be a non-empty list")

    upload_client = genai.Client(
        api_key=api_key,
        http_options=types.HttpOptions(api_version="v1beta", timeout=120_000),
    )
    uploaded = upload_unique_images(upload_client, jobs)

    results = []
    failures = []
    with ThreadPoolExecutor(max_workers=max(1, args.concurrency)) as ex:
        futs = {ex.submit(run_one_job, api_key, j, uploaded, args.model): j for j in jobs}
        for fut in as_completed(futs):
            j = futs[fut]
            try:
                results.append(fut.result())
            except Exception as e:
                print(f"[OMNI] FAILED {Path(j['output']).name}: {type(e).__name__}: {e}", flush=True)
                failures.append({"output": j["output"], "error": f"{type(e).__name__}: {e}"})

    summary = {"total": len(jobs), "success": len(results), "failed": len(failures), "results": results, "failures": failures}
    print(json.dumps(summary, indent=2), flush=True)
    return 0 if not failures else 1


if __name__ == "__main__":
    sys.exit(main())
