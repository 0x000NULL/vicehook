# tools/release.ps1 offline. Run passes every flag on to the program. -Publish stops on each of its checks before it
# makes or pushes a tag. -Finish checks the draft's files by a download when the API gives no digest, and takes a
# release before with an empty page. git, gh, python and Start-Sleep are stand-in functions here, and a copy of release.ps1
# runs in a temp folder with the made-up version 9.9.9: nothing reaches this repository or GitHub.
#   pwsh -NoProfile -File tests\releasetest.ps1
$ErrorActionPreference = 'Stop'
$release = "$PSScriptRoot\..\tools\release.ps1"
$failed = 0
function Check([string]$name, [bool]$ok) {
    if ($ok) { Write-Host "ok    $name" } else { Write-Host "FAIL  $name"; $script:failed++ }
}

# Run alone, as release.ps1 defines it
$ast = [Management.Automation.Language.Parser]::ParseFile((Resolve-Path $release).Path, [ref]$null, [ref]$null)
$def = $ast.Find({ param($n) $n -is [Management.Automation.Language.FunctionDefinitionAst] -and $n.Name -eq 'Run' }, $false)
. ([scriptblock]::Create($def.Extent.Text))
$out = try { "$(Run cmd /c echo -w x -e y -c z 6>$null)".Trim() } catch { "threw: $_" }
Check "Run passes -w -e -c on ($out)" ($out -eq '-w x -e y -c z')
Check 'Run throws on an exit code' $(try { Run cmd /c exit 3 6>$null; $false } catch { $true })

# A copy of release.ps1 in a made-up repository
$global:root = Join-Path ([IO.Path]::GetTempPath()) "vicehook-releasetest-$PID"
if (Test-Path $root) { Remove-Item $root -Recurse -Force }
$draft = "$root\build\release-v9.9.9"
New-Item -ItemType Directory "$root\tools", "$root\src", "$root\docs\release-notes", $draft | Out-Null
Copy-Item $release "$root\tools\release.ps1"
Set-Content "$root\src\core.cpp" 'constexpr uint32_t kHookVersion = 0x090909;  // 9.9.9'
Set-Content "$root\docs\release-notes\9.9.9.md" 'notes'
# A zip with bin's two files, as the release workflow makes it: -Finish reads ViceHook.dll's SHA-256 in it
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
$zipped = [IO.Compression.ZipFile]::Open("$draft\ViceHook-9.9.9-windows-x64.zip", 'Create')
foreach ($f in 'ViceHook.dll', 'ViceMenu.asi') {
    $w = [IO.StreamWriter]::new($zipped.CreateEntry("bin/$f").Open()); $w.Write("the tested $f"); $w.Dispose()
}
foreach ($f in 'install.ps1', 'vh.ps1', 'templates/lua/tools/package.ps1') {
    $w = [IO.StreamWriter]::new($zipped.CreateEntry($f).Open()); $w.Write("the tested $f"); $w.Dispose()
}
$zipped.Dispose()
$dllHash = (Get-FileHash -InputStream ([IO.MemoryStream]::new([Text.Encoding]::UTF8.GetBytes('the tested ViceHook.dll'))) -Algorithm SHA256).Hash.ToLower()
# Release pass records (layers' releasepass.ps1 writes them): a clean one, and ones -Finish must refuse
function Pass([string]$name, [string[]]$drop, [hashtable]$swap) {
    $lines = @('release pass: ViceHook 9.9.9', "ViceHook.dll sha256: $dllHash", 'bin: x')
    foreach ($s in 'nomenu', 'kerosene', 'menu', 'parts', 'pause', 'vodka') {
        $lines += "setup ${s}: clean; runs 2, finished with 0 FAIL 2, failed 0, flaky 0, crash files 0"
        $lines += '  load at the start: CPU 34%, commit free 51.2 GB', '  reached the end: 2 of 2'
        if ($s -eq 'parts') { $lines += '  parts run: shop, ammo', '  parts left out: none' }
    }
    $lines += 'crash files: 0', 'result: CLEAN', 'finished: now'
    $lines = $lines | Where-Object { $l = $_; -not ($drop | Where-Object { $l -like "$_*" }) } | ForEach-Object { if ($swap -and $swap[$_]) { $swap[$_] } else { $_ } }
    Set-Content "$global:root\pass-$name.txt" $lines
    "$global:root\pass-$name.txt"
}
# The parts line's rule, run alone
$def = $ast.Find({ param($n) $n -is [Management.Automation.Language.FunctionDefinitionAst] -and $n.Name -eq 'Get-PartsFault' }, $false)
. ([scriptblock]::Create($def.Extent.Text))
$short = '  parts run: shop', '  parts left out: ammo, wheel'
Check 'parts left out: taken for 0.28.2' (-not (Get-PartsFault $short '0.28.2'))
Check 'parts left out: refused for 0.29.0 and 0.100.0' ((Get-PartsFault $short '0.29.0') -and (Get-PartsFault $short '0.100.0'))
Check 'every part ran: taken for 0.29.2' (-not (Get-PartsFault @('  parts run: shop, ammo', '  parts left out: none') '0.29.2'))
Check 'no parts lines: refused for 0.28.2 too' ([bool](Get-PartsFault @('setup parts: clean; runs 2,') '0.28.2'))
Set-Content "$draft\ViceHook-9.9.9-windows-x64.zip.sha256" 'its hash'

