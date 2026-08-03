[CmdletBinding()]
param(
    [switch]$SkipDirect3DProbe
)

$ErrorActionPreference = 'Stop'
$repoRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..'))
$foundationRoot = Join-Path $repoRoot 'Engine\Foundation\TheForge'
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

$gitMarker = Join-Path $foundationRoot '.git'
$iapp = Join-Path $foundationRoot 'Common_3\Application\Interfaces\IApp.h'
$initialized = (Test-Path -LiteralPath $gitMarker) -and (Test-Path -LiteralPath $iapp)
$expectedCommit = $null
$actualCommit = $null
if ($initialized) {
    $expectedLine = git -C $repoRoot ls-tree HEAD Engine/Foundation/TheForge 2>$null
    if ($expectedLine -match '^160000 commit ([0-9a-f]{40})') { $expectedCommit = $Matches[1] }
    $actualCommit = (git -C $foundationRoot rev-parse HEAD 2>$null)
}
$submoduleMatches = $initialized -and $expectedCommit -and ($actualCommit -eq $expectedCommit)
Add-Check 'Foundation submodule' $submoduleMatches $(
    if (-not $initialized) { 'Run: git submodule update --init --recursive' }
    elseif (-not $expectedCommit) { 'Unable to read the pinned gitlink from HEAD.' }
    else { "expected=$expectedCommit actual=$actualCommit" }
)

$vswhere = Find-VsWhere
$installations = @()
if ($vswhere) {
    $installations = @(& $vswhere -products '*' -requires Microsoft.VisualStudio.Component.VC.v142.x86.x64 -property installationPath)
}
if (-not $installations.Count) {
    $roots = @(
        (Join-Path $env:ProgramFiles 'Microsoft Visual Studio'),
        (Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio')
    ) | Where-Object { $_ -and (Test-Path -LiteralPath $_) }
    foreach ($root in $roots) {
        Get-ChildItem -LiteralPath $root -Directory -ErrorAction SilentlyContinue | ForEach-Object {
            Get-ChildItem -LiteralPath $_.FullName -Directory -ErrorAction SilentlyContinue | ForEach-Object {
                if (Get-ChildItem -Path (Join-Path $_.FullName 'VC\Tools\MSVC\14.29.*') -Directory -ErrorAction SilentlyContinue) {
                    $installations += $_.FullName
                }
            }
        }
    }
}
$v142Paths = foreach ($installation in $installations) {
    Get-ChildItem -Path (Join-Path $installation 'VC\Tools\MSVC\14.29.*') -Directory -ErrorAction SilentlyContinue
}
Add-Check 'MSVC v142 toolset' (@($v142Paths).Count -gt 0) $(
    if (@($v142Paths).Count) { (@($v142Paths.FullName) -join ', ') }
    else { 'Install the Visual Studio MSVC v142 x64/x86 build tools component.' }
)

$sdkRoot = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10'
$sdkVersions = @()
if (Test-Path -LiteralPath (Join-Path $sdkRoot 'Include')) {
    $sdkVersions = @(Get-ChildItem -LiteralPath (Join-Path $sdkRoot 'Include') -Directory | Where-Object {
        (Test-Path (Join-Path $_.FullName 'um\d3d12.h')) -and
        (Test-Path (Join-Path $sdkRoot ("Lib\{0}\um\x64\d3d12.lib" -f $_.Name)))
    })
}
Add-Check 'Windows SDK with D3D12' ($sdkVersions.Count -gt 0) $(
    if ($sdkVersions.Count) { ($sdkVersions.Name -join ', ') }
    else { 'Install a Windows 10/11 SDK containing d3d12.h and x64 d3d12.lib.' }
)

if ($SkipDirect3DProbe) {
    Add-Check 'Direct3D 12 runtime' $true 'Probe skipped by request.'
} else {
    $d3d12Runtime = Join-Path $env:SystemRoot 'System32\d3d12.dll'
    $adapters = @(Get-CimInstance Win32_VideoController -ErrorAction SilentlyContinue | Where-Object {
        $_.AdapterRAM -gt 0 -and $_.Status -ne 'Error'
    })
    $adapterDetail = ($adapters | ForEach-Object { "{0} ({1:N0} MiB)" -f $_.Name, ($_.AdapterRAM / 1MB) }) -join ', '
    Add-Check 'Direct3D 12 runtime' ((Test-Path -LiteralPath $d3d12Runtime) -and $adapters.Count -gt 0) $(
        if (-not (Test-Path -LiteralPath $d3d12Runtime)) { 'System d3d12.dll is unavailable.' }
        elseif (-not $adapters.Count) { 'No active display adapter was discovered.' }
        else { $adapterDetail }
    )
}

$requiredFiles = @(
    'Common_3\OS\Windows\pc_gpu.data',
    'Common_3\Graphics\ThirdParty\OpenSource\DirectXShaderCompiler\bin\x64\dxc.exe',
    'Common_3\Graphics\ThirdParty\OpenSource\DirectXShaderCompiler\bin\x64\dxcompiler.dll',
    'Common_3\Graphics\ThirdParty\OpenSource\Direct3d12Agility\bin\x64\D3D12Core.dll',
    'Common_3\Graphics\ThirdParty\OpenSource\winpixeventruntime\bin\WinPixEventRuntime.dll'
)
$missingRuntimeFiles = @($requiredFiles | Where-Object { -not (Test-Path -LiteralPath (Join-Path $foundationRoot $_)) })
Add-Check 'Foundation runtime files' ($missingRuntimeFiles.Count -eq 0) $(
    if (-not $missingRuntimeFiles.Count) { 'All required Foundation runtime files are present; upstream sample Art is not required.' }
    else { 'Missing: ' + ($missingRuntimeFiles -join ', ') + '. Verify the pinned The Forge submodule.' }
)

$boundaryScript = Join-Path $repoRoot 'Tests\Architecture\verify-foundation-boundary.ps1'
& powershell.exe -NoProfile -ExecutionPolicy Bypass -File $boundaryScript -RequireProductionEntry
Add-Check 'Foundation boundary and single entry' ($LASTEXITCODE -eq 0) $(
    if ($LASTEXITCODE -eq 0) { 'Approved private host and exactly one production entry verified.' }
    else { 'Run Tests\Architecture\verify-foundation-boundary.ps1 -RequireProductionEntry.' }
)

$results | Format-Table -AutoSize
if ($failures.Count) {
    Write-Error ("Foundation prerequisite validation failed:`n - " + ($failures -join "`n - "))
    exit 1
}

Write-Host 'Foundation prerequisites are ready.' -ForegroundColor Green
