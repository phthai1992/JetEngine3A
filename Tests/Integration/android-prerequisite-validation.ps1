[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$repoRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$verifier = Join-Path $repoRoot 'Scripts\Build\Android\VerifyAndroidPrerequisites.ps1'
$filamentPin = Import-PowerShellDataFile (Join-Path $repoRoot 'Engine\Foundation\Revisions\filament.psd1')
$expectedNdk = [string]$filamentPin.ExpectedNdkRevision
$expectedCMake = [string]$filamentPin.MinCMakeVersion
$tempRoot = Join-Path ([IO.Path]::GetTempPath()) ('je-and-' + [Guid]::NewGuid().ToString('N').Substring(0, 8))

function Write-File([string]$Path, [string]$Content = '') {
    $parent = Split-Path -Parent $Path
    if ($parent) { New-Item -ItemType Directory -Force -Path $parent | Out-Null }
    [IO.File]::WriteAllText($Path, $Content, [Text.UTF8Encoding]::new($false))
}

function New-Fixture([string]$Name) {
    $root = Join-Path $tempRoot $Name
    $java = Join-Path $root 'Toolchain\JDK 17'
    $sdk = Join-Path $root 'Toolchain\Android SDK'
    $ndk = Join-Path $sdk "ndk\$expectedNdk"
    $cmake = Join-Path $sdk "cmake\$expectedCMake"

    Write-File (Join-Path $root 'Scripts\Build\Android\JetEngineAndroidBuild.psd1') `
        (Get-Content -Raw -LiteralPath (Join-Path $repoRoot 'Scripts\Build\Android\JetEngineAndroidBuild.psd1'))
    Write-File (Join-Path $root 'Scripts\Build\JetEngineModules.psd1') `
        ([IO.File]::ReadAllText((Join-Path $repoRoot 'Scripts\Build\JetEngineModules.psd1')))
    Write-File (Join-Path $root 'Engine\Foundation\Revisions\filament.psd1') `
        ([IO.File]::ReadAllText((Join-Path $repoRoot 'Engine\Foundation\Revisions\filament.psd1')))
    foreach ($project in @('Sandbox', 'ContentValidation')) {
        Write-File (Join-Path $root "Projects\$project\Project.psd1") `
            ([IO.File]::ReadAllText((Join-Path $repoRoot "Projects\$project\Project.psd1")))
    }

    foreach ($relative in @(
        'Scripts\Build\Android\Packaging\build.gradle',
        'Scripts\Build\Android\Packaging\settings.gradle',
        'Scripts\Build\Android\Packaging\gradlew.bat',
        'Scripts\Build\Android\Packaging\gradle\wrapper\gradle-wrapper.jar',
        'Scripts\Build\Android\Packaging\gradle\wrapper\gradle-wrapper.properties',
        'Scripts\Build\Android\Packaging\app\build.gradle',
        'Scripts\Build\Android\Packaging\app\src\main\AndroidManifest.xml'
    )) {
        Write-File (Join-Path $root $relative) 'fixture'
    }

    Write-File (Join-Path $root 'DerivedData\Foundation\Filament\android-arm64-v8a-debug-fixture\cache-receipt.json') '{}'
    Write-File (Join-Path $root 'DerivedData\Foundation\Filament\android-arm64-v8a-release-fixture\cache-receipt.json') '{}'
    Write-File (Join-Path $root 'Engine\Content\Materials\UnlitColor.mat') 'material {}'
    Write-File (Join-Path $root 'Engine\Content\Materials\UnlitTextured.mat') 'material {}'

    Write-File (Join-Path $java 'release') 'JAVA_VERSION="17.0.10"'
    Write-File (Join-Path $java 'bin\java.exe') 'fixture'
    Write-File (Join-Path $sdk 'platforms\android-31\android.jar') 'fixture'
    Write-File (Join-Path $sdk 'build-tools\31.0.0\aapt.exe') 'fixture'
    Write-File (Join-Path $sdk 'platform-tools\adb.exe') 'fixture'
    Write-File (Join-Path $ndk 'source.properties') "Pkg.Desc = Android NDK`r`nPkg.Revision = $expectedNdk"
    Write-File (Join-Path $ndk 'toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe') 'fixture'
    Write-File (Join-Path $ndk 'toolchains\llvm\prebuilt\windows-x86_64\sysroot\usr\lib\aarch64-linux-android\libc++_shared.so') 'fixture'
    Write-File (Join-Path $ndk 'sources\android\native_app_glue\android_native_app_glue.c') 'fixture'
    Write-File (Join-Path $cmake 'source.properties') "Pkg.Revision = $expectedCMake"
    Write-File (Join-Path $cmake 'bin\cmake.exe') 'fixture'
    Write-File (Join-Path $cmake 'bin\ninja.exe') 'fixture'

    return @{
        RepositoryRoot = $root
        JavaHome = $java
        AndroidSdkRoot = $sdk
        NdkRoot = $ndk
        CMakeRoot = $cmake
        AdbPath = (Join-Path $sdk 'platform-tools\adb.exe')
    }
}

function Invoke-Verifier([hashtable]$Fixture) {
    $arguments = @(
        '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', $verifier,
        '-RepositoryRoot', $Fixture.RepositoryRoot,
        '-JavaHome', $Fixture.JavaHome,
        '-AndroidSdkRoot', $Fixture.AndroidSdkRoot,
        '-NdkRoot', $Fixture.NdkRoot,
        '-CMakeRoot', $Fixture.CMakeRoot,
        '-AdbPath', $Fixture.AdbPath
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

    Invoke-NegativeCase 'missing packaging scaffold' 'Prerequisite.Foundation' {
        param($fixture) Remove-Item -LiteralPath (Join-Path $fixture.RepositoryRoot 'Scripts\Build\Android\Packaging\app\src\main\AndroidManifest.xml') -Force
    }
    Invoke-NegativeCase 'missing filament android cache' 'Prerequisite.Foundation' {
        param($fixture) Remove-Item -LiteralPath (Join-Path $fixture.RepositoryRoot 'DerivedData\Foundation\Filament\android-arm64-v8a-release-fixture') -Recurse -Force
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
        param($fixture) Write-File (Join-Path $fixture.NdkRoot 'source.properties') 'Pkg.Revision = 21.4.7075529'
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
    Invoke-NegativeCase 'missing material source' 'Prerequisite.Materials' {
        param($fixture) Remove-Item -LiteralPath (Join-Path $fixture.RepositoryRoot 'Engine\Content\Materials\UnlitColor.mat') -Force
    }
    Invoke-NegativeCase 'missing Release target configuration' 'Prerequisite.Repository' {
        param($fixture)
        $manifestPath = Join-Path $fixture.RepositoryRoot 'Scripts\Build\Android\JetEngineAndroidBuild.psd1'
        $manifestText = Get-Content -Raw -LiteralPath $manifestPath
        $manifestText = [regex]::Replace($manifestText, "(?s)('Configurations'\s*=\s*@\(\s*'Debug'\s*)'Release'", '$1')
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
