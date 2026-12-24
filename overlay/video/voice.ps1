# Reads every line of lines.json with the Korean voice of this computer (nothing is sent anywhere).
param([string]$Dir, [int]$Rate = 1)
Add-Type -AssemblyName System.Speech
$fmt = New-Object System.Speech.AudioFormat.SpeechAudioFormatInfo(44100, 16, 1)
$s = New-Object System.Speech.Synthesis.SpeechSynthesizer
$s.SelectVoice('Microsoft Heami Desktop'); $s.Rate = $Rate
foreach ($l in (Get-Content "$Dir\lines.json" -Raw -Encoding utf8 | ConvertFrom-Json)) {
  $s.SetOutputToWaveFile("$Dir\wav\$($l.id).wav", $fmt); $s.Speak($l.say)
}
$s.Dispose()
