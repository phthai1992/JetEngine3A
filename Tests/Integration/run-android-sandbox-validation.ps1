[CmdletBinding()]
param(
    [ValidateSet('PackageOnly','Device')][string]$Mode = 'Device',
    [string]$DeviceSerial,
    [string]$ApkPath,
    [string]$AaptPath,
    [string]$AdbPath,
    [ValidateSet('Prompt','Passed','Failed')][string]$LaunchVisualResult = 'Prompt',
    [ValidateSet('Prompt','Passed','Failed')][string]$ResumeVisualResult = 'Prompt',
    [switch]$RunSelfTests
)

$ErrorActionPreference = 'Stop'
$repoRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$powerShell = Join-Path $PSHOME 'powershell.exe'
if (-not $ApkPath) {
    $ApkPath = Join-Path $repoRoot 'Binaries\Android\arm64-v8a\Debug\JetEngineSandbox.apk'
}

function Invoke-ValidationChild([string]$Name, [string]$ScriptPath,
                                [string[]]$Arguments) {
    $command = @('-NoProfile','-ExecutionPolicy','Bypass','-File',$ScriptPath) + $Arguments
    $output = (& $powerShell @command 2>&1 | Out-String).Trim()
    return [pscustomobject]@{
        Name = $Name
        Script = $ScriptPath
        Arguments = $Arguments
        ExitCode = $LASTEXITCODE
        Output = $output
    }
}

function Get-ConciseOutput([string]$Output) {
    $lines = @($Output -split "`r?`n" | Where-Object { $_.Trim() })
    if ($lines.Count -gt 12) { $lines = $lines[($lines.Count - 12)..($lines.Count - 1)] }
    return $lines -join "`n"
}

function Assert-ValidationChild($Result, [string]$Stage) {
    if ($Result.ExitCode -eq 0) { return }
    $summary = Get-ConciseOutput $Result.Output
    if ($Result.Name -eq 'surface resume' -and
        ($Result.ExitCode -eq 2 -or $Result.Output -match '"Status":"Inconclusive"')) {
        throw "[Device.Resume] Inconclusive is non-passing acceptance. $summary"
    }
    throw "[$Stage] $($Result.Name) failed with exit code $($Result.ExitCode). $summary"
}

function Resolve-ManualResult([string]$Value, [string]$PromptText) {
    if ($Value -eq 'Prompt') {
        $answer = Read-Host "$PromptText Type YES to accept"
        return $(if ($answer -ceq 'YES') { 'Passed' } else { 'Failed' })
    }
    return $Value
}

function Assert-ManualResult([string]$Value, [string]$Label) {
    if ($Value -ne 'Passed') {
        throw "[Manual.Visual] $Label was not confirmed; result=$Value."
    }
}

function Invoke-OrchestratorSelfTests {
    $passing = [pscustomobject]@{Name='package inspection';ExitCode=0;Output='passed'}
    Assert-ValidationChild $passing 'Package.Inspect'
    $inconclusive = [pscustomobject]@{
        Name='surface resume';ExitCode=2;Output='SurfaceResumeResult {"Status":"Inconclusive"}'
    }
    $failed = $false
    try { Assert-ValidationChild $inconclusive 'Device.Resume' }
    catch { $failed = $_.Exception.Message -match '^\[Device\.Resume\].*non-passing' }
    if (-not $failed) { throw 'Inconclusive surface result was not rejected.' }
    $failed = $false
    try { Assert-ManualResult 'Failed' 'fixture triangle' }
    catch { $failed = $_.Exception.Message -match '^\[Manual\.Visual\]' }
    if (-not $failed) { throw 'negative manual visual result was not rejected.' }
    Assert-ManualResult (Resolve-ManualResult 'Passed' 'unused') 'fixture triangle'
    Write-Host 'Android validation orchestrator self-tests passed.' -ForegroundColor Green
}

if ($RunSelfTests) {
    Invoke-OrchestratorSelfTests
    return
}

$packageArguments = @('-ApkPath', [IO.Path]::GetFullPath($ApkPath))
if ($AaptPath) { $packageArguments += @('-AaptPath', [IO.Path]::GetFullPath($AaptPath)) }
$package = Invoke-ValidationChild 'package inspection' `
    (Join-Path $PSScriptRoot 'android-package-validation.ps1') $packageArguments
Assert-ValidationChild $package 'Package.Inspect'
Write-Host $package.Output

if ($Mode -eq 'PackageOnly') {
    Write-Host 'Android package-only validation passed; no device was required.' -ForegroundColor Green
    return
}
if (-not $DeviceSerial) {
    throw '[Device.Selection] -DeviceSerial is required in Device mode.'
}

$launchConfirmations = @()
for ($attempt = 1; $attempt -le 3; ++$attempt) {
    $deviceArguments = @(
        '-DeviceSerial',$DeviceSerial,
        '-ApkPath',[IO.Path]::GetFullPath($ApkPath),
        '-AttemptCount','1'
    )
    if ($AdbPath) { $deviceArguments += @('-AdbPath',[IO.Path]::GetFullPath($AdbPath)) }
    $smoke = Invoke-ValidationChild "device smoke attempt $attempt" `
        (Join-Path $PSScriptRoot 'android-device-smoke.ps1') $deviceArguments
    Assert-ValidationChild $smoke 'Device.Launch'
    Write-Host $smoke.Output

    $confirmation = Resolve-ManualResult $LaunchVisualResult `
        "Launch attempt $attempt/3: was the existing triangle visible and stable within 8 seconds?"
    Assert-ManualResult $confirmation "clean launch $attempt triangle observation"
    $launchConfirmations += $confirmation
}

$resumeArguments = @('-DeviceSerial',$DeviceSerial)
if ($AdbPath) { $resumeArguments += @('-AdbPath',[IO.Path]::GetFullPath($AdbPath)) }
$resume = Invoke-ValidationChild 'surface resume' `
    (Join-Path $PSScriptRoot 'android-surface-resume.ps1') $resumeArguments
Assert-ValidationChild $resume 'Device.Resume'
Write-Host $resume.Output

$resumeConfirmation = Resolve-ManualResult $ResumeVisualResult `
    'Was the existing triangle restored and stable within 5 seconds after the accepted same-PID surface recreation?'
Assert-ManualResult $resumeConfirmation 'surface-resume triangle observation'

[pscustomobject]@{
    Status = 'Passed'
    Mode = 'Device'
    DeviceSerial = $DeviceSerial
    Apk = [IO.Path]::GetFullPath($ApkPath)
    PackageInspection = 'Passed'
    ThreeCleanLaunches = 'Passed'
    SurfaceResume = 'Passed'
    ManualLaunchVisual = $launchConfirmations -join ','
    ManualResumeVisual = $resumeConfirmation
} | Format-List
Write-Host 'Complete Android package/device/manual validation passed.' -ForegroundColor Green
