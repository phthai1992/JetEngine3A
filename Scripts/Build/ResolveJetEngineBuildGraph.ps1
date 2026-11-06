[CmdletBinding()]
param(
    [string]$RepositoryRoot,
    [Parameter(Mandatory=$true)][ValidateSet('Windows','Android')][string]$Platform,
    [string]$ManifestPath,
    [Alias('Project')][ValidatePattern('^[A-Za-z][A-Za-z0-9_]*$')][string]$SelectedProject='Sandbox',
    [ValidateSet('Legacy','PlayObjects','LevelStreaming')][string]$CompositionProfile='Legacy'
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

# ADR-0025: this capability belongs to host targets, never module public roots.
$hostCapabilities=if($catalog.ContainsKey('HostCapabilities')){$catalog.HostCapabilities}else{@{}}
function Under-HostRoot([string]$Path,[string]$Root){
    $Path.Equals($Root,[StringComparison]::OrdinalIgnoreCase) -or
        $Path.StartsWith($Root.TrimEnd('/','\')+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)
}
foreach($name in $hostCapabilities.Keys){
    $cap=$hostCapabilities[$name]
    $pin='Framework/ThirdParty/tomlplusplus/v3.4.0'
    if($name -cne 'TomlPlusPlus' -or $cap.Version -cne '3.4.0' -or
        $cap.Revision -cne '30172438cee64926dc41fdd9c11fb3ba5b2ba9de' -or
        $cap.Root -cne $pin -or $cap.IncludeRoot -cne "$pin/include" -or
        $cap.Header -cne "$pin/include/toml++/toml.hpp" -or $cap.License -cne "$pin/LICENSE" -or
        $cap.HeaderSha256 -cne '6B5172AD4DD6519AEC67B919181FA7A38A2234131E5B2AFA232DFE444819783E' -or
        $cap.LicenseSha256 -cne '529BC3900A9571E49DB285B0DF432397E70B881CC3BF48DE6667AE74FF4B06D8' -or
        @($cap.Defines).Count -ne 3 -or @('TOML_ENABLE_UNRELEASED_FEATURES=0','TOML_EXCEPTIONS=0','TOML_HEADER_ONLY=1'|Where-Object {$_ -notin $cap.Defines}).Count){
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
        if ($capability -notin @('FoundationMath','FoundationBackend','FoundationHost')) {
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
    if ($project.UsesFoundationMath -and
        $moduleNames[$target.Owner].Capabilities -notcontains 'FoundationMath') {
        throw "[Graph.Capability] target '$($target.Name)' requests math outside its owner's declared capability."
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

    foreach($name in @($project.HostCapabilities|Where-Object {$_})){
        if(!$hostCapabilities.ContainsKey($name) -or $project.ValidationRole -ne 'HostTool' -or
            $project.Type -ne 'Application' -or $Platform -ne 'Windows' -or
            @($target.Platforms).Count -ne 1 -or $target.Platforms[0] -ne 'Windows' -or
            $moduleNames[$target.Owner].Root -notmatch '^(Projects/[^/]+|Framework/Source/Programs/[^/]+)$' -or
            @($project.Sources|Where-Object {$_ -notmatch '^(Projects/[^/]+/Tools/|Framework/Source/Programs/)'}).Count){
            throw '[Graph.HostCapability] parser grant requires an isolated Windows host-tool target.'
        }
        $cap=$hostCapabilities[$name]
        # Inactive host capabilities do not impose host files on Android/native graphs.
        foreach($file in @(@{Path=$cap.Header;Hash=$cap.HeaderSha256},@{Path=$cap.License;Hash=$cap.LicenseSha256})){
            $full=Join-Path $RepositoryRoot $file.Path
            if(!(Test-Path -LiteralPath $full -PathType Leaf) -or (Get-FileHash -LiteralPath $full -Algorithm SHA256).Hash -cne $file.Hash){
                throw '[Graph.HostCapability] pinned parser input is missing or modified.'
            }
        }
        if(@($project.Defines|Where-Object {$_ -match '^TOML_' -and $_ -notin $cap.Defines}).Count){
            throw '[Graph.HostCapability] parser feature overrides are forbidden.'
        }
        $project.Includes=@(@($project.Includes)+$cap.IncludeRoot|Where-Object {$_}|Select-Object -Unique)
        $project.Defines=@(@($project.Defines)+@($cap.Defines)|Where-Object {$_}|Select-Object -Unique)
    }
    foreach($capName in $hostCapabilities.Keys){
        $cap=$hostCapabilities[$capName]
        foreach($include in @($project.Includes|Where-Object {$_})){
            if((Under-HostRoot ([IO.Path]::GetFullPath((Join-Path $RepositoryRoot $include))) ([IO.Path]::GetFullPath((Join-Path $RepositoryRoot $cap.Root)))) -and
                $capName -notin @($project.HostCapabilities)){
                throw '[Graph.HostCapability] parser include root requires an explicit host grant.'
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
        if(-not($name -eq 'GraphicsRHI' -and $moduleNames[$project.Owner].Root -match '^Projects/')){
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
        if ($reference -notin $expected -and $reference -notin @('FoundationRenderer','FoundationOS')) {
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
$manifest.CompositionProfile=$CompositionProfile
$manifest.SelectedProjectName=$SelectedProject
$profileSuffix=if($CompositionProfile -ne 'Legacy'){'/'+$CompositionProfile}else{''}
$androidSuffix=if($CompositionProfile -eq 'LevelStreaming'){$profileSuffix+'/'+$SelectedProject}else{$profileSuffix}
# Keep native object paths below the Windows/Ninja limit; binary/profile names stay explicit.
$androidWorkSuffix=if($CompositionProfile -eq 'LevelStreaming'){'/LS/'+$(if($SelectedProject -eq 'Sandbox'){'S'}else{'C'})}else{$profileSuffix}
$manifest.Paths=@{
    WindowsBuildRoot="Build/Windows$profileSuffix";WindowsBinaryRoot="Binaries/Win64$profileSuffix"
    WindowsIntermediateRoot="Intermediate/Win64$profileSuffix";WindowsCompositionRoot="Intermediate/Windows/ProjectSelection$profileSuffix"
    AndroidIntermediateRoot="Intermediate/Android$androidWorkSuffix"
}
$manifest.InactiveSources = @($catalog.Targets | Where-Object { $Platform -notin $_.Platforms } | ForEach-Object {
    @($_.Common.Sources) + @($_.Platform.Values | ForEach-Object { @($_.Sources)+@($_.AddSources) })
} | Where-Object { $_ })
$manifest.GraphProvenance = @{
    SchemaVersion=1; Kind='Catalog'; Catalog=$catalogPath
    CatalogHash=(Get-FileHash -LiteralPath $catalogPath -Algorithm SHA256).Hash
    ManifestHash=(Get-FileHash -LiteralPath $ManifestPath -Algorithm SHA256).Hash
    Platform=$Platform
    CompositionProfile=$CompositionProfile
}
if($CompositionProfile -ne 'Legacy'){
    foreach($name in @($projects|Where-Object {$_.Project}|ForEach-Object Project|Sort-Object -Unique)){
        $path=Join-Path $RepositoryRoot "Projects/$name/Project.psd1";$definition=Import-PowerShellDataFile $path
        if($CompositionProfile -eq 'LevelStreaming'){if($definition.SchemaVersion -notin @(2,3)){throw '[Graph.Composition] schema 2/3 is required.'};$definition.ApplicationHeader=$definition.LevelStreamingApplicationHeader;$definition.ApplicationFactory=$definition.LevelStreamingApplicationFactory}
        if($definition.ApplicationHeader -notmatch '^[A-Za-z0-9_]+\.h$' -or
            $definition.ApplicationFactory -notmatch '^[A-Za-z_][A-Za-z0-9_]*(?:::[A-Za-z_][A-Za-z0-9_]*)+$' -or
            -not (Test-Path -LiteralPath (Join-Path $RepositoryRoot "$($definition.PublicRoot)/$($definition.ApplicationHeader)"))){
            throw "[Graph.Composition] $name requires a valid managed application header/factory; Legacy fallback is forbidden."
        }
    }
    # Only generated output/cache paths are rewritten. Foundation/toolchain and
    # content semantics are shared authored inputs, not profile-owned caches.
    function Convert-ManagedOutput($Value){
        if($Value -is [hashtable]){$result=@{};foreach($key in $Value.Keys){$result[$key]=Convert-ManagedOutput $Value[$key]};return $result}
        if($Value -is [array]){return ,@($Value|ForEach-Object {Convert-ManagedOutput $_})}
        if($Value -is [string]){return $Value.Replace('Binaries/Android/arm64-v8a/',"Binaries/Android/arm64-v8a$androidSuffix/").Replace('Intermediate/Android',"Intermediate/Android$androidWorkSuffix").Replace('Build/Android',"Build/Android$androidWorkSuffix")}
        return $Value
    }
    if($Platform -eq 'Android'){$manifest.Outputs=Convert-ManagedOutput $manifest.Outputs}
    foreach($module in $manifest.Modules|Where-Object {$_.GeneratedRoots}){
        $module.GeneratedRoots=@($module.GeneratedRoots|ForEach-Object {
            if($_ -match '^Intermediate/Android/ProjectSelection$'){$_ -replace 'Android/',("Android"+$androidWorkSuffix+"/")}
            elseif($_ -match 'ProjectSelection$'){$_+$profileSuffix}else{$_}
        })
    }
}
if($Platform -eq 'Android'){
    $descriptorPath=Join-Path $RepositoryRoot "Projects/$SelectedProject/Project.psd1"
    $descriptor=Import-PowerShellDataFile -LiteralPath $descriptorPath
    if($descriptor.SchemaVersion -notin @(1,2,3) -or $descriptor.Name -ne $SelectedProject -or $descriptor.Target -notin $expected){throw '[Graph.Project] invalid selected project metadata.'}
    $manifest.SelectedProject=$descriptor;$manifest.Target.Name=$descriptor.Target;$manifest.Identity.ApplicationId=$descriptor.ApplicationId
    if($CompositionProfile -ne 'Legacy'){$manifest.Identity.ApplicationId+='.'+$CompositionProfile.ToLowerInvariant()}
    $manifest.Outputs.ApkName=$descriptor.Target+'.apk'
    foreach($configuration in @('Debug','Release')){$manifest.Outputs.Apks[$configuration]="Binaries/Android/arm64-v8a$androidSuffix/$configuration/$($descriptor.Target).apk"}
    $manifest.GraphProvenance.Project=$SelectedProject;$manifest.GraphProvenance.ProjectHash=(Get-FileHash -LiteralPath $descriptorPath).Hash
    if($SelectedProject -ne 'Sandbox' -and $manifest.Shaders.SourceRoot -match '^Projects/Sandbox/'){
        $manifest.Shaders.SourceRoot="Projects/$SelectedProject/Content/Shaders/Triangle"
        $manifest.Shaders.Sources=@($manifest.Shaders.Sources|ForEach-Object {$_ -replace '^Projects/Sandbox/',"Projects/$SelectedProject/"})
    }
}
return $manifest