# Each call is logged. The first pattern that matches the command line gives the answer; a script block runs with
# the call's arguments. With no match the answer is nothing and the exit code 0.
$global:said = [Collections.Generic.List[string]]::new()
function global:Fake {
    $line = "$args"
    $global:said.Add($line)
    $global:LASTEXITCODE = 0
    for ($i = 0; $i -lt $global:answers.Count; $i += 2) {
        if ($line -match $global:answers[$i]) {
            $a = $global:answers[$i + 1]
            if ($a -is [scriptblock]) { return & $a @args } else { return $a }
        }
    }
}
function global:git { Fake git @args }
function global:gh { Fake gh @args }
function global:python { Fake python @args }
function global:Start-Sleep { }
# The made-up zip's files are text: this says who signed them. A file's name in $unsigned makes that one unsigned, and
# the template's script never is signed.
$global:unsigned = ''
function global:Get-AuthenticodeSignature([string]$file) {
    $ok = (Split-Path $file -Leaf) -notin $global:unsigned, 'package.ps1'
    [pscustomobject]@{ Status = $(if ($ok) { 'Valid' } else { 'NotSigned' }); SignerCertificate = [pscustomobject]@{ Subject = 'CN=Ethan Aldrich, C=US' } }
}
if ((Get-Command git).CommandType -ne 'Function' -or (Get-Command gh).CommandType -ne 'Function') { throw 'the stand-ins are not in place' }

function Test-Release([string]$name, [hashtable]$mode, [object[]]$answers, [string]$want) {
    $global:said.Clear()
    $global:answers = $answers
    Push-Location
    try { & "$root\tools\release.ps1" 9.9.9 @mode *> $null; $err = 'no error' } catch { $err = "$_" } finally { Pop-Location }
    Check "${name}: $($err.Split("`n")[0])" ($err -match $want)
}

$head = 'a' * 40
$other = 'b' * 40
# Two releases before, the older one's page without the hashes, and the installer that knows both
$page = "- bin/ViceHook.dll: ``$('d' * 64)```n- bin/ViceMenu.asi: ``$('e' * 64)``"
$releases = ConvertTo-Json -Compress @(@{ tag_name = 'v9.9.10'; draft = $true; body = '' }, @{ tag_name = 'v9.9.8'; draft = $false; body = $page }, @{ tag_name = 'v0.1.0'; draft = $false; body = $null })
$table = "    '$('1' * 64)' = 'ViceHook.dll 0.1.0'", "    '$('2' * 64)' = 'ViceMenu.asi 0.1.0'", "    '$('d' * 64)' = 'ViceHook.dll 9.9.8'", "    '$('e' * 64)' = 'ViceMenu.asi 9.9.8'"
# The tools it puts in, as new as GitHub's
$pins = "`$vicerpfPin = @{ Version = '0.14.0'; Sha256 = '$('3' * 64)' }", "`$loaderPin = @{ Version = '0.2.7'; Sha256 = '$('4' * 64)' }"
$publish = @(
    '^gh api repos/0x000NULL/vicehook/releases\?per_page=100$', $releases
    '^git show (a{40}|c{40}):installer/install\.ps1$', ($table + $pins)
    '^gh api repos/0x000NULL/vicerpf/releases/latest --jq \.tag_name$', 'v0.14.0'
    '^gh api repos/0x000NULL/vicerpf-modloader/releases/latest --jq \.tag_name$', 'v0.2.7'
    '^git rev-parse --abbrev-ref HEAD$', 'main'
    '^git rev-parse (HEAD|origin/main)$', $head
    '^gh run list --workflow build\.yml --commit a{40} --limit 10 --json status,conclusion$', '[{"conclusion":"success","status":"completed"}]'
    '^gh run list --workflow release\.yml -e push -c a{40} --json databaseId,headBranch,createdAt$', { "[{`"databaseId`":7,`"headBranch`":`"v9.9.9`",`"createdAt`":`"$([datetime]::UtcNow.ToString('o'))`"}]" }
    '^gh run watch 7 ', { $global:LASTEXITCODE = 1 }
)
$tagged = '^git (tag -a|push)'
function Stops([string]$name, [object[]]$answers, [string]$want) {
    Test-Release "-Publish, $name" @{ Publish = $true } ($answers + $publish) $want
    Check "-Publish, ${name}: no tag made or pushed" (-not ($global:said -match $tagged))
}

Test-Release '-Publish' @{ Publish = $true } $publish 'the release workflow failed'
Check '-Publish: tags HEAD and pushes the tag alone' (
    ($global:said -match '^git tag -a v9\.9\.9 ') -and ($global:said -contains 'git push origin refs/tags/v9.9.9') -and
    -not ($global:said -contains 'git push origin HEAD'))
Stops 'on a branch' @('^git rev-parse --abbrev-ref HEAD$', 'fix/x') 'check out main'
Stops 'behind origin/main' @('^git rev-parse origin/main$', $other) 'HEAD is not origin/main'
Stops 'a changelog entry left in changes/' @('^git ls-tree --name-only HEAD changes/$', 'changes/B1-one.md') 'run python tools/changes\.py build 9\.9\.9'
Stops 'newer work on main that says Since next' @('^python tools/doccheck\.py release 9\.9\.9$', { $global:LASTEXITCODE = 1 }) 'python failed'
Stops 'no CI run' @('^gh run list --workflow build\.yml', '[]') 'build\.yml has no run'
Stops 'CI running' @('^gh run list --workflow build\.yml', '[{"conclusion":"","status":"in_progress"}]') 'still running'
Stops 'CI failed' @('^gh run list --workflow build\.yml', '[{"conclusion":"failure","status":"completed"}]') 'ended in failure'
$ended = '{"conclusion":"cancelled","status":"completed"}'
Stops 'CI failed, with a cancelled run after it' @('^gh run list --workflow build\.yml', "[$ended,{`"conclusion`":`"failure`",`"status`":`"completed`"}]") 'ended in failure'
Stops 'only a cancelled CI run' @('^gh run list --workflow build\.yml', "[$ended]") 'build\.yml has no run'
Test-Release '-Publish, a cancelled CI run after the one that passed' @{ Publish = $true } (@(
    '^gh run list --workflow build\.yml', "[$ended,{`"conclusion`":`"success`",`"status`":`"completed`"}]") + $publish) 'the release workflow failed'
