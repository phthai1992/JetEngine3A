[CmdletBinding()]
param(
    [ValidateRange(3, 100)]
    [int]$CycleCount = 3,

    [ValidateRange(15, 600)]
    [int]$TimeoutSeconds = 120,

    [ValidateSet('Debug', 'Release', 'Automation')]
    [string]$Configuration = 'Debug',

    [string]$SolutionPath,
    [string]$ExecutablePath,
    [string]$LifecycleReportPath,

    [switch]$SkipBuild,
    [switch]$ValidateOnly
)

Set-StrictMode -Version 3.0
$ErrorActionPreference = 'Stop'

$repoRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$generateSolution = Join-Path $repoRoot 'Scripts\Build\Windows\GenerateJetEngineSolution.ps1'
if (-not $SolutionPath) { $SolutionPath = Join-Path $repoRoot 'Build\Windows\JetEngine.sln' }
if (-not $ExecutablePath) {
    $ExecutablePath = Join-Path $repoRoot "Binaries\Win64\$Configuration\JetEngineSandbox.exe"
}

$SolutionPath = [System.IO.Path]::GetFullPath($SolutionPath)
$ExecutablePath = [System.IO.Path]::GetFullPath($ExecutablePath)
$stagedDirectory = Split-Path -Parent $ExecutablePath
if (-not $LifecycleReportPath) {
    $LifecycleReportPath = Join-Path $stagedDirectory 'Lifecycle\entry-lifecycle.json'
} elseif (-not [System.IO.Path]::IsPathRooted($LifecycleReportPath)) {
    $LifecycleReportPath = Join-Path $stagedDirectory $LifecycleReportPath
}
$LifecycleReportPath = [System.IO.Path]::GetFullPath($LifecycleReportPath)

function Get-MSBuildPath {
    $command = Get-Command 'msbuild.exe' -ErrorAction SilentlyContinue
    if ($command) { return $command.Source }

    $vswhere = Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) `
        'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path -LiteralPath $vswhere) {
        $candidate = & $vswhere -products * -latest -requires Microsoft.Component.MSBuild `
            -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
        if ($candidate -and (Test-Path -LiteralPath $candidate)) { return $candidate }
    }
    throw 'MSBuild was not found.'
}

