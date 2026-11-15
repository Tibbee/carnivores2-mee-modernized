#requires -Version 5.1
<#
.SYNOPSIS
    Small deterministic acceptance runner for the deployed C2 MEE build.

.DESCRIPTION
    Runs the existing tests/smoke_test.ps1 for the scenarios that can be
    launched directly from the command line, checks the log for expected
    markers, and records before/after hashes for the binaries, config and
    trophy saves. It does not replace the owner acceptance checklist; it
    automates the release-blocking smoke tier.

    The menu scenario is a boot check only. It cannot assert the seven area
    rows without UI automation, so that row stays manual.

.EXAMPLE
    pwsh -NoProfile -File tools/acceptance.ps1 -List

.EXAMPLE
    pwsh -NoProfile -File tools/acceptance.ps1 -Scenario trophy-gl,trophy-soft,observer-gl

.NOTES
    This runner launches the deployed game. Close any running game/menu first.
#>
[CmdletBinding()]
param(
    [string]$GameDir = "",
    [string]$ResultsDir = "",
    [string]$SmokeScript = "",
    [string[]]$Scenario = @(),
    [ValidateRange(3, 120)]
    [int]$Duration = 8,
    [ValidateRange(0, 255)]
    [double]$MinMeanLuminance = 1.0,
    [switch]$SkipMenu,
    [switch]$SkipFrameCheck,
    [switch]$List
)

$ErrorActionPreference = 'Stop'

$repoRoot = Split-Path -Parent $PSScriptRoot
$smokeScript = if ($SmokeScript) { (Resolve-Path -LiteralPath $SmokeScript -ErrorAction Stop).Path } else { Join-Path $repoRoot 'tests\smoke_test.ps1' }
if (-not (Test-Path -LiteralPath $smokeScript -PathType Leaf)) {
    throw "Smoke script not found: $smokeScript"
}

if (-not $GameDir) {
    $GameDir = if ($env:CARNIVORES_LEGACY_DIR) { $env:CARNIVORES_LEGACY_DIR } else { 'E:\Games\CarnivoresLegacy' }
}
if (-not $ResultsDir) {
    $ResultsDir = Join-Path $repoRoot 'acceptance-results'
}

$scenarios = @(
    [pscustomobject]@{
        Id = 'menu'; Type = 'Menu'; Exe = 'Carnivores2Menu.exe'; Renderer = ''
        Args = @(); Expect = @(); Note = 'Boot only; area count remains manual.'
    },
    [pscustomobject]@{
        Id = 'trophy-gl'; Type = 'Game'; Exe = 'v_gl.exe'; Renderer = 'GL'
        Args = @('reg=0', 'prj=huntdat/areas/trophy', 'din=0', 'wep=0', 'dtm=1')
        Expect = @('Placing Trophies'); Note = 'Trophy room, OpenGL.'
    },
    [pscustomobject]@{
        Id = 'trophy-soft'; Type = 'Game'; Exe = 'v_soft.ren'; Renderer = 'SOFT'
        Args = @('reg=0', 'prj=huntdat/areas/trophy', 'din=0', 'wep=0', 'dtm=1')
        Expect = @('Placing Trophies'); Note = 'Trophy room, software.'
    },
    [pscustomobject]@{
        Id = 'observer-gl'; Type = 'Game'; Exe = 'v_gl.exe'; Renderer = 'GL'
        Args = @('reg=0', 'prj=huntdat/areas/area1', 'din=1', 'wep=1', 'dtm=1', '-observ')
        Expect = @('Entered game'); Note = 'Unarmed observer session.'
    },
    [pscustomobject]@{
        Id = 'hunt-gl'; Type = 'Game'; Exe = 'v_gl.exe'; Renderer = 'GL'
        Args = @('reg=0', 'prj=huntdat/areas/area1', 'din=1', 'wep=1', 'dtm=1')
        Expect = @('Entered game'); Note = 'Ordinary hunt.'
    },
    [pscustomobject]@{
        Id = 'survival-gl'; Type = 'Game'; Exe = 'v_gl.exe'; Renderer = 'GL'
        Args = @('reg=0', 'prj=huntdat/areas/area1', 'din=1', 'wep=1', 'dtm=1', '-survival')
        Expect = @('Entered game'); Note = 'Survival entry.'
    }
)

if ($List) {
    $scenarios | Select-Object Id, Type, Renderer, Note | Format-Table -AutoSize
    Write-Host "GameDir:    $GameDir"
    Write-Host "ResultsDir: $ResultsDir"
    Write-Host "Smoke:      $smokeScript"
    return
}

