# Tries rlh.ps1 against a made log, no game: good has to pass, each fault has to give its own word. Then rlhend.ps1 on made results.
# -Dir is a new or empty folder for the made logs. Nothing is deleted, so it stops when the folder has anything in it. Exit 1 when a case fails.
param([Parameter(Mandatory)][string]$Dir)
$ErrorActionPreference = 'Stop'
$Dir = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Dir)
if ($Dir -match '[\[\]]') { throw "-Dir can't have [ or ] in it: $Dir" }
if (Test-Path -LiteralPath $Dir -PathType Leaf) { throw "-Dir is a file: $Dir" }
if (Test-Path -LiteralPath $Dir) { if (Get-ChildItem -LiteralPath $Dir -Force | Select-Object -First 1) { throw "-Dir has to be a new or empty folder: $Dir" } }
else { New-Item -ItemType Directory $Dir | Out-Null }
$cases = 0; $failed = 0
$fake = {
  param($Mods, $Case)
  $log = "$Mods\ViceHook.log"; $park = "$Mods\runstub-park.txt"; $n = 1; $c = 0; $r = 0; $in = $false
  function W($t) { foreach ($k in 1..20) { try { Add-Content $log "[00:00:00] $t" -ErrorAction Stop; break } catch { Start-Sleep -Milliseconds 20 } } }
  $sum = { param($k) W "reload: looked at 200 of $(if ($Case -eq 'thin') { 900 } else { 201 }) threads (1 plugins had hooks), $k old copies stay. The game stood still for up to 3.0 ms, the largest stack was 90 KB, 0 were cut at 2048 KB" }
  $keep = { param($t = 77) W "plugin runstub.asi: a game thread is still in one of its hooks, so its old copy stays in memory until the game closes. Its DllMain wasn't told. (thread $t, +0x1234, stack +0)" }
  while (-not (Test-Path "$Mods\end")) {
    if (Test-Path "$Mods\reload") {
      Remove-Item "$Mods\reload"; $r++
      if ($Case -eq 'lost' -or ($Case -eq 'lostafter' -and $r -gt 4)) { continue }
      if ($Case -eq 'hang' -or ($Case -eq 'hangafter' -and $r -gt 4)) { return }
      if ($in) {
        $in = $false
        if ($Case -eq 'waits') { W "runstub C$n SETUP: thread 77 was held for 90 s and no next copy came"; continue }
        if ($Case -eq 'hangcontrol') { W "runstub C$n SETUP: thread 77 was held for 90 s and no next copy came"; return }
        if ($Case -eq 'nonext') { & $keep; & $sum 1; W "runstub C$n SETUP: thread 77 was held for 90 s and no next copy came"; continue }
        if ($Case -eq 'crash') { & $sum 0; W "runstub C$n detached"; Set-Content "$Mods\dead" x; return }
        if ($Case -eq 'report') { & $sum 0; Set-Content "$Mods\ViceHook-crash.txt" x; return }
        if ($Case -eq 'latelook') { W "runstub C$n returned, thread 77: the next copy was loaded while it was held"; & $keep; & $sum 1; $n++; continue }
        if ($Case -eq 'freed') { & $sum 0; W "runstub C$n detached" }
        else { & $keep $(if ($Case -eq 'other') { 88 } else { 77 }); & $sum 1; if ($Case -eq 'keptgone') { W "runstub C$n detached" } }
        W "runstub C$n returned, thread 77: the next copy was loaded while it was held"
      }
      elseif ($Case -eq 'keeps') { & $keep; & $sum 1 } else { & $sum 0; W "runstub C$n detached" }
      $n++
    }
    if (Test-Path $park) {
      Remove-Item $park
      if ($Case -eq 'crashpark') { Set-Content "$Mods\dead" x; return }
      if ($Case -eq 'nothread') { W "runstub C$n SETUP: the game function to call through has 0 matches" }
      else { W "runstub C$n parked, own thread 77, in function 0, called from game code +0x2a225ba"; $in = $true }
    }
    $c++
    W "runstub C$n calls $(if ($Case -eq 'nocalls') { 0 } else { $c }) radio_update, 0 pose_pass, tick thread 5, threads 5 77"
    Start-Sleep -Milliseconds 100
  }
}
$want = [ordered]@{ good = 'PASS after'; keeps = 'FAIL plain: 3 of 3'; thin = 'FAIL plain: 3 looks'; nothread = 'SETUP control: no thread was held'; waits = 'SETUP control: no next copy came'; nonext = 'FAIL control: the look ran while thread 77'; freed = 'FAIL control: the held copy was not kept'
  other = 'SETUP control: another thread than 77'; lost = 'SETUP plain reload 1: no line about the look'; lostafter = 'SETUP after reload 1: no line about the look'
  keptgone = 'FAIL control: the kept copy was detached'; latelook = 'SETUP control: the look came after'; crash = 'FAIL control: the game crashed'; report = 'FAIL control: the game crashed'
  pipegone = 'FAIL after: the game crashed'; pipebroke = 'SETUP: the script stopped: no live game'; nogame = 'SETUP: no game was running'
  diedboot = 'FAIL start: the game is gone'; diedother = 'SETUP: no game was running'; crashpark = 'FAIL control: the game crashed while a thread'
  hang = 'FAIL plain reload 1: the game stands still'; hangcontrol = 'FAIL control: the game stands still'; hangafter = 'FAIL after reload 1: the game stands still' }
