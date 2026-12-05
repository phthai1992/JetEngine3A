[CmdletBinding()]
param(
    [string]$RepositoryRoot,
    [ValidateSet('Windows','Android')][string]$Platform='Windows',
    [ValidateSet('Debug','Release')][string]$Configuration='Debug',


    [string]$CompilerDependencyFile,
    [switch]$RequireCompilerEvidence,
    [switch]$RunFixtureTests
)
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'LevelManagerBoundaryRules.ps1')
$toolRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
if (-not $RepositoryRoot) { $RepositoryRoot=$toolRoot }
$RepositoryRoot=[IO.Path]::GetFullPath($RepositoryRoot)
if ($RunFixtureTests) {
    & (Join-Path $PSScriptRoot 'fixtures/module-dependencies/run-fixtures.ps1')
    if (-not $?) { throw '[Dependencies.Fixtures] failed.' }
}
$graph=& (Join-Path $toolRoot 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -RepositoryRoot $RepositoryRoot -Platform $Platform
if ($graph.GraphProvenance.Kind -ne 'Catalog') { throw '[Dependencies.Schema] catalog required.' }
$modules=@($graph.Modules)
function Full([string]$Path) { [IO.Path]::GetFullPath((Join-Path $RepositoryRoot $Path)) }
function Under([string]$Path,[string]$Root) {
    $Path.StartsWith($Root.TrimEnd('/','\')+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)
}
$ownerCache=[Collections.Generic.Dictionary[string, object]]::new([StringComparer]::OrdinalIgnoreCase)
$moduleRootsMap=@($modules | ForEach-Object {
    $m=$_
    $roots=@((Full $m.Root))
    foreach($generatedRoot in @($m.GeneratedRoots|Where-Object {$_})){
        $roots+=(Full $generatedRoot)
    }
    @{ Module=$m; Roots=$roots }
})
function Owner([string]$Path) {
    $cached=$null
    if ($ownerCache.TryGetValue($Path, [ref]$cached)) { return $cached }
    $matches=[Collections.Generic.List[object]]::new()
    foreach ($entry in $moduleRootsMap) {
        $owned=$false
        foreach ($r in $entry.Roots) {
            if (Under $Path $r) { $owned=$true; break }
        }
        if ($owned) { $matches.Add($entry.Module) }
    }
    if ($matches.Count -ne 1) { throw "[Dependencies.Owner] missing/ambiguous owner: $Path" }
    $ownerCache[$Path]=$matches[0]
    return $matches[0]
}
$hostCapabilities=if($graph.HostCapabilities){$graph.HostCapabilities}else{@{}}
$publicRoots=@($modules | ForEach-Object { $_.PublicRoots } | ForEach-Object { Full $_ })
$inactiveSources=@($graph.InactiveSources | ForEach-Object { Full $_ })
$excluded=@($graph.Projects | ForEach-Object { $_.ExcludedSources } | Where-Object { $_ } | ForEach-Object { Full $_ })
$scanFiles=@()
foreach ($module in $modules) {
    # A declared Windows host tool is outside the Android compilation graph.
    # Keep its ownership roots for resolving edges; scan it on its own platform.
    if($module.Platforms -and $Platform -notin $module.Platforms){continue}
    $root=Full $module.Root
    if (-not (Test-Path -LiteralPath $root -PathType Container)) {
        throw "[Dependencies.Coverage] missing module root: $($module.Name)."
    }
    $moduleFiles=@(Get-ChildItem -LiteralPath $root -Recurse -File | Where-Object {
        $_.Extension -in @('.h','.hpp','.c','.cc','.cpp','.cxx') -and
        $_.FullName -notin $inactiveSources -and $_.FullName -notin $excluded -and $_.FullName -notmatch '[\\/]Tests[\\/]Contracts[\\/]'
    })
    foreach($generatedRoot in $module.GeneratedRoots){
        $generated=Full $generatedRoot
        if(Test-Path -LiteralPath $generated){$moduleFiles+=@(Get-ChildItem -LiteralPath $generated -Recurse -File|Where-Object {$_.Extension -in @('.h','.hpp')})}
    }
    if (-not $moduleFiles.Count) { throw "[Dependencies.Coverage] no files in $($module.Name)." }
    $scanFiles+=$moduleFiles
}
$violations=[Collections.Generic.List[string]]::new()
$includeCount=0
function Is-VerificationTarget($Target) {
    $Target.Name -in $graph.NativeSuites -or
        ($Target.ValidationRole -eq 'DeviceProbe' -and $Target.Name -in $graph.NativeTools)
}
$testHeaders=@{}
foreach($target in $graph.Projects){
    foreach($header in @($target.TestHeaders|Where-Object {$_})){
        $path=Full $header
        if(-not (Is-VerificationTarget $target) -or $path -notmatch '[\\/]Tests[\\/].*\.h(pp)?$' -or
            (Owner $path).Name -ne $target.Owner){throw '[Dependencies.TestHeader] owning verification target required.'}
        $testHeaders[$path]=$true
    }
}
$consumersByFile=[Collections.Generic.Dictionary[string, Collections.Generic.List[object]]]::new([StringComparer]::OrdinalIgnoreCase)
foreach($proj in $graph.Projects){
    foreach($src in @(@($proj.Sources)+@($proj.TestHeaders))){
        if(-not $src){continue}
        $fullSrc=Full $src
        $list=$null
        if(-not $consumersByFile.TryGetValue($fullSrc, [ref]$list)){
            $list=[Collections.Generic.List[object]]::new()
            $consumersByFile[$fullSrc]=$list
        }
        if(-not $list.Contains($proj)){$list.Add($proj)}
    }
}
$existingFiles=[Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
$skipDirNames=[Collections.Generic.HashSet[string]]::new([string[]]@('.git','Build','Binaries','Intermediate','DerivedData','Saved','ThirdParty','Captures','Content'), [StringComparer]::OrdinalIgnoreCase)
$dirStack=[Collections.Generic.Stack[string]]::new()
$dirStack.Push($RepositoryRoot)
while($dirStack.Count -gt 0){
    $curDir=$dirStack.Pop()
    try {
        foreach($f in [IO.Directory]::EnumerateFiles($curDir)){ [void]$existingFiles.Add($f) }
        foreach($d in [IO.Directory]::EnumerateDirectories($curDir)){
            $leaf=[IO.Path]::GetFileName($d)
            if($curDir -eq $RepositoryRoot -and $skipDirNames.Contains($leaf)){ continue }
            if($leaf -eq '.git'){ continue }
            $dirStack.Push($d)
        }
    } catch {}
}
foreach($mod in $modules){
    foreach($generatedRoot in @($mod.GeneratedRoots|Where-Object {$_})){
        $genFull=Full $generatedRoot
        if([IO.Directory]::Exists($genFull)){
            foreach($f in [IO.Directory]::EnumerateFiles($genFull, '*', [IO.SearchOption]::AllDirectories)){ [void]$existingFiles.Add($f) }
        }
    }
}
foreach($cap in $hostCapabilities.Values){
    if($cap.IncludeRoot){
        $capFull=Full $cap.IncludeRoot
        if([IO.Directory]::Exists($capFull)){
            foreach($f in [IO.Directory]::EnumerateFiles($capFull, '*', [IO.SearchOption]::AllDirectories)){ [void]$existingFiles.Add($f) }
        }
    }
}
foreach ($file in $scanFiles) {
    $owner=Owner $file.FullName
    $roots=@((Split-Path -Parent $file.FullName)) + $publicRoots + @(
        $owner.PrivateRoots | ForEach-Object { Full $_ }
    ) + @((Full 'Engine/Source/Runtime'),$RepositoryRoot)
    $roots+=@($owner.GeneratedRoots|ForEach-Object {Full $_})
    foreach($generatedRoot in $owner.GeneratedRoots){if(Test-Path -LiteralPath (Full $generatedRoot)){$roots+=@(Get-ChildItem -LiteralPath (Full $generatedRoot) -Directory|ForEach-Object FullName)}}
    # Private test support is accessible to its declared compiling test target,
    # never inferred from an arbitrary directory named Tests.
    $consumerList=$null
    $consumers=if($consumersByFile.TryGetValue($file.FullName, [ref]$consumerList)){ $consumerList.ToArray() } else { @() }
    foreach ($consumer in $consumers) { $roots+=@($consumer.Includes | ForEach-Object { Full $_ }) }
    # Resolve the finite vendor root for diagnostics; this does not grant it to
    # a compiler or to a source/header without an exclusive host consumer.
    foreach($cap in $hostCapabilities.Values){$roots+=@(Full $cap.IncludeRoot)}
    $text=[IO.File]::ReadAllText($file.FullName)
    foreach($reason in @(Get-JetAmbientLevelManagerViolations $text)){$violations.Add("[Dependencies.Manager] $($file.FullName): $reason")}
    # Strip comments but keep newlines/quoted strings, so commented includes
    # cannot supply fake edges and traversal in a real directive is resolved.
    $text=[regex]::Replace($text,'(?s)/\*.*?\*/|//[^\r\n]*|"(?:\\.|[^"\\])*"|''(?:\\.|[^''\\])*''', {
        param($m)
        if ($m.Value.StartsWith('/')) { return [regex]::Replace($m.Value,'[^\r\n]',' ') }
        return $m.Value
    })
    foreach ($match in [regex]::Matches($text,'(?m)^\s*#\s*include\s+([^\r\n]+)')) {
        ++$includeCount
        $directive=$match.Groups[1].Value.Trim()
        if ($directive -match '^<([^>]+)>$') {
            # Standard/native SDK includes are governed by the foundation
            # checker; a repository-shaped or host-capability angle include still resolves below.
            $include=$Matches[1]
            $isHostCapAngle=$false
            foreach($cap in $hostCapabilities.Values){
                $capHeaderLeaf=[IO.Path]::GetFileName($cap.Header)
                if($include -ieq $capHeaderLeaf){$isHostCapAngle=$true;break}
            }
            if (-not $isHostCapAngle -and $include -notmatch '^(?:Engine/|Projects/|Framework/|Core/|toml\+\+/|\.\.)') { continue }
        } elseif ($directive -match '^"([^"\r\n]+)"$') { $include=$Matches[1] }
        else { $violations.Add("[Dependencies.Include] unsupported include form in $($file.FullName): $directive"); continue }
        if ($include -match '^Common_3/') { continue } # checked by the finite foundation gate
        $resolved=$null
        foreach ($root in $roots) {
            $candidate=[IO.Path]::GetFullPath((Join-Path $root $include))
            if ($existingFiles.Contains($candidate) -or (-not (Under $candidate $RepositoryRoot) -and [IO.File]::Exists($candidate))) { $resolved=$candidate; break }
        }
        if (-not $resolved) {
            if($include -in @($owner.GeneratedIncludes) -and -not $RequireCompilerEvidence){continue}
            $violations.Add("[Dependencies.Include] unresolved governed include '$include' in $($file.FullName)"); continue
        }
        if (-not (Under $resolved $RepositoryRoot)) {
            $violations.Add("[Dependencies.Include] include escapes repository: $resolved"); continue
        }
        $parserInclude=$false
        foreach($capName in $hostCapabilities.Keys){
            $cap=$hostCapabilities[$capName]
            if(Under $resolved (Full $cap.Root)){
                $parserInclude=$true
                $ordinaryHeader=@($owner.PublicRoots|Where-Object {Under $file.FullName (Full $_)}).Count -gt 0
                if($ordinaryHeader -or !$consumers.Count -or @($consumers|Where-Object {
                    $_.ValidationRole -ne 'HostTool' -or $capName -notin @($_.HostCapabilities)
                }).Count){
                    $violations.Add("[Dependencies.HostCapability] parser include is not private to an exclusive host-tool source: $($file.FullName)")
                }
            }
        }
        if($parserInclude){continue}
        $destination=Owner $resolved
        $publicSource=@($owner.PublicRoots | Where-Object { Under $file.FullName (Full $_) }).Count -gt 0
        $privateDestination=@($destination.PrivateRoots | Where-Object { Under $resolved (Full $_) }).Count -gt 0
        if($publicSource -and $privateDestination){
            $violations.Add("[Dependencies.Private] public header includes private implementation: $($file.FullName) -> $resolved")
        }
        if($testHeaders.ContainsKey($resolved) -and
            (-not $consumers.Count -or @($consumers|Where-Object {-not (Is-VerificationTarget $_)}).Count)){
            $violations.Add("[Dependencies.TestHeader] non-verification consumer includes test-only header: $resolved")
        }
        if ($destination.Name -eq $owner.Name) { continue }
        $owningTest=$file.FullName -match '[\\/]Tests[\\/]' -and
            $destination.Name -eq 'TestSupport' -and $consumers.Count -gt 0 -and
            @($consumers | Where-Object {-not (Is-VerificationTarget $_)}).Count -eq 0
        if ($owningTest) { continue }
        $public=@($destination.PublicRoots | Where-Object { Under $resolved (Full $_) }).Count -gt 0
        $allowed=@($owner.PublicDependencies)+@($owner.PrivateDependencies)
        if (-not $public) {
            $violations.Add("[Dependencies.Private] $($owner.Name) includes private $($destination.Name): $resolved")
        } elseif ($destination.Name -notin $allowed) {
            $violations.Add("[Dependencies.Edge] undeclared $($owner.Name) -> $($destination.Name): $resolved")
        }
    }
}
# Every governed translation unit must participate in the resolved graph.
$hostCapabilitySourceOwner=@{}
foreach($capName in $hostCapabilities.Keys){
    foreach($src in @($hostCapabilities[$capName].Sources|Where-Object {$_})){
        $hostCapabilitySourceOwner[(Full $src)]=$capName
    }
}
$declared=@()
foreach($project in $graph.Projects){
    foreach($rawSource in @($project.Sources)+@($project.DebugOnlySources)|Where-Object {$_}){
        $fullSource=Full $rawSource
        $declared+=$fullSource
        if($hostCapabilitySourceOwner.ContainsKey($fullSource)){
            $reqCap=$hostCapabilitySourceOwner[$fullSource]
            if($project.ValidationRole -ne 'HostTool' -or $reqCap -notin @($project.HostCapabilities)){
                $violations.Add("[Dependencies.HostCapability] target '$($project.Name)' compiles '$rawSource' without '$reqCap' host grant")
            }
            continue
        }
        [void](Owner $fullSource)
    }
}
# A new/unlisted module must not escape the catalog by being absent from every
# target. Discover authored product areas as well as the declared module roots.
foreach ($area in @('Engine/Source','Engine/Tests','Projects','Framework/Source')) {
    $areaRoot=Full $area
    if (-not (Test-Path -LiteralPath $areaRoot)) { continue }
    foreach ($file in Get-ChildItem -LiteralPath $areaRoot -Recurse -File | Where-Object {
        $_.Extension -in @('.h','.hpp','.c','.cc','.cpp','.cxx') -and
        $_.FullName -notmatch '[\\/](?:Build|Binaries|Intermediate|DerivedData|Saved)[\\/]' -and
        $_.FullName -notmatch '[\\/]Tests[\\/]Contracts[\\/]'
    }) { [void](Owner $file.FullName) }
}
$excluded=@($graph.Projects | ForEach-Object { $_.ExcludedSources } | Where-Object { $_ } | ForEach-Object { Full $_ })
foreach ($file in $scanFiles | Where-Object Extension -in @('.c','.cc','.cpp','.cxx')) {
    if ($file.FullName -notin $declared -and $file.FullName -notin $excluded) {
        $violations.Add("[Dependencies.Coverage] unbuilt translation unit: $($file.FullName)")
    }
}
if ($RequireCompilerEvidence -and (-not $CompilerDependencyFile -or
    -not (Test-Path -LiteralPath $CompilerDependencyFile -PathType Leaf))) {
    throw '[Dependencies.Extraction] required compiler extraction unavailable; not a passing gate.'
}
if ($CompilerDependencyFile) {
    $dependencyText=[IO.File]::ReadAllText($CompilerDependencyFile)
    if ([string]::IsNullOrWhiteSpace($dependencyText)) { throw '[Dependencies.Extraction] empty compiler evidence.' }
    $compiled=@($graph.Projects|ForEach-Object { @($_.Sources); if($Configuration -eq 'Debug'){@($_.DebugOnlySources)} } | Where-Object {$_}|ForEach-Object {Full $_})
    foreach ($source in $compiled | Where-Object { $_ -match '\.(c|cc|cpp|cxx)$' } | Select-Object -Unique) {
        if (-not $dependencyText.Replace('\','/').ToLowerInvariant().Contains($source.Replace('\','/').ToLowerInvariant())) {
            $violations.Add("[Dependencies.Extraction] source missing from compiler evidence: $source")
        }
    }
}
if ($violations.Count) { throw ($violations -join "`n") }
[pscustomobject]@{
    Status='Passed'; Platform=$Platform; Modules=$modules.Count; Targets=@($graph.Projects).Count
    NativeSuites=@($graph.NativeSuites).Count; Files=$scanFiles.Count; Includes=$includeCount
    CompilerExtraction=$(if ($CompilerDependencyFile) { 'Provided' } else { 'NotRun' })
}