function Invoke-AutomationBuild {
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $generateSolution
    if ($LASTEXITCODE -ne 0) { throw "Solution generation failed with exit code $LASTEXITCODE." }
    $msbuild = Get-MSBuildPath
    & $msbuild $SolutionPath '/t:JetEngineSandbox' `
        "/p:Configuration=$Configuration;Platform=x64" '/m' '/nologo'
    if ($LASTEXITCODE -ne 0) { throw "$Configuration build failed with exit code $LASTEXITCODE." }
}

function Get-PropertyValue {
    param([Parameter(Mandatory = $true)]$Object, [Parameter(Mandatory = $true)][string]$Name)
    $property = $Object.PSObject.Properties | Where-Object Name -ieq $Name | Select-Object -First 1
    if ($property) { return $property.Value }
    return $null
}

function Assert-ReloadReport {
    param([Parameter(Mandatory = $true)][string]$Path)

    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) {
        throw "Lifecycle report was not produced: $Path"
    }
    try { $document = Get-Content -Raw -LiteralPath $Path | ConvertFrom-Json }
    catch { throw "Lifecycle report is not valid JSON: $($_.Exception.Message)" }

    if ($document.PSObject.Properties['diagnosticsInconclusive'] -and $document.diagnosticsInconclusive) {
        throw 'Lifecycle evidence is Inconclusive: required diagnostics were lost.'
    }

    $events = @(Get-PropertyValue -Object $document -Name 'events')
    if ($events.Count -eq 0) { throw 'Lifecycle report contains no events.' }
    $failures = @($events | Where-Object { [string]$_.outcome -ieq 'Failure' })
    if ($failures.Count -ne 0) { throw "Lifecycle report contains $($failures.Count) failure event(s)." }

    $sessionGenerations = @($events | ForEach-Object { [uint64]$_.sessionGeneration } |
        Where-Object { $_ -gt 0 } | Sort-Object -Unique)
    if ($sessionGenerations.Count -ne 1) {
        throw "Resize must preserve one game session; observed generations: $($sessionGenerations -join ', ')."
    }

    $resizeUnloads = @($events | Where-Object {
        [string]$_.stage -ieq 'UnloadRenderSurface' -and [string]$_.reason -ieq 'Resize'
    })
    $resizeLoads = @($events | Where-Object {
        [string]$_.stage -ieq 'LoadRenderSurface' -and [string]$_.reason -ieq 'Resize'
    })
    if ($resizeUnloads.Count -lt $CycleCount -or $resizeLoads.Count -lt $CycleCount) {
        throw "Expected at least $CycleCount resize unload/load pairs; observed $($resizeUnloads.Count)/$($resizeLoads.Count)."
    }

    $loads = @($events | Where-Object { [string]$_.stage -ieq 'LoadRenderSurface' })
    $previousGeneration = [uint64]0
    foreach ($load in $loads) {
        $generation = [uint64]$load.surfaceGeneration
        if ($generation -le $previousGeneration) {
            throw "Surface generations must strictly increase; observed $generation after $previousGeneration."
        }
        $previousGeneration = $generation
    }

    # --- Entity survival across the reload (feature 005, FR-018 / SC-003) ---
    # The markers are authored by the Sandbox game instance, not the host: an
    # EntityId belongs to the game that created it, so only the game can report
    # what survived. See specs/005-world-entity-transform/trace-marker-path.md
    # for the format and why it lives in its own array.
    $markers = @(@(Get-PropertyValue -Object $document -Name 'gameDiagnostics') |
        Where-Object { $_ -and [string]$_.stage -ieq 'Sandbox.MarkerEntity' })
    if ($markers.Count -lt 2) {
        throw "Expected at least two marker-entity samples to compare across the reload; observed $($markers.Count)."
    }

    $markerSurfaceGenerations = @($markers | ForEach-Object { [uint64]$_.surfaceGeneration } |
        Sort-Object -Unique)
    if ($markerSurfaceGenerations.Count -lt 2) {
        throw ("Marker entity was only sampled on surface generation " +
               "$($markerSurfaceGenerations -join ', '); it never spanned a reload, so survival was not measured.")
    }

    # Byte-identical payloads: identity, liveness, and placement were never
    # touched -- not merely recomputed to something close.
    $distinctPayloads = @($markers | ForEach-Object { [string]$_.message } | Sort-Object -Unique)
    if ($distinctPayloads.Count -ne 1) {
        throw ("Marker entity changed across the run; expected one payload, observed " +
               "$($distinctPayloads.Count):`n" + ($distinctPayloads -join "`n"))
    }

    $markerFields = @{}
    foreach ($pair in ($distinctPayloads[0] -split ';')) {
        if ($pair -match '^(?<Key>[A-Za-z0-9_]+)=(?<Value>.*)$') {
            $markerFields[$Matches.Key] = $Matches.Value
        }
    }
    foreach ($required in @('worldId', 'entityWorld', 'entityIndex', 'entityGeneration', 'alive')) {
        if (-not $markerFields.ContainsKey($required)) {
            throw "Marker payload is missing the '$required' field: $($distinctPayloads[0])"
        }
    }
    if ([string]$markerFields['alive'] -ne '1') {
        throw 'Marker entity did not report alive across the reload.'
    }
    if ([uint32]$markerFields['entityGeneration'] -eq 0 -or [uint32]$markerFields['entityWorld'] -eq 0) {
        throw "Marker entity identity is invalid: $($distinctPayloads[0])"
    }
    # The identity's world tag must be the low 32 bits of the World that issued
    # it -- proof the surviving handle still names this World's entity.
    $expectedWorldTag = [uint32]([uint64]$markerFields['worldId'] -band 0xFFFFFFFF)
    if ([uint32]$markerFields['entityWorld'] -ne $expectedWorldTag) {
        throw ("Marker entity world tag $($markerFields['entityWorld']) does not match " +
               "the issuing WorldId $($markerFields['worldId']).")
    }

    # --- Drawn item set and placements across surface generations (006, US5/SC-007) ---
    # The Sandbox reports both drawable entities' identities and world
    # placements in one payload; byte-identical samples spanning every surface
    # generation prove the drawn set and its placements survived each
    # replacement, not merely the marker entity.
    $sceneSamples = @(@(Get-PropertyValue -Object $document -Name 'gameDiagnostics') |
        Where-Object { $_ -and [string]$_.stage -ieq 'Sandbox.SceneEntities' })
    if ($sceneSamples.Count -lt 2) {
        throw "Expected at least two drawn-scene samples to compare across reloads; observed $($sceneSamples.Count)."
    }
    $sceneSurfaceGenerations = @($sceneSamples | ForEach-Object { [uint64]$_.surfaceGeneration } |
        Sort-Object -Unique)
    if ($sceneSurfaceGenerations.Count -lt 2) {
        throw 'Drawn-scene samples never spanned a surface replacement; survival was not measured.'
    }
    $distinctScenePayloads = @($sceneSamples | ForEach-Object { [string]$_.message } | Sort-Object -Unique)
    if ($distinctScenePayloads.Count -ne 1) {
        throw ("Drawn scene changed across surface generations; expected one payload, observed " +
               "$($distinctScenePayloads.Count):`n" + ($distinctScenePayloads -join "`n"))
    }
    if ($distinctScenePayloads[0] -notmatch 'firstDrawable=1' -or
        $distinctScenePayloads[0] -notmatch 'secondDrawable=1') {
        throw "Drawn-scene payload does not report both entities drawable: $($distinctScenePayloads[0])"
    }

    # --- The overlap is depth-resolved, not coplanar (007, US1/US4) ---
    # The payload the samples above compare byte-for-byte is only worth
    # comparing if the scene it describes actually exercises depth. Two items
    # at the same view depth would make every assertion here pass while proving
    # nothing about occlusion (007 research risk 2), so the distinctness is
    # asserted rather than assumed. Which item is nearer, and why, is recorded
    # in specs/007-depth-reverse-z/windows-visual-reference.md.
    $sceneFields = @{}
    foreach ($pair in ($distinctScenePayloads[0] -split ';')) {
        if ($pair -match '^(?<Key>[A-Za-z0-9_]+)=(?<Value>.*)$') {
            $sceneFields[$Matches.Key] = $Matches.Value
        }
    }
    foreach ($required in @('fz', 'sz')) {
        if (-not $sceneFields.ContainsKey($required)) {
            throw "Drawn-scene payload is missing the '$required' depth field: $($distinctScenePayloads[0])"
        }
    }
    $firstDepth = [double]$sceneFields['fz']
    $secondDepth = [double]$sceneFields['sz']
    if ($firstDepth -eq $secondDepth) {
        throw ("Drawn items are coplanar at view depth $firstDepth; the depth-resolved overlap " +
               'this run is meant to exercise would be decided by description order instead.')
    }
    $nearerDrawable = if ($firstDepth -lt $secondDepth) { 'first' } else { 'second' }

    # --- Live rendering resources do not grow across generations (006, SC-007) ---
    # Renderer surface resources (the pipeline) are created and destroyed 1:1
    # with the engine's surface load/unload -- pinned by
    # RenderSurfaceLifecycleTests and SceneRendererTests -- so walking the
    # host's surface events in order, the number of live surfaces must never
    # exceed one: every generation's resources are torn down before the next
    # generation's are created, across every cycle of the run.
    #
    # Since 007 the surface's depth target is one of those resources: it is
    # created inside LoadRenderSurface and destroyed inside UnloadRenderSurface,
    # so it is covered by exactly this accounting rather than by a separate
    # count that could drift from it (007 research risk 1). A depth target
    # leaked per generation would show here as surfaces accumulating.
    $liveSurfaces = 0
    $maxLiveSurfaces = 0
    $surfaceLoads = 0
    foreach ($event in $events) {
        if ([string]$event.outcome -ine 'Success') { continue }
        if ([string]$event.stage -ieq 'LoadRenderSurface') {
            ++$liveSurfaces
            ++$surfaceLoads
            if ($liveSurfaces -gt $maxLiveSurfaces) { $maxLiveSurfaces = $liveSurfaces }
        } elseif ([string]$event.stage -ieq 'UnloadRenderSurface') {
            --$liveSurfaces
        }
    }
    if ($maxLiveSurfaces -gt 1) {
        throw "Surface resources accumulated: $maxLiveSurfaces were live at once."
    }
    if ($surfaceLoads -lt $CycleCount) {
        throw "Expected at least $CycleCount surface loads; observed $surfaceLoads."
    }
    # Every generation that was loaded was also unloaded: the run ends owing
    # nothing, so no generation's resources -- the depth target included --
    # outlived the generation that created them.
    if ($liveSurfaces -ne 0) {
        throw "The run ended with $liveSurfaces surface generation(s) still live; every load must be unloaded."
    }

    # Final shutdown still destroys the World with its entities.
    $worldCloses = @($events | Where-Object { [string]$_.stage -ieq 'world.close' })
    if ($worldCloses.Count -eq 0) {
        throw 'Lifecycle report contains no world.close event; final shutdown did not report World destruction.'
    }
    if ([uint64]$worldCloses[-1].worldId -ne [uint64]$markerFields['worldId']) {
        throw ("Closed World $($worldCloses[-1].worldId) is not the World that issued the marker " +
               "entity ($($markerFields['worldId'])).")
    }

    $lastResizeLoad = $resizeLoads[-1]
    $lastGeneration = [uint64]$lastResizeLoad.surfaceGeneration
    $lastLoadIndex = [Array]::IndexOf($events, $lastResizeLoad)
    $resumed = $false
    for ($index = $lastLoadIndex + 1; $index -lt $events.Count; ++$index) {
        if ([string]$events[$index].stage -ieq 'RenderFrame' -and
            [uint64]$events[$index].surfaceGeneration -eq $lastGeneration -and
            [string]$events[$index].outcome -ieq 'Success') {
            $resumed = $true
            break
        }
    }
    if (-not $resumed) { throw "Rendering did not resume on final surface generation $lastGeneration." }

    return [pscustomobject]@{
        CyclesRequested = $CycleCount
        ResizeUnloads = $resizeUnloads.Count
        ResizeLoads = $resizeLoads.Count
        SessionGeneration = $sessionGenerations[0]
        FinalSurfaceGeneration = $lastGeneration
        LifecycleReport = $Path
        MarkerSamples = $markers.Count
        MarkerSurfaceGenerations = $markerSurfaceGenerations.Count
        MarkerEntity = ("{0}:{1}:{2}" -f $markerFields['entityWorld'], $markerFields['entityIndex'],
            $markerFields['entityGeneration'])
        SceneSamples = $sceneSamples.Count
        SceneSurfaceGenerations = $sceneSurfaceGenerations.Count
        MaxLiveSurfaces = $maxLiveSurfaces
        SurfaceLoads = $surfaceLoads
        NearerDrawable = $nearerDrawable
        FirstDrawableDepth = $firstDepth
        SecondDrawableDepth = $secondDepth
    }
}

if (-not $ValidateOnly) {
    if (-not $SkipBuild) { Invoke-AutomationBuild }
    if (-not (Test-Path -LiteralPath $ExecutablePath -PathType Leaf)) {
        throw "Automation executable was not found: $ExecutablePath"
    }

    if (-not ('JetEngineReloadWindow' -as [type])) {
        Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class JetEngineReloadWindow {
    [DllImport("user32.dll", SetLastError=true)]
    public static extern bool SetWindowPos(IntPtr hWnd, IntPtr after, int x, int y,
        int width, int height, uint flags);
    [DllImport("user32.dll")]
    public static extern bool ShowWindow(IntPtr hWnd, int command);
    [DllImport("user32.dll")]
    public static extern bool IsIconic(IntPtr hWnd);
    [DllImport("user32.dll", SetLastError=true)]
    public static extern bool PostMessage(IntPtr hWnd, uint message, IntPtr wParam, IntPtr lParam);
}
'@
    }

    Remove-Item -LiteralPath $LifecycleReportPath -Force -ErrorAction SilentlyContinue
    $process = Start-Process -FilePath $ExecutablePath -WorkingDirectory $stagedDirectory -PassThru
    $timer = [Diagnostics.Stopwatch]::StartNew()
    try {
        $window = [IntPtr]::Zero
        while ($window -eq [IntPtr]::Zero -and $timer.Elapsed.TotalSeconds -lt $TimeoutSeconds) {
            if ($process.HasExited) { throw "JetEngine exited early with code $($process.ExitCode)." }
            $process.Refresh()
            $window = $process.MainWindowHandle
            if ($window -eq [IntPtr]::Zero) { Start-Sleep -Milliseconds 100 }
        }
        if ($window -eq [IntPtr]::Zero) { throw 'Timed out waiting for the JetEngine window.' }

        # Three representative window sizes; longer stress runs reuse them.
        $sizes = @(
            @{ Width = 960; Height = 540 },
            @{ Width = 1280; Height = 720 },
            @{ Width = 1024; Height = 768 }
        )
        for ($cycle = 0; $cycle -lt $CycleCount; ++$cycle) {
            $size = $sizes[$cycle % $sizes.Count]
            $width = $size.Width
            $height = $size.Height
            if (-not [JetEngineReloadWindow]::SetWindowPos($window, [IntPtr]::Zero, 0, 0,
                    $width, $height, 0x0002 -bor 0x0004)) {
                throw "SetWindowPos failed during cycle $($cycle + 1)."
            }
            Start-Sleep -Milliseconds 250
            [void][JetEngineReloadWindow]::ShowWindow($window, 6)  # SW_MINIMIZE: zero drawable extent
            Start-Sleep -Milliseconds 250
            [void][JetEngineReloadWindow]::ShowWindow($window, 9)  # SW_RESTORE
            Start-Sleep -Milliseconds 350
            if ($process.HasExited) { throw "JetEngine exited during cycle $($cycle + 1)." }
        }

        [void][JetEngineReloadWindow]::PostMessage($window, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)
        $remainingMilliseconds = [Math]::Max(1000, [int](($TimeoutSeconds - $timer.Elapsed.TotalSeconds) * 1000))
        if (-not $process.WaitForExit($remainingMilliseconds)) { throw 'JetEngine did not exit after WM_CLOSE.' }
        if ($process.ExitCode -ne 0) { throw "JetEngine exited with code $($process.ExitCode)." }
    } finally {
        if (-not $process.HasExited) { Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue }
        $process.Dispose()
    }
}

$result = Assert-ReloadReport -Path $LifecycleReportPath
Write-Host ("[PASS] {0} scripted cycles preserved session {1}; final surface generation {2}." -f `
    $CycleCount, $result.SessionGeneration, $result.FinalSurfaceGeneration)
Write-Host ("[PASS] Marker entity {0} unchanged across {1} samples spanning {2} surface generations." -f `
    $result.MarkerEntity, $result.MarkerSamples, $result.MarkerSurfaceGenerations)
Write-Host ("[PASS] Drawn scene unchanged across {0} samples spanning {1} surface generations." -f `
    $result.SceneSamples, $result.SceneSurfaceGenerations)
Write-Host (("[PASS] At most {0} surface's rendering resources live at once across {1} loads, " +
    "and none outlived the run.") -f $result.MaxLiveSurfaces, $result.SurfaceLoads)
Write-Host ("[PASS] The drawn items overlap at distinct view depths ({0} vs {1}); the {2} drawable is nearer." -f `
    $result.FirstDrawableDepth, $result.SecondDrawableDepth, $result.NearerDrawable)
Write-Output $result
