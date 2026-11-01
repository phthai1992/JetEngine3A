[CmdletBinding()]
param([ValidateSet('Windows','Android')][string]$Platform='Windows',[string]$RepositoryRoot,[string]$OutputDirectory,[switch]$RunFixtureTests)
$ErrorActionPreference='Stop'
if(!$RepositoryRoot){$RepositoryRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))}
$RepositoryRoot=[IO.Path]::GetFullPath($RepositoryRoot)
if(!$OutputDirectory){$OutputDirectory=Join-Path $RepositoryRoot 'Saved/Validation/module-views'}
$OutputDirectory=[IO.Path]::GetFullPath($OutputDirectory);New-Item -ItemType Directory -Force $OutputDirectory|Out-Null
function Section([string]$Text,[string]$Name){
    $found=[regex]::Matches($Text,('(?ms)^##[ \t]+Module '+[regex]::Escape($Name)+'[ \t]*\r?\n(?<Body>.*?)(?=^##[ \t]|\z)'))
    if(!$found.Count){throw "[Documentation.$Name] missing Module $Name section."}
    $body=$found[$found.Count-1].Groups['Body'].Value.Trim()
    if($body.Length -lt 40){throw "[Documentation.$Name] section is empty or non-actionable."};return $body
}
function Local-Links([string]$Text,[string]$Document,[string]$Root){
    $links=@()
    foreach($match in [regex]::Matches($Text,'\[[^\]]+\]\(([^)]+)\)')){
        $target=$match.Groups[1].Value.Trim('<','>').Split('#')[0]
        if(!$target -or $target -match '^[a-z]+://'){continue}
        $path=[IO.Path]::GetFullPath((Join-Path (Split-Path -Parent $Document) $target))
        if(!$path.StartsWith($Root+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)){throw '[Documentation.Link] contract link escapes the repository.'}
        if(!(Test-Path -LiteralPath $path)){throw "[Documentation.Link] missing contract link: $path"};$links+=$path
    };return $links
}
function Assert-Document([string]$Text,[string]$Name,[string]$Document,[string]$Root){
    $owner=Section $Text 'ownership';$contract=Section $Text 'contract';$errors=Section $Text 'errors';$compatibility=Section $Text 'compatibility'
    if($owner -notmatch ('\b'+[regex]::Escape($Name)+'\b')){throw '[Documentation.ownership] owning module is not named.'}
    if(!@(Local-Links $contract $Document $Root).Count){throw '[Documentation.contract] no resolvable local source.'}
    if($errors -notmatch '(?i)reject|invalid|unsupported|failure|failed|inconclusive|overflow|error|cancel|capacity'){throw '[Documentation.errors] missing failure/outcome policy.'}
    $decisions=Join-Path $Root 'Docs/Architecture/Decisions'
    $accepted=@(@(Local-Links $compatibility $Document $Root)|Where-Object {
        $_.StartsWith($decisions+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase) -and
        (Test-Path -LiteralPath $_ -PathType Leaf) -and ([IO.File]::ReadAllText($_) -match '(?im)^.*Status[^\r\n]*Accepted')
    })
    if(!$accepted.Count){throw '[Documentation.compatibility] no Accepted decision supports compatibility.'}
}
if($RunFixtureTests){
    $scratch=Join-Path $OutputDirectory ('fixtures-'+[guid]::NewGuid().ToString('N'))
    $decisions=Join-Path $scratch 'Docs/Architecture/Decisions';New-Item -ItemType Directory -Force $decisions|Out-Null
    $document=Join-Path $scratch 'README.md';[IO.File]::WriteAllText((Join-Path $scratch 'Public.h'),'#pragma once')
    [IO.File]::WriteAllText((Join-Path $decisions '0000-fixture.md'),'Status: Accepted (lint fixture only).')
    $valid=@('## Module ownership','Fixture owns a bounded temporary test-only contract surface.','## Module contract','The callable [source](Public.h) specifies the owned value contract.','## Module errors','InvalidArgument rejects unusable fixture inputs without partial publication.','## Module compatibility','Preserve existing wire values under the [accepted fixture](Docs/Architecture/Decisions/0000-fixture.md).') -join "`n"
    Assert-Document $valid 'Fixture' $document $scratch
    $negative=@(
        @{Rule='ownership';Text=$valid.Replace('Fixture owns','Foreign owns')},
        @{Rule='contract';Text=$valid.Replace('[source](Public.h)','source')},
        @{Rule='errors';Text=$valid.Replace('InvalidArgument rejects unusable fixture inputs without partial publication.','The fixture performs the documented operation according to its stated purpose.')},
        @{Rule='compatibility';Text=$valid.Replace('[accepted fixture](Docs/Architecture/Decisions/0000-fixture.md)','unapproved design')},
        @{Rule='Link';Text=$valid.Replace('Public.h','Missing.h')}
    )
    foreach($case in $negative){$caught=$null;try{Assert-Document $case.Text 'Fixture' $document $scratch}catch{$caught=$_.Exception.Message}
        if(!$caught -or $caught -notmatch ('\[Documentation\.'+[regex]::Escape($case.Rule)+'\]')){throw "[Documentation.Fixture] wrong negative-control outcome for $($case.Rule): $caught"}}
    Write-Host '[PASS] Documentation owner/contract/error/compatibility/link negative controls.'
}
$graph=& (Join-Path $RepositoryRoot 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -RepositoryRoot $RepositoryRoot -Platform $Platform
$modules=@($graph.Modules|Where-Object {$Platform -in $_.Platforms}|Sort-Object Name)
if(!$modules.Count){throw '[Documentation.Coverage] no active modules.'}
$lines=[Collections.Generic.List[string]]::new();$lines.Add('# Module dependency and source status view');$lines.Add('')
$lines.Add('Generated from JetEngineModules.psd1; source presence is not behavioral acceptance.');$lines.Add('');$lines.Add('```mermaid');$lines.Add('flowchart TD')
$records=@()
$allSources=@($graph.Projects|ForEach-Object {$_.Sources}|Where-Object {$_}|Sort-Object -Unique)
foreach($module in $modules){
    $root=Join-Path $RepositoryRoot $module.Root
    $document=if($module.Name -eq 'TestSupport'){Join-Path $RepositoryRoot 'Tests/README.md'}else{Join-Path $root 'README.md'}
    if(!(Test-Path -LiteralPath $document)){throw "[Documentation.Owner] missing owning README: $($module.Name)"}
    Assert-Document ([IO.File]::ReadAllText($document)) $module.Name $document $RepositoryRoot
    $id=$module.Name -replace '[^A-Za-z0-9_]','_';$lines.Add(('  {0}["{1}"]' -f $id,$module.Name))
    $targets=@($graph.Projects|Where-Object Owner -eq $module.Name);$sources=@($allSources|Where-Object {($_ -replace '\\','/').StartsWith(($module.Root -replace '\\','/')+'/',[StringComparison]::OrdinalIgnoreCase)})
    $status=if($sources.Count){'source declared'}elseif(@($module.PublicRoots).Count){'header contract'}else{'no authored source declared'}
    $records+=@{Name=$module.Name;Root=$module.Root;Status=$status;Targets=@($targets|ForEach-Object Name);PublicDependencies=@($module.PublicDependencies);PrivateDependencies=@($module.PrivateDependencies);Readme=$document}
    foreach($dependency in @($module.PublicDependencies)){$lines.Add(('  {0} -->|public| {1}' -f $id,($dependency -replace '[^A-Za-z0-9_]','_')))}
    foreach($dependency in @($module.PrivateDependencies)){$lines.Add(('  {0} -.->|private| {1}' -f $id,($dependency -replace '[^A-Za-z0-9_]','_')))}
}
$lines.Add('```');$lines.Add('');$lines.Add('| Module owner | Source status | Catalog targets | Owning README |');$lines.Add('|---|---|---|---|')
foreach($record in $records){$relative=$record.Readme.Substring($RepositoryRoot.Length+1).Replace('\','/');$lines.Add(('| {0} | {1} | {2} | {3} |' -f $record.Name,$record.Status,($record.Targets -join ', '),$relative))}
[IO.File]::WriteAllLines((Join-Path $OutputDirectory "module-views-$Platform.md"),$lines)
@{SchemaVersion=1;Platform=$Platform;CatalogHash=$graph.GraphProvenance.CatalogHash;Status='Passed';Meaning='Documentation lint and declared-source status only';Modules=$records}|ConvertTo-Json -Depth 10|Set-Content -Encoding UTF8 (Join-Path $OutputDirectory "module-views-$Platform.json")
Write-Host "[PASS] $($modules.Count) module documentation contracts and $Platform dependency/status view."
