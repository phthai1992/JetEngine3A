[CmdletBinding()]
param(
    [switch]$RequireProductionEntry,
    [string]$FixtureRoot,
    [switch]$RunFixtureTests
)

$ErrorActionPreference = 'Stop'
$repoRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$scanRoot = if ($FixtureRoot) { [System.IO.Path]::GetFullPath($FixtureRoot) } else { $repoRoot }
$violations = [System.Collections.Generic.List[string]]::new()
$extensions = @('.h','.hpp','.c','.cc','.cpp','.cxx')
$allowedFoundation = @(
    [System.IO.Path]::GetFullPath((Join-Path $scanRoot 'Engine\Source\Runtime\ForgeBackend\Private')),
    [System.IO.Path]::GetFullPath((Join-Path $scanRoot 'Engine\Source\Programs\Launcher\Private\FoundationHost'))
)
$mathGateway = [System.IO.Path]::GetFullPath((Join-Path $scanRoot 'Engine\Source\Runtime\Core\Public\Math.h'))
$mathHeader = 'Common_3/Utilities/Math/MathTypes.h'
$requiredAliases = [ordered]@{
    Vec2 = 'vec2'
    Vec3 = 'vec3'
    Vec4 = 'vec4'
    Quaternion = 'Quat'
    Mat3 = 'mat3'
    Mat4 = 'mat4'
    MatrixTransform = 'Transform3'
    Transform = 'AffineTransform'
}

$files = @(Get-ChildItem -LiteralPath $scanRoot -Recurse -File | Where-Object {
    $extensions -contains $_.Extension.ToLowerInvariant() -and
    ($FixtureRoot -or $_.FullName -notmatch '[\\/]Tests[\\/]Architecture[\\/]fixtures[\\/]') -and
    $_.FullName -notmatch '[\\/](?:Engine[\\/]Foundation[\\/]TheForge|Build|Binaries|Intermediate|DerivedData|Saved|Captures|\.git)[\\/]'
})

if ($RunFixtureTests) {
    $fixtureBase = Join-Path $PSScriptRoot 'fixtures\foundation-boundary'
    foreach ($valid in @('valid', 'valid-math-gateway', 'valid-object-runtime-edges')) {
        & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $PSCommandPath `
            -FixtureRoot (Join-Path $fixtureBase $valid)
        if ($LASTEXITCODE -ne 0) { throw "The valid fixture '$valid' was rejected." }
    }
    foreach ($invalid in @(
        'invalid-include',
        'invalid-symbol',
        'invalid-android-native',
        'invalid-direct-math-include',
        'invalid-raw-math-consumer',
        'invalid-object-runtime-reference',
        'invalid-object-runtime-include',
        'invalid-object-runtime-foundation-math',
        'invalid-object-runtime-shared-ownership'
    )) {
        $savedErrorActionPreference = $ErrorActionPreference
        $ErrorActionPreference = 'Continue'
        & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $PSCommandPath `
            -FixtureRoot (Join-Path $fixtureBase $invalid) 2>$null
        $fixtureExitCode = $LASTEXITCODE
        $ErrorActionPreference = $savedErrorActionPreference
        if ($fixtureExitCode -eq 0) { throw "The forbidden fixture '$invalid' was not rejected." }
    }
    Write-Host 'Foundation boundary fixture tests passed.'
}

$includeDirective = '(?im)^\s*#\s*include\s*[<"](?<Target>[^>"]+)[>"]'
$publicForbiddenSymbol = '\b(?:IApp|ReloadDesc|WindowDesc|SwapChain|ANativeWindow|ANativeActivity|android_app)\b|\b(?:Renderer|RenderTarget|Cmd)\s*[*&]|\b(?:ID3D12[A-Za-z0-9_]*|IDXGI[A-Za-z0-9_]*|Vk[A-Z][A-Za-z0-9_]*)\b'
$publicUpstreamMathSymbol = '(?<![A-Za-z0-9_:])(?:::)?(?:vec2|vec3|vec4|Quat|mat2|mat3|mat4|Transform3|AffineTransform|Point3|Vector2|Vector3|Vector4|Matrix2|Matrix3|Matrix4|IVec[234]|UVec[234]|DVec[234]|Soa[A-Za-z0-9_]*)\b'

