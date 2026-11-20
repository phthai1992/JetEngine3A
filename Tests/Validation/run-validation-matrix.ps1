[CmdletBinding()]
param(
    [ValidateSet('Windows','Android','All')][string]$Platform='Windows',
    [ValidateSet('All','Debug','Release','Automation')][string]$Configuration='All',
    [ValidateSet('All','Sandbox','ContentValidation')][string]$Project='All',
    [ValidateSet('All','Legacy','PlayObjects','LevelStreaming')][string]$CompositionProfile='All',
    [ValidateSet('All','Native','Fixtures')][string]$Scope='All',
    [string]$DeviceSerial,
    [ValidateRange(0,65535)][int]$AdbServerPort=0,
    [ValidateSet('NativeArm64','MuMu')][string]$DeviceKind='NativeArm64',
    [switch]$Resume,
    [switch]$Fresh,
    [switch]$List,
    [string]$OutputDirectory
)
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
. (Join-Path $PSScriptRoot 'ValidationEvidence.ps1')
. (Join-Path $PSScriptRoot 'ValidationReuse.ps1')
$inventory=Import-PowerShellDataFile (Join-Path $PSScriptRoot 'JetEngineValidation.psd1')
$platforms=if($Platform -eq 'All'){@('Windows','Android')}else{@($Platform)}
[string[]]$projects=if($Project -eq 'All'){@('Sandbox','ContentValidation')}else{@($Project)}
[string[]]$profiles=if($CompositionProfile -eq 'All'){@('Legacy','PlayObjects','LevelStreaming')}else{@($CompositionProfile)}
if($Resume -and $Fresh){throw '[Matrix.Selection] Fresh and Resume are mutually exclusive.'}
$cells=@()
foreach($selectedPlatform in $platforms){
    $configurations=if($Configuration -eq 'All'){@($inventory.Configurations[$selectedPlatform])}else{@($Configuration)}
    if(@($configurations|Where-Object {$_ -notin $inventory.Configurations[$selectedPlatform]}).Count){throw '[Matrix.Selection] unsupported platform/configuration pair.'}
    if($Scope -ne 'Fixtures'){
        foreach($profile in $profiles){foreach($config in $configurations){foreach($selectedProject in $projects){
            $cells+=@{Id="$selectedPlatform-$profile-$config-$selectedProject";Platform=$selectedPlatform;Configuration=$config;Project=$selectedProject;Profile=$profile;Scope='Native'}
        }}}
    }
    if($Scope -ne 'Native'){
        $cells+=@{Id="$selectedPlatform-Fixtures";Platform=$selectedPlatform;Configuration='Debug';Project=$projects[0];Profile=$profiles[0];Scope='Fixtures'}
    }
}
if($List){$cells|ForEach-Object {$_.Id};return}
if('Android' -in $platforms -and $Scope -ne 'Fixtures' -and -not $DeviceSerial){throw '[Matrix.Device] an explicitly authorized device serial is required before starting the matrix.'}
if(-not $OutputDirectory){
    if($Resume){throw '[Matrix.Output] Resume requires the original OutputDirectory.'}
    $OutputDirectory=Join-Path $root ('Saved/Validation/matrix-'+[guid]::NewGuid().ToString('N').Substring(0,8))
}
$OutputDirectory=Assert-JetValidationOutput $root $OutputDirectory
$planPath=Join-Path $OutputDirectory 'matrix.json'
$source=Get-JetSourceIdentity $root
$selectionKey=Get-JetValidationKey $source (@($cells|ForEach-Object {"$($_.Id)|$($_.Platform)|$($_.Configuration)|$($_.Project)|$($_.Profile)|$($_.Scope)"})+@($Scope,$DeviceSerial,[string]$AdbServerPort,$DeviceKind))
if($Resume){
    $plan=Read-JetJson $planPath
    if($plan.SchemaVersion -ne 1 -or $plan.Key -cne $selectionKey){throw '[Matrix.Resume] source or selection changed; choose a new matrix directory.'}
}else{
    if(Test-Path -LiteralPath $OutputDirectory){throw '[Matrix.Output] choose a new matrix directory, or use Resume for an existing matrix.'}
    New-Item -ItemType Directory -Force $OutputDirectory|Out-Null
    @{SchemaVersion=1;Key=$selectionKey;Source=$source;Cells=$cells}|ConvertTo-Json -Depth 8|Set-Content -LiteralPath $planPath -Encoding UTF8
}
$tools=@{}
foreach($selectedPlatform in $platforms){
    $tools[$selectedPlatform]=Get-JetValidationTools $root $selectedPlatform
}
$watch=[Diagnostics.Stopwatch]::StartNew()
$outcomes=@()
$failed=$false
foreach($cell in $cells){
    Assert-JetValidationSource $root $source
    $toolKey=$tools[$cell.Platform].Key
    $cellRoot=Join-Path $OutputDirectory ('cells/'+$cell.Id)
    $selected=$null
    if($Resume -and (Test-Path -LiteralPath $cellRoot)){
        foreach($attempt in Get-ChildItem -LiteralPath $cellRoot -Directory|Sort-Object LastWriteTimeUtc -Descending){
            $path=Join-Path $attempt.FullName "$($cell.Platform)-$($cell.Configuration)/report.json"
            if(Test-JetValidationSnapshot $path $source $cell.Platform $cell.Configuration $cell.Project $cell.Profile $cell.Scope $toolKey){$selected=$path;break}
        }
    }
    $disposition='Resumed'
    if(-not $selected){
        $disposition='Executed'
        $attempt=Join-Path $cellRoot ([guid]::NewGuid().ToString('N').Substring(0,8))
        New-Item -ItemType Directory -Force $attempt|Out-Null
        $arguments=@('-NoProfile','-InputFormat','None','-ExecutionPolicy','Bypass','-File',(Join-Path $PSScriptRoot 'run-validation.ps1'),
            '-Platform',$cell.Platform,'-Configuration',$cell.Configuration,'-Scope',$cell.Scope,
            '-Project',$cell.Project,'-CompositionProfile',$cell.Profile,'-OutputDirectory',$attempt)
        if($cell.Platform -eq 'Android' -and $cell.Scope -ne 'Fixtures'){$arguments+=@('-DeviceSerial',$DeviceSerial,'-AdbServerPort',[string]$AdbServerPort,'-DeviceKind',$DeviceKind)}
        if($Fresh){$arguments+='-Fresh'}
        Write-Host "Running $($cell.Id)"
        $previous=$ErrorActionPreference;$ErrorActionPreference='Continue'
        try{& powershell.exe @arguments *> (Join-Path $attempt 'run.log');$code=$LASTEXITCODE}
        finally{$ErrorActionPreference=$previous}
        $selected=Join-Path $attempt "$($cell.Platform)-$($cell.Configuration)/report.json"
        if($code -ne 0 -or -not(Test-Path -LiteralPath $selected)){
            $outcomes+=@{Id=$cell.Id;Status='Failed';ExitCode=$code;OutputDirectory=$attempt}
            $failed=$true;break
        }
        try{
            Assert-JetValidationSource $root $source
            Save-JetValidationSnapshot $selected (Join-Path $OutputDirectory 'artifacts')
        }catch{
            $outcomes+=@{Id=$cell.Id;Status='Failed';Reason=$_.Exception.Message;OutputDirectory=$attempt}
            $failed=$true;break
        }
    }
    $report=Read-JetJson $selected
    if($report.Status -ne 'Passed'){$failed=$true}
    $outcomes+=@{Id=$cell.Id;Status=$report.Status;Disposition=$disposition;Report=$selected;Hash=(Get-FileHash -LiteralPath $selected).Hash;DurationMilliseconds=$report.DurationMilliseconds}
    Write-Host "$($cell.Id): $($report.Status) ($disposition)"
    if($failed){break}
}
$summaryDirectory=Join-Path $OutputDirectory ('runs/'+[guid]::NewGuid().ToString('N').Substring(0,8))
New-Item -ItemType Directory -Force $summaryDirectory|Out-Null
$summaryPath=Join-Path $summaryDirectory 'summary.json'
$complete=-not $failed -and $outcomes.Count -eq $cells.Count
@{SchemaVersion=1;Status=$(if($complete){'Passed'}else{'Failed'});Scope='ValidationMatrix';Source=$source
  ExpectedCells=@($cells.Id);Cells=$outcomes;DurationMilliseconds=$watch.ElapsedMilliseconds}|
    ConvertTo-Json -Depth 12|Set-Content -LiteralPath $summaryPath -Encoding UTF8
@{Path=$summaryPath;Hash=(Get-FileHash -LiteralPath $summaryPath).Hash}|ConvertTo-Json|Set-Content -LiteralPath (Join-Path $OutputDirectory 'latest.json') -Encoding UTF8
Write-Host "Matrix evidence: $summaryPath"
if(-not $complete){exit 1}
