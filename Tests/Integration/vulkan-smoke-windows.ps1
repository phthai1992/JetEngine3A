[CmdletBinding()]
param(
    [string]$ExecutablePath, [switch]$SkipBuild, [switch]$IncludeFailureInjection,
    [ValidateRange(1, 20)][int]$ResizeCycles = 3, [ValidateRange(15, 300)][int]$TimeoutSeconds = 45
)
Set-StrictMode -Version 3.0
$ErrorActionPreference = 'Stop'
$repoRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
if (-not $ExecutablePath) { $ExecutablePath = Join-Path $repoRoot 'Binaries\Win64\Debug\JetEngineSandbox.exe' }
$ExecutablePath = [IO.Path]::GetFullPath($ExecutablePath)
$stagedDir = Split-Path -Parent $ExecutablePath
$capturePath = Join-Path $stagedDir 'Captures\JetEngineSandbox_triangle.png'
$lifecyclePath = Join-Path $stagedDir 'Lifecycle\entry-lifecycle.json'

function Invoke-DebugBuild {
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $repoRoot 'Scripts\Build\Windows\GenerateJetEngineSolution.ps1')
    if ($LASTEXITCODE -ne 0) { throw "GenerateJetEngineSolution.ps1 failed (exit=$LASTEXITCODE)." }
    $cmd = Get-Command 'msbuild.exe' -ErrorAction SilentlyContinue
    $msbuild = if ($cmd) { $cmd.Source } else {
        & (Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio\Installer\vswhere.exe') `
            -products * -latest -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
    }
    if (-not $msbuild) { throw 'MSBuild was not found.' }
    & $msbuild (Join-Path $repoRoot 'Build\Windows\JetEngine.sln') '/t:JetEngineSandbox' '/p:Configuration=Debug;Platform=x64' '/m' '/nologo' '/v:minimal'
    if ($LASTEXITCODE -ne 0) { throw "MSBuild JetEngineSandbox Debug|x64 failed (exit=$LASTEXITCODE)." }
}

function Assert-NoExistingSandboxProcess {
    $name = [IO.Path]::GetFileNameWithoutExtension($ExecutablePath)
    if (Get-Process -Name $name -ErrorAction SilentlyContinue) { throw "$name is already running. Close it before running vulkan-smoke-windows.ps1." }
}

function Get-PropValue($Obj, [string[]]$Names) {
    foreach ($n in $Names) { $p = $Obj.PSObject.Properties | Where-Object Name -ieq $n | Select-Object -First 1; if ($p) { return $p.Value } }
    return $null
}

function Get-EventLabel($Event) {
    $stage = ([string](Get-PropValue $Event @('stage','name'))).Trim()
    if ([string]::IsNullOrWhiteSpace($stage)) { throw 'Lifecycle event missing stage.' }
    $reason = Get-PropValue $Event @('reason','reloadReason')
    if (-not [string]::IsNullOrWhiteSpace([string]$reason) -and $stage -notmatch '\(') { return '{0}({1})' -f $stage, ([string]$reason).Trim() }
    return $stage
}

function Test-StageMatch([string]$Label, [string]$Expected) {
    if ($Expected -eq 'LoadRenderSurface') { return $Label -imatch '^LoadRenderSurface(?:\(InitialLoad\))?$' }
    if ($Expected -eq 'UnloadRenderSurface(Shutdown)') { return $Label -imatch '^UnloadRenderSurface\(Shutdown\)$' }
    return $Label -ieq $Expected
}

function Assert-FreshFile([string]$Path, [DateTime]$StartedUtc, [string]$Label) {
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) { throw "$Label was not produced: $Path" }
    if ((Get-Item -LiteralPath $Path).LastWriteTimeUtc -lt $StartedUtc.AddSeconds(-2)) { throw "$Label is stale: $Path" }
}

