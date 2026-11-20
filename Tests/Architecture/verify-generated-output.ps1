[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$repoRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
if (-not (Get-Command git.exe -ErrorAction SilentlyContinue)) {
    foreach ($gitDir in @('C:\Program Files\Git\cmd', 'C:\Program Files\Git\bin', 'C:\Program Files (x86)\Git\cmd')) {
        if (Test-Path -LiteralPath (Join-Path $gitDir 'git.exe') -PathType Leaf) {
            $env:PATH = "$gitDir;$env:PATH"
            break
        }
    }
}

$generatedRoots = @(
    'Binaries', 'Intermediate', 'DerivedData', 'Saved', 'Captures', 'Build'
)
$trackedGenerated = @(git -C $repoRoot ls-files -- $generatedRoots)
if ($trackedGenerated.Count) {
    throw "Generated output is tracked: $($trackedGenerated -join ', ')"
}

$probePaths = @(
    'Build/Windows/JetEngine.sln',
    'Binaries/Win64/Automation/JetEngineSandbox.exe',
    'Binaries/Win64/Automation/CompiledShaders/DIRECT3D12/Triangle.vert_0.dxil',
    'Binaries/Win64/Automation/Captures/JetEngineSandbox_triangle.png',
    'Binaries/Win64/Automation/Lifecycle/entry-lifecycle.json',
    'Build/Android/JetEngineAndroid.sln',
    'Binaries/Android/arm64-v8a/Debug/JetEngineSandbox.apk',
    'Binaries/Android/arm64-v8a/Release/JetEngineSandbox.apk',
    'Binaries/Android/arm64-v8a/Debug/JetEngineCoreMathTests',
    'Binaries/Android/arm64-v8a/Release/JetEngineCoreMathTests',
    'Intermediate/Android/CompiledShaders/VULKAN/Triangle.vert.spv',
    'Intermediate/Android/Staging/assets/PathStatement.txt'
)
foreach ($relative in $probePaths) {
    $absolute = Join-Path $repoRoot $relative
    if (Test-Path -LiteralPath $absolute) {
        git -C $repoRoot check-ignore -q -- $relative
        if ($LASTEXITCODE -ne 0) { throw "Generated path is not ignored: $relative" }
    }
}

foreach ($relative in @(
    'Binaries/Android/arm64-v8a/Debug/JetEngineCoreMathTests',
    'Binaries/Android/arm64-v8a/Release/JetEngineCoreMathTests'
)) {
    git -C $repoRoot check-ignore -q -- $relative
    if ($LASTEXITCODE -ne 0) { throw "Stable Android math-test output is not ignored: $relative" }
}

$authoredBuildInputs = @(
    Get-ChildItem -LiteralPath (Join-Path $repoRoot 'Scripts\Build\Windows') -File
    Get-ChildItem -LiteralPath (Join-Path $repoRoot 'Scripts\Build\Android') -File -Recurse
)
foreach ($input in $authoredBuildInputs) {
    $relative = $input.FullName.Substring($repoRoot.Length + 1).Replace('\', '/')
    git -C $repoRoot check-ignore -q -- $relative
    if ($LASTEXITCODE -eq 0) { throw "Authored build input is incorrectly ignored: $relative" }
}

$visibleGenerated = @(git -C $repoRoot status --short --untracked-files=all | Where-Object {
    $_ -match '^\?\? (?:Binaries|Intermediate|DerivedData|Saved|Captures|Build)/'
})
if ($visibleGenerated.Count) {
    throw "Generated output escaped ignore rules: $($visibleGenerated -join ', ')"
}

function Test-ProductionCredentialPath([string]$Relative) {
    return $Relative -match '(?i)(?:^|/)(?:google-services\.json|service-account[^/]*\.json)$' -or
        $Relative -match '(?i)(?:^|/)[^/]*(?:release|production|prod)[^/]*\.(?:jks|keystore|p12|pfx|pem)$' -or
        $Relative -match '(?i)(?:^|/)(?:credentials?|secrets?)(?:\.[^/]+)?$'
}

function Test-UnsupportedAndroidAbiPath([string]$Relative) {
    return $Relative -match '(?i)(?:^|/)(?:x86|x86_64|armeabi|armeabi-v7a)(?:/|$)'
}

function Test-GeneratedArtifactLeak([string]$Relative) {
    return $Relative -match '(?i)\.(?:sln|vcxproj|vcxproj\.filters|apk|aab|so|a|o|obj|dll|exe|pdb|class|dex|spv|dxil)$'
}

$sourceCandidates = @(
    @(git -C $repoRoot ls-files --cached --others --exclude-standard)
    @(git -c core.longpaths=true -C $repoRoot ls-files --others --ignored --exclude-standard -- ':!Binaries/' ':!Intermediate/' ':!DerivedData/' ':!Saved/' ':!Captures/' ':!Build/' ':!Engine/Foundation/TheForge/')
) | Where-Object {
    $_ -and
    $_ -notmatch '^(?:Binaries|Intermediate|DerivedData|Saved|Captures|Build)/' -and
    $_ -notmatch '^Engine/Foundation/TheForge(?:/|$)'
} | Sort-Object -Unique

$hardeningViolations = [Collections.Generic.List[string]]::new()
foreach ($relative in $sourceCandidates) {
    if (Test-ProductionCredentialPath $relative) {
        $hardeningViolations.Add("production credential/key path outside generated roots: $relative")
    }
    if (Test-UnsupportedAndroidAbiPath $relative) {
        $hardeningViolations.Add("unsupported Android ABI path outside generated roots: $relative")
    }
    if (Test-GeneratedArtifactLeak $relative) {
        $hardeningViolations.Add("generated/native artifact outside approved roots: $relative")
    }
    if ($relative -match '(?i)\.(?:gradle|properties|json|xml|ya?ml|env)$') {
        $absolute = Join-Path $repoRoot $relative
        if (Test-Path -LiteralPath $absolute -PathType Leaf) {
            $content = Get-Content -Raw -LiteralPath $absolute
            if ($content -match '(?i)-----BEGIN (?:RSA |EC |OPENSSH )?PRIVATE KEY-----' -or
                $content -match '(?im)^\s*(?:storePassword|keyPassword)\s*[=:]\s*\S+') {
                $hardeningViolations.Add("production key/password material outside generated roots: $relative")
            }
        }
    }
}
if ($hardeningViolations.Count) {
    throw "Android source-control hardening failed: $($hardeningViolations -join '; ')"
}

if (-not (Test-ProductionCredentialPath 'Config/prod-release.keystore') -or
    -not (Test-UnsupportedAndroidAbiPath 'Package/lib/x86_64/libForgeGame.so') -or
    -not (Test-GeneratedArtifactLeak 'Docs/JetEngineSandbox.apk') -or
    (Test-UnsupportedAndroidAbiPath 'Binaries/Android/arm64-v8a/Debug/libForgeGame.so')) {
    throw 'Android source-control hardening detector self-check failed.'
}

function Get-Sha256Text([string]$Text) {
    $sha = [Security.Cryptography.SHA256]::Create()
    try {
        $bytes = [Text.UTF8Encoding]::new($false).GetBytes($Text)
        return ([BitConverter]::ToString($sha.ComputeHash($bytes))).Replace('-', '').ToLowerInvariant()
    } finally { $sha.Dispose() }
}

function Get-AuthoredSnapshot {
    $paths = @(git -C $repoRoot ls-files --cached --others --exclude-standard) |
        Where-Object {
            $_ -and
            $_ -notmatch '^(?:Binaries|Intermediate|DerivedData|Saved|Captures|Build)/' -and
            $_ -notmatch '^Engine/Foundation/TheForge(?:/|$)'
        } | Sort-Object -Unique
    $records = foreach ($relative in $paths) {
        $absolute = Join-Path $repoRoot $relative
        if (-not (Test-Path -LiteralPath $absolute -PathType Leaf)) {
            "missing`t$relative"
            continue
        }
        $hash = (Get-FileHash -LiteralPath $absolute -Algorithm SHA256).Hash.ToLowerInvariant()
        "file`t$relative`t$hash"
    }
    return Get-Sha256Text ($records -join "`n")
}

function Test-ExcludedMaterial([string]$Relative) {
    return $Relative -match '(?i)(?:^|/)(?:\.gradle|\.idea|caches?|logs?|tooling)(?:/|$)' -or
        $Relative -match '(?i)(?:^|/)gradle/wrapper(?:/|$)' -or
        $Relative -match '(?i)(?:^|/)gradlew(?:\.bat)?$' -or
        $Relative -match '(?i)(?:^|/)gradle_sync(?:_impl)?\.bat$' -or
        $Relative -match '(?i)\.(?:apk|aab|so|a|o|obj|dll|exe|pdb|jar|log|binlog|cache|lock|tlog|lastbuildstate)$' -or
        $Relative -match '(?i)(?:^|/)(?:\.DS_Store|Thumbs\.db)$'
}

function Assert-GeneratedAndroidBuildGraph {
    $buildRoot = Join-Path $repoRoot 'Build\Android'
    $topLevel = Join-Path $buildRoot 'CMakeLists.txt'
    if (-not (Test-Path -LiteralPath $topLevel -PathType Leaf)) {
        throw 'Android generation must emit Build/Android/CMakeLists.txt.'
    }
    $legacyProjects = @(Get-ChildItem -LiteralPath $buildRoot -Recurse -File |
        Where-Object { $_.Extension -in @('.sln','.vcxproj','.filters') })
    if ($legacyProjects.Count -ne 0) {
        throw "Android generation must not emit Visual Studio projects: $($legacyProjects.FullName -join ', ')"
    }
    $cmakeFiles = @(Get-ChildItem -LiteralPath $buildRoot -Recurse -File |
        Where-Object { $_.Name -eq 'CMakeLists.txt' -or $_.Extension -eq '.cmake' } |
        Sort-Object FullName)
    if ($cmakeFiles.Count -lt 3) {
        throw 'Android generation must emit one top-level CMake file and deterministic target fragments.'
    }
    $cmakeText = ($cmakeFiles | ForEach-Object { Get-Content -Raw -LiteralPath $_.FullName }) -join "`n"
    foreach ($target in @(
        'FoundationOzzBase','FoundationOzzAnimation','FoundationOS','FoundationRenderer',
        'JetEngineCore','World','JetEngineRuntime','ForgeBackend','Sandbox')) {
        if ($cmakeText -notmatch ("add_library\(" + [regex]::Escape($target) + "\s+STATIC")) {
            throw "Generated CMake graph is missing static target $target."
        }
    }
    if ($cmakeText -notmatch 'add_library\(ForgeGame\s+SHARED') {
        throw 'Generated CMake graph must expose one shared ForgeGame target.'
    }
    $mathTargetMatch = [regex]::Match(
        $cmakeText,
        '(?s)add_executable\(JetEngineCoreMathTests(?<body>.*?)set_target_properties\(JetEngineCoreMathTests\s+PROPERTIES\s+OUTPUT_NAME\s+"JetEngineCoreMathTests"\)'
    )
    if (-not $mathTargetMatch.Success) {
        throw 'Generated CMake graph must expose the standalone JetEngineCoreMathTests executable.'
    }
    $mathTargetBody = $mathTargetMatch.Groups['body'].Value
    foreach ($required in @(
        'Engine[/\\]Tests[/\\]TestMain\.cpp',
        'Engine[/\\]Source[/\\]Runtime[/\\]Core[/\\]Tests[/\\]MathPublicContractCompile\.cpp',
        'Engine[/\\]Source[/\\]Runtime[/\\]Core[/\\]Tests[/\\]CoreMathConventionTests\.cpp',
        'ANDROID_ARM_NEON',
        'cxx_std_17',
        'target_link_libraries\(JetEngineCoreMathTests\s+PRIVATE\s+JetEngineCore\s*\)'
    )) {
        if ($mathTargetBody -notmatch $required) {
            throw "Generated JetEngineCoreMathTests target is missing required contract text: $required"
        }
    }
    if ($mathTargetBody -match 'FoundationRenderer|FoundationOS|ForgeBackend|ForgeGame|JetEngineApp\.cpp') {
        throw 'JetEngineCoreMathTests must remain Core-only and independent of graphics/application-host targets.'
    }
    $forgeGameMatch = [regex]::Match(
        $cmakeText,
        '(?s)add_library\(ForgeGame\s+SHARED(?<body>.*?)set_target_properties\(ForgeGame\s+PROPERTIES'
    )
    if (-not $forgeGameMatch.Success -or
        $forgeGameMatch.Groups['body'].Value -match 'JetEngineCoreMathTests|MathPublicContractCompile\.cpp|CoreMathConventionTests\.cpp|TestMain\.cpp') {
        throw 'Android math-test sources or target entered the ForgeGame/APK lifecycle graph.'
    }
    foreach ($required in @(
        'JetEngineApp\.cpp', 'AndroidVulkanPresentDiagnostics\.cpp',
        'android_native_app_glue\.c', '--wrap=SwappyVk_queuePresent',
        '--wrap=SwappyVk_setQueueFamilyIndex',
        'ANativeActivity_onCreate', 'ANDROID_VULKAN', 'c\+\+_shared',
        'JETENGINE_DEBUG', 'JETENGINE_RELEASE', 'NDEBUG',
        'JETENGINE_ENABLE_THREAD_VALIDATION=1', 'JETENGINE_ENABLE_THREAD_VALIDATION=0',
        'JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS=0', 'JETENGINE_ENABLE_AUTOMATION=0',
        'JOB_POOLS\s+jetengine_compile=4\s+jetengine_link=1',
        'CMAKE_JOB_POOL_COMPILE\s+jetengine_compile',
        'CMAKE_JOB_POOL_LINK\s+jetengine_link')) {
        if ($cmakeText -notmatch $required) {
            throw "Generated CMake graph is missing required contract text: $required"
        }
    }
    if ($cmakeText -notmatch '(?s)if\(CMAKE_BUILD_TYPE STREQUAL "Debug"\).*?elseif\(CMAKE_BUILD_TYPE STREQUAL "Release" OR CMAKE_BUILD_TYPE STREQUAL "RelWithDebInfo"\).*?else\(\).*?FATAL_ERROR.*?endif\(\)') {
        throw 'Generated CMake must map Gradle Debug/Release (including AGP RelWithDebInfo) to configuration-specific definitions.'
    }
    $diagnosticBlockMatch = [regex]::Match($cmakeText,
        '(?s)# Debug-only Android Vulkan present diagnostics begin(?<body>.*?)# Debug-only Android Vulkan present diagnostics end')
    if (-not $diagnosticBlockMatch.Success -or
        $diagnosticBlockMatch.Groups['body'].Value -notmatch 'if\(CMAKE_BUILD_TYPE STREQUAL "Debug"\)' -or
        $diagnosticBlockMatch.Groups['body'].Value -notmatch 'AndroidVulkanPresentDiagnostics\.cpp' -or
        $diagnosticBlockMatch.Groups['body'].Value -notmatch '--wrap=SwappyVk_queuePresent' -or
        $diagnosticBlockMatch.Groups['body'].Value -notmatch '--wrap=SwappyVk_setQueueFamilyIndex') {
        throw 'Generated CMake must isolate present diagnostics source and Swappy wrappers in an explicit Debug-only block.'
    }
    $outsideDiagnosticBlock = $cmakeText.Remove(
        $diagnosticBlockMatch.Index, $diagnosticBlockMatch.Length)
    if ($outsideDiagnosticBlock -match 'AndroidVulkanPresentDiagnostics\.cpp|--wrap=SwappyVk_(?:queuePresent|setQueueFamilyIndex)') {
        throw 'Present diagnostics source/wrappers escaped the generated Debug-only block.'
    }
    if (([regex]::Matches($cmakeText, 'JetEngineApp\.cpp')).Count -ne 1 -or
        ([regex]::Matches($cmakeText, 'android_native_app_glue\.c')).Count -ne 1 -or
        $cmakeText -match '(?i)FoundationGuidCompatibility\.cpp|ReloadServer|Examples_3[\\/]Unit_Tests[\\/]src|[\\/]Art[\\/]|QUEST_VR|UseQuest|vrapi|openxr') {
        throw 'Generated CMake graph has duplicate entry sources or includes forbidden platform/example content.'
    }

    $overrideHeader = Join-Path $repoRoot `
        'Intermediate\Android\Generated\AndroidFoundationConfig.h'
    if (-not (Test-Path -LiteralPath $overrideHeader -PathType Leaf)) {
        throw 'Generated Android Foundation config override is missing.'
    }
    $overrideText = Get-Content -Raw -LiteralPath $overrideHeader
    if ($overrideText -notmatch '#include\s+"Common_3/Application/Config\.h"' -or
        $overrideText -notmatch '#undef\s+ENABLE_FORGE_RELOAD_SHADER') {
        throw 'Generated Android Foundation config must include Config.h and disable shader reload.'
    }

    $generatedGradle = Join-Path $repoRoot 'Intermediate\Android\Packaging\app\build.gradle'
    if (-not (Test-Path -LiteralPath $generatedGradle -PathType Leaf)) {
        throw 'Generated Android Gradle module is missing.'
    }
    $gradleText = Get-Content -Raw -LiteralPath $generatedGradle
    foreach ($required in @(
        'externalNativeBuild\s*\{', 'cmake\s*\{', 'version\s+[''"]3\.22\.1[''"]',
        'buildStagingDirectory\s+file\(jetEngineNativeBuild\)',
        'ndkVersion\s+[''"]21\.4\.7075529[''"]', 'targets\s+[''"]ForgeGame[''"]',
        'abiFilters\s+[''"]arm64-v8a[''"]', 'applicationId\s+[''"]com\.jetengine\.sandbox[''"]',
        'debug\s*\{', 'applicationIdSuffix\s+[''"]\.debug[''"]', 'release\s*\{',
        'debuggable\s+false', 'jniDebuggable\s+false')) {
        if ($gradleText -notmatch $required) {
            throw "Generated Gradle externalNativeBuild contract is missing: $required"
        }
    }
    if ($gradleText -match '(?im)^\s*(?:profile|automation)\s*\{' -or
        $gradleText -match '(?i)x86|armeabi-v7a|ReloadServer|bundleRelease|\.aab') {
        throw 'Generated Gradle module includes an unsupported build type, ABI, bundle, or ReloadServer.'
    }
}

function Assert-GeneratedWindowsMathBuildGraph {
    $generator = Join-Path $repoRoot 'Scripts\Build\Windows\GenerateJetEngineSolution.ps1'
    & $generator -SkipPrerequisites
    if ($LASTEXITCODE -ne 0) { throw 'Windows generation failed while validating the math build graph.' }

    $foundationRoot = [IO.Path]::GetFullPath((Join-Path $repoRoot 'Engine\Foundation\TheForge'))
    $mathSource = [IO.Path]::GetFullPath((Join-Path $repoRoot `
        'Engine\Source\Runtime\Core\Tests\MathPublicContractCompile.cpp'))
    $conventionSource = [IO.Path]::GetFullPath((Join-Path $repoRoot `
        'Engine\Source\Runtime\Core\Tests\CoreMathConventionTests.cpp'))
    foreach ($projectName in @('JetEngineCore', 'JetEngineTests', 'SandboxPublicContractCompile')) {
        $projectPath = Join-Path $repoRoot "Build\Windows\$projectName.vcxproj"
        if (-not (Test-Path -LiteralPath $projectPath -PathType Leaf)) {
            throw "Generated Windows math consumer project is missing: $projectName"
        }
        $projectText = Get-Content -Raw -LiteralPath $projectPath
        if ($projectText.Contains($foundationRoot)) {
            throw "Generated Windows project must not include Engine/Foundation/TheForge for pure C++ Core math (ADR-0030): $projectName"
        }
        if ($projectName -ne 'JetEngineCore' -and -not $projectText.Contains($mathSource)) {
            throw "Generated Windows project lacks MathPublicContractCompile.cpp: $projectName"
        }
    }
    foreach ($projectPath in Get-ChildItem -LiteralPath (Join-Path $repoRoot 'Build\Windows') `
        -Filter '*.vcxproj' -File) {
        if ($projectPath.BaseName -in @('JetEngineTests', 'SandboxPublicContractCompile')) { continue }
        if ((Get-Content -Raw -LiteralPath $projectPath.FullName).Contains($mathSource)) {
            throw "MathPublicContractCompile.cpp entered an unauthorized Windows project: $($projectPath.BaseName)"
        }
    }
    $windowsTests = Get-Content -Raw -LiteralPath `
        (Join-Path $repoRoot 'Build\Windows\JetEngineTests.vcxproj')
    if (-not $windowsTests.Contains($conventionSource)) {
        throw 'Generated JetEngineTests project lacks CoreMathConventionTests.cpp.'
    }
    foreach ($projectPath in Get-ChildItem -LiteralPath (Join-Path $repoRoot 'Build\Windows') `
        -Filter '*.vcxproj' -File | Where-Object { $_.BaseName -ne 'JetEngineTests' }) {
        if ((Get-Content -Raw -LiteralPath $projectPath.FullName).Contains($conventionSource)) {
            throw "CoreMathConventionTests.cpp entered an unauthorized Windows project: $($projectPath.BaseName)"
        }
    }
}

