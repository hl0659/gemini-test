#!/usr/bin/env python3
"""Ashen Spire — Interactive GEM-X Webcam Motion Studio (1P + 3P Rapid-Take Loop).

Stand in front of your webcam, say "Action" (or press Space) -> 3-2-1 beep countdown ->
perform a sword swing or kick -> say "Cut" (or press Space) -> GPU GEM-X + Blender retarget
automatically runs in ~15-25s and immediately loops John in 1P (Split-Rig clipped) + 3P!

Voice commands (offline Windows System.Speech):
  "action" / "start recording"  -> start 3-2-1 countdown & record
  "cut" / "stop recording"      -> stop recording & process take
  "first person" / "third person" / "split view" / "overlay view" -> switch preview
  "keep take" / "save take"     -> copy take FBX/NPZ/MP4 to ArtSource/Motion/hayden_gemx/kept/

Keyboard hotkeys:
  SPACE : Start / Stop recording
  2 / 1 / 3 / O : Preview mode (Split 1P|3P / 1P / 3P / Webcam Skeleton Overlay)
  L : Live webcam view
  F : Toggle 1P framing boost (Split-Rig Arms1P offset vs Raw Eyes)
  K : Keep current take (copies FBX + NPZ + previews into kept/)
  Q / ESC : Quit

Headless self-test (no webcam/GUI required):
  python tools/motion/webcam_studio.py --video <path.mp4> --no-gui
"""
from __future__ import annotations

import argparse
import json
import math
import os
import queue
import shutil
import subprocess
import sys
import threading
import time
import winsound
from datetime import datetime
from pathlib import Path

# Prepend PyTorch's lib folder so onnxruntime-gpu finds cudnn64_9.dll cleanly on Windows
import torch

_TORCH_LIB = os.path.join(os.path.dirname(torch.__file__), "lib")
if os.path.isdir(_TORCH_LIB):
    os.environ["PATH"] = _TORCH_LIB + os.pathsep + os.environ.get("PATH", "")
    if hasattr(os, "add_dll_directory"):
        os.add_dll_directory(_TORCH_LIB)

import cv2  # noqa: E402
import numpy as np  # noqa: E402

_TOOLS_DIR = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(_TOOLS_DIR))
sys.path.insert(0, str(Path(__file__).resolve().parent))
from ashen_paths import REPO_ROOT, blender_exe, local_ai_repos, repo_path  # noqa: E402
from stick_tracker import StickColorSpec, detect_marker_2d, sample_hsv_patch, track_stick_video  # noqa: E402

def _resolve_gemx_root() -> Path:
    if os.environ.get("ASHEN_LOCAL_AI_REPOS"):
        return local_ai_repos() / "gem-x"
    import gem
    return Path(gem.__file__).resolve().parents[1]


GEMX_ROOT = _resolve_gemx_root()
GEMX_CONFIG = GEMX_ROOT / "weights" / "body_video_native77.yaml"
SOMA_ASSETS = GEMX_ROOT / "assets" / "soma"
VOICE_SCRIPT = Path(__file__).resolve().parent / "voice_listener.ps1"
RETARGET_SCRIPT = _TOOLS_DIR / "blender" / "retarget_soma_to_john.py"
DEFAULT_OUT_ROOT = repo_path("ArtSource", "Motion", "hayden_gemx", "studio_takes")
KEPT_ROOT = repo_path("ArtSource", "Motion", "hayden_gemx", "kept")

# Exact det=+1 orthogonal basis change from SOMA (Left=+X, Up=+Y, Fwd=+Z)
# to Ashen/Blender (Right=+X, Fwd=+Y, Up=+Z)
C_SOMA_TO_ASHEN = np.array(
    [
        [-1.0, 0.0, 0.0, 0.0],
        [ 0.0, 0.0, 1.0, 0.0],
        [ 0.0, 1.0, 0.0, 0.0],
        [ 0.0, 0.0, 0.0, 1.0],
    ],
    dtype=np.float32,
)
C_INV = C_SOMA_TO_ASHEN.T


def play_beeps(tones: list[tuple[int, int]]):
    """Play non-blocking Windows audio cues so Hayden can hear state changes across the room."""
    def _run():
        for freq, ms in tones:
            try:
                winsound.Beep(freq, ms)
            except RuntimeError:
                pass
    threading.Thread(target=_run, daemon=True).start()


class VoiceListener:
    """Spawns tools/motion/voice_listener.ps1 and feeds recognized commands into a thread-safe queue."""

    def __init__(self, enabled: bool = True):
        self.queue: queue.Queue[tuple[str, float, str]] = queue.Queue()
        self.status = "OFF"
        self.proc: subprocess.Popen | None = None
        self._stop = False
        if not enabled or not VOICE_SCRIPT.exists():
            return
        try:
            self.proc = subprocess.Popen(
                ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(VOICE_SCRIPT)],
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                text=True,
                bufsize=1,
            )
            self.status = "STARTING"
            threading.Thread(target=self._reader, daemon=True).start()
        except Exception as exc:
            self.status = f"ERR:{exc}"

    def _reader(self):
        assert self.proc is not None and self.proc.stdout is not None
        for raw in self.proc.stdout:
            if self._stop:
                break
            line = raw.strip()
            if line.startswith("VOICE_READY:"):
                self.status = "LISTENING"
            elif line.startswith("VOICE_ERROR:"):
                self.status = "NO MIC"
            elif line.startswith("VOICE:"):
                parts = line[6:].split("|")
                if len(parts) >= 3:
                    self.queue.put((parts[0], float(parts[1]), parts[2]))

    def close(self):
        self._stop = True
        if self.proc is not None:
            try:
                self.proc.terminate()
            except Exception:
                pass


MOVE_TAGS = [
    "L1_Slash",
    "L2_Return",
    "L3_Finisher",
    "H1_Heavy",
    "Block",
    "Push",
    "PushAttack",
    "Kick",
    "GuardIdle",
    "Enemy_3P_Attack",
    "Enemy_3P_Idle",
    "Other",
]


class CancelledTakeError(Exception):
    """Raised when the user cancels/trashes a take mid-solve."""


def append_kept_index(meta: dict):
    """Append saved take metadata into kept/takes_index.json so agents & Hayden have a clean catalog."""
    KEPT_ROOT.mkdir(parents=True, exist_ok=True)
    idx_path = KEPT_ROOT / "takes_index.json"
    entries = []
    if idx_path.exists():
        try:
            entries = json.loads(idx_path.read_text(encoding="utf-8"))
            if not isinstance(entries, list):
                entries = []
        except Exception:
            entries = []
    entries.append(meta)
    idx_path.write_text(json.dumps(entries, indent=2), encoding="utf-8")