function Assert-Pass1Lifecycle([string]$Path) {
    $doc = Get-Content -Raw -LiteralPath $Path | ConvertFrom-Json
    if ($doc.PSObject.Properties['diagnosticsInconclusive'] -and $doc.diagnosticsInconclusive) { throw 'Pass 1 lifecycle evidence is Inconclusive.' }
    $events = @(Get-PropValue $doc @('events','lifecycleEvents'))
    if ($events.Count -eq 0) { throw 'Pass 1 lifecycle report contains no events.' }
    foreach ($e in $events) { if ([string](Get-PropValue $e @('outcome')) -ieq 'Failure') { throw "Pass 1 Failure event: $(Get-EventLabel $e)" } }

    $labels = @($events | ForEach-Object { Get-EventLabel $_ })
    $required = @('Initialize','LoadRenderSurface','Tick','RenderFrame','BeginShutdown','UnloadRenderSurface(Shutdown)','FinalizeShutdown')
    $indices = @{}
    foreach ($stage in $required) {
        $idx = -1; for ($i = 0; $i -lt $labels.Count; ++$i) { if (Test-StageMatch $labels[$i] $stage) { $idx = $i; break } }
        if ($idx -lt 0) { throw "Pass 1 lifecycle missing '$stage'." }
        $indices[$stage] = $idx
    }
    for ($i = 1; $i -lt $required.Count; ++$i) {
        if ($indices[$required[$i - 1]] -ge $indices[$required[$i]]) { throw "Pass 1 order invalid: '$($required[$i - 1])' must precede '$($required[$i])'." }
    }
    foreach ($singleton in @('Initialize','LoadRenderSurface','BeginShutdown','UnloadRenderSurface(Shutdown)','FinalizeShutdown')) {
        $count = @($labels | Where-Object { Test-StageMatch $_ $singleton }).Count
        if ($count -ne 1) { throw "Pass 1 stage '$singleton' must occur once; observed $count." }
    }
    $startupMs = Get-PropValue $doc @('firstTrianglePresentationMs','startupMs')
    if ($null -eq $startupMs -or [long]$startupMs -lt 0 -or [long]$startupMs -gt 5000) { throw "Pass 1 firstTrianglePresentationMs out of [0,5000]: '$startupMs'." }
    return [pscustomobject]@{ Events = $events.Count; StartupMs = [long]$startupMs }
}

