<#
Makes the game file edits of one or more example mods, from your own copy of the game.
No game file comes with the mods. Each files.json lists what to change; vicerpf reads the stock file, this script
changes it, and the result is a mod folder that "vicerpf mod install" takes. Your game folder is only read.

  .\make-files.ps1 -Game "D:\Games\GTA VI" -Mods bad-hurricane
  .\make-files.ps1 -Game "D:\Games\GTA VI" -Mods bad-hurricane,packed-city -Out both
#>
param(
  [Parameter(Mandatory)][string]$Game,
  [Parameter(Mandatory)][string[]]$Mods,
  [string]$Out,
  [string]$Vicerpf = 'vicerpf'
)
$ErrorActionPreference = 'Stop'
$Mods = @(($Mods -split ',').Trim())  # with "powershell -File" the list comes as one text
$Game = (Resolve-Path -LiteralPath $Game).ProviderPath
if (Test-Path -LiteralPath $Vicerpf -PathType Leaf) { $Vicerpf = (Resolve-Path -LiteralPath $Vicerpf).ProviderPath }
if (-not (Get-Command $Vicerpf -ErrorAction SilentlyContinue)) {
  # ViceHook's installer puts vicerpf here but not on PATH. This window gets it, so the next commands find it too.
  $installed = Join-Path $env:LOCALAPPDATA 'ViceHook\vicerpf'
  if ($Vicerpf -ne 'vicerpf' -or -not (Test-Path -LiteralPath (Join-Path $installed 'vicerpf.exe'))) {
    throw "No $Vicerpf here. Install ViceHook, which brings vicerpf, or give -Vicerpf the path of your vicerpf.exe."
  }
  $env:PATH += ";$installed"
}
if (-not $Out) { $Out = Join-Path (Get-Location) (($Mods -join '-') + '-files') }
$Out = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Out)
if (Test-Path $Out) { throw "$Out is already there. Delete it or give another -Out." }

$edits = @()
foreach ($mod in $Mods) {
  $list = Join-Path $PSScriptRoot "$mod\files.json"
  if (-not (Test-Path $list)) { throw "$mod has no file edits (no $list)." }
  foreach ($e in (Get-Content -Raw -Encoding UTF8 $list | ConvertFrom-Json).edits) {
    $edits += [pscustomobject]@{ Mod = $mod; File = $e.file; What = $e.what; Find = $e.find; Replace = $e.replace; Count = [int]$e.count }
  }
}

function Invoke-Vicerpf([string[]]$Words) {
  # Windows PowerShell turns a program's error output into an exception under Stop, so look at the exit code instead.
  $ErrorActionPreference = 'Continue'
  $said = & $Vicerpf @Words 2>&1 | Out-String
  if ($LASTEXITCODE -ne 0) { throw "vicerpf $($Words -join ' '): $said" }
}

Push-Location -LiteralPath $Game
try {
  # Everything is changed in memory first. A count that is off means another game version: nothing is made.
  $work = Join-Path ([IO.Path]::GetTempPath()) ('vh-files-' + [guid]::NewGuid().ToString('N'))
  $texts = [ordered]@{}; $made = $false
  foreach ($file in ($edits.File | Select-Object -Unique)) {
    # One folder per file: without a name list vicerpf names the XML after the file's hash.
    $one = Join-Path $work $texts.Count
    Invoke-Vicerpf @('convert', $file, '-o', $one)
    $xml = @(Get-ChildItem -LiteralPath $one -Recurse -File -Filter *.xml)
    if ($xml.Count -ne 1) { throw "vicerpf made $($xml.Count) XML files from $file, not 1. Nothing was made." }
    $texts[$file] = [IO.File]::ReadAllText($xml[0].FullName)
  }
  foreach ($e in $edits) {
    $found = [regex]::Matches($texts[$e.File], $e.Find).Count
    if ($found -ne $e.Count) { throw "$($e.Mod): $($e.What): expected $($e.Count) places in $($e.File), found $found. Nothing was made." }
    $texts[$e.File] = [regex]::Replace($texts[$e.File], $e.Find, $e.Replace)
    Write-Host "$($e.Mod): $($e.What) ($found)"
  }
  foreach ($file in $texts.Keys) {
    $to = Join-Path $Out "$file.xml"
    [void](New-Item -ItemType Directory -Force (Split-Path $to))
    [IO.File]::WriteAllText($to, $texts[$file], (New-Object Text.UTF8Encoding $false))
  }
  Invoke-Vicerpf @('mod', 'init', $Out, '--name', ($Mods -join '-'), '--author', 'ViceHook', '--game', $Game)
  $made = $true
} finally {
  Pop-Location
  if (-not $made -and (Test-Path $Out)) { Remove-Item -Recurse -Force $Out }  # it wasn't there before
  if ($work -and (Test-Path $work)) { Remove-Item -Recurse -Force $work }
}
Write-Host "Made $Out. Next: vicerpf mod install `"$Game`" `"$Out`""