class GemXRunner:
    """In-process GPU GEM-X runner (CUDA YOLOX + CUDA ViTPose/Motion + warm SOMA FK adapter)."""

    def __init__(self):
        self._adapter = None
        self._config = None

    def _ensure_ready(self):
        if self._config is None:
            from gem.inference.body_video import load_body_video_config
            cfg = load_body_video_config(GEMX_CONFIG)
            cfg.setdefault("camera", {})["mode"] = "static"
            cfg.setdefault("detector", {})["device"] = "cuda"
            self._config = cfg

        if self._adapter is None:
            from gem.common.soma import SomaFixedGs1BodyAdapter, SomaRuntimeConfig
            self._adapter = SomaFixedGs1BodyAdapter(
                SomaRuntimeConfig(
                    data_root=SOMA_ASSETS,
                    device="cuda",
                    lod="xlo",
                    mode="warp",
                    apply_correctives=False,
                    enable_procedural_transforms=True,
                    procedural_reference="runtime",
                )
            )

    def run_take(
        self,
        video_path: Path,
        take_dir: Path,
        take_name: str,
        arms1p_offset: str,
        status_cb=None,
        cancel_event: threading.Event | None = None,
        stick_spec: StickColorSpec | None = None,
        stick_len_m: float = 0.80,
    ) -> dict:
        from gem.inference.body_video import run_body_video
        from gem.inference.postprocess import postprocess_motion_result
        from gem.inference.serialization import save_predictions

        def _check_cancel():
            if cancel_event is not None and cancel_event.is_set():
                raise CancelledTakeError("Cancelled by user")

        def _say(msg: str):
            _check_cancel()
            print(f"[STUDIO] {msg}", flush=True)
            if status_cb:
                status_cb(msg)

        t_all = time.time()
        self._ensure_ready()
        _check_cancel()

        # 1. Run GPU GEM-X + SOMA contact/CCD IK postprocess
        t0 = time.time()
        _say("1/4 GEM-X GPU tracking & 3D solve...")
        result = run_body_video(
            video_path,
            self._config,
            device="cuda",
            progress=lambda m: _say(f"1/4 GEM-X: {m}"),
        )
        _say("1/4 GEM-X: SOMA contact/IK postprocess...")
        result = postprocess_motion_result(
            result,
            soma_assets=SOMA_ASSETS,
            device="cuda",
        )
        _check_cancel()
        pt_path = take_dir / f"{take_name}_gemx.pt"
        save_predictions(result, pt_path)
        t_gemx = time.time() - t0

        # 2. Export canonical SOMA .npz (+ optional colored-tip stick 3D tracking!)
        t0 = time.time()
        _say("2/4 Exporting SOMA .npz + tracking stick tip & overlay...")
        npz_path = take_dir / f"{take_name}_soma.npz"
        stick_data = self._export_soma_and_stick(
            result, video_path, npz_path, stick_spec=stick_spec, stick_len_m=stick_len_m
        )
        _check_cancel()

        # 3. Render fast 2D skeleton + stick overlay on webcam video (~1-2s)
        overlay_mp4 = take_dir / "preview_overlay.mp4"
        self._render_fast_overlay(result, video_path, overlay_mp4, stick_data=stick_data)
        _check_cancel()
        t_overlay = time.time() - t0

        # 4. Retarget to John + render Split-Rig 1P + 3/4 preview MP4s in Blender (cancellable!)
        t0 = time.time()
        _say("3/4 Blender retarget -> John + rendering 1P & 3P views...")
        cmd = [
            str(blender_exe()),
            "--background",
            "--python-exit-code", "1",
            "--python", str(RETARGET_SCRIPT),
            "--",
            "--npz", str(npz_path),
            "--out-dir", str(take_dir),
            "--name", take_name,
            "--render-preview",
            "--res-x", "576",
            "--res-y", "384",
            "--arms1p-offset", arms1p_offset,
        ]
        log_path = take_dir / "blender_retarget.log"
        with open(log_path, "w", encoding="utf-8", errors="replace") as log_f:
            proc = subprocess.Popen(cmd, stdout=log_f, stderr=subprocess.STDOUT, text=True)
            while proc.poll() is None:
                if cancel_event is not None and cancel_event.is_set():
                    proc.terminate()
                    try:
                        proc.wait(timeout=3)
                    except subprocess.TimeoutExpired:
                        proc.kill()
                    raise CancelledTakeError("Cancelled during Blender render")
                time.sleep(0.15)
        out_txt = log_path.read_text(encoding="utf-8", errors="replace") if log_path.exists() else ""
        if proc.returncode != 0:
            raise RuntimeError(f"Blender retarget failed ({proc.returncode}):\n{out_txt[-1200:]}")
        _check_cancel()
        t_blender = time.time() - t0

        ret_json = json.loads((take_dir / "retarget_result.json").read_text(encoding="utf-8"))
        summary = {
            "take_name": take_name,
            "take_dir": str(take_dir),
            "webcam_mp4": str(video_path),
            "pt_path": str(pt_path),
            "npz_path": str(npz_path),
            "fbx_path": ret_json["fbx"],
            "mp4_1p": ret_json["mp4_1p"],
            "mp4_3p": ret_json["mp4_3p"],
            "mp4_split": ret_json["mp4_split"],
            "mp4_overlay": str(overlay_mp4),
            "frames": ret_json["frames"],
            "duration_s": ret_json["duration_s"],
            "stick_tracked_pct": ret_json.get("stick_tracked_pct", 0.0),
            "timings_s": {
                "gemx_gpu": round(t_gemx, 2),
                "npz_overlay": round(t_overlay, 2),
                "blender_retarget_render": round(t_blender, 2),
                "total": round(time.time() - t_all, 2),
            },
        }
        (take_dir / "take_summary.json").write_text(json.dumps(summary, indent=2), encoding="utf-8")
        _say(f"Done in {summary['timings_s']['total']:.1f}s!")
        return summary

    def _export_soma_and_stick(
        self,
        data: dict,
        video_path: Path,
        npz_path: Path,
        stick_spec: StickColorSpec | None = None,
        stick_len_m: float = 0.80,
    ) -> dict | None:
        params_g = data["pred_soma_params_global"]
        params_c = data["pred_soma_params_incam"]
        prev_tf32 = torch.backends.cuda.matmul.allow_tf32
        torch.backends.cuda.matmul.allow_tf32 = False
        try:
            with torch.inference_mode():
                out_g = self._adapter(
                    global_orient=params_g["global_orient"].to("cuda"),
                    body_pose=params_g["body_pose"].to("cuda"),
                    transl=params_g["transl"].to("cuda"),
                    identity_coeffs=params_g["identity_coeffs"].to("cuda"),
                    scale_params=params_g["scale_params"].to("cuda"),
                    pose2rot=True,
                    return_joints_only=False,
                )
                rt = self._adapter.runtime
                all_names = list(rt.public_joint_names)
                all_parents = [int(p) for p in rt.public_joint_parent_ids.cpu().tolist()]
                rt.prepare_identity(
                    identity_coeffs=torch.zeros(1, rt.identity_model.num_identity_coeffs, device="cuda"),
                    scale_params=torch.zeros(1, len(rt.scale_param_names), device="cuda"),
                )
                bind_mats = rt.public_bind_transforms_world().detach().cpu().numpy()
                if bind_mats.ndim == 4:
                    bind_mats = bind_mats[0]
                world_mats = out_g["transforms"][0].detach().cpu().numpy()

                J = world_mats.shape[1]
                if J == len(all_names) - 1:
                    names = all_names[1:]
                    parents = [p - 1 for p in all_parents[1:]]
                    bind_mats = bind_mats[1:]
                else:
                    names = all_names[:J]
                    parents = all_parents[:J]
                    bind_mats = bind_mats[:J]

                bind_ashen = (C_SOMA_TO_ASHEN @ bind_mats.astype(np.float32)) @ C_INV
                world_ashen = (C_SOMA_TO_ASHEN @ world_mats.astype(np.float32)) @ C_INV
                logits = data.get("static_conf_logits")
                if logits is not None:
                    contacts = torch.sigmoid(logits[0].float()).detach().cpu().numpy().astype(np.float32)
                else:
                    contacts = np.zeros((world_ashen.shape[0], 6), dtype=np.float32)
                fps = float(data.get("fps", 30.0))
                if "timeline" in data and isinstance(data["timeline"], dict) and "fps" in data["timeline"]:
                    fps = float(data["timeline"]["fps"])

                stick_data = None
                extra_npz = {}
                if stick_spec is not None and "RightHand" in names:
                    out_c = self._adapter(
                        global_orient=params_c["global_orient"].to("cuda"),
                        body_pose=params_c["body_pose"].to("cuda"),
                        transl=params_c["transl"].to("cuda"),
                        identity_coeffs=params_c["identity_coeffs"].to("cuda"),
                        scale_params=params_c["scale_params"].to("cuda"),
                        pose2rot=True,
                        return_joints_only=False,
                    )
                    incam_mats = out_c["transforms"][0].detach().cpu().numpy()
                    rh_i = names.index("RightHand")
                    idx_i = names.index("RightHandIndex1") if "RightHandIndex1" in names else rh_i
                    pnk_i = names.index("RightHandPinky1") if "RightHandPinky1" in names else rh_i
                    K_seq = torch.as_tensor(data["conditions"]["K_fullimg"]).cpu().numpy()[0]
                    stick_data = track_stick_video(
                        video_path=video_path,
                        spec=stick_spec,
                        stick_len_m=stick_len_m,
                        K_seq=K_seq,
                        hand_mats_incam=incam_mats[:, rh_i],
                        hand_mats_global=world_mats[:, rh_i],
                        index1_pos_incam=incam_mats[:, idx_i, :3, 3],
                        pinky1_pos_incam=incam_mats[:, pnk_i, :3, 3],
                        c_soma_to_ashen=C_SOMA_TO_ASHEN,
                    )
                    extra_npz["stick_uv"] = stick_data["stick_uv"]
                    extra_npz["stick_conf"] = stick_data["stick_conf"]
                    extra_npz["stick_dir_ashen"] = stick_data["stick_dir_ashen"]
                    pct = 100.0 * float((stick_data["stick_conf"] > 0.2).mean())
                    print(f"[STICK] Tracked colored tip on {pct:.1f}% of frames (L={stick_len_m:.2f}m)", flush=True)

                np.savez_compressed(
                    str(npz_path),
                    fps=np.array(fps, dtype=np.float32),
                    joint_names=np.array(names, dtype=object),
                    parents=np.array(parents, dtype=np.int32),
                    bind_world=bind_ashen,
                    world_mats=world_ashen,
                    foot_contacts=contacts,
                    **extra_npz,
                )
                return stick_data
        finally:
            torch.backends.cuda.matmul.allow_tf32 = prev_tf32

    def _render_fast_overlay(self, data: dict, video_path: Path, out_mp4: Path, stick_data: dict | None = None):
        """Fast 3D-joint skeleton overlay directly onto the webcam clip (~1s for 120 frames)."""
        params = data["pred_soma_params_incam"]
        K = torch.as_tensor(data["conditions"]["K_fullimg"]).cpu().numpy()[0]
        with torch.inference_mode():
            out = self._adapter(
                global_orient=params["global_orient"].to("cuda"),
                body_pose=params["body_pose"].to("cuda"),
                transl=params["transl"].to("cuda"),
                identity_coeffs=params["identity_coeffs"].to("cuda"),
                scale_params=params["scale_params"].to("cuda"),
                pose2rot=True,
                return_joints_only=True,
            )
        joints = out["joints"][0].detach().cpu().numpy()  # (T, 77, 3)
        rt = self._adapter.runtime
        all_names = list(rt.public_joint_names)
        all_parents = [int(p) for p in rt.public_joint_parent_ids.cpu().tolist()]
        if joints.shape[1] == len(all_names) - 1:
            jnames = all_names[1:]
            jparents = [p - 1 for p in all_parents[1:]]
        else:
            jnames = all_names[:joints.shape[1]]
            jparents = all_parents[:joints.shape[1]]

        body_edges = []
        for i, p in enumerate(jparents):
            if 0 <= p < len(jnames) and not any(k in jnames[i] for k in ("Thumb", "Index", "Middle", "Ring", "Pinky")):
                body_edges.append((p, i))

        cap = cv2.VideoCapture(str(video_path))
        src_w = int(cap.get(cv2.CAP_PROP_FRAME_WIDTH))
        src_h = int(cap.get(cv2.CAP_PROP_FRAME_HEIGHT))
        fps = cap.get(cv2.CAP_PROP_FPS) or 30.0
        T = joints.shape[0]

        ff = subprocess.Popen(
            [
                "ffmpeg", "-y", "-f", "rawvideo", "-vcodec", "rawvideo",
                "-pix_fmt", "bgr24", "-s", f"{src_w}x{src_h}", "-r", f"{fps:.3f}",
                "-i", "-", "-c:v", "libx264", "-preset", "ultrafast", "-crf", "22",
                "-pix_fmt", "yuv420p", "-movflags", "+faststart", str(out_mp4),
            ],
            stdin=subprocess.PIPE, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE,
        )
        rh_idx = jnames.index("RightHand") if "RightHand" in jnames else -1
        for t in range(T):
            ok, frame = cap.read()
            if not ok:
                break
            Kt = K[min(t, len(K) - 1)]
            fx, fy, cx, cy = Kt[0, 0], Kt[1, 1], Kt[0, 2], Kt[1, 2]
            J3 = joints[t]
            Jz = np.maximum(J3[:, 2], 0.1)
            jx = (fx * J3[:, 0] / Jz + cx).astype(np.int32)
            jy = (fy * J3[:, 1] / Jz + cy).astype(np.int32)
            for a, b in body_edges:
                cv2.line(frame, (int(jx[a]), int(jy[a])), (int(jx[b]), int(jy[b])), (0, 255, 180), 2, cv2.LINE_AA)
                cv2.circle(frame, (int(jx[b]), int(jy[b])), 3, (0, 255, 255), -1, cv2.LINE_AA)
            if stick_data is not None and t < len(stick_data["stick_conf"]) and stick_data["stick_conf"][t] > 0.2:
                su, sv = int(round(stick_data["stick_uv"][t, 0])), int(round(stick_data["stick_uv"][t, 1]))
                if rh_idx >= 0:
                    cv2.line(frame, (int(jx[rh_idx]), int(jy[rh_idx])), (su, sv), (255, 60, 240), 3, cv2.LINE_AA)
                cv2.circle(frame, (su, sv), 10, (255, 80, 255), 2, cv2.LINE_AA)
            ff.stdin.write(frame.tobytes())
        cap.release()
        ff.stdin.close()
        err = ff.stderr.read().decode(errors="ignore")
        if ff.wait() != 0:
            raise RuntimeError(f"overlay ffmpeg failed: {err[-300:]}")