Stops 'tag on origin elsewhere' @('^git ls-remote', "$other`trefs/tags/v9.9.9") 'origin has v9\.9\.9 on b{40}'
Stops 'local tag elsewhere' @('^git tag -l', 'v9.9.9', '^git rev-parse refs/tags/v9\.9\.9\^\{commit\}$', $other) 'the tag v9\.9\.9 here is on b{40}'
$installer = '^git show a{40}:installer/install\.ps1$'
Stops 'an installer without the release before' @($installer, $table[0..1]) "of a{40} lacks v9\.9\.8's ViceHook\.dll"
Stops 'an installer without its ViceMenu.asi' @($installer, $table[0..2]) "of a{40} lacks v9\.9\.8's ViceMenu\.asi"
Stops 'an installer with another hash for it' @($installer, ($table -replace 'd{64}', ('f' * 64))) "lacks v9\.9\.8's ViceHook\.dll \('d{64}'"
Stops 'an installer without an old release' @($installer, $table[2..3]) "lacks v0\.1\.0's ViceHook\.dll"
Stops 'no list of releases' @('^gh api repos/0x000NULL/vicehook/releases\?', '[]') 'GitHub gave no releases'
Stops 'an installer without a pin' @($installer, ($table + $pins[0])) 'of a{40} has no \$loaderPin line'
Stops 'an older vicerpf in the installer' @('^gh api repos/0x000NULL/vicerpf/releases/latest', 'v0.14.1') 'of a{40} pins vicerpf 0\.14\.0, but v0\.14\.1 is out'
Stops 'an older mod loader in the installer' @('^gh api repos/0x000NULL/vicerpf-modloader/releases/latest', 'v0.10.0') 'pins vicerpf-modloader 0\.2\.7, but v0\.10\.0 is out'
Test-Release '-Publish, no answer about the newest tools' @{ Publish = $true } (@(
    '^gh api repos/0x000NULL/vicerpf(-modloader)?/releases/latest', { $global:LASTEXITCODE = 1 }) + $publish) 'the release workflow failed'
# The plain run reads the installer from the folder. On a PC an old pin stops it before the build. In release.yml the tag is out
# already, so it only warns and goes on to the build, which the stand-in for cmake stops.
$plain = @(
    '^gh api repos/0x000NULL/vicehook/releases\?', $releases
    '^gh api repos/0x000NULL/vicerpf(-modloader)?/releases/latest', 'v99.0.0'
    '^cmake ', { $global:LASTEXITCODE = 1 }
)
New-Item -ItemType Directory -Force "$root\installer" | Out-Null
Set-Content "$root\installer\install.ps1" ($table + $pins)
function global:cmake { Fake cmake @args }
$actions = $env:GITHUB_ACTIONS
try {
    $env:GITHUB_ACTIONS = $null
    Test-Release 'a build on a PC, an older vicerpf in the installer' @{} $plain 'pins vicerpf [\d.]+, but v99\.0\.0 is out'
    Check 'a build on a PC, an older vicerpf in the installer: nothing built' (-not ($global:said -match '^cmake'))
    $env:GITHUB_ACTIONS = 'true'
    Test-Release 'a build in release.yml, an older vicerpf in the installer' @{} $plain 'cmake failed'
    Test-Release '-Publish in a workflow, an older vicerpf in the installer' @{ Publish = $true } (@('^gh api repos/0x000NULL/vicerpf/releases/latest', 'v0.14.1') + $publish) 'but v0\.14\.1 is out'
} finally {
    $env:GITHUB_ACTIONS = $actions
    Remove-Item function:global:cmake
}
# -Commit: a fix release of an older line, tagged on a commit of main that isn't HEAD
$fix = 'c' * 40
$older = @("^git show c{40}:src/core\.cpp$", 'constexpr uint32_t kHookVersion = 0x090909;'
    '^gh run list --workflow build\.yml --commit c{40} ', '[{"conclusion":"success","status":"completed"}]'
    '^gh run list --workflow release\.yml -e push -c c{40} ', { "[{`"databaseId`":7,`"headBranch`":`"v9.9.9`",`"createdAt`":`"$([datetime]::UtcNow.ToString('o'))`"}]" })
