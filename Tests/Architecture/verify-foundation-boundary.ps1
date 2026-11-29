[CmdletBinding()]
param(
    [switch]$RequireProductionEntry,
    [string]$FixtureRoot,
    [switch]$RunFixtureTests
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'LevelManagerBoundaryRules.ps1')
$repoRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$scanRoot = if ($FixtureRoot) { [System.IO.Path]::GetFullPath($FixtureRoot) } else { $repoRoot }
$violations = [System.Collections.Generic.List[string]]::new()
$extensions = @('.h','.hpp','.c','.cc','.cpp','.cxx')

$allowedFilamentPrivate = [System.IO.Path]::GetFullPath((Join-Path $scanRoot 'Engine\Source\Runtime\FilamentBackend\Private'))
$allowedPlatformPrivate = [System.IO.Path]::GetFullPath((Join-Path $scanRoot 'Engine\Source\Runtime\Platform\Private'))
$mathGateway = [System.IO.Path]::GetFullPath((Join-Path $scanRoot 'Engine\Source\Runtime\Core\Public\Math.h'))

$files = [System.Collections.Generic.List[System.IO.FileInfo]]::new()
$pendingDirs = [System.Collections.Generic.Stack[string]]::new()
$pendingDirs.Push($scanRoot)
while ($pendingDirs.Count -gt 0) {
    $currentDir = $pendingDirs.Pop()
    foreach ($subDir in @(Get-ChildItem -LiteralPath $currentDir -Directory -Force -ErrorAction SilentlyContinue)) {
        $subFull = $subDir.FullName
        if ((-not $FixtureRoot -and $subFull -match '[\\/]Tests[\\/]Architecture[\\/]fixtures(?:[\\/]|$)') -or
            $subFull -match '[\\/](?:Build|Binaries|Intermediate|DerivedData|Saved|Captures|\.git)(?:[\\/]|$)') {
            continue
        }
        $pendingDirs.Push($subFull)
    }
    foreach ($candidateFile in @(Get-ChildItem -LiteralPath $currentDir -File -ErrorAction SilentlyContinue)) {
        if ($extensions -contains $candidateFile.Extension.ToLowerInvariant()) {
            $files.Add($candidateFile)
        }
    }
}

