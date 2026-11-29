[CmdletBinding()]
param([string]$Project,[string]$OutputDirectory,[string]$RepositoryRoot,[ValidateSet('Windows','Android')][string]$Platform='Windows',[string]$ProjectRoot,[switch]$IncludeOptInModels,[switch]$VerifyCodec)
$ErrorActionPreference='Stop'
if(!$ProjectRoot){$ProjectRoot=Join-Path $RepositoryRoot "Projects/$Project"}
$descriptor=Import-PowerShellDataFile (Join-Path $ProjectRoot 'Project.psd1')
if($descriptor.SchemaVersion -notin @(2,3) -or $descriptor.LevelStreamingApplicationHeader -notmatch '^[A-Za-z0-9_]+\.h$' -or $descriptor.LevelStreamingApplicationFactory -notmatch '^[A-Za-z_][A-Za-z0-9_]*(?:::[A-Za-z_][A-Za-z0-9_]*)+$'){throw '[Composition.LevelStreaming] explicit checked factory required; fallback is forbidden.'}
New-Item -ItemType Directory -Force $OutputDirectory|Out-Null
$cooked=Join-Path $OutputDirectory 'cooked'
$receiptPath=if($VerifyCodec){Join-Path $OutputDirectory 'cooked.codec-receipt.json'}else{''}
& (Join-Path $PSScriptRoot 'CookLevelStreamingContent.ps1') -Platform $Platform -RepositoryRoot $RepositoryRoot -OutputDirectory $cooked -Project $Project -ProjectRoot $ProjectRoot -IncludeOptInModels:$IncludeOptInModels -VerifyCodec:$VerifyCodec -CodecReceiptPath $receiptPath|Out-Null
. (Join-Path $PSScriptRoot 'VerifyCookedClosure.ps1')
$manifest=Assert-JetCookedClosure $cooked
$levelRoot=$manifest.SchemaVersion -eq 2
$startup=if($levelRoot){$manifest.StartupLevel}else{$manifest.StartupWorld}
if(($descriptor.SchemaVersion -eq 3) -ne $levelRoot){throw '[Composition.LevelStreaming] project/manifest root mode disagreement.'}
if(@($manifest.Assets).Count -gt 64 -or @($manifest.Shaders).Count -gt 2 -or $startup -cnotmatch '^[0-9a-f-]{36}$'){throw '[Composition.LevelStreaming] invalid counted boot catalog.'}
function Bytes([string]$Hex){(@(for($i=0;$i -lt $Hex.Length;$i+=2){'0x'+$Hex.Substring($i,2)}) -join ',')}
$records=@(foreach($asset in $manifest.Assets){
    $id=Bytes $asset.Id.Replace('-','');$key=Bytes $asset.Key;$digest=Bytes $asset.Digest
    '{"Cooked/'+$asset.Path+'",{{{'+$id+'}},{{'+$key+'}},{{'+$digest+'}},static_cast<Asset::AssetKind>('+[string]$asset.Kind+'),'+[string]$asset.ByteSize+'ULL}}'
})
$shaders=@(foreach($shader in $manifest.Shaders){
    '{{{'+(Bytes $shader.Key)+'}},'+[string]$shader.LayoutKey+'ULL,'+[string]$shader.LayoutVersion+','+[string]$shader.Variant+',"'+$shader.Vertex+'","'+$shader.Fragment+'"}'
})
$shaderStorage=[Math]::Max(1,$shaders.Count)
$materialPackages=@(foreach($pkg in @($manifest.materialPackages|Where-Object {$_})){
    '{{{'+(Bytes $pkg.key)+'}},"'+$pkg.path+'",'+[string]$pkg.byteSize+'ULL,{{'+(Bytes $pkg.digest)+'}},'+[string]$pkg.materialVariant+','+[string]$pkg.layoutVersion+'}'
})
$materialStorage=[Math]::Max(1,$materialPackages.Count)
$profileHash=(Get-FileHash (Join-Path $RepositoryRoot 'Docs/Validation/resource-budgets.md')).Hash
$boot=Bytes $startup.Replace('-','')
$rootKind=if($levelRoot){'LevelDocument'}else{'WorldDocument'}
$rootField=if($levelRoot){'level'}else{'world'}
$header=@"
// Generated from schema-2 project inputs and the complete cooked closure.
#pragma once
#include "$($descriptor.LevelStreamingApplicationHeader)"
#include "ProjectContent.h"
#include "IGameInstanceSource.h"
namespace JetEngine::Launcher::Private {
inline EngineRuntime::GameInstancePtr CreateSelectedProjectGame(){return nullptr;}
using SelectedApplicationFactory=Core::RuntimeResult(*)(Core::Owned<EngineRuntime::IGameInstanceSource>&);
inline SelectedApplicationFactory SelectedProjectApplicationFactory(){return nullptr;}
using SelectedBootApplicationFactory=Core::RuntimeResult(*)(const EngineRuntime::SourceBootOptions&,Core::Owned<EngineRuntime::IGameInstanceSource>&);
inline SelectedBootApplicationFactory SelectedProjectBootApplicationFactory(){return &$($descriptor.LevelStreamingApplicationFactory);}
inline const char* SelectedCompositionProfile(){return "LevelStreaming";}
inline const Asset::ProjectContentDesc& SelectedProjectContent(){
    static const Asset::CookedFileDesc files[]={ $($records -join ",`n") };
    static const Asset::CookedShaderVariant shaders[$shaderStorage]={ $($shaders -join ",`n") };
    static const Asset::CookedMaterialPackageDesc materials[$materialStorage]={ $($materialPackages -join ",`n") };
    static const Asset::ProjectContentDesc value=[] {Asset::ProjectContentDesc data;data.counted=true;data.countedFiles={files,$($records.Count)};data.countedShaders={shaders,$($shaders.Count)};data.countedMaterialPackages=true;data.countedMaterials={materials,$($materialPackages.Count)};return data;}();return value;
}
inline EngineRuntime::SourceBootOptions SelectedProjectBootOptions(){EngineRuntime::SourceBootOptions boot;boot.policy=EngineRuntime::WorldStartupPolicy::Deferred;boot.catalog=&SelectedProjectContent();boot.rootKind=EngineRuntime::ContentRootKind::$rootKind;boot.$rootField={{{$boot}}};return boot;}
inline const char* SelectedProjectTitle(){return "$($descriptor.Title)";}
inline const char* SelectedResourceProfileHash(){return "$profileHash";}
}
"@
$destination=Join-Path $OutputDirectory 'JetEngineProjectSelection.h'
if(!(Test-Path $destination) -or [IO.File]::ReadAllText($destination) -cne $header){[IO.File]::WriteAllText($destination,$header)}
return $OutputDirectory