Test-Release '-Publish -Commit' @{ Publish = $true; Commit = $fix } ($older + $publish) 'the release workflow failed'
Check '-Publish -Commit: newer work on main may say Since next' (-not ($global:said -match '^python tools/doccheck'))
Check '-Publish -Commit: tags that commit' ([bool]($global:said -match "^git tag -a v9\.9\.9 .* $fix$"))
function StopsFix([string]$name, [object[]]$answers, [string]$want, [string]$commit = $fix) {
    Test-Release "-Publish -Commit, $name" @{ Publish = $true; Commit = $commit } ($answers + $older + $publish) $want
    Check "-Publish -Commit, ${name}: no tag made or pushed" (-not ($global:said -match $tagged))
}
StopsFix 'not on main' @('^git merge-base --is-ancestor', { $global:LASTEXITCODE = 1 }) 'is not a commit of origin/main'
StopsFix 'a short SHA' @() 'needs the full SHA' 'ccccccc'
StopsFix 'another version' @('^git show c{40}', 'constexpr uint32_t kHookVersion = 0x090908;') 'kHookVersion is not 0x090909'
StopsFix 'no notes' @('^git cat-file -e', { $global:LASTEXITCODE = 1 }) 'write docs/release-notes/9\.9\.9\.md first'
StopsFix 'an installer without the release before' @('^git show c{40}:installer/install\.ps1$', $table[0..1]) "of c{40} lacks v9\.9\.8's ViceHook\.dll"
StopsFix 'no CI run' @('^gh run list --workflow build\.yml', '[]') 'build\.yml has no run'
StopsFix 'CI failed' @('^gh run list --workflow build\.yml', '[{"conclusion":"failure","status":"completed"}]') 'ended in failure'
# An earlier -Publish pushed the tag and stopped: the run it started is the one to wait for, however old
$old = { "[{`"databaseId`":7,`"headBranch`":`"v9.9.9`",`"createdAt`":`"$([datetime]::UtcNow.AddHours(-1).ToString('o'))`"}]" }
Test-Release '-Publish again' @{ Publish = $true } (@(
    '^git ls-remote', @("x`trefs/tags/v9.9.9", "$head`trefs/tags/v9.9.9^{}"), '^git tag -l', 'v9.9.9'
    '^git rev-parse refs/tags/', $head, '^gh run list --workflow release', $old) + $publish) 'the release workflow failed'
Check '-Publish again: no new tag' (-not ($global:said -match '^git tag -a'))

$finish = @(
    '^git rev-parse --abbrev-ref HEAD$', 'main'
    '^gh release view v9\.9\.9 --json databaseId -q \.databaseId$', '42'
    '^gh release list --exclude-drafts', 'v9.9.8'
    '^gh api repos/0x000NULL/vicehook/releases/tags/v9\.9\.8$', '{"body":null}'
    '^gh release edit v9\.9\.8 --notes-file', { throw 'stopped at the release before' }
)
$noDigest = '^gh api repos/0x000NULL/vicehook/releases/42/assets$', (@(Get-ChildItem $draft | ForEach-Object { @{ name = $_.Name } }) | ConvertTo-Json -Compress)
$download = '^gh release download v9\.9\.9 -D ', { New-Item -ItemType Directory $args[-1] | Out-Null; Copy-Item "$global:root\build\release-v9.9.9\*" $args[-1] }
$check = Join-Path ([IO.Path]::GetTempPath()) 'vicehook-draft-v9.9.9'

