[CmdletBinding()]
param(
    [string]$RepositoryRoot
)

$ErrorActionPreference = 'Stop'
$repoRoot = if ($RepositoryRoot) {
    [IO.Path]::GetFullPath($RepositoryRoot)
} else {
    [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
}
$violations = [Collections.Generic.List[string]]::new()

function Read-RepositoryFile {
    param([Parameter(Mandatory = $true)][string]$RelativePath)
    $path = Join-Path $repoRoot $RelativePath
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) {
        $violations.Add("Required governance file is missing: $RelativePath")
        return ''
    }
    return [IO.File]::ReadAllText($path, [Text.Encoding]::UTF8).Replace("`r`n", "`n")
}

function Require-Literal {
    param(
        [Parameter(Mandatory = $true)][string]$Content,
        [Parameter(Mandatory = $true)][string]$Literal,
        [Parameter(Mandatory = $true)][string]$RelativePath
    )
    if (-not $Content.Contains($Literal)) {
        $violations.Add("$RelativePath is missing required text: $Literal")
    }
}

function Require-Pattern {
    param(
        [Parameter(Mandatory = $true)][string]$Content,
        [Parameter(Mandatory = $true)][string]$Pattern,
        [Parameter(Mandatory = $true)][string]$Description,
        [Parameter(Mandatory = $true)][string]$RelativePath
    )
    if (-not [regex]::IsMatch($Content, $Pattern, [Text.RegularExpressions.RegexOptions]::IgnoreCase)) {
        $violations.Add("$RelativePath is missing $Description")
    }
}

$mathHeader = 'Engine/Source/Runtime/Core/Public/Math.h'

# 1. Living Governance Rules (Docs/Architecture/RULES.md) & Agent Instructions (AGENTS.md)
$rulesPath = 'Docs/Architecture/RULES.md'
$rules = Read-RepositoryFile $rulesPath
foreach ($literal in @(
    'Constitution 5.0.0',
    $mathHeader,
    'Engine/Source/Runtime/FilamentBackend/Private/**',
    'Engine/Source/Runtime/Platform/Private/**',
    'Right-Handed',
    'OpenGL NDC',
    'Engine/Foundation/TheForge'
)) {
    Require-Literal $rules $literal $rulesPath
}
if ($rules -match 'NON-AUTHORITATIVE|DO NOT MERGE|Awaiting affected-owner approval|\| Pending \|') {
    $violations.Add("$rulesPath contains a proposal-only or pending governance marker")
}

$agentsPath = 'AGENTS.md'
$agents = Read-RepositoryFile $agentsPath
foreach ($literal in @(
    'Constitution 5.0.0',
    $mathHeader,
    'Engine/Source/Runtime/FilamentBackend/Private/**',
    'Engine/Source/Runtime/Platform/Private/**',
    'Right-Handed',
    'OpenGL NDC'
)) {
    Require-Literal $agents $literal $agentsPath
}

# 2. Accepted ADR-0029..0032 and index coverage
$indexPath = 'Docs/Architecture/Decisions/README.md'
$index = Read-RepositoryFile $indexPath
foreach ($number in @('0029', '0030', '0031', '0032')) {
    Require-Pattern $index ('\[' + $number + '\][^\r\n]+\|\s*Accepted\b') "accepted ADR-$number index entry" $indexPath
}
foreach ($adrRel in @(
    'Docs/Architecture/Decisions/0029-platform-runtime-module-and-composition-launcher.md',
    'Docs/Architecture/Decisions/0030-engine-owned-core-math-and-right-handed-convention.md',
    'Docs/Architecture/Decisions/0031-scene-resource-render-backend-and-filament.md',
    'Docs/Architecture/Decisions/0032-filament-material-pipeline-and-derived-build-cache.md'
)) {
    $adrContent = Read-RepositoryFile $adrRel
    Require-Pattern $adrContent '(?m)^- Status:\s*Accepted\s*$' 'Accepted status' $adrRel
}

# 3. Core/Public/Math.h owns JetEngine::Math with 0 external dependencies (Constitution III, ADR-0030)
$mathHeaderContent = Read-RepositoryFile $mathHeader
if ($mathHeaderContent) {
    $codeOnly = [Text.RegularExpressions.Regex]::Replace($mathHeaderContent, '/\*.*?\*/', '', [Text.RegularExpressions.RegexOptions]::Singleline)
    $codeOnly = [Text.RegularExpressions.Regex]::Replace($codeOnly, '//.*$', '', [Text.RegularExpressions.RegexOptions]::Multiline)
    foreach ($match in [Text.RegularExpressions.Regex]::Matches($codeOnly, '(?im)^\s*#\s*include\s*(?<Delim>[<"])(?<Target>[^>"]+)[>"]')) {
        $delim = $match.Groups['Delim'].Value
        $target = $match.Groups['Target'].Value.Replace('\', '/')
        if ($delim -eq '"' -or $target -match '(?i)(?:Common_3|TheForge|filament|backend|utils|vulkan|windows|android|jni|d3d)') {
            $violations.Add("$mathHeader must depend only on pure C++ STL headers (0 external dependencies); found include '$target'")
        }
    }
    Require-Literal $mathHeaderContent 'namespace JetEngine::Math' $mathHeader
    Require-Literal $mathHeaderContent 'static_assert(sizeof(Mat4) == 64' $mathHeader
}

# 4. Pinned Filament revision manifest exists and TheForge submodule is absent
$filamentPinPath = 'Engine/Foundation/Revisions/filament.psd1'
$filamentPinContent = Read-RepositoryFile $filamentPinPath
Require-Literal $filamentPinContent 'ExpectedNdkRevision' $filamentPinPath
Require-Literal $filamentPinContent 'FILAMENT_SUPPORTS_VULKAN=ON' $filamentPinPath
if (Test-Path -LiteralPath (Join-Path $repoRoot 'Engine/Foundation/TheForge')) {
    $violations.Add('Engine/Foundation/TheForge must remain absent under Constitution 5.0.0.')
}

if ($violations.Count -gt 0) {
    $violations | ForEach-Object { Write-Error $_ }
    exit 1
}

Write-Host 'Foundation governance validation passed: RULES.md, AGENTS.md, ADR-0029..0032, pure C++ Core/Math.h, and Filament pin agree.'
