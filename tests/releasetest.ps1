# tools/release.ps1 offline: Run passes every flag on to the program.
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

if ($failed) { Write-Host "$failed failed"; exit 1 }
Write-Host 'all passed'
