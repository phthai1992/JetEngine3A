[CmdletBinding()]
param([string]$OutputDirectory,[ValidateSet('Windows','Android')][string]$Platform='Windows')
$ErrorActionPreference='Stop'
$repo=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
if(!$OutputDirectory){$OutputDirectory=Join-Path $repo ('Saved/Validation/level-centric-'+[guid]::NewGuid().ToString('N'))}
$OutputDirectory=[IO.Path]::GetFullPath($OutputDirectory)
if(!$OutputDirectory.StartsWith($repo+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase) -or $OutputDirectory.Substring($repo.Length+1) -notmatch '^(Saved|Intermediate|DerivedData)[\\/]'){throw 'Ignored repository output required.'}
New-Item -ItemType Directory -Force $OutputDirectory|Out-Null
$graphRoot=Join-Path $OutputDirectory 'graph-source'
$catalog=Import-PowerShellDataFile (Join-Path $repo 'Scripts/Build/JetEngineModules.psd1')
$graphFiles=@('Scripts/Build/JetEngineModules.psd1','Scripts/Build/Windows/JetEngineBuild.psd1','Scripts/Build/Android/JetEngineAndroidBuild.psd1',$catalog.HostCapabilities.TomlPlusPlus.Header,$catalog.HostCapabilities.TomlPlusPlus.License)
foreach($relative in $graphFiles){$target=Join-Path $graphRoot $relative;New-Item -ItemType Directory -Force (Split-Path -Parent $target)|Out-Null;Copy-Item -LiteralPath (Join-Path $repo $relative) -Destination $target}
foreach($name in @('Sandbox','ContentValidation')){
    $descriptorPath="Projects/$name/Project.psd1";$target=Join-Path $graphRoot $descriptorPath;New-Item -ItemType Directory -Force (Split-Path -Parent $target)|Out-Null
    [IO.File]::WriteAllText($target,([IO.File]::ReadAllText((Join-Path $repo $descriptorPath)).Replace('SchemaVersion=2','SchemaVersion=3')))
    $descriptor=Import-PowerShellDataFile $target
    foreach($header in @($descriptor.ApplicationHeader,$descriptor.LevelStreamingApplicationHeader)){$relative=$descriptor.PublicRoot+'/'+$header;$target=Join-Path $graphRoot $relative;New-Item -ItemType Directory -Force (Split-Path -Parent $target)|Out-Null;Copy-Item -LiteralPath (Join-Path $repo $relative) -Destination $target}
}
$graphCases=@()
foreach($selectedPlatform in @('Windows','Android')){foreach($profile in @('Legacy','PlayObjects','LevelStreaming')){foreach($name in @('Sandbox','ContentValidation')){
    $graph=& (Join-Path $repo 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -RepositoryRoot $graphRoot -Platform $selectedPlatform -CompositionProfile $profile -Project $name
    if(!$graph.Projects.Count -or ($selectedPlatform -eq 'Android' -and $graph.SelectedProject.SchemaVersion -ne 3)){throw '[LevelCentric.Graph] schema-3 metadata rejected or lost.'}
    $graphCases+=@{Platform=$selectedPlatform;Profile=$profile;Project=$name;Status='Passed'}
}}}
$cases=@()
foreach($project in @('Sandbox','ContentValidation')){
    $source=Join-Path $OutputDirectory ($project+'-source')
    New-Item -ItemType Directory -Force $source|Out-Null
    foreach($part in @('Content','Config','Project.psd1')){Copy-Item -LiteralPath (Join-Path $repo "Projects/$project/$part") -Destination $source -Recurse -Force}
    $output=Join-Path $OutputDirectory ($project+'-cooked')
    function Cook {& (Join-Path $repo 'Scripts/Build/CookLevelStreamingContent.ps1') -Project $project -RepositoryRoot $repo -ProjectRoot $source -Platform $Platform -OutputDirectory $output|Out-Null}
    Cook
    $legacy=Get-Content -Raw (Join-Path $output 'manifest.json')|ConvertFrom-Json
    $technical=@{};foreach($asset in $legacy.Assets|Where-Object Kind -le 3){$technical[$asset.Id]=@($asset.Key,$asset.Digest)}
    $mainId=[guid]::NewGuid().ToString();$emptyId=[guid]::NewGuid().ToString();$editorId=[guid]::NewGuid().ToString()
    foreach($entry in @(@('Main',$mainId),@('Empty',$emptyId),@('EditorOnly',$editorId))){
        $path=Join-Path $source ('Content/Levels/'+$entry[0]+'.jetlevel')
        [IO.File]::WriteAllText($path,"format='jetlevel'`nversion=2`nname='$($entry[0])'`ndependencies=[]`nobjects=[]`n"+$(if($entry[0] -eq 'Main'){"initialStreamingLevels=['Content/Levels/RoomA.jetlevel']`n"}else{''}))
        [IO.File]::WriteAllText($path+'.meta',"format='jetasset'`nversion=1`nassetId='$($entry[1])'`nkind='level'`n")
    }
    $descriptor=Join-Path $source 'Project.psd1';$metadata=[IO.File]::ReadAllText($descriptor)
    $metadata=$metadata.Replace('SchemaVersion=2','SchemaVersion=3')
    $metadata=[regex]::Replace($metadata,'Additional(?:World|Level)Roots\s*=\s*@\([^)]*\)',"AdditionalLevelRoots=@('Content/Levels/RoomB.jetlevel','Content/Levels/Empty.jetlevel')")
    [IO.File]::WriteAllText($descriptor,$metadata)
    $ini=Join-Path $source 'Config/DefaultEngine.ini';$config="[Levels]`nGameDefaultLevel=Content/Levels/Main.jetlevel`nEditorStartupLevel=Content/Levels/EditorOnly.jetlevel`n"
    [IO.File]::WriteAllText($ini,$config)
    Cook
    $manifest=Get-Content -Raw (Join-Path $output 'manifest.json')|ConvertFrom-Json
    if($manifest.SchemaVersion -ne 2 -or $manifest.StartupLevel -ne $mainId -or @($manifest.Assets|Where-Object Kind -eq 4).Count -ne 0 -or $manifest.PSObject.Properties.Name -contains 'StartupWorld' -or $manifest.PSObject.Properties.Name -contains 'WorldRoots' -or @($manifest.LevelRoots).Count -ne 3 -or $emptyId -notin $manifest.Assets.Id -or $editorId -in $manifest.Assets.Id){throw '[LevelCentric.Roots] exact tagged Level-root closure failed.'}
    foreach($asset in $manifest.Assets|Where-Object Kind -le 3){if($asset.Key -cne $technical[$asset.Id][0] -or $asset.Digest -cne $technical[$asset.Id][1]){throw '[LevelCentric.Technical] unchanged source bytes/keys changed.'}}
    & python (Join-Path $PSScriptRoot 'WorldLevelWireOracle.py') $output
    if($LASTEXITCODE){throw '[LevelCentric.Oracle] independent wire/key/closure rejected.'}
    $composition=Join-Path $OutputDirectory ($project+'-composition')
    & (Join-Path $repo 'Scripts/Build/GenerateLevelStreamingComposition.ps1') -Project $project -ProjectRoot $source -RepositoryRoot $repo -Platform $Platform -OutputDirectory $composition|Out-Null
    $header=[IO.File]::ReadAllText((Join-Path $composition 'JetEngineProjectSelection.h'))
    if($header -notmatch 'boot.rootKind=EngineRuntime::ContentRootKind::LevelDocument' -or $header -notmatch 'boot.level=' -or $header -match 'boot.world='){throw '[LevelCentric.Boot] expected named tagged Level boot with invalid World identity.'}
    if($Platform -eq 'Android'){
        $zipCode=@'
import json,pathlib,sys,zipfile
root=pathlib.Path(sys.argv[1]); manifest=json.loads((root/'manifest.json').read_text(encoding='utf-8-sig'))
with zipfile.ZipFile(sys.argv[2],'w',compression=zipfile.ZIP_STORED) as archive:
    archive.write(root/'manifest.json','assets/Cooked/manifest.json')
    for asset in manifest['Assets']:
        if len(sys.argv)>3 and asset['Id']==manifest['LevelRoots'][0]: continue
        archive.write(root/asset['Path'],'assets/Cooked/'+asset['Path'])
'@
        $archive=Join-Path $OutputDirectory ($project+'-closure.zip');& python -c $zipCode $output $archive
        if($LASTEXITCODE){throw '[LevelCentric.Archive] fixture creation failed.'}
        & (Join-Path $PSScriptRoot 'android-package-validation.ps1') -CookedArchiveOnly $archive -Project $project -CompositionProfile LevelStreaming
        $badArchive=Join-Path $OutputDirectory ($project+'-missing-root.zip');& python -c $zipCode $output $badArchive omit
        $rejected=$false;try{& (Join-Path $PSScriptRoot 'android-package-validation.ps1') -CookedArchiveOnly $badArchive -Project $project -CompositionProfile LevelStreaming}catch{$rejected=$true}
        if(!$rejected){throw '[LevelCentric.Archive] omitted additional root was accepted.'}
    }
    $before=@{};Get-ChildItem -LiteralPath $output -Recurse -File|ForEach-Object {$before[$_.FullName]=@((Get-FileHash -LiteralPath $_.FullName).Hash,$_.LastWriteTimeUtc.Ticks)}
    Cook
    foreach($path in $before.Keys){if((Get-FileHash -LiteralPath $path).Hash -cne $before[$path][0] -or (Get-Item -LiteralPath $path).LastWriteTimeUtc.Ticks -ne $before[$path][1]){throw '[LevelCentric.Determinism] bytes/timestamps changed.'}}
    $accepted=(Get-FileHash -LiteralPath (Join-Path $output 'manifest.json')).Hash
    foreach($invalid in @($config.Replace('EditorOnly.jetlevel','Missing.jetlevel'),$config.Replace('Main.jetlevel','Missing.jetlevel'),($config+"[Worlds]`nGameDefaultWorld=Content/Worlds/Default.jetworld`n"))){
        [IO.File]::WriteAllText($ini,$invalid);$rejected=$false;try{Cook}catch{$rejected=$true}
        if(!$rejected -or (Get-FileHash -LiteralPath (Join-Path $output 'manifest.json')).Hash -cne $accepted){throw '[LevelCentric.Atomic] rejected root replaced accepted package.'}
    }
    [IO.File]::WriteAllText($ini,$config)
    $main=Join-Path $source 'Content/Levels/Main.jetlevel';$original=[IO.File]::ReadAllText($main)
    [IO.File]::WriteAllText($main,$original.Replace('RoomA.jetlevel','Main.jetlevel'))
    $rejected=$false;try{Cook}catch{$rejected=$true};if(!$rejected){throw '[LevelCentric.Self] self reference accepted.'}
    [IO.File]::WriteAllText($main,$original)
    $empty=Join-Path $source 'Content/Levels/Empty.jetlevel';$emptyText=[IO.File]::ReadAllText($empty)
    [IO.File]::WriteAllText($main,$original.Replace('RoomA.jetlevel','Empty.jetlevel'))
    [IO.File]::WriteAllText($empty,$emptyText+"initialStreamingLevels=['Content/Levels/Main.jetlevel']`n")
    $rejected=$false;try{Cook}catch{$rejected=$true};if(!$rejected -or (Get-FileHash -LiteralPath (Join-Path $output 'manifest.json')).Hash -cne $accepted){throw '[LevelCentric.Cycle] cycle accepted or changed prior package.'}
    [IO.File]::WriteAllText($main,$original);[IO.File]::WriteAllText($empty,$emptyText)
    $cases+=@{Project=$project;Platform=$Platform;Status='Passed';ManifestHash=$accepted;CatalogCount=$manifest.Assets.Count;LevelRoots=$manifest.LevelRoots}
}
@{Status='Passed';Graphs=$graphCases;Cases=$cases}|ConvertTo-Json -Depth 8|Set-Content -LiteralPath (Join-Path $OutputDirectory 'report.json') -Encoding UTF8
Write-Host 'Two-project Level-root deterministic closure and rejected-publication fixtures passed.'
