# The last step of the reload-hook job, after live.ps1 stop: exit 0 only when the whole run passed.
# -Out holds verdict.txt and ViceHook-rlh1.log (rlh.ps1), state.json (live's own, copied before rlh.ps1) and stop.txt (what the stop printed).
# -Build is the first 8 characters of the commit the job built. The game's log has to name it.
param([Parameter(Mandatory)][string]$Out, [Parameter(Mandatory)][string]$Build, [string]$Layers = 'E:\GTA6\layers')
$ErrorActionPreference = 'Stop'
$why = @()
$v = @(Get-Content "$Out\verdict.txt" -ErrorAction SilentlyContinue)
if (-not $v) { $why += 'no verdict.txt, rlh.ps1 did not run' }
foreach ($w in 'RLH1 PASS plain', 'RLH1 PASS control', 'RLH1 PASS after', 'RLH1 DONE, 0 bad') { if (-not @($v -like "$w*").Count) { $why += "no line '$w'" } }
$why += @($v -match '^RLH1 (FAIL|SETUP)')

$first = "$(Get-Content "$Out\ViceHook-rlh1.log" -TotalCount 1 -ErrorAction SilentlyContinue)"
if (-not $first) { $why += 'no ViceHook-rlh1.log, so the build that ran is not known' }
elseif ($first -notmatch "\(dev $([regex]::Escape($Build))\)") { $why += "wrong build, not ${Build}: $first" }

$stop = @(Get-Content "$Out\stop.txt" -ErrorAction SilentlyContinue)
foreach ($w in 'the game closed', 'game.lock given back') { if ($stop -notcontains $w) { $why += "no normal close: the stop did not say '$w'" } }

# live.ps1 start empties the mods folder. The save backup it puts in home\data can hold old files, so those go by time.
$s = $null; try { $s = Get-Content "$Out\state.json" -Raw | ConvertFrom-Json } catch { $why += 'no state.json, so the start time and the boot folder are not known' }
foreach ($d in "$Layers\larp\src\target\release\mods", $s.out, $Out) { if ($d -and (Test-Path "$d\ViceHook-crash.txt")) { $why += "crash report: $d\ViceHook-crash.txt" } }
$since = if ($s.started) { [datetime]$s.started } else { [datetime]::MinValue }
$why += @(Get-ChildItem "$Layers\larp\home\data" -Recurse -File -ErrorAction SilentlyContinue |
  Where-Object { $_.Name -match '\.dmp(\.part)?$|^crashes\.log$' -and $_.LastWriteTime -ge $since } | ForEach-Object { "crash report: $($_.FullName)" })

if ($why) { $why | ForEach-Object { "RLH1 NOT PASSED: $_" }; exit 1 }
'RLH1 PASSED: plain, control and after, no crash report, a normal close'
exit 0
