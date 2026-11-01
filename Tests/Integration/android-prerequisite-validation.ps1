[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$repoRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$verifier = Join-Path $repoRoot 'Scripts\Build\Android\VerifyAndroidPrerequisites.ps1'
$expectedCommit = (Import-PowerShellDataFile (Join-Path $repoRoot 'Scripts/Build/Android/JetEngineAndroidBuild.psd1')).Foundation.Commit
$tempRoot = Join-Path ([IO.Path]::GetTempPath()) ('JetEngine Android kiểm thử ' + [Guid]::NewGuid())

function Write-File([string]$Path, [string]$Content = '') {
    $parent = Split-Path -Parent $Path
    if ($parent) { New-Item -ItemType Directory -Force -Path $parent | Out-Null }
    [IO.File]::WriteAllText($Path, $Content, [Text.UTF8Encoding]::new($false))
}

function New-Fixture([string]$Name) {
    $root = Join-Path $tempRoot $Name
    $foundation = Join-Path $root 'Engine\Foundation\TheForge'
    $java = Join-Path $root 'Toolchain\JDK 17'
    $sdk = Join-Path $root 'Toolchain\Android SDK'
    $ndk = Join-Path $sdk 'ndk\21.4.7075529'
    $cmake = Join-Path $sdk 'cmake\3.22.1'

    Write-File (Join-Path $root 'Scripts\Build\Android\JetEngineAndroidBuild.psd1') `
        (Get-Content -Raw -LiteralPath (Join-Path $repoRoot 'Scripts\Build\Android\JetEngineAndroidBuild.psd1'))
    Write-File (Join-Path $root 'Scripts/Build/JetEngineModules.psd1') `
        ([IO.File]::ReadAllText((Join-Path $repoRoot 'Scripts/Build/JetEngineModules.psd1')))
    foreach($project in @('Sandbox','ContentValidation')){Write-File (Join-Path $root "Projects/$project/Project.psd1") ([IO.File]::ReadAllText((Join-Path $repoRoot "Projects/$project/Project.psd1")))}
    Write-File (Join-Path $root 'Engine\Source\Programs\Launcher\Private\FoundationHost\JetEngineApp.cpp') `
        'DEFINE_APPLICATION_MAIN(JetEngineApp)'
    foreach ($shader in @('UnlitColor.vert.fsl','UnlitColor.frag.fsl','UnlitTextured.vert.fsl','UnlitTextured.frag.fsl','Unlit.srt.h','shaders.list')) {
        Write-File (Join-Path $root "Engine\Content\Shaders\Unlit\$shader") 'fixture'
    }

    foreach ($relative in @(
        'Examples_3\Unit_Tests\Android_VS2019\Libraries\OS\OS.vcxproj',
        'Examples_3\Unit_Tests\Android_VS2019\Libraries\Renderer\Renderer.vcxproj',
        'Common_3\Resources\AnimationSystem\ThirdParty\OpenSource\ozz-animation\AndroidVisualStudio2019\src\base\ozz_base\ozz_base.vcxproj',
        'Common_3\Resources\AnimationSystem\ThirdParty\OpenSource\ozz-animation\AndroidVisualStudio2019\src\animation\runtime\ozz_animation\ozz_animation.vcxproj',
        'Examples_3\Build_Props\VS\Android.arm64.v8a.props',
        'Common_3\Tools\ForgeShadingLanguage\VS\fsl_vs_call_helper.py',
        'Common_3\Tools\ForgeShadingLanguage\fsl.py',
        'Tools\python-3.6.0-embed-amd64\python.exe',
        'Common_3\OS\Android\Packaging\build.gradle',
        'Common_3\OS\Android\Packaging\settings.gradle',
        'Common_3\OS\Android\Packaging\gradlew.bat',
        'Common_3\OS\Android\Packaging\gradle\wrapper\gradle-wrapper.jar',
        'Common_3\OS\Android\Packaging\gradle\wrapper\gradle-wrapper.properties',
        'Common_3\OS\Android\Packaging\app\src\main\java\ForgeBaseActivity.java',
        'Common_3\OS\Android\android_native_app_glue.c',
        'Common_3\OS\Android\android_gpu.data'
    )) { Write-File (Join-Path $foundation $relative) 'fixture' }
    Write-File (Join-Path $foundation 'Common_3\OS\Android\Packaging\build.gradle') `
        "classpath 'com.android.tools.build:gradle:7.3.0'"
    Write-File (Join-Path $foundation `
        'Common_3\OS\Android\Packaging\gradle\wrapper\gradle-wrapper.properties') `
        'distributionUrl=https\://services.gradle.org/distributions/gradle-7.4-all.zip'

    Write-File (Join-Path $java 'release') 'JAVA_VERSION="17.0.10"'
    Write-File (Join-Path $java 'bin\java.exe') 'fixture'
    Write-File (Join-Path $sdk 'platforms\android-31\android.jar') 'fixture'
    Write-File (Join-Path $sdk 'build-tools\31.0.0\aapt.exe') 'fixture'
    Write-File (Join-Path $sdk 'platform-tools\adb.exe') 'fixture'
    Write-File (Join-Path $ndk 'source.properties') "Pkg.Desc = Android NDK`r`nPkg.Revision = 21.4.7075529"
    Write-File (Join-Path $ndk 'toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe') 'fixture'
    Write-File (Join-Path $ndk 'sources\cxx-stl\llvm-libc++\libs\arm64-v8a\libc++_shared.so') 'fixture'
    Write-File (Join-Path $cmake 'source.properties') 'Pkg.Revision = 3.22.1'
    Write-File (Join-Path $cmake 'bin\cmake.exe') 'fixture'
    Write-File (Join-Path $cmake 'bin\ninja.exe') 'fixture'

    return @{
        RepositoryRoot = $root
        FoundationRoot = $foundation
        JavaHome = $java
        AndroidSdkRoot = $sdk
        NdkRoot = $ndk
        CMakeRoot = $cmake
        AdbPath = (Join-Path $sdk 'platform-tools\adb.exe')
        FoundationObservedCommit = $expectedCommit
    }
}

function Invoke-Verifier([hashtable]$Fixture) {
    $arguments = @(
        '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', $verifier,
        '-RepositoryRoot', $Fixture.RepositoryRoot,
        '-FoundationRoot', $Fixture.FoundationRoot,
        '-JavaHome', $Fixture.JavaHome,
        '-AndroidSdkRoot', $Fixture.AndroidSdkRoot,
        '-NdkRoot', $Fixture.NdkRoot,
        '-CMakeRoot', $Fixture.CMakeRoot,
        '-AdbPath', $Fixture.AdbPath,
        '-FoundationObservedCommit', $Fixture.FoundationObservedCommit
    )
    $previousPreference = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
        $output = @(& powershell.exe @arguments 2>&1 | ForEach-Object { $_.ToString() })
        $exitCode = $LASTEXITCODE
    } finally { $ErrorActionPreference = $previousPreference }
    return @{ ExitCode = $exitCode; Output = ($output -join "`n") }
}

function Invoke-NegativeCase([string]$Name, [string]$ExpectedStage, [scriptblock]$Mutate) {
    $fixture = New-Fixture $Name
    & $Mutate $fixture
    $result = Invoke-Verifier $fixture
    if ($result.ExitCode -eq 0) { throw "$Name unexpectedly passed." }
    if ($result.Output -notmatch [regex]::Escape($ExpectedStage)) {
        throw "$Name did not report $ExpectedStage. Output:`n$($result.Output)"
    }
    if ($result.Output -notmatch '(?i)expected' -or $result.Output -notmatch '(?i)remediation') {
        throw "$Name did not provide expected-state and remediation details."
    }
    Write-Host "[PASS] $Name -> $ExpectedStage"
}

try {
    if (-not (Test-Path -LiteralPath $verifier)) {
        throw "Prerequisite verifier has not been implemented: $verifier"
    }

    Invoke-NegativeCase 'missing foundation' 'Prerequisite.Foundation' {
        param($fixture) Remove-Item -LiteralPath $fixture.FoundationRoot -Recurse -Force
    }
    Invoke-NegativeCase 'wrong foundation commit' 'Prerequisite.FoundationCommit' {
        param($fixture) $fixture.FoundationObservedCommit = '0000000000000000000000000000000000000000'
    }
    Invoke-NegativeCase 'wrong JDK' 'Prerequisite.Java' {
        param($fixture) Write-File (Join-Path $fixture.JavaHome 'release') 'JAVA_VERSION="11.0.20"'
    }
    Invoke-NegativeCase 'missing SDK 31' 'Prerequisite.AndroidSdk' {
        param($fixture) Remove-Item -LiteralPath (Join-Path $fixture.AndroidSdkRoot 'platforms\android-31') -Recurse -Force
    }
    Invoke-NegativeCase 'missing adb' 'Prerequisite.AndroidSdk' {
        param($fixture) Remove-Item -LiteralPath $fixture.AdbPath -Force
    }
    Invoke-NegativeCase 'missing SDK build tools' 'Prerequisite.AndroidSdk' {
        param($fixture) Remove-Item -LiteralPath (Join-Path $fixture.AndroidSdkRoot 'build-tools') -Recurse -Force
    }
    Invoke-NegativeCase 'missing aapt' 'Prerequisite.AndroidSdk' {
        param($fixture) Remove-Item -LiteralPath (Join-Path $fixture.AndroidSdkRoot 'build-tools\31.0.0\aapt.exe') -Force
    }
    Invoke-NegativeCase 'wrong NDK' 'Prerequisite.Ndk' {
        param($fixture) Write-File (Join-Path $fixture.NdkRoot 'source.properties') 'Pkg.Revision = 25.2.9519653'
    }
    Invoke-NegativeCase 'incomplete NDK' 'Prerequisite.Ndk' {
        param($fixture) Remove-Item -LiteralPath (Join-Path $fixture.NdkRoot 'toolchains') -Recurse -Force
    }
    Invoke-NegativeCase 'missing SDK CMake' 'Prerequisite.CMake' {
        param($fixture) Remove-Item -LiteralPath $fixture.CMakeRoot -Recurse -Force
    }
    Invoke-NegativeCase 'wrong SDK CMake' 'Prerequisite.CMake' {
        param($fixture) Write-File (Join-Path $fixture.CMakeRoot 'source.properties') 'Pkg.Revision = 3.18.1'
    }
    Invoke-NegativeCase 'missing Ninja' 'Prerequisite.Ninja' {
        param($fixture) Remove-Item -LiteralPath (Join-Path $fixture.CMakeRoot 'bin\ninja.exe') -Force
    }
    Invoke-NegativeCase 'missing FSL' 'Prerequisite.FSL' {
        param($fixture) Remove-Item -LiteralPath (Join-Path $fixture.FoundationRoot 'Common_3\Tools\ForgeShadingLanguage\fsl.py') -Force
    }
    Invoke-NegativeCase 'missing FSL runtime' 'Prerequisite.FSL' {
        param($fixture) Remove-Item -LiteralPath (Join-Path $fixture.FoundationRoot 'Tools\python-3.6.0-embed-amd64\python.exe') -Force
    }
    Invoke-NegativeCase 'wrong Gradle wrapper' 'Prerequisite.Foundation' {
        param($fixture) Write-File (Join-Path $fixture.FoundationRoot `
            'Common_3\OS\Android\Packaging\gradle\wrapper\gradle-wrapper.properties') `
            'distributionUrl=https\://services.gradle.org/distributions/gradle-8.0-all.zip'
    }
    Invoke-NegativeCase 'missing triangle shader' 'Prerequisite.FSL' {
        param($fixture) Remove-Item -LiteralPath (Join-Path $fixture.RepositoryRoot 'Engine\Content\Shaders\Unlit\UnlitColor.frag.fsl') -Force
    }
    Invoke-NegativeCase 'missing Release target configuration' 'Prerequisite.Repository' {
        param($fixture)
        $manifestPath = Join-Path $fixture.RepositoryRoot `
            'Scripts\Build\Android\JetEngineAndroidBuild.psd1'
        $manifestText = Get-Content -Raw -LiteralPath $manifestPath
        $manifestText = [regex]::Replace($manifestText,
            "(?s)('Configurations' = @\(\s*'Debug'\s*)'Release'", '$1')
        Write-File $manifestPath $manifestText
    }

    $positive = New-Fixture 'valid path có khoảng trắng và Unicode'
    if (Test-Path -LiteralPath (Join-Path $positive.RepositoryRoot 'Toolchain\Visual Studio 2019')) {
        throw 'Valid fixture must prove Android prerequisites without Visual Studio/AGDE.'
    }
    $result = Invoke-Verifier $positive
    if ($result.ExitCode -ne 0) { throw "Valid fixture failed:`n$($result.Output)" }
    if ($result.Output -notmatch 'Android prerequisites are ready') {
        throw "Valid fixture did not emit its success summary."
    }
    if ($result.Output -notmatch 'configurations=Debug,Release') {
        throw "Valid fixture did not prove the Debug/Release target matrix.`n$($result.Output)"
    }
    Write-Host '[PASS] valid fixture with spaces and non-ASCII characters'
} finally {
    if (Test-Path -LiteralPath $tempRoot) {
        Remove-Item -LiteralPath $tempRoot -Recurse -Force
    }
}

Write-Host 'Android prerequisite positive/negative validation passed.' -ForegroundColor Green
