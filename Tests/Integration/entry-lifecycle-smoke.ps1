[CmdletBinding()]
param(
    [ValidateRange(1, 100)]
    [int]$RunCount = 1,

    [ValidateRange(1, 600)]
    [int]$TimeoutSeconds = 60,

    [string]$SolutionPath,
    [string]$ExecutablePath,
    [string]$CapturePath,
    [string]$LifecycleReportPath,

    [switch]$SkipBuild,
    [switch]$ValidateOnly
)

Set-StrictMode -Version 3.0
$ErrorActionPreference = 'Stop'

$repoRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$buildScript = Join-Path $repoRoot 'Scripts\Build\Windows\GenerateJetEngineSolution.ps1'

if (-not $SolutionPath) {
    $SolutionPath = Join-Path $repoRoot 'Build\Windows\JetEngine.sln'
}
if (-not $ExecutablePath) {
    $ExecutablePath = Join-Path $repoRoot 'Binaries\Win64\Automation\JetEngineSandbox.exe'
}

$SolutionPath = [System.IO.Path]::GetFullPath($SolutionPath)
$ExecutablePath = [System.IO.Path]::GetFullPath($ExecutablePath)
$stagedDirectory = Split-Path -Parent $ExecutablePath

if (-not $CapturePath) {
    $CapturePath = Join-Path $stagedDirectory 'Captures\JetEngineSandbox_triangle.png'
} elseif (-not [System.IO.Path]::IsPathRooted($CapturePath)) {
    $CapturePath = Join-Path $stagedDirectory $CapturePath
}
if (-not $LifecycleReportPath) {
    $LifecycleReportPath = Join-Path $stagedDirectory 'Lifecycle\entry-lifecycle.json'
} elseif (-not [System.IO.Path]::IsPathRooted($LifecycleReportPath)) {
    $LifecycleReportPath = Join-Path $stagedDirectory $LifecycleReportPath
}

$CapturePath = [System.IO.Path]::GetFullPath($CapturePath)
$LifecycleReportPath = [System.IO.Path]::GetFullPath($LifecycleReportPath)

function Get-MSBuildPath {
    $command = Get-Command 'msbuild.exe' -ErrorAction SilentlyContinue
    if ($command) { return $command.Source }

    $programFilesX86 = [Environment]::GetFolderPath('ProgramFilesX86')
    $vswhere = Join-Path $programFilesX86 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path -LiteralPath $vswhere) {
        $candidate = & $vswhere -products * -latest -requires Microsoft.Component.MSBuild `
            -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
        if ($candidate -and (Test-Path -LiteralPath $candidate)) { return $candidate }
    }

    throw 'MSBuild was not found. Install Visual Studio C++ build tools, including MSVC v142.'
}

function Invoke-AutomationBuild {
    if (-not (Test-Path -LiteralPath $buildScript)) {
        throw "Solution generator was not found: $buildScript"
    }

    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $buildScript
    if ($LASTEXITCODE -ne 0) {
        throw "JetEngine solution generation failed with exit code $LASTEXITCODE."
    }
    if (-not (Test-Path -LiteralPath $SolutionPath)) {
        throw "Generated solution was not found: $SolutionPath"
    }

    $msbuild = Get-MSBuildPath
    & $msbuild $SolutionPath '/t:JetEngineSandbox' `
        '/p:Configuration=Automation;Platform=x64' '/m' '/nologo'
    if ($LASTEXITCODE -ne 0) {
        throw "Automation build failed with exit code $LASTEXITCODE."
    }
}

function Get-ObjectPropertyValue {
    param(
        [Parameter(Mandatory = $true)]$InputObject,
        [Parameter(Mandatory = $true)][string[]]$Names
    )

    foreach ($name in $Names) {
        $property = $InputObject.PSObject.Properties | Where-Object {
            $_.Name -ieq $name
        } | Select-Object -First 1
        if ($property) { return $property.Value }
    }
    return $null
}

function Get-LifecycleEvents {
    param([Parameter(Mandatory = $true)]$Document)

    if ($Document -is [System.Array]) { return @($Document) }

    $events = Get-ObjectPropertyValue -InputObject $Document -Names @('events', 'lifecycleEvents')
    if ($null -eq $events) {
        throw 'Lifecycle report must be a JSON array or contain an events array.'
    }
    return @($events)
}

