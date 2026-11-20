[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$FixtureDirectory,
    [string]$OutputDirectory,
    [string]$EvidenceDirectory,
    [switch]$RunNativeProofs,
    [switch]$SkipGeneration
)
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
. (Join-Path $root 'Tests/Validation/ValidationEvidence.ps1')
function Ignored-Output([string]$Path){
    $full=[IO.Path]::GetFullPath($Path)
    if(!$full.StartsWith($root+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase) -or $full.Substring($root.Length+1).Replace('\','/') -notmatch '^(Saved|Intermediate|DerivedData)/'){throw '[Entry.Output] ignored repository output required.'}
    return $full
}
$FixtureDirectory=[IO.Path]::GetFullPath($FixtureDirectory)
if(!$OutputDirectory){$OutputDirectory=$FixtureDirectory}
$OutputDirectory=Ignored-Output $OutputDirectory
if(!$EvidenceDirectory){$EvidenceDirectory=Join-Path $OutputDirectory ('LevelEntry/e-'+[guid]::NewGuid().ToString('N').Substring(0,8))}
$EvidenceDirectory=Ignored-Output $EvidenceDirectory
New-Item -ItemType Directory -Force $EvidenceDirectory|Out-Null
if(Test-Path (Join-Path $EvidenceDirectory 'host-receipt.json')){throw '[Entry.Evidence] fresh receipt directory required.'}
$source=Get-JetSourceIdentity $root
$graph=& (Join-Path $root 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -Platform Windows -CompositionProfile LevelStreaming
function Invoke-Proof([string]$Executable,[string[]]$ToolArguments,[string]$Log){
    $watch=[Diagnostics.Stopwatch]::StartNew()
    $res=Invoke-JetProcessLogged -Executable $Executable -Arguments $ToolArguments -Log $Log -WorkingDirectory $root
    return @{Artifact=$Executable;ArtifactHash=(Get-FileHash -LiteralPath $Executable).Hash;ExitCode=$res.ExitCode;Log=$Log;LogHash=(Get-FileHash -LiteralPath $Log).Hash;DurationMilliseconds=$watch.ElapsedMilliseconds;Output=$res.Output}
}
if(-not $SkipGeneration){
    & (Join-Path $root 'Scripts/Build/Windows/GenerateJetEngineSolution.ps1') -CompositionProfile LevelStreaming *> (Join-Path $EvidenceDirectory 'generate.log')
    if(!$?){throw '[Entry.Build] Windows host/proof generation failed.'}
}
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$msbuild=& $vswhere -products * -latest -find 'MSBuild/**/Bin/MSBuild.exe'|Select-Object -First 1
if(!$msbuild){throw '[Entry.Build] MSBuild unavailable.'}
$targets=@('SandboxLevelEntryHost','ContentValidationLevelEntryHost')
if($RunNativeProofs){$targets+=@('GameFrameworkTests','SandboxLevelEntryTests','ContentValidationLevelEntryTests')}
foreach($target in $targets){
    $buildRes=Invoke-JetProcessLogged -Executable $msbuild -Arguments @((Join-Path $root "$($graph.Paths.WindowsBuildRoot)/$target.vcxproj"),'/p:Configuration=Debug;Platform=x64','/m','/nr:false','/nologo') -Log (Join-Path $EvidenceDirectory ('build-'+$target+'.log')) -WorkingDirectory $root
    if($buildRes.ExitCode -ne 0){throw "[Entry.Build] $target failed; no setup/behavior pass is inferred."}
}
$previousFixtures=$env:JETENGINE_COOKED_FIXTURES
try{
    if($RunNativeProofs){
        $env:JETENGINE_COOKED_FIXTURES=$FixtureDirectory
        $provider=Invoke-Proof (Join-Path $root "$($graph.Paths.WindowsBinaryRoot)/Debug/JetEngineSandboxGameFrameworkTests.exe") @() (Join-Path $EvidenceDirectory 'leased-provider.log')
        if($provider.ExitCode -ne 0){throw '[Entry.Provider] factory/lease/provider suite failed before concrete proof execution.'}
    }
    $hostRecords=@();$inputs=@();$outputs=@()
    foreach($project in @('Sandbox','ContentValidation')){
        $input=Join-Path $FixtureDirectory "LevelStreaming/$project"
        $index=Join-Path $input 'index.txt'
        if(!(Test-Path -LiteralPath $index)){throw '[Entry.Input] baseline kind-5/technical fixtures are required.'}
        $inputs+=@{Path=$index;Hash=(Get-FileHash -LiteralPath $index).Hash}
        $destination=Ignored-Output (Join-Path $OutputDirectory "LevelEntry/$project")
        $tool=Join-Path $root "$($graph.Paths.WindowsBinaryRoot)/Debug/${project}LevelEntryHost.exe"
        $prepared=Invoke-Proof $tool @('--prepare',$input,$destination) (Join-Path $EvidenceDirectory ($project+'-host.log'))
        $hostRecords+=$prepared
        if($prepared.ExitCode -ne 0){@{Status='Failed';Source=$source;Inputs=$inputs;Tools=$hostRecords}|ConvertTo-Json -Depth 12|Set-Content -Encoding UTF8 (Join-Path $EvidenceDirectory 'host-receipt.json');throw "[Entry.Host] $project real-codec preparation failed."}
        $outputs+=@(Get-ChildItem -LiteralPath $destination -Recurse -File|ForEach-Object {@{Path=$_.FullName;Hash=(Get-FileHash -LiteralPath $_.FullName).Hash}})
    }
    @{SchemaVersion=1;Status='Passed';Source=$source;CatalogHash=$graph.GraphProvenance.CatalogHash;Inputs=$inputs;Artifacts=$outputs;Tools=$hostRecords;Kind4Records=0;GameplayConstructors=0}|ConvertTo-Json -Depth 14|Set-Content -Encoding UTF8 (Join-Path $EvidenceDirectory 'host-receipt.json')
    if($RunNativeProofs){
        $env:JETENGINE_COOKED_FIXTURES=$OutputDirectory;$nativeRecords=@();$passed=$true
        foreach($project in @('Sandbox','ContentValidation')){
            $binary=Join-Path $root "$($graph.Paths.WindowsBinaryRoot)/Debug/${project}LevelEntryTests.exe"
            $result=Invoke-Proof $binary @() (Join-Path $EvidenceDirectory ($project+'-native.log'));$nativeRecords+=$result
            if($result.ExitCode -ne 0 -or $result.Output -notmatch '(?m)^1/1 tests passed\s*$'){$passed=$false}
        }
        @{SchemaVersion=1;Status=$(if($passed){'Passed'}else{'Failed'});Source=$source;CatalogHash=$graph.GraphProvenance.CatalogHash;Provider=$provider;HostReceiptHash=(Get-FileHash (Join-Path $EvidenceDirectory 'host-receipt.json')).Hash;Native=$nativeRecords}|ConvertTo-Json -Depth 14|Set-Content -Encoding UTF8 (Join-Path $EvidenceDirectory 'native-receipt.json')
        if(!$passed){throw '[Entry.Native] independent concrete behavior proof failed; inspect separate native logs.'}
    }
    $after=Get-JetSourceIdentity $root
    if($after.Revision -cne $source.Revision -or $after.BuildFingerprint -cne $source.BuildFingerprint){throw '[Entry.Source] build inputs changed during proof preparation/execution.'}
}finally{$env:JETENGINE_COOKED_FIXTURES=$previousFixtures}
Write-Host "Level-entry preparation/proof evidence: $EvidenceDirectory"
