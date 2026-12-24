# The reload-hook game part: runs beside a game that is in the world with runstub.asi loaded.
# Prints RLH1 PASS, SETUP or FAIL lines and writes them to -Out\verdict.txt, which rlhend.ps1 checks. A game that is gone in the middle of it is a FAIL.
# -Build is the first 8 characters of the commit the job built: a game that is gone at the start is a FAIL when the log names it, else a SETUP.
# Nothing here counts frames, so a slow game only needs more of the seconds below.
# -Send is what sends one reload and -Alive says if the game still runs, so rlhtest.ps1 can try this without a game.
param([string]$Mods = 'E:\GTA6\layers\larp\src\target\release\mods', [string]$Out, [string]$Build,
      [scriptblock]$Send = { & 'E:\GTA6\layers\live.ps1' pipe -Line 'reload' },
      [scriptblock]$Alive = { $s = Get-Content 'E:\GTA6\layers\live\state.json' -Raw -ErrorAction SilentlyContinue; if ($s) { $s = $s | ConvertFrom-Json }; [bool]($s.pid -and (Get-Process -Id $s.pid -ErrorAction SilentlyContinue)) },
      [int]$Reloads = 20, [int]$Settle = 30, [int]$Wait = 60, [int]$Still = 30)
$ErrorActionPreference = 'Stop'
$log = "$Mods\ViceHook.log"; $crash = "$Mods\ViceHook-crash.txt"; $park = "$Mods\runstub-park.txt"; $script:bad = 0; $script:now = 'start'; $held = 0
function Get-Log { @(Get-Content $log -ErrorAction SilentlyContinue) }
if ($Out) { New-Item -ItemType Directory $Out -Force | Out-Null; Remove-Item "$Out\verdict.txt", "$Out\ViceHook-rlh1.log", "$Out\ViceHook-crash.txt" -ErrorAction Ignore }
function Say($t) { "RLH1 $t"; if ($Out) { Add-Content "$Out\verdict.txt" "RLH1 $t" }; if ($t -match '^(FAIL|SETUP)') { $script:bad++ } }
# Why the game counts as gone, or nothing while it runs
function Get-Gone { if (Test-Path $crash) { 'ViceHook wrote a crash report' } elseif (-not (& $Alive)) { 'its process is gone' } }
function Test-Gone { $w = Get-Gone; if ($w) { throw "the game is gone, $w" } }
function Finish {
  if ($Out) { Copy-Item $log "$Out\ViceHook-rlh1.log" -ErrorAction SilentlyContinue; Copy-Item $crash $Out -ErrorAction SilentlyContinue }
  (Get-Log) -match 'runstub|^.*reload: |still in one of its hooks' | Select-Object -Last 60; Say "DONE, $script:bad bad"
}
# The pipe can break a moment before the process ends, so a stop waits up to 10 seconds to see which one it was.
# It ends without an error, so the job's stop and rlhend.ps1 still run. rlhend.ps1 fails on what the verdict says.
trap {
  $err = "$_"; $end = (Get-Date).AddSeconds(10)
  while (-not ($w = Get-Gone) -and (Get-Date) -lt $end) { Start-Sleep -Milliseconds 500 }
  if ($w) { Say "FAIL ${script:now}: the game crashed$(if ($script:now -eq 'control') { if ($held) { " after thread $held was held in the hook" } else { ' while a thread was put in the hook' } }) ($w)" }
  else { Say "SETUP: the script stopped: $err" }
  Finish; exit 0
}
# Waits for a line after line $from that matches; its number, or -1 after $sec seconds. Throws when the game is gone and the line isn't there.
function Wait-Line([string]$re, [int]$from, [int]$sec) {
  $end = (Get-Date).AddSeconds($sec)
  do {
    $w = Get-Gone; $g = Get-Log
    for ($i = $from; $i -lt $g.Count; $i++) { if ($g[$i] -match $re) { return $i } }
    if ($w) { throw "the game is gone, $w" }
    Start-Sleep -Milliseconds 500
  } while ((Get-Date) -lt $end)
  -1
}
$calls = 'runstub (\S+) calls (\d+) radio_update, (\d+) pose_pass, tick thread (\d+), threads(.*)$'
$some = 'runstub \S+ calls (?!0 radio_update, 0 pose_pass)\d+'
$sum = 'reload: looked at (\d+) of (\d+) threads \((\d+) plugins had hooks\), (\d+) old copies stay'
function Send-Reload { "pipe: $((& $Send) -join ' ')" }
# After a reload that gave no look: a lost one leaves the old copy, which writes its calls line every 5 seconds. A game that hangs writes none.
function Test-Still { (Wait-Line 'runstub \S+ calls \d' (Get-Log).Count $Still) -lt 0 }
function Get-Copy([string]$line) { if ($line -match 'runstub (\S+) ') { $Matches[1] } }

