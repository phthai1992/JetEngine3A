[CmdletBinding()]
param([string]$OutputDirectory,[ValidateSet('Windows','Android')][string]$Platform='Windows')
$ErrorActionPreference='Stop'
$repo=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
. (Join-Path $repo 'Tests/Validation/ValidationEvidence.ps1')
if(!$OutputDirectory){$OutputDirectory=Join-Path $repo ('Saved/Validation/component-cooker-'+[guid]::NewGuid().ToString('N'))}
$OutputDirectory=[IO.Path]::GetFullPath($OutputDirectory)
if(!$OutputDirectory.StartsWith($repo+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase) -or $OutputDirectory.Substring($repo.Length+1) -notmatch '^(Saved|Intermediate|DerivedData)[\\/]'){throw '[Component.Output] ignored repository output required.'}
if(Test-Path -LiteralPath $OutputDirectory){throw '[Component.Output] use a fresh immutable output directory.'}
New-Item -ItemType Directory -Force $OutputDirectory|Out-Null
$report=@{SchemaVersion=1;Status='Failed';CookedPlatform=$Platform;ExecutionPlatform='WindowsHost';DeviceExecution='NotRun';Cases=@();Commands=@()}
function Artifact([string]$Path){@{Path=[IO.Path]::GetFullPath($Path);Hash=(Get-FileHash -LiteralPath $Path).Hash.ToLowerInvariant()}}
function Native([string]$Name,[string[]]$Arguments,[int]$Expected=0){
    $log=Join-Path $OutputDirectory ('command-'+[guid]::NewGuid().ToString('N')+'.log')
    $res=Invoke-JetProcessLogged -Executable $Name -Arguments $Arguments -Log $log -WorkingDirectory $repo
    $text=$res.Output;$code=$res.ExitCode
    $report.Commands+=@{Tool=$Name;Arguments=$Arguments;ExitCode=$code;Log=(Artifact $log)}
    if(($Expected -eq 0 -and $code -ne 0) -or ($Expected -ne 0 -and $code -eq 0)){throw "[Component.Command] exit $code for $Name; inspect $log"}
    return $text
}
try{
    # Host-native deterministic lifecycle/preload/cancel and real project codec
    # controls are distinct from checking platform-tagged cooked bytes below.
    $native=Join-Path $OutputDirectory 'native'
    $driver=Join-Path $OutputDirectory 'run-native.ps1'
    $quotedRepo=$repo.Replace("'","''");$quotedNative=$native.Replace("'","''")
    [IO.File]::WriteAllText($driver,"& '$quotedRepo/Tests/Validation/run-validation.ps1' -Platform Windows -Configuration Debug -Scope Native -CompositionProfile LevelStreaming -Project Sandbox -SuiteIds @('SceneFrameworkTests','WorldLevelToolTests','SandboxLevelEntry','ContentValidationLevelEntry') -OutputDirectory '$quotedNative'`n")
    $null=Native 'powershell.exe' @('-NoProfile','-ExecutionPolicy','Bypass','-File',$driver)
    $summary=Get-Content -LiteralPath (Join-Path $native 'summary.json') -Raw|ConvertFrom-Json
    if($summary.Status -cne 'Passed'){throw '[Component.Native] required lifecycle/codec/authoring controls did not pass.'}
    $report.Native=Artifact (Join-Path $native 'summary.json')
    $tool=& (Join-Path $repo 'Scripts/Build/BuildWorldLevelTool.ps1') -RepositoryRoot $repo
    foreach($project in @('Sandbox','ContentValidation')){
        $source=Join-Path $OutputDirectory ($project+'-source');New-Item -ItemType Directory -Force $source|Out-Null
        foreach($part in @('Content','Config','Project.psd1')){Copy-Item -LiteralPath (Join-Path $repo "Projects/$project/$part") -Destination $source -Recurse -Force}
        $output=Join-Path $OutputDirectory ($project+'-cooked')
        function Cook {& (Join-Path $repo 'Scripts/Build/CookLevelStreamingContent.ps1') -Project $project -RepositoryRoot $repo -ProjectRoot $source -Platform $Platform -OutputDirectory $output|Out-Null}
        Cook
        $baseline=Get-Content -LiteralPath (Join-Path $output 'manifest.json') -Raw|ConvertFrom-Json
        $mesh=($baseline.Assets|Where-Object Kind -eq 1|Select-Object -First 1).Id;$material=($baseline.Assets|Where-Object Kind -eq 3|Select-Object -First 1).Id
        $descriptor=Join-Path $source 'Project.psd1';$metadata=[IO.File]::ReadAllText($descriptor)
        $metadata=[regex]::Replace($metadata,'SchemaVersion\s*=\s*2','SchemaVersion=3');$metadata=[regex]::Replace($metadata,'Additional(?:World|Level)Roots\s*=\s*@\([^)]*\)',"AdditionalLevelRoots=@()")
        [IO.File]::WriteAllText($descriptor,$metadata)
        [IO.File]::WriteAllText((Join-Path $source 'Config/DefaultEngine.ini'),"[Levels]`nGameDefaultLevel=Content/Levels/ComponentFixture.jetlevel`n")
        $level=Join-Path $source 'Content/Levels/ComponentFixture.jetlevel';$levelId=[guid]::NewGuid().ToString();$owner=[guid]::NewGuid().ToString()
        [IO.File]::WriteAllText($level+'.meta',"format='jetasset'`nversion=1`nassetId='$levelId'`nkind='level'`n")
        $type=if($project -eq 'Sandbox'){'sandbox.health'}else{'validation.lifetime'};$config=if($project -eq 'Sandbox'){'maximum=250'}else{'seconds=0.125'}
        $valid=@"
format='jetlevel'
version=3
name='ComponentFixture'
dependencies=['$mesh','$material']
[[objects]]
id='$owner'
type='jet.scene.object'
dataVersion=1
name='Rig'
updateEnabled=false
visible=true
[objects.transform]
translation=[0,0,0]
rotation=[0,0,0,1]
scale=[1,1,1]
[objects.data]
[[objects.components]]
key='custom'
type='$type'
dataVersion=1
updateEnabled=true
[objects.components.data]
$config
[[objects.components]]
key='body'
type='jet.mesh'
dataVersion=1
[objects.components.scene]
parent='pivot'
[objects.components.scene.transform]
translation=[0,0,3]
rotation=[0,0,0,1]
scale=[1,1,1]
[objects.components.data]
mesh='$mesh'
material='$material'
[[objects.components]]
key='pivot'
type='jet.scene'
dataVersion=1
[objects.components.data]
[[objects.components]]
key='camera'
type='jet.camera'
dataVersion=1
[objects.components.data]
verticalFovRadians=1.0
nearPlane=0.1
farPlane=1000.0
[viewpoint]
object='$owner'
component='camera'
"@
        [IO.File]::WriteAllText($level,$valid);Cook
        $checker=& (Join-Path $repo 'Scripts/Build/BuildAssetCooker.ps1') -RepositoryRoot $repo -Target ($project+'LevelStreamingContentCheck')
        $checked=Native $checker @($output,'--level-roots-only')
        if($checked -notmatch 'components=4;' -or $checked -notmatch 'gameplayConstructors=0'){throw '[Component.Codec] real component preflight witness missing.'}
        $null=Native 'python' @((Join-Path $PSScriptRoot 'WorldLevelWireOracle.py'),$output)
        $before=@{};Get-ChildItem -LiteralPath $output -Recurse -File|ForEach-Object {$before[$_.FullName]=@((Get-FileHash -LiteralPath $_.FullName).Hash,$_.LastWriteTimeUtc.Ticks)}
        Cook
        foreach($path in $before.Keys){if((Get-FileHash -LiteralPath $path).Hash -cne $before[$path][0] -or (Get-Item -LiteralPath $path).LastWriteTimeUtc.Ticks -ne $before[$path][1]){throw '[Component.Determinism] repeated cook changed bytes/timestamps.'}}
        $accepted=(Get-FileHash -LiteralPath (Join-Path $output 'manifest.json')).Hash
        foreach($bad in @($valid.Replace("key='pivot'","key='body'"),$valid.Replace("parent='pivot'","parent='missing'"))){
            [IO.File]::WriteAllText($level,$bad);$rejected=$false;try{Cook}catch{$rejected=$true}
            if(!$rejected -or (Get-FileHash -LiteralPath (Join-Path $output 'manifest.json')).Hash -cne $accepted){throw '[Component.Atomic] malformed graph accepted or replaced package.'}
        }
        $badConfig=if($project -eq 'Sandbox'){'maximum=10001'}else{'seconds=60.25'}
        foreach($bad in @($valid.Replace("dependencies=['$mesh','$material']",'dependencies=[]'),$valid.Replace($config,$badConfig),$valid.Replace("type='$type'","type='missing.component'"),[regex]::Replace($valid,"(type='$type'\r?\ndataVersion=)1",'${1}2'))){
            if($bad -ceq $valid){throw '[Component.Control] negative mutation did not change source.'};[IO.File]::WriteAllText($level,$bad);Cook;$null=Native $checker @($output,'--level-roots-only') 1
        }
        # Generate legacy v2 in this isolated tree, then certify a schema-2
        # in-place upgrade using the real checker before the explicit apply.
        $legacy=@"
format='jetlevel'
version=2
name='Legacy'
dependencies=[]
[[objects]]
id='$owner'
type='jet.scene.object'
dataVersion=1
name='LegacyRig'
updateEnabled=false
visible=true
[objects.transform]
translation=[0,0,0]
rotation=[0,0,0,1]
scale=[1,1,1]
[objects.data]
[objects.visual]
mesh='$mesh'
material='$material'
[viewpoint]
object='$owner'
verticalFovRadians=1.0
nearPlane=0.1
farPlane=1000.0
"@
        [IO.File]::WriteAllText($level,$legacy);$preimage=Get-FileHash -LiteralPath $level;$sidecar=Get-FileHash -LiteralPath ($level+'.meta')
        $plan=Join-Path $OutputDirectory ($project+'-plan.json')
        $null=Native $tool @('migrate-level','--project-root',$source,'--source','Content/Levels/ComponentFixture.jetlevel','--schema','3','--dry-run','--out',$plan)
        if((Get-FileHash -LiteralPath $level).Hash -cne $preimage.Hash){throw '[Component.DryRun] source changed.'}
        $receipt=& (Join-Path $repo 'Scripts/Build/PrepareComponentMigration.ps1') -Project $project -ProjectRoot $source -Plan $plan -OutputDirectory (Join-Path $OutputDirectory ($project+'-candidate'))
        $journal=Join-Path $OutputDirectory ($project+'-transaction/journal.json')
        $null=Native $tool @('migrate-level','--project-root',$source,'--source','Content/Levels/ComponentFixture.jetlevel','--schema','3','--apply','--plan',$plan,'--validation',$receipt,'--journal',$journal)
        if((Get-FileHash -LiteralPath ($level+'.meta')).Hash -cne $sidecar.Hash -or [IO.File]::ReadAllText($level) -notmatch $owner){throw '[Component.Identity] migration changed stable identity.'}
        Cook;$null=Native $checker @($output,'--level-roots-only');$null=Native 'python' @((Join-Path $PSScriptRoot 'WorldLevelWireOracle.py'),$output)
        # Restore the valid custom graph only in the isolated fixture and keep
        # its final real-codec manifest as a separate provenance artifact.
        [IO.File]::WriteAllText($level,$valid);Cook;$null=Native $checker @($output,'--level-roots-only')
        $report.Cases+=@{Project=$project;Status='Passed';Codec=$type;GameplayConstructors=0;StructuralRejections=2;SemanticRejections=4;Checker=(Artifact $checker);Manifest=(Artifact (Join-Path $output 'manifest.json'));Plan=(Artifact $plan);Receipt=(Artifact $receipt);Journal=(Artifact $journal)}
    }
    $report.Status='Passed'
} catch {$report.Reason=$_.Exception.Message;throw} finally {$report|ConvertTo-Json -Depth 12|Set-Content -LiteralPath (Join-Path $OutputDirectory 'report.json') -Encoding UTF8}
Write-Host "Component authoring/cooker fixtures passed for $Platform bytes with Windows host codecs; device execution NotRun."