function Get-LifecycleLabel {
    param([Parameter(Mandatory = $true)]$Event)

    if ($Event -is [string]) { return $Event.Trim() }

    $stage = Get-ObjectPropertyValue -InputObject $Event -Names @('stage', 'name')
    if ([string]::IsNullOrWhiteSpace([string]$stage)) {
        throw 'Every lifecycle event must contain a non-empty stage.'
    }

    $label = ([string]$stage).Trim()
    $reason = Get-ObjectPropertyValue -InputObject $Event -Names @('reason', 'reloadReason')
    if (-not [string]::IsNullOrWhiteSpace([string]$reason) -and $label -notmatch '\(') {
        $label = '{0}({1})' -f $label, ([string]$reason).Trim()
    }
    return $label
}

function Test-Label {
    param(
        [Parameter(Mandatory = $true)][string]$Label,
        [Parameter(Mandatory = $true)][string]$Expected
    )

    switch ($Expected) {
        'LoadRenderSurface' {
            return $Label -imatch '^LoadRenderSurface(?:\(InitialLoad\))?$'
        }
        'UnloadRenderSurface(Shutdown)' {
            return $Label -imatch '^UnloadRenderSurface\(Shutdown\)$'
        }
        default {
            return $Label -ieq $Expected
        }
    }
}

function Get-FirstLifecycleIndex {
    param(
        [Parameter(Mandatory = $true)][string[]]$Labels,
        [Parameter(Mandatory = $true)][string]$Expected
    )

    for ($index = 0; $index -lt $Labels.Count; ++$index) {
        if (Test-Label -Label $Labels[$index] -Expected $Expected) { return $index }
    }
    return -1
}

