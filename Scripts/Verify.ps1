[CmdletBinding()]
param(
    [ValidateSet('Fast', 'PR', 'Release')][string]$Tier = 'Fast',
    [string]$Module,
    [switch]$SkipBuild,
    [switch]$IncludeAndroidDevice,
    [string]$DeviceSerial
)

$ErrorActionPreference = 'Stop'

$repoRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$psExe = (Get-Command 'powershell.exe' -ErrorAction Stop).Source
$totalWatch = [Diagnostics.Stopwatch]::StartNew()
$summary = [System.Collections.Generic.List[object]]::new()

function Add-Summary([string]$Step, [string]$Status, [double]$Seconds, [string]$Detail = '') {
    $summary.Add([pscustomobject]@{
        Step    = $Step
        Status  = $Status
        Seconds = ('{0:N2}' -f $Seconds)
        Detail  = $Detail
    })
}

function Get-MSBuildPath {
    $cmd = Get-Command 'msbuild.exe' -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    $vswhere = Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path -LiteralPath $vswhere -PathType Leaf) {
        $candidate = & $vswhere -products * -latest -requires Microsoft.Component.MSBuild `
            -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
        if ($candidate -and (Test-Path -LiteralPath $candidate -PathType Leaf)) { return $candidate }
    }
    throw 'MSBuild.exe was not found. Install Visual Studio C++ Build Tools.'
}

function Resolve-Jdk17Home {
    if ($env:JAVA_HOME -and (Test-Path -LiteralPath (Join-Path $env:JAVA_HOME 'bin\java.exe') -PathType Leaf)) {
        return $env:JAVA_HOME
    }
    $fallback = 'D:\DevTools\openjdk-17.0.11-9'
    if (Test-Path -LiteralPath (Join-Path $fallback 'bin\java.exe') -PathType Leaf) {
        $env:JAVA_HOME = $fallback
        return $fallback
    }
    throw 'JDK 17 not found. Set $env:JAVA_HOME or install JDK 17 at D:\DevTools\openjdk-17.0.11-9.'
}

function Invoke-MSBuildTargets {
    param(
        [Parameter(Mandatory = $true)][string]$SolutionPath,
        [Parameter(Mandatory = $true)][string[]]$Targets,
        [Parameter(Mandatory = $true)][ValidateSet('Debug', 'Release')][string]$Configuration
    )
    $msbuild = Get-MSBuildPath
    $targetArg = '/t:' + ($Targets -join ';')
    Write-Host ("==> MSBuild ({0}|x64): {1}" -f $Configuration, ($Targets -join ', ')) -ForegroundColor Cyan
    & $msbuild $SolutionPath $targetArg "/p:Configuration=$Configuration;Platform=x64" '/m' '/nologo' '/v:minimal'
    if ($LASTEXITCODE -ne 0) {
        throw "MSBuild failed ($Configuration|x64, exit=$LASTEXITCODE) for targets: $($Targets -join ', ')"
    }
}

function Invoke-ScriptStep {
    param(
        [Parameter(Mandatory = $true)][string]$Label,
        [Parameter(Mandatory = $true)][string]$ScriptPath,
        [string[]]$Arguments = @()
    )
    $watch = [Diagnostics.Stopwatch]::StartNew()
    Write-Host ("==> [{0}]" -f $Label) -ForegroundColor Cyan
    & $psExe -NoProfile -ExecutionPolicy Bypass -File $ScriptPath @Arguments
    $code = $LASTEXITCODE
    $watch.Stop()
    if ($code -ne 0) {
        Add-Summary $Label 'FAIL' $watch.Elapsed.TotalSeconds "exit=$code"
        throw "$Label failed (exit=$code)."
    }
    Add-Summary $Label 'PASS' $watch.Elapsed.TotalSeconds ''
    Write-Host ("[PASS] {0} ({1:N2}s)" -f $Label, $watch.Elapsed.TotalSeconds) -ForegroundColor Green
}

function Test-SuiteRunnable($Target) {
    if ($Target.Type -ne 'Application') { return $false }
    $role = if ($Target.ContainsKey('ValidationRole')) { [string]$Target.ValidationRole } else { '' }
    if ($role -eq 'CompileContract' -or $Target.Name -like '*PublicContractCompile') { return $false }
    if ($role -eq 'HostTool' -and $Target.Name -notlike '*Tests') { return $false }
    return $true
}

function Get-TargetExePath($Graph, $Target, [string]$Configuration) {
    $baseName = if ($Target.ContainsKey('OutputName') -and $Target.OutputName) { $Target.OutputName } else { $Target.Name }
    return Join-Path $repoRoot ("{0}\{1}\{2}.exe" -f $Graph.Paths.WindowsBinaryRoot, $Configuration, $baseName)
}

function Resolve-FastTargets($Graph, [string]$ModuleName) {
    $suiteMap = @{}
    foreach ($proj in $Graph.Projects) {
        if ($proj.Name -in $Graph.NativeSuites) {
            $suiteMap[$proj.Name] = $proj
        }
    }

    if (-not $ModuleName) {
        return @($suiteMap['JetEngineTests'])
    }

    foreach ($key in $suiteMap.Keys) {
        if ($key -ieq $ModuleName) { return @($suiteMap[$key]) }
    }

    switch -Regex ($ModuleName) {
        '^(Core|Application|RenderBackend|EngineRuntime|Sandbox)$' {
            return @($suiteMap['JetEngineTests'], $suiteMap['JetEngineRuntimeTests'])
        }
        '^GameFramework$' {
            return @($suiteMap['GameFrameworkTests'], $suiteMap['GameFrameworkPublicContractCompile'])
        }
        default {
            $owned = @($suiteMap.Values | Where-Object {
                $_.Owner -ieq $ModuleName -and (Test-SuiteRunnable $_)
            } | Sort-Object Name)
            if ($owned.Count -gt 0) { return $owned }
            $knownModules = @($Graph.Modules | ForEach-Object { $_.Name } | Sort-Object -Unique)
            throw "Unknown or test-less module '$ModuleName'. Known modules: $($knownModules -join ', ')"
        }
    }
}

function Test-FixturesStale([string]$FixtureDir) {
    $manifest = Join-Path $FixtureDir 'manifest.json'
    if (-not (Test-Path -LiteralPath $manifest -PathType Leaf)) { return $true }
    $manifestTime = (Get-Item -LiteralPath $manifest).LastWriteTimeUtc
    $inputs = @(
        (Join-Path $repoRoot 'Tests\Content\GenerateCookedFixtures.ps1'),
        (Join-Path $repoRoot 'Projects\Sandbox\Content\Fixtures\Scene.psd1')
    )
    foreach ($src in $inputs) {
        if ((Test-Path -LiteralPath $src -PathType Leaf) -and (Get-Item -LiteralPath $src).LastWriteTimeUtc -gt $manifestTime) {
            return $true
        }
    }
    return $false
}

function Invoke-FixturePreparation {
    param(
        [string]$FixtureDir,
        [switch]$FullPrototypes,
        [switch]$OnlyIfStale
    )
    if ($OnlyIfStale -and -not $FullPrototypes -and -not (Test-FixturesStale $FixtureDir)) {
        Write-Host '[SKIP] CookedFixtures up to date.' -ForegroundColor DarkGray
        return
    }
    if ($FullPrototypes) {
        $protoDir = Join-Path $repoRoot 'DerivedData\WorldLevelPrototypes'
        Invoke-ScriptStep -Label 'Prepare WorldLevel Prototypes' `
            -ScriptPath (Join-Path $repoRoot 'Tests\Integration\prepare-world-level-prototypes.ps1') `
            -Arguments @('-OutputDirectory', $protoDir, '-SkipGeneration')
        Invoke-ScriptStep -Label 'Generate Cooked Fixtures' `
            -ScriptPath (Join-Path $repoRoot 'Tests\Content\GenerateCookedFixtures.ps1') `
            -Arguments @('-OutputDirectory', $FixtureDir, '-IncludeWorldLevelPrototypes', '-IncludeLevelStartup', '-PrototypeDirectory', $protoDir)
        Invoke-ScriptStep -Label 'Prepare LevelEntry Prototypes' `
            -ScriptPath (Join-Path $repoRoot 'Tests\Integration\prepare-level-entry-prototypes.ps1') `
            -Arguments @('-FixtureDirectory', $FixtureDir, '-OutputDirectory', $FixtureDir, '-SkipGeneration')
    } else {
        Invoke-ScriptStep -Label 'Generate Cooked Fixtures' `
            -ScriptPath (Join-Path $repoRoot 'Tests\Content\GenerateCookedFixtures.ps1') `
            -Arguments @('-OutputDirectory', $FixtureDir)
    }
}

function Invoke-NativeSuite {
    param(
        [Parameter(Mandatory = $true)][string]$Name,
        [Parameter(Mandatory = $true)][string]$ExePath,
        [Parameter(Mandatory = $true)][string]$FixtureDir
    )
    if (-not (Test-Path -LiteralPath $ExePath -PathType Leaf)) {
        throw "Native test binary not found: $ExePath"
    }
    $watch = [Diagnostics.Stopwatch]::StartNew()
    $prevFixtures = [Environment]::GetEnvironmentVariable('JETENGINE_COOKED_FIXTURES', 'Process')
    $previous = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
        [Environment]::SetEnvironmentVariable('JETENGINE_COOKED_FIXTURES', $FixtureDir, 'Process')
        $output = (& $ExePath 2>&1 | Out-String)
        $code = $LASTEXITCODE
    } finally {
        $ErrorActionPreference = $previous
        [Environment]::SetEnvironmentVariable('JETENGINE_COOKED_FIXTURES', $prevFixtures, 'Process')
    }
    $watch.Stop()

    $detail = ''
    if ($output -match '(?m)^(\d+/\d+ tests passed)\s*$') { $detail = $Matches[1] }
    if ($code -ne 0) {
        Add-Summary "Test: $Name" 'FAIL' $watch.Elapsed.TotalSeconds "exit=$code"
        Write-Host $output
        throw "Native test suite '$Name' failed (exit=$code)."
    }
    Add-Summary "Test: $Name" 'PASS' $watch.Elapsed.TotalSeconds $detail
    Write-Host ("[PASS] {0,-34} {1,-18} ({2:N2}s)" -f $Name, $detail, $watch.Elapsed.TotalSeconds) -ForegroundColor Green
}

function Invoke-ReleaseWindowSmoke([string]$ExePath) {
    if (-not (Test-Path -LiteralPath $ExePath -PathType Leaf)) {
        throw "Release JetEngineSandbox executable not found: $ExePath"
    }
    $procName = [IO.Path]::GetFileNameWithoutExtension($ExePath)
    if (Get-Process -Name $procName -ErrorAction SilentlyContinue) {
        throw "$procName is already running. Close it before running Release window smoke."
    }
    if (-not ('JetEngineVerifyWindow' -as [type])) {
        Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class JetEngineVerifyWindow {
    public delegate bool EnumWindowsProc(IntPtr hWnd, IntPtr lParam);
    [DllImport("user32.dll")]
    public static extern bool EnumWindows(EnumWindowsProc lpEnumFunc, IntPtr lParam);
    [DllImport("user32.dll")]
    public static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint processId);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern int GetClassNameW(IntPtr hWnd, StringBuilder lpClassName, int nMaxCount);
    [DllImport("user32.dll")]
    public static extern bool IsWindowVisible(IntPtr hWnd);
    [DllImport("user32.dll", SetLastError=true)]
    public static extern bool PostMessage(IntPtr hWnd, uint message, IntPtr wParam, IntPtr lParam);

    public static IntPtr FindJetWindow(int pid) {
        IntPtr found = IntPtr.Zero;
        EnumWindows((hWnd, lParam) => {
            uint winPid = 0;
            GetWindowThreadProcessId(hWnd, out winPid);
            if ((int)winPid != pid || !IsWindowVisible(hWnd)) return true;
            StringBuilder cls = new StringBuilder(128);
            GetClassNameW(hWnd, cls, cls.Capacity);
            if (cls.ToString() == "JetEngine.Platform.Win32Window") {
                found = hWnd;
                return false;
            }
            return true;
        }, IntPtr.Zero);
        return found;
    }
}
'@
    }

    $watch = [Diagnostics.Stopwatch]::StartNew()
    $stagedDir = Split-Path -Parent $ExePath
    $process = Start-Process -FilePath $ExePath -WorkingDirectory $stagedDir -PassThru
    $null = $process.Handle
    try {
        $window = [IntPtr]::Zero
        while ($window -eq [IntPtr]::Zero -and $watch.Elapsed.TotalSeconds -lt 30) {
            if ($process.HasExited) { throw "Release JetEngineSandbox exited early (exit=$($process.ExitCode))." }
            $window = [JetEngineVerifyWindow]::FindJetWindow($process.Id)
            if ($window -eq [IntPtr]::Zero) { Start-Sleep -Milliseconds 100 }
        }
        if ($window -eq [IntPtr]::Zero) { throw 'Timed out waiting for Release JetEngine.Platform.Win32Window HWND.' }
        Start-Sleep -Milliseconds 600
        if ($process.HasExited) { throw "Release JetEngineSandbox exited unexpectedly before WM_CLOSE (exit=$($process.ExitCode))." }
        [void][JetEngineVerifyWindow]::PostMessage($window, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero) # WM_CLOSE
        if (-not $process.WaitForExit(15000)) {
            throw 'Release JetEngineSandbox did not exit cleanly after WM_CLOSE.'
        }
        $process.WaitForExit()
        if ([int]$process.ExitCode -ne 0) {
            throw "Release JetEngineSandbox exited with code $($process.ExitCode) after WM_CLOSE."
        }
    } finally {
        if ($process) {
            if (-not $process.HasExited) { Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue }
            $process.Dispose()
        }
    }
    $watch.Stop()
    Add-Summary 'Windows Release Launch + WM_CLOSE' 'PASS' $watch.Elapsed.TotalSeconds 'clean exit=0'
    Write-Host ("[PASS] Windows Release JetEngineSandbox launch + WM_CLOSE ({0:N2}s)" -f $watch.Elapsed.TotalSeconds) -ForegroundColor Green
}

$winGraph = & (Join-Path $repoRoot 'Scripts\Build\ResolveJetEngineBuildGraph.ps1') -Platform Windows
$slnPath = Join-Path $repoRoot 'Build\Windows\JetEngine.sln'
$fixtureDir = Join-Path $repoRoot 'DerivedData\CookedFixtures'
$fixtureConsumerSuites = @(
    'AssetFormatTests', 'JetEngineTests', 'JetEngineRuntimeTests',
    'GameFrameworkTests', 'SceneFrameworkTests', 'SandboxLevelPrototypeTests',
    'SandboxLevelEntryTests', 'SandboxLevelStreamingContentCheck'
)

Write-Host ("=== JetEngine Verification (Tier={0}{1}) ===" -f $Tier, $(if ($Module) { ", Module=$Module" } else { '' })) -ForegroundColor Cyan

if ($Tier -eq 'Fast') {
    $selected = @(Resolve-FastTargets -Graph $winGraph -ModuleName $Module)
    $targetNames = @($selected | ForEach-Object { $_.Name })
    if (-not $SkipBuild) {
        if (-not (Test-Path -LiteralPath $slnPath -PathType Leaf)) {
            Invoke-ScriptStep -Label 'Generate Windows Solution' `
                -ScriptPath (Join-Path $repoRoot 'Scripts\Build\Windows\GenerateJetEngineSolution.ps1')
        }
        $buildWatch = [Diagnostics.Stopwatch]::StartNew()
        Invoke-MSBuildTargets -SolutionPath $slnPath -Targets $targetNames -Configuration Debug
        $buildWatch.Stop()
        Add-Summary ("Build Debug ({0})" -f ($targetNames -join ', ')) 'PASS' $buildWatch.Elapsed.TotalSeconds ''
    }

    $needsFixtures = @($targetNames | Where-Object { $_ -in $fixtureConsumerSuites }).Count -gt 0
    if ($needsFixtures) {
        $needsPrototypes = @($targetNames | Where-Object { $_ -in @('SandboxLevelPrototypeTests', 'SandboxLevelEntryTests') }).Count -gt 0
        Invoke-FixturePreparation -FixtureDir $fixtureDir -FullPrototypes:$needsPrototypes -OnlyIfStale:(-not $needsPrototypes)
    }

    foreach ($target in $selected) {
        if (-not (Test-SuiteRunnable $target)) {
            Add-Summary "Compile: $($target.Name)" 'PASS' 0.0 'build-only contract'
            Write-Host ("[PASS] {0,-34} build-only contract" -f $target.Name) -ForegroundColor Green
            continue
        }
        $exe = Get-TargetExePath -Graph $winGraph -Target $target -Configuration Debug
        Invoke-NativeSuite -Name $target.Name -ExePath $exe -FixtureDir $fixtureDir
    }
} else {
    # Tier PR (and Release prelude)
    if (-not $SkipBuild) {
        Invoke-ScriptStep -Label 'Generate Windows Solution' `
            -ScriptPath (Join-Path $repoRoot 'Scripts\Build\Windows\GenerateJetEngineSolution.ps1')
        $buildWatch = [Diagnostics.Stopwatch]::StartNew()
        $allDebugTargets = @('JetEngineSandbox') + @($winGraph.NativeSuites)
        Invoke-MSBuildTargets -SolutionPath $slnPath -Targets $allDebugTargets -Configuration Debug
        $buildWatch.Stop()
        Add-Summary "Build Windows Debug ($($allDebugTargets.Count) targets)" 'PASS' $buildWatch.Elapsed.TotalSeconds ''
    }

    Invoke-FixturePreparation -FixtureDir $fixtureDir -FullPrototypes

    $projectByName = @{}
    foreach ($proj in $winGraph.Projects) { $projectByName[$proj.Name] = $proj }
    $skippedNonRunnable = @()
    foreach ($suiteName in $winGraph.NativeSuites) {
        $target = $projectByName[$suiteName]
        if (-not (Test-SuiteRunnable $target)) {
            $skippedNonRunnable += $suiteName
            continue
        }
        $exe = Get-TargetExePath -Graph $winGraph -Target $target -Configuration Debug
        Invoke-NativeSuite -Name $suiteName -ExePath $exe -FixtureDir $fixtureDir
    }
    if ($skippedNonRunnable.Count -gt 0) {
        Write-Host ("[INFO] Build-only / host-helper targets verified via build & fixture prep: {0}" -f ($skippedNonRunnable -join ', ')) -ForegroundColor DarkGray
    }

    Invoke-ScriptStep -Label 'Architecture Verification (11 gates)' `
        -ScriptPath (Join-Path $repoRoot 'Tests\Architecture\verify-architecture.ps1')

    Invoke-ScriptStep -Label 'Windows Vulkan Live Smoke' `
        -ScriptPath (Join-Path $repoRoot 'Tests\Integration\vulkan-smoke-windows.ps1') `
        -Arguments @('-SkipBuild')

    if ($Tier -eq 'Release') {
        if (-not $SkipBuild) {
            $relWatch = [Diagnostics.Stopwatch]::StartNew()
            Invoke-MSBuildTargets -SolutionPath $slnPath -Targets @('JetEngineSandbox', 'JetEngineTests') -Configuration Release
            $relWatch.Stop()
            Add-Summary 'Build Windows Release (Sandbox + Tests)' 'PASS' $relWatch.Elapsed.TotalSeconds ''
        }

        $relTestsExe = Get-TargetExePath -Graph $winGraph -Target $projectByName['JetEngineTests'] -Configuration Release
        Invoke-NativeSuite -Name 'JetEngineTests (Release)' -ExePath $relTestsExe -FixtureDir $fixtureDir

        $relSandboxExe = Join-Path $repoRoot "$($winGraph.Paths.WindowsBinaryRoot)\Release\JetEngineSandbox.exe"
        Invoke-ReleaseWindowSmoke -ExePath $relSandboxExe

        $jdkHome = Resolve-Jdk17Home
        Write-Host ("[INFO] Using JDK 17: {0}" -f $jdkHome) -ForegroundColor DarkGray
        if (-not $SkipBuild) {
            Invoke-ScriptStep -Label 'Build Android Debug APK' `
                -ScriptPath (Join-Path $repoRoot 'Scripts\Build\Android\BuildJetEngineAndroid.ps1') `
                -Arguments @('-Configuration', 'Debug')
        }
        Invoke-ScriptStep -Label 'Android Package Validation (Debug)' `
            -ScriptPath (Join-Path $repoRoot 'Tests\Integration\android-package-validation.ps1') `
            -Arguments @('-Configuration', 'Debug')

        if ($IncludeAndroidDevice) {
            if (-not $DeviceSerial) {
                throw 'AndroidDevice validation requires an explicit -DeviceSerial; never implicitly select a connected device.'
            }
            Invoke-ScriptStep -Label "Android Device Smoke ($DeviceSerial)" `
                -ScriptPath (Join-Path $repoRoot 'Tests\Integration\android-device-smoke.ps1') `
                -Arguments @('-DeviceSerial', $DeviceSerial)
        } else {
            Add-Summary 'AndroidDevice' 'Deferred' 0.0 'no device selected'
            Write-Host 'AndroidDevice: Deferred (no device selected)' -ForegroundColor Yellow
        }
    }
}

$totalWatch.Stop()
Write-Host ''
Write-Host ("=== Verification Summary (Tier={0}, Total={1:N2}s) ===" -f $Tier, $totalWatch.Elapsed.TotalSeconds) -ForegroundColor Cyan
$summary | Format-Table -AutoSize
Write-Host ("Tier {0} verification PASSED." -f $Tier) -ForegroundColor Green
