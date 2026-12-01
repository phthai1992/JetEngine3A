[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [ValidateSet('Windows', 'Android')]
    [string]$Platform,

    [Parameter(Mandatory = $true)]
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration,

    [switch]$ForceRebuild,
    [string]$RepositoryRoot,
    [string]$CMakePath,
    [string]$NinjaPath,
    [string]$GitPath,
    [string]$PythonPath,
    [string]$AndroidSdkRoot,
    [string]$NdkRoot,
    [switch]$ResolveCacheKeyOnly
)

$ErrorActionPreference = 'Stop'

if (-not $RepositoryRoot) {
    $RepositoryRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
} else {
    $RepositoryRoot = [IO.Path]::GetFullPath($RepositoryRoot)
}

$manifestPath = Join-Path $RepositoryRoot 'Engine\Foundation\Revisions\filament.psd1'
if (-not (Test-Path -LiteralPath $manifestPath -PathType Leaf)) {
    throw "Missing Filament revision manifest: $manifestPath"
}
$manifest = Import-PowerShellDataFile -LiteralPath $manifestPath

function Get-Sha256HexString([string]$Text) {
    $sha = [Security.Cryptography.SHA256]::Create()
    try {
        $bytes = [Text.UTF8Encoding]::new($false).GetBytes($Text)
        return ([BitConverter]::ToString($sha.ComputeHash($bytes))).Replace('-', '').ToLowerInvariant()
    } finally {
        $sha.Dispose()
    }
}