$good = Pass 'good'
Test-Release '-Finish, no pass file' @{ Finish = $true } $finish 'needs -Pass'
Test-Release '-Finish, a pass of other files' @{ Finish = $true; Pass = (Pass 'other' -swap @{ "ViceHook.dll sha256: $dllHash" = "ViceHook.dll sha256: $('0' * 64)" }) } $finish "lacks 'ViceHook\.dll sha256"
Test-Release '-Finish, parts left out' @{ Finish = $true; Pass = (Pass 'short' -swap @{ '  parts left out: none' = '  parts left out: ammo' }) } $finish 'left parts out \(ammo\)'
Test-Release '-Finish, no parts boots' @{ Finish = $true; Pass = (Pass 'noparts' -drop 'setup parts') } $finish "no clean 'parts' setup"
Test-Release '-Finish -Commit, the tag elsewhere' @{ Finish = $true; Pass = $good; Commit = $fix } (@('^git rev-parse refs/tags/v9\.9\.9\^\{commit\}$', $other) + $older + $finish) 'the tag v9\.9\.9 is not on c{40}'
foreach ($f in 'ViceHook.dll', 'install.ps1', 'vh.ps1') {
    $global:unsigned = $f
    Test-Release "-Finish, an unsigned $f in the draft" @{ Finish = $true; Pass = $good } $finish "not signed in the draft.s zips: $([regex]::Escape($f)) \(NotSigned\)$"
}
$global:unsigned = ''
# -KnownIssues: failed checks that go out named in the draft's text
$menuBad = 'setup menu: NOT CLEAN; runs 2, finished with 0 FAIL 1, failed 0, flaky 1, crash files 0'
$menuWas = 'setup menu: clean; runs 2, finished with 0 FAIL 2, failed 0, flaky 0, crash files 0'
$one = 'waypoint teleport found the ground'
function Known([string]$name, [string[]]$drop, [hashtable]$swap = @{}) {
    $all = @{ $menuWas = @($menuBad, "  failed check (1 of 2 runs): $one"); 'result: CLEAN' = 'result: NOT CLEAN' }
    foreach ($k in $swap.Keys) { $all[$k] = $swap[$k] }
    Pass $name -drop $drop -swap $all
}
$body = @('^gh release view v9\.9\.9 --json body -q \.body$', @('## Fixed', '- the menu', '', '## Known issues', "- a teleport ($one)"))
function Tries([string]$name, [string]$pass, [string]$want, [string[]]$known = @($one), [object[]]$with = $body) {
    Test-Release "-Finish -KnownIssues, $name" @{ Finish = $true; Pass = $pass; KnownIssues = $known -join '|' } ($with + $digests + $finish) $want
    if ($want -notmatch 'stopped at the release before') { Check "-Finish -KnownIssues, ${name}: nothing published" (-not ($global:said -match '--draft=false')) }
}
$digests = '^gh api repos/0x000NULL/vicehook/releases/42/assets$', (@(Get-ChildItem $draft | ForEach-Object { @{ name = $_.Name; digest = "sha256:$((Get-FileHash $_.FullName -Algorithm SHA256).Hash.ToLower())" } }) | ConvertTo-Json -Compress)
Tries 'named in both places' (Known 'k-ok') 'stopped at the release before'
Tries 'a check not on the list' (Known 'k-two' -swap @{ $menuWas = @(($menuBad -replace 'flaky 1', 'flaky 2'), "  failed check (1 of 2 runs): $one", '  failed check (2 of 2 runs): heal') }) 'not in -KnownIssues: heal'
Tries 'a listed check that did not fail' (Known 'k-extra') "no failed check named 'heal'" @($one, 'heal')
Tries 'not in the draft text' (Known 'k-notes') 'no .Known issues. section' @($one) @('^gh release view v9\.9\.9 --json body', "No issues. $one")
Tries 'a crash file' (Known 'k-crash' -swap @{ 'crash files: 0' = 'crash files: 1' }) "lacks 'crash files: 0'"
Tries 'a crash file only listed' (Known 'k-crash2' -swap @{ $menuWas = @($menuBad, "  failed check (1 of 2 runs): $one", '  crash file: X') }) 'has a crash file'
$short = Get-Content (Known 'k-end')
$at = [array]::IndexOf($short, $menuBad)
for ($i = $at + 1; $short[$i] -ne '  reached the end: 2 of 2'; $i++) { }
$short[$i] = '  reached the end: 1 of 2'
Set-Content "$global:root\pass-k-end.txt" $short
Tries 'a run that did not reach its end' "$global:root\pass-k-end.txt" 'did not reach its end'
Tries 'one run only' (Known 'k-runs' -swap @{ $menuWas = @(($menuBad -replace 'runs 2', 'runs 1'), "  failed check (1 of 2 runs): $one") }) 'without 2 whole runs'
Tries 'a missing setup' (Known 'k-setup' -drop 'setup kerosene') "has no 'kerosene' setup"
Tries 'a check that failed in both runs, named' (Known 'k-both' -swap @{ $menuWas = @(($menuBad -replace 'failed 0, flaky 1', 'failed 1, flaky 0'), "  failed check (2 of 2 runs): $one") }) 'stopped at the release before'
Tries 'a flaky check not on the list' (Known 'k-flaky' -swap @{ $menuWas = @(($menuBad -replace 'flaky 1', 'flaky 2'), "  failed check (1 of 2 runs): $one", '  failed check (1 of 2 runs): heal') }) 'not in -KnownIssues: heal'
Tries 'only a longer name in the draft text' (Known 'k-word') 'section does not name' @($one) @('^gh release view v9\.9\.9 --json body', @('## Known issues', "- ${one}s"))
$bar = '^gh release view v9\.9\.9 --json body', @('## Fixed', '- Fixed the health bar in the menu.', '', '## Known issues', '- a teleport', '## Thanks', '- health')
$health = Known 'k-health' -swap @{ $menuWas = @($menuBad, '  failed check (1 of 2 runs): health') }
Tries 'a name only in other sections' $health "section does not name 'health'" @('health') $bar
Tries 'a name in the section' $health 'stopped at the release before' @('health') @($bar[0], @('Intro', '### Known Issues:', '- The health part sometimes fails.'))
Tries 'names with spaces and empty ones' $health 'stopped at the release before' @(' health ', '', ' ') @($bar[0], @('## Known issues', '- health'))
Tries 'no name' $health 'needs the name of a failed check' @(' ', '') $bar
Tries 'a crash, with no crash file' (Known 'k-crash3' -swap @{ $menuWas = @($menuBad, '  failed check (1 of 2 runs): crash: no ViceHook-crash.txt was written') }) 'has a crash' @('crash: no ViceHook-crash.txt was written')
# The parts setup: only the older parts can be known issues
$partsWas = 'setup parts: clean; runs 2, finished with 0 FAIL 2, failed 0, flaky 0, crash files 0'
$partsBad = 'setup parts: NOT CLEAN; runs 2, finished with 0 FAIL 1, failed 0, flaky 1, crash files 0'
function KnownPart([string]$name, [string]$check) { Known $name -swap @{ $menuWas = $menuWas; $partsWas = @($partsBad, "  failed check (1 of 2 runs): $check") } }
$partBody = @('^gh release view v9\.9\.9 --json body', @('## Known issues', '- part shop, part ammo, part brandnew, part live'))
Tries 'an older part' (KnownPart 'k-shop' 'part shop') 'stopped at the release before' @('part shop') $partBody
Tries 'a headline part' (KnownPart 'k-ammo' 'part ammo') 'never a known issue: part ammo' @('part ammo') $partBody
Tries 'an unknown part' (KnownPart 'k-new' 'part brandnew') 'never a known issue: part brandnew' @('part brandnew') $partBody
Tries 'live.ps1 failed or a real home changed' (KnownPart 'k-live' 'part live') 'never a known issue: part live' @('part live') $partBody
$vodkaWas = $menuWas -replace 'menu', 'vodka'
Tries 'a real home changed in the VODKA warm-up' (Known 'k-warm' -swap @{ $menuWas = $menuWas; $vodkaWas = @(($menuBad -replace 'menu', 'vodka'), '  failed check (1 of 2 runs): part live') }) 'never a known issue: part live' @('part live') $partBody

