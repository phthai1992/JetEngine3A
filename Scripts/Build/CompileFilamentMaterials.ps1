[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [ValidateSet('Windows', 'Android', 'All')]
    [string]$Platform,

    [string]$RepositoryRoot,

    [ValidateSet('Release', 'Debug')]
    [string]$HostConfiguration = 'Release',

    [string]$MatcPath
)

$ErrorActionPreference = 'Stop'

if (-not $RepositoryRoot) {
    $RepositoryRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
} else {
    $RepositoryRoot = [IO.Path]::GetFullPath($RepositoryRoot)
}

function Get-FileSha256Hex([string]$Path) {
    return (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant()
}

function Write-TextIfChanged([string]$Path, [string]$Content) {
    $utf8NoBom = [Text.UTF8Encoding]::new($false)
    if (Test-Path -LiteralPath $Path -PathType Leaf) {
        $existing = [IO.File]::ReadAllText($Path, $utf8NoBom)
        if ($existing -ceq $Content) {
            return $false
        }
    }
    [IO.File]::WriteAllText($Path, $Content, $utf8NoBom)
    return $true
}

$manifestPath = Join-Path $RepositoryRoot 'Engine\Foundation\Revisions\filament.psd1'
if (-not (Test-Path -LiteralPath $manifestPath -PathType Leaf)) {
    throw "Missing Filament revision manifest: $manifestPath"
}
$filamentManifest = Import-PowerShellDataFile -LiteralPath $manifestPath

# Resolve host matc.exe strictly from Windows DerivedData cache (ADR-0017: never probe Android SDK/NDK/JDK)
$resolvedMatc = $null
$matcCacheKey = $null
if ($MatcPath) {
    if (-not (Test-Path -LiteralPath $MatcPath -PathType Leaf)) {
        throw "Explicit MatcPath not found: $MatcPath"
    }
    $resolvedMatc = [IO.Path]::GetFullPath($MatcPath)
    $matcCacheKey = 'explicit'
} else {
    $buildScript = Join-Path $PSScriptRoot 'BuildFilamentFoundation.ps1'
    $configsToTry = if ($HostConfiguration -eq 'Release') { @('Release', 'Debug') } else { @('Debug', 'Release') }
    foreach ($cfg in $configsToTry) {
        $info = & $buildScript -Platform Windows -Configuration $cfg -RepositoryRoot $RepositoryRoot -ResolveCacheKeyOnly
        if ($info -and $info.MatcPath -and (Test-Path -LiteralPath $info.MatcPath -PathType Leaf)) {
            $resolvedMatc = $info.MatcPath
            $matcCacheKey = $info.CacheKey
            break
        }
    }
    if (-not $resolvedMatc) {
        throw 'Host matc.exe not found in DerivedData/Foundation/Filament/<HostCacheKey>/bin/matc.exe. Run Scripts/Build/BuildFilamentFoundation.ps1 -Platform Windows -Configuration Release (or Debug) first.'
    }
}

$materialsSourceDir = Join-Path $RepositoryRoot 'Engine\Content\Materials'
if (-not (Test-Path -LiteralPath $materialsSourceDir -PathType Container)) {
    throw "Authored materials directory not found: $materialsSourceDir"
}

$matSources = @(Get-ChildItem -LiteralPath $materialsSourceDir -Filter '*.mat' -File | Sort-Object Name)
if ($matSources.Count -eq 0) {
    throw "No authored .mat files found under: $materialsSourceDir"
}

$targetPlatforms = if ($Platform -eq 'All') { @('Windows', 'Android') } else { @($Platform) }
$results = [Collections.Generic.List[object]]::new()

foreach ($targetPlatform in $targetPlatforms) {
    $matcProfile = if ($targetPlatform -eq 'Windows') { 'desktop' } else { 'mobile' }
    $outputDir = Join-Path $RepositoryRoot ("Intermediate\$targetPlatform\CompiledMaterials")
    New-Item -ItemType Directory -Force -Path $outputDir | Out-Null

    $manifestEntries = [Collections.Generic.List[object]]::new()
    foreach ($srcFile in $matSources) {
        $matName = [IO.Path]::GetFileNameWithoutExtension($srcFile.Name)
        $outPath = Join-Path $outputDir "$matName.filamat"
        $tmpPath = Join-Path $outputDir "$matName.filamat.tmp"

        if (Test-Path -LiteralPath $tmpPath) { Remove-Item -LiteralPath $tmpPath -Force }

        & $resolvedMatc -p $matcProfile -a vulkan -O -o $tmpPath $srcFile.FullName
        if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $tmpPath -PathType Leaf)) {
            if (Test-Path -LiteralPath $tmpPath) { Remove-Item -LiteralPath $tmpPath -Force }
            throw "matc failed compiling $($srcFile.Name) for $targetPlatform ($matcProfile/vulkan), exit code $LASTEXITCODE."
        }

        $newHash = Get-FileSha256Hex $tmpPath
        $updated = $true
        if (Test-Path -LiteralPath $outPath -PathType Leaf) {
            $oldHash = Get-FileSha256Hex $outPath
            if ($oldHash -eq $newHash) {
                $updated = $false
                Remove-Item -LiteralPath $tmpPath -Force
            } else {
                Move-Item -LiteralPath $tmpPath -Destination $outPath -Force
            }
        } else {
            Move-Item -LiteralPath $tmpPath -Destination $outPath -Force
        }

        $outInfo = Get-Item -LiteralPath $outPath
        $srcRel = $srcFile.FullName.Substring($RepositoryRoot.Length + 1).Replace('\', '/')
        $outRel = $outPath.Substring($RepositoryRoot.Length + 1).Replace('\', '/')
        $statusTag = if ($updated) { 'COMPILED' } else { 'UNCHANGED' }
        Write-Host "[$statusTag] $targetPlatform ($matcProfile/vulkan): $matName.filamat ($($outInfo.Length) bytes, sha256=$($newHash.Substring(0, 12)))"

        $manifestEntries.Add([ordered]@{
            name = $matName
            sourcePath = $srcRel
            sourceSha256 = (Get-FileSha256Hex $srcFile.FullName)
            outputPath = $outRel
            byteSize = $outInfo.Length
            sha256 = $newHash
        })
    }

    $manifestObj = [ordered]@{
        schemaVersion = 1
        platform = $targetPlatform
        targetProfile = $matcProfile
        api = 'vulkan'
        filamentTag = $filamentManifest.Tag
        filamentCommit = $filamentManifest.Commit
        matcCacheKey = $matcCacheKey
        materials = @($manifestEntries)
    }
    $manifestJson = ($manifestObj | ConvertTo-Json -Depth 6) + "`n"
    $outManifestPath = Join-Path $outputDir 'materials-manifest.json'
    [void](Write-TextIfChanged -Path $outManifestPath -Content $manifestJson)

    $results.Add([pscustomobject]@{
        Platform = $targetPlatform
        OutputDirectory = $outputDir
        ManifestPath = $outManifestPath
        MaterialCount = $manifestEntries.Count
    })
}

return $results