function Get-FileSha256Hex([string]$Path) {
    return (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant()
}

function Compare-SemVer([string]$Actual, [string]$Minimum) {
    $a = [Version]$Actual
    $m = [Version]$Minimum
    return $a -ge $m
}

function Resolve-GitExecutable([string]$ExplicitPath) {
    if ($ExplicitPath) {
        if (-not (Test-Path -LiteralPath $ExplicitPath -PathType Leaf)) {
            throw "Explicit GitPath not found: $ExplicitPath"
        }
        return [IO.Path]::GetFullPath($ExplicitPath)
    }
    $cmd = Get-Command git.exe -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    foreach ($candidate in @(
        'C:\Program Files\Git\cmd\git.exe',
        'C:\Program Files\Git\bin\git.exe',
        'C:\Program Files (x86)\Git\cmd\git.exe'
    )) {
        if (Test-Path -LiteralPath $candidate -PathType Leaf) { return $candidate }
    }
    throw 'git.exe not found on PATH or standard Windows Git install locations.'
}

function Find-VisualStudioInstallation {
    $vswhereCandidates = @(
        (Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'),
        (Join-Path $env:ProgramFiles 'Microsoft Visual Studio\Installer\vswhere.exe')
    )
    $vswhere = $vswhereCandidates | Where-Object { $_ -and (Test-Path -LiteralPath $_ -PathType Leaf) } | Select-Object -First 1
    if ($vswhere) {
        $installPath = (& $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath | Select-Object -First 1)
        if ($installPath -and (Test-Path -LiteralPath $installPath -PathType Container)) {
            return $installPath.Trim()
        }
    }
    foreach ($root in @(
        (Join-Path $env:ProgramFiles 'Microsoft Visual Studio'),
        (Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio')
    )) {
        if (-not $root -or -not (Test-Path -LiteralPath $root -PathType Container)) { continue }
        $vcvars = Get-ChildItem -LiteralPath $root -Filter 'vcvars64.bat' -File -Recurse -Depth 5 -ErrorAction SilentlyContinue |
            Sort-Object FullName -Descending | Select-Object -First 1
        if ($vcvars) {
            return [IO.Path]::GetFullPath((Join-Path $vcvars.DirectoryName '..\..\..'))
        }
    }
    throw 'Visual Studio C++ x64 build tools (vcvars64.bat) not found. Install Visual Studio Desktop development with C++.'
}

function Get-MsvcToolsetVersion([string]$VsInstallPath) {
    $msvcRoot = Join-Path $VsInstallPath 'VC\Tools\MSVC'
    if (-not (Test-Path -LiteralPath $msvcRoot -PathType Container)) {
        throw "MSVC toolset directory not found under Visual Studio: $msvcRoot"
    }
    $latest = Get-ChildItem -LiteralPath $msvcRoot -Directory | Sort-Object Name -Descending | Select-Object -First 1
    if (-not $latest) {
        throw "No MSVC toolset versions found under: $msvcRoot"
    }
    return $latest.Name
}

function Import-VcVars64Environment([string]$VsInstallPath) {
    $vcvars = Join-Path $VsInstallPath 'VC\Auxiliary\Build\vcvars64.bat'
    if (-not (Test-Path -LiteralPath $vcvars -PathType Leaf)) {
        throw "vcvars64.bat not found at: $vcvars"
    }
    $output = & cmd.exe /d /s /c "`"$vcvars`" >nul && set"
    if ($LASTEXITCODE -ne 0) {
        throw "Failed to initialize MSVC x64 environment via $vcvars (exit code $LASTEXITCODE)."
    }
    foreach ($line in $output) {
        $eq = $line.IndexOf('=')
        if ($eq -gt 0) {
            $name = $line.Substring(0, $eq)
            $value = $line.Substring($eq + 1)
            [Environment]::SetEnvironmentVariable($name, $value, 'Process')
        }
    }
}

function Resolve-WindowsCMake([string]$ExplicitPath, [string]$VsInstallPath, [string]$MinVersion) {
    # ADR-0017: Windows resolution MUST NOT probe Android SDK/NDK/JDK.
    $candidates = [Collections.Generic.List[string]]::new()
    if ($ExplicitPath) { $candidates.Add($ExplicitPath) }
    $cmd = Get-Command cmake.exe -ErrorAction SilentlyContinue
    if ($cmd) { $candidates.Add($cmd.Source) }
    $candidates.Add('C:\Program Files\CMake\bin\cmake.exe')
    $candidates.Add('C:\Program Files (x86)\CMake\bin\cmake.exe')
    if ($VsInstallPath) {
        $candidates.Add((Join-Path $VsInstallPath 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'))
    }
    foreach ($candidate in ($candidates | Select-Object -Unique)) {
        if ($candidate -and (Test-Path -LiteralPath $candidate -PathType Leaf)) {
            $verLine = (& $candidate --version | Select-Object -First 1)
            if ($verLine -match 'cmake version (\d+\.\d+\.\d+)') {
                $ver = $Matches[1]
                if (Compare-SemVer $ver $MinVersion) {
                    return [pscustomobject]@{ Path = [IO.Path]::GetFullPath($candidate); Version = $ver }
                }
            }
        }
    }
    throw "CMake >= $MinVersion not found for Windows build (checked -CMakePath, PATH, Program Files, Visual Studio). Install CMake >= $MinVersion or pass -CMakePath."
}

function Test-ValidPython3([string]$Candidate) {
    if (-not $Candidate -or -not (Test-Path -LiteralPath $Candidate -PathType Leaf)) { return $false }
    if ($Candidate -match '\\WindowsApps\\python3?\.exe$') { return $false }
    $prev = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
        $ver = (& $Candidate --version 2>&1 | Out-String).Trim()
        return ($LASTEXITCODE -eq 0 -and $ver -match '^Python 3\.')
    } finally {
        $ErrorActionPreference = $prev
    }
}

function Resolve-WindowsPython3([string]$ExplicitPath) {
    # ADR-0017: Windows resolution MUST NOT probe Android SDK/NDK/JDK.
    $candidates = [Collections.Generic.List[string]]::new()
    if ($ExplicitPath) { $candidates.Add($ExplicitPath) }
    foreach ($name in @('python3.exe', 'python.exe')) {
        $cmd = Get-Command $name -ErrorAction SilentlyContinue
        if ($cmd) { $candidates.Add($cmd.Source) }
    }
    foreach ($root in @(
        (Join-Path $env:LOCALAPPDATA 'Programs\Python'),
        'C:\Program Files\Python313',
        'C:\Program Files\Python312',
        'C:\Program Files\Python311',
        'C:\Program Files\Python310'
    )) {
        if ($root -and (Test-Path -LiteralPath $root -PathType Container)) {
            Get-ChildItem -LiteralPath $root -Filter 'python.exe' -File -Recurse -Depth 2 -ErrorAction SilentlyContinue |
                ForEach-Object { $candidates.Add($_.FullName) }
        }
    }
    foreach ($candidate in ($candidates | Select-Object -Unique)) {
        if (Test-ValidPython3 $candidate) {
            return [IO.Path]::GetFullPath($candidate)
        }
    }
    throw 'Python 3 not found for Windows build (required by Filament third_party/spirv-tools). Install Python 3 or pass -PythonPath.'
}

function Resolve-AndroidPython3([string]$ExplicitPath, [string]$ResolvedNdkRoot) {
    $candidates = [Collections.Generic.List[string]]::new()
    if ($ExplicitPath) { $candidates.Add($ExplicitPath) }
    if ($ResolvedNdkRoot) {
        $candidates.Add((Join-Path $ResolvedNdkRoot 'toolchains\llvm\prebuilt\windows-x86_64\python3\python.exe'))
    }
    foreach ($name in @('python3.exe', 'python.exe')) {
        $cmd = Get-Command $name -ErrorAction SilentlyContinue
        if ($cmd) { $candidates.Add($cmd.Source) }
    }
    foreach ($candidate in ($candidates | Select-Object -Unique)) {
        if (Test-ValidPython3 $candidate) {
            return [IO.Path]::GetFullPath($candidate)
        }
    }
    throw 'Python 3 not found for Android build (checked -PythonPath, NDK python3, and PATH).'
}

function Resolve-WindowsNinja([string]$ExplicitPath, [string]$VsInstallPath) {
    # ADR-0017: Windows resolution MUST NOT probe Android SDK/NDK/JDK.
    $candidates = [Collections.Generic.List[string]]::new()
    if ($ExplicitPath) { $candidates.Add($ExplicitPath) }
    $cmd = Get-Command ninja.exe -ErrorAction SilentlyContinue
    if ($cmd) { $candidates.Add($cmd.Source) }
    if ($VsInstallPath) {
        $candidates.Add((Join-Path $VsInstallPath 'Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe'))
    }
    foreach ($candidate in ($candidates | Select-Object -Unique)) {
        if ($candidate -and (Test-Path -LiteralPath $candidate -PathType Leaf)) {
            return [IO.Path]::GetFullPath($candidate)
        }
    }
    throw 'ninja.exe not found for Windows build (checked -NinjaPath, PATH, Visual Studio). Install Ninja or pass -NinjaPath.'
}

function Resolve-AndroidToolchain([string]$ExplicitSdk, [string]$ExplicitNdk, [string]$ExpectedNdkRevision) {
    $sdkCandidates = @(
        $ExplicitSdk,
        $env:ANDROID_HOME,
        $env:ANDROID_SDK_ROOT,
        (Join-Path $env:LOCALAPPDATA 'Android\Sdk'),
        'D:\DevTools\Sdk',
        'C:\Android\Sdk'
    ) | Where-Object { $_ } | Select-Object -Unique

    $resolvedSdk = $null
    foreach ($candidate in $sdkCandidates) {
        if (Test-Path -LiteralPath $candidate -PathType Container) {
            if (Test-Path -LiteralPath (Join-Path $candidate "ndk\$ExpectedNdkRevision") -PathType Container) {
                $resolvedSdk = [IO.Path]::GetFullPath($candidate)
                break
            }
            if (-not $resolvedSdk -and (Test-Path -LiteralPath (Join-Path $candidate 'ndk') -PathType Container)) {
                $resolvedSdk = [IO.Path]::GetFullPath($candidate)
            }
        }
    }

    $resolvedNdk = $null
    if ($ExplicitNdk) {
        $resolvedNdk = [IO.Path]::GetFullPath($ExplicitNdk)
    } elseif ($resolvedSdk) {
        $resolvedNdk = Join-Path $resolvedSdk "ndk\$ExpectedNdkRevision"
    }

    if (-not $resolvedNdk -or -not (Test-Path -LiteralPath $resolvedNdk -PathType Container)) {
        $installed = @()
        if ($resolvedSdk -and (Test-Path -LiteralPath (Join-Path $resolvedSdk 'ndk') -PathType Container)) {
            $installed = @(Get-ChildItem -LiteralPath (Join-Path $resolvedSdk 'ndk') -Directory | Select-Object -ExpandProperty Name)
        }
        $installedText = if ($installed.Count) { $installed -join ', ' } else { '<none>' }
        throw "Android NDK $ExpectedNdkRevision not found (checked SDK=$resolvedSdk; installed NDKs: $installedText). Install NDK $ExpectedNdkRevision or pass -AndroidSdkRoot / -NdkRoot."
    }

    $propsPath = Join-Path $resolvedNdk 'source.properties'
    if (-not (Test-Path -LiteralPath $propsPath -PathType Leaf)) {
        throw "Android NDK source.properties missing at: $propsPath"
    }
    $propsText = Get-Content -Raw -LiteralPath $propsPath
    if ($propsText -notmatch ('Pkg\.Revision\s*=\s*' + [regex]::Escape($ExpectedNdkRevision))) {
        throw "Android NDK revision mismatch at $resolvedNdk. Expected $ExpectedNdkRevision; observed: $($propsText.Trim())"
    }

    $clang = Join-Path $resolvedNdk 'toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe'
    if (-not (Test-Path -LiteralPath $clang -PathType Leaf)) {
        throw "Android NDK clang++ missing at: $clang"
    }

    return [pscustomobject]@{
        SdkRoot = $resolvedSdk
        NdkRoot = $resolvedNdk
        NdkRevision = $ExpectedNdkRevision
    }
}

function Resolve-AndroidCMakeAndNinja([string]$ExplicitCMake, [string]$ExplicitNinja, [string]$SdkRoot, [string]$MinVersion) {
    $cmakeCandidates = [Collections.Generic.List[string]]::new()
    if ($ExplicitCMake) { $cmakeCandidates.Add($ExplicitCMake) }
    $cmd = Get-Command cmake.exe -ErrorAction SilentlyContinue
    if ($cmd) { $cmakeCandidates.Add($cmd.Source) }
    if ($SdkRoot -and (Test-Path -LiteralPath (Join-Path $SdkRoot 'cmake') -PathType Container)) {
        Get-ChildItem -LiteralPath (Join-Path $SdkRoot 'cmake') -Directory | Sort-Object Name -Descending | ForEach-Object {
            $cmakeCandidates.Add((Join-Path $_.FullName 'bin\cmake.exe'))
        }
    }
    $cmakeCandidates.Add('C:\Program Files\CMake\bin\cmake.exe')

    $resolvedCMake = $null
    foreach ($candidate in ($cmakeCandidates | Select-Object -Unique)) {
        if ($candidate -and (Test-Path -LiteralPath $candidate -PathType Leaf)) {
            $verLine = (& $candidate --version | Select-Object -First 1)
            if ($verLine -match 'cmake version (\d+\.\d+\.\d+)') {
                $ver = $Matches[1]
                if (Compare-SemVer $ver $MinVersion) {
                    $resolvedCMake = [pscustomobject]@{ Path = [IO.Path]::GetFullPath($candidate); Version = $ver }
                    break
                }
            }
        }
    }
    if (-not $resolvedCMake) {
        throw "CMake >= $MinVersion not found for Android build."
    }

    $ninjaCandidates = [Collections.Generic.List[string]]::new()
    if ($ExplicitNinja) { $ninjaCandidates.Add($ExplicitNinja) }
    $cmdN = Get-Command ninja.exe -ErrorAction SilentlyContinue
    if ($cmdN) { $ninjaCandidates.Add($cmdN.Source) }
    $ninjaSibling = Join-Path (Split-Path -Parent $resolvedCMake.Path) 'ninja.exe'
    $ninjaCandidates.Add($ninjaSibling)
    $resolvedNinja = $ninjaCandidates | Where-Object { $_ -and (Test-Path -LiteralPath $_ -PathType Leaf) } | Select-Object -First 1
    if (-not $resolvedNinja) {
        throw 'ninja.exe not found for Android build.'
    }

    return [pscustomobject]@{
        CMake = $resolvedCMake
        Ninja = [IO.Path]::GetFullPath($resolvedNinja)
    }
}

# Resolve platform-specific identity and toolchain metadata (strictly isolated for Windows per ADR-0017)
$vsInstallPath = $null
$msvcToolset = $null
$androidToolchain = $null
$abi = $null
$toolchainKey = $null
$crt = $null
$ndkRevision = $null
$platformFlags = @()

if ($Platform -eq 'Windows') {
    $vsInstallPath = Find-VisualStudioInstallation
    $msvcToolset = Get-MsvcToolsetVersion $vsInstallPath
    $abi = $manifest.Windows.Abi
    $crt = $manifest.Windows.CrtByConfiguration[$Configuration]
    $toolchainKey = "msvc-$msvcToolset-crt-$crt"
    $platformFlags = @($manifest.Windows.ExtraCMakeFlags)
} else {
    $androidToolchain = Resolve-AndroidToolchain -ExplicitSdk $AndroidSdkRoot -ExplicitNdk $NdkRoot -ExpectedNdkRevision $manifest.ExpectedNdkRevision
    $abi = $manifest.Android.Abi
    $ndkRevision = $androidToolchain.NdkRevision
    $toolchainKey = "ndk-$ndkRevision-stl-$($manifest.Android.Stl)-api-$($manifest.Android.ApiLevel)"
    $platformFlags = @($manifest.Android.ExtraCMakeFlags)
}

$allCanonicalFlags = @($manifest.CMakeFlags + $platformFlags) | Sort-Object
$cacheKeyInput = @(
    "schema=$($manifest.SchemaVersion)"
    "tag=$($manifest.Tag)"
    "commit=$($manifest.Commit)"
    "flags=$($allCanonicalFlags -join ';')"
    "platform=$Platform"
    "abi=$abi"
    "configuration=$Configuration"
    "toolchain=$toolchainKey"
) -join "`n"

$hash16 = (Get-Sha256HexString $cacheKeyInput).Substring(0, 16)
$cacheKey = "$($Platform.ToLowerInvariant())-$($abi.ToLowerInvariant())-$($Configuration.ToLowerInvariant())-$hash16"

$filamentDerivedRoot = Join-Path $RepositoryRoot 'DerivedData\Foundation\Filament'
$cacheRoot = Join-Path $filamentDerivedRoot $cacheKey
$receiptPath = Join-Path $cacheRoot 'cache-receipt.json'
$includeDir = Join-Path $cacheRoot 'include'
$libDir = Join-Path $cacheRoot 'lib'
$binDir = Join-Path $cacheRoot 'bin'
$matcPath = Join-Path $binDir 'matc.exe'
$cmgenPath = Join-Path $binDir 'cmgen.exe'

if ($ResolveCacheKeyOnly) {
    return [pscustomobject]@{
        Platform = $Platform
        Configuration = $Configuration
        Abi = $abi
        Tag = $manifest.Tag
        Commit = $manifest.Commit
        Toolchain = $toolchainKey
        CacheKey = $cacheKey
        CacheRoot = $cacheRoot
        IncludeDir = $includeDir
        LibDir = $libDir
        BinDir = $binDir
        MatcPath = $matcPath
        CmgenPath = $cmgenPath
        ReceiptPath = $receiptPath
        CacheExists = (Test-Path -LiteralPath $receiptPath -PathType Leaf)
    }
}

function Test-ValidCacheReceipt {
    if (-not (Test-Path -LiteralPath $receiptPath -PathType Leaf)) { return $false }
    if (-not (Test-Path -LiteralPath $includeDir -PathType Container)) { return $false }
    if (-not (Test-Path -LiteralPath $libDir -PathType Container)) { return $false }
    try {
        $receipt = Get-Content -Raw -LiteralPath $receiptPath | ConvertFrom-Json
    } catch {
        return $false
    }
    if ($receipt.cacheKey -ne $cacheKey -or
        $receipt.tag -ne $manifest.Tag -or
        $receipt.commit -ne $manifest.Commit -or
        $receipt.platform -ne $Platform -or
        $receipt.configuration -ne $Configuration -or
        $receipt.toolchain -ne $toolchainKey) {
        return $false
    }
    if (-not $receipt.files -or $receipt.files.Count -eq 0) {
        return $false
    }
    foreach ($entry in $receipt.files) {
        $fullPath = Join-Path $cacheRoot ($entry.relativePath.Replace('/', '\'))
        if (-not (Test-Path -LiteralPath $fullPath -PathType Leaf)) {
            return $false
        }
        $info = Get-Item -LiteralPath $fullPath
        if ($info.Length -ne [int64]$entry.byteSize) {
            return $false
        }
        if ((Get-FileSha256Hex $fullPath) -ne $entry.sha256) {
            return $false
        }
    }
    if ($Platform -eq 'Windows' -and (-not (Test-Path -LiteralPath $matcPath -PathType Leaf) -or -not (Test-Path -LiteralPath $cmgenPath -PathType Leaf))) {
        return $false
    }
    return $true
}

if (-not $ForceRebuild -and (Test-ValidCacheReceipt)) {
    Write-Host "[CACHE HIT] Filament $Platform/$Configuration ($($manifest.Tag) @ $($manifest.Commit.Substring(0, 8))) -> DerivedData/Foundation/Filament/$cacheKey" -ForegroundColor Green
    return [pscustomobject]@{
        Platform = $Platform
        Configuration = $Configuration
        Abi = $abi
        Tag = $manifest.Tag
        Commit = $manifest.Commit
        Toolchain = $toolchainKey
        CacheKey = $cacheKey
        CacheRoot = $cacheRoot
        IncludeDir = $includeDir
        LibDir = $libDir
        BinDir = $binDir
        MatcPath = if ($Platform -eq 'Windows') { $matcPath } else { $null }
        CmgenPath = if ($Platform -eq 'Windows') { $cmgenPath } else { $null }
        ReceiptPath = $receiptPath
        CacheHit = $true
    }
}

Write-Host "[CACHE MISS] Building Filament $Platform/$Configuration ($($manifest.Tag) @ $($manifest.Commit.Substring(0, 8))) -> $cacheKey" -ForegroundColor Cyan

# Resolve build tools
$gitExe = Resolve-GitExecutable $GitPath
if ($Platform -eq 'Windows') {
    $cmakeInfo = Resolve-WindowsCMake -ExplicitPath $CMakePath -VsInstallPath $vsInstallPath -MinVersion $manifest.MinCMakeVersion
    $ninjaExe = Resolve-WindowsNinja -ExplicitPath $NinjaPath -VsInstallPath $vsInstallPath
    $pythonExe = Resolve-WindowsPython3 -ExplicitPath $PythonPath
} else {
    $androidTools = Resolve-AndroidCMakeAndNinja -ExplicitCMake $CMakePath -ExplicitNinja $NinjaPath -SdkRoot $androidToolchain.SdkRoot -MinVersion $manifest.MinCMakeVersion
    $cmakeInfo = $androidTools.CMake
    $ninjaExe = $androidTools.Ninja
    $pythonExe = Resolve-AndroidPython3 -ExplicitPath $PythonPath -ResolvedNdkRoot $androidToolchain.NdkRoot
}

# Acquire pinned Filament source into disposable DerivedData/Foundation/Filament/_src/<commit>/
function Invoke-GitQuiet([string]$GitExe, [string]$RepoDir, [string[]]$GitArgs) {
    $prev = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
        $out = & $GitExe -C $RepoDir @GitArgs 2>&1
        return [pscustomobject]@{ ExitCode = $LASTEXITCODE; Output = ($out | Out-String).Trim() }
    } finally {
        $ErrorActionPreference = $prev
    }
}

$srcRoot = Join-Path $filamentDerivedRoot ("_src\" + $manifest.Commit)
$srcReady = $false
if (Test-Path -LiteralPath (Join-Path $srcRoot 'CMakeLists.txt') -PathType Leaf) {
    $res = Invoke-GitQuiet $gitExe $srcRoot @('rev-parse', 'HEAD')
    if ($res.ExitCode -eq 0 -and $res.Output -eq $manifest.Commit) {
        $srcReady = $true
    }
}
if (-not $srcReady) {
    $hasCommitObject = $false
    if (Test-Path -LiteralPath (Join-Path $srcRoot '.git') -PathType Container) {
        $chk = Invoke-GitQuiet $gitExe $srcRoot @('cat-file', '-e', "$($manifest.Commit)^{commit}")
        if ($chk.ExitCode -eq 0) { $hasCommitObject = $true }
    }
    if (-not $hasCommitObject) {
        if (Test-Path -LiteralPath $srcRoot) {
            Remove-Item -LiteralPath $srcRoot -Recurse -Force
        }
        New-Item -ItemType Directory -Force -Path $srcRoot | Out-Null
        Write-Host "Fetching google/filament $($manifest.Tag) ($($manifest.Commit)) into DerivedData/Foundation/Filament/_src/$($manifest.Commit)..."
        & $gitExe -C $srcRoot init -q
        if ($LASTEXITCODE -ne 0) { throw 'git init failed for Filament source checkout.' }
        & $gitExe -C $srcRoot config core.longpaths true
        & $gitExe -C $srcRoot remote add origin $manifest.RepositoryUrl
        if ($LASTEXITCODE -ne 0) { throw 'git remote add origin failed for Filament source checkout.' }
        & $gitExe -C $srcRoot fetch --depth 1 origin $manifest.Commit
        if ($LASTEXITCODE -ne 0) { throw "git fetch failed for $($manifest.RepositoryUrl) @ $($manifest.Commit). Ensure network access is available for initial source acquisition." }
    } else {
        & $gitExe -C $srcRoot config core.longpaths true
    }
    & $gitExe -C $srcRoot checkout --detach --force -q $manifest.Commit
    if ($LASTEXITCODE -ne 0) { throw "git checkout failed for $($manifest.Commit)." }
    $verifiedHead = (& $gitExe -C $srcRoot rev-parse HEAD | Out-String).Trim()
    if ($verifiedHead -ne $manifest.Commit) {
        throw "Checked-out Filament commit mismatch: expected=$($manifest.Commit) actual=$verifiedHead"
    }
}

$buildRoot = Join-Path $filamentDerivedRoot ("_build\" + $cacheKey)
$stageRoot = Join-Path $filamentDerivedRoot ("_stage\" + $cacheKey)
if (Test-Path -LiteralPath $stageRoot) { Remove-Item -LiteralPath $stageRoot -Recurse -Force }
if ($ForceRebuild -and (Test-Path -LiteralPath $buildRoot)) { Remove-Item -LiteralPath $buildRoot -Recurse -Force }
New-Item -ItemType Directory -Force -Path $buildRoot, $stageRoot | Out-Null

$cmakeArgs = [Collections.Generic.List[string]]::new()
$cmakeArgs.Add('-G')
$cmakeArgs.Add('Ninja')
$cmakeArgs.Add("-DCMAKE_MAKE_PROGRAM=$($ninjaExe.Replace('\', '/'))")
$cmakeArgs.Add("-DPython3_EXECUTABLE=$($pythonExe.Replace('\', '/'))")
$cmakeArgs.Add("-DCMAKE_BUILD_TYPE=$Configuration")
$cmakeArgs.Add("-DCMAKE_INSTALL_PREFIX=$($stageRoot.Replace('\', '/'))")
foreach ($flag in $manifest.CMakeFlags) { $cmakeArgs.Add($flag) }
foreach ($flag in $platformFlags) { $cmakeArgs.Add($flag) }

if ($Platform -eq 'Windows') {
    Import-VcVars64Environment $vsInstallPath
    $cmakeArgs.Add('-DCMAKE_C_COMPILER=cl.exe')
    $cmakeArgs.Add('-DCMAKE_CXX_COMPILER=cl.exe')
    $cmakeArgs.Add('-DFILAMENT_EXPORT_PREBUILT_EXECUTABLES_DIR=out/host-tools')
} else {
    $hostExportFile = Join-Path $srcRoot 'out\host-tools\ImportExecutables-Prebuilt.cmake'
    if (-not (Test-Path -LiteralPath $hostExportFile -PathType Leaf)) {
        throw "Host Filament tools have not been exported yet ($hostExportFile missing). Run BuildFilamentFoundation.ps1 -Platform Windows -Configuration Release (or Debug) first."
    }
    $env:ANDROID_HOME = $androidToolchain.SdkRoot
    $toolchainFile = Join-Path $srcRoot 'build\toolchain-aarch64-linux-android.cmake'
    if (-not (Test-Path -LiteralPath $toolchainFile -PathType Leaf)) {
        throw "Filament Android toolchain file missing: $toolchainFile"
    }
    $cmakeArgs.Add("-DCMAKE_TOOLCHAIN_FILE=$($toolchainFile.Replace('\', '/'))")
    $cmakeArgs.Add("-DFILAMENT_NDK_VERSION=$($androidToolchain.NdkRevision)")
    $cmakeArgs.Add('-DFILAMENT_IMPORT_PREBUILT_EXECUTABLES_DIR=out/host-tools')
}

$cmakeArgs.Add('-S')
$cmakeArgs.Add($srcRoot)
$cmakeArgs.Add('-B')
$cmakeArgs.Add($buildRoot)

Write-Host "Configuring Filament with CMake $($cmakeInfo.Version) + Ninja..."
& $cmakeInfo.Path @cmakeArgs
if ($LASTEXITCODE -ne 0) {
    throw "CMake configure failed for Filament $Platform/$Configuration (exit code $LASTEXITCODE)."
}

# Build & install core Filament libraries (and host tools on Windows)
Write-Host "Building Filament $Platform/$Configuration (this runs once per CacheKey)..."
if ($Platform -eq 'Windows') {
    & $cmakeInfo.Path --build $buildRoot --target filament backend bluevk filabridge filaflat utils geometry smol-v ibl zstd matc resgen uberz cmgen filamesh mipgen glslminifier
    if ($LASTEXITCODE -ne 0) {
        throw "Filament Windows build failed (exit code $LASTEXITCODE)."
    }
    & $cmakeInfo.Path --install $buildRoot --prefix $stageRoot
    if ($LASTEXITCODE -ne 0) {
        # Fallback: some optional install components may not be built when targeting core libs; copy installed/built outputs directly below
        Write-Warning "Full cmake --install returned exit code $LASTEXITCODE; staging built Filament headers, libs, and host tools directly."
    }
} else {
    & $cmakeInfo.Path --build $buildRoot --target filament backend bluevk filabridge filaflat utils geometry smol-v ibl zstd
    if ($LASTEXITCODE -ne 0) {
        throw "Filament Android build failed (exit code $LASTEXITCODE)."
    }
    & $cmakeInfo.Path --install $buildRoot --prefix $stageRoot
    if ($LASTEXITCODE -ne 0) {
        Write-Warning "Full cmake --install returned exit code $LASTEXITCODE; staging built Filament Android headers and static libs directly."
    }
}

# Assemble clean DerivedData/Foundation/Filament/<CacheKey>/
$finalTempRoot = Join-Path $filamentDerivedRoot ("_final_" + $cacheKey)
if (Test-Path -LiteralPath $finalTempRoot) { Remove-Item -LiteralPath $finalTempRoot -Recurse -Force }
$finalInclude = Join-Path $finalTempRoot 'include'
$finalLib = Join-Path $finalTempRoot 'lib'
$finalBin = Join-Path $finalTempRoot 'bin'
New-Item -ItemType Directory -Force -Path $finalInclude, $finalLib | Out-Null
if ($Platform -eq 'Windows') {
    New-Item -ItemType Directory -Force -Path $finalBin | Out-Null
}

# 1. Headers: prefer cmake --install include tree, supplement from Filament source public include roots
$stageInclude = Join-Path $stageRoot 'include'
if (Test-Path -LiteralPath $stageInclude -PathType Container) {
    Copy-Item -Path (Join-Path $stageInclude '*') -Destination $finalInclude -Recurse -Force
}
$sourceIncludeRoots = @(
    'filament\include',
    'filament\backend\include',
    'libs\math\include',
    'libs\utils\include',
    'libs\filabridge\include',
    'libs\filaflat\include',
    'libs\geometry\include',
    'libs\ibl\include',
    'libs\bluevk\include',
    'third_party\robin-map\tnt'
)
foreach ($relInc in $sourceIncludeRoots) {
    $srcInc = Join-Path $srcRoot $relInc
    if (Test-Path -LiteralPath $srcInc -PathType Container) {
        Copy-Item -Path (Join-Path $srcInc '*') -Destination $finalInclude -Recurse -Force
    }
}

# 2. Static libraries (and Debug .pdb files on Windows)
$libExt = if ($Platform -eq 'Windows') { '*.lib' } else { '*.a' }
$copiedLibs = @{}
$stageLibRoot = Join-Path $stageRoot 'lib'
if (Test-Path -LiteralPath $stageLibRoot -PathType Container) {
    Get-ChildItem -LiteralPath $stageLibRoot -Filter $libExt -File -Recurse | ForEach-Object {
        if (-not $copiedLibs.ContainsKey($_.Name)) {
            Copy-Item -LiteralPath $_.FullName -Destination (Join-Path $finalLib $_.Name) -Force
            $copiedLibs[$_.Name] = $true
        }
    }
}
# Ensure all required static libraries from manifest are present (search build tree if install skipped any)
$expectedLibs = if ($Platform -eq 'Windows') { @($manifest.Windows.StaticLibraries) } else { @($manifest.Android.StaticLibraries) }
foreach ($libName in $expectedLibs) {
    if (-not $copiedLibs.ContainsKey($libName)) {
        $found = Get-ChildItem -LiteralPath $buildRoot -Filter $libName -File -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($found) {
            Copy-Item -LiteralPath $found.FullName -Destination (Join-Path $finalLib $libName) -Force
            $copiedLibs[$libName] = $true
        }
    }
}

if ($Platform -eq 'Windows' -and $Configuration -eq 'Debug') {
    Get-ChildItem -LiteralPath $buildRoot -Filter '*.pdb' -File -Recurse -ErrorAction SilentlyContinue | ForEach-Object {
        $destPdb = Join-Path $finalLib $_.Name
        if (-not (Test-Path -LiteralPath $destPdb -PathType Leaf)) {
            Copy-Item -LiteralPath $_.FullName -Destination $destPdb -Force
        }
    }
}

# 3. Host tools (matc.exe, cmgen.exe on Windows)
if ($Platform -eq 'Windows') {
    $hostTools = @($manifest.Windows.HostTools)
    if ($hostTools -notcontains 'cmgen.exe') { $hostTools += 'cmgen.exe' }
    foreach ($toolName in $hostTools) {
        $toolSrc = Get-ChildItem -LiteralPath $stageRoot -Filter $toolName -File -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1
        if (-not $toolSrc) {
            $toolSrc = Get-ChildItem -LiteralPath $buildRoot -Filter $toolName -File -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1
        }
        if (-not $toolSrc) {
            throw "Required host tool $toolName was not produced by Filament build."
        }
        Copy-Item -LiteralPath $toolSrc.FullName -Destination (Join-Path $finalBin $toolName) -Force
    }
}

# Verify minimum expected libraries exist
$missingLibs = @($expectedLibs | Where-Object { -not (Test-Path -LiteralPath (Join-Path $finalLib $_) -PathType Leaf) })
if ($missingLibs.Count -gt 0) {
    $presentLibs = @(Get-ChildItem -LiteralPath $finalLib -File | Select-Object -ExpandProperty Name | Sort-Object)
    throw "Filament $Platform/$Configuration build is missing expected static libraries: $($missingLibs -join ', '). Present in lib/: $($presentLibs -join ', ')"
}

# Record cache-receipt.json with SHA-256 of all lib/ and bin/ artifacts
$trackedFiles = [Collections.Generic.List[object]]::new()
$artifactDirs = @($finalLib)
if ($Platform -eq 'Windows') { $artifactDirs += $finalBin }
foreach ($dir in $artifactDirs) {
    Get-ChildItem -LiteralPath $dir -File -Recurse | Sort-Object FullName | ForEach-Object {
        $rel = $_.FullName.Substring($finalTempRoot.Length + 1).Replace('\', '/')
        $trackedFiles.Add([ordered]@{
            relativePath = $rel
            byteSize = $_.Length
            sha256 = (Get-FileSha256Hex $_.FullName)
        })
    }
}

$headerCount = @(Get-ChildItem -LiteralPath $finalInclude -File -Recurse).Count
$receiptObj = [ordered]@{
    schemaVersion = $manifest.SchemaVersion
    cacheKey = $cacheKey
    tag = $manifest.Tag
    commit = $manifest.Commit
    platform = $Platform
    abi = $abi
    configuration = $Configuration
    toolchain = $toolchainKey
    crt = $crt
    ndkRevision = $ndkRevision
    cmakeVersion = $cmakeInfo.Version
    cmakeFlags = @($allCanonicalFlags)
    headerCount = $headerCount
    files = @($trackedFiles)
}

$receiptJson = $receiptObj | ConvertTo-Json -Depth 6
[IO.File]::WriteAllText((Join-Path $finalTempRoot 'cache-receipt.json'), ($receiptJson + "`n"), [Text.UTF8Encoding]::new($false))

if (Test-Path -LiteralPath $cacheRoot) {
    Remove-Item -LiteralPath $cacheRoot -Recurse -Force
}
Move-Item -LiteralPath $finalTempRoot -Destination $cacheRoot
Remove-Item -LiteralPath $stageRoot -Recurse -Force -ErrorAction SilentlyContinue

Write-Host "[BUILT] Filament $Platform/$Configuration ($($manifest.Tag) @ $($manifest.Commit.Substring(0, 8))) -> DerivedData/Foundation/Filament/$cacheKey ($($trackedFiles.Count) artifacts, $headerCount headers)" -ForegroundColor Green

return [pscustomobject]@{
    Platform = $Platform
    Configuration = $Configuration
    Abi = $abi
    Tag = $manifest.Tag
    Commit = $manifest.Commit
    Toolchain = $toolchainKey
    CacheKey = $cacheKey
    CacheRoot = $cacheRoot
    IncludeDir = $includeDir
    LibDir = $libDir
    BinDir = $binDir
    MatcPath = if ($Platform -eq 'Windows') { $matcPath } else { $null }
    CmgenPath = if ($Platform -eq 'Windows') { $cmgenPath } else { $null }
    ReceiptPath = $receiptPath
    CacheHit = $false
}