function Assert-RenderedCapture([string]$Path) {
    $bytes = [IO.File]::ReadAllBytes($Path)
    $sig = [byte[]](137,80,78,71,13,10,26,10)
    if ($bytes.Length -lt 33 -or [Text.Encoding]::ASCII.GetString($bytes,12,4) -ne 'IHDR') { throw 'Invalid PNG capture.' }
    for ($i = 0; $i -lt 8; ++$i) { if ($bytes[$i] -ne $sig[$i]) { throw 'Invalid PNG signature.' } }
    $width = [uint32](([uint32]$bytes[16] * 16777216) + ([uint32]$bytes[17] * 65536) + ([uint32]$bytes[18] * 256) + [uint32]$bytes[19])
    $height = [uint32](([uint32]$bytes[20] * 16777216) + ([uint32]$bytes[21] * 65536) + ([uint32]$bytes[22] * 256) + [uint32]$bytes[23])
    if ($width -ne 1280 -or $height -ne 720 -or $bytes[24] -ne 8 -or $bytes[25] -notin @(2,6)) { throw "Capture must be 1280x720 8-bit RGB/RGBA PNG; observed ${width}x${height} depth=$($bytes[24]) type=$($bytes[25])." }

    Add-Type -AssemblyName System.Drawing
    $source = $null; $bitmap = $null; $graphics = $null; $bits = $null
    try {
        $source = [System.Drawing.Image]::FromFile($Path)
        $fmt = [System.Drawing.Imaging.PixelFormat]::Format32bppArgb
        $bitmap = [System.Drawing.Bitmap]::new(1280, 720, $fmt)
        $graphics = [System.Drawing.Graphics]::FromImage($bitmap); $graphics.DrawImageUnscaled($source, 0, 0); $graphics.Dispose(); $graphics = $null
        $bits = $bitmap.LockBits([System.Drawing.Rectangle]::new(0,0,1280,720), [System.Drawing.Imaging.ImageLockMode]::ReadOnly, $fmt)
        $stride = [Math]::Abs($bits.Stride); $pixels = [byte[]]::new($stride * 720)
        [Runtime.InteropServices.Marshal]::Copy($bits.Scan0, $pixels, 0, $pixels.Length)
        $bgOff = $(if ($bits.Stride -ge 0) { 4 * $stride } else { 715 * $stride }) + 16
        $bgB = [int]$pixels[$bgOff]; $bgG = [int]$pixels[$bgOff + 1]; $bgR = [int]$pixels[$bgOff + 2]
        $nonBg = 0; $buckets = [System.Collections.Generic.HashSet[int]]::new()
        for ($y = 90; $y -lt 630; ++$y) {
            $row = if ($bits.Stride -ge 0) { $y * $stride } else { (719 - $y) * $stride }
            for ($x = 160; $x -lt 1120; ++$x) {
                $off = $row + ($x * 4)
                $b = [int]$pixels[$off]; $g = [int]$pixels[$off + 1]; $r = [int]$pixels[$off + 2]
                if (([Math]::Abs($r - $bgR) + [Math]::Abs($g - $bgG) + [Math]::Abs($b - $bgB)) -gt 24) {
                    ++$nonBg; [void]$buckets.Add((($r -shr 5) -shl 6) -bor (($g -shr 5) -shl 3) -bor ($b -shr 5))
                }
            }
        }
        if ($nonBg -lt 1024 -or $buckets.Count -lt 2) { throw "Capture predicate failed: nonBg=$nonBg buckets=$($buckets.Count) bg=$bgR,$bgG,$bgB." }
        return [pscustomobject]@{ Width = $width; Height = $height; NonBgPixels = $nonBg; ColorBuckets = $buckets.Count }
    } finally {
        if ($bits -and $bitmap) { $bitmap.UnlockBits($bits) }
        if ($graphics) { $graphics.Dispose() }; if ($bitmap) { $bitmap.Dispose() }; if ($source) { $source.Dispose() }
    }
}

function Invoke-Pass1AutomationAndProbes {
    Assert-NoExistingSandboxProcess
    $stdoutPath = Join-Path ([IO.Path]::GetTempPath()) ("JetEngine-vulkan-p1-{0}.out.log" -f [Guid]::NewGuid())
    $stderrPath = Join-Path ([IO.Path]::GetTempPath()) ("JetEngine-vulkan-p1-{0}.err.log" -f [Guid]::NewGuid())
    $prevGpuProbe = [Environment]::GetEnvironmentVariable('JETENGINE_GPU_PROBE', 'Process')
    $startedUtc = [DateTime]::UtcNow; $process = $null
    try {
        [Environment]::SetEnvironmentVariable('JETENGINE_GPU_PROBE', '1', 'Process')
        $process = Start-Process -FilePath $ExecutablePath -ArgumentList '--automation --capture-triangle' -WorkingDirectory $stagedDir -RedirectStandardOutput $stdoutPath -RedirectStandardError $stderrPath -NoNewWindow -PassThru
        $null = $process.Handle
        if (-not $process.WaitForExit($TimeoutSeconds * 1000)) { Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue; throw "Pass 1 timed out after ${TimeoutSeconds}s." }
        $process.WaitForExit()
        $stdout = if (Test-Path -LiteralPath $stdoutPath) { Get-Content -Raw -LiteralPath $stdoutPath } else { '' }
        $stderr = if (Test-Path -LiteralPath $stderrPath) { Get-Content -Raw -LiteralPath $stderrPath } else { '' }
        if ([int]$process.ExitCode -ne 0) { throw "Pass 1 exited $($process.ExitCode).`nSTDOUT:`n$stdout`nSTDERR:`n$stderr" }
        $lifeMatch = [regex]::Match($stdout, 'JetEngineGpuLifetimeProbe outcome=Success;epoch=(\d+)')
        $uploadMatch = [regex]::Match($stdout, 'JetEngineGpuUploadProbe outcome=Success;epoch=(\d+)')
        if (-not $lifeMatch.Success -or [uint64]$lifeMatch.Groups[1].Value -eq 0) { throw "Pass 1 missing JetEngineGpuLifetimeProbe.`nSTDOUT:`n$stdout" }
        if (-not $uploadMatch.Success -or [uint64]$uploadMatch.Groups[1].Value -eq 0) { throw "Pass 1 missing JetEngineGpuUploadProbe.`nSTDOUT:`n$stdout" }
        Assert-FreshFile $lifecyclePath $startedUtc 'Lifecycle report'
        Assert-FreshFile $capturePath $startedUtc 'Screenshot capture'
        $lifecycle = Assert-Pass1Lifecycle $lifecyclePath
        $capture = Assert-RenderedCapture $capturePath
        Write-Host ("[PASS] Pass 1 (Vulkan Boot + Probes + Capture): lifetimeEpoch={0}, uploadEpoch={1}, firstPresent={2}ms, renderedPixels={3} (buckets={4})" -f $lifeMatch.Groups[1].Value, $uploadMatch.Groups[1].Value, $lifecycle.StartupMs, $capture.NonBgPixels, $capture.ColorBuckets) -ForegroundColor Green
        return [pscustomobject]@{ LifetimeEpoch = [uint64]$lifeMatch.Groups[1].Value; UploadEpoch = [uint64]$uploadMatch.Groups[1].Value; StartupMs = $lifecycle.StartupMs; RenderedPixels = $capture.NonBgPixels; CapturePath = $capturePath }
    } finally {
        [Environment]::SetEnvironmentVariable('JETENGINE_GPU_PROBE', $prevGpuProbe, 'Process')
        Remove-Item -LiteralPath $stdoutPath, $stderrPath -Force -ErrorAction SilentlyContinue
        if ($process) { if (-not $process.HasExited) { Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue }; $process.Dispose() }
    }
}

