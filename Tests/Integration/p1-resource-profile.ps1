[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$DeviceSerial,[ValidateSet('Debug','Release')][string]$Configuration='Debug')
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
$directory=Join-Path $root 'Saved/Validation/010-resource-profile'
New-Item -ItemType Directory -Force $directory|Out-Null
$adb=Join-Path $env:ANDROID_SDK_ROOT 'platform-tools/adb.exe'
$graph=& (Join-Path $root 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -Platform Android
$binary=Join-Path $root $graph.Outputs.ForgeGpuBudgetProbe[$Configuration]
$runtime=Join-Path $env:ANDROID_SDK_ROOT "ndk/$($graph.Target.NdkRevision)/sources/cxx-stl/llvm-libc++/libs/arm64-v8a/libc++_shared.so"
function Adb([string[]]$Arguments){
    $previous=$ErrorActionPreference;$ErrorActionPreference='Continue'
    try{$text=(& $adb @Arguments 2>&1|Out-String);$code=$LASTEXITCODE}finally{$ErrorActionPreference=$previous}
    if($code -ne 0){throw "Profile probe adb failure: $text"};return $text.Trim()
}
$remote='/data/local/tmp/jetengine-budget-'+[guid]::NewGuid().ToString('N')
if($remote -notmatch '^/data/local/tmp/jetengine-budget-[a-f0-9]{32}$'){throw 'Unsafe probe path.'}
$pcMemory=Get-CimInstance Win32_OperatingSystem|Select-Object TotalVisibleMemorySize,FreePhysicalMemory
$pcGpu=(& nvidia-smi --query-gpu=name,memory.total,memory.free --format=csv,noheader,nounits|Out-String).Trim()
$deviceMemory=Adb @('-s',$DeviceSerial,'shell','cat','/proc/meminfo')
if($pcMemory.FreePhysicalMemory -lt 1024*1024){throw 'Insufficient PC CPU headroom for selected pools.'}
if($deviceMemory -notmatch '(?m)^MemAvailable:\s+(\d+) kB' -or [uint64]$Matches[1] -lt 512*1024){throw 'Insufficient MuMu shared-memory headroom.'}
$gpuFields=$pcGpu -split ','
if($gpuFields.Count -lt 3 -or [int]$gpuFields[-1].Trim() -lt 512){throw 'Insufficient reference PC VRAM headroom.'}
try{
    [void](Adb @('-s',$DeviceSerial,'shell','mkdir','-p',$remote))
    [void](Adb @('-s',$DeviceSerial,'push',$binary,"$remote/probe"))
    [void](Adb @('-s',$DeviceSerial,'push',$runtime,"$remote/libc++_shared.so"))
    [void](Adb @('-s',$DeviceSerial,'shell','chmod','755',"$remote/probe"))
    $probeText=Adb @('-s',$DeviceSerial,'shell',"LD_LIBRARY_PATH=$remote $remote/probe")
    [IO.File]::WriteAllText((Join-Path $directory 'native-probe.log'),$probeText)
    $json=@($probeText -split "`r?`n"|Where-Object {$_ -match '^\{.*\}$'})
    if($json.Count -ne 1){throw 'Expected exactly one actual native GPU observation.'}
    $probe=$json[0]|ConvertFrom-Json
    if($probe.status -ne 'Passed' -or $probe.requestedBytes -lt 134217728){throw 'GPU pool reservation not demonstrated.'}
}finally{
    if($remote -notmatch '^/data/local/tmp/jetengine-budget-[a-f0-9]{32}$'){throw 'Unsafe probe cleanup.'}
    [void](Adb @('-s',$DeviceSerial,'shell','rm','-rf',$remote))
}
. (Join-Path $root 'Tests/Validation/ValidationEvidence.ps1')
$source=Get-JetSourceIdentity $root
@{SchemaVersion=1;Status='PassedSelection';Profile='010-initial-20261031';ProfileHash=(Get-FileHash (Join-Path $root 'specs/010-architecture-remediation/p1-resource-budgets.md')).Hash
    Source=$source;DeviceKind='MuMu';DeviceSerial=$DeviceSerial;PcMemory=$pcMemory;PcGpu=$pcGpu;AndroidMemory=$deviceMemory;NativeGpuReservation=$probe
    Artifact=$binary;ArtifactHash=(Get-FileHash $binary).Hash;Utc=[DateTime]::UtcNow.ToString('o')}|
    ConvertTo-Json -Depth 10|Set-Content -Encoding UTF8 (Join-Path $directory 'profile.json')
Write-Host "P1 reference profile and actual GPU reservation recorded: $directory"