$selected = if ($Scenario.Count -gt 0) {
    $selected = foreach ($id in $Scenario) {
        $match = $scenarios | Where-Object { $_.Id -eq $id }
        if (-not $match) { throw "Unknown scenario '$id'. Use -List." }
        $match
    }
    $selected
} else {
    $scenarios
}
if ($SkipMenu) { $selected = @($selected | Where-Object { $_.Type -ne 'Menu' }) }
if ($selected.Count -eq 0) { throw 'No scenarios selected.' }

if (-not (Test-Path -LiteralPath $GameDir -PathType Container)) {
    throw "Game directory not found: $GameDir"
}

$running = Get-Process -Name 'v_gl', 'v_soft', 'Carnivores2Menu' -ErrorAction SilentlyContinue
if ($running) {
    throw ("A game/menu instance is already running (PID $(($running.Id) -join ', ')). Close it and re-run; " +
           'the runner needs carnivor.log and render.log to itself.')
}

New-Item -ItemType Directory -Path $ResultsDir -Force | Out-Null
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$jsonPath = Join-Path $ResultsDir "acceptance-$stamp.json"
$mdPath = Join-Path $ResultsDir "acceptance-$stamp.md"
$frameRoot = Join-Path $ResultsDir "frames-$stamp"

$trackedPaths = @(
    'config.cfg',
    'v_gl.exe', 'v_gl.ren', 'v_soft.ren', 'Carnivores2Menu.exe'
) + @(Get-ChildItem -LiteralPath $GameDir -Filter 'trophy*.sav' -File -ErrorAction SilentlyContinue | ForEach-Object { $_.Name }) +
   @(Get-ChildItem -LiteralPath $GameDir -Filter 'trophy*.sab' -File -ErrorAction SilentlyContinue | ForEach-Object { $_.Name })
$trackedPaths = $trackedPaths | Select-Object -Unique

function Get-FileState {
    param([string[]]$Paths)
    $state = @{}
    foreach ($name in $Paths) {
        $full = Join-Path $GameDir $name
        if (Test-Path -LiteralPath $full -PathType Leaf) {
            $item = Get-Item -LiteralPath $full
            $state[$name] = [pscustomobject]@{
                Hash = (Get-FileHash -LiteralPath $full -Algorithm SHA256).Hash
                Length = $item.Length
            }
        }
    }
    return $state
}

function Get-AppendedText {
    param([string]$Path, [int64]$Offset)
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) { return '' }
    $bytes = [System.IO.File]::ReadAllBytes($Path)
    if ($Offset -ge $bytes.Length) { return '' }
    $length = [int]($bytes.Length - $Offset)
    return [System.Text.Encoding]::UTF8.GetString($bytes, [int]$Offset, $length)
}

function Invoke-MenuScenario {
    param($Scenario)
    $exe = Join-Path $GameDir $Scenario.Exe
    if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) { throw "Menu executable not found: $exe" }
    $proc = Start-Process -FilePath $exe -WorkingDirectory $GameDir -PassThru
    Start-Sleep -Seconds 5
    if ($proc.HasExited) {
        throw "Menu exited during boot (exit code $($proc.ExitCode))."
    }
    $title = $proc.MainWindowTitle
    $null = $proc.CloseMainWindow()
    if (-not $proc.WaitForExit(5000)) {
        $proc.Kill()
        $null = $proc.WaitForExit(2000)
    }
    return [pscustomobject]@{ Title = $title; ExitCode = $proc.ExitCode }
}

function Invoke-GameScenario {
    param($Scenario, [string]$FrameDir)
    $exe = Join-Path $GameDir $Scenario.Exe
    if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) { throw "Game executable not found: $exe" }
    $renderLog = Join-Path $GameDir 'render.log'
    $renderOffset = if (Test-Path -LiteralPath $renderLog -PathType Leaf) { (Get-Item -LiteralPath $renderLog).Length } else { 0 }

    $smokeArgs = @(
        '-ExePath', $exe,
        '-WorkingDir', $GameDir,
        '-Duration', $Duration,
        '-Renderer', $Scenario.Renderer,
        '-FrameDir', $FrameDir,
        '-MinMeanLuminance', $MinMeanLuminance,
        '-GameArgs'
    ) + $Scenario.Args
    if ($SkipFrameCheck) { $smokeArgs += '-SkipFrameCheck' }

    $scenarioLog = Join-Path $FrameDir 'smoke.log'
    & $smokeScript @smokeArgs 2>&1 | Tee-Object -FilePath $scenarioLog | Out-Null

    $appended = Get-AppendedText -Path $renderLog -Offset $renderOffset
    foreach ($marker in $Scenario.Expect) {
        if ($appended -notmatch [regex]::Escape($marker)) {
            throw "Expected log marker '$marker' not found in the appended render.log."
        }
    }
    if ($appended -match 'ABNORMAL_HALT|ERROR|FATAL|assertion') {
        throw 'render.log contains an error marker.'
    }
    return [pscustomobject]@{ Markers = $Scenario.Expect; RenderLogBytes = $appended.Length }
}