foreach ($k in $want.Keys) {
  $m = "$Dir\$k"; New-Item -ItemType Directory $m | Out-Null; $sent = @{ n = 0 }
  # Gone before the start: the fake game ends at once and writes nothing. The log is this job's in diedboot and an older one in diedother.
  if ($k -in 'nogame', 'diedboot', 'diedother') { Set-Content "$m\dead" x; Set-Content "$m\end" x }
  if ($k -like 'died*') { Set-Content "$m\ViceHook.log" "[00:00:00] ViceHook 0.0.0 (dev $(if ($k -eq 'diedboot') { 'abcd1234' } else { '11111111' })) in here" }
  # The fifth reload is the first one after the control. In pipegone the game has died by then, in pipebroke only the pipe fails.
  $send = {
    $sent.n++
    if ($sent.n -eq 5 -and $k -in 'pipegone', 'pipebroke') { if ($k -eq 'pipegone') { Set-Content "$m\dead" x }; throw 'no live game' }
    Set-Content "$m\reload" x; 'made answer'
  }
  $j = Start-Job $fake -ArgumentList $m, $k
  $r = @(try { & "$PSScriptRoot\rlh.ps1" -Mods $m -Out "$m\out" -Build abcd1234 -Reloads 3 -Settle 1 -Wait 5 -Still 3 -Send $send -Alive { -not (Test-Path "$m\dead") } } catch { "threw: $_" })
  Set-Content "$m\end" x; $j | Wait-Job | Remove-Job
  $v = @($r -match '^RLH1 '); $ok = -not (Compare-Object $v @(Get-Content "$m\out\verdict.txt")) -and [bool]($v -match [regex]::Escape($want[$k])); if ($k -eq 'good') { $ok = $ok -and $v[-1] -eq 'RLH1 DONE, 0 bad' }
  $ok = $ok -and $v[-1] -like 'RLH1 DONE*' -and ($k -eq 'nogame' -or (Test-Path "$m\out\ViceHook-rlh1.log")) -and (Test-Path "$m\out\ViceHook-crash.txt") -eq ($k -eq 'report')
  # A stop never ends in an error, and what the pipe answered is printed
  $ok = $ok -and -not @($r -match '^threw').Count -and ($sent.n -eq 0 -or $r -contains 'pipe: made answer')
  $cases++; if (-not $ok) { $failed++ }
  "$(if ($ok) { 'pass' } else { 'FAIL' }) $k | $($v -join ' | ')"
}

# rlhend.ps1: a full good result exits 0, and each single fault exits 1 with its own reason
$end = [ordered]@{
  good = 0, 'RLH1 PASSED', {}
  olddump = 0, 'RLH1 PASSED', { Set-Content "$l\larp\home\data\old.dmp" x; (Get-Item "$l\larp\home\data\old.dmp").LastWriteTime = '2026-01-01' }
  noverdict = 1, 'no verdict.txt', { Remove-Item "$o\verdict.txt" }
  nocontrol = 1, "no line 'RLH1 PASS control'", { Set-Content "$o\verdict.txt" (@(Get-Content "$o\verdict.txt") -notmatch 'control') }
  notdone = 1, "no line 'RLH1 DONE", { Set-Content "$o\verdict.txt" (@(Get-Content "$o\verdict.txt") -notmatch 'DONE') }
  fail = 1, 'RLH1 FAIL plain', { Add-Content "$o\verdict.txt" 'RLH1 FAIL plain: made' }
  setup = 1, 'RLH1 SETUP control', { Add-Content "$o\verdict.txt" 'RLH1 SETUP control: made' }
  noclose = 1, 'no normal close', { Set-Content "$o\stop.txt" 'game.lock given back' }
  nostop = 1, 'no normal close', { Remove-Item "$o\stop.txt" }
  nostate = 1, 'no state.json', { Remove-Item "$o\state.json" }
  crash = 1, 'ViceHook-crash.txt', { Set-Content "$l\larp\src\target\release\mods\ViceHook-crash.txt" x }
  bootcrash = 1, 'ViceHook-crash.txt', { Set-Content "$l\boot\ViceHook-crash.txt" x }
  outcrash = 1, 'ViceHook-crash.txt', { Set-Content "$o\ViceHook-crash.txt" x }
  wrongbuild = 1, 'wrong build, not abcd1234', { Set-Content "$o\ViceHook-rlh1.log" 'ViceHook 0.0.0 (dev 11111111)' }
  nolog = 1, 'no ViceHook-rlh1.log', { Remove-Item "$o\ViceHook-rlh1.log" }
  dump = 1, 'new.dmp', { Set-Content "$l\larp\home\data\new.dmp" x }
}
foreach ($k in $end.Keys) {
  $m = "$Dir\end-$k"; $o = "$m\out"; $l = "$m\layers"
  New-Item -ItemType Directory $o, "$l\larp\home\data", "$l\larp\src\target\release\mods", "$l\boot" | Out-Null
  Copy-Item "$Dir\good\out\verdict.txt" $o
  Set-Content "$o\stop.txt" 'the game closed', 'game.lock given back'
  Set-Content "$o\ViceHook-rlh1.log" 'ViceHook 0.0.0 (dev abcd1234)'
  @{ started = '{0:yyyy-MM-ddTHH:mm:ss}' -f (Get-Date).AddMinutes(-5); out = "$l\boot" } | ConvertTo-Json | Set-Content "$o\state.json"
  . $end[$k][2]
  $r = @(pwsh -NoProfile -File "$PSScriptRoot\rlhend.ps1" -Out $o -Build abcd1234 -Layers $l); $x = $LASTEXITCODE
  $ok = $x -eq $end[$k][0] -and "$r".Contains($end[$k][1]); $cases++; if (-not $ok) { $failed++ }
  "$(if ($ok) { 'pass' } else { 'FAIL' }) end $k | exit $x | $($r -join ' | ')"
}
"$($cases - $failed) of $cases cases passed"
exit [int]($failed -gt 0)