function Get-AndroidMaterialFingerprint {
    $textPatterns = @(
        'Build\Android\CMakeLists.txt',
        'Build\Android\generated\*.cmake',
        'Intermediate\Android\Generated\AndroidFoundationConfig.h',
        'Intermediate\Android\Packaging\*.gradle',
        'Intermediate\Android\Packaging\gradle.properties',
        'Intermediate\Android\Packaging\settings.gradle',
        'Intermediate\Android\Packaging\app\*.gradle',
        'Intermediate\Android\Packaging\app\src\main\AndroidManifest.xml',
        'Intermediate\Android\Packaging\app\src\main\java\ForgeBaseActivity.java',
        'Intermediate\Android\Staging\assets\PathStatement.txt'
    )
    $textFiles = foreach ($pattern in $textPatterns) {
        Get-ChildItem -Path (Join-Path $repoRoot $pattern) -File -ErrorAction SilentlyContinue
    }
    $textRecords = foreach ($file in @($textFiles | Sort-Object FullName -Unique)) {
        $relative = $file.FullName.Substring($repoRoot.Length + 1).Replace('\', '/')
        $normalized = ([IO.File]::ReadAllText($file.FullName)).Replace("`r`n", "`n").Replace("`r", "`n")
        $normalized = [regex]::Replace($normalized, [regex]::Escape($repoRoot),
            '<REPOSITORY_ROOT>', [Text.RegularExpressions.RegexOptions]::IgnoreCase)
        $forwardRoot = $repoRoot.Replace('\', '/')
        $normalized = [regex]::Replace($normalized, [regex]::Escape($forwardRoot),
            '<REPOSITORY_ROOT>', [Text.RegularExpressions.RegexOptions]::IgnoreCase)
        "text`t$relative`t$(Get-Sha256Text $normalized)"
    }

    $listRoots = @(
        'Intermediate\Android\Generated',
        'Intermediate\Android\Packaging',
        'Intermediate\Android\Staging',
        'Intermediate\Android\CompiledShaders'
    )
    $listRecords = foreach ($root in $listRoots) {
        $absoluteRoot = Join-Path $repoRoot $root
        if (-not (Test-Path -LiteralPath $absoluteRoot -PathType Container)) { continue }
        foreach ($file in Get-ChildItem -LiteralPath $absoluteRoot -File -Recurse) {
            $relative = $file.FullName.Substring($repoRoot.Length + 1).Replace('\', '/')
            if (-not (Test-ExcludedMaterial $relative)) { "path`t$relative" }
        }
    }
    $material = @($textRecords) + @($listRecords | Sort-Object -Unique)
    if ($material.Count -eq 0) { throw 'Android generation produced no fingerprint material.' }
    return Get-Sha256Text ($material -join "`n")
}

function Add-AndroidFingerprintFixture {
    $inputRoot = Join-Path $repoRoot 'Build\Android\FingerprintInputs'
    $shaderRoot = Join-Path $inputRoot 'CompiledShaders'
    New-Item -ItemType Directory -Force -Path $inputRoot,(
        Join-Path $shaderRoot 'VULKAN'),(Join-Path $shaderRoot 'Sources') | Out-Null
    $nativeLibrary = Join-Path $inputRoot 'libForgeGame.so'
    [IO.File]::WriteAllBytes($nativeLibrary, [byte[]](0x7f,0x45,0x4c,0x46))
    [IO.File]::WriteAllBytes((Join-Path $shaderRoot 'VULKAN\UnlitColor.vert.spv'),
                             [byte[]](0x03,0x02,0x23,0x07))
    [IO.File]::WriteAllBytes((Join-Path $shaderRoot 'VULKAN\UnlitColor.frag.spv'),
                             [byte[]](0x03,0x02,0x23,0x07,0x01))
    [IO.File]::WriteAllText((Join-Path $shaderRoot 'Sources\UnlitColor.vert'),
                            'generated shader source excluded from staging',
                            [Text.UTF8Encoding]::new($false))
    & (Join-Path $repoRoot 'Scripts\Build\Android\StageAndroidRuntime.ps1') `
        -RepositoryRoot $repoRoot -NativeLibraryPath $nativeLibrary `
        -ShaderOutputRoot $shaderRoot

    $stagingRoot = Join-Path $repoRoot 'Intermediate\Android\Staging'
    $pathStatement = Get-Content -Raw -LiteralPath `
        (Join-Path $stagingRoot 'assets\PathStatement.txt')
    if ($pathStatement -notmatch '(?m)^bundled RD_SHADER_BINARIES = CompiledShaders/$' -or
        $pathStatement -notmatch '(?m)^RD_PIPELINE_CACHE = PipelineCaches/$' -or
        $pathStatement -notmatch '(?m)^bundled RD_OTHER_FILES = $') {
        throw 'Android PathStatement does not separate bundled reads from the writable cache.'
    }
    foreach ($required in @(
        'assets\gpu.data',
        'assets\CompiledShaders\VULKAN\UnlitColor.vert.spv',
        'assets\CompiledShaders\VULKAN\UnlitColor.frag.spv',
        'jniLibs\arm64-v8a\libForgeGame.so'
    )) {
        if (-not (Test-Path -LiteralPath (Join-Path $stagingRoot $required) -PathType Leaf)) {
            throw "Android staging fixture is missing allow-listed material: $required"
        }
    }
    if (Test-Path -LiteralPath `
        (Join-Path $stagingRoot 'assets\CompiledShaders\Sources') -PathType Container) {
        throw 'Generated shader sources escaped into Android staging.'
    }
}

$foundationRoot = Join-Path $repoRoot 'Engine\Foundation\TheForge'
$foundationStatus = @(git -C $foundationRoot status --short)
if ($foundationStatus.Count) {
    throw "Foundation submodule is dirty before Android generation: $($foundationStatus -join ', ')"
}

Assert-GeneratedWindowsMathBuildGraph

$authoredBefore = Get-AuthoredSnapshot
$staleBuild = Join-Path $repoRoot 'Build\Android\stale.generated.sentinel'
$stalePackaging = Join-Path $repoRoot 'Intermediate\Android\Packaging\stale.generated.sentinel'
New-Item -ItemType Directory -Force -Path (Split-Path -Parent $staleBuild) | Out-Null
New-Item -ItemType Directory -Force -Path (Split-Path -Parent $stalePackaging) | Out-Null
[IO.File]::WriteAllText($staleBuild, 'stale', [Text.UTF8Encoding]::new($false))
[IO.File]::WriteAllText($stalePackaging, 'stale', [Text.UTF8Encoding]::new($false))

$generator = Join-Path $repoRoot 'Scripts\Build\Android\GenerateJetEngineAndroidProject.ps1'
& $generator -RepositoryRoot $repoRoot -SkipPrerequisites
if ($LASTEXITCODE -ne 0) { throw 'First Android generation failed.' }
Assert-GeneratedAndroidBuildGraph
if ((Test-Path -LiteralPath $staleBuild) -or (Test-Path -LiteralPath $stalePackaging)) {
    throw 'Android generation did not remove seeded stale sentinels.'
}
Add-AndroidFingerprintFixture
$firstFingerprint = Get-AndroidMaterialFingerprint

& $generator -RepositoryRoot $repoRoot -SkipPrerequisites
if ($LASTEXITCODE -ne 0) { throw 'Second Android generation failed.' }
Assert-GeneratedAndroidBuildGraph
Add-AndroidFingerprintFixture
$secondFingerprint = Get-AndroidMaterialFingerprint
if ($firstFingerprint -ne $secondFingerprint) {
    throw "Android generation is not deterministic: first=$firstFingerprint second=$secondFingerprint"
}

$invalidConfigurationProbe = Join-Path $repoRoot `
    'Build\Android\invalid-configuration-must-not-mutate.sentinel'
[IO.File]::WriteAllText($invalidConfigurationProbe, 'preserve',
    [Text.UTF8Encoding]::new($false))
$previousErrorPreference = $ErrorActionPreference
$ErrorActionPreference = 'Continue'
try {
    $invalidBuildOutput = @(& powershell.exe -NoProfile -ExecutionPolicy Bypass `
        -File (Join-Path $repoRoot 'Scripts\Build\Android\BuildJetEngineAndroid.ps1') `
        -RepositoryRoot $repoRoot -Configuration Automation -SkipPrerequisites 2>&1 |
        ForEach-Object { $_.ToString() })
    $invalidBuildExitCode = $LASTEXITCODE
} finally {
    $ErrorActionPreference = $previousErrorPreference
}
if ($invalidBuildExitCode -eq 0 -or
    -not (Test-Path -LiteralPath $invalidConfigurationProbe -PathType Leaf)) {
    throw 'Unsupported Android configuration was not rejected before generated-output mutation.'
}
if (($invalidBuildOutput -join "`n") -notmatch '(?i)Configuration.*Automation|ValidateSet') {
    throw 'Unsupported Android configuration did not provide an actionable configuration error.'
}
Remove-Item -LiteralPath $invalidConfigurationProbe -Force

$authoredAfter = Get-AuthoredSnapshot
if ($authoredBefore -ne $authoredAfter) {
    throw "Android generation mutated authored files: before=$authoredBefore after=$authoredAfter"
}
$foundationStatus = @(git -C $foundationRoot status --short)
if ($foundationStatus.Count) {
    throw "Android generation mutated the foundation submodule: $($foundationStatus -join ', ')"
}

Write-Host "Generated-output tracking and deterministic Android generation validation passed ($firstFingerprint)."

# Profiles share authored content/toolchains, while all generated compositions,
# native caches, package roots and stable artifacts are independently selected.
foreach($platform in @('Windows','Android')){
    foreach($project in @('Sandbox','ContentValidation')){
        $graphs=@{}
        foreach($profile in @('Legacy','PlayObjects','LevelStreaming')){
            $graph=& (Join-Path $repoRoot 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -Platform $platform -Project $project -CompositionProfile $profile
            $graphs[$profile]=$graph
            $selectionRoot=if($platform -eq 'Windows'){$graph.Paths.WindowsCompositionRoot}else{"$($graph.Paths.AndroidIntermediateRoot)/ProjectSelection"}
            $selection=Join-Path $repoRoot "$selectionRoot/$project"
            $hashes=@(1..2|ForEach-Object {
                [void](& (Join-Path $repoRoot 'Scripts/Build/GenerateProjectComposition.ps1') -Platform $platform -Project $project -CompositionProfile $profile -OutputDirectory $selection)
                (Get-FileHash (Join-Path $selection 'JetEngineProjectSelection.h')).Hash
            })
            if($hashes[0] -cne $hashes[1]){throw "Non-deterministic $platform/$project/$profile composition."}
            $selectedText=Get-Content -Raw (Join-Path $selection 'JetEngineProjectSelection.h')
            $descriptor=Import-PowerShellDataFile (Join-Path $repoRoot "Projects/$project/Project.psd1")
            $expected=if($profile -eq 'LevelStreaming'){'return &'+$descriptor.LevelStreamingApplicationFactory+';'}elseif($profile -eq 'PlayObjects'){'return &'+$descriptor.ApplicationFactory+';'}else{'return '+$descriptor.Factory+'();'}
            if(!$selectedText.Contains($expected) -or !$selectedText.Contains('return "'+$profile+'";')){throw 'Wrong selected source factory/profile.'}
        }
        foreach($key in $graphs.Legacy.Paths.Keys){if(@($graphs.Values|ForEach-Object {$_.Paths[$key]}|Select-Object -Unique).Count -ne 3){throw "Profile path collision: $key"}}
        if($platform -eq 'Android'){
            if(@($graphs.Values|ForEach-Object {$_.Identity.ApplicationId}|Select-Object -Unique).Count -ne 3){throw 'Profile package ID collision.'}
            foreach($suite in $graphs.Legacy.NativeSuites){
                $key=($graphs.Legacy.Projects|Where-Object Name -eq $suite).StableOutputKey
                foreach($configuration in @('Debug','Release')){
                    if(@($graphs.Values|ForEach-Object {$_.Outputs[$key][$configuration]}|Select-Object -Unique).Count -ne 3){throw "StableOutputKey profile collision: $key"}
                }
            }
        }
        Write-Host "[PASS] composition profiles: $platform/$project deterministic, isolated and explicit"
    }
}
$unknownRejected=$false
try{& (Join-Path $repoRoot 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -Platform Windows -CompositionProfile Unknown|Out-Null}catch{$unknownRejected=$true}
if(!$unknownRejected){throw 'Unknown composition profile was accepted.'}
