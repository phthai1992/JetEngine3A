$ErrorActionPreference='Stop'
$repoRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../..'))
$checker=Join-Path $repoRoot 'Tests/Architecture/verify-module-dependencies.ps1'
$temp=Join-Path ([IO.Path]::GetTempPath()) ('JetEngine graph '+[guid]::NewGuid().ToString('N'))
$cases=Import-PowerShellDataFile (Join-Path $PSScriptRoot 'Cases.psd1')
function Write-FixtureFile([string]$Path,[string]$Text) {
    $full=Join-Path $temp $Path
    New-Item -ItemType Directory -Force (Split-Path -Parent $full) | Out-Null
    [IO.File]::WriteAllText($full,$Text)
}
try {
    foreach ($case in @($cases.Valid)+@($cases.Invalid)+@('public own private include')) {
        # A minimal complete catalog with independent names: the checker must
        # not depend on the production module-name blacklist.
        $edge=if($case -eq 'undeclared new module edge'){'@()'}else{"@('B')"}
        $back=if($case -eq 'cycle'){"@('A')"}else{'@()'}
        $targets=if($case -eq 'empty graph'){'@()'}else{"@(@{Name='Suite';Owner='A';Platforms=@('Windows');Common=@{Type='Application';Sources=@('A/Private/Main.cpp');Includes=@('B/Public')};Platform=@{Windows=@{}}})"}
        if($case -eq 'missing native target') { $targets=$targets.Replace("Name='Suite'","Name='Other'") }
        if($case -in @('public per-source root','private per-source root','uncompiled source roots','manager private per-source root')){
            $root=if($case -in @('private per-source root','manager private per-source root')){'B/Private'}else{'B/Public'}
            $sourceKey=if($case -eq 'uncompiled source roots'){'A/Private/Unknown.cpp'}else{'A/Private/Main.cpp'}
            $targets=$targets.Replace("Includes=@('B/Public')","Includes=@('B/Public');SourceIncludes=@{'$sourceKey'=@('$root')}")
        }
        $modules="@(@{Name='A';Root='A';PublicRoots=@('A/Public');PrivateRoots=@('A/Private');PublicDependencies=$edge;PrivateDependencies=@();Capabilities=@();Platforms=@('Windows')},@{Name='B';Root='B';PublicRoots=@('B/Public');PrivateRoots=@('B/Private');PublicDependencies=$back;PrivateDependencies=@();Capabilities=@();Platforms=@('Windows')})"
        if($case -eq 'missing module') { $modules=$modules.Replace("Name='B'","Name='Missing'") }
        if($case -eq 'unknown capability') { $modules=$modules.Replace('Capabilities=@()','Capabilities=@(''Unreviewed'')') }
        $expectedTargets="@('Suite')"
        if($case -in @('owning test header','shipping test header use')){
            $targets=$targets.Replace("Includes=@('B/Public')","Includes=@('B/Public');TestHeaders=@('A/Tests/Fixture.h')")
            $modules=$modules.TrimEnd(')')+",@{Name='TestSupport';Root='Engine/Tests';PublicRoots=@('Engine/Tests');PrivateRoots=@();PublicDependencies=@();PrivateDependencies=@();Capabilities=@();Platforms=@('Windows')})"
            Write-FixtureFile 'A/Tests/Fixture.h' '#include "ProbeSupport.h"'
            Write-FixtureFile 'Engine/Tests/ProbeSupport.h' '#pragma once'
            if($case -eq 'shipping test header use'){
                $targets=$targets.TrimEnd(')')+",@{Name='Shipping';Owner='A';Platforms=@('Windows');Common=@{Type='Application';Sources=@('A/Private/Shipping.cpp');Includes=@('A/Tests')};Platform=@{Windows=@{}}})"
                $expectedTargets="@('Suite','Shipping')"
                Write-FixtureFile 'A/Private/Shipping.cpp' '#include "../Tests/Fixture.h"'
            }
        }
        Write-FixtureFile 'Scripts/Build/Windows/JetEngineBuild.psd1' "@{CatalogSchemaVersion=1;Catalog='Scripts/Build/JetEngineModules.psd1'}"
        Write-FixtureFile 'Scripts/Build/JetEngineModules.psd1' "@{SchemaVersion=1;Modules=$modules;Targets=$targets;ExpectedTargets=@{Windows=$expectedTargets};ExpectedNativeSuites=@{Windows=@('Suite')}}"
        Write-FixtureFile 'A/Public/Value.h' '#pragma once'
        if($case -eq 'public own private include') {
            Write-FixtureFile 'A/Public/Value.h' '#include "../Private/Secret.h"'
            Write-FixtureFile 'A/Private/Secret.h' '#pragma once'
        }
        Write-FixtureFile 'B/Public/ValueB.h' '#pragma once'
        Write-FixtureFile 'B/Private/Secret.h' '#pragma once'
        $source=switch($case) {
            'owning test header' {'#include "../Tests/Fixture.h"'}
            'private relative include' {'#include "../../B/Private/Secret.h"'}
            'unsupported include form' {'#include DYNAMIC_HEADER'}
            default {'#include "ValueB.h"'}
        }
        Write-FixtureFile 'A/Private/Main.cpp' $source
        if($case -in @('checked level manager','ambient level manager','static level manager','manager public private include','manager private per-source root')){
            $header=if($case -eq 'manager public private include'){'#include "../../B/Private/Secret.h"'}else{'struct PlayLevelManager {};'}
            Write-FixtureFile 'A/Public/PlayLevelManager.h' $header
            $body=if($case -eq 'ambient level manager'){'PlayLevelManager current;'}elseif($case -eq 'static level manager'){'void Author(){static PlayLevelManager current;}'}else{'static constexpr unsigned limit=16; void Author(){PlayLevelManager local;}'}
            Write-FixtureFile 'A/Private/Main.cpp' ('#include "../Public/PlayLevelManager.h"'+"`n"+$body)
        }
        if($case -in @('missing managed header','missing managed factory')){
            $catalogPath=Join-Path $temp 'Scripts/Build/JetEngineModules.psd1'
            $catalogText=[IO.File]::ReadAllText($catalogPath).Replace("Type='Application'","Type='Application';Project='Sandbox'")
            [IO.File]::WriteAllText($catalogPath,$catalogText)
            $applicationHeader=if($case -eq 'missing managed header'){'Absent.h'}else{'PlayApplication.h'}
            $applicationFactory=if($case -eq 'missing managed factory'){''}else{'Project::Create'}
            Write-FixtureFile 'Projects/Sandbox/Project.psd1' "@{ApplicationHeader='$applicationHeader';ApplicationFactory='$applicationFactory';PublicRoot='A/Public'}"
            Write-FixtureFile 'A/Public/PlayApplication.h' '#pragma once'
        }
        if($case -eq 'unbuilt source') { Write-FixtureFile 'A/Private/Unbuilt.cpp' 'int omitted;' }
        if($case -eq 'unlisted new module') { Write-FixtureFile 'Engine/Source/Runtime/Unlisted/Public/Value.h' '#pragma once' }
        $arguments=@('-NoProfile','-ExecutionPolicy','Bypass','-File',$checker,'-RepositoryRoot',$temp)
        if($case -eq 'missing compiler extraction') { $arguments+='-RequireCompilerEvidence' }
        if($case -in @('missing managed header','missing managed factory')){$arguments+=@('-CompositionProfile','PlayObjects')}
        $previous=$ErrorActionPreference; $ErrorActionPreference='Continue'
        $output=(& powershell.exe @arguments 2>&1 | Out-String); $code=$LASTEXITCODE
        $ErrorActionPreference=$previous
        if($case -in $cases.Valid -and $code -ne 0) { throw "Valid fixture failed: $output" }
        if(($case -in $cases.Invalid -or $case -eq 'public own private include') -and ($code -eq 0 -or $output -notmatch '\[(Dependencies|Graph)\.')) {
            throw "Negative fixture did not fail for an intended rule: $case $output"
        }
        Write-Host "[PASS] graph fixture: $case"
        $unbuilt=Join-Path $temp 'A/Private/Unbuilt.cpp'
        if(Test-Path -LiteralPath $unbuilt) { Remove-Item -LiteralPath $unbuilt -Force }
        $unknown=Join-Path $temp 'Engine/Source/Runtime/Unlisted/Public/Value.h'
        if(Test-Path -LiteralPath $unknown) { Remove-Item -LiteralPath $unknown -Force }
        foreach($extra in @('A/Tests/Fixture.h','Engine/Tests/ProbeSupport.h','A/Private/Shipping.cpp','A/Public/PlayLevelManager.h')){
            $extraPath=Join-Path $temp $extra
            if(Test-Path -LiteralPath $extraPath){Remove-Item -LiteralPath $extraPath -Force}
        }
    }
    & (Join-Path $PSScriptRoot 'host-toml.ps1') -RepositoryRoot $repoRoot
} finally {
    $resolved=[IO.Path]::GetFullPath($temp)
    if(-not $resolved.StartsWith([IO.Path]::GetFullPath([IO.Path]::GetTempPath()),[StringComparison]::OrdinalIgnoreCase)) { throw 'Unexpected fixture cleanup path.' }
    if(Test-Path -LiteralPath $resolved) { Remove-Item -LiteralPath $resolved -Recurse -Force }
}