function Invoke-Pass2SurfaceReload {
    Assert-NoExistingSandboxProcess
    if (-not ('JetEngineVulkanSmokeWindow' -as [type])) {
        Add-Type -TypeDefinition @'
using System; using System.Runtime.InteropServices; using System.Text;
public static class JetEngineVulkanSmokeWindow {
    public delegate bool EnumWindowsProc(IntPtr hWnd, IntPtr lParam);
    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumWindowsProc lpEnumFunc, IntPtr lParam);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint processId);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetClassNameW(IntPtr hWnd, StringBuilder lpClassName, int nMaxCount);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr hWnd);
    [DllImport("user32.dll", SetLastError=true)] public static extern bool SetWindowPos(IntPtr hWnd, IntPtr after, int x, int y, int width, int height, uint flags);
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr hWnd, int command);
    [DllImport("user32.dll", SetLastError=true)] public static extern bool PostMessage(IntPtr hWnd, uint message, IntPtr wParam, IntPtr lParam);
    public static IntPtr FindJetWindow(int pid) {
        IntPtr found = IntPtr.Zero;
        EnumWindows((hWnd, lParam) => {
            uint winPid = 0; GetWindowThreadProcessId(hWnd, out winPid);
            if ((int)winPid != pid || !IsWindowVisible(hWnd)) return true;
            var cls = new StringBuilder(128); GetClassNameW(hWnd, cls, cls.Capacity);
            if (cls.ToString() == "JetEngine.Platform.Win32Window") { found = hWnd; return false; }
            return true;
        }, IntPtr.Zero);
        return found;
    }
}
'@
    }
    Remove-Item -LiteralPath $lifecyclePath -Force -ErrorAction SilentlyContinue
    $startedUtc = [DateTime]::UtcNow
    $process = Start-Process -FilePath $ExecutablePath -WorkingDirectory $stagedDir -PassThru
    $null = $process.Handle; $timer = [Diagnostics.Stopwatch]::StartNew()
    try {
        $window = [IntPtr]::Zero
        while ($window -eq [IntPtr]::Zero -and $timer.Elapsed.TotalSeconds -lt $TimeoutSeconds) {
            if ($process.HasExited) { throw "Pass 2 exited early ($($process.ExitCode))." }
            $window = [JetEngineVulkanSmokeWindow]::FindJetWindow($process.Id)
            if ($window -eq [IntPtr]::Zero) { Start-Sleep -Milliseconds 100 }
        }
        if ($window -eq [IntPtr]::Zero) { throw 'Pass 2 timed out waiting for JetEngine.Platform.Win32Window HWND.' }
        $sizes = @(@{ Width = 960; Height = 540 }, @{ Width = 1280; Height = 720 }, @{ Width = 1024; Height = 768 })
        for ($cycle = 0; $cycle -lt $ResizeCycles; ++$cycle) {
            $sz = $sizes[$cycle % $sizes.Count]
            if (-not [JetEngineVulkanSmokeWindow]::SetWindowPos($window, [IntPtr]::Zero, 0, 0, $sz.Width, $sz.Height, 0x0006)) { throw "Pass 2 SetWindowPos failed on cycle $($cycle + 1)." }
            Start-Sleep -Milliseconds 250; [void][JetEngineVulkanSmokeWindow]::ShowWindow($window, 6)
            Start-Sleep -Milliseconds 250; [void][JetEngineVulkanSmokeWindow]::ShowWindow($window, 9)
            Start-Sleep -Milliseconds 350
            if ($process.HasExited) { throw "Pass 2 exited during cycle $($cycle + 1)." }
        }
        [void][JetEngineVulkanSmokeWindow]::PostMessage($window, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)
        if (-not $process.WaitForExit([Math]::Max(2000, [int](($TimeoutSeconds - $timer.Elapsed.TotalSeconds) * 1000)))) { throw 'Pass 2 did not exit after WM_CLOSE.' }
        $process.WaitForExit()
        if ([int]$process.ExitCode -ne 0) { throw "Pass 2 exited with code $($process.ExitCode)." }
    } finally {
        if ($process) { if (-not $process.HasExited) { Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue }; $process.Dispose() }
    }

    Assert-FreshFile $lifecyclePath $startedUtc 'Pass 2 lifecycle report'
    $doc = Get-Content -Raw -LiteralPath $lifecyclePath | ConvertFrom-Json
    if ($doc.PSObject.Properties['diagnosticsInconclusive'] -and $doc.diagnosticsInconclusive) { throw 'Pass 2 lifecycle evidence is Inconclusive.' }
    $events = @(Get-PropValue $doc @('events','lifecycleEvents'))
    if ($events.Count -eq 0 -or @($events | Where-Object { [string]$_.outcome -ieq 'Failure' }).Count -ne 0) { throw 'Pass 2 report empty or contains Failure events.' }
    $sessions = @($events | ForEach-Object { [uint64]$_.sessionGeneration } | Where-Object { $_ -gt 0 } | Sort-Object -Unique)
    if ($sessions.Count -ne 1) { throw "Pass 2 must preserve 1 sessionGeneration; observed: $($sessions -join ', ')." }
    $resizeUnloads = @($events | Where-Object { [string]$_.stage -ieq 'UnloadRenderSurface' -and [string]$_.reason -ieq 'Resize' })
    $resizeLoads = @($events | Where-Object { [string]$_.stage -ieq 'LoadRenderSurface' -and [string]$_.reason -ieq 'Resize' })
    if ($resizeUnloads.Count -lt $ResizeCycles -or $resizeLoads.Count -lt $ResizeCycles) { throw "Pass 2 expected >= $ResizeCycles resize pairs; observed $($resizeUnloads.Count)/$($resizeLoads.Count)." }
    $prevGen = [uint64]0
    foreach ($load in @($events | Where-Object { [string]$_.stage -ieq 'LoadRenderSurface' })) {
        $gen = [uint64]$load.surfaceGeneration; if ($gen -le $prevGen) { throw "Pass 2 surfaceGeneration not increasing: $gen <= $prevGen." }; $prevGen = $gen
    }
    $live = 0; $maxLive = 0
    foreach ($e in $events) {
        if ([string]$e.outcome -ine 'Success') { continue }
        if ([string]$e.stage -ieq 'LoadRenderSurface') { ++$live; if ($live -gt $maxLive) { $maxLive = $live } }
        elseif ([string]$e.stage -ieq 'UnloadRenderSurface') { --$live }
    }
    if ($maxLive -gt 1 -or $live -ne 0) { throw "Pass 2 surface accounting invalid: maxLive=$maxLive finalLive=$live." }
    $lastLoad = $resizeLoads[-1]; $finalGen = [uint64]$lastLoad.surfaceGeneration; $resumed = $false
    for ($i = [Array]::IndexOf($events, $lastLoad) + 1; $i -lt $events.Count; ++$i) {
        if ([string]$events[$i].stage -ieq 'RenderFrame' -and [uint64]$events[$i].surfaceGeneration -eq $finalGen -and [string]$events[$i].outcome -ieq 'Success') { $resumed = $true; break }
    }
    if (-not $resumed) { throw "Pass 2 RenderFrame did not resume on final surfaceGeneration $finalGen." }
    if (@($events | Where-Object { [string]$_.stage -ieq 'world.close' }).Count -eq 0) { throw 'Pass 2 missing world.close event.' }
    Write-Host ("[PASS] Pass 2 (Resize/Minimize/Restore Reload): cycles={0}, resizePairs={1}/{2}, finalSurfaceGen={3}, maxLiveSurfaces={4}" -f $ResizeCycles, $resizeUnloads.Count, $resizeLoads.Count, $finalGen, $maxLive) -ForegroundColor Green
    return [pscustomobject]@{ ResizeUnloads = $resizeUnloads.Count; ResizeLoads = $resizeLoads.Count; FinalSurfaceGeneration = $finalGen; MaxLiveSurfaces = $maxLive }
}

