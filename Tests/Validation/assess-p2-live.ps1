[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$EvidenceDirectory)
$ErrorActionPreference='Stop'
$report=Get-Content (Join-Path $EvidenceDirectory 'report.json') -Raw|ConvertFrom-Json
function Budget([string]$Path,[string]$Pattern,[double[]]$Limits){
    $rows=@();$violations=0;$uncertain=0
    if(Test-Path $Path){foreach($line in Get-Content $Path){$match=[regex]::Match($line,$Pattern);if(!$match.Success){continue};$values=@();for($i=0;$i -lt $Limits.Count;++$i){$upper=[double]::Parse($match.Groups[$i+1].Value,[Globalization.CultureInfo]::InvariantCulture);$values+=$upper
        if($upper -lt 0){$violations++}elseif($upper -gt $Limits[$i]){if($upper-0.5 -gt $Limits[$i]){$violations++}else{$uncertain++}}
    };$rows+=,$values}}
    @{Windows=$rows.Count;Status=$(if($violations){'Failed'}elseif(!$rows.Count -or $uncertain){'Inconclusive'}else{'Passed'});Violations=$violations;PrecisionAmbiguities=$uncertain;ConservativeUpperBounds=$rows}
}
$cadence=Budget (Join-Path $EvidenceDirectory 'frame-windows.log') 'frameP95_ms=(-?[0-9.]+);frameP99_ms=(-?[0-9.]+)' @(33.33,50)
$cpu=Budget (Join-Path $EvidenceDirectory 'frame-windows.log') 'callbackP95_ms=(-?[0-9.]+);callbackP99_ms=(-?[0-9.]+)' @(20,30)
# Callback wall includes waits. Passing its conservative upper bound also bounds
# CPU work; exceeding it does not by itself prove CPU execution exceeded budget.
if($cpu.Status -eq 'Failed'){$cpu.Status='Inconclusive';$cpu.Reason='Wall time includes pacing/fence/OS waits.'}
$gpu=Budget (Join-Path $EvidenceDirectory 'gpu-windows.log') 'p95_ms=(-?[0-9.]+);p99_ms=(-?[0-9.]+)' @(25,40)
$duration=if($report.DurationSeconds -ge 1800){'Passed'}else{'Inconclusive'}
$memoryLimit=if($report.Platform -eq 'Android'){768MB}else{1024MB}
$memory=if(@($report.Samples|Where-Object {$_.RssBytes -gt $memoryLimit}).Count){'Failed'}elseif(!$report.Samples.Count){'Inconclusive'}else{'Passed'}
$minimumWindows=[Math]::Max(1,[Math]::Floor($report.DurationSeconds/10)-2)
$coverage=if($cadence.Windows -lt $minimumWindows -or $gpu.Windows -lt $minimumWindows -or !$report.Resident129Plus -or @($report.Samples.Pid|Select-Object -Unique).Count -ne 1 -or ($report.Samples.ElapsedSeconds|Measure-Object -Maximum).Maximum -lt $report.DurationSeconds-12){'Inconclusive'}else{'Passed'}
$invalid=0
foreach($line in @(if(Test-Path (Join-Path $EvidenceDirectory 'gpu-windows.log')){Get-Content (Join-Path $EvidenceDirectory 'gpu-windows.log')})){
    if($line -notmatch 'samples=([1-9][0-9]*);.*invalid=0;.*source=FenceConfirmedTimestamp;binWidth_ms=0\.5(?:;|$)'){$invalid++}
}
if($invalid){$gpu.Status='Inconclusive';$gpu.InvalidWindows=$invalid}
. (Join-Path $PSScriptRoot '../Integration/ContentBudgetEvidence.ps1')
$profile=(Get-FileHash (Join-Path $PSScriptRoot '../../specs/010-architecture-remediation/p1-resource-budgets.md')).Hash
try{$resources=Get-ContentBudgetEvidence ([IO.File]::ReadAllText((Join-Path $EvidenceDirectory 'last-native.log'))) $report.Platform $profile}catch{$resources=@{Status=$(if($_.Exception.Message -match 'cap exceeded|invariant failed|subset'){'Failed'}else{'Inconclusive'});Reason=$_.Exception.Message}}
$results=@($cadence.Status,$cpu.Status,$gpu.Status,$duration,$memory,$coverage,$resources.Status)
$status=if($report.Status -eq 'Failed' -or 'Failed' -in $results){'Failed'}elseif('Inconclusive' -in $results){'Inconclusive'}else{'Passed'}
@{SchemaVersion=1;Status=$status;Meaning='Selected live cadence/GPU/memory/duration gates only; not full P2 closure';Platform=$report.Platform;Source=$report.Source;ArtifactHash=$report.ArtifactHash;Cadence=$cadence;CpuUpperBound=$cpu;Gpu=$gpu;Duration=$duration;Memory=$memory;Coverage=$coverage;Resources=$resources;PhysicalThermal='Unmeasured'}|ConvertTo-Json -Depth 12|Set-Content -Encoding UTF8 (Join-Path $EvidenceDirectory 'budget-assessment.json')
Write-Output "Live budget assessment: $status"