if ($RunFixtureTests) {
    $fixtureBase = Join-Path $PSScriptRoot 'fixtures\foundation-boundary'
    foreach ($valid in @('valid', 'valid-math-gateway', 'valid-object-runtime-edges', 'valid-filament-and-platform', 'valid-level-values', 'valid-checked-level-manager')) {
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
        'invalid-object-runtime-shared-ownership',
        'invalid-cooked-write', 'invalid-cooked-role', 'invalid-asset-filesystem',
        'invalid-framework-filesystem', 'invalid-project-filesystem', 'invalid-public-stream',
        'invalid-render-level-symbol', 'invalid-render-level-include', 'invalid-gameplay-native',
        'invalid-gameplay-parser', 'invalid-public-native-include', 'invalid-global-level-manager',
        'invalid-manager-native-include', 'invalid-manager-parser-include',
        'invalid-asset-private-level', 'invalid-renderer-private-level',
        'invalid-filament-include', 'invalid-win32-include', 'invalid-ndk-include',
        'invalid-theforge-include', 'valid-cooked-byte-source'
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
$publicForbiddenSymbol = '\b(?:IApp|ReloadDesc|WindowDesc|SwapChain|ANativeWindow|ANativeActivity|android_app|FileStream|FileMode|ResourceDirectory)\b|\b(?:Renderer|RenderTarget|Cmd)\s*[*&]|\b(?:ID3D12[A-Za-z0-9_]*|IDXGI[A-Za-z0-9_]*|Vk[A-Z][A-Za-z0-9_]*|filament::|utils::Entity)\b'
$publicUpstreamMathSymbol = '(?<![A-Za-z0-9_:])(?:::)?(?:vec2|vec3|vec4|Quat|mat2|mat3|mat4|Transform3|AffineTransform|Point3|Vector2|Vector3|Vector4|Matrix2|Matrix3|Matrix4|IVec[234]|UVec[234]|DVec[234]|Soa[A-Za-z0-9_]*)\b'

foreach ($file in $files) {
    $path = [System.IO.Path]::GetFullPath($file.FullName)
    $content = Get-Content -Raw -LiteralPath $path
    $codeOnly = [Text.RegularExpressions.Regex]::Replace($content, '/\*.*?\*/', '', [Text.RegularExpressions.RegexOptions]::Singleline)
    $codeOnly = [Text.RegularExpressions.Regex]::Replace($codeOnly, '//.*$', '', [Text.RegularExpressions.RegexOptions]::Multiline)
    foreach ($reason in @(Get-JetAmbientLevelManagerViolations $content)) { $violations.Add("Level manager boundary: $path ($reason)") }

    $isFilamentPrivate = $path.StartsWith($allowedFilamentPrivate + [IO.Path]::DirectorySeparatorChar, [StringComparison]::OrdinalIgnoreCase)
    $isPlatformPrivate = $path.StartsWith($allowedPlatformPrivate + [IO.Path]::DirectorySeparatorChar, [StringComparison]::OrdinalIgnoreCase)
    $isMathGateway = $path.Equals($mathGateway, [StringComparison]::OrdinalIgnoreCase)

    foreach ($match in [Text.RegularExpressions.Regex]::Matches($codeOnly, $includeDirective)) {
        $target = $match.Groups['Target'].Value.Replace('\', '/')

        # 1. The Forge is completely forbidden everywhere (Constitution 5.0.0 M6.2/M6.3).
        if ($target -match '(?i)(?:TheForge|Common_3/|(?:^|/)MathTypes\.h$|(?:^|/)IApp\.h$|(?:^|/)IGraphics\.h$|(?:^|/)IOperatingSystem\.h$)') {
            $violations.Add("Retired The Forge include is forbidden everywhere: $path ($target)")
            continue
        }

        # 2. Filament and Vulkan headers are permitted ONLY inside FilamentBackend/Private/**.
        if ($target -match '(?i)^(?:filament|backend|utils|math|vulkan)/') {
            if (-not $isFilamentPrivate) {
                $violations.Add("Filament/Vulkan include outside FilamentBackend/Private: $path ($target)")
            }
            continue
        }

        # 3. Win32 and Android NDK headers are permitted ONLY inside Platform/Private/**
        #    (and Platform's own module tests + standalone host tools/probes/benchmarks).
        if ($target -match '(?i)^(?:windows\.h|windowsx\.h|commctrl\.h|jni\.h|android_native_app_glue\.h)$' -or
            $target -cmatch '^android/.+$') {
            $isPlatformTests = $path -match '[\\/]Engine[\\/]Source[\\/]Runtime[\\/]Platform[\\/]Tests[\\/]'
            $isStandaloneHostTool = ($path -match '[\\/]Tests[\\/]Validation[\\/]Probes[\\/]') -or
                                    ($path -match '[\\/]Framework[\\/]Source[\\/]Programs[\\/]WorldLevelTool[\\/]Private[\\/]') -or
                                    ($path -match '[\\/]WorldScaleBenchmark\.cpp$') -or
                                    ($path -match '[\\/]Engine[\\/]Source[\\/]Runtime[\\/]Asset[\\/]Private[\\/]PayloadPages\.cpp$')
            if (-not $isPlatformPrivate -and -not $isPlatformTests -and -not $isStandaloneHostTool) {
                $violations.Add("Win32/Android NDK include outside Platform/Private: $path ($target)")
            }
            continue
        }
    }

    if ($isMathGateway) {
        foreach ($match in [Text.RegularExpressions.Regex]::Matches($codeOnly, '(?im)^\s*#\s*include\s*(?<Delim>[<"])(?<Target>[^>"]+)[>"]')) {
            if ($match.Groups['Delim'].Value -eq '"') {
                $violations.Add("Core/Public/Math.h must have zero non-STL includes (ADR-0030): $path ($($match.Groups['Target'].Value))")
            }
        }
    }

    $isPublic = $path -match '[\\/]Public[\\/]' -or $path -match '[\\/](Framework|Projects)[\\/].*\.(h|hpp)$'
    $ordinaryGameplay = $path -match '[\\/]Framework[\\/]Source[\\/](?:GameFramework|SceneFramework)[\\/]Public[\\/]' -and
        $path -notmatch '[\\/]Public[\\/]Host[\\/]'
    $lowerService = $path -match '[\\/]Engine[\\/]Source[\\/]Runtime[\\/](?:Asset|RenderBackend|FilamentBackend|RenderCore|Renderer)[\\/](?:Public|Private)[\\/]'
    if (($ordinaryGameplay -or $lowerService) -and
        ($codeOnly -match '\b(?:LevelId|LevelDesc)\b' -or
         $codeOnly -match '#\s*include\s*[<"][^>"\r\n]*(?:LevelId|LevelDesc)\.h[>"]')) {
        $violations.Add("Native Level handle leaked into a lower service or ordinary gameplay header: $path")
    }
    if ($ordinaryGameplay -and $codeOnly -match '\btoml\s*::|#\s*include\s*[<"][^>"\r\n]*toml') {
        $violations.Add("Host parser leaked into an ordinary gameplay header: $path")
    }
    if ($ordinaryGameplay -and $codeOnly -match '#\s*include\s*[<"](?:[^>"\r\n]*[/\\])?(?:EngineRuntime|IGameInstance|IGameInstanceSource|World|EntityId|LevelTransitionTypes|IGraphicsDevice|IRenderBackend|RenderScene|PlaySessionAdapter|PlayWorldState|SourceDocumentParser|StartupConfigParser)\.h[>"]') {
        $violations.Add("Native integration or Private implementation include in ordinary gameplay: $path")
    }
    if ($isPublic -and $codeOnly -match '#\s*include\s*[<"](?:windows\.h|windowsx\.h|commctrl\.h|jni\.h|android_native_app_glue\.h|android/[^>"]+|vulkan/[^>"]+|filament/[^>"]+|backend/[^>"]+|utils/[^>"]+|math/[^>"]+|d3d\w*\.h)[>"]') {
        $violations.Add("Native SDK/Filament include leaked into a public header: $path")
    }
    if ($isPublic -and $codeOnly -match $publicForbiddenSymbol) {
        $violations.Add("Foundation/native symbol leaked into a public header: $path ($($Matches[0]))")
    }
    if ($isPublic) {
        $upstreamMatch = [regex]::Match($codeOnly, $publicUpstreamMathSymbol)
        if ($upstreamMatch.Success) {
            $violations.Add("Raw or non-allowlisted upstream math spelling leaked into a public header: $path ($($upstreamMatch.Value))")
        }
    }
    if ($path -match '[\\/]Engine[\\/]Source[\\/]Runtime[\\/]ObjectRuntime[\\/]Public[\\/]') {
        $sharedOwnership = [regex]::Match(
            $codeOnly, '\b(?:std::)?(?:shared_ptr|weak_ptr|enable_shared_from_this)\b')
        if ($sharedOwnership.Success) {
            $violations.Add("Shared-ownership smart pointer in an ObjectRuntime public header: $path ($($sharedOwnership.Value))")
        }
    }
}

# ADR-0011: ObjectRuntime sits at L2 and may depend only on Core.
$forbiddenObjectRuntimeIncludePattern =
    '(?i)^(?:Engine[\\/]Source[\\/]Runtime[\\/](?:World|EngineRuntime|RenderBackend|FilamentBackend|RenderCore|Renderer|Platform)\b|Engine[\\/]Foundation\b|Framework[\\/]|Projects[\\/])'
$forbiddenObjectRuntimeReferences = @(
    'World', 'JetEngineRuntime', 'RenderBackend', 'FilamentBackend', 'RenderCore', 'Renderer',
    'Platform', 'Sandbox'
)
foreach ($manifestRelative in @(
    'Scripts\Build\Windows\JetEngineBuild.psd1',
    'Scripts\Build\Android\JetEngineAndroidBuild.psd1'
)) {
    $objectRuntimeManifestPath = Join-Path $scanRoot $manifestRelative
    if (-not (Test-Path -LiteralPath $objectRuntimeManifestPath -PathType Leaf)) { continue }
    $objectRuntimeManifest = & (Join-Path $repoRoot 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -RepositoryRoot $scanRoot -ManifestPath $objectRuntimeManifestPath -Platform $(if ($manifestRelative -match 'Android') { 'Android' } else { 'Windows' })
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
        if ($project.UsesFoundationMath) {
            $violations.Add("$($project.Name) requests retired UsesFoundationMath in ${manifestRelative}.")
        }
    }
}

if (-not $FixtureRoot) {
    $headlessHostFiles = @($files | Where-Object {
        $_.FullName -match '[\\/]Engine[\\/]Tests[\\/](HeadlessHost\.(h|cpp)|NullRenderBackend\.h)$'
    })
    if ($headlessHostFiles.Count -eq 0) {
        $violations.Add('Expected headless host files (HeadlessHost.h/.cpp, NullRenderBackend.h) were not found under Engine/Tests.')
    }
    foreach ($manifestRelative in @(
        'Scripts\Build\Windows\JetEngineBuild.psd1',
        'Scripts\Build\Android\JetEngineAndroidBuild.psd1'
    )) {
        $manifestPath = Join-Path $repoRoot $manifestRelative
        if (-not (Test-Path -LiteralPath $manifestPath -PathType Leaf)) { continue }
        $manifest = & (Join-Path $repoRoot 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -RepositoryRoot $repoRoot -ManifestPath $manifestPath -Platform $(if ($manifestRelative -match 'Android') { 'Android' } else { 'Windows' })
        foreach ($shippingName in @('JetEngineSandbox', 'JetEngineContentValidation')) {
            $shippingProject = $manifest.Projects | Where-Object { $_.Name -eq $shippingName }
            foreach ($project in $shippingProject) {
                $shippingSources = @($project.Sources) + @($project.DebugOnlySources)
                $leaked = @($shippingSources | Where-Object {
                    $_ -match '(?i)Engine[\\/]Tests[\\/](HeadlessHost|NullRenderBackend|ResidencyTestBackend)'
                })
                if ($leaked.Count) {
                    $violations.Add("Headless test host is compiled into shipping target $shippingName in ${manifestRelative}: $($leaked -join ', ')")
                }
            }
        }

        $forbiddenRenderIncludePattern = '(?i)^(?:Engine[\\/]Source[\\/]Runtime[\\/]World\b|Framework[\\/]|Projects[\\/])'
        $forbiddenRenderReferences = @('World', 'Sandbox', 'ContentValidation')
        foreach ($renderModuleName in @('RenderCore', 'Renderer', 'FilamentBackend')) {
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

        foreach ($gameModuleName in @('Sandbox', 'ContentValidation')) {
            $gameProject = $manifest.Projects | Where-Object { $_.Name -eq $gameModuleName }
            foreach ($project in $gameProject) {
                foreach ($include in @($project.Includes | Where-Object { $_ })) {
                    if (($include -replace '/', '\') -match '(?i)Engine[\\/]Source[\\/]Runtime[\\/](?:RenderBackend|FilamentBackend)\b') {
                        $violations.Add("$gameModuleName declares a graphics backend include edge in ${manifestRelative}: $include")
                    }
                }
                foreach ($reference in @($project.References | Where-Object { $_ })) {
                    if (@('FilamentBackend', 'Platform') -contains $reference) {
                        $violations.Add("$gameModuleName declares a backend/platform reference edge in ${manifestRelative}: $reference")
                    }
                }
            }
        }
    }

    $productionFiles = @($files | Where-Object { $_.FullName -match '[\\/]Engine[\\/]Source[\\/](Programs|Runtime)[\\/]' })
    $hostToolEntries = @()
    $hostGraph = & (Join-Path $repoRoot 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -Platform Windows
    foreach ($tool in @($hostGraph.Projects | Where-Object ValidationRole -eq HostTool)) {
        foreach ($source in @($tool.Sources)) { $hostToolEntries += [IO.Path]::GetFullPath((Join-Path $repoRoot $source)) }
    }
    foreach ($tool in @($hostGraph.Projects | Where-Object ValidationRole -eq Benchmark)) {
        foreach ($source in @($tool.Sources)) {
            $path = [IO.Path]::GetFullPath((Join-Path $repoRoot $source))
            $shared = @($hostGraph.Projects | Where-Object {
                $_.ValidationRole -ne 'Benchmark' -and
                ($source -in @($_.Sources) + @($_.DebugOnlySources) -or $tool.Name -in @($_.References))
            })
            if ($source -notmatch '[\\/]Tests[\\/]' -or $shared.Count) {
                $violations.Add("Benchmark entry escapes its standalone test target: $source")
            } else { $hostToolEntries += $path }
        }
    }

    $windowsEntries = @()
    $androidEntries = @()
    foreach ($file in $productionFiles) {
        if ($file.FullName -in $hostToolEntries) { continue }
        $content = Get-Content -Raw -LiteralPath $file.FullName
        if ($content -match '\bDEFINE_APPLICATION_MAIN\s*\(') {
            $violations.Add("Retired DEFINE_APPLICATION_MAIN macro is forbidden: $($file.FullName)")
        }
        if ($content -match '(?m)^\s*(?:int|void)\s+(?:w?main|WinMain|wWinMain)\s*\(') {
            $windowsEntries += $file.FullName
        }
        if ($content -match '(?m)^\s*(?:extern\s+"C"\s+)?void\s+android_main\s*\(') {
            $androidEntries += $file.FullName
        }
    }
    $windowsEntries = @($windowsEntries | Sort-Object -Unique)
    $androidEntries = @($androidEntries | Sort-Object -Unique)

    $expectedWinEntry = [IO.Path]::GetFullPath((Join-Path $repoRoot 'Engine\Source\Programs\Launcher\Private\LauncherApp.cpp'))
    $expectedAndroidEntry = [IO.Path]::GetFullPath((Join-Path $repoRoot 'Engine\Source\Runtime\Platform\Private\Android\AndroidApplication.cpp'))

    if ($windowsEntries.Count -gt 1) {
        $violations.Add("Duplicate Windows production entries: $($windowsEntries -join ', ')")
    }
    if ($androidEntries.Count -gt 1) {
        $violations.Add("Duplicate Android production entries: $($androidEntries -join ', ')")
    }
    if ($RequireProductionEntry) {
        if ($windowsEntries.Count -ne 1 -or -not $windowsEntries[0].Equals($expectedWinEntry, [StringComparison]::OrdinalIgnoreCase)) {
            $violations.Add("Expected single Windows production entry in LauncherApp.cpp; found: $($windowsEntries -join ', ')")
        }
        if ($androidEntries.Count -ne 1 -or -not $androidEntries[0].Equals($expectedAndroidEntry, [StringComparison]::OrdinalIgnoreCase)) {
            $violations.Add("Expected single Android production entry (android_main) in Platform/Private/Android/AndroidApplication.cpp; found: $($androidEntries -join ', ')")
        }
    }
}

if ($violations.Count) {
    $violations | ForEach-Object { Write-Error $_ }
    exit 1
}
Write-Host "Foundation boundary validation passed for $scanRoot"
