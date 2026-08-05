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
    [System.IO.Path]::GetFullPath((Join-Path $repoRoot 'Engine\Source\Runtime\ForgeBackend\Private')),
    [System.IO.Path]::GetFullPath((Join-Path $repoRoot 'Engine\Source\Programs\Launcher\Private\FoundationHost'))
)

$files = @(Get-ChildItem -LiteralPath $scanRoot -Recurse -File | Where-Object {
    $extensions -contains $_.Extension.ToLowerInvariant() -and
    ($FixtureRoot -or $_.FullName -notmatch '[\\/]Tests[\\/]Architecture[\\/]fixtures[\\/]') -and
    $_.FullName -notmatch '[\\/](?:Engine[\\/]Foundation[\\/]TheForge|Build|Binaries|Intermediate|DerivedData|Saved|Captures|\.git)[\\/]'
})

if ($RunFixtureTests) {
    $fixtureBase = Join-Path $PSScriptRoot 'fixtures\foundation-boundary'
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $PSCommandPath `
        -FixtureRoot (Join-Path $fixtureBase 'valid')
    if ($LASTEXITCODE -ne 0) { throw 'The valid public-contract fixture was rejected.' }
    foreach ($invalid in @('invalid-include', 'invalid-symbol', 'invalid-android-native')) {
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

$foundationInclude = '(?im)^\s*#\s*include\s*[<"][^>"]*(?:TheForge|Common_3/(?:Application|Graphics|OS|Resources)|IApp\.h|IGraphics\.h|IOperatingSystem\.h)[^>"]*[>"]'
$publicForbiddenSymbol = '\b(?:IApp|ReloadDesc|WindowDesc|SwapChain|ANativeWindow|ANativeActivity|android_app)\b|\b(?:Renderer|RenderTarget|Cmd)\s*[*&]|\b(?:ID3D12[A-Za-z0-9_]*|IDXGI[A-Za-z0-9_]*|Vk[A-Z][A-Za-z0-9_]*)\b'

foreach ($file in $files) {
    $path = [System.IO.Path]::GetFullPath($file.FullName)
    $content = Get-Content -Raw -LiteralPath $path
    $codeOnly = [Text.RegularExpressions.Regex]::Replace($content, '/\*.*?\*/', '', [Text.RegularExpressions.RegexOptions]::Singleline)
    $codeOnly = [Text.RegularExpressions.Regex]::Replace($codeOnly, '//.*$', '', [Text.RegularExpressions.RegexOptions]::Multiline)
    $isAllowed = $false
    foreach ($allowed in $allowedFoundation) {
        if ($path.StartsWith($allowed + [IO.Path]::DirectorySeparatorChar, [StringComparison]::OrdinalIgnoreCase)) {
            $isAllowed = $true; break
        }
    }
    if ($content -match $foundationInclude -and -not $isAllowed) {
        $violations.Add("Foundation include outside approved private boundary: $path")
    }
    $isPublic = $path -match '[\\/]Public[\\/]' -or $path -match '[\\/](Framework|Projects)[\\/].*\.(h|hpp)$'
    if ($isPublic -and $codeOnly -match $publicForbiddenSymbol) {
        $violations.Add("Foundation/native symbol leaked into a public header: $path ($($Matches[0]))")
    }
}

if (-not $FixtureRoot) {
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
