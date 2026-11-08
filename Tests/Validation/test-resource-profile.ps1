[CmdletBinding()]
param([switch]$SkipGeneration)
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
. (Join-Path $PSScriptRoot 'ValidationEvidence.ps1')
$profile='Docs/Validation/resource-budgets.md'
$new=[IO.File]::ReadAllText((Join-Path $root $profile))
$sections=[regex]::Split($new,'(?m)^## Component admission \(ADR-0027\)\r?$')
if($sections.Count -ne 2){throw '[Profile.Values] missing component admission profile.'}
# Retain the original L3 table baseline independently of ADR-0027's added table.
# Both exact tables are frozen; the component extension never raises old pools.
$sha=[Security.Cryptography.SHA256]::Create()
try{
    $expected=@('45e91dd3bc7de8a9db3de7a2983c51bed69139286dd13f1fb56d34957e087baa','a25829d9ed8e7d905c0d14ce4a50b74ffc5a1d2a2681f2280de2082df3c4ac15')
    for($index=0;$index -lt $sections.Count;++$index){
        $rows=@([regex]::Matches($sections[$index],'(?m)^\|[^\r\n]+\|$')|ForEach-Object {$_.Value})
        $tableHash=([BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes(($rows -join "`n"))))).Replace('-','').ToLowerInvariant()
        if($tableHash -ne $expected[$index]){throw '[Profile.Values] normative limits changed.'}
    }
}finally{$sha.Dispose()}
foreach($literal in @('1024','reserve','Cancellation','overflow','Retiring','alignment','CapacityExceeded')){
    if($new -notmatch [regex]::Escape($literal)){throw "[Profile.Semantics] missing $literal"}
}
$scratch=Join-Path ([IO.Path]::GetTempPath()) ('JetEngine-ProfileFixture-'+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory $scratch|Out-Null
& git init --quiet $scratch;if($LASTEXITCODE){throw 'fixture init'}
& git -C $scratch fetch --quiet --depth=1 $root HEAD;if($LASTEXITCODE){throw 'fixture fetch'}
$rev=(& git -C $root rev-parse HEAD).Trim();& git -C $scratch update-ref HEAD $rev;if($LASTEXITCODE){throw 'fixture ref'}
$copy=Join-Path $scratch $profile;New-Item -ItemType Directory -Force (Split-Path -Parent $copy)|Out-Null
Copy-Item -LiteralPath (Join-Path $root $profile) -Destination $copy
$before=Get-JetSourceIdentity $scratch
Add-Content -LiteralPath $copy 'fixture profile mutation'
$after=Get-JetSourceIdentity $scratch
if($before.BuildFingerprint -eq $after.BuildFingerprint){throw '[Profile.Binding] profile excluded from native build identity.'}
$bundle=Join-Path (Split-Path -Parent $scratch) ('JetEngineProfile-'+[guid]::NewGuid().ToString('N')+'.json')
# Keep source current so this control can only reject the stale profile binding.
@{SchemaVersion=1;Status='Passed';Source=$after;ProfileHash=(Get-FileHash (Join-Path $root $profile)).Hash;Legs=@()}|ConvertTo-Json -Depth 8|Set-Content -Encoding UTF8 $bundle
$rejected=$false;try{Assert-JetMilestoneEvidence $bundle $scratch @()}catch{$rejected=$_.Exception.Message -match '^\[Evidence.Milestone\].*profile'}
if(!$rejected){throw '[Profile.Binding] stale receipt accepted.'}
Remove-Item -LiteralPath $copy
$rejected=$false;try{Get-JetSourceIdentity $scratch}catch{$rejected=$_.Exception.Message -match '^\[Evidence.Profile\]'}
if(!$rejected){throw '[Profile.Missing] missing profile accepted.'}
if(!$SkipGeneration){
    $hash=(Get-FileHash -LiteralPath (Join-Path $root $profile)).Hash
    foreach($platform in @('Windows','Android')){foreach($project in @('Sandbox','ContentValidation')){foreach($composition in @('Legacy','PlayObjects','LevelStreaming')){
        $out=Join-Path $root "Intermediate/DocumentationCleanup/Profile/$platform/$project/$composition"
        $generated=& (Join-Path $root 'Scripts/Build/GenerateProjectComposition.ps1') -Platform $platform -Project $project -CompositionProfile $composition -OutputDirectory $out
        $header=Join-Path $out 'JetEngineProjectSelection.h'
        if(!(Test-Path -LiteralPath $header) -or !([IO.File]::ReadAllText($header).Contains($hash))){throw "[Profile.Generation] actual hash missing: $platform/$project/$composition"}
        Write-Host "PASS actual profile hash: $platform/$project/$composition"
    }}}
}
Write-Host 'PASS unchanged limits, profile inclusion, mutation/stale rejection and missing input.'
