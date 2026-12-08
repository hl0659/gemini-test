# Ashen Spire — Offline Windows Voice Command Listener for GEM-X Webcam Studio
# Uses built-in .NET System.Speech.Recognition (no cloud, no extra packages).
# Emits flushed stdout lines:
#   VOICE_READY:<recognizer_name>
#   VOICE:<ACTION>|<confidence>|<phrase>
# Where ACTION is START | STOP | KEEP | VIEW_1P | VIEW_3P | VIEW_SPLIT | VIEW_OVERLAY

param(
    [double]$MinConfidence = 0.72
)

$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Speech

$engine = New-Object System.Speech.Recognition.SpeechRecognitionEngine
try {
    $engine.SetInputToDefaultAudioDevice()
} catch {
    [Console]::Out.WriteLine("VOICE_ERROR:No default microphone available ($($_.Exception.Message))")
    [Console]::Out.Flush()
    exit 1
}

$choices = New-Object System.Speech.Recognition.Choices
$phraseMap = @{
    "start recording" = "START"
    "begin recording" = "START"
    "action"          = "START"
    "record take"     = "START"
    "stop recording"  = "STOP"
    "cut"             = "STOP"
    "stop take"       = "STOP"
    "cancel"          = "CANCEL"
    "cancel take"     = "CANCEL"
    "discard"         = "CANCEL"
    "trash take"      = "CANCEL"
    "delete take"     = "CANCEL"
    "throw away"      = "CANCEL"
    "keep take"       = "KEEP"
    "save take"       = "KEEP"
    "first person"    = "VIEW_1P"
    "third person"    = "VIEW_3P"
    "split view"      = "VIEW_SPLIT"
    "overlay view"    = "VIEW_OVERLAY"
}
foreach ($p in $phraseMap.Keys) {
    $choices.Add($p)
}

$gb = New-Object System.Speech.Recognition.GrammarBuilder
$gb.Culture = $engine.RecognizerInfo.Culture
$gb.Append($choices)
$grammar = New-Object System.Speech.Recognition.Grammar($gb)
$engine.LoadGrammar($grammar)

[Console]::Out.WriteLine("VOICE_READY:$($engine.RecognizerInfo.Name)")
[Console]::Out.Flush()

try {
    while ($true) {
        $result = $engine.Recognize([TimeSpan]::FromSeconds(2))
        if ($null -ne $result -and $result.Confidence -ge $MinConfidence) {
            $phrase = $result.Text.ToLowerInvariant()
            if ($phraseMap.ContainsKey($phrase)) {
                $action = $phraseMap[$phrase]
                $conf = [Math]::Round($result.Confidence, 2)
                [Console]::Out.WriteLine("VOICE:$action|$conf|$phrase")
                [Console]::Out.Flush()
            }
        }
    }
} finally {
    $engine.Dispose()
}