def write_frames_to_mp4(frames: list[np.ndarray], out_mp4: Path, fps: float = 30.0):
    if not frames:
        raise RuntimeError("No frames recorded")
    h, w = frames[0].shape[:2]
    ff = subprocess.Popen(
        [
            "ffmpeg", "-y", "-f", "rawvideo", "-vcodec", "rawvideo",
            "-pix_fmt", "bgr24", "-s", f"{w}x{h}", "-r", f"{fps:.3f}",
            "-i", "-", "-c:v", "libx264", "-preset", "ultrafast", "-crf", "19",
            "-pix_fmt", "yuv420p", str(out_mp4),
        ],
        stdin=subprocess.PIPE, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE,
    )
    for fr in frames:
        ff.stdin.write(fr.tobytes())
    ff.stdin.close()
    err = ff.stderr.read().decode(errors="ignore")
    if ff.wait() != 0:
        raise RuntimeError(f"recording ffmpeg failed: {err[-300:]}")


def load_video_frames(mp4_path: Path) -> list[np.ndarray]:
    cap = cv2.VideoCapture(str(mp4_path))
    out = []
    while True:
        ok, fr = cap.read()
        if not ok:
            break
        out.append(fr)
    cap.release()
    return out


def draw_hud(img: np.ndarray, top_text: str, bottom_text: str, accent=(0, 220, 140)):
    h, w = img.shape[:2]
    overlay = img.copy()
    cv2.rectangle(overlay, (0, 0), (w, 46), (18, 20, 24), -1)
    cv2.rectangle(overlay, (0, h - 38), (w, h), (18, 20, 24), -1)
    cv2.addWeighted(overlay, 0.78, img, 0.22, 0.0, img)
    cv2.putText(img, top_text, (14, 30), cv2.FONT_HERSHEY_SIMPLEX, 0.72, accent, 2, cv2.LINE_AA)
    cv2.putText(img, bottom_text, (14, h - 12), cv2.FONT_HERSHEY_SIMPLEX, 0.54, (225, 232, 240), 1, cv2.LINE_AA)


