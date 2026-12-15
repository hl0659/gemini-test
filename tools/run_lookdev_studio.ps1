param(
    [string]$Name = "AshHound_Golden",
    [string]$Fbx = "",
    [string]$TexDir = ""
)

$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "AshenEnv.ps1")
$Repo = $AshenRepoRoot
if (-not $Fbx)    { $Fbx    = "$Repo\ArtSource\Exports\SM_$Name.fbx" }
if (-not $TexDir) { $TexDir = "$Repo\ArtSource\Textures\Golden\$Name" }

$env:ASHEN_STUDIO_NAME = $Name
$env:ASHEN_STUDIO_FBX = $Fbx
$env:ASHEN_STUDIO_TEX_DIR = $TexDir

$UeCmd = Get-AshenEditorCmd
$LogFile = "$Repo\Saved\Logs\lookdev_studio_$Name.log"
New-Item -ItemType Directory -Force -Path "$Repo\Saved\Logs" | Out-Null

Write-Host "[STUDIO] Launching UE 5.9 DX12 Controlled Look-Dev Studio for $Name..."
Invoke-AshenPolite {
    & $UeCmd "$Repo\AshenSpire.uproject" `
        -ExecutePythonScript="$Repo\tools\ue5_lookdev_studio.py" `
        -RenderOffScreen -NoTextureStreaming -Unattended -NoSplash -NoSound `
        -AbsLog="$LogFile" | Out-Null
}

$LogLines = Get-Content $LogFile
$Matches = $LogLines | Select-String -Pattern "STUDIO|LOOKDEV_STUDIO_CAPTURE_PASS|LogShaderCompilers: Error|Error:"
$Matches | Select-Object -Last 35 | ForEach-Object { $_.Line }

if (-not ($LogLines | Select-String -Pattern "LOOKDEV_STUDIO_CAPTURE_PASS" -Quiet)) {
    Write-Error "UE 5.9 Look-Dev Studio capture failed! Inspect $LogFile"
    exit 1
}

# Stitch 6 studio shots into a clean labeled 3x2 contact sheet using pipeline venv PIL
$StitchFile = "$Repo\Saved\QA\_stitch_studio.py"
@"
import sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw

out_dir = Path(r"$Repo\Saved\QA\Studio_$Name")
sheet_path = Path(r"$Repo\Saved\QA\${Name}_ue5_studio_sheet.png")
shots = [
    ("01_34_front_right.png", "1. UE5 Neutral Studio - 3/4 Front-Right (Meshy Match)"),
    ("02_front_headon.png",   "2. UE5 Neutral Studio - Front"),
    ("03_side_scale.png",     "3. UE5 Neutral Studio - Side + 180cm Scale & PBR Spheres"),
    ("04_34_back_left.png",   "4. UE5 Neutral Studio - 3/4 Back-Left"),
    ("05_closeup_head.png",   "5. UE5 Neutral Studio - Head & Spine Detail Closeup"),
    ("06_torchlight_check.png","6. UE5 Warm Torchlight Check (Same Untainted PBR)"),
]
pw, ph = 960, 540
sheet = Image.new("RGB", (pw * 3, ph * 2), (10, 12, 14))
bad = []
for idx, (fname, label) in enumerate(shots):
    p = out_dir / fname
    img = Image.open(p).convert("RGB").resize((pw, ph), Image.Resampling.LANCZOS)
    luma = float(np.asarray(img, dtype=np.float32).mean())
    if luma < 12.0 or luma > 225.0:
        bad.append(f"{fname} (mean_luma={luma:.1f})")
    draw = ImageDraw.Draw(img)
    draw.rectangle([8, 8, 600, 34], fill=(12, 14, 18))
    draw.text((16, 15), f"{label} [L={luma:.0f}]", fill=(238, 242, 248))
    c, r = idx % 3, idx // 3
    sheet.paste(img, (c * pw, r * ph))
sheet.save(sheet_path)
print(f"[STUDIO_SHEET] Saved {sheet_path}")
if bad:
    print(f"[STUDIO_EXPOSURE_FAIL] Out-of-range exposure on: {bad}")
    sys.exit(2)
"@ | Set-Content -Path $StitchFile -Encoding UTF8
& "$Repo\tools\pipeline\.venv\Scripts\python.exe" $StitchFile
Write-Host "LOOKDEV_STUDIO_ALL_PASS"
