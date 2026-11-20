[CmdletBinding()]
param(
    [ValidateSet('All', 'Sandbox', 'ContentValidation')][string]$Project = 'All',
    [ValidateSet('Debug', 'Release')][string]$Configuration = 'Debug',
    [ValidateRange(5, 600)][int]$TimeoutSeconds = 180,
    [string]$OutputDirectory,
    [switch]$RunSelfTests
)
$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
. (Join-Path $PSScriptRoot 'MeshModelEvidence.ps1')
if ($RunSelfTests) {
    Test-MeshModelEvidence
    # Verify negative runner/device-selection guards without launching apps
    $relFail = $false
    try { Assert-MeshModelEvidence 'JetEngineGameDiagnostic {"schema":1,"stage":"Sandbox.MeshModelProbe","message":"event=done"}' 'Sandbox' 'Windows' ('A' * 64) $null $null 'Release' | Out-Null } catch { $relFail = $true }
    if (-not $relFail) { throw '[MeshModel.Runner.SelfTest] Release must be rejected.' }
    Write-Host '[PASS] MeshModel Windows runner self-tests passed.'
    return
}

$OutputDirectory = New-MeshModelOutput $root $OutputDirectory 'mesh-model-production-windows'
$report = @{
    SchemaVersion = 1
    Kind = 'MeshModelProduction'
    Platform = 'Windows'
    Project = $Project
    Configuration = $Configuration
    Status = 'Failed'
    Cases = @()
    Limits = @('Host RenderTargetChange reload differs from OS device loss; visual inspection recorded separately; no FPS/hardware claim.')
}

$envKeys = @(
    'JETENGINE_MESH_MODEL_PROBE', 'JETENGINE_MESH_MODEL_HOLD_FOR_CAPTURE',
    'JETENGINE_COMPONENT_PROBE', 'JETENGINE_LEVEL_STREAMING_PROBE', 'JETENGINE_LEVEL_LIFECYCLE_PROBE',
    'JETENGINE_GPU_PROBE', 'JETENGINE_INPUT_TRACE', 'JETENGINE_INPUT_DROP',
    'JETENGINE_LIFECYCLE_ACTION', 'JETENGINE_LIFECYCLE_CONTROL'
)
$savedEnv = @{}
foreach ($k in $envKeys) { $savedEnv[$k] = [Environment]::GetEnvironmentVariable($k, 'Process') }

if (-not ('MeshModelProbeWindow' -as [type])) {
    Add-Type @'
using System; using System.Text; using System.Runtime.InteropServices;
public static class MeshModelProbeWindow {
    delegate bool Visitor(IntPtr w, IntPtr p);
    [DllImport("user32.dll")] static extern bool EnumWindows(Visitor v, IntPtr p);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr w, out uint p);
    [DllImport("user32.dll")] static extern int GetClassName(IntPtr w, StringBuilder n, int c);
    public static IntPtr Find(int pid) {
        IntPtr found = IntPtr.Zero;
        EnumWindows((w, p) => {
            uint owner; GetWindowThreadProcessId(w, out owner);
            var sb = new StringBuilder(128); GetClassName(w, sb, 128);
            if (owner == pid && sb.ToString() == "The Forge") { found = w; return false; }
            return true;
        }, IntPtr.Zero);
        return found;
    }
}
'@
}