# The rule run alone, on a record with the lines the pass scripts write
foreach ($def in $ast.FindAll({ param($n) ($n -is [Management.Automation.Language.FunctionDefinitionAst] -and $n.Name -eq 'Get-KnownFault') -or
        ($n -is [Management.Automation.Language.AssignmentStatementAst] -and "$($n.Left)" -eq '$olderParts') }, $false)) { . ([scriptblock]::Create($def.Extent.Text)) }
function Record([string]$partsLine, [string[]]$failed, [string]$end = '2 of 2') {
    foreach ($s in 'nomenu', 'kerosene', 'menu', 'parts', 'pause', 'vodka') {
        if ($s -eq 'vodka') { 'setup vodka warm-up (not counted): frames; x' }
        "part second: pass-9.9.9-second.txt; bin x; finished now"
        if ($s -eq 'parts') { $partsLine } else { "setup ${s}: clean; runs 2, finished with 0 FAIL 2, failed 0, flaky 0, crash files 0" }
        '  run: x-run1; pc second; ViceHook.dll x', '  run: x-run2; pc second; ViceHook.dll x'
        if ($s -eq 'parts') { '  parts run: shop, ammo', '  parts left out: none', "  reached the end: $end"; $failed } else { '  reached the end: 2 of 2' }
    }
    'crash files: 0'
}
$older = 'shop', 'shopkeep', 'shopreload', 'worn', 'body', 'massreload', 'pipe', 'helpers'
$headline = 'iteminfo', 'iteminfolua', 'iteminfoafter', 'awardadd', 'awardafter', 'awardgrant', 'awardgrantafter', 'wornkey', 'ammo', 'camview',
    'physique', 'wheel', 'wheelkeep', 'wheelreload', 'lookups', 'live', 'brandnew', 'Shop', 'shop ammo'
$bothBad = $partsBad -replace 'failed 0, flaky 1', 'failed 1, flaky 0'
foreach ($part in $older) {
    $rec = Record $bothBad @("  part ${part}: failed in 2 of 2 runs", "  failed check (2 of 2 runs): part $part")
    Check "part ${part}: taken when named" (-not (Get-KnownFault $rec @("part $part") "## Known issues`n- part $part" @()))
    Check "part ${part}: refused when not named" ((Get-KnownFault $rec @('heal') "## Known issues`n- heal" @()) -match "not in -KnownIssues: part $part$")
}
foreach ($part in $headline) {
    $rec = Record $partsBad @("  part ${part}: failed in 1 of 2 runs", "  failed check (1 of 2 runs): part $part")
    Check "part ${part}: refused when named" ((Get-KnownFault $rec @("part $part") "## Known issues`n- part $part" @()) -match "never a known issue: part $part$")
}
$rec = Record ($partsBad -replace 'flaky 1', 'flaky 2') @('  failed check (1 of 2 runs): part shop', '  failed check (1 of 2 runs): part ammo')
Check 'a headline part beside an older one: refused' ((Get-KnownFault $rec @('part shop', 'part ammo') "## Known issues`n- part shop, part ammo" @()) -match 'part ammo$')
Check 'a failure in the parts setup that is no part: refused' ((Get-KnownFault (Record $partsBad @('  failed check (1 of 2 runs): shop')) @('shop') "## Known issues`n- shop" @()) -match 'never a known issue: shop$')
Check 'a longer part name in the text: refused' ((Get-KnownFault (Record $partsBad @('  failed check (1 of 2 runs): part shop')) @('part shop') "## Known issues`n- part shopkeep" @()) -match 'section does not name')
Check 'a named part in a run that did not end: refused' ((Get-KnownFault (Record $partsBad @('  failed check (1 of 2 runs): part shop') '1 of 2') @('part shop') "## Known issues`n- part shop" @()) -match 'did not reach its end')
Check 'NOT CLEAN with nothing named: refused' ((Get-KnownFault (Record ($partsBad -replace 'flaky 1', 'flaky 0') @()) @('part shop') "## Known issues`n- part shop" @()) -match 'does not match its 0 failed checks')
Check 'clean with a failed check: refused' ((Get-KnownFault (Record ($partsBad -replace 'NOT CLEAN', 'clean') @('  failed check (1 of 2 runs): part shop')) @('part shop') "## Known issues`n- part shop" @()) -match 'does not match its 1 failed checks')
Check 'counts that could not be read: refused' ((Get-KnownFault (Record ($partsBad -replace 'flaky 1', 'flaky -1') @()) @('part shop') "## Known issues`n- part shop" @()) -match 'without 2 whole runs')
Check 'nothing failed: refused' ((Get-KnownFault (Record $partsWas @()) @('part shop') "## Known issues`n- part shop" @()) -match 'has no failed check')
Tries 'a changed save folder' (Known 'k-home' -swap @{ $menuWas = @($menuBad, '  failed check (1 of 2 runs): homeguard: no file in a real home changed') }) 'changed real save folder' @('homeguard: no file in a real home changed')
Tries 'a count that does not match' (Known 'k-count' -swap @{ $menuWas = $menuBad }) 'counts 1 failed checks'
Tries 'a clean pass' $good "lacks 'result: NOT CLEAN'"
$global:unsigned = 'ViceHook.dll'
Tries 'an unsigned DLL' (Known 'k-sign') 'not signed in the draft'
$global:unsigned = ''

