[CmdletBinding()]
param(
    [ValidateSet('Windows','Android')][string]$Platform = 'Windows',
    [string]$DeviceSerial,
    [ValidateSet('Debug','Release','Automation')][string]$Configuration = 'Automation'
)
$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
$directory = Join-Path $root 'Saved/Validation/010-resource-profile'
New-Item -ItemType Directory -Force $directory | Out-Null

$pcMemory = Get-CimInstance Win32_OperatingSystem | Select-Object TotalVisibleMemorySize, FreePhysicalMemory
if ($pcMemory.FreePhysicalMemory -lt 1024 * 1024) {
    throw 'Insufficient PC CPU headroom for selected pools.'
}
$pcGpu = ''
$nvidiaSmi = Get-Command nvidia-smi -ErrorAction SilentlyContinue
if ($nvidiaSmi) {
    $pcGpu = (& $nvidiaSmi.Source --query-gpu=name,memory.total,memory.free --format=csv,noheader,nounits 2>$null | Out-String).Trim()
} else {
    $pcGpu = ((Get-CimInstance Win32_VideoController | Select-Object -ExpandProperty Name) -join '; ')
}

. (Join-Path $root 'Tests/Validation/ValidationEvidence.ps1')
$source = Get-JetSourceIdentity $root

if ($Platform -eq 'Windows') {
    $executable = Join-Path $root "Binaries/Win64/$Configuration/JetEngineSandbox.exe"
    if (-not (Test-Path -LiteralPath $executable -PathType Leaf)) {
        $executable = Join-Path $root 'Binaries/Win64/Automation/JetEngineSandbox.exe'
    }
    if (-not (Test-Path -LiteralPath $executable -PathType Leaf)) {
        throw "[ResourceProfile.Windows] JetEngineSandbox.exe not found under Binaries/Win64/$Configuration or Automation."
    }
    $stdout = Join-Path $directory 'windows-profile.log'
    $stderr = Join-Path $directory 'windows-profile.err.log'
    $process = $null
    try {
        $process = Start-Process -FilePath $executable -ArgumentList @('--automation') -WorkingDirectory (Split-Path $executable) -WindowStyle Hidden -PassThru -RedirectStandardOutput $stdout -RedirectStandardError $stderr
        if (-not $process.WaitForExit(30000)) { throw '[ResourceProfile.Windows] Timed out waiting for JetEngineSandbox.' }
        $process.WaitForExit()
        $process.Refresh()
        if ($null -ne $process.ExitCode -and $process.ExitCode -ne 0) { throw "[ResourceProfile.Windows] JetEngineSandbox exited $($process.ExitCode)." }
    } finally {
        if ($process -and -not $process.HasExited) { $process.Kill(); $process.WaitForExit() }
    }
    $text = [IO.File]::ReadAllText($stdout)
    $resMatch = [regex]::Match($text, 'JetEngineResources profile=([^;]*);cpuAllocated=(\d+);.*gpuAllocated=(\d+);gpuResident=(\d+);gpuUploading=(\d+);gpuRetiring=(\d+);gpuPeak=(\d+);')
    if (-not $resMatch.Success) {
        throw "[ResourceProfile.Windows] JetEngineResources telemetry line missing in $stdout."
    }
    $cpuAllocated = [uint64]$resMatch.Groups[2].Value
    $gpuAllocated = [uint64]$resMatch.Groups[3].Value
    $gpuRetiring  = [uint64]$resMatch.Groups[6].Value
    $gpuPeak      = [uint64]$resMatch.Groups[7].Value
    if ($cpuAllocated -gt 256MB) { throw "[ResourceProfile.Windows] cpuAllocated ($cpuAllocated) exceeds 256 MiB PC budget." }
    if ($gpuPeak -gt 256MB) { throw "[ResourceProfile.Windows] gpuPeak ($gpuPeak) exceeds 256 MiB PC budget." }
    if ($gpuRetiring -gt $gpuAllocated) { throw "[ResourceProfile.Windows] gpuRetiring ($gpuRetiring) exceeds gpuAllocated ($gpuAllocated)." }

    @{
        SchemaVersion = 2
        Status        = 'PassedSelection'
        Platform      = 'Windows'
        Backend       = 'FilamentBackend (Vulkan)'
        Profile       = '010-initial-20261031'
        ProfileHash   = (Get-FileHash (Join-Path $root 'Docs/Validation/resource-budgets.md')).Hash
        Source        = $source
        PcMemory      = $pcMemory
        PcGpu         = $pcGpu
        Observed      = @{
            CpuAllocatedBytes = $cpuAllocated
            GpuAllocatedBytes = $gpuAllocated
            GpuRetiringBytes  = $gpuRetiring
            GpuPeakBytes      = $gpuPeak
            RawLine           = $resMatch.Value
        }
        Artifact      = $executable
        ArtifactHash  = (Get-FileHash $executable).Hash
        Utc           = [DateTime]::UtcNow.ToString('o')
    } | ConvertTo-Json -Depth 10 | Set-Content -Encoding UTF8 (Join-Path $directory 'profile.json')
    Write-Host "P1 Windows Vulkan resource profile passed and recorded: $directory"
    exit 0
}

if (-not $DeviceSerial) {
    throw '[ResourceProfile.Android] -DeviceSerial is required when -Platform Android is selected.'
}
$adb = Join-Path $env:ANDROID_SDK_ROOT 'platform-tools/adb.exe'
$deviceMemory = (& $adb -s $DeviceSerial shell cat /proc/meminfo 2>&1 | Out-String).Trim()
if ($LASTEXITCODE -ne 0) { throw "Profile probe adb failure: $deviceMemory" }
if ($deviceMemory -notmatch '(?m)^MemAvailable:\s+(\d+) kB' -or [uint64]$Matches[1] -lt 512 * 1024) {
    throw 'Insufficient Android shared-memory headroom.'
}
@{
    SchemaVersion = 2
    Status        = 'PassedSelection'
    Platform      = 'Android'
    Backend       = 'FilamentBackend (Vulkan)'
    Profile       = '010-initial-20261031'
    ProfileHash   = (Get-FileHash (Join-Path $root 'Docs/Validation/resource-budgets.md')).Hash
    Source        = $source
    DeviceSerial  = $DeviceSerial
    PcMemory      = $pcMemory
    PcGpu         = $pcGpu
    AndroidMemory = $deviceMemory
    Utc           = [DateTime]::UtcNow.ToString('o')
} | ConvertTo-Json -Depth 10 | Set-Content -Encoding UTF8 (Join-Path $directory 'profile.json')
Write-Host "P1 Android resource profile recorded: $directory"
