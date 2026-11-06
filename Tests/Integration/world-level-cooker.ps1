[CmdletBinding()]
param([string]$OutputDirectory)
$ErrorActionPreference='Stop'
$repo=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
. (Join-Path $PSScriptRoot 'LegacyWorldFixture.ps1')
if(!$OutputDirectory){$OutputDirectory=Join-Path $repo ('Saved/Validation/world-level-cooker-'+[guid]::NewGuid().ToString('N'))}
$OutputDirectory=[IO.Path]::GetFullPath($OutputDirectory)
New-Item -ItemType Directory -Force $OutputDirectory|Out-Null
$cases=@()
foreach($project in @('Sandbox','ContentValidation')){
    $source=Join-Path $OutputDirectory ($project+'-source')
    New-Item -ItemType Directory -Force $source|Out-Null
    foreach($part in @('Content','Config','Project.psd1')){Copy-Item -LiteralPath (Join-Path $repo "Projects/$project/$part") -Destination $source -Recurse -Force}
    Set-LegacyWorldFixture $source
    $output=Join-Path $OutputDirectory ($project+'-cooked')
    function Cook {& (Join-Path $repo 'Scripts/Build/CookLevelStreamingContent.ps1') -Project $project -RepositoryRoot $repo -ProjectRoot $source -OutputDirectory $output|Out-Null}
    Cook
    $manifest=Get-Content -Raw (Join-Path $output 'manifest.json')|ConvertFrom-Json
    if($manifest.Assets.Count -gt 64 -or $manifest.Shaders.Count -ne 2 -or @($manifest.WorldRoots).Count -ne 3){throw '[LevelCook.Closure] catalog/shader/root closure mismatch.'}
    foreach($kind in @(1,2,3)){if(@($manifest.Assets|Where-Object Kind -eq $kind).Count -ne 9){throw '[LevelCook.Inputs] missing bounded technical set.'}}
    $before=@{}
    Get-ChildItem -LiteralPath $output -Recurse -File|ForEach-Object {$before[$_.FullName]=@((Get-FileHash -LiteralPath $_.FullName).Hash,$_.LastWriteTimeUtc.Ticks)}
    Cook
    foreach($path in $before.Keys){if((Get-FileHash -LiteralPath $path).Hash -cne $before[$path][0] -or (Get-Item -LiteralPath $path).LastWriteTimeUtc.Ticks -ne $before[$path][1]){throw '[LevelCook.Determinism] bytes or unchanged timestamps changed.'}}
    $scene=Join-Path $source 'Content/Source/Streaming01.jetsrc'
    $original=[IO.File]::ReadAllText($scene)
    $edited=[regex]::Replace($original,'(?m)^(vertices\s+\d+\r?\n)(-?\d+(?:\.\d+)?)',{param($m) $m.Groups[1].Value+([double]::Parse($m.Groups[2].Value,[Globalization.CultureInfo]::InvariantCulture)+0.125).ToString('R',[Globalization.CultureInfo]::InvariantCulture)})
    if($edited -ceq $original){throw '[LevelCook.Fixture] geometry mutation did not change the fixture.'}
    [IO.File]::WriteAllText($scene,$edited)
    Cook
    $changed=Get-Content -Raw (Join-Path $output 'manifest.json')|ConvertFrom-Json
    $keys=@{};foreach($a in $manifest.Assets){$keys[$a.Id]=$a.Key}
    $differences=@($changed.Assets|Where-Object {$keys[$_.Id] -cne $_.Key})
    if(!$differences.Count){throw '[LevelCook.Dependency] dependency edit did not invalidate closure.'}
    $stable=(Get-FileHash -LiteralPath (Join-Path $output 'manifest.json')).Hash
    [IO.File]::WriteAllText($scene,'invalid source')
    $rejected=$false;try{Cook}catch{$rejected=$true}
    if(!$rejected -or (Get-FileHash -LiteralPath (Join-Path $output 'manifest.json')).Hash -cne $stable){throw '[LevelCook.Atomic] invalid cook replaced the accepted package.'}
    [IO.File]::WriteAllText($scene,$original)
    $descriptor=Join-Path $source 'Project.psd1';$text=[IO.File]::ReadAllText($descriptor)
    [IO.File]::WriteAllText($descriptor,$text.Replace("Key='stream01'","Key='scene'"))
    $rejected=$false;try{Cook}catch{$rejected=$true}
    if(!$rejected -or (Get-FileHash -LiteralPath (Join-Path $output 'manifest.json')).Hash -cne $stable){throw '[LevelCook.Namespace] duplicate set key clobbered output.'}
    [IO.File]::WriteAllText($descriptor,$text)
    $duplicate=(Get-Content -LiteralPath (Join-Path $source 'Content/Source/Scene.jetsrc') -Raw)
    [IO.File]::WriteAllText($scene,$duplicate)
    $rejected=$false;try{Cook}catch{$rejected=$true}
    if(!$rejected -or (Get-FileHash -LiteralPath (Join-Path $output 'manifest.json')).Hash -cne $stable){throw '[LevelCook.Identity] duplicate AssetIds accepted or clobbered output.'}
    $cases+=@{Project=$project;Status='Passed';Assets=$manifest.Assets.Count;Shaders=$manifest.Shaders.Count;Roots=$manifest.WorldRoots.Count;ChangedAssets=$differences.Id;AcceptedManifestHash=$stable}
}
@{Status='Passed';Cases=$cases}|ConvertTo-Json -Depth 5|Set-Content -LiteralPath (Join-Path $OutputDirectory 'report.json') -Encoding UTF8
Write-Host 'Two-project deterministic multi-input, closure, dependency and atomic-failure fixtures passed.'