def run_interactive_studio(args: argparse.Namespace) -> int:
    args.out_root.mkdir(parents=True, exist_ok=True)
    runner = GemXRunner()

    # Open webcam
    cap = cv2.VideoCapture(args.camera, cv2.CAP_DSHOW)
    if not cap.isOpened():
        raise RuntimeError(f"Could not open webcam index {args.camera}")
    cap.set(cv2.CAP_PROP_FRAME_WIDTH, args.width)
    cap.set(cv2.CAP_PROP_FRAME_HEIGHT, args.height)
    cap.set(cv2.CAP_PROP_FPS, 30)
    actual_w = int(cap.get(cv2.CAP_PROP_FRAME_WIDTH))
    actual_h = int(cap.get(cv2.CAP_PROP_FRAME_HEIGHT))
    print(f"[STUDIO] Webcam #{args.camera} opened at {actual_w}x{actual_h}", flush=True)

    voice = VoiceListener(enabled=not args.no_voice)

    # Pre-warm GPU GEM-X in background while Hayden gets positioned!
    warm_state = {"ready": False, "err": None}

    def _warmup():
        try:
            runner._ensure_ready()
            warm_state["ready"] = True
            play_beeps([(660, 90), (880, 120)])
        except Exception as exc:
            warm_state["err"] = str(exc)

    threading.Thread(target=_warmup, daemon=True).start()

    state = "LIVE"  # LIVE | COUNTDOWN | RECORDING | PROCESSING | PREVIEW
    countdown_end = 0.0
    last_countdown_int = -1
    rec_frames: list[np.ndarray] = []
    rec_start_t = 0.0
    proc_status = ""
    proc_result: dict | None = None
    proc_error: str | None = None
    preview_mode = "SPLIT"  # SPLIT | 1P | 3P | OVERLAY
    preview_cache: dict[str, list[np.ndarray]] = {}
    preview_idx = 0
    framed_1p = True  # Toggle between Split-Rig framed offset vs Raw eyes (0,0,0)
    take_counter = 0
    kept_banner_until = 0.0
    kept_banner_text = ""
    active_cancel: threading.Event | None = None
    active_take_dir: Path | None = None
    move_tag_var = None  # initialized once Tk root exists
    note_var = None
    stick_enabled = True
    stick_spec = StickColorSpec()  # Defaults to bright green balloon
    stick_len_var = None
    picking_stick_color = False
    last_mirrored_raw: dict = {"frame": None, "disp_wh": (1, 1)}

    def _get_stick_len_m() -> float:
        try:
            cm = float(stick_len_var.get().strip()) if stick_len_var is not None else 80.0
            return max(0.30, min(1.80, cm / 100.0))
        except Exception:
            return 0.80

    def _safe_tag_slug() -> str:
        raw = move_tag_var.get().strip() if move_tag_var is not None else "Take"
        clean = "".join(c if (c.isalnum() or c in "_-") else "_" for c in raw).strip("_")
        return clean or "Take"

    def _start_countdown():
        nonlocal state, countdown_end, last_countdown_int, proc_error
        if state in ("COUNTDOWN", "RECORDING", "PROCESSING"):
            return
        proc_error = None
        state = "COUNTDOWN"
        countdown_end = time.time() + float(args.countdown)
        last_countdown_int = -1

    def _stop_and_process():
        nonlocal state, take_counter, proc_status, proc_result, proc_error, active_cancel, active_take_dir
        if state != "RECORDING":
            return
        frames_copy = list(rec_frames)
        rec_frames.clear()
        if len(frames_copy) < 10:
            state = "LIVE"
            proc_error = "Take too short (<0.3s) — try again!"
            play_beeps([(300, 180)])
            return

        take_counter += 1
        stamp = datetime.now().strftime("%H%M%S")
        take_name = f"Take_{take_counter:02d}_{stamp}"
        take_dir = args.out_root / take_name
        take_dir.mkdir(parents=True, exist_ok=True)
        vid_path = take_dir / f"{take_name}_webcam.mp4"
        play_beeps([(880, 90), (550, 130)])
        cancel_ev = threading.Event()
        active_cancel = cancel_ev
        active_take_dir = take_dir
        state = "PROCESSING"
        proc_status = "Saving webcam take..."
        proc_result = None
        proc_error = None
        offset_str = args.arms1p_offset if framed_1p else "0.0,0.0,0.0"
        cur_stick_spec = stick_spec if stick_enabled else None
        cur_stick_len = _get_stick_len_m()

        def _worker():
            nonlocal state, proc_status, proc_result, proc_error, preview_cache, preview_idx, active_cancel
            try:
                write_frames_to_mp4(frames_copy, vid_path, fps=30.0)
                if cancel_ev.is_set():
                    raise CancelledTakeError("Cancelled before GEM-X")
                summary = runner.run_take(
                    vid_path, take_dir, take_name, offset_str,
                    status_cb=lambda m: _set_status(m),
                    cancel_event=cancel_ev,
                    stick_spec=cur_stick_spec,
                    stick_len_m=cur_stick_len,
                )
                if cancel_ev.is_set():
                    raise CancelledTakeError("Cancelled after solve")
                cache = {
                    "SPLIT": load_video_frames(Path(summary["mp4_split"])),
                    "1P": load_video_frames(Path(summary["mp4_1p"])),
                    "3P": load_video_frames(Path(summary["mp4_3p"])),
                    "OVERLAY": load_video_frames(Path(summary["mp4_overlay"])),
                }
                preview_cache = cache
                preview_idx = 0
                proc_result = summary
                state = "PREVIEW"
                play_beeps([(660, 80), (880, 80), (1175, 160)])
            except CancelledTakeError:
                shutil.rmtree(take_dir, ignore_errors=True)
                print(f"[STUDIO] TRASHED cancelled take -> {take_dir}", flush=True)
                if state == "PROCESSING":
                    state = "LIVE"
            except Exception as exc:
                proc_error = str(exc)
                state = "LIVE"
                play_beeps([(280, 260)])
            finally:
                if active_cancel is cancel_ev:
                    active_cancel = None

        def _set_status(m: str):
            nonlocal proc_status
            proc_status = m

        threading.Thread(target=_worker, daemon=True).start()

    def _keep_current_take():
        nonlocal kept_banner_until, kept_banner_text
        if not proc_result:
            return
        tag = _safe_tag_slug()
        note = note_var.get().strip() if note_var is not None else ""
        save_name = f"{tag}_{proc_result['take_name']}"
        KEPT_ROOT.mkdir(parents=True, exist_ok=True)
        dst = KEPT_ROOT / save_name
        dst.mkdir(parents=True, exist_ok=True)
        copied = {}
        for key in ("fbx_path", "npz_path", "webcam_mp4", "mp4_split", "mp4_1p", "mp4_3p"):
            p = Path(proc_result[key])
            if p.exists():
                out_name = f"{save_name}.fbx" if key == "fbx_path" else p.name
                shutil.copy2(p, dst / out_name)
                copied[key] = str(dst / out_name)
        meta = {
            "save_name": save_name,
            "move_type": tag,
            "notes": note,
            "trimmed": False,
            "trim_frames": [0, max(0, int(proc_result.get("frames", 1)) - 1)],
            "duration_s": proc_result.get("duration_s", 0.0),
            "arms1p_offset": args.arms1p_offset if framed_1p else "0.0,0.0,0.0",
            "saved_at": datetime.now().isoformat(timespec="seconds"),
            "files": copied,
        }
        (dst / "meta.json").write_text(json.dumps(meta, indent=2), encoding="utf-8")
        append_kept_index(meta)
        kept_banner_text = f"SAVED [{tag}] -> kept/{save_name}"
        kept_banner_until = time.time() + 3.5
        play_beeps([(988, 90), (1318, 160)])
        print(f"[STUDIO] KEPT take [{tag}] ({note}) -> {dst}", flush=True)

    import tkinter as tk
    from PIL import Image, ImageTk

    root = tk.Tk()
    root.title("Ashen Spire — GEM-X Webcam Studio")
    root.configure(bg="#121418")
    root.geometry("1240x810")
    root.minsize(960, 600)

    move_tag_var = tk.StringVar(value=MOVE_TAGS[0])
    note_var = tk.StringVar(value="")
    stick_len_var = tk.StringVar(value="80")

    # Pack bottom toolbars BEFORE expanding video label so buttons are NEVER pushed off-screen!
    bar = tk.Frame(root, bg="#181c22")
    bar.pack(side=tk.BOTTOM, fill=tk.X, padx=8, pady=(2, 8))

    meta_bar = tk.Frame(root, bg="#171b23")
    meta_bar.pack(side=tk.BOTTOM, fill=tk.X, padx=8, pady=(2, 2))

    trim_bar = tk.Frame(root, bg="#151920")
    trim_bar.pack(side=tk.BOTTOM, fill=tk.X, padx=8, pady=(2, 2))

    video_lbl = tk.Label(root, bg="#121418")
    video_lbl.pack(side=tk.TOP, fill=tk.BOTH, expand=True, padx=8, pady=(8, 2))

    trim_in = 0
    trim_out = 0
    preview_paused = False
    _updating_slider = False

    def _toggle_rec():
        if state == "RECORDING":
            _stop_and_process()
        elif state in ("LIVE", "PREVIEW"):
            _start_countdown()

    def _cancel_or_trash_take():
        nonlocal state, proc_error, proc_result, preview_cache, proc_status, active_cancel, active_take_dir
        if state in ("COUNTDOWN", "RECORDING"):
            rec_frames.clear()
            state = "LIVE"
            proc_error = "Take cancelled (not solved)."
            play_beeps([(420, 120)])
        elif state == "PROCESSING":
            if active_cancel is not None:
                active_cancel.set()
            proc_status = "Cancelling & trashing take..."
            state = "LIVE"
            proc_error = "Trashed mid-solve take."
            play_beeps([(380, 110), (280, 140)])
        elif state == "PREVIEW":
            tdir = Path(proc_result["take_dir"]) if proc_result and "take_dir" in proc_result else active_take_dir
            tname = proc_result["take_name"] if proc_result else "take"
            preview_cache = {}
            proc_result = None
            state = "LIVE"
            if tdir is not None and tdir.exists():
                shutil.rmtree(tdir, ignore_errors=True)
            proc_error = f"Trashed {tname} from disk."
            play_beeps([(380, 100), (260, 150)])
            print(f"[STUDIO] TRASHED take -> {tdir}", flush=True)

    def _set_view(mode: str):
        nonlocal preview_mode, state
        if mode == "LIVE":
            state = "LIVE"
        elif preview_cache:
            preview_mode = mode
            state = "PREVIEW"

    def _toggle_framed():
        nonlocal framed_1p
        framed_1p = not framed_1p

    def _toggle_pause():
        nonlocal preview_paused
        if state == "PREVIEW":
            preview_paused = not preview_paused

    def _step_frame(delta: int):
        nonlocal preview_idx, preview_paused
        seq = preview_cache.get(preview_mode)
        if state == "PREVIEW" and seq:
            preview_paused = True
            preview_idx = max(0, min(len(seq) - 1, preview_idx + delta))

    def _set_in():
        nonlocal trim_in, trim_out
        seq = preview_cache.get(preview_mode)
        if seq:
            trim_in = max(0, min(len(seq) - 2, preview_idx))
            if trim_out <= trim_in:
                trim_out = len(seq) - 1

    def _set_out():
        nonlocal trim_in, trim_out
        seq = preview_cache.get(preview_mode)
        if seq:
            trim_out = max(1, min(len(seq) - 1, preview_idx))
            if trim_in >= trim_out:
                trim_in = 0

    def _reset_trim():
        nonlocal trim_in, trim_out
        seq = preview_cache.get(preview_mode)
        trim_in = 0
        trim_out = max(0, len(seq) - 1) if seq else 0

    def _on_scrub(val: str):
        nonlocal preview_idx
        if _updating_slider:
            return
        seq = preview_cache.get(preview_mode)
        if seq:
            preview_idx = max(0, min(len(seq) - 1, int(float(val))))

    def _export_trimmed_cut():
        nonlocal state, proc_status, proc_error, kept_banner_until, kept_banner_text, active_cancel
        if not proc_result or state != "PREVIEW":
            return
        npz_path = Path(proc_result["npz_path"])
        if not npz_path.exists():
            proc_error = "Missing SOMA npz for trim export."
            return
        t0_s = trim_in / 30.0
        t1_s = trim_out / 30.0
        if t1_s <= t0_s + 0.05:
            proc_error = "Trim range too short."
            return
        tag = _safe_tag_slug()
        note = note_var.get().strip() if note_var is not None else ""
        cut_name = f"{tag}_{proc_result['take_name']}_cut_{trim_in:03d}_{trim_out:03d}"
        out_dir = KEPT_ROOT / cut_name
        offset_str = args.arms1p_offset if framed_1p else "0.0,0.0,0.0"
        cancel_ev = threading.Event()
        active_cancel = cancel_ev
        state = "PROCESSING"
        proc_status = f"Exporting [{tag}] cut [{trim_in}..{trim_out}] ({t1_s - t0_s:.2f}s)..."
        play_beeps([(784, 80)])

        def _cut_worker():
            nonlocal state, proc_error, kept_banner_until, kept_banner_text, active_cancel
            try:
                out_dir.mkdir(parents=True, exist_ok=True)
                cmd = [
                    str(blender_exe()),
                    "--background", "--python-exit-code", "1",
                    "--python", str(RETARGET_SCRIPT), "--",
                    "--npz", str(npz_path),
                    "--out-dir", str(out_dir),
                    "--name", cut_name,
                    "--start-s", f"{t0_s:.3f}",
                    "--end-s", f"{t1_s:.3f}",
                    "--render-preview", "--res-x", "576", "--res-y", "384",
                    "--arms1p-offset", offset_str,
                ]
                log_path = out_dir / "blender_cut.log"
                with open(log_path, "w", encoding="utf-8", errors="replace") as log_f:
                    proc = subprocess.Popen(cmd, stdout=log_f, stderr=subprocess.STDOUT, text=True)
                    while proc.poll() is None:
                        if cancel_ev.is_set():
                            proc.terminate()
                            try:
                                proc.wait(timeout=3)
                            except subprocess.TimeoutExpired:
                                proc.kill()
                            shutil.rmtree(out_dir, ignore_errors=True)
                            raise CancelledTakeError("Cancelled cut export")
                        time.sleep(0.15)
                out_txt = log_path.read_text(encoding="utf-8", errors="replace") if log_path.exists() else ""
                if proc.returncode != 0:
                    raise RuntimeError(out_txt[-800:])
                shutil.copy2(npz_path, out_dir / npz_path.name)
                meta = {
                    "save_name": cut_name,
                    "move_type": tag,
                    "notes": note,
                    "trimmed": True,
                    "trim_frames": [int(trim_in), int(trim_out)],
                    "duration_s": round(t1_s - t0_s, 3),
                    "arms1p_offset": offset_str,
                    "saved_at": datetime.now().isoformat(timespec="seconds"),
                    "files": {
                        "fbx_path": str(out_dir / f"{cut_name}.fbx"),
                        "npz_path": str(out_dir / npz_path.name),
                        "mp4_split": str(out_dir / "preview_1p_3p.mp4"),
                    },
                }
                (out_dir / "meta.json").write_text(json.dumps(meta, indent=2), encoding="utf-8")
                append_kept_index(meta)
                kept_banner_text = f"SAVED CUT [{tag}] -> kept/{cut_name}"
                kept_banner_until = time.time() + 3.5
                state = "PREVIEW"
                play_beeps([(988, 90), (1318, 160)])
                print(f"[STUDIO] EXPORTED CUT [{tag}] ({note}) -> {out_dir}", flush=True)
            except CancelledTakeError:
                shutil.rmtree(out_dir, ignore_errors=True)
                if state == "PROCESSING":
                    state = "PREVIEW"
            except Exception as exc:
                proc_error = f"Cut export failed: {exc}"
                state = "PREVIEW"
                play_beeps([(280, 220)])
            finally:
                if active_cancel is cancel_ev:
                    active_cancel = None

        threading.Thread(target=_cut_worker, daemon=True).start()

    btn_cfg = dict(bg="#262c36", fg="#eef2f6", activebackground="#384252", activeforeground="#ffffff",
                   relief=tk.FLAT, padx=9, pady=5, font=("Segoe UI", 9, "bold"))

    # Move Tag + Notes metadata bar (saved into kept/<tag>_<take>/meta.json & takes_index.json)
    tk.Label(meta_bar, text="Move Tag:", bg="#171b23", fg="#a8bacd", font=("Segoe UI", 9, "bold")).pack(side=tk.LEFT, padx=(6, 4), pady=4)
    tag_menu = tk.OptionMenu(meta_bar, move_tag_var, *MOVE_TAGS)
    tag_menu.configure(bg="#262c36", fg="#ffffff", activebackground="#384252", activeforeground="#ffffff",
                       highlightthickness=0, relief=tk.FLAT, font=("Segoe UI", 9, "bold"))
    tag_menu["menu"].configure(bg="#1f242d", fg="#ffffff")
    tag_menu.pack(side=tk.LEFT, padx=(0, 10), pady=3)
    tk.Label(meta_bar, text="Notes:", bg="#171b23", fg="#a8bacd", font=("Segoe UI", 9, "bold")).pack(side=tk.LEFT, padx=(4, 4), pady=4)
    note_entry = tk.Entry(meta_bar, textvariable=note_var, bg="#232933", fg="#ffffff", insertbackground="#ffffff",
                          relief=tk.FLAT, font=("Segoe UI", 9), width=26)
    note_entry.pack(side=tk.LEFT, fill=tk.X, expand=True, padx=(0, 8), pady=4, ipady=3)
    note_entry.bind("<Return>", lambda e: root.focus_set())

    def _toggle_stick():
        nonlocal stick_enabled
        stick_enabled = not stick_enabled
        btn_stick.configure(
            text=("Stick: ON" if stick_enabled else "Stick: OFF"),
            bg=("#1f6b4e" if stick_enabled else "#3a3f4a"),
        )

    def _start_pick_color():
        nonlocal picking_stick_color, stick_enabled, state
        stick_enabled = True
        btn_stick.configure(text="Stick: ON", bg="#1f6b4e")
        if state == "PREVIEW":
            state = "LIVE"
        picking_stick_color = True
        video_lbl.configure(cursor="crosshair")

    def _on_video_click(event):
        nonlocal picking_stick_color, stick_spec, proc_error
        if not picking_stick_color:
            return
        fr = last_mirrored_raw.get("frame")
        dw, dh = last_mirrored_raw.get("disp_wh", (1, 1))
        if fr is None or dw <= 1 or dh <= 1:
            return
        # Map click inside centered Tk label image back to mirrored webcam pixel coordinates
        lw = max(1, video_lbl.winfo_width())
        lh = max(1, video_lbl.winfo_height())
        ox = max(0, (lw - dw) // 2)
        oy = max(0, (lh - dh) // 2)
        ix = event.x - ox
        iy = event.y - oy
        if 0 <= ix < dw and 0 <= iy < dh:
            fx = int(round(ix * fr.shape[1] / float(dw)))
            fy = int(round(iy * fr.shape[0] / float(dh)))
            stick_spec = sample_hsv_patch(fr, fx, fy, radius=7)
            picking_stick_color = False
            video_lbl.configure(cursor="")
            proc_error = f"Picked stick color HSV=({stick_spec.h},{stick_spec.s},{stick_spec.v})"
            play_beeps([(980, 90)])
            print(f"[STICK] Calibrated HSV={stick_spec}", flush=True)

    video_lbl.bind("<Button-1>", _on_video_click)

    btn_stick = tk.Button(meta_bar, text="Stick: ON", command=_toggle_stick, bg="#1f6b4e", fg="#ffffff",
                          activebackground="#288561", relief=tk.FLAT, padx=8, pady=4, font=("Segoe UI", 9, "bold"))
    btn_stick.pack(side=tk.LEFT, padx=3, pady=3)
    tk.Button(meta_bar, text="Pick Tip Color", command=_start_pick_color, bg="#4a386e", fg="#ffffff",
              activebackground="#614a8f", relief=tk.FLAT, padx=8, pady=4, font=("Segoe UI", 9, "bold")).pack(side=tk.LEFT, padx=3, pady=3)
    tk.Label(meta_bar, text="Len cm:", bg="#171b23", fg="#a8bacd", font=("Segoe UI", 9)).pack(side=tk.LEFT, padx=(4, 2))
    stick_len_entry = tk.Entry(meta_bar, textvariable=stick_len_var, bg="#232933", fg="#ffffff", insertbackground="#ffffff",
                               relief=tk.FLAT, font=("Segoe UI", 9), width=4)
    stick_len_entry.pack(side=tk.LEFT, padx=(0, 6), pady=4, ipady=2)
    stick_len_entry.bind("<Return>", lambda e: root.focus_set())

    tk.Button(meta_bar, text="Keep Full w/ Tag (K)", command=_keep_current_take, bg="#28527a", fg="#ffffff",
              activebackground="#366c9e", relief=tk.FLAT, padx=10, pady=4, font=("Segoe UI", 9, "bold")).pack(side=tk.RIGHT, padx=4, pady=3)
    tk.Button(meta_bar, text="Trash / Cancel Take (X)", command=_cancel_or_trash_take, bg="#9e4718", fg="#ffffff",
              activebackground="#bf571f", relief=tk.FLAT, padx=10, pady=4, font=("Segoe UI", 9, "bold")).pack(side=tk.RIGHT, padx=4, pady=3)

    # Bottom main action bar
    btn_start = tk.Button(bar, text="Record (Space)", command=_start_countdown, bg="#1d6f42", fg="#ffffff",
                          activebackground="#258a53", relief=tk.FLAT, padx=11, pady=5, font=("Segoe UI", 9, "bold"))
    btn_start.pack(side=tk.LEFT, padx=3, pady=5)
    btn_stop = tk.Button(bar, text="Stop & Solve (Cut)", command=_stop_and_process, bg="#b82929", fg="#ffffff",
                         activebackground="#d93636", relief=tk.FLAT, padx=11, pady=5, font=("Segoe UI", 9, "bold"))
    btn_stop.pack(side=tk.LEFT, padx=3, pady=5)
    tk.Button(bar, text="Split (2)", command=lambda: _set_view("SPLIT"), **btn_cfg).pack(side=tk.LEFT, padx=2, pady=5)
    tk.Button(bar, text="1P (1)", command=lambda: _set_view("1P"), **btn_cfg).pack(side=tk.LEFT, padx=2, pady=5)
    tk.Button(bar, text="3P (3)", command=lambda: _set_view("3P"), **btn_cfg).pack(side=tk.LEFT, padx=2, pady=5)
    tk.Button(bar, text="Overlay (O)", command=lambda: _set_view("OVERLAY"), **btn_cfg).pack(side=tk.LEFT, padx=2, pady=5)
    tk.Button(bar, text="Live (L)", command=lambda: _set_view("LIVE"), **btn_cfg).pack(side=tk.LEFT, padx=2, pady=5)
    tk.Button(bar, text="1P Offset (F)", command=_toggle_framed, **btn_cfg).pack(side=tk.LEFT, padx=2, pady=5)

    # Preview trim / cut bar
    tk.Button(trim_bar, text="Play/Pause (P)", command=_toggle_pause, **btn_cfg).pack(side=tk.LEFT, padx=3, pady=4)
    tk.Button(trim_bar, text="-1f (,)", command=lambda: _step_frame(-1), **btn_cfg).pack(side=tk.LEFT, padx=2, pady=4)
    tk.Button(trim_bar, text="+1f (.)", command=lambda: _step_frame(1), **btn_cfg).pack(side=tk.LEFT, padx=2, pady=4)
    tk.Button(trim_bar, text="Set In ([)", command=_set_in, **btn_cfg).pack(side=tk.LEFT, padx=3, pady=4)
    tk.Button(trim_bar, text="Set Out (])", command=_set_out, **btn_cfg).pack(side=tk.LEFT, padx=2, pady=4)
    tk.Button(trim_bar, text="Reset", command=_reset_trim, **btn_cfg).pack(side=tk.LEFT, padx=2, pady=4)
    tk.Button(trim_bar, text="Cut & Save FBX (C)", command=_export_trimmed_cut, bg="#5a3880", fg="#ffffff",
              activebackground="#7248a1", relief=tk.FLAT, padx=10, pady=5, font=("Segoe UI", 9, "bold")).pack(side=tk.RIGHT, padx=4, pady=4)
    trim_info = tk.Label(trim_bar, text="Trim: --", bg="#151920", fg="#9fb3c8", font=("Consolas", 9))
    trim_info.pack(side=tk.RIGHT, padx=8)
    scrubber = tk.Scale(trim_bar, from_=0, to=1, orient=tk.HORIZONTAL, showvalue=False,
                        bg="#151920", fg="#eef2f6", troughcolor="#2b3340", highlightthickness=0,
                        activebackground="#50e3a4", command=_on_scrub)
    scrubber.pack(side=tk.LEFT, fill=tk.X, expand=True, padx=8)

    running = {"ok": True}
    photo_ref = {"img": None}
    ticks = {"n": 0}
    last_take_seen = {"name": None}

    def _quit(*_args):
        running["ok"] = False
        if active_cancel is not None:
            active_cancel.set()
        try:
            root.destroy()
        except Exception:
            pass

    def _hotkey(fn):
        def _wrapped(event):
            # Don't trigger studio hotkeys while typing in Entry fields!
            if event.widget in (note_entry, stick_len_entry):
                return
            fn()
        return _wrapped

    tk.Button(bar, text="Quit (Q)", command=_quit, bg="#5c2020", fg="#ffffff",
              activebackground="#7c2c2c", relief=tk.FLAT, padx=9, pady=5, font=("Segoe UI", 9, "bold")).pack(side=tk.RIGHT, padx=3, pady=5)

    root.protocol("WM_DELETE_WINDOW", _quit)
    root.bind("<space>", _hotkey(_toggle_rec))
    root.bind("<Escape>", lambda e: root.focus_set() if e.widget in (note_entry, stick_len_entry) else _quit())
    root.bind("q", _hotkey(_quit))
    root.bind("Q", _hotkey(_quit))
    root.bind("x", _hotkey(_cancel_or_trash_take))
    root.bind("X", _hotkey(_cancel_or_trash_take))
    root.bind("<Delete>", _hotkey(_cancel_or_trash_take))
    root.bind("1", _hotkey(lambda: _set_view("1P")))
    root.bind("2", _hotkey(lambda: _set_view("SPLIT")))
    root.bind("3", _hotkey(lambda: _set_view("3P")))
    root.bind("o", _hotkey(lambda: _set_view("OVERLAY")))
    root.bind("O", _hotkey(lambda: _set_view("OVERLAY")))
    root.bind("l", _hotkey(lambda: _set_view("LIVE")))
    root.bind("L", _hotkey(lambda: _set_view("LIVE")))
    root.bind("f", _hotkey(_toggle_framed))
    root.bind("F", _hotkey(_toggle_framed))
    root.bind("k", _hotkey(_keep_current_take))
    root.bind("K", _hotkey(_keep_current_take))
    root.bind("p", _hotkey(_toggle_pause))
    root.bind("P", _hotkey(_toggle_pause))
    root.bind(",", _hotkey(lambda: _step_frame(-1)))
    root.bind(".", _hotkey(lambda: _step_frame(1)))
    root.bind("[", _hotkey(_set_in))
    root.bind("]", _hotkey(_set_out))
    root.bind("c", _hotkey(_export_trimmed_cut))
    root.bind("C", _hotkey(_export_trimmed_cut))

    def _tick():
        nonlocal state, countdown_end, last_countdown_int, rec_frames, rec_start_t
        nonlocal preview_mode, preview_idx, trim_in, trim_out, preview_paused, _updating_slider
        if not running["ok"]:
            return

        # Drain voice queue
        while not voice.queue.empty():
            action, conf, phrase = voice.queue.get_nowait()
            print(f"[VOICE] {action} ({conf:.2f}: '{phrase}')", flush=True)
            if action == "START":
                _start_countdown()
            elif action == "STOP":
                _stop_and_process()
            elif action == "CANCEL":
                _cancel_or_trash_take()
            elif action == "KEEP":
                _keep_current_take()
            elif action == "VIEW_1P" and preview_cache:
                preview_mode = "1P"; state = "PREVIEW"
            elif action == "VIEW_3P" and preview_cache:
                preview_mode = "3P"; state = "PREVIEW"
            elif action == "VIEW_SPLIT" and preview_cache:
                preview_mode = "SPLIT"; state = "PREVIEW"
            elif action == "VIEW_OVERLAY" and preview_cache:
                preview_mode = "OVERLAY"; state = "PREVIEW"

        ok, raw_frame = cap.read()
        if not ok:
            root.after(15, _tick)
            return

        now = time.time()
        if state == "COUNTDOWN":
            rem = countdown_end - now
            rem_int = int(math.ceil(rem))
            if rem <= 0.0:
                rec_frames = []
                rec_start_t = now
                state = "RECORDING"
                play_beeps([(1100, 180)])
            elif rem_int != last_countdown_int:
                last_countdown_int = rem_int
                play_beeps([(660, 100)])
        elif state == "RECORDING":
            # Store UN-MIRRORED frame so Left/Right stays anatomically true for GEM-X!
            rec_frames.append(raw_frame.copy())
            if (now - rec_start_t) >= float(args.max_seconds):
                _stop_and_process()

        # Sync trim bounds when a new take finishes
        if proc_result and proc_result["take_name"] != last_take_seen["name"]:
            last_take_seen["name"] = proc_result["take_name"]
            seq0 = preview_cache.get("SPLIT") or []
            trim_in = 0
            trim_out = max(0, len(seq0) - 1)
            preview_idx = 0
            preview_paused = False
            scrubber.configure(to=max(1, trim_out))

        # Build display frame
        if state == "PREVIEW" and preview_cache.get(preview_mode):
            seq = preview_cache[preview_mode]
            lo = max(0, min(trim_in, len(seq) - 1))
            hi = max(lo, min(trim_out, len(seq) - 1))
            if preview_idx < lo or preview_idx > hi:
                preview_idx = lo
            disp = seq[preview_idx].copy()
            _updating_slider = True
            scrubber.set(preview_idx)
            _updating_slider = False
            trim_info.configure(text=f"f={preview_idx:03d} [{lo:03d}..{hi:03d}] ({(hi-lo)/30.0:.2f}s)")
            if not preview_paused:
                preview_idx = lo if preview_idx >= hi else preview_idx + 1
            t_tot = proc_result["timings_s"]["total"] if proc_result else 0.0
            t_name = proc_result["take_name"] if proc_result else ""
            top = f"PREVIEW [{preview_mode}]  {t_name}  (solved in {t_tot:.1f}s)"
            if now < kept_banner_until:
                top = kept_banner_text or f"SAVED TO KEPT/  —  {t_name}"
            bot = "P=Pause | ,/.=Step | [=In ]=Out | C=Cut & Export FBX | Space=Next Take | 1/2/3/O=Views | K=Keep Full"
            draw_hud(disp, top, bot, accent=(80, 240, 160))
        else:
            disp = cv2.flip(raw_frame, 1)
            last_mirrored_raw["frame"] = disp.copy()
            h, w = disp.shape[:2]
            gx0, gx1 = int(w * 0.24), int(w * 0.76)
            gy0, gy1 = int(h * 0.08), int(h * 0.94)
            guide_col = (0, 60, 255) if state == "RECORDING" else (80, 210, 120)
            cv2.rectangle(disp, (gx0, gy0), (gx1, gy1), guide_col, 2)

            # Live green-balloon / colored-tip lock indicator so Hayden sees it tracking before recording!
            stick_lock_txt = "OFF"
            if stick_enabled and state in ("LIVE", "COUNTDOWN"):
                su, sv, srad, sconf = detect_marker_2d(disp, stick_spec)
                if sconf > 0.0:
                    stick_lock_txt = "LOCKED"
                    r_px = max(10, int(round(srad + 4)))
                    cv2.circle(disp, (int(round(su)), int(round(sv))), r_px, (255, 60, 240), 2, cv2.LINE_AA)
                    cv2.putText(disp, "STICK TIP", (int(round(su)) + r_px + 4, int(round(sv)) + 5),
                                cv2.FONT_HERSHEY_SIMPLEX, 0.52, (255, 110, 255), 2, cv2.LINE_AA)
                else:
                    stick_lock_txt = "SEARCHING"

            if picking_stick_color:
                top = "CLICK DIRECTLY ON YOUR GREEN BALLOON / STICK TIP TO CALIBRATE COLOR"
                accent = (255, 120, 255)
            elif state == "COUNTDOWN":
                rem_i = max(1, int(math.ceil(countdown_end - now)))
                cv2.putText(disp, str(rem_i), (w // 2 - 45, h // 2 + 55),
                            cv2.FONT_HERSHEY_SIMPLEX, 5.0, (0, 230, 255), 10, cv2.LINE_AA)
                top = f"GET IN STANCE (45 deg left of cam!)... {rem_i}"
                accent = (0, 230, 255)
            elif state == "RECORDING":
                el = now - rec_start_t
                cv2.circle(disp, (w - 38, 24), 10, (0, 0, 255), -1)
                top = f"RECORDING  {el:04.1f}s / {args.max_seconds:.0f}s  —  Say 'CUT' / 'CANCEL' or click Stop"
                accent = (60, 70, 255)
            elif state == "PROCESSING":
                dim = disp.copy()
                cv2.rectangle(dim, (0, 0), (w, h), (15, 18, 22), -1)
                cv2.addWeighted(dim, 0.65, disp, 0.35, 0.0, disp)
                cv2.putText(disp, proc_status, (40, h // 2),
                            cv2.FONT_HERSHEY_SIMPLEX, 0.85, (100, 235, 255), 2, cv2.LINE_AA)
                top = "PROCESSING TAKE ON RTX 4080..."
                accent = (100, 235, 255)
            else:
                gpu_txt = "GPU READY" if warm_state["ready"] else "WARMING GPU..."
                f_txt = "1P:SPLIT-RIG" if framed_1p else "1P:RAW-EYES"
                top = f"READY ({gpu_txt}) | MIC:{voice.status} | STICK:{stick_lock_txt} | {f_txt}"
                accent = (80, 235, 145) if warm_state["ready"] else (0, 210, 255)
                if proc_error:
                    cv2.putText(disp, f"{proc_error[:84]}", (16, h - 52),
                                cv2.FONT_HERSHEY_SIMPLEX, 0.55, (120, 210, 255), 2, cv2.LINE_AA)

            bot = "Stand 45 deg left of cam (sword arm toward cam) | 'ACTION'/Space=Record | 'CUT'=Stop | Pick Tip Color"
            draw_hud(disp, top, bot, accent=accent)

        # Fit frame neatly inside video_lbl (leave room for bottom bars!)
        lw = max(320, video_lbl.winfo_width() - 4)
        lh = max(240, video_lbl.winfo_height() - 4)
        dh, dw = disp.shape[:2]
        scale = min(lw / dw, lh / dh)
        nw, nh = max(2, int(round(dw * scale))), max(2, int(round(dh * scale)))
        last_mirrored_raw["disp_wh"] = (nw, nh)
        if nw != dw or nh != dh:
            disp = cv2.resize(disp, (nw, nh), interpolation=cv2.INTER_LINEAR)

        rgb = cv2.cvtColor(disp, cv2.COLOR_BGR2RGB)
        img_tk = ImageTk.PhotoImage(Image.fromarray(rgb))
        photo_ref["img"] = img_tk
        video_lbl.configure(image=img_tk)

        ticks["n"] += 1
        if args.smoke_gui and ticks["n"] >= 3:
            print(f"[STUDIO_GUI_SMOKE] OK ({ticks['n']} frames displayed at {nw}x{nh}, bar_h={bar.winfo_height()}, trim_h={trim_bar.winfo_height()})", flush=True)
            _quit()
            return
        root.after(28 if state == "PREVIEW" else 16, _tick)

    try:
        root.after(10, _tick)
        root.mainloop()
    finally:
        voice.close()
        cap.release()
    return 0


def parse_args() -> argparse.Namespace:
    ap = argparse.ArgumentParser(description="Ashen Spire GEM-X Webcam Motion Studio")
    ap.add_argument("--camera", type=int, default=0)
    ap.add_argument("--width", type=int, default=1280)
    ap.add_argument("--height", type=int, default=720)
    ap.add_argument("--countdown", type=float, default=3.0)
    ap.add_argument("--max-seconds", type=float, default=12.0)
    ap.add_argument("--arms1p-offset", type=str, default="0.0,-0.16,0.12")
    ap.add_argument("--out-root", type=Path, default=DEFAULT_OUT_ROOT)
    ap.add_argument("--no-voice", action="store_true")
    ap.add_argument("--video", type=Path, default=None, help="Headless test mode: run full pipeline on an existing MP4")
    ap.add_argument("--no-gui", action="store_true", help="Skip GUI (used with --video)")
    ap.add_argument("--smoke-gui", action="store_true", help="Open Tk GUI, display 3 live webcam frames, then exit 0")
    return ap.parse_args()


def main() -> int:
    args = parse_args()
    if args.video is not None:
        if not args.video.exists():
            raise FileNotFoundError(f"Missing video: {args.video}")
        take_name = args.video.stem
        take_dir = args.out_root / f"selftest_{take_name}"
        take_dir.mkdir(parents=True, exist_ok=True)
        runner = GemXRunner()
        summary = runner.run_take(args.video, take_dir, take_name, args.arms1p_offset)
        print(f"[SELFTEST_SUMMARY] {json.dumps(summary, indent=2)}", flush=True)
        return 0
    return run_interactive_studio(args)


if __name__ == "__main__":
    sys.exit(main())