# The two scripts' rule run alone: a fix release of a line before 0.40.0 has them unsigned, and a zip has to have both
$def = $ast.Find({ param($n) $n -is [Management.Automation.Language.FunctionDefinitionAst] -and $n.Name -eq 'Get-Unsigned' }, $false)
. ([scriptblock]::Create($def.Extent.Text))
$global:unsigned = 'vh.ps1'
foreach ($v in '0.39.1', '0.40.0') {
    $folder = "$root\scripts-$v"
    New-Item -ItemType Directory $folder | Out-Null
    Copy-Item "$draft\ViceHook-9.9.9-windows-x64.zip" "$folder\ViceHook-$v-windows-x64.zip"
}
Check 'an unsigned vh.ps1: taken in 0.39.1' (-not (Get-Unsigned "$root\scripts-0.39.1" '0.39.1'))
Check 'an unsigned vh.ps1: refused in 0.40.0' ("$(Get-Unsigned "$root\scripts-0.40.0" '0.40.0')" -eq 'vh.ps1 (NotSigned)')
$global:unsigned = ''
Check 'both scripts signed: taken in 0.40.0' (-not (Get-Unsigned "$root\scripts-0.40.0" '0.40.0'))
$zipped = [IO.Compression.ZipFile]::Open("$root\scripts-0.40.0\ViceHook-0.40.0-windows-x64.zip", 'Update')
$zipped.GetEntry('vh.ps1').Delete(); $zipped.Dispose()
Check 'no vh.ps1 in the zip: refused' ("$(Get-Unsigned "$root\scripts-0.40.0" '0.40.0')" -eq 'vh.ps1 (missing)')

