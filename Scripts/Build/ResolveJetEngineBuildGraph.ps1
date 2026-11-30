[CmdletBinding()]
param(
    [string]$RepositoryRoot,
    [Parameter(Mandatory=$true)][ValidateSet('Windows','Android')][string]$Platform,
    [string]$ManifestPath,
    [Alias('Project')][ValidateSet('Sandbox')][string]$SelectedProject='Sandbox'
)

# Pure metadata resolution: never discover or execute an Android/Windows tool.
$ErrorActionPreference = 'Stop'
if (-not $RepositoryRoot) { $RepositoryRoot = Join-Path $PSScriptRoot '../..' }
$RepositoryRoot = [IO.Path]::GetFullPath($RepositoryRoot)
if (-not $ManifestPath) {
    $relative = if ($Platform -eq 'Windows') { 'Windows/JetEngineBuild.psd1' }
                else { 'Android/JetEngineAndroidBuild.psd1' }
    $ManifestPath = Join-Path $RepositoryRoot "Scripts/Build/$relative"
}
$manifest = Import-PowerShellDataFile -LiteralPath $ManifestPath
if ($manifest.ContainsKey('Projects')) {
    # Explicitly tagged adapter for historical checker fixtures only. Production
    # overlays cannot accidentally become a second source of module metadata.
    if ($manifest.LegacyGraphSchemaVersion -ne 1 -or @($manifest.Projects).Count -eq 0) {
        throw '[Graph.Legacy] expected nonempty, explicitly versioned legacy fixture Projects.'
    }
    $manifest.GraphProvenance = @{ SchemaVersion=1; Kind='LegacyFixture'; Manifest=$ManifestPath }
    return $manifest
}
if ($manifest.CatalogSchemaVersion -ne 1 -or -not $manifest.Catalog) {
    throw '[Graph.Schema] expected catalog overlay schema 1.'
}
$catalogPath = [IO.Path]::GetFullPath((Join-Path $RepositoryRoot $manifest.Catalog))
if (-not $catalogPath.StartsWith($RepositoryRoot + [IO.Path]::DirectorySeparatorChar,
                               [StringComparison]::OrdinalIgnoreCase)) {
    throw '[Graph.Schema] catalog must be inside the repository.'
}
$catalog = Import-PowerShellDataFile -LiteralPath $catalogPath
if ($catalog.SchemaVersion -ne 1 -or @($catalog.Modules).Count -eq 0 -or
    @($catalog.Targets).Count -eq 0) { throw '[Graph.Schema] empty or unsupported catalog.' }

