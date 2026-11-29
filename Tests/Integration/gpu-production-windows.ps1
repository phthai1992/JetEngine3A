[CmdletBinding()]
param()
$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
$directory = Join-Path $root ('Saved/Validation/gpu-production-windows-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force $directory | Out-Null
$executable = Join-Path $root 'Binaries/Win64/Automation/JetEngineSandbox.exe'
if (-not (Test-Path -LiteralPath $executable -PathType Leaf)) {
    throw "[GpuProduction.Missing] Automation executable not found: $executable. Build JetEngineSandbox (Automation) first."
}
$stdout = Join-Path $directory 'native.log'
$stderr = Join-Path $directory 'stderr.log'
$previous = $env:JETENGINE_GPU_PROBE
$process = $null
try {
    $env:JETENGINE_GPU_PROBE = '1'
    $process = Start-Process -FilePath $executable -ArgumentList @('--automation') -WorkingDirectory (Split-Path $executable) -WindowStyle Hidden -PassThru -RedirectStandardOutput $stdout -RedirectStandardError $stderr
    if (-not $process.WaitForExit(30000)) { throw '[GpuProduction.Timeout] Native app did not complete.' }
    $process.WaitForExit()
    $process.Refresh()
    if ($null -ne $process.ExitCode -and $process.ExitCode -ne 0) { throw "[GpuProduction.Exit] Native process exited $($process.ExitCode)." }
} finally {
    $env:JETENGINE_GPU_PROBE = $previous
    if ($process -and -not $process.HasExited) { $process.Kill(); $process.WaitForExit() }
}
$text = [IO.File]::ReadAllText($stdout)
$match = [regex]::Match($text, 'JetEngineGpuLifetimeProbe outcome=Success;epoch=(\d+)')
if (-not $match.Success -or [uint64]$match.Groups[1].Value -eq 0) {
    throw "[GpuProduction.Proof] Filament Vulkan lifetime probe witness missing in $stdout."
}
$transfer = [regex]::Match($text, 'JetEngineGpuUploadProbe outcome=Success;epoch=(\d+)')
if (-not $transfer.Success -or [uint64]$transfer.Groups[1].Value -eq 0) {
    throw "[GpuProduction.Upload] Filament Vulkan upload probe witness missing in $stdout."
}
. (Join-Path $root 'Tests/Validation/ValidationEvidence.ps1')
@{
    Status        = 'Passed'
    Source        = Get-JetSourceIdentity $root
    Configuration = 'Automation'
    Api           = 'Vulkan'
    Backend       = 'FilamentBackend'
    ArtifactHash  = (Get-FileHash $executable).Hash
    ProfileHash   = (Get-FileHash (Join-Path $root 'Docs/Validation/resource-budgets.md')).Hash
    Witness       = $match.Value
    UploadWitness = $transfer.Value
    Log           = $stdout
    LogHash       = (Get-FileHash $stdout).Hash
} | ConvertTo-Json -Depth 6 | Set-Content -Encoding UTF8 (Join-Path $directory 'report.json')
Write-Host "Actual native Windows Vulkan Filament GPU lifetime and upload probes passed: $directory"