# A signed script goes over the staged one only when it is the same bytes and then a signature
$def = $ast.Find({ param($n) $n -is [Management.Automation.Language.FunctionDefinitionAst] -and $n.Name -eq 'Copy-SignedScript' }, $false)
. ([scriptblock]::Create($def.Extent.Text))
$block = "`r`n# SIG # Begin signature block`r`n# MIIG`r`n# SIG # End signature block`r`n"
function Signed([string]$staged, [string]$signed) {
    [IO.File]::WriteAllText("$root\staged.ps1", $staged); [IO.File]::WriteAllText("$root\signed.ps1", $signed)
    try { Copy-SignedScript "$root\signed.ps1" "$root\staged.ps1" } catch { return $false }
    [IO.File]::ReadAllText("$root\staged.ps1") -ceq $signed
}
Check 'a signed script: packed as it is, LF' (Signed "a`nexit 0`n" "a`nexit 0`n$block")
Check 'a signed script: packed as it is, CRLF' (Signed "a`r`nexit 0`r`n" "a`r`nexit 0`r`n$block")
Check 'a signed script with other line ends: refused' (-not (Signed "a`nexit 0`n" "a`r`nexit 0`r`n$block"))
Check 'a signed script with another hash in it: refused' (-not (Signed "'11' = 'x'`n" "'12' = 'x'`n$block"))
Check 'a script with no signature: refused' (-not (Signed "a`n" "a`n"))
# The names as a caller of the script gives them, through a real pwsh -File. The file it starts has release.ps1's own
# parameters and its own line that splits the names, and only prints them.
$split = $ast.Find({ param($n) $n -is [Management.Automation.Language.AssignmentStatementAst] -and "$($n.Left)" -eq '$known' }, $true)
Set-Content "$root\names.ps1" $ast.ParamBlock.Extent.Text, $split.Extent.Text, '"names: $($known -join "; ")"', '"waived: [$PassWaived] pass: [$Pass]"'
$got = @(& (Get-Process -Id $PID).Path -NoProfile -File "$root\names.ps1" 9.9.9 -Finish -Pass p.txt -KnownIssues "$one | part shop|")
Check "two names through pwsh -File ($($got -join ' / '))" (($got -join "`n") -ceq "names: $one; part shop`nwaived: [] pass: [p.txt]")
# Whose templates go to the template repos
$def = $ast.Find({ param($n) $n -is [Management.Automation.Language.FunctionDefinitionAst] -and $n.Name -eq 'Test-NewestRelease' }, $false)
. ([scriptblock]::Create($def.Extent.Text))
Check 'templates: the newest version pushes them' (Test-NewestRelease '0.10.0' @('v0.10.0', 'v0.9.0', 'v0.2.11'))
Check 'templates: 0.9.1 after 0.10.0 does not' (-not (Test-NewestRelease '0.9.1' @('v0.9.1', 'v0.10.0', 'v0.9.0')))
Check 'templates: 0.28.2 after 0.29.2 does not' (-not (Test-NewestRelease '0.28.2' @('v0.28.1', 'v0.29.2')))
Check 'templates: the first release, and other tags, do not stop it' ((Test-NewestRelease '0.1.0' @()) -and (Test-NewestRelease '0.1.0' @('dryrun-v0.6.0', 'nightly', '')))
$pushes = @($ast.FindAll({ param($n) $n -is [Management.Automation.Language.CommandAst] -and $n.GetCommandName() -eq 'Publish-Template' }, $true))
Check 'templates: all three pushes are behind that rule' ($pushes.Count -eq 3 -and -not ($pushes | Where-Object { "$($_.Parent.Parent.Parent.Clauses[0].Item1)" -cne 'Test-NewestRelease $Version $out' }))
Check 'the templates come from the tag' ((Get-Content $release -Raw) -match 'git archive -o "\$tmp\.tar" "refs/tags/v\$\{Version\}:\$dir"')
Test-Release '-Finish, a pass not clean' @{ Finish = $true; Pass = (Pass 'notclean' -swap @{ 'result: CLEAN' = 'result: NOT CLEAN' }) } $finish "lacks 'result: CLEAN'"
Test-Release '-Finish, a crash file in the pass' @{ Finish = $true; Pass = (Pass 'crash' -swap @{ 'crash files: 0' = 'crash files: 1' }) } $finish "lacks 'crash files: 0'"
Test-Release '-Finish, no pause boots' @{ Finish = $true; Pass = (Pass 'nopause' -drop 'setup pause') } $finish "no clean 'pause' setup"
Test-Release '-Finish, no VODKA boots' @{ Finish = $true; Pass = (Pass 'novodka' -drop 'setup vodka') } $finish "no clean 'vodka' setup"
Check '-Finish refused before any gh call' (-not ($global:said -match '^gh '))
Test-Release '-Finish, no digest' @{ Finish = $true; Pass = $good } ($noDigest + $download + $finish) 'stopped at the release before'
Check '-Finish, no digest: downloaded to a temp folder, then removed it' (($global:said -match '^gh release download') -and -not (Test-Path $check))
$changed = '^gh release download v9\.9\.9 -D ', { New-Item -ItemType Directory $args[-1] | Out-Null; Copy-Item "$global:root\build\release-v9.9.9\*" $args[-1]; Set-Content "$($args[-1])\ViceHook-9.9.9-windows-x64.zip" 'other bytes' }
Test-Release '-Finish, no digest, other bytes' @{ Finish = $true ; Pass = $good } ($noDigest + $changed + $finish) "the draft's ViceHook-9\.9\.9-windows-x64\.zip is not the one"
$digests = '^gh api repos/0x000NULL/vicehook/releases/42/assets$', (@(Get-ChildItem $draft | ForEach-Object { @{ name = $_.Name; digest = "sha256:$((Get-FileHash $_.FullName -Algorithm SHA256).Hash.ToLower())" } }) | ConvertTo-Json -Compress)
Test-Release '-Finish, with digests, an empty page before' @{ Finish = $true ; Pass = $good } ($digests + $finish) 'stopped at the release before'
Check '-Finish, with digests: no download' (-not ($global:said -match '^gh release download'))
# -PassWaived: a vodka setup the record says was not run goes only with a reason; a setup that ran and failed never does
$vodkaLine = 'setup vodka: clean; runs 2, finished with 0 FAIL 2, failed 0, flaky 0, crash files 0'
$noVodka = Pass 'vodkanotrun' -swap @{ $vodkaLine = 'setup vodka: not run; Remote Desktop session'; 'result: CLEAN' = 'result: CLEAN, NOT RUN: vodka' }
Test-Release '-Finish, vodka not run, no -PassWaived' @{ Finish = $true; Pass = $noVodka } ($digests + $finish) 'needs -PassWaived'
Test-Release '-Finish, vodka not run, -PassWaived' @{ Finish = $true; Pass = $noVodka; PassWaived = 'Remote Desktop session' } ($digests + $finish) 'stopped at the release before'
$vodkaFailed = Pass 'vodkafailed' -swap @{ $vodkaLine = 'setup vodka: NOT CLEAN; runs 2, finished with 0 FAIL 0, failed 2, flaky 0, crash files 0'; 'result: CLEAN' = 'result: NOT CLEAN' }
Test-Release '-Finish, vodka failed, no -PassWaived' @{ Finish = $true; Pass = $vodkaFailed } ($digests + $finish) "lacks 'result: CLEAN'"
Test-Release '-Finish, vodka failed, -PassWaived' @{ Finish = $true; Pass = $vodkaFailed; PassWaived = 'Remote Desktop session' } ($digests + $finish) "lacks 'result: CLEAN'"
$menuLine = 'setup menu: clean; runs 2, finished with 0 FAIL 2, failed 0, flaky 0, crash files 0'
$noMenu = Pass 'menunotrun' -swap @{ $menuLine = 'setup menu: not run; no time'; 'result: CLEAN' = 'result: CLEAN, NOT RUN: menu' }
Test-Release '-Finish, menu not run, -PassWaived' @{ Finish = $true; Pass = $noMenu; PassWaived = 'no time' } ($digests + $finish) "can't be waived: menu"
Test-Release '-Finish, -PassWaived with no reason' @{ Finish = $true; Pass = $noVodka; PassWaived = ' ' } ($digests + $finish) 'needs a short reason'
Test-Release '-Finish, -PassWaived with a long reason' @{ Finish = $true; Pass = $noVodka; PassWaived = ('x' * 81) } ($digests + $finish) 'needs a short reason'
Test-Release '-Finish, -PassWaived with no -Pass' @{ Finish = $true; PassWaived = 'Remote Desktop session' } ($digests + $finish) 'needs -Pass'
# -Pass relative to the folder release.ps1 is started in, not to the repository it moves to
New-Item -ItemType Directory "$root\elsewhere" | Out-Null
Copy-Item $good "$root\elsewhere\pass-9.9.9.txt"
Push-Location "$root\elsewhere"
try { Test-Release '-Finish, a relative -Pass' @{ Finish = $true; Pass = 'pass-9.9.9.txt' } ($digests + $finish) 'stopped at the release before' } finally { Pop-Location }

Remove-Item $root -Recurse -Force
Remove-Item (Join-Path ([IO.Path]::GetTempPath()) 'vicehook-notes-v9.9.8.md') -ErrorAction SilentlyContinue
if ($failed) { Write-Host "$failed failed"; exit 1 }
Write-Host 'all passed'
