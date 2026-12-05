<#
.SYNOPSIS
  Ashen Spire — Permanent Automated Material SM6 + Real DX12 Lumen Visual QA Gate.
  Runs UE 5.9 WITHOUT -NullRHI (-RenderOffScreen) to:
    1. Force real PCD3D_SM6 shader compilation of all /Game/Art/Materials/* assets and fail on ANY fallback/error.
    2. Build L_MiniDungeon (Seed=1337) and capture 4 real DX12 Lumen 1280x720 screenshots.
    3. Run deterministic pixel-histogram & texture-energy sanity checks (catches white-on-white, flat default grey, or pitch black!).
    4. Stitch a 2x2 QA contact sheet at Saved/QA/L_MiniDungeon_lumen_qa_sheet.png for ephemeral flash Visual QA.
#>
$ErrorActionPreference = "Stop"
$UECmd = "D:\UE5\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$Proj  = "e:\AshenSpire\AshenSpire.uproject"
$PyScript = "e:\AshenSpire\tools\ue5_verify_visuals.py"
$LogPath  = "e:\AshenSpire\Saved\Logs\AshenSpire.log"
$VenvPy   = "e:\AshenSpire\tools\pipeline\.venv\Scripts\python.exe"

Write-Host "[VISUAL_QA] Running UE 5.9 DX12 SM6 Material Gate + Lumen Dungeon Capture..."
& $UECmd $Proj -ExecutePythonScript="$PyScript" -RenderOffScreen -NoTextureStreaming -NoSplash -Unattended -NoSound -stdout | Out-Null

# 1. Strict Shader & Material Log Audit (ZERO tolerance for Default Material fallbacks!)
$matErrors = Select-String -Path $LogPath -Pattern "Failed to compile Material|Default Material will be used|missing usage flag|Error \[SM6\]|Missing If "
if ($matErrors) {
    Write-Host "[VISUAL_QA] FAIL — Material/Shader compile errors or fallbacks detected:" -ForegroundColor Red
    $matErrors | Select-Object -First 20 | ForEach-Object { Write-Host "  $($_.Line)" }
    exit 1
}

$passMarker = Select-String -Path $LogPath -Pattern "VISUAL_QA_CAPTURE_PASS"
if (-not $passMarker) {
    Write-Host "[VISUAL_QA] FAIL — Capture script did not reach VISUAL_QA_CAPTURE_PASS:" -ForegroundColor Red
    Select-String -Path $LogPath -Pattern "LogPython:.*(Error|Traceback|Exception|QA_CAPTURE|MAT_AUDIT)" | Select-Object -Last 20 | ForEach-Object { Write-Host "  $($_.Line)" }
    exit 1
}
Write-Host "[VISUAL_QA] SM6 Material & Nanite Compile Gate: PASS (0 compile errors, 0 Default Material fallbacks)"

# 2. Deterministic Pixel-Distribution & Texture-Energy Sanity Check + 2x2 Contact Sheet
& $VenvPy -c @"
import os, sys
import numpy as np
from PIL import Image, ImageDraw

qa_dir = r'e:\AshenSpire\Saved\QA'
shots = [
    ('01_camp_forward.png',           'Camp Entrance (+X)'),
    ('02_camp_highland_gate.png',     'Highland Gatehouse & Camp (-X)'),
    ('03_sunken_atrium.png',          '2-Story Sunken Atrium Overlook'),
    ('04_boss_crystal_threshold.png', 'Boss Vault & Crystal Threshold'),
]

sheet = Image.new('RGB', (1280, 720), (10, 12, 16))
draw = ImageDraw.Draw(sheet)
failed = False

for i, (fname, label) in enumerate(shots):
    p = os.path.join(qa_dir, fname)
    if not os.path.exists(p):
        print(f'[PIXEL_GATE] FAIL missing {p}')
        failed = True
        continue
    im = Image.open(p).convert('RGB')
    arr = np.asarray(im, dtype=np.float32)
    luma = 0.2126 * arr[:,:,0] + 0.7152 * arr[:,:,1] + 0.0722 * arr[:,:,2]
    mean_l = float(luma.mean())
    std_l  = float(luma.std())
    pct_white = float((luma > 245.0).mean() * 100.0)
    pct_black = float((luma < 4.0).mean() * 100.0)
    # Local gradient energy detects flat untextured white/grey surfaces
    gx = np.abs(luma[:, 1:] - luma[:, :-1]).mean()
    gy = np.abs(luma[1:, :] - luma[:-1, :]).mean()
    grad = float(gx + gy)
    # Color richness (max-min channel spread)
    chroma = float((arr.max(axis=2) - arr.min(axis=2)).mean())

    status = 'PASS'
    reasons = []
    if mean_l < 6.0:
        status = 'FAIL'; reasons.append('too_dark')
    if pct_white > 40.0 or mean_l > 210.0:
        status = 'FAIL'; reasons.append('white_blowout')
    if std_l < 12.0 or grad < 2.2:
        status = 'FAIL'; reasons.append('flat_untextured')
    if status == 'FAIL':
        failed = True
    print(f'[PIXEL_GATE] {status} {fname}: mean={mean_l:.1f} std={std_l:.1f} white={pct_white:.1f}% black={pct_black:.1f}% grad={grad:.2f} chroma={chroma:.1f} {reasons}')

    thumb = im.resize((640, 360), Image.Resampling.LANCZOS)
    x, y = (i % 2) * 640, (i // 2) * 360
    sheet.paste(thumb, (x, y))
    draw.rectangle([x, y, x + 360, y + 24], fill=(8, 10, 14))
    draw.text((x + 8, y + 5), f'{label} (L={mean_l:.0f} SD={std_l:.0f})', fill=(240, 226, 195))

out_sheet = os.path.join(qa_dir, 'L_MiniDungeon_lumen_qa_sheet.png')
sheet.save(out_sheet)
print(f'[PIXEL_GATE] Contact sheet saved: {out_sheet}')

# Pillar 2 Live FP & VFX 2x2 Sheet
p2_shots = [
    ('05_fp_ready_guard.png',     'FP Knight Ready Guard (UE5)'),
    ('06_fp_weapon_inspect.png',  'FP Weapon Inspect [H] (UE5)'),
    ('07_brazier_fire_live.png',  'Live Brazier Fire (t=1.5s)'),
    ('08_combat_vfx_burst.png',   'Live Parry Sparks + Blood (t=0.16s)'),
]
p2_sheet = Image.new('RGB', (1280, 720), (10, 12, 16))
p2_draw = ImageDraw.Draw(p2_sheet)
for i, (fname, label) in enumerate(p2_shots):
    p = os.path.join(qa_dir, fname)
    if not os.path.exists(p):
        print(f'[PIXEL_GATE] FAIL missing {p}')
        failed = True
        continue
    im = Image.open(p).convert('RGB')
    arr = np.asarray(im, dtype=np.float32)
    luma = 0.2126 * arr[:,:,0] + 0.7152 * arr[:,:,1] + 0.0722 * arr[:,:,2]
    mean_l = float(luma.mean())
    std_l  = float(luma.std())
    pct_white = float((luma > 245.0).mean() * 100.0)
    status = 'PASS'
    reasons = []
    if pct_white > 18.0 or mean_l > 200.0:
        status = 'FAIL'; reasons.append('vfx_or_albedo_blowout')
        failed = True
    print(f'[PIXEL_GATE] {status} {fname}: mean={mean_l:.1f} std={std_l:.1f} white={pct_white:.1f}% {reasons}')
    thumb = im.resize((640, 360), Image.Resampling.LANCZOS)
    x, y = (i % 2) * 640, (i // 2) * 360
    p2_sheet.paste(thumb, (x, y))
    p2_draw.rectangle([x, y, x + 390, y + 24], fill=(8, 10, 14))
    p2_draw.text((x + 8, y + 5), f'{label} (L={mean_l:.0f} W={pct_white:.1f}%)', fill=(240, 226, 195))

out_p2 = os.path.join(qa_dir, 'L_MiniDungeon_pillar2_qa_sheet.png')
p2_sheet.save(out_p2)
print(f'[PIXEL_GATE] Pillar 2 QA sheet saved: {out_p2}')

# Pillar 3 Live Floor 1 Native Monsters & Rival Climbers 2x2 Sheet
p3_shots = [
    ('09_p3_ash_hound.png',        'Ash Hound (Floor 1 Pack Swarmer)'),
    ('10_p3_highland_troll.png',   'Highland Troll + Maul (Heavy Brute)'),
    ('11_p3_vault_guardian.png',   'Cairn Vault Guardian + Halberd (Boss)'),
    ('12_p3_rivals_and_shard.png', 'Rival Knight + Pyromancer + Soul-Shard'),
]
p3_sheet = Image.new('RGB', (1280, 720), (10, 12, 16))
p3_draw = ImageDraw.Draw(p3_sheet)
for i, (fname, label) in enumerate(p3_shots):
    p = os.path.join(qa_dir, fname)
    if not os.path.exists(p):
        print(f'[PIXEL_GATE] FAIL missing {p}')
        failed = True
        continue
    im = Image.open(p).convert('RGB')
    arr = np.asarray(im, dtype=np.float32)
    luma = 0.2126 * arr[:,:,0] + 0.7152 * arr[:,:,1] + 0.0722 * arr[:,:,2]
    mean_l = float(luma.mean())
    std_l  = float(luma.std())
    pct_white = float((luma > 245.0).mean() * 100.0)
    status = 'PASS'
    reasons = []
    if mean_l < 5.0:
        status = 'FAIL'; reasons.append('too_dark'); failed = True
    if pct_white > 22.0 or mean_l > 205.0:
        status = 'FAIL'; reasons.append('blowout'); failed = True
    print(f'[PIXEL_GATE] {status} {fname}: mean={mean_l:.1f} std={std_l:.1f} white={pct_white:.1f}% {reasons}')
    thumb = im.resize((640, 360), Image.Resampling.LANCZOS)
    x, y = (i % 2) * 640, (i // 2) * 360
    p3_sheet.paste(thumb, (x, y))
    p3_draw.rectangle([x, y, x + 420, y + 24], fill=(8, 10, 14))
    p3_draw.text((x + 8, y + 5), f'{label} (L={mean_l:.0f} SD={std_l:.0f})', fill=(240, 226, 195))

out_p3 = os.path.join(qa_dir, 'L_MiniDungeon_pillar3_qa_sheet.png')
p3_sheet.save(out_p3)
print(f'[PIXEL_GATE] Pillar 3 QA sheet saved: {out_p3}')
if failed:
    sys.exit(1)
"@
if ($LASTEXITCODE -ne 0) {
    Write-Host "[VISUAL_QA] FAIL — Pixel sanity gate detected visual defect!" -ForegroundColor Red
    exit 1
}
Write-Host "[VISUAL_QA] ALL GATES PASSED!" -ForegroundColor Green