function Assert-LifecycleReport {
    param([Parameter(Mandatory = $true)][string]$Path)

    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) {
        throw "Lifecycle report was not produced: $Path"
    }

    try {
        $document = Get-Content -Raw -LiteralPath $Path | ConvertFrom-Json
    } catch {
        throw "Lifecycle report is not valid JSON: $Path. $($_.Exception.Message)"
    }

    if ($document.PSObject.Properties['diagnosticsInconclusive'] -and $document.diagnosticsInconclusive) {
        throw 'Lifecycle evidence is Inconclusive: required diagnostics were lost.'
    }

    $events = @(Get-LifecycleEvents -Document $document)
    if ($events.Count -eq 0) { throw 'Lifecycle report contains no events.' }

    $labels = @($events | ForEach-Object { Get-LifecycleLabel -Event $_ })
    $required = @(
        'Initialize',
        'LoadRenderSurface',
        'Tick',
        'RenderFrame',
        'BeginShutdown',
        'UnloadRenderSurface(Shutdown)',
        'FinalizeShutdown'
    )

    $indices = @{}
    foreach ($stage in $required) {
        $indices[$stage] = Get-FirstLifecycleIndex -Labels $labels -Expected $stage
        if ($indices[$stage] -lt 0) { throw "Lifecycle report is missing '$stage'." }
    }

    for ($index = 1; $index -lt $required.Count; ++$index) {
        $previous = $required[$index - 1]
        $current = $required[$index]
        if ($indices[$previous] -ge $indices[$current]) {
            throw "Lifecycle order is invalid: '$previous' must precede '$current'."
        }
    }

    foreach ($singleton in @(
        'Initialize',
        'LoadRenderSurface',
        'BeginShutdown',
        'UnloadRenderSurface(Shutdown)',
        'FinalizeShutdown'
    )) {
        $count = @($labels | Where-Object { Test-Label -Label $_ -Expected $singleton }).Count
        if ($count -ne 1) {
            throw "Lifecycle stage '$singleton' must occur exactly once; observed $count."
        }
    }

    foreach ($event in $events) {
        if ($event -is [string]) { continue }
        $outcome = Get-ObjectPropertyValue -InputObject $event -Names @('outcome')
        if ([string]$outcome -ieq 'Failure') {
            throw "Lifecycle report contains a failed event: $(Get-LifecycleLabel -Event $event)."
        }
    }

    $startupMs = Get-ObjectPropertyValue -InputObject $document `
        -Names @('firstTrianglePresentationMs', 'startupMs')
    if ($null -eq $startupMs -or [long]$startupMs -lt 0 -or [long]$startupMs -gt 5000) {
        throw "First-triangle startup must be recorded and <= 5000 ms; observed '$startupMs'."
    }

    return [pscustomobject]@{
        EventCount = $events.Count
        TickCount = @($labels | Where-Object { $_ -ieq 'Tick' }).Count
        RenderFrameCount = @($labels | Where-Object { $_ -ieq 'RenderFrame' }).Count
        StartupMs = [long]$startupMs
    }
}

function Read-PngUInt32BigEndian {
    param(
        [Parameter(Mandatory = $true)][byte[]]$Bytes,
        [Parameter(Mandatory = $true)][int]$Offset
    )

    return [uint32](
        ([uint32]$Bytes[$Offset] * 16777216) +
        ([uint32]$Bytes[$Offset + 1] * 65536) +
        ([uint32]$Bytes[$Offset + 2] * 256) +
        [uint32]$Bytes[$Offset + 3]
    )
}

function Assert-TriangleCapture {
    param([Parameter(Mandatory = $true)][string]$Path)

    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) {
        throw "Triangle capture was not produced: $Path"
    }

    $pngBytes = [System.IO.File]::ReadAllBytes($Path)
    $signature = [byte[]](137, 80, 78, 71, 13, 10, 26, 10)
    if ($pngBytes.Length -lt 33) { throw 'Capture is too small to be a valid PNG.' }
    for ($index = 0; $index -lt $signature.Length; ++$index) {
        if ($pngBytes[$index] -ne $signature[$index]) { throw 'Capture has an invalid PNG signature.' }
    }
    if ([Text.Encoding]::ASCII.GetString($pngBytes, 12, 4) -ne 'IHDR') {
        throw 'Capture does not begin with a PNG IHDR chunk.'
    }

    $width = Read-PngUInt32BigEndian -Bytes $pngBytes -Offset 16
    $height = Read-PngUInt32BigEndian -Bytes $pngBytes -Offset 20
    $bitDepth = $pngBytes[24]
    $colorType = $pngBytes[25]
    if ($width -ne 1280 -or $height -ne 720) {
        throw "Triangle capture must be exactly 1280x720; observed ${width}x${height}."
    }
    if ($bitDepth -ne 8 -or $colorType -notin @(2, 6)) {
        throw "Triangle capture must be an 8-bit RGB/RGBA PNG decodable to RGBA8; observed depth $bitDepth, type $colorType."
    }

    Add-Type -AssemblyName System.Drawing
    $source = $null
    $bitmap = $null
    $graphics = $null
    $bitmapData = $null
    try {
        $source = [System.Drawing.Image]::FromFile($Path)
        if ($source.Width -ne 1280 -or $source.Height -ne 720) {
            throw "Decoded PNG dimensions differ from IHDR: $($source.Width)x$($source.Height)."
        }

        $pixelFormat = [System.Drawing.Imaging.PixelFormat]::Format32bppArgb
        $bitmap = [System.Drawing.Bitmap]::new(1280, 720, $pixelFormat)
        $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
        $graphics.DrawImageUnscaled($source, 0, 0)
        $graphics.Dispose()
        $graphics = $null

        $rectangle = [System.Drawing.Rectangle]::new(0, 0, $bitmap.Width, $bitmap.Height)
        $bitmapData = $bitmap.LockBits(
            $rectangle,
            [System.Drawing.Imaging.ImageLockMode]::ReadOnly,
            $pixelFormat
        )

        $absoluteStride = [Math]::Abs($bitmapData.Stride)
        $pixels = [byte[]]::new($absoluteStride * $bitmap.Height)
        [Runtime.InteropServices.Marshal]::Copy(
            $bitmapData.Scan0,
            $pixels,
            0,
            $pixels.Length
        )

        $xStart = [int][Math]::Floor($bitmap.Width * 0.125)
        $xEndExclusive = [int][Math]::Ceiling($bitmap.Width * 0.875)
        $yStart = [int][Math]::Floor($bitmap.Height * 0.125)
        $yEndExclusive = [int][Math]::Ceiling($bitmap.Height * 0.875)
        $matchingPixels = 0

        for ($y = $yStart; $y -lt $yEndExclusive; ++$y) {
            $row = if ($bitmapData.Stride -ge 0) {
                $y * $absoluteStride
            } else {
                ($bitmap.Height - 1 - $y) * $absoluteStride
            }

            for ($x = $xStart; $x -lt $xEndExclusive; ++$x) {
                $offset = $row + ($x * 4)
                $blue = $pixels[$offset]
                $green = $pixels[$offset + 1]
                $red = $pixels[$offset + 2]
                if ($red -ge 180 -and $green -le 130 -and $blue -le 130) {
                    ++$matchingPixels
                }
            }
        }

        if ($matchingPixels -lt 1024) {
            throw "Triangle predicate failed: expected at least 1024 saturated-red pixels in the central ROI; observed $matchingPixels."
        }

        return [pscustomobject]@{
            Width = $bitmap.Width
            Height = $bitmap.Height
            Roi = "[$xStart,$yStart)-[$xEndExclusive,$yEndExclusive)"
            MatchingPixels = $matchingPixels
        }
    } finally {
        if ($bitmapData -and $bitmap) { $bitmap.UnlockBits($bitmapData) }
        if ($graphics) { $graphics.Dispose() }
        if ($bitmap) { $bitmap.Dispose() }
        if ($source) { $source.Dispose() }
    }
}

function Invoke-FiniteAutomationRun {
    param([Parameter(Mandatory = $true)][int]$RunNumber)

    if (-not (Test-Path -LiteralPath $ExecutablePath -PathType Leaf)) {
        throw "Automation executable was not found: $ExecutablePath"
    }

    $processName = [System.IO.Path]::GetFileNameWithoutExtension($ExecutablePath)
    if (Get-Process -Name $processName -ErrorAction SilentlyContinue) {
        throw "$processName is already running. Close it before starting a clean smoke launch."
    }

    $stdoutPath = Join-Path ([IO.Path]::GetTempPath()) ("JetEngine-smoke-{0}.stdout.log" -f [Guid]::NewGuid())
    $stderrPath = Join-Path ([IO.Path]::GetTempPath()) ("JetEngine-smoke-{0}.stderr.log" -f [Guid]::NewGuid())
    $startedUtc = [DateTime]::UtcNow
    $process = $null
    try {
        $process = Start-Process -FilePath $ExecutablePath `
            -ArgumentList '--automation --capture-triangle' `
            -WorkingDirectory $stagedDirectory `
            -RedirectStandardOutput $stdoutPath `
            -RedirectStandardError $stderrPath `
            -NoNewWindow -PassThru

        if (-not $process.WaitForExit($TimeoutSeconds * 1000)) {
            Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue
            throw "Automation run $RunNumber exceeded the $TimeoutSeconds-second timeout."
        }
        # Complete redirected-stream draining before querying ExitCode. Without
        # this second wait, Windows PowerShell can expose a null ExitCode even
        # though the native process has exited normally.
        $process.WaitForExit()
        $process.Refresh()

        $stdout = if (Test-Path -LiteralPath $stdoutPath) { Get-Content -Raw -LiteralPath $stdoutPath } else { '' }
        $stderr = if (Test-Path -LiteralPath $stderrPath) { Get-Content -Raw -LiteralPath $stderrPath } else { '' }
        if ($null -ne $process.ExitCode -and $process.ExitCode -ne 0) {
            throw "Automation run $RunNumber exited with code $($process.ExitCode).`nSTDOUT:`n$stdout`nSTDERR:`n$stderr"
        }

        foreach ($evidencePath in @($CapturePath, $LifecycleReportPath)) {
            if (-not (Test-Path -LiteralPath $evidencePath -PathType Leaf)) {
                throw "Automation run $RunNumber did not produce evidence: $evidencePath"
            }
            $evidence = Get-Item -LiteralPath $evidencePath
            if ($evidence.LastWriteTimeUtc -lt $startedUtc.AddSeconds(-2)) {
                throw "Automation run $RunNumber left stale evidence instead of rewriting: $evidencePath"
            }
        }
    } finally {
        Remove-Item -LiteralPath $stdoutPath, $stderrPath -Force -ErrorAction SilentlyContinue
        if ($process) { $process.Dispose() }
    }
}

