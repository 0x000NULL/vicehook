#requires -Version 7
# Builds ViceHook (Release) and runs every check that needs no game and no network, many at a time (docs/TESTING.md).
#
#   pwsh tools/check.ps1                     the build and all the checks. When all of them passed on a clean tree it writes
#                                            <git common dir>/vh-checked/<tree hash>, and the next run on that tree stops at once
#   pwsh tools/check.ps1 -Force              all of them again, stamp or not
#   pwsh tools/check.ps1 -Only luatest,abi   these only
#   pwsh tools/check.ps1 -Quick              only what the files changed since origin/main could break ($breaks below)
#   pwsh tools/check.ps1 -NoBuild            with the build already in build\
#
# Only a whole run writes the stamp: not -Only, -Quick or -NoBuild, and not one where a check failed or skipped a part.
# Logs: build\check\<name>.log. Exits 1 when a check failed.
param([string[]]$Only, [switch]$NoBuild, [switch]$Quick, [switch]$Force)
$ErrorActionPreference = 'Stop'
Set-Location (Split-Path $PSScriptRoot)
(Get-Process -Id $PID).PriorityClass = 'BelowNormal'  # the build and the checks inherit it: the PC stays usable
$env:MSBUILDDISABLENODEREUSE = 1  # a build's leftover processes would hold its log and temp folder open

# Each check is one cmd line, run from the repository's root. A new step in build.yml goes here too. They can all run at the
# same time: many use a folder of a fixed name in %TEMP%, so each check gets a %TEMP% of its own; their pipes have the
# process id in the name; and only settingstest uses the clipboard. A check that shares more than that can't go in as it is.
$checks = [ordered]@{}
# The slow ones come first
$checks['installtest'] = 'powershell -NoProfile -ExecutionPolicy Bypass -File tests\installtest.ps1 build\Release'
$vs = '-G "Visual Studio 17 2022" -A x64'
foreach ($p in 'template', 'examples\phone-app', 'examples\unlock-doors', 'examples\ports') {
    $out = "build\check\$(Split-Path $p -Leaf)-build"
    $checks[(Split-Path $p -Leaf)] = "cmake -S $p -B $out $vs && cmake --build $out --config Release"
}
$checks['template'] += ' && for %s in (build\check\template-build\vhsim\vhsim.exe build\vhsim\vhsim.exe) do (%s build\check\template-build\Release\MyPlugin.asi' +
    ' --result PLAYER_PED_ID=7 --result GET_ENTITY_MAX_HEALTH=200 --select "My plugin/Heal me"' +
    ' --expect "native ENTITY::SET_ENTITY_HEALTH(7, 0, 200," --expect "toast: My plugin: healed" || exit 1)'
$checks['unlock-doors'] += ' && build\check\unlock-doors-build\Release\doors_test.exe'
$checks['ports'] += ' && cd examples\ports && ..\..\build\Release\lua.exe test.lua'
$checks['vhcli'] = 'pwsh -NoProfile -File tests\vhcli.ps1 -Lua build\Release\lua.exe -Kinds lua,js,cs,cpp'  # rust gets the crate from GitHub
$checks['vhzip'] = 'pwsh -NoProfile -File tests\vhzip.ps1'
$checks['makefiles'] = 'pwsh -NoProfile -File tests\makefiles.ps1'
$checks['rust'] = 'cargo test --offline --manifest-path sdk\rust\vicehook\Cargo.toml --target-dir build\check\cargo'
$checks['releasetest'] = 'pwsh -NoProfile -File tests\releasetest.ps1'
$checks['pausesave'] = 'python tests\pausesave.py selftest'
$checks['modelask'] = 'python tests\modelask.py build\Release build\vhsim'
$checks['otherhook'] = 'python tests\otherhook.py build\Release build\vhsim'
$checks['pluginpages'] = 'python tests\pluginpages.py build\Release build\vhsim'
$checks['modelkeys'] = 'python tests\modelkeys.py build\Release build\vhsim build\check\modelkeys'  # also cargo, so it gets the long limit
$checks['simthreads'] = 'python tests\simthreads.py build\Release build\vhsim'
foreach ($t in 'doccheck', 'apidocs', 'wiki', 'nativenames', 'abi', 'sync', 'changes') { $checks[$t] = "python tools\$t.py selftest && python tools\$t.py" }
$checks['apidocs'] += ' check'
$checks['wiki'] += ' check'
$checks['nativenames'] += ' check'
$checks['sync'] += ' check'
$checks['changes'] += ' check'
$checks['abi'] += ' check build\Release\ViceHook.dll'
foreach ($t in 'live', 'mcp', 'loadergen', 'shotcheck', 'runsummary', 'jobcheck', 'results', 'status', 'previews', 'cliplist',
    'bundle', 'gen_natives', 'restamp') { $checks[$t] = "python tools\$t.py selftest" }
$checks['simgen'] = 'python tools\simgen.py check'
$checks['langcheck'] = 'python tools\langcheck.py'
$checks['vscode'] = 'python tools\vscodenatives.py check && node vscode\test\test.js && python tools\vsix.py "%TEMP%\dev.vsix" 0.0.0'
# rustsys.py and jsnatives.py have no check of their own: they run on a copy, and what they write must be what is committed
$checks['generated'] = '(for %d in (tools sdk\inc sdk\abi sdk\rust\vicehook\src js\types) do xcopy /i /q /y %d "%TEMP%\r\%d")' +
    ' && python "%TEMP%\r\tools\rustsys.py" && python "%TEMP%\r\tools\jsnatives.py"' +
    ' && git diff --no-index --exit-code --stat --ignore-cr-at-eol sdk\rust\vicehook\src "%TEMP%\r\sdk\rust\vicehook\src"' +
    ' && git diff --no-index --exit-code --stat --ignore-cr-at-eol js\types "%TEMP%\r\js\types"'
$checks['lint'] = 'git grep -nE "GetCurrentFiber[[:space:]]*\(" -- src & if errorlevel 2 (exit 1) else if errorlevel 1 (exit 0)' +
    ' else (echo FAIL read the fiber with currentFiber in src/core.cpp, not GetCurrentFiber, #89& exit 1)'
foreach ($t in 'selftest', 'luatest', 'luautest', 'modsdktest', 'nettest', 'jstest', 'presenttest', 'hidpadtest', 'dirtytest', 'bonetest', 'atlastest',
    'settingstest', 'picturetest', 'thumbtest', 'savebackuptest', 'oldhost', 'oldpluginhost', 'culprittest') { $checks[$t] = "build\Release\$t.exe" }
$checks['animtest'] = 'build\Release\animtest.exe C:\Windows\Fonts\georgia.ttf'
$checks['reloadtest'] = 'build\Release\reloadtest.exe build\Release\testplugin.asi'
$checks['moduletest'] = 'build\Release\moduletest.exe build\extra-modules\ViceHookModuleTest'
$checks['crashtest'] = 'build\Release\crashtest.exe build\Release\testplugin.asi'
$checks['visetest'] = 'build\Release\visetest.exe build\Release\visestub.asi'
$checks['shvitest'] = 'build\Release\shvitest.exe build\Release\shvistub.asi'
$checks['coroqtest'] = 'build\Release\coroqtest.exe build\Release\ViceHook.dll'
$checks['unnamedtest'] = 'build\Release\unnamedtest.exe build\Release\ViceHook.dll build\Release\bigmodule.dll'
$checks['kelvaroqtest'] = 'build\Release\kelvaroqtest.exe build\Release\ViceHookKelvaroq.dll build\Release\ViceHook.dll'
$checks['overlaytest'] = 'build\Release\overlaytest.exe assets\social-preview.png "%TEMP%\overlay.png"'
$checks['rpfmodtest'] = 'build\Release\rpfmodtest.exe build\Release\fakevicerpf.exe'
$checks['catalogtest'] = 'build\Release\catalogtest.exe build\Release\fakevicerpf.exe'
$checks['loadertest'] = 'build\Release\loadertest.exe build\loader\Release\xinput1_4.dll build\Release\fakehook_lean.dll'
$checks['earlyhost'] = 'build\Release\earlyhost.exe build\Release\ViceHook.dll'
$checks['report'] = 'build\Release\selftest.exe --report C:\Windows\System32\notepad.exe data\natives-1794606036.json > "%TEMP%\r.txt"' +
    ' && findstr /c:"not a build ViceHook knows" "%TEMP%\r.txt" && findstr /c:"not found: 6829" "%TEMP%\r.txt"'
$checks['template-lua'] = 'cd template-lua && ..\build\Release\lua.exe tools/test.lua'
$checks['garage'] = 'cd examples\garage && ..\..\build\Release\lua.exe tools/test.lua'
$checks['time'] = 'cd menu\mods\time && ..\..\..\build\Release\lua.exe test.lua'
$checks['cookbook'] = 'build\Release\lua.exe tools\cookbook-test.lua'
foreach ($d in Get-ChildItem examples\*\test.lua | ForEach-Object { $_.Directory.Name } | Where-Object { $_ -ne 'ports' }) {
    $checks[$d] = "cd examples\$d && ..\..\build\Release\lua.exe test.lua"
}

# -Quick: a changed file, and the checks it could break. The first line that matches counts. A file no line names, or a name
# that is no check, runs everything. doccheck always runs: it reads every text file.
$breaks = [ordered]@{
    '^docs/vh\.md$'                  = 'apidocs', 'wiki', 'cookbook', 'nativenames', 'vhzip'  # vhzip runs that page's commands
    '^(docs/.*|[^/]*\.md)$'          = 'apidocs', 'wiki', 'cookbook', 'nativenames'
    '^tests/(\w+)\.(cpp|ps1|py)$'    = '$1'
    '^tools/(mcp|jobcheck|previews|cliplist|apidocs|wiki|doccheck|langcheck|loadergen|restamp|simgen)\.py$' = '$1'
    '^tools/sitepage\.py$'          = 'apidocs', 'wiki'
    '^examples/(hud|exports)/.*$'    = '$1', 'luatest', 'overlaytest', 'wiki'
    '^examples/(js|csharp)/.*$'      = 'vhcli', 'wiki'
    '^examples/make-files\.ps1$'     = 'makefiles'
    '^examples/([\w-]+)/.*$'         = '$1', 'wiki'
    '^vscode/.*$'                    = 'vscode'
    '^installer/.*$'                 = 'installtest', 'vhzip'
    '^tools/vh\.(ps1|bat)$'          = 'vhcli', 'vhzip'
    '^changes/.*$'                   = 'changes'
    '^\.github/.*$'                  = @()
}

function Ask {
    $answer = & git.exe @args
    if ($LASTEXITCODE) { throw "git $args failed ($LASTEXITCODE)" }
    $answer
}
$tree = Ask rev-parse 'HEAD^{tree}'
$stamp = Join-Path (Ask rev-parse --path-format=absolute --git-common-dir) "vh-checked/$tree"
$clean = -not (Ask status --porcelain --untracked-files=normal)
if ($clean -and -not $Force -and (Test-Path $stamp)) {
    Write-Host "This tree has passed every check already (-Force runs them again):"
    Get-Content $stamp
    exit 0
}

$names = @($checks.Keys)
if ($Only) {
    $names = @($Only -split ',' | Where-Object { $_ })
    $unknown = $names | Where-Object { -not $checks.Contains($_) }
    if ($unknown) { throw "no check named $($unknown -join ', '). There are: $($checks.Keys -join ', ')" }
} elseif ($Quick) {
    $base = Ask merge-base origin/main HEAD
    $changed = @(Ask -c core.quotepath=off diff --name-only --no-renames $base) + @(Ask -c core.quotepath=off ls-files --others --exclude-standard)
    $picked = @('doccheck') + @(foreach ($f in $changed | Where-Object { $_ }) {
        $line = $breaks.Keys | Where-Object { $f -match $_ } | Select-Object -First 1
        $hit = if ($line) { @($breaks[$line] | ForEach-Object { $f -replace $line, $_ }) } else { @('?') }
        if ($hit | Where-Object { -not $checks.Contains($_) }) { Write-Host "$f could break any of them: all the checks run"; $names; break }
        $hit
    })
    $names = @($names | Where-Object { $_ -in $picked })
}
$whole = -not ($Only -or $Quick -or $NoBuild)

$logs = Join-Path (Get-Location).ProviderPath 'build\check'
New-Item -ItemType Directory -Force $logs | Out-Null
$clock = [Diagnostics.Stopwatch]::StartNew()
if (-not $NoBuild -and ($names | Where-Object { $checks[$_] -match 'build\\(Release|vhsim|loader)' })) {
    Write-Host 'Building (Release)'
    $log = "$logs\build.log"
    $global:LASTEXITCODE = 0
    if (Test-Path build\CMakeCache.txt) { '' > $log } else { cmake -S . -B build -G 'Visual Studio 17 2022' -A x64 *> $log }
    if (-not $LASTEXITCODE) { cmake --build build --config Release --parallel *>> $log }
    if ($LASTEXITCODE) {
        Select-String $log -Pattern '\berror\b' | Select-Object -First 15 | ForEach-Object { Write-Host "    $($_.Line.Trim())" }
        Write-Host "FAIL: the build ($log)"
        if ($clean) { Remove-Item $stamp -ErrorAction SilentlyContinue }
        exit 1
    }
    Write-Host ("built in {0:n0} s" -f $clock.Elapsed.TotalSeconds)
}

$clock.Restart()
$temp = Join-Path ([IO.Path]::GetTempPath()) "vh-check-$PID"
$width = ($names | Measure-Object Length -Maximum).Maximum
$waiting = [Collections.Generic.List[string]]$names
$running = @{}
$failed = @(); $skipped = @(); $passed = @()
try {
    while ($waiting.Count -or $running.Count) {
        foreach ($name in @($waiting)) {
            if ($running.Count -ge [Environment]::ProcessorCount) { break }
            $own = (New-Item -ItemType Directory -Force "$temp\$name").FullName
            $start = [Diagnostics.ProcessStartInfo]::new('cmd.exe', "/d /s /c `"($($checks[$name])) > `"$logs\$name.log`" 2>&1 < nul`"")
            $start.WorkingDirectory = (Get-Location).ProviderPath
            $start.CreateNoWindow = $true
            $start.Environment['TEMP'] = $start.Environment['TMP'] = $own
            [void]$start.Environment.Remove('PSModulePath')  # PowerShell 7's, which Windows PowerShell 5.1 (installtest) can't use
            $running[$name] = @{ process = [Diagnostics.Process]::Start($start); clock = [Diagnostics.Stopwatch]::StartNew()
                limit = $checks[$name] -match 'cmake|cargo|modelkeys|vhcli|vhzip|installtest|(sync|doccheck)\.py' ? 900 : 300 }
            [void]$waiting.Remove($name)
        }
        Start-Sleep -Milliseconds 50
        foreach ($name in @($running.Keys)) {
            $r = $running[$name]
            $late = $r.clock.Elapsed.TotalSeconds -gt $r.limit
            if (-not $r.process.HasExited -and -not $late) { continue }
            if ($late) { $r.process.Kill($true) }
            $r.process.WaitForExit()
            $running.Remove($name)
            $code = $r.process.ExitCode
            $why = if ($late) { "stopped after $($r.limit) s" } elseif ($code) { "exit $code" }
            # A part a check left out, by its own words: "skip audio: ...", "versions skipped (...)"
            $skip = Get-Content "$logs\$name.log" | Where-Object { $_ -match '^\s*skip\b|\bskipped( \(|\)$)' -and $_ -notmatch '^\s*(pass|ok|FAIL)\b' }
            if ($why) { $failed += $name } elseif ($skip) { $skipped += $name; $why = "but: $(@($skip)[0].Trim())" } else { $passed += $name }
            Write-Host ("{0}  {1}  {2,6:n1} s  {3}" -f ($name -in $failed ? 'FAIL' : 'pass'), $name.PadRight($width), $r.clock.Elapsed.TotalSeconds, $why)
        }
    }
} finally {
    foreach ($r in $running.Values) { try { $r.process.Kill($true) } catch {} }  # Ctrl+C
    Remove-Item $temp -Recurse -Force -ErrorAction SilentlyContinue
}

foreach ($name in $failed) {
    Write-Host "`n$name (build\check\$name.log):"
    $lines = @(Get-Content "$logs\$name.log" | Where-Object { $_ })
    $bad = @($lines | Where-Object { $_ -cmatch 'FAIL|\berror\b|Error\b|not recognized' -and $_ -notmatch '^\s*(pass|ok)\b' })
    ($bad ? ($bad | Select-Object -First 10) : ($lines | Select-Object -Last 10)) | ForEach-Object { Write-Host "    $_" }
}
Write-Host ("`n{0}: {1} passed, {2} failed, {3} with a part skipped, in {4:n0} s" -f ($failed ? 'FAIL' : 'PASS'),
    $passed.Count, $failed.Count, $skipped.Count, $clock.Elapsed.TotalSeconds)

# The stamp says this exact tree passed: nothing uncommitted before or after, and the same commit's tree as at the start
$clean = $clean -and -not (Ask status --porcelain --untracked-files=normal) -and (Ask rev-parse 'HEAD^{tree}') -eq $tree
if ($failed) {
    if ($clean) { Remove-Item $stamp -ErrorAction SilentlyContinue }  # from an earlier run, with -Force now
    exit 1
}
if (-not $whole) { exit 0 }
if (-not $clean) { Write-Host 'No stamp: the tree has changes that are not committed'; exit 0 }
if ($skipped -or $passed.Count -ne $checks.Count) { Write-Host "No stamp: a part was skipped in $($skipped -join ', ')"; exit 0 }
New-Item -ItemType Directory -Force (Split-Path $stamp) | Out-Null
Set-Content $stamp "$(Get-Date -Format 'yyyy-MM-dd HH:mm:ss zzz')", "commit $(Ask rev-parse HEAD)", "checks: $($passed -join ', ')"
Write-Host "Stamp: $stamp"
