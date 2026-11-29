[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$Project,[Parameter(Mandatory=$true)][string]$OutputDirectory,[string]$RepositoryRoot,[ValidateSet('Windows','Android')][string]$Platform='Windows',[ValidateSet('Legacy','PlayObjects','LevelStreaming')][string]$CompositionProfile='Legacy',[switch]$IncludeOptInModels,[switch]$VerifyCodec)
$ErrorActionPreference='Stop'
Import-Module (Join-Path $PSHOME 'Modules/Microsoft.PowerShell.Utility/Microsoft.PowerShell.Utility.psd1')
if(-not $RepositoryRoot){$RepositoryRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))}
if($Project -notmatch '^[A-Za-z][A-Za-z0-9_]*$'){throw 'Invalid project identifier.'}
$RepositoryRoot=[IO.Path]::GetFullPath($RepositoryRoot);$OutputDirectory=[IO.Path]::GetFullPath($OutputDirectory)
if(-not $OutputDirectory.StartsWith((Join-Path $RepositoryRoot 'Intermediate')+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)){throw 'Composition output must be under Intermediate.'}
$descriptor=Import-PowerShellDataFile (Join-Path $RepositoryRoot "Projects/$Project/Project.psd1")
if($descriptor.SchemaVersion -notin @(1,2,3) -or $descriptor.Factory -notmatch '^[A-Za-z_][A-Za-z0-9_]*(?:::[A-Za-z_][A-Za-z0-9_]*)+$' -or $descriptor.Header -notmatch '^[A-Za-z0-9_]+\.h$'){throw 'Invalid project factory metadata.'}
if($CompositionProfile -eq 'LevelStreaming'){return & (Join-Path $PSScriptRoot 'GenerateLevelStreamingComposition.ps1') -Project $Project -OutputDirectory $OutputDirectory -RepositoryRoot $RepositoryRoot -Platform $Platform -IncludeOptInModels:$IncludeOptInModels -VerifyCodec:$VerifyCodec}
$selectedHeader=$descriptor.Header;$gameBody='return '+$descriptor.Factory+'();';$applicationBody='return nullptr;'
if($CompositionProfile -eq 'PlayObjects'){
    if($descriptor.ApplicationHeader -notmatch '^[A-Za-z0-9_]+\.h$' -or $descriptor.ApplicationFactory -notmatch '^[A-Za-z_][A-Za-z0-9_]*(?:::[A-Za-z_][A-Za-z0-9_]*)+$' -or
        -not (Test-Path -LiteralPath (Join-Path $RepositoryRoot "$($descriptor.PublicRoot)/$($descriptor.ApplicationHeader)"))){throw '[Composition.Managed] checked application metadata is required; Legacy fallback is forbidden.'}
    $selectedHeader=$descriptor.ApplicationHeader;$gameBody='return nullptr;';$applicationBody='return &'+$descriptor.ApplicationFactory+';'
}
New-Item -ItemType Directory -Force $OutputDirectory|Out-Null
$fixtureDirectory=Join-Path $OutputDirectory 'cooked'
& (Join-Path $RepositoryRoot 'Scripts/Build/CookProjectContent.ps1') -RepositoryRoot $RepositoryRoot -Platform $Platform -OutputDirectory $fixtureDirectory|Out-Null
$manifest=Get-Content -Raw (Join-Path $fixtureDirectory 'manifest.json')|ConvertFrom-Json
function Bytes([string]$Hex){(@(for($index=0;$index -lt $Hex.Length;$index+=2){'0x'+$Hex.Substring($index,2)}) -join ',')}
$records=@()
$resourceProfileHash=(Get-FileHash (Join-Path $RepositoryRoot 'Docs/Validation/resource-budgets.md')).Hash
foreach($kind in @('mesh','texture','material')){
    $asset=@($manifest.Assets|Where-Object Path -ceq "$Project/$kind.jec")
    if($asset.Count -ne 1){throw 'Selected project content record missing.'};$asset=$asset[0]
    $id=Bytes $asset.Id.Replace('-','');$key=Bytes $asset.Key;$digest=Bytes $asset.Digest
    $records+='{"Cooked/'+$asset.Path+'",{{{'+$id+'}},{{'+$key+'}},{{'+$digest+'}},static_cast<JetEngine::Asset::AssetKind>('+[string]$asset.Kind+'),'+[string]$asset.ByteSize+'ULL}}'
}
$shaders=@($manifest.Shaders|Where-Object Project -ceq $Project)
if($shaders.Count -ne 1){throw 'Selected project shader variant missing.'}
$shader=$shaders[0];$shaderKey=Bytes $shader.Key
$materialPackages=@($manifest.materialPackages|Where-Object {$_})
$materialLines=@()
for($mi=0;$mi -lt $materialPackages.Count;++$mi){
    $pkg=$materialPackages[$mi]
    $pkgKey=Bytes $pkg.key;$pkgDigest=Bytes $pkg.digest
    $materialLines+="        data.materials[$mi]=Asset::CookedMaterialPackageDesc{{{$pkgKey}},`"$($pkg.path)`",$($pkg.byteSize)ULL,{{$pkgDigest}},$($pkg.materialVariant),$($pkg.layoutVersion)};"
}
$materialBlock=$materialLines -join "`n"
$header=@"
// Generated from the selected authored project descriptor and native cooked content.
#pragma once
#include "$selectedHeader"
#include "ProjectContent.h"
#include "IGameInstanceSource.h"
namespace JetEngine::Launcher::Private {
inline EngineRuntime::GameInstancePtr CreateSelectedProjectGame(){$gameBody}
using SelectedApplicationFactory = Core::RuntimeResult (*)(Core::Owned<EngineRuntime::IGameInstanceSource>&);
inline SelectedApplicationFactory SelectedProjectApplicationFactory(){$applicationBody}
using SelectedBootApplicationFactory=Core::RuntimeResult(*)(const EngineRuntime::SourceBootOptions&,Core::Owned<EngineRuntime::IGameInstanceSource>&);
inline SelectedBootApplicationFactory SelectedProjectBootApplicationFactory(){return nullptr;}
inline EngineRuntime::SourceBootOptions SelectedProjectBootOptions(){return {};}
inline const char* SelectedCompositionProfile(){return "$CompositionProfile";}
inline const Asset::ProjectContentDesc& SelectedProjectContent(){
    static const Asset::ProjectContentDesc value=[] {
        Asset::ProjectContentDesc data;
        data.files[0]=Asset::CookedFileDesc$($records[0]);
        data.files[1]=Asset::CookedFileDesc$($records[1]);
        data.files[2]=Asset::CookedFileDesc$($records[2]);
        data.shaderCount=1;
        data.shaders[0]=Asset::CookedShaderVariant{{{$shaderKey}},$($shader.LayoutKey)ULL,$($shader.LayoutVersion),$($shader.Variant),"$($shader.Vertex)","$($shader.Fragment)"};
        data.materialCount=$($materialPackages.Count);
$materialBlock
        return data;
    }();
    return value;
}
inline const char* SelectedProjectTitle(){return "$($descriptor.Title)";}
inline const char* SelectedResourceProfileHash(){return "$resourceProfileHash";}
}
"@
$destination=Join-Path $OutputDirectory 'JetEngineProjectSelection.h'
if(-not(Test-Path -LiteralPath $destination) -or [IO.File]::ReadAllText($destination) -cne $header){[IO.File]::WriteAllText($destination,$header)}
return $OutputDirectory