$failure = $null
try {
    $report.Source = Get-JetSourceIdentity $root
    if ($Configuration -ne 'Debug') {
        $report.Status = 'Inconclusive'
        throw '[MeshModel.Production.Configuration] Release disables Debug-only mesh-model probe selection; use Debug.'
    }

    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
    $msbuild = & $vswhere -products '*' -latest -find 'MSBuild/**/Bin/MSBuild.exe' | Select-Object -First 1
    if (-not $msbuild) { throw '[MeshModel.Build] MSBuild.exe not found.' }
    $composeScript = Join-Path $root 'Scripts/Build/GenerateProjectComposition.ps1'
    $genSlnScript = Join-Path $root 'Scripts/Build/Windows/GenerateJetEngineSolution.ps1'
    $cookScript = Join-Path $root 'Scripts/Build/CookLevelStreamingContent.ps1'
    $profileHash = (Get-FileHash -LiteralPath (Join-Path $root 'Docs/Validation/resource-budgets.md') -Algorithm SHA256).Hash

    # Back up existing default LevelStreaming composition so post-run cleanup keeps default 9/9/9 receipts pure
    $selRoot = Join-Path $root 'Intermediate/Windows/ProjectSelection/LevelStreaming'
    $bakRoot = Join-Path $OutputDirectory '_default-selection-backup'
    foreach ($proj in @('Sandbox', 'ContentValidation')) {
        $srcSel = Join-Path $selRoot $proj
        if (Test-Path -LiteralPath $srcSel) { Copy-Item -LiteralPath $srcSel -Destination (Join-Path $bakRoot $proj) -Recurse -Force }
    }

    try {
        # Ensure Windows LevelStreaming solution exists
        & $genSlnScript -CompositionProfile LevelStreaming | Out-Null
        if ($LASTEXITCODE -ne 0) { throw '[MeshModel.Build] GenerateJetEngineSolution failed.' }
        $sln = Join-Path $root 'Build/Windows/LevelStreaming/JetEngine.sln'

        $projects = if ($Project -eq 'All') { @('Sandbox', 'ContentValidation') } else { @($Project) }
        foreach ($selected in $projects) {
            $caseDir = New-MeshModelOutput $root (Join-Path $OutputDirectory $selected) 'case'
            $case = @{ Project = $selected; Status = 'Failed'; SurfaceRequested = $false; VisualStatus = 'Pending inspection' }
            $process = $null
            try {
                # 1. Opt-in cook + real zero-constructor checker preflight
                $cookedDir = Join-Path $caseDir 'cooked'
                $receiptPath = Join-Path $caseDir 'codec-receipt.json'
                & $cookScript -Project $selected -Platform Windows -RepositoryRoot $root -OutputDirectory $cookedDir -IncludeOptInModels -VerifyCodec -CodecReceiptPath $receiptPath | Out-Null
                $codecReceipt = Get-Content -Raw $receiptPath | ConvertFrom-Json
                if ($codecReceipt.GameplayConstructors -ne 0) {
                    throw "[MeshModel.Preflight] expected gameplayConstructors=0 for $selected."
                }
                $manifestPath = Join-Path $cookedDir 'manifest.json'
                $manifest = Get-Content -Raw $manifestPath | ConvertFrom-Json

                # 2. Compose opt-in Windows Debug and Automation targets cleanly
                $projSelDir = Join-Path $selRoot $selected
                & $composeScript -Project $selected -OutputDirectory $projSelDir -RepositoryRoot $root -Platform Windows -CompositionProfile LevelStreaming -IncludeOptInModels -VerifyCodec | Out-Null
                $optHdr = Join-Path $projSelDir 'JetEngineProjectSelection.h'
                if (Test-Path -LiteralPath $optHdr) { (Get-Item -LiteralPath $optHdr).LastWriteTimeUtc = [DateTime]::UtcNow }

                foreach ($cfg in @('Debug', 'Automation')) {
                    $buildLog = Join-Path $caseDir "msbuild-$cfg.log"
                    $oldEap = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
                    try {
                        $bOut = (& $msbuild $sln '/m' "/p:Configuration=$cfg;Platform=x64" "/t:JetEngine$selected" '/p:SkipRuntimeStaging=true' '/nologo' '/v:minimal' 2>&1 | Out-String)
                        $bCode = $LASTEXITCODE
                    } finally { $ErrorActionPreference = $oldEap }
                    [IO.File]::WriteAllText($buildLog, $bOut)
                    if ($bCode -ne 0) { throw "[MeshModel.Build] MSBuild $cfg JetEngine$selected failed (exit=$bCode)." }
                }

                # 3. Isolate & launch Debug runtime for 100-cycle + SurfaceReload + Drain + Certified Shutdown
                $binDebug = Join-Path $root 'Binaries/Win64/LevelStreaming/Debug'
                $runtimeDebug = Join-Path $caseDir 'runtime-debug'
                New-Item -ItemType Directory -Force -Path $runtimeDebug | Out-Null
                Get-ChildItem -LiteralPath $binDebug -File | Where-Object { $_.Extension -eq '.dll' -or $_.Name -in @("JetEngine$selected.exe", 'gpu.data', 'PathStatement.txt') } | Copy-Item -Destination $runtimeDebug -Force
                foreach ($sub in @('CompiledShaders', 'Content')) {
                    $sp = Join-Path $binDebug $sub
                    if (Test-Path -LiteralPath $sp) { Copy-Item -LiteralPath $sp -Destination (Join-Path $runtimeDebug $sub) -Recurse -Force }
                }
                Copy-Item -LiteralPath $cookedDir -Destination (Join-Path $runtimeDebug 'Cooked') -Recurse -Force

                $exeDebug = Join-Path $runtimeDebug "JetEngine$selected.exe"
                $controlDebug = Join-Path $caseDir 'debug-control.txt'
                [IO.File]::WriteAllText($controlDebug, '')
                $logDebug = Join-Path $caseDir 'debug-stdout.log'
                $errDebug = Join-Path $caseDir 'debug-stderr.log'

                [Environment]::SetEnvironmentVariable('JETENGINE_MESH_MODEL_PROBE', '1', 'Process')
                [Environment]::SetEnvironmentVariable('JETENGINE_MESH_MODEL_HOLD_FOR_CAPTURE', '0', 'Process')
                [Environment]::SetEnvironmentVariable('JETENGINE_COMPONENT_PROBE', '0', 'Process')
                [Environment]::SetEnvironmentVariable('JETENGINE_LEVEL_STREAMING_PROBE', '0', 'Process')
                [Environment]::SetEnvironmentVariable('JETENGINE_LEVEL_LIFECYCLE_PROBE', '0', 'Process')
                [Environment]::SetEnvironmentVariable('JETENGINE_GPU_PROBE', '1', 'Process')
                [Environment]::SetEnvironmentVariable('JETENGINE_INPUT_TRACE', '1', 'Process')
                [Environment]::SetEnvironmentVariable('JETENGINE_INPUT_DROP', '0', 'Process')
                [Environment]::SetEnvironmentVariable('JETENGINE_LIFECYCLE_ACTION', '', 'Process')
                [Environment]::SetEnvironmentVariable('JETENGINE_LIFECYCLE_CONTROL', $controlDebug, 'Process')

                $process = Start-Process -FilePath $exeDebug -WorkingDirectory $runtimeDebug -WindowStyle Hidden -PassThru -RedirectStandardOutput $logDebug -RedirectStandardError $errDebug
                $null = $process.Handle
                $timer = [Diagnostics.Stopwatch]::StartNew()
                $done = $false; $surfReq = $false
                try {
                    do {
                        if ($process.HasExited) {
                            $tail = Read-MeshModelLog $logDebug
                            throw "[MeshModel.Process] $selected Debug exited early (code=$($process.ExitCode)):`n$($tail.Substring([Math]::Max(0,$tail.Length-1500)))"
                        }
                        $text = Read-MeshModelLog $logDebug
                        if ($text -match 'Fatal signal|FATAL EXCEPTION|;stage=Play\.Failure') {
                            throw "[MeshModel.Process] runtime failure detected in $selected Debug log."
                        }
                        if (-not $surfReq -and $text -match 'event=need_surface;') {
                            $win = [MeshModelProbeWindow]::Find($process.Id)
                            if ($win -eq [IntPtr]::Zero) { throw '[MeshModel.Surface] Debug window handle unavailable.' }
                            [IO.File]::WriteAllText($controlDebug, ('surface:' + ([guid]::NewGuid().ToString('N'))))
                            $surfReq = $true; $case.SurfaceRequested = $true
                        }
                        if ($text -match 'event=done;cycles=100;' -and $surfReq) { $done = $true; break }
                        Start-Sleep -Milliseconds 100
                    } while ($timer.Elapsed.TotalSeconds -lt $TimeoutSeconds)
                    if (-not $done -or -not $surfReq) { throw "[MeshModel.Timeout] $selected Debug probe timed out." }
                    [IO.File]::WriteAllText($controlDebug, ('quit:' + ([guid]::NewGuid().ToString('N'))))
                    if (-not $process.WaitForExit(15000)) { throw "[MeshModel.Shutdown] $selected graceful quit timed out." }
                    $process.Refresh()
                    if ($process.ExitCode -ne 0) { throw "[MeshModel.Shutdown] $selected Debug exited code $($process.ExitCode)." }
                } finally {
                    if ($process -and -not $process.HasExited) { $process.Kill(); $process.WaitForExit() }
                    if ($process) { $process.Dispose(); $process = $null }
                }

                $finalLog = Read-MeshModelLog $logDebug
                $lifecyclePath = Join-Path $runtimeDebug 'Lifecycle/entry-lifecycle.json'
                if (-not (Test-Path -LiteralPath $lifecyclePath -PathType Leaf)) {
                    throw '[MeshModel.Evidence.Loss] entry-lifecycle.json missing.'
                }
                $lifecycleExport = Get-Content -Raw $lifecyclePath | ConvertFrom-Json
                $observed = Assert-MeshModelEvidence $finalLog $selected 'Windows' $profileHash $manifest $lifecycleExport 'Debug'

                # 4. Run app-bound Automation capture right on visual_ready (all 12 instances visible on swapchain!)
                $binAuto = Join-Path $root 'Binaries/Win64/LevelStreaming/Automation'
                $runtimeAuto = Join-Path $caseDir 'runtime-capture'
                New-Item -ItemType Directory -Force -Path $runtimeAuto | Out-Null
                Get-ChildItem -LiteralPath $binAuto -File | Where-Object { $_.Extension -eq '.dll' -or $_.Name -in @("JetEngine$selected.exe", 'gpu.data', 'PathStatement.txt') } | Copy-Item -Destination $runtimeAuto -Force
                foreach ($sub in @('CompiledShaders', 'Content')) {
                    $sp = Join-Path $binAuto $sub
                    if (Test-Path -LiteralPath $sp) { Copy-Item -LiteralPath $sp -Destination (Join-Path $runtimeAuto $sub) -Recurse -Force }
                }
                $autoScriptsDst = Join-Path $runtimeAuto 'Content/Scripts'
                New-Item -ItemType Directory -Force -Path $autoScriptsDst | Out-Null
                Copy-Item -Path (Join-Path $root 'Engine/Foundation/TheForge/Common_3/Scripts/*.lua') -Destination $autoScriptsDst -Force
                Copy-Item -LiteralPath $cookedDir -Destination (Join-Path $runtimeAuto 'Cooked') -Recurse -Force
                $exeAuto = Join-Path $runtimeAuto "JetEngine$selected.exe"
                $ctrlAuto = Join-Path $caseDir 'capture-control.txt'
                [IO.File]::WriteAllText($ctrlAuto, '')
                $logAuto = Join-Path $caseDir 'capture-stdout.log'
                $errAuto = Join-Path $caseDir 'capture-stderr.log'
                [Environment]::SetEnvironmentVariable('JETENGINE_MESH_MODEL_HOLD_FOR_CAPTURE', '1', 'Process')
                [Environment]::SetEnvironmentVariable('JETENGINE_LIFECYCLE_CONTROL', $ctrlAuto, 'Process')

                $capTag = "$($selected.ToLowerInvariant())_mesh_model"
                $capProc = Start-Process -FilePath $exeAuto -ArgumentList @('--no-auto-exit') -WorkingDirectory $runtimeAuto -WindowStyle Hidden -PassThru -RedirectStandardOutput $logAuto -RedirectStandardError $errAuto
                $null = $capProc.Handle
                $capSent = $false; $capDone = $false; $t2 = [Diagnostics.Stopwatch]::StartNew()
                try {
                    do {
                        if ($capProc.HasExited) { throw '[MeshModel.Capture] Automation capture process exited early.' }
                        $at = Read-MeshModelLog $logAuto
                        if (-not $capSent -and $at -match 'event=visual_ready;cycle=0;instances=12;') {
                            Start-Sleep -Milliseconds 100
                            [IO.File]::WriteAllText($ctrlAuto, "capture:$capTag")
                            $capSent = $true
                        }
                        if ($capSent -and $at -match "action=capture;tag=$capTag;outcome=Success") {
                            Start-Sleep -Milliseconds 200
                            $pngCand = Get-ChildItem -LiteralPath (Join-Path $runtimeAuto 'Captures') -Filter "*$capTag*.png" -File -ErrorAction SilentlyContinue | Select-Object -First 1
                            if ($pngCand) {
                                $capDone = $true
                                break
                            }
                        }
                        Start-Sleep -Milliseconds 100
                    } while ($t2.Elapsed.TotalSeconds -lt 60)
                    if (-not $capDone) { throw "[MeshModel.Capture] Timed out waiting for Forge swapchain PNG in $runtimeAuto/Captures." }
                    [Environment]::SetEnvironmentVariable('JETENGINE_MESH_MODEL_HOLD_FOR_CAPTURE', '0', 'Process')
                    [IO.File]::WriteAllText($ctrlAuto, ('quit:' + ([guid]::NewGuid().ToString('N'))))
                    if (-not $capProc.WaitForExit(15000)) { $capProc.Kill() }
                    $capProc.WaitForExit()
                } finally {
                    if ($capProc -and -not $capProc.HasExited) { $capProc.Kill(); $capProc.WaitForExit() }
                    if ($capProc) { $capProc.Dispose() }
                }

                $rawPng = Get-ChildItem -LiteralPath (Join-Path $runtimeAuto 'Captures') -Filter "*$capTag*.png" -File | Select-Object -First 1
                $destPng = Join-Path $caseDir "$selected-win.png"
                Copy-Item -LiteralPath $rawPng.FullName -Destination $destPng -Force
                $capInfo = Assert-MeshModelCapture $destPng

                $case.Status = 'Passed'
                $case.Observed = $observed
                $case.VisualCapture = $capInfo
                $case.VisualStatus = $capInfo.VisualStatus
                $case.PreflightReceipt = @{ Path = $receiptPath; Hash = (Get-FileHash -LiteralPath $receiptPath -Algorithm SHA256).Hash; Assets = $codecReceipt.AssetCount }
                $case.DebugExecutableHash = (Get-FileHash -LiteralPath $exeDebug -Algorithm SHA256).Hash
                $case.ManifestHash = (Get-FileHash -LiteralPath $manifestPath -Algorithm SHA256).Hash
                $case.DebugLog = $logDebug
                $case.LifecycleReport = $lifecyclePath
            } catch {
                $case.Error = $_.Exception.Message
                $case.Status = if ($case.Error -match '^\[MeshModel\.(?:Evidence\.Loss|Timeout)') { 'Inconclusive' } else { 'Failed' }
            } finally {
                Write-MeshModelJson (Join-Path $caseDir 'case.json') $case
                $report.Cases += ,$case
            }
        }
    } finally {
        # Restore default LevelStreaming composition so default 9/9/9 suite remains untouched
        foreach ($proj in @('Sandbox', 'ContentValidation')) {
            $dst = Join-Path $selRoot $proj
            $bak = Join-Path $bakRoot $proj
            if (Test-Path -LiteralPath $bak) {
                if (Test-Path -LiteralPath $dst) { Remove-Item -LiteralPath $dst -Recurse -Force }
                Copy-Item -LiteralPath $bak -Destination $dst -Recurse -Force
                $hdr = Join-Path $dst 'JetEngineProjectSelection.h'
                if (Test-Path -LiteralPath $hdr) { (Get-Item -LiteralPath $hdr).LastWriteTimeUtc = [DateTime]::UtcNow }
            } else {
                & $composeScript -Project $proj -OutputDirectory $dst -RepositoryRoot $root -Platform Windows -CompositionProfile LevelStreaming | Out-Null
            }
        }
        $sln = Join-Path $root 'Build/Windows/LevelStreaming/JetEngine.sln'
        if (Test-Path -LiteralPath $sln) {
            foreach ($cfg in @('Debug', 'Automation')) {
                $oldEap = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
                try { & $msbuild $sln '/m' "/p:Configuration=$cfg;Platform=x64" '/t:JetEngineSandbox,JetEngineContentValidation' '/p:SkipRuntimeStaging=true' '/nologo' '/v:minimal' | Out-Null } finally { $ErrorActionPreference = $oldEap }
            }
        }
    }

    $report.SourceAfter = Get-JetSourceIdentity $root
    $report.SourceFrozen = ($report.Source.Revision -ceq $report.SourceAfter.Revision -and $report.Source.DirtyFingerprint -ceq $report.SourceAfter.DirtyFingerprint)
    $report.Status = if (-not $report.SourceFrozen -or @($report.Cases | Where-Object Status -eq 'Failed').Count) { 'Failed' } elseif (@($report.Cases | Where-Object Status -eq 'Inconclusive').Count) { 'Inconclusive' } else { 'Passed' }
} catch {
    $failure = $_
    $report.Error = $_.Exception.Message
} finally {
    foreach ($k in $envKeys) { [Environment]::SetEnvironmentVariable($k, $savedEnv[$k], 'Process') }
    Write-MeshModelJson (Join-Path $OutputDirectory 'report.json') $report
}

Write-Host "Windows MeshModel production: $($report.Status); $OutputDirectory"
if ($failure) { throw $failure }
if ($report.Status -ne 'Passed') { throw "[MeshModel.Production.$($report.Status)] inspect $OutputDirectory/report.json" }
