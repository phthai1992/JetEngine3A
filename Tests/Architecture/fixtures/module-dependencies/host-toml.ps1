param([Parameter(Mandatory=$true)][string]$RepositoryRoot,[string]$VendorInputRoot)
$ErrorActionPreference='Stop'
$RepositoryRoot=[IO.Path]::GetFullPath($RepositoryRoot)
$resolver=Join-Path $RepositoryRoot 'Scripts/Build/ResolveJetEngineBuildGraph.ps1'
$checker=Join-Path $RepositoryRoot 'Tests/Architecture/verify-module-dependencies.ps1'
$vendor='Framework/ThirdParty/tomlplusplus/v3.4.0'
if(!$VendorInputRoot){$VendorInputRoot=Join-Path $RepositoryRoot $vendor}
$inputHeader=Join-Path $VendorInputRoot 'include/toml++/toml.hpp'
if(!(Test-Path -LiteralPath $inputHeader)){$inputHeader=Join-Path $VendorInputRoot 'toml.hpp'}
$cap=@{
    Root=$vendor;IncludeRoot="$vendor/include";Header="$vendor/include/toml++/toml.hpp";License="$vendor/LICENSE"
    Version='3.4.0';Revision='30172438cee64926dc41fdd9c11fb3ba5b2ba9de'
    HeaderSha256='6B5172AD4DD6519AEC67B919181FA7A38A2234131E5B2AFA232DFE444819783E'
    LicenseSha256='529BC3900A9571E49DB285B0DF432397E70B881CC3BF48DE6667AE74FF4B06D8'
    Defines=@('TOML_ENABLE_UNRELEASED_FEATURES=0','TOML_EXCEPTIONS=0','TOML_HEADER_ONLY=1')
}
function Literal($Value){
    if($Value -is [hashtable]){return '@{'+((@($Value.Keys|Sort-Object)|ForEach-Object {(Literal ([string]$_))+'='+(Literal $Value[$_])}) -join ';')+'}'}
    if($Value -is [array]){return '@('+((@($Value)|ForEach-Object {Literal $_}) -join ',')+')'}
    if($Value -is [bool]){if($Value){return '$true'}else{return '$false'}}
    return "'"+([string]$Value).Replace("'","''")+"'"
}
$tempRoot=[IO.Path]::GetFullPath([IO.Path]::GetTempPath())
$scratch=Join-Path $tempRoot ('JetEngine-host-toml-'+[guid]::NewGuid().ToString('N'))
function Put([string]$Root,[string]$Path,[string]$Text){
    $full=Join-Path $Root $Path
    New-Item -ItemType Directory -Force (Split-Path -Parent $full)|Out-Null
    [IO.File]::WriteAllText($full,$Text)
}
try{
    foreach($case in @('host','unused-pin','runtime','ordinary','android','ungranted-root','public-root','unknown','override','public-include','ordinary-include','shared-source','host-reference','tampered-pin')){
        $root=Join-Path $scratch $case
        $platformName=if($case -eq 'android'){'Android'}else{'Windows'}
        $moduleRoot=if($case -eq 'runtime'){'Engine/Source/Runtime/Probe'}else{'Projects/Probe'}
        $source="$moduleRoot/Tools/Main.cpp"
        $target=@{Name='Suite';Owner='Probe';Platforms=@($platformName);Common=@{
            Type=$(if($platformName -eq 'Windows'){'Application'}else{'NativeExecutable'})
            Sources=@($source);Includes=@("$moduleRoot/Public");ValidationRole='HostTool';HostCapabilities=@('TomlPlusPlus')
        };Platform=@{ $platformName=@{} }}
        $module=@{Name='Probe';Root=$moduleRoot;PublicRoots=@("$moduleRoot/Public");PrivateRoots=@();PublicDependencies=@();PrivateDependencies=@();Capabilities=@();Platforms=@($platformName)}
        if($case -eq 'unused-pin'){$target.Common.Remove('HostCapabilities')}
        if($case -eq 'ordinary'){$target.Common.Remove('ValidationRole')}
        if($case -eq 'ungranted-root'){$target.Common.Remove('HostCapabilities');$target.Common.Includes+=@($cap.IncludeRoot)}
        if($case -eq 'public-root'){$module.PublicRoots+=@($cap.IncludeRoot)}
        if($case -eq 'unknown'){$target.Common.HostCapabilities=@('Unreviewed')}
        if($case -eq 'override'){$target.Common.Defines=@('TOML_ENABLE_UNRELEASED_FEATURES=1')}
        $targets=@($target)
        if($case -in @('ordinary-include','shared-source','host-reference')){
            $shippingSource=if($case -eq 'shared-source'){$source}else{"$moduleRoot/Private/Shipping.cpp"}
            $targets+=@(@{Name='Shipping';Owner='Probe';Platforms=@('Windows');Common=@{Type='Application';Sources=@($shippingSource);Includes=@("$moduleRoot/Public")};Platform=@{Windows=@{}}})
            if($case -eq 'host-reference'){$targets[1].Common.References=@('Suite')}
            Put $root $shippingSource $(if($case -eq 'host-reference'){'#include "Api.h"'}else{'#include <toml++/toml.hpp>'})
        }
        $catalog=@{SchemaVersion=1;Modules=@($module);Targets=$targets;HostCapabilities=@{TomlPlusPlus=$cap}
            ExpectedTargets=@{$platformName=@($targets|ForEach-Object Name)};ExpectedNativeSuites=@{$platformName=@('Suite')}}
        Put $root 'Scripts/Build/JetEngineModules.psd1' (Literal $catalog)
        Put $root "Scripts/Build/$platformName/$(if($platformName -eq 'Windows'){'JetEngineBuild'}else{'JetEngineAndroidBuild'}).psd1" "@{CatalogSchemaVersion=1;Catalog='Scripts/Build/JetEngineModules.psd1'}"
        Put $root "$moduleRoot/Public/Api.h" $(if($case -eq 'public-include'){'#include <toml++/toml.hpp>'}else{'#pragma once'})
        Put $root $source $(if($case -eq 'unused-pin'){'#include "Api.h"'}else{"#include <toml++/toml.hpp>`n#include `"Api.h`""})
        New-Item -ItemType Directory -Force (Join-Path $root "$vendor/include/toml++")|Out-Null
        if($case -ne 'unused-pin'){
            Copy-Item -LiteralPath $inputHeader -Destination (Join-Path $root $cap.Header)
            Copy-Item -LiteralPath (Join-Path $VendorInputRoot 'LICENSE') -Destination (Join-Path $root $cap.License)
        }
        if($case -eq 'tampered-pin'){Add-Content -LiteralPath (Join-Path $root $cap.Header) -Value '// altered'}
        $probe=@'
param([string]$Resolver,[string]$Checker,[string]$Root,[string]$Platform,[string]$Case)
$ErrorActionPreference='Stop'
$graph=& $Resolver -RepositoryRoot $Root -Platform $Platform
if($Case -eq 'host'){
    $tool=@($graph.Projects|Where-Object Name -eq 'Suite')[0]
    if('Framework/ThirdParty/tomlplusplus/v3.4.0/include' -notin $tool.Includes -or
        'TOML_ENABLE_UNRELEASED_FEATURES=0' -notin $tool.Defines -or 'TOML_EXCEPTIONS=0' -notin $tool.Defines){throw '[Graph.HostCapability] host grant/configuration missing.'}
}
& $Checker -RepositoryRoot $Root -Platform $Platform
'@
        Put $root 'probe.ps1' $probe
        $previous=$ErrorActionPreference;$ErrorActionPreference='Continue'
        try{$output=(& powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root 'probe.ps1') -Resolver $resolver -Checker $checker -Root $root -Platform $platformName -Case $case 2>&1|Out-String);$code=$LASTEXITCODE}
        finally{$ErrorActionPreference=$previous}
        if($case -in @('host','unused-pin')){
            if($code -ne 0){throw "Valid host TOML fixture failed: $output"}
        }elseif($code -eq 0 -or $output -notmatch '\[(?:Graph|Dependencies)\.HostCapability\]'){
            throw "Host TOML negative control failed for the wrong reason: $case $output"
        }
        Write-Host "[PASS] host TOML boundary: $case"
    }
}finally{
    $resolved=[IO.Path]::GetFullPath($scratch)
    if(!$resolved.StartsWith($tempRoot.TrimEnd('/','\')+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase) -or
        [IO.Path]::GetFileName($resolved) -notmatch '^JetEngine-host-toml-[a-f0-9]{32}$'){throw 'Unexpected host TOML fixture cleanup path.'}
    if(Test-Path -LiteralPath $resolved){Remove-Item -LiteralPath $resolved -Recurse -Force}
}
