[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$OutputDirectory,[ValidateSet('Windows','Android')][string]$Platform='Windows')
$ErrorActionPreference='Stop'
$repoRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
. (Join-Path $PSScriptRoot 'LegacyWorldFixture.ps1')
$output=[IO.Path]::GetFullPath($OutputDirectory)
if(!$output.StartsWith($repoRoot+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase) -or $output.Replace([IO.Path]::DirectorySeparatorChar,'/') -notmatch '/(Intermediate|DerivedData|Saved)/'){throw '[Startup.Fixture] ignored repository output required.'}
foreach($project in @('Sandbox')){
    $destination=Join-Path $output ('LevelStreaming/'+$project)
    $legacySource=Join-Path (Split-Path -Parent $output) ('startup-legacy-source/'+$project);if(Test-Path -LiteralPath $legacySource){Remove-Item -LiteralPath $legacySource -Recurse -Force};New-Item -ItemType Directory -Force $legacySource|Out-Null
    foreach($part in @('Content','Config','Project.psd1')){Copy-Item -LiteralPath (Join-Path $repoRoot "Projects/$project/$part") -Destination $legacySource -Recurse -Force}
    Set-LegacyWorldFixture $legacySource
    & (Join-Path $repoRoot 'Scripts/Build/CookLevelStreamingContent.ps1') -Project $project -ProjectRoot $legacySource -RepositoryRoot $repoRoot -OutputDirectory $destination -Platform $Platform|Out-Null
    $badSource=Join-Path (Split-Path -Parent $output) ('startup-invalid-source/'+$project)
    if(Test-Path -LiteralPath $badSource){Remove-Item -LiteralPath $badSource -Recurse -Force}
    New-Item -ItemType Directory -Force $badSource|Out-Null
    foreach($part in @('Content','Config','Project.psd1')){Copy-Item -LiteralPath (Join-Path $repoRoot "Projects/$project/$part") -Destination $badSource -Recurse -Force}
    Set-LegacyWorldFixture $badSource
    $room=Join-Path $badSource 'Content/Levels/RoomA.jetlevel';$roomText=[IO.File]::ReadAllText($room)
    if($project -eq 'Sandbox'){$roomText=$roomText.Replace('speed = 0.75',"speed = 'invalid'")}else{$roomText=$roomText.Replace('code = 17',"code = 'invalid'")}
    [IO.File]::WriteAllText($room,$roomText)
    $invalid=Join-Path $destination 'InvalidConfig'
    & (Join-Path $repoRoot 'Scripts/Build/CookLevelStreamingContent.ps1') -Project $project -ProjectRoot $badSource -RepositoryRoot $repoRoot -OutputDirectory $invalid -Platform $Platform|Out-Null
    foreach($name in @('Default','Alternate')){
        $worldDoc=Get-Content -Raw (Join-Path $repoRoot "Projects/$project/Content/Worlds/$name.jetworld")
        if($worldDoc -notmatch "assetId\s*=\s*'([0-9a-f-]{36})'"){throw '[Startup.Fixture] source identity missing.'}
        $identity=$Matches[1]
        [IO.File]::WriteAllText((Join-Path $destination ($name+'.txt')),$identity)
        [IO.File]::WriteAllText((Join-Path $invalid ($name+'.txt')),$identity)
    }
    # Isolated schema-3 sources exercise the production factories without
    # migrating either project's authored configuration/content.
    $levelSource=Join-Path (Split-Path -Parent $output) ('level-root-source/'+$project)
    if(Test-Path -LiteralPath $levelSource){Remove-Item -LiteralPath $levelSource -Recurse -Force}
    New-Item -ItemType Directory -Force $levelSource|Out-Null
    foreach($part in @('Content','Config','Project.psd1')){Copy-Item -LiteralPath (Join-Path $repoRoot "Projects/$project/$part") -Destination $levelSource -Recurse -Force}
    $metadata=Join-Path $levelSource 'Project.psd1';$text=[IO.File]::ReadAllText($metadata).Replace('SchemaVersion=2','SchemaVersion=3')
    $text=[regex]::Replace($text,'Additional(?:World|Level)Roots\s*=\s*@\([^)]*\)',"AdditionalLevelRoots=@('Content/Levels/AlternateMain.jetlevel','Content/Levels/Empty.jetlevel','Content/Levels/RoomB.jetlevel','Content/Levels/ComponentsEntry.jetlevel')")
    [IO.File]::WriteAllText($metadata,$text)
    $nestedRoom=Join-Path $levelSource 'Content/Levels/RoomA.jetlevel'
    $nestedBody=[IO.File]::ReadAllText($nestedRoom).Replace('version = 1','version = 2')
    [IO.File]::WriteAllText($nestedRoom,"initialStreamingLevels=['Content/Levels/RoomB.jetlevel']`n"+$nestedBody)
    $mainBody=[IO.File]::ReadAllText((Join-Path $levelSource 'Content/Levels/Common.jetlevel')).Replace('version = 1','version = 2')
    $mainBody=[regex]::Replace($mainBody,"(?m)^assetId\s*=.*\r?\n",'')
    $worldBody=[IO.File]::ReadAllText((Join-Path $levelSource 'Content/Worlds/Default.jetworld'))
    $viewpoint=[regex]::Match($worldBody,'(?s)\[viewpoint\](.*?)(?=\[\[|\z)').Value
    $viewpoint=[regex]::Replace($viewpoint,"(?m)^level\s*=.*\r?\n",'')
    foreach($entry in @(@('Main','RoomA'),@('AlternateMain','RoomB'),@('Empty',''))){
        $name=$entry[0];$identity=[guid]::NewGuid().ToString();$path=Join-Path $levelSource ('Content/Levels/'+$name+'.jetlevel')
        $body=if($name -eq 'Empty'){"format='jetlevel'`nversion=2`nassetId='$identity'`nname='Empty'`ndependencies=[]`nobjects=[]`n"}else{"assetId='$identity'`ninitialStreamingLevels=['Content/Levels/$($entry[1]).jetlevel']`n"+$mainBody+"`n"+$viewpoint}
        [IO.File]::WriteAllText($path,$body)
    }
    $ini=Join-Path $levelSource 'Config/DefaultEngine.ini'
    foreach($selection in @(@('LevelRoot','Main'),@('LevelRootAlternate','AlternateMain'),@('LevelRootEmpty','Empty'),@('LevelRootInvalidConfig','Main'))){
        [IO.File]::WriteAllText($ini,"[Levels]`nGameDefaultLevel=Content/Levels/$($selection[1]).jetlevel`n")
        if($selection[0] -eq 'LevelRootInvalidConfig'){
            $room=Join-Path $levelSource 'Content/Levels/RoomA.jetlevel';$text=[IO.File]::ReadAllText($room)
            $text=if($project -eq 'Sandbox'){$text.Replace('speed = 0.75',"speed = 'invalid'")}else{$text.Replace('code = 17',"code = 'invalid'")}
            [IO.File]::WriteAllText($room,$text)
        }
        $target=Join-Path $destination $selection[0]
        & (Join-Path $repoRoot 'Scripts/Build/CookLevelStreamingContent.ps1') -Project $project -ProjectRoot $levelSource -RepositoryRoot $repoRoot -OutputDirectory $target -Platform $Platform|Out-Null
        $manifest=Get-Content -LiteralPath (Join-Path $target 'manifest.json') -Raw|ConvertFrom-Json
        if($manifest.SchemaVersion -ne 2 -or @($manifest.Assets|Where-Object Kind -eq 4).Count){throw '[Startup.Fixture] expected direct Level roots without cooked Worlds.'}
        [IO.File]::WriteAllText((Join-Path $target 'Main.txt'),$manifest.StartupLevel)
        [IO.File]::WriteAllText((Join-Path $target 'RootKind.txt'),'LevelDocument')
    }
    $optModelsTarget=Join-Path $destination 'LevelRootModels'
    & (Join-Path $repoRoot 'Scripts/Build/CookLevelStreamingContent.ps1') -Project $project -ProjectRoot (Join-Path $repoRoot "Projects/$project") -RepositoryRoot $repoRoot -OutputDirectory $optModelsTarget -Platform $Platform -IncludeOptInModels|Out-Null
    $optModelsEntry=if($project -eq 'Sandbox'){'71b70d5a-30b8-49dc-bb48-97cc3c320401'}else{'4f649258-f969-451e-96b9-e7b7f3120401'}
    [IO.File]::WriteAllText((Join-Path $optModelsTarget 'Main.txt'),$optModelsEntry)
    [IO.File]::WriteAllText((Join-Path $optModelsTarget 'RootKind.txt'),'LevelDocument')
    # Execute the documented starter authoring path in an empty isolated tree.
    # Reuse only technical inputs/metadata, never a World or Common Level.
    $starter=Join-Path (Split-Path -Parent $output) ('starter-source/'+$project)
    if(Test-Path -LiteralPath $starter){Remove-Item -LiteralPath $starter -Recurse -Force}
    New-Item -ItemType Directory -Force (Join-Path $starter 'Content')|Out-Null
    foreach($sub in @('Meshes','Materials','Textures')){
        $srcSub=Join-Path $repoRoot "Projects/$project/Content/$sub"
        if(Test-Path -LiteralPath $srcSub){Copy-Item -LiteralPath $srcSub -Destination (Join-Path $starter 'Content') -Recurse -Force}
    }
    $metadata=[IO.File]::ReadAllText((Join-Path $repoRoot "Projects/$project/Project.psd1"));$metadata=[regex]::Replace($metadata,'AdditionalLevelRoots\s*=\s*@\([^)]*\)','AdditionalLevelRoots=@()');[IO.File]::WriteAllText((Join-Path $starter 'Project.psd1'),$metadata)
    $tool=& (Join-Path $repoRoot 'Scripts/Build/BuildWorldLevelTool.ps1') -RepositoryRoot $repoRoot
    & $tool create-starter --project-root $starter --mesh-path 'Content/Meshes/Scene.jetmesh' --material-path 'Content/Materials/M_Scene.jetmat'|Out-Null
    if($LASTEXITCODE){throw '[Startup.Starter] authoring command failed.'}
    $target=Join-Path $destination 'LevelRootStarter'
    & (Join-Path $repoRoot 'Scripts/Build/CookLevelStreamingContent.ps1') -Project $project -ProjectRoot $starter -RepositoryRoot $repoRoot -OutputDirectory $target -Platform $Platform|Out-Null
    $manifest=Get-Content -LiteralPath (Join-Path $target 'manifest.json') -Raw|ConvertFrom-Json
    if(@($manifest.Assets|Where-Object Kind -eq 4).Count -or @($manifest.Assets|Where-Object Kind -eq 5).Count -ne 1 -or @(Get-ChildItem -LiteralPath (Join-Path $starter 'Content/Levels') -Filter '*.jetlevel').Count -ne 1){throw '[Startup.Starter] starter requires an extra World/Level.'}
    [IO.File]::WriteAllText((Join-Path $target 'Main.txt'),$manifest.StartupLevel);[IO.File]::WriteAllText((Join-Path $target 'RootKind.txt'),'LevelDocument')
}