Remove-Item $park -ErrorAction SilentlyContinue
if (-not (Test-Path $crash) -and -not (& $Alive)) {
  $first = "$(Get-Content $log -TotalCount 1 -ErrorAction SilentlyContinue)"
  if ($Build -and $first -match "\(dev $([regex]::Escape($Build))\)") { Say "FAIL start: the game is gone, and it had started with this build: $first" }
  else { Say 'SETUP: no game was running at the start' }
  Finish; return
}
$at = Wait-Line $some 0 120
if ($at -lt 0) { (Get-Log) -match 'runstub'; Say 'SETUP: neither function was called in 2 minutes, so nothing was tested'; Finish; return }
$copy = Get-Copy (Get-Log)[$at]

# Plain part
$script:now = 'plain'
$kept = 0; $done = 0; $thin = 0; $told = 0
foreach ($n in 1..$Reloads) {
  $from = (Get-Log).Count
  Send-Reload
  $at = Wait-Line "runstub (?!$copy )\S+ calls (?!0 radio_update, 0 pose_pass)\d+" $from $Wait
  $g = Get-Log
  if ($at -lt 0 -and -not @($g | Select-Object -Skip $from | Where-Object { $_ -match $sum }).Count) {
    if (Test-Still) { Say "FAIL plain reload ${n}: the game stands still, no look and no calls line" } else { Say "SETUP plain reload ${n}: no line about the look in $Wait s, the reload was lost" }
    Finish; return
  }
  if ($at -lt 0) { Say "FAIL plain reload ${n}: the next copy counted no calls in $Wait s"; Finish; return }
  $part = $g[$from..$at]
  $s = @($part -match $sum)[0]
  if (-not ($s -match $sum)) { Say "SETUP plain reload ${n}: no line about the look"; Finish; return }
  if ([int]$Matches[1] -lt [int]$Matches[2] * 0.9) { $thin++ }
  if (@($part -match 'plugin runstub\.asi: a game thread is still in one of its hooks').Count) { $kept++ }
  elseif (@($part -match "runstub $copy detached").Count) { $told++ }
  "reload ${n}: $s"
  $done++; $copy = Get-Copy $g[$at]
}
"plain: $done reloads, $told old copies went, $kept stayed, $thin looks saw under 9 of 10 threads"
if ($thin) { Say "FAIL plain: $thin looks saw under 9 of 10 of the game's threads" }
if ($kept -gt 1) { Say "FAIL plain: $kept of $done old copies stayed. Safe, but look at which thread and address" }
if ($told + $kept -ne $done) { Say "FAIL plain: $($done - $told - $kept) old copies neither went nor were named" }
if (-not $script:bad) { Say 'PASS plain' }

