[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$OutputDirectory,[ValidateSet('Windows','Android')][string]$Platform='Windows')
$ErrorActionPreference='Stop'
$repoRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
$output=[IO.Path]::GetFullPath($OutputDirectory)
if(!$output.StartsWith($repoRoot+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase) -or $output.Replace([IO.Path]::DirectorySeparatorChar,'/') -notmatch '/(Intermediate|DerivedData|Saved)/'){throw '[Startup.Fixture] ignored repository output required.'}
foreach($project in @('Sandbox','ContentValidation')){
    $destination=Join-Path $output ('LevelStreaming/'+$project)
    & (Join-Path $repoRoot 'Scripts/Build/CookProjectContent.ps1') -Platform $Platform -CompositionProfile LevelStreaming -Project $project -OutputDirectory $destination|Out-Null
    $badSource=Join-Path (Split-Path -Parent $output) ('startup-invalid-source/'+$project)
    New-Item -ItemType Directory -Force $badSource|Out-Null
    foreach($part in @('Content','Config','Project.psd1')){Copy-Item -LiteralPath (Join-Path $repoRoot "Projects/$project/$part") -Destination $badSource -Recurse -Force}
    $room=Join-Path $badSource 'Content/Levels/RoomA.jetlevel';$roomText=[IO.File]::ReadAllText($room)
    if($project -eq 'Sandbox'){$roomText=$roomText.Replace('speed = 0.75',"speed = 'invalid'")}else{$roomText=$roomText.Replace('code = 17',"code = 'invalid'")}
    [IO.File]::WriteAllText($room,$roomText)
    $invalid=Join-Path $destination 'InvalidConfig'
    & (Join-Path $repoRoot 'Scripts/Build/CookLevelStreamingContent.ps1') -Project $project -ProjectRoot $badSource -RepositoryRoot $repoRoot -OutputDirectory $invalid -Platform $Platform|Out-Null
    foreach($name in @('Default','Alternate')){
        $meta=Get-Content -Raw (Join-Path $repoRoot "Projects/$project/Content/Worlds/$name.jetworld.meta")
        if($meta -notmatch "assetId\s*=\s*'([0-9a-f-]{36})'"){throw '[Startup.Fixture] source identity missing.'}
        $identity=$Matches[1]
        [IO.File]::WriteAllText((Join-Path $destination ($name+'.txt')),$identity)
        [IO.File]::WriteAllText((Join-Path $invalid ($name+'.txt')),$identity)
    }
}
