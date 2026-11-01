[CmdletBinding()]
param()
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
$directory=Join-Path $root ('Saved/Validation/p2-live-controls-'+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force $directory|Out-Null
$profile=(Get-FileHash (Join-Path $root 'specs/010-architecture-remediation/p1-resource-budgets.md')).Hash
$fields='cpuAllocated','gpuAllocated','gpuResident','gpuUploading','gpuRetiring','gpuPeak','uploadFrame','pendingUploads','demands','cacheHits','cpuAssetPeak','cpuIoPeak','cpuUploadPeak','gpuRetiringPeak','submitted','completed','ioPending','ioPeak','assetPending'
$resources="JetEngineResources profile=$profile;"+(($fields|ForEach-Object {$_+'=0'}) -join ';')
$report=@{SchemaVersion=1;Status='Inconclusive';Platform='Windows';DurationSeconds=1800;Resident129Plus=$true;Samples=@(@{Pid=1;ElapsedSeconds=0;RssBytes=100},@{Pid=1;ElapsedSeconds=1799;RssBytes=100});Synthetic=$true}
$frame='JetEngineP2Frame frameP95_ms=1.000;frameP99_ms=2.000;callbackP95_ms=0.500;callbackP99_ms=1.000'
$gpu='JetEngineP2Gpu samples=100;seconds=10;p95_ms=0.500;p99_ms=0.500;invalid=0;tail=0;source=FenceConfirmedTimestamp;binWidth_ms=0.5'
$cases=@(
    @{Name='bounded';Expected='Passed'},
    @{Name='cadence-exceeded';Expected='Failed';Frame=($frame -replace 'frameP95_ms=1.000;frameP99_ms=2.000','frameP95_ms=40.000;frameP99_ms=60.000')},
    @{Name='invalid-gpu';Expected='Inconclusive';Gpu=($gpu -replace 'invalid=0','invalid=1')},
    @{Name='missing-windows';Expected='Inconclusive';Count=1},
    @{Name='missing-gpu-file';Expected='Inconclusive';MissingGpu=$true},
    @{Name='cap-exceeded';Expected='Failed';Resources=($resources -replace 'cpuAllocated=0','cpuAllocated=9999999999')},
    @{Name='historical-failure';Expected='Failed';Status='Failed'}
)
foreach($case in $cases){
    $path=Join-Path $directory $case.Name;New-Item -ItemType Directory $path|Out-Null
    $copy=$report.Clone();if($case.Status){$copy.Status=$case.Status}
    $copy|ConvertTo-Json -Depth 5|Set-Content (Join-Path $path 'report.json')
    $before=(Get-FileHash (Join-Path $path 'report.json')).Hash
    $count=if($case.ContainsKey('Count')){$case.Count}else{179}
    $f=if($case.Frame){$case.Frame}else{$frame};$g=if($case.Gpu){$case.Gpu}else{$gpu}
    (1..$count|ForEach-Object {"record=$_ $f"})|Set-Content (Join-Path $path 'frame-windows.log')
    if(!$case.MissingGpu){(1..$count|ForEach-Object {"record=$_ $g"})|Set-Content (Join-Path $path 'gpu-windows.log')}
    $(if($case.Resources){$case.Resources}else{$resources})|Set-Content (Join-Path $path 'last-native.log')
    & (Join-Path $PSScriptRoot 'assess-p2-live.ps1') -EvidenceDirectory $path
    $actual=Get-Content (Join-Path $path 'budget-assessment.json') -Raw|ConvertFrom-Json
    if($actual.Status -ne $case.Expected -or (Get-FileHash (Join-Path $path 'report.json')).Hash -cne $before){throw "[P2.Controls] $($case.Name) expected $($case.Expected), got $($actual.Status); source reports must stay unchanged."}
}
$reuse=Join-Path $directory 'historical-failure';$rejected=$false
try{& (Join-Path $PSScriptRoot 'run-p2-live.ps1') -Platform Android -DeviceSerial 'unauthorized-control' -OutputDirectory $reuse}catch{$rejected=$_.Exception.Message -match '^\[P2.Output\]'}
if(!$rejected){throw '[P2.Controls] Collector accepted an existing report directory.'}
$summary=Join-Path $directory 'summary.json';'{"Status":"Failed","Synthetic":true}'|Set-Content $summary
$before=(Get-FileHash $summary).Hash;$rejected=$false
try{& (Join-Path $PSScriptRoot 'run-validation.ps1') -Scope P2 -Platform Windows -MilestoneEvidencePath (Join-Path $directory 'missing-bundle.json') -OutputDirectory $directory}catch{$rejected=$_.Exception.Message -match '^\[P2.Output\]'}
if(!$rejected -or (Get-FileHash $summary).Hash -cne $before){throw '[P2.Controls] Driver changed an existing summary.'}
Write-Host "P2 live evidence positive/negative controls passed ($($cases.Count+2)); synthetic fixtures: $directory"