$before = Get-FileState -Paths $trackedPaths
$results = New-Object System.Collections.Generic.List[object]

foreach ($item in $selected) {
    $frameDir = Join-Path $frameRoot $item.Id
    New-Item -ItemType Directory -Path $frameDir -Force | Out-Null
    $started = Get-Date
    $status = 'PASS'
    $detail = ''
    $exitCode = $null
    try {
        if ($item.Type -eq 'Menu') {
            $menuResult = Invoke-MenuScenario -Scenario $item
            $exitCode = $menuResult.ExitCode
            $detail = "menu window: $($menuResult.Title)"
        } else {
            $gameResult = Invoke-GameScenario -Scenario $item -FrameDir $frameDir
            $detail = "markers: $($gameResult.Markers -join ', ')"
        }
    } catch {
        $status = 'FAIL'
        $detail = $_.Exception.Message
    }
    $results.Add([pscustomobject]@{
        Id = $item.Id
        Type = $item.Type
        Status = $status
        Seconds = [math]::Round(((Get-Date) - $started).TotalSeconds, 1)
        ExitCode = $exitCode
        Detail = $detail
        Frames = $frameDir
        Note = $item.Note
    })
    Write-Host ("[{0}] {1} ({2}s)" -f $status, $item.Id, $results[-1].Seconds)
}

$after = Get-FileState -Paths $trackedPaths
$fileChanges = New-Object System.Collections.Generic.List[object]
foreach ($name in $trackedPaths) {
    $was = $before[$name]
    $now = $after[$name]
    if (-not $was -and -not $now) { continue }
    if (-not $was -or -not $now -or $was.Hash -ne $now.Hash) {
        $kind = if ($name -in @('v_gl.exe', 'v_gl.ren', 'v_soft.ren', 'Carnivores2Menu.exe')) { 'BINARY' }
                elseif ($name -eq 'config.cfg') { 'CONFIG' }
                else { 'TROPHY' }
        $fileChanges.Add([pscustomobject]@{ File = $name; Kind = $kind; Before = $was.Hash; After = $now.Hash })
    }
}

$failed = @($results | Where-Object { $_.Status -eq 'FAIL' })
$binaryChanges = @($fileChanges | Where-Object { $_.Kind -eq 'BINARY' })
$exitCode = if ($failed.Count -gt 0 -or $binaryChanges.Count -gt 0) { 1 } else { 0 }

$payload = [ordered]@{
    generated = (Get-Date).ToString('o')
    gameDir = $GameDir
    duration = $Duration
    minMeanLuminance = $MinMeanLuminance
    results = $results
    fileChanges = $fileChanges
}
$payload | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $jsonPath -Encoding UTF8

$md = New-Object System.Collections.Generic.List[string]
$md.Add("# C2 acceptance run $stamp")
$md.Add('')
$md.Add("- Game directory: $GameDir")
$md.Add("- Scenarios: $($results.Count)")
$md.Add("- Result: $(if ($exitCode -eq 0) { 'PASS' } else { 'FAIL' })")
$md.Add('')
$md.Add('| Scenario | Status | Seconds | Detail |')
$md.Add('|---|---|---|---|')
foreach ($r in $results) {
    $detail = ($r.Detail -replace '\|', '/') -replace '\r?\n', ' '
    $md.Add("| $($r.Id) | $($r.Status) | $($r.Seconds) | $detail |")
}
$md.Add('')
if ($fileChanges.Count -gt 0) {
    $md.Add('## File changes')
    $md.Add('')
    $md.Add('| File | Kind |')
    $md.Add('|---|---|')
    foreach ($c in $fileChanges) { $md.Add("| $($c.File) | $($c.Kind) |") }
} else {
    $md.Add('No tracked file changes.')
}
$md | Set-Content -LiteralPath $mdPath -Encoding UTF8

Write-Host ''
Write-Host "Results: $jsonPath"
Write-Host "Summary: $mdPath"
if ($exitCode -ne 0) {
    Write-Host 'ACCEPTANCE FAILED' -ForegroundColor Red
} else {
    Write-Host 'ACCEPTANCE PASSED' -ForegroundColor Green
}
exit $exitCode