[CmdletBinding()]
param()
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
$directory=Join-Path $root ('Saved/Validation/gpu-production-windows-'+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force $directory|Out-Null
$executable=Join-Path $root 'Binaries/Win64/Automation/JetEngineSandbox.exe'
$stdout=Join-Path $directory 'native.log';$stderr=Join-Path $directory 'stderr.log'
$previous=$env:JETENGINE_GPU_PROBE;$process=$null
try{
    $env:JETENGINE_GPU_PROBE='1'
    $process=Start-Process -FilePath $executable -ArgumentList @('--automation') -WorkingDirectory (Split-Path $executable) -WindowStyle Hidden -PassThru -RedirectStandardOutput $stdout -RedirectStandardError $stderr
    if(!$process.WaitForExit(30000)){throw '[GpuProduction.Timeout] Native app did not complete.'}
    if($process.ExitCode -ne 0){throw "[GpuProduction.Exit] Native process exited $($process.ExitCode)."}
}finally{
    $env:JETENGINE_GPU_PROBE=$previous
    if($process -and !$process.HasExited){$process.Kill();$process.WaitForExit()}
}
$text=[IO.File]::ReadAllText($stdout)
$match=[regex]::Match($text,'JetEngineGpuLifetimeProbe outcome=Success;epoch=(\d+);allocationBytes=(\d+);submitted=(\d+);completed=(\d+);nativePending=1;retained=1;discardResolved=1')
if(!$match.Success -or [uint64]$match.Groups[2].Value -eq 0 -or $match.Groups[3].Value -ne $match.Groups[4].Value){throw '[GpuProduction.Proof] Actual pending-fence retention/discard/reclaim witness missing.'}
$transfer=[regex]::Match($text,'JetEngineGpuUploadProbe outcome=Success;epoch=(\d+);bufferBytes=(\d+);peakFrameBytes=(\d+);frameAllowance=(\d+);frames=2;partialPending=1;finalResident=1')
if(!$transfer.Success -or [uint64]$transfer.Groups[2].Value -le [uint64]$transfer.Groups[4].Value -or [uint64]$transfer.Groups[3].Value -gt [uint64]$transfer.Groups[4].Value){throw '[GpuProduction.Upload] Real split upload/final-fence witness missing.'}
. (Join-Path $root 'Tests/Validation/ValidationEvidence.ps1')
@{Status='Passed';Source=Get-JetSourceIdentity $root;Configuration='Automation';Api='D3D12';ArtifactHash=(Get-FileHash $executable).Hash;
    ProfileHash=(Get-FileHash (Join-Path $root 'specs/010-architecture-remediation/p1-resource-budgets.md')).Hash;Witness=$match.Value;UploadWitness=$transfer.Value;Log=$stdout;LogHash=(Get-FileHash $stdout).Hash}|
    ConvertTo-Json -Depth 6|Set-Content -Encoding UTF8 (Join-Path $directory 'report.json')
Write-Host "Actual native D3D12 pending-fence retention and acquired-image discard passed: $directory"
