# tools/release.ps1 offline. Run passes every flag on to the program. -Publish stops on each of its checks before it
# makes or pushes a tag. git, gh and Start-Sleep are stand-in functions here, and a copy of release.ps1 runs in a temp
# folder with the made-up version 9.9.9: nothing reaches this repository or GitHub.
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
$global:root = Join-Path ([IO.Path]::GetTempPath()) 'vicehook-releasetest'
if (Test-Path $root) { Remove-Item $root -Recurse -Force }
$draft = "$root\build\release-v9.9.9"
New-Item -ItemType Directory "$root\tools", "$root\src", "$root\docs\release-notes", $draft | Out-Null
Copy-Item $release "$root\tools\release.ps1"
Set-Content "$root\src\core.cpp" 'constexpr uint32_t kHookVersion = 0x090909;  // 9.9.9'
Set-Content "$root\docs\release-notes\9.9.9.md" 'notes'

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
function global:Start-Sleep { }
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
$publish = @(
    '^git rev-parse --abbrev-ref HEAD$', 'main'
    '^git rev-parse (HEAD|origin/main)$', $head
    '^gh run list --workflow build\.yml --commit a{40} --limit 1 --json status,conclusion$', '[{"conclusion":"success","status":"completed"}]'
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
Stops 'no CI run' @('^gh run list --workflow build\.yml', '[]') 'build\.yml has no run'
Stops 'CI running' @('^gh run list --workflow build\.yml', '[{"conclusion":"","status":"in_progress"}]') 'still running'
Stops 'CI failed' @('^gh run list --workflow build\.yml', '[{"conclusion":"failure","status":"completed"}]') 'ended in failure'
Stops 'tag on origin elsewhere' @('^git ls-remote', "$other`trefs/tags/v9.9.9") 'origin has v9\.9\.9 on b{40}'
Stops 'local tag elsewhere' @('^git tag -l', 'v9.9.9', '^git rev-parse refs/tags/v9\.9\.9\^\{commit\}$', $other) 'the tag v9\.9\.9 here is on b{40}'
# An earlier -Publish pushed the tag and stopped: the run it started is the one to wait for, however old
$old = { "[{`"databaseId`":7,`"headBranch`":`"v9.9.9`",`"createdAt`":`"$([datetime]::UtcNow.AddHours(-1).ToString('o'))`"}]" }
Test-Release '-Publish again' @{ Publish = $true } (@(
    '^git ls-remote', @("x`trefs/tags/v9.9.9", "$head`trefs/tags/v9.9.9^{}"), '^git tag -l', 'v9.9.9'
    '^git rev-parse refs/tags/', $head, '^gh run list --workflow release', $old) + $publish) 'the release workflow failed'
Check '-Publish again: no new tag' (-not ($global:said -match '^git tag -a'))

Remove-Item $root -Recurse -Force
if ($failed) { Write-Host "$failed failed"; exit 1 }
Write-Host 'all passed'