function Invoke-Pass3FailureInjection {
    foreach ($stage in @('initialize', 'load-surface')) {
        Assert-NoExistingSandboxProcess
        $out = Join-Path ([IO.Path]::GetTempPath()) ("JetEngine-vulkan-p3-$stage-{0}.out.log" -f [Guid]::NewGuid())
        $err = Join-Path ([IO.Path]::GetTempPath()) ("JetEngine-vulkan-p3-$stage-{0}.err.log" -f [Guid]::NewGuid())
        $process = $null
        try {
            $process = Start-Process -FilePath $ExecutablePath -ArgumentList "--automation --fail-stage=$stage" -WorkingDirectory $stagedDir -RedirectStandardOutput $out -RedirectStandardError $err -NoNewWindow -PassThru
            $null = $process.Handle
            if (-not $process.WaitForExit($TimeoutSeconds * 1000)) { Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue; throw "Pass 3 (--fail-stage=$stage) hung." }
            $process.WaitForExit()
            if ([int]$process.ExitCode -eq 0) { throw "Pass 3 (--fail-stage=$stage) unexpectedly exited 0." }
            Write-Host ("[PASS] Pass 3 (Failure Injection --fail-stage={0}): clean non-zero teardown (exit={1})" -f $stage, $process.ExitCode) -ForegroundColor Green
        } finally {
            Remove-Item -LiteralPath $out, $err -Force -ErrorAction SilentlyContinue
            if ($process) { if (-not $process.HasExited) { Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue }; $process.Dispose() }
        }
    }
}

if (-not $SkipBuild) { Invoke-DebugBuild }
if (-not (Test-Path -LiteralPath $ExecutablePath -PathType Leaf)) { throw "JetEngineSandbox executable not found: $ExecutablePath" }
$p1 = Invoke-Pass1AutomationAndProbes
$p2 = Invoke-Pass2SurfaceReload
if ($IncludeFailureInjection) { Invoke-Pass3FailureInjection }
Write-Host 'Windows Vulkan live smoke validation passed.' -ForegroundColor Green
Write-Output ([pscustomobject]@{ Executable = $ExecutablePath; Pass1 = $p1; Pass2 = $p2; FailureInject = [bool]$IncludeFailureInjection })