foreach ($file in $files) {
    $path = [System.IO.Path]::GetFullPath($file.FullName)
    $content = Get-Content -Raw -LiteralPath $path
    $codeOnly = [Text.RegularExpressions.Regex]::Replace($content, '/\*.*?\*/', '', [Text.RegularExpressions.RegexOptions]::Singleline)
    $codeOnly = [Text.RegularExpressions.Regex]::Replace($codeOnly, '//.*$', '', [Text.RegularExpressions.RegexOptions]::Multiline)
    $isPrivateFoundationBoundary = $false
    foreach ($allowed in $allowedFoundation) {
        if ($path.StartsWith($allowed + [IO.Path]::DirectorySeparatorChar, [StringComparison]::OrdinalIgnoreCase)) {
            $isPrivateFoundationBoundary = $true; break
        }
    }
    $isMathGateway = $path.Equals($mathGateway, [StringComparison]::OrdinalIgnoreCase)
    $foundationIncludes = @()
    foreach ($match in [Text.RegularExpressions.Regex]::Matches($content, $includeDirective)) {
        $target = $match.Groups['Target'].Value.Replace('\', '/')
        if ($target -match '(?i)(?:TheForge|Common_3/|(?:^|/)MathTypes\.h$|(?:^|/)IApp\.h$|(?:^|/)IGraphics\.h$|(?:^|/)IOperatingSystem\.h$)') {
            $foundationIncludes += $target
            $isExactMathInclude = $target.Equals($mathHeader, [StringComparison]::Ordinal)
            if (-not $isPrivateFoundationBoundary -and -not ($isMathGateway -and $isExactMathInclude)) {
                $violations.Add("Foundation include outside approved boundary: $path ($target)")
            }
        }
    }
    if ($isMathGateway) {
        if ($foundationIncludes.Count -ne 1 -or -not $foundationIncludes[0].Equals($mathHeader, [StringComparison]::Ordinal)) {
            $violations.Add("Math gateway must contain exactly one approved foundation include '$mathHeader': $path")
        }
        $declaredAliases = @([Text.RegularExpressions.Regex]::Matches(
            $codeOnly,
            '(?m)^\s*using\s+(?<Name>[A-Za-z_][A-Za-z0-9_]*)\s*=\s*::(?<Type>[A-Za-z_][A-Za-z0-9_]*)\s*;'
        ))
        if ($declaredAliases.Count -ne $requiredAliases.Count) {
            $violations.Add("Math gateway must expose exactly eight aliases; found $($declaredAliases.Count): $path")
        }
        foreach ($alias in $requiredAliases.GetEnumerator()) {
            $expected = '(?m)^\s*using\s+' + [regex]::Escape($alias.Key) + '\s*=\s*::' + [regex]::Escape($alias.Value) + '\s*;'
            if (-not [regex]::IsMatch($codeOnly, $expected)) {
                $violations.Add("Math gateway is missing exact alias '$($alias.Key) = ::$($alias.Value)': $path")
            }
        }
    }
    $isPublic = $path -match '[\\/]Public[\\/]' -or $path -match '[\\/](Framework|Projects)[\\/].*\.(h|hpp)$'
    if ($isPublic -and $codeOnly -match $publicForbiddenSymbol) {
        $violations.Add("Foundation/native symbol leaked into a public header: $path ($($Matches[0]))")
    }
    if ($isPublic -and -not $isMathGateway) {
        $upstreamMatch = [regex]::Match($codeOnly, $publicUpstreamMathSymbol)
        if ($upstreamMatch.Success) {
            $violations.Add("Raw or non-allowlisted upstream math spelling leaked into a public header: $path ($($upstreamMatch.Value))")
        }
    }
    # ADR-0011 contract C10 / FR-025: no ObjectRuntime public header may expose
    # a shared-ownership smart pointer. Ownership in that tier is a Core::Owned
    # held by the table plus generation-checked ObjectId handles; a shared_ptr
    # would hide the lifetime the whole contract exists to state. The
    # foundation-type half of FR-025 is already covered by the two public-header
    # checks above.
    if ($path -match '[\\/]Engine[\\/]Source[\\/]Runtime[\\/]ObjectRuntime[\\/]Public[\\/]') {
        $sharedOwnership = [regex]::Match(
            $codeOnly, '\b(?:std::)?(?:shared_ptr|weak_ptr|enable_shared_from_this)\b')
        if ($sharedOwnership.Success) {
            $violations.Add("Shared-ownership smart pointer in an ObjectRuntime public header: $path ($($sharedOwnership.Value))")
        }
    }
}

# ADR-0011 / FR-022, FR-023: ObjectRuntime sits at L2 and may declare an edge
# to Core and to nothing above it. The restriction is checked in the same
# authored manifests that decide the edges, rather than by reading them in
# review -- and against the scan root rather than the repository root, so a
# fixture supplying its own manifests proves this check fires instead of
# passing vacuously (research R7).
$forbiddenObjectRuntimeIncludePattern =
    '(?i)^(?:Engine[\\/]Source[\\/]Runtime[\\/](?:World|EngineRuntime|GraphicsRHI|ForgeBackend|RenderCore|Renderer)\b|Engine[\\/]Foundation\b|Framework[\\/]|Projects[\\/])'
$forbiddenObjectRuntimeReferences = @(
    'World', 'JetEngineRuntime', 'GraphicsRHI', 'ForgeBackend', 'RenderCore', 'Renderer',
    'Sandbox', 'FoundationRenderer', 'FoundationOS'
)
foreach ($manifestRelative in @(
    'Scripts\Build\Windows\JetEngineBuild.psd1',
    'Scripts\Build\Android\JetEngineAndroidBuild.psd1'
)) {
    $objectRuntimeManifestPath = Join-Path $scanRoot $manifestRelative
    if (-not (Test-Path -LiteralPath $objectRuntimeManifestPath -PathType Leaf)) { continue }
    $objectRuntimeManifest = Import-PowerShellDataFile -LiteralPath $objectRuntimeManifestPath
    foreach ($project in @($objectRuntimeManifest.Projects |
                           Where-Object { $_.Name -in @('ObjectRuntime', 'ObjectRuntimeTests') })) {
        foreach ($include in @($project.Includes | Where-Object { $_ })) {
            if (($include -replace '/', '\') -match $forbiddenObjectRuntimeIncludePattern) {
                $violations.Add("$($project.Name) declares a forbidden include edge in ${manifestRelative}: $include")
            }
        }
        foreach ($reference in @($project.References | Where-Object { $_ })) {
            if ($forbiddenObjectRuntimeReferences -contains $reference) {
                $violations.Add("$($project.Name) declares a forbidden reference edge in ${manifestRelative}: $reference")
            }
        }
        # Research R8: the module is authored WITHOUT the foundation math
        # capability, which is a stronger statement than a comment -- the
        # foundation include root never reaches its command line, so the module
        # is physically unable to include a foundation header.
        if ($project.UsesFoundationMath) {
            $violations.Add("$($project.Name) requests the foundation math capability in ${manifestRelative}; it is authored without one so no foundation include root reaches its command line.")
        }
    }
}

if (-not $FixtureRoot) {
    # The test-only headless host (Engine/Tests/HeadlessHost.*,
    # NullGraphicsDevice.h) must contain no foundation type -- already implied
    # by the generic scan above since Engine/Tests is not in $allowedFoundation
    # -- and must never be compiled into a shipping target. Check both
    # authored build manifests directly, since that's the only place "ships"
    # is decided.
    $headlessHostFiles = @($files | Where-Object {
        $_.FullName -match '[\\/]Engine[\\/]Tests[\\/](HeadlessHost\.(h|cpp)|NullGraphicsDevice\.h)$'
    })
    if ($headlessHostFiles.Count -eq 0) {
        $violations.Add('Expected headless host files (HeadlessHost.h/.cpp, NullGraphicsDevice.h) were not found under Engine/Tests.')
    }
    foreach ($manifestRelative in @(
        'Scripts\Build\Windows\JetEngineBuild.psd1',
        'Scripts\Build\Android\JetEngineAndroidBuild.psd1'
    )) {
        $manifestPath = Join-Path $repoRoot $manifestRelative
        if (-not (Test-Path -LiteralPath $manifestPath -PathType Leaf)) { continue }
        $manifest = Import-PowerShellDataFile -LiteralPath $manifestPath
        $shippingProject = $manifest.Projects | Where-Object { $_.Name -eq 'JetEngineSandbox' }
        foreach ($project in $shippingProject) {
            $shippingSources = @($project.Sources) + @($project.DebugOnlySources)
            $leaked = @($shippingSources | Where-Object {
                $_ -match '(?i)Engine[\\/]Tests[\\/](HeadlessHost|NullGraphicsDevice)'
            })
            if ($leaked.Count) {
                $violations.Add("Headless test host is compiled into the shipping target JetEngineSandbox in ${manifestRelative}: $($leaked -join ', ')")
            }
        }

        # FR-023 (ADR-0009): the render modules consume extracted snapshot
        # data and must not reach back up. Neither RenderCore nor Renderer may
        # declare an include or reference edge to World, to a Framework
        # module, or to a project -- checked here by machinery, in the same
        # authored manifests that decide the edges, rather than by reading
        # them in review.
        $forbiddenRenderIncludePattern = '(?i)^(?:Engine[\\/]Source[\\/]Runtime[\\/]World\b|Framework[\\/]|Projects[\\/])'
        $forbiddenRenderReferences = @('World', 'Sandbox')
        foreach ($renderModuleName in @('RenderCore', 'Renderer')) {
            $renderProject = $manifest.Projects | Where-Object { $_.Name -eq $renderModuleName }
            foreach ($project in $renderProject) {
                foreach ($include in @($project.Includes | Where-Object { $_ })) {
                    if (($include -replace '/', '\') -match $forbiddenRenderIncludePattern) {
                        $violations.Add("$renderModuleName declares a forbidden include edge in ${manifestRelative}: $include")
                    }
                }
                foreach ($reference in @($project.References | Where-Object { $_ })) {
                    if ($forbiddenRenderReferences -contains $reference) {
                        $violations.Add("$renderModuleName declares a forbidden reference edge in ${manifestRelative}: $reference")
                    }
                }
            }
        }

        # SC-004 (ADR-0009): the Sandbox project owns no GPU work. Its target
        # must declare no GraphicsRHI (or backend) include or reference edge
        # -- the standing gate that keeps the edges T040 removed from coming
        # back.
        $sandboxProject = $manifest.Projects | Where-Object { $_.Name -eq 'Sandbox' }
        foreach ($project in $sandboxProject) {
            foreach ($include in @($project.Includes | Where-Object { $_ })) {
                if (($include -replace '/', '\') -match '(?i)Engine[\\/]Source[\\/]Runtime[\\/](?:GraphicsRHI|ForgeBackend)\b') {
                    $violations.Add("Sandbox declares a graphics include edge in ${manifestRelative}: $include")
                }
            }
            foreach ($reference in @($project.References | Where-Object { $_ })) {
                if (@('ForgeBackend', 'FoundationRenderer', 'FoundationOS') -contains $reference) {
                    $violations.Add("Sandbox declares a graphics reference edge in ${manifestRelative}: $reference")
                }
            }
        }
    }

    $productionFiles = @($files | Where-Object { $_.FullName -match '[\\/]Engine[\\/]Source[\\/](Programs|Runtime)[\\/]' })
    $entryLocations = foreach ($file in $productionFiles) {
        $content = Get-Content -Raw -LiteralPath $file.FullName
        if ($content -match '\bDEFINE_APPLICATION_MAIN\s*\(') { $file.FullName }
        if ($content -match '(?m)^\s*(?:int|void)\s+(?:w?main|WinMain)\s*\(') { $file.FullName }
    }
    $entryLocations = @($entryLocations | Sort-Object -Unique)
    if ($entryLocations.Count -gt 1) {
        $violations.Add("Duplicate production entry points: $($entryLocations -join ', ')")
    }
    if ($RequireProductionEntry -and $entryLocations.Count -ne 1) {
        $violations.Add("Exactly one production entry is required; found $($entryLocations.Count).")
    }
    if ($entryLocations.Count -eq 1) {
        $approvedEntryRoot = $allowedFoundation[1]
        if (-not ([IO.Path]::GetFullPath($entryLocations[0])).StartsWith($approvedEntryRoot, [StringComparison]::OrdinalIgnoreCase)) {
            $violations.Add("Production entry is not inside Launcher/Private/FoundationHost: $($entryLocations[0])")
        }
    }
}

if ($violations.Count) {
    $violations | ForEach-Object { Write-Error $_ }
    exit 1
}
Write-Host "Foundation boundary validation passed for $scanRoot"