# Control part: a thread runstub makes itself is held in the hook, and then one reload is sent. The thread goes in through
# a real call in the game's code, and neither the reload nor the game's main loop waits for it.
$from = (Get-Log).Count
$script:now = 'control'
Set-Content $park 'park' -Encoding ascii
$at = Wait-Line "runstub $copy (parked, own thread|SETUP)" $from 60
$g = Get-Log
if ($at -lt 0 -or $g[$at] -notmatch 'parked, own thread (\d+)') { Remove-Item $park -ErrorAction SilentlyContinue; Say 'SETUP control: no thread was held in the hook'; Finish; return }
$held = $Matches[1]
Send-Reload
$back = Wait-Line "runstub $copy (returned|SETUP)" $at 100
$late = $back -ge 0 -and (Get-Log)[$back] -match 'SETUP'
$new = if ($late) { -1 } else { Wait-Line "runstub (?!$copy )\S+ calls (?!0 radio_update, 0 pose_pass)\d+" $at 60 }
Test-Gone
$g = Get-Log
$gone = @($g[$at..($g.Count - 1)] -match "runstub $copy detached").Count
$look = -1; for ($i = $at; $i -lt $g.Count; $i++) { if ($g[$i] -match $sum) { $look = $i; break } }
if ($late -and $gone -and $look -ge 0 -and $look -lt $back) { Say "FAIL control: the old copy was let go while thread $held was in it" }
elseif ($late -and $look -ge 0 -and $look -lt $back) { Say "FAIL control: the look ran while thread $held was held, but no next copy came" }
elseif ($late -and (Test-Still)) { Say "FAIL control: the game stands still after the reload, no look and no calls line" }
elseif ($late) { Say "SETUP control: no next copy came while thread $held was held, so the reload was lost or waited for it" }
elseif ($back -lt 0) { Say "FAIL control: thread $held never came back from the hook" }
elseif ($look -lt 0 -or $look -gt $back) { Say 'SETUP control: the look came after the held thread had returned' }
else {
  $name = @($g[$at..($g.Count - 1)] -match "plugin runstub\.asi: a game thread is still in one of its hooks.*\(thread (\d+),")[0]
  if (-not $name) { Say 'FAIL control: the held copy was not kept' }
  elseif ($gone) { Say 'FAIL control: the kept copy was detached' }
  elseif ($new -lt 0) { Say 'FAIL control: the next copy counted no calls' }
  elseif ($name -notmatch "\(thread $held,") { Say "SETUP control: another thread than $held kept the old copy, so the held one shows nothing: $name" }
  else { Say "PASS control: thread $held was held, the old copy stayed, the thread returned and the next copy counts" }
}
if ($new -ge 0) { $copy = Get-Copy $g[$new] }

# After it: the kept copy isn't counted again, and the game goes on
$script:now = 'after'; $again = 0
foreach ($n in 1..3) {
  $from = (Get-Log).Count
  Send-Reload
  $at = Wait-Line "runstub (?!$copy )\S+ calls (?!0 radio_update, 0 pose_pass)\d+" $from $Wait
  $g = Get-Log
  if (-not @($g | Select-Object -Skip $from | Where-Object { $_ -match $sum }).Count) {
    if ($at -lt 0 -and (Test-Still)) { Say "FAIL after reload ${n}: the game stands still, no look and no calls line" } else { Say "SETUP after reload ${n}: no line about the look in $Wait s, the reload was lost" }
    Finish; return
  }
  if ($at -lt 0) { Say "FAIL after reload ${n}: the next copy counted no calls in $Wait s"; Finish; return }
  $copy = Get-Copy $g[$at]
  if (@($g[$from..$at] -match 'plugin runstub\.asi: a game thread is still in').Count) { $again++ }
}
if ($again -gt 1) { Say "FAIL after: $again of 3 old copies stayed" }
Start-Sleep $Settle
$from = (Get-Log).Count
if ((Wait-Line $some $from 30) -lt 0) { Say 'FAIL after: the game stopped calling the hooks' }
elseif ($again -le 1) { Say 'PASS after: 3 more reloads, and the game goes on' }
Finish