if ($ValidateOnly -and $RunCount -ne 1) {
    throw '-ValidateOnly accepts RunCount=1 because no distinct launches are performed.'
}

if (-not $ValidateOnly -and -not $SkipBuild) {
    Invoke-AutomationBuild
}

$results = @()
for ($run = 1; $run -le $RunCount; ++$run) {
    if (-not $ValidateOnly) { Invoke-FiniteAutomationRun -RunNumber $run }

    $lifecycle = Assert-LifecycleReport -Path $LifecycleReportPath
    $capture = Assert-TriangleCapture -Path $CapturePath
    $results += [pscustomobject]@{
        Run = $run
        LifecycleEvents = $lifecycle.EventCount
        TickEvents = $lifecycle.TickCount
        RenderEvents = $lifecycle.RenderFrameCount
        FirstTrianglePresentationMs = $lifecycle.StartupMs
        MatchingTrianglePixels = $capture.MatchingPixels
        Capture = $CapturePath
        LifecycleReport = $LifecycleReportPath
    }

    Write-Host ("[PASS] Automation run {0}: {1} lifecycle events, {2} triangle pixels, first present {3} ms." -f `
        $run, $lifecycle.EventCount, $capture.MatchingPixels, $lifecycle.StartupMs)
}

Write-Output $results
