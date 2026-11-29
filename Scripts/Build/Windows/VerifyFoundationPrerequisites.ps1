[CmdletBinding()]
param(
    [switch]$SkipVulkanProbe
)

$ErrorActionPreference = 'Stop'
$repoRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..'))
$failures = [System.Collections.Generic.List[string]]::new()
$results = [System.Collections.Generic.List[object]]::new()

function Add-Check {
    param([string]$Name, [bool]$Passed, [string]$Detail)
    $results.Add([pscustomobject]@{ Check = $Name; Passed = $Passed; Detail = $Detail })
    if (-not $Passed) { $failures.Add("${Name}: ${Detail}") }
}

function Find-VsWhere {
    $candidates = @(
        (Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'),
        (Join-Path $env:ProgramFiles 'Microsoft Visual Studio\Installer\vswhere.exe')
    )
    return $candidates | Where-Object { $_ -and (Test-Path -LiteralPath $_) } | Select-Object -First 1
}

$overlay = Import-PowerShellDataFile (Join-Path $PSScriptRoot 'JetEngineBuild.psd1')
$pinPath = Join-Path $repoRoot $overlay.Foundation.PinManifest
$pinExists = Test-Path -LiteralPath $pinPath -PathType Leaf
$filamentPin = if ($pinExists) { Import-PowerShellDataFile $pinPath } else { $null }
Add-Check 'Filament revision pin' ($pinExists -and [bool]$filamentPin.Tag -and [bool]$filamentPin.Commit) $(
    if ($pinExists) { "tag=$($filamentPin.Tag) commit=$($filamentPin.Commit)" }
    else { "Missing $pinPath" }
)

$vswhere = Find-VsWhere
$msvcToolsets = @()
if ($vswhere) {
    $vsInstall = (& $vswhere -products '*' -latest -property installationPath | Select-Object -First 1)
    if ($vsInstall) {
        $msvcToolsets = @(Get-ChildItem -Path (Join-Path $vsInstall 'MSBuild\Microsoft\VC\*\Platforms\x64\PlatformToolsets\*') -Directory -ErrorAction SilentlyContinue |
            Select-Object -ExpandProperty Name | Sort-Object -Unique -Descending)
    }
}
Add-Check 'MSVC C++ x64 toolset' ($msvcToolsets.Count -gt 0) $(
    if ($msvcToolsets.Count) { ($msvcToolsets -join ', ') }
    else { 'Install Visual Studio MSVC C++ x64 build tools.' }
)

$sdkRoot = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10'
$sdkVersions = @()
if (Test-Path -LiteralPath (Join-Path $sdkRoot 'Include')) {
    $sdkVersions = @(Get-ChildItem -LiteralPath (Join-Path $sdkRoot 'Include') -Directory | Where-Object {
        (Test-Path (Join-Path $_.FullName 'ucrt\math.h')) -and
        (Test-Path (Join-Path $_.FullName 'um\Windows.h'))
    })
}
Add-Check 'Windows SDK' ($sdkVersions.Count -gt 0) $(
    if ($sdkVersions.Count) { ($sdkVersions.Name -join ', ') }
    else { 'Install a Windows 10/11 SDK with UCRT and Win32 headers.' }
)

$cmakePath = (Get-Command cmake.exe -ErrorAction SilentlyContinue | Select-Object -First 1 -ExpandProperty Source)
if (-not $cmakePath) {
    $cmakeCandidates = @(
        (Join-Path $env:ProgramFiles 'CMake\bin\cmake.exe')
    )
    if ($vsInstall) {
        $cmakeCandidates += (Join-Path $vsInstall 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe')
    }
    $cmakePath = $cmakeCandidates | Where-Object { $_ -and (Test-Path -LiteralPath $_ -PathType Leaf) } | Select-Object -First 1
}
$ninjaPath = (Get-Command ninja.exe -ErrorAction SilentlyContinue | Select-Object -First 1 -ExpandProperty Source)
if (-not $ninjaPath -and $vsInstall) {
    $vsNinja = Join-Path $vsInstall 'Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe'
    if (Test-Path -LiteralPath $vsNinja -PathType Leaf) { $ninjaPath = $vsNinja }
}
Add-Check 'CMake and Ninja' ([bool]$cmakePath -and [bool]$ninjaPath) $(
    "cmake=$(if ($cmakePath) { $cmakePath } else { 'missing' }); ninja=$(if ($ninjaPath) { $ninjaPath } else { 'missing' })"
)

if ($SkipVulkanProbe) {
    Add-Check 'Windows Vulkan runtime' $true 'Probe skipped by request.'
} else {
    $vulkanRuntime = Join-Path $env:SystemRoot 'System32\vulkan-1.dll'
    $vulkanSdk = $env:VULKAN_SDK
    $adapters = @(Get-CimInstance Win32_VideoController -ErrorAction SilentlyContinue | Where-Object {
        $_.Status -ne 'Error'
    })
    Add-Check 'Windows Vulkan runtime' ((Test-Path -LiteralPath $vulkanRuntime -PathType Leaf) -and $adapters.Count -gt 0) $(
        if (-not (Test-Path -LiteralPath $vulkanRuntime -PathType Leaf)) { 'System vulkan-1.dll is unavailable.' }
        elseif (-not $adapters.Count) { 'No active display adapter was discovered.' }
        else { "vulkan-1.dll present; VULKAN_SDK=$(if ($vulkanSdk) { $vulkanSdk } else { '<unset>' })" }
    )
}

$cacheRoot = Join-Path $repoRoot 'DerivedData\Foundation\Filament'
$debugCache = Get-ChildItem -LiteralPath $cacheRoot -Directory -Filter 'windows-x64-debug-*' -ErrorAction SilentlyContinue |
    Where-Object { Test-Path -LiteralPath (Join-Path $_.FullName 'cache-receipt.json') -PathType Leaf } |
    Select-Object -First 1
$releaseCache = Get-ChildItem -LiteralPath $cacheRoot -Directory -Filter 'windows-x64-release-*' -ErrorAction SilentlyContinue |
    Where-Object { Test-Path -LiteralPath (Join-Path $_.FullName 'cache-receipt.json') -PathType Leaf } |
    Select-Object -First 1
$matcFound = $false
foreach ($cache in @($releaseCache, $debugCache) | Where-Object { $_ }) {
    if (Test-Path -LiteralPath (Join-Path $cache.FullName 'bin\matc.exe') -PathType Leaf) { $matcFound = $true }
}
Add-Check 'Filament DerivedData Windows cache' ([bool]$debugCache -and [bool]$releaseCache -and $matcFound) $(
    if ($debugCache -and $releaseCache -and $matcFound) {
        "debug=$($debugCache.Name); release=$($releaseCache.Name); matc.exe=present"
    } else {
        'Run Scripts/Build/BuildFilamentFoundation.ps1 -Platform Windows -Configuration Debug and Release.'
    }
)

$boundaryScript = Join-Path $repoRoot 'Tests\Architecture\verify-foundation-boundary.ps1'
& powershell.exe -NoProfile -ExecutionPolicy Bypass -File $boundaryScript -RequireProductionEntry
Add-Check 'Foundation boundary and single entry' ($LASTEXITCODE -eq 0) $(
    if ($LASTEXITCODE -eq 0) { 'Approved private boundaries and single production entry verified.' }
    else { 'Run Tests\Architecture\verify-foundation-boundary.ps1 -RequireProductionEntry.' }
)

$results | Format-Table -AutoSize
if ($failures.Count) {
    Write-Error ("Foundation prerequisite validation failed:`n - " + ($failures -join "`n - "))
    exit 1
}

Write-Host 'Foundation prerequisites are ready.' -ForegroundColor Green