# ADR-0025 / ADR-0033: host capabilities belong to isolated Windows host targets, never module public roots.
$hostCapabilities=if($catalog.ContainsKey('HostCapabilities')){$catalog.HostCapabilities}else{@{}}
$approvedHostCapabilities=@{
    TomlPlusPlus=@{
        Root='Framework/ThirdParty/tomlplusplus/v3.4.0'
        IncludeRoot='Framework/ThirdParty/tomlplusplus/v3.4.0/include'
        Header='Framework/ThirdParty/tomlplusplus/v3.4.0/include/toml++/toml.hpp'
        License='Framework/ThirdParty/tomlplusplus/v3.4.0/LICENSE'
        Version='3.4.0'
        Revision='30172438cee64926dc41fdd9c11fb3ba5b2ba9de'
        HeaderSha256='6B5172AD4DD6519AEC67B919181FA7A38A2234131E5B2AFA232DFE444819783E'
        LicenseSha256='529BC3900A9571E49DB285B0DF432397E70B881CC3BF48DE6667AE74FF4B06D8'
        Defines=@('TOML_ENABLE_UNRELEASED_FEATURES=0','TOML_EXCEPTIONS=0','TOML_HEADER_ONLY=1')
        Sources=@()
        SourceSha256=@{}
    }
    Cgltf=@{
        Root='Engine/ThirdParty/cgltf'
        IncludeRoot='Engine/ThirdParty/cgltf'
        Header='Engine/ThirdParty/cgltf/cgltf.h'
        License='Engine/ThirdParty/cgltf/LICENSE'
        Version='1.15'
        HeaderSha256='273E199A0BC983C12A6D90C756F6CBDA999B9CF820DD13A50B156F905AA10E90'
        LicenseSha256='49AA274374181A398D96848BE001E1773B6929119E4DD9600C4A281012171154'
        Defines=@()
        Sources=@()
        SourceSha256=@{}
    }
    StbImage=@{
        Root='Engine/ThirdParty/stb'
        IncludeRoot='Engine/ThirdParty/stb'
        Header='Engine/ThirdParty/stb/stb_image.h'
        License='Engine/ThirdParty/stb/LICENSE'
        Version='2.20'
        HeaderSha256='0506BE4A0526687C089E4CF74F4070615F994D6D3573402264DD66E7190EC9F1'
        LicenseSha256='7DB8EAF9EDE6503A93C67318BF16AC4A9EF16A92293B800010E36E7592286D44'
        Defines=@()
        Sources=@()
        SourceSha256=@{}
    }
    MikkTSpace=@{
        Root='Engine/ThirdParty/mikktspace'
        IncludeRoot='Engine/ThirdParty/mikktspace'
        Header='Engine/ThirdParty/mikktspace/mikktspace.h'
        License='Engine/ThirdParty/mikktspace/LICENSE'
        Version='1.0'
        HeaderSha256='228340B4A2954BE8830F11C4BA7A2D1288290EB8BF33E0A7D1DA996C4BB0AD37'
        LicenseSha256='85EABDB86AC228231AEA0F4B283640752147675EEDB948CBE097AB4E70476434'
        Defines=@()
        Sources=@('Engine/ThirdParty/mikktspace/mikktspace.c')
        SourceSha256=@{'Engine/ThirdParty/mikktspace/mikktspace.c'='31EFFB49D61F6E338C8AFE3E7A325CEF46FA9E8F357F54EE9229ED0FA955C621'}
    }
}
function Under-HostRoot([string]$Path,[string]$Root){
    $Path.Equals($Root,[StringComparison]::OrdinalIgnoreCase) -or
        $Path.StartsWith($Root.TrimEnd('/','\')+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)
}
foreach($name in $hostCapabilities.Keys){
    if(!$approvedHostCapabilities.ContainsKey($name)){
        throw '[Graph.HostCapability] unsupported parser pin/configuration.'
    }
    $cap=$hostCapabilities[$name]
    $pin=$approvedHostCapabilities[$name]
    $capDefines=@($cap.Defines|Where-Object {$_})
    $pinDefines=@($pin.Defines|Where-Object {$_})
    $capSources=@($cap.Sources|Where-Object {$_})
    $pinSources=@($pin.Sources|Where-Object {$_})
    $capSourceHashes=if($cap.ContainsKey('SourceSha256') -and $cap.SourceSha256){$cap.SourceSha256}else{@{}}
    $revisionMismatch=($pin.ContainsKey('Revision') -and $cap.Revision -cne $pin.Revision)
    $sourceHashMismatch=$false
    if($capSources.Count -ne $pinSources.Count -or @($pinSources|Where-Object {$_ -notin $capSources}).Count){
        $sourceHashMismatch=$true
    }else{
        foreach($src in $pinSources){
            if(!$capSourceHashes.ContainsKey($src) -or $capSourceHashes[$src] -cne $pin.SourceSha256[$src]){
                $sourceHashMismatch=$true;break
            }
        }
    }
    if($cap.Version -cne $pin.Version -or $revisionMismatch -or
        $cap.Root -cne $pin.Root -or $cap.IncludeRoot -cne $pin.IncludeRoot -or
        $cap.Header -cne $pin.Header -or $cap.License -cne $pin.License -or
        $cap.HeaderSha256 -cne $pin.HeaderSha256 -or $cap.LicenseSha256 -cne $pin.LicenseSha256 -or
        $capDefines.Count -ne $pinDefines.Count -or @($pinDefines|Where-Object {$_ -notin $capDefines}).Count -or
        $sourceHashMismatch){
        throw '[Graph.HostCapability] unsupported parser pin/configuration.'
    }
    $capRoot=[IO.Path]::GetFullPath((Join-Path $RepositoryRoot $cap.Root))
    foreach($module in $catalog.Modules){
        foreach($include in @($module.PublicRoots)+@($module.PrivateRoots)){
            if($include -and (Under-HostRoot -Path ([IO.Path]::GetFullPath((Join-Path $RepositoryRoot $include))) -Root $capRoot)){
                throw '[Graph.HostCapability] parser roots must not be module include roots.'
            }
        }
    }
}

$moduleNames = @{}
foreach ($module in $catalog.Modules) {
    if (-not $module.Name -or -not $module.Root -or $moduleNames.ContainsKey($module.Name) -or
        -not $module.ContainsKey('Capabilities')) { throw '[Graph.Module] missing/duplicate module or capability provenance.' }
    foreach ($capability in $module.Capabilities) {
        if ($capability -notin @('FoundationBackend')) {
            throw "[Graph.Capability] unknown capability '$capability'."
        }
    }
    $moduleNames[$module.Name] = $module
}
$visited = @{}
function Visit-Module([string]$Name) {
    if (-not $moduleNames.ContainsKey($Name)) { throw "[Graph.Dependency] unknown module '$Name'." }
    if ($visited[$Name] -eq 'Visiting') { throw "[Graph.Cycle] cycle at '$Name'." }
    if ($visited[$Name] -eq 'Complete') { return }
    $visited[$Name] = 'Visiting'
    $module = $moduleNames[$Name]
    foreach ($edge in @($module.PublicDependencies) + @($module.PrivateDependencies)) {
        if ($edge) { Visit-Module $edge }
    }
    $visited[$Name] = 'Complete'
}
foreach ($name in $moduleNames.Keys) { Visit-Module $name }
$projects = @()
$targetNames = @{}
foreach ($target in $catalog.Targets) {
    if (-not $target.Name -or $targetNames.ContainsKey($target.Name) -or
        -not $moduleNames.ContainsKey($target.Owner)) {
        throw '[Graph.Target] duplicate/unknown target or owner.'
    }
    $targetNames[$target.Name] = $true
    if ($Platform -notin $target.Platforms) { continue }
    if (-not $target.Platform.ContainsKey($Platform)) { throw '[Graph.Target] missing platform declaration.' }
    $project = @{ Name=$target.Name;Owner=$target.Owner }
    foreach ($key in $target.Common.Keys) { $project[$key] = $target.Common[$key] }
    $overlay = $target.Platform[$Platform]
    foreach ($key in $overlay.Keys) {
        if ($key.StartsWith('Add')) {
            $baseKey = $key.Substring(3)
            $project[$baseKey] = @($project[$baseKey] | Where-Object { $_ }) + @($overlay[$key])
        } elseif($project[$key] -is [array] -and $overlay[$key] -is [array]) {
            # Common arrays are mandatory platform-independent inputs. A native
            # overlay may add edges/roots, never erase a newly shared dependency.
            $project[$key]=@(@($project[$key])+@($overlay[$key])|Select-Object -Unique)
        } else { $project[$key] = $overlay[$key] }
    }
    if ($project.ContainsKey('UsesFoundationMath')) {
        throw "[Graph.Capability] target '$($target.Name)' declares retired UsesFoundationMath; Core math is pure C++ (ADR-0030)."
    }
    if (-not $project.Type -or @($project.Sources | Where-Object { $_ }).Count -eq 0) {
        throw "[Graph.Target] empty type/sources for '$($target.Name)'."
    }
    if($project.SourceIncludes){
        if($project.Name -notin $catalog.ExpectedNativeSuites[$Platform]){throw '[Graph.SourceIncludes] per-source public integration roots require a declared verification target.'}
        $publicRoots=@($catalog.Modules|ForEach-Object {$_.PublicRoots})
        foreach($source in $project.SourceIncludes.Keys){
            if($source -notin $project.Sources){throw '[Graph.SourceIncludes] source is not compiled by this target.'}
            foreach($root in $project.SourceIncludes[$source]){if($root -notin $publicRoots){throw '[Graph.SourceIncludes] only declared public module roots are permitted.'}}
        }
    }

    $authoredSources=@($project.Sources|Where-Object {$_})
    foreach($name in @($project.HostCapabilities|Where-Object {$_})){
        if(!$hostCapabilities.ContainsKey($name) -or $project.ValidationRole -ne 'HostTool' -or
            $project.Type -ne 'Application' -or $Platform -ne 'Windows' -or
            @($target.Platforms).Count -ne 1 -or $target.Platforms[0] -ne 'Windows' -or
            $moduleNames[$target.Owner].Root -notmatch '^(Projects/[^/]+|Framework/Source/Programs/[^/]+|Engine/Source/Programs/[^/]+)$' -or
            @($authoredSources|Where-Object {$_ -notmatch '^(Projects/[^/]+/Tools/|Framework/Source/Programs/|Engine/Source/Programs/)'}).Count){
            throw '[Graph.HostCapability] parser grant requires an isolated Windows host-tool target.'
        }
        $cap=$hostCapabilities[$name]
        # Inactive host capabilities do not impose host files on Android/native graphs.
        $pinnedFiles=@(@{Path=$cap.Header;Hash=$cap.HeaderSha256},@{Path=$cap.License;Hash=$cap.LicenseSha256})
        foreach($src in @($cap.Sources|Where-Object {$_})){
            $pinnedFiles+=@{Path=$src;Hash=$cap.SourceSha256[$src]}
        }
        foreach($file in $pinnedFiles){
            $full=Join-Path $RepositoryRoot $file.Path
            if(!(Test-Path -LiteralPath $full -PathType Leaf) -or (Get-FileHash -LiteralPath $full -Algorithm SHA256).Hash -cne $file.Hash){
                throw '[Graph.HostCapability] pinned parser input is missing or modified.'
            }
        }
        if($name -ceq 'TomlPlusPlus' -and @($project.Defines|Where-Object {$_ -match '^TOML_' -and $_ -notin $cap.Defines}).Count){
            throw '[Graph.HostCapability] parser feature overrides are forbidden.'
        }
        $project.Includes=@(@($project.Includes)+$cap.IncludeRoot|Where-Object {$_}|Select-Object -Unique)
        $project.Defines=@(@($project.Defines)+@($cap.Defines)|Where-Object {$_}|Select-Object -Unique)
        if(@($cap.Sources|Where-Object {$_}).Count){
            $project.Sources=@(@($project.Sources)+@($cap.Sources)|Where-Object {$_}|Select-Object -Unique)
        }
    }
    foreach($capName in $hostCapabilities.Keys){
        $cap=$hostCapabilities[$capName]
        $capRootFull=[IO.Path]::GetFullPath((Join-Path $RepositoryRoot $cap.Root))
        foreach($include in @($project.Includes|Where-Object {$_})){
            if((Under-HostRoot ([IO.Path]::GetFullPath((Join-Path $RepositoryRoot $include))) $capRootFull) -and
                $capName -notin @($project.HostCapabilities)){
                throw '[Graph.HostCapability] parser include root requires an explicit host grant.'
            }
        }
        foreach($src in @($project.Sources)+@($project.DebugOnlySources)|Where-Object {$_}){
            if((Under-HostRoot ([IO.Path]::GetFullPath((Join-Path $RepositoryRoot $src))) $capRootFull) -and
                $capName -notin @($project.HostCapabilities)){
                throw '[Graph.HostCapability] host capability source requires an explicit host grant.'
            }
        }
    }

    $projects += $project
}
# Public contracts carry their dependency roots and static libraries to every
# consumer. Derive this once from module ownership instead of duplicating the
# same transitive paths/links in each native application and test target.
$staticTargets=@{}
foreach($candidate in $projects){if($candidate.Type -eq 'StaticLibrary'){$staticTargets[$candidate.Owner]=$candidate.Name}}
function Collect-PublicDependency([string]$Name,[hashtable]$Found){
    if(!$moduleNames.ContainsKey($Name) -or $Found.ContainsKey($Name)){return}
    $Found[$Name]=$true
    foreach($dependency in @($moduleNames[$Name].PublicDependencies)){if($dependency){Collect-PublicDependency $dependency $Found}}
}
foreach($project in $projects){
    $dependencies=@{}
    $ownedDependencies=@()
    # Host parser tools receive only explicitly referenced public contracts;
    # their project ownership does not pull the shipping game into a host tool.
    if(-not @($project.HostCapabilities|Where-Object {$_}).Count){
        $ownedDependencies=@($moduleNames[$project.Owner].PublicDependencies)
        if(-not $project.PublicContractOnly){$ownedDependencies+=@($moduleNames[$project.Owner].PrivateDependencies)}
    }
    foreach($name in $ownedDependencies){if($name){Collect-PublicDependency $name $dependencies}}
    foreach($reference in @($project.References)){
        $referenced=@($projects|Where-Object Name -eq $reference|Select-Object -First 1)
        if($referenced.Count){Collect-PublicDependency $referenced[0].Owner $dependencies}
    }
    foreach($name in @($dependencies.Keys|Sort-Object)){
        if($name -eq $project.Owner){continue}
        # Games consume the graphics-free World/session seats. RenderCore also
        # has device-facing public seats; their optional RHI root is not granted
        # to game targets merely because World exports content identity values.
        # Authored forbidden includes remain visible to the boundary checker.
        if(-not($name -eq 'RenderBackend' -and $moduleNames[$project.Owner].Root -match '^Projects/')){
            $project.Includes=@(@($project.Includes)+@($moduleNames[$name].PublicRoots)|Where-Object {$_}|Select-Object -Unique)
        }
        if($staticTargets.ContainsKey($name) -and $staticTargets[$name] -ne $project.Name){
            $project.References=@(@($project.References)+$staticTargets[$name]|Where-Object {$_}|Select-Object -Unique)
            if($project.ContainsKey('AllowedReferences')){$project.AllowedReferences=@(@($project.AllowedReferences)+$staticTargets[$name]|Select-Object -Unique)}
        }
    }
}
$expected = @($catalog.ExpectedTargets[$Platform] | Where-Object { $_ })
$expectedSuites = @($catalog.ExpectedNativeSuites[$Platform] | Where-Object { $_ })
if (-not $expected.Count -or -not $expectedSuites.Count -or -not $projects.Count) {
    throw '[Graph.Coverage] empty expected targets/native suites or resolved graph.'
}
if (@(Compare-Object @($projects.Name | Sort-Object) @($expected | Sort-Object)).Count) {
    throw '[Graph.Coverage] resolved targets differ from expected inventory.'
}
foreach ($suite in $expectedSuites) {
    $matches = @($projects | Where-Object { $_.Name -eq $suite -and
        $_.Type -eq $(if ($Platform -eq 'Windows') { 'Application' } else { 'NativeExecutable' }) })
    if ($matches.Count -ne 1) { throw "[Graph.Coverage] missing native suite '$suite'." }
}
foreach ($project in $projects) {
    foreach ($reference in $project.References) {
        $referencedHost=@($projects|Where-Object {$_.Name -eq $reference -and @($_.HostCapabilities|Where-Object {$_}).Count})
        if($referencedHost.Count){throw '[Graph.HostCapability] host parser applications cannot be linked by another target.'}
        if ($reference -notin $expected) {
            throw "[Graph.Reference] unknown reference '$reference' from '$($project.Name)'."
        }
    }
    foreach($library in $project.SystemLibraries){
        if($library -notin @($manifest.SystemLibraries)){throw "[Graph.Reference] undeclared native system library '$library'."}
    }
}
# Preserve platform-specific metadata/Projects views for every existing consumer.
$manifest.Projects = @($expected | ForEach-Object { $name=$_; $projects | Where-Object Name -eq $name })
$manifest.Modules = $catalog.Modules
$manifest.HostCapabilities = $hostCapabilities
$manifest.NativeSuites = $expectedSuites
$manifest.NativeTools=@($projects|Where-Object {$_.ValidationRole -eq 'DeviceProbe'}|ForEach-Object Name)
$manifest.SelectedProjectName=$SelectedProject
$manifest.Paths=@{
    WindowsBuildRoot='Build/Windows'
    WindowsBinaryRoot='Binaries/Win64'
    WindowsIntermediateRoot='Intermediate/Win64'
    WindowsCompositionRoot='Intermediate/Windows/ProjectSelection'
    AndroidIntermediateRoot='Intermediate/Android'
}
$manifest.InactiveSources = @($catalog.Targets | Where-Object { $Platform -notin $_.Platforms } | ForEach-Object {
    @($_.Common.Sources) + @($_.Platform.Values | ForEach-Object { @($_.Sources)+@($_.AddSources) })
} | Where-Object { $_ })
$manifest.GraphProvenance = @{
    SchemaVersion=1; Kind='Catalog'; Catalog=$catalogPath
    CatalogHash=(Get-FileHash -LiteralPath $catalogPath -Algorithm SHA256).Hash
    ManifestHash=(Get-FileHash -LiteralPath $ManifestPath -Algorithm SHA256).Hash
    Platform=$Platform
}
foreach($name in @($projects|Where-Object {$_.Project}|ForEach-Object Project|Sort-Object -Unique)){
    $path=Join-Path $RepositoryRoot "Projects/$name/Project.psd1";$definition=Import-PowerShellDataFile $path
    if($definition.SchemaVersion -notin @(2,3) -or
        $definition.LevelStreamingApplicationHeader -notmatch '^[A-Za-z0-9_]+\.h$' -or
        $definition.LevelStreamingApplicationFactory -notmatch '^[A-Za-z_][A-Za-z0-9_]*(?:::[A-Za-z_][A-Za-z0-9_]*)+$' -or
        -not (Test-Path -LiteralPath (Join-Path $RepositoryRoot "$($definition.PublicRoot)/$($definition.LevelStreamingApplicationHeader)"))){
        throw "[Graph.Composition] $name requires schema 2/3 and a valid LevelStreaming application header/factory."
    }
}
if($Platform -eq 'Android'){
    $descriptorPath=Join-Path $RepositoryRoot "Projects/$SelectedProject/Project.psd1"
    $descriptor=Import-PowerShellDataFile -LiteralPath $descriptorPath
    if($descriptor.SchemaVersion -notin @(2,3) -or $descriptor.Name -ne $SelectedProject -or $descriptor.Target -notin $expected){throw '[Graph.Project] invalid selected project metadata.'}
    $manifest.SelectedProject=$descriptor;$manifest.Target.Name=$descriptor.Target;$manifest.Identity.ApplicationId=$descriptor.ApplicationId
    $manifest.Outputs.ApkName=$descriptor.Target+'.apk'
    foreach($configuration in @('Debug','Release')){$manifest.Outputs.Apks[$configuration]="Binaries/Android/arm64-v8a/$configuration/$($descriptor.Target).apk"}
    $manifest.GraphProvenance.Project=$SelectedProject;$manifest.GraphProvenance.ProjectHash=(Get-FileHash -LiteralPath $descriptorPath).Hash
}
return $manifest
