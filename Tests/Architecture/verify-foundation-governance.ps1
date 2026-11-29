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

function Get-DecisionBodyHash {
    param([Parameter(Mandatory = $true)][string]$Content)
    $normalized = $Content.Replace("`r`n", "`n").Replace("`r", "`n")
    $contextIndex = $normalized.IndexOf('## Context', [StringComparison]::Ordinal)
    if ($contextIndex -lt 0) { return '' }
    $body = $normalized.Substring($contextIndex).TrimEnd() + "`n"
    $sha = [Security.Cryptography.SHA256]::Create()
    try {
        $bytes = [Text.Encoding]::UTF8.GetBytes($body)
        return ([BitConverter]::ToString($sha.ComputeHash($bytes))).Replace('-', '').ToLowerInvariant()
    } finally {
        $sha.Dispose()
    }
}

$gateway = 'Engine/Source/Runtime/Core/Public/Math.h'
$legacyMathHeader = 'Common_3/Utilities/Math/MathTypes.h'

# 1. Constitution 5.0.0 & verbatim preserved 3.0.0 / 4.0.0 approval histories
$constitutionPath = '.specify/memory/constitution.md'
$constitution = Read-RepositoryFile $constitutionPath
foreach ($literal in @(
    'Sync Impact Report',
    'Motivation:',
    'Affected principles',
    'Compatibility impact',
    'Migration plan',
    'Required authoritative-architecture updates',
    '**Version**: 5.0.0',
    '**Last Amended**: 2026-11-20',
    $gateway,
    $legacyMathHeader,
    'Common_3/Utilities/Interfaces/IFileSystem.h',
    'Engine/Source/Runtime/FilamentBackend/Private/**',
    'Engine/Source/Runtime/Platform/Private/**'
)) {
    Require-Literal $constitution $literal $constitutionPath
}
if ($constitution -match 'NON-AUTHORITATIVE|DO NOT MERGE|Awaiting affected-owner approval|\| Pending \|') {
    $violations.Add("$constitutionPath still contains a proposal-only or pending governance marker")
}

$v3Approvals = [regex]::Matches(
    $constitution,
    '(?m)^\|[^\r\n]+\|\s*Codex task requester\s*\|\s*2026-08-06\s*\|[^\r\n]*`approve`[^\r\n]*\|$'
)
if ($v3Approvals.Count -ne 8) {
    $violations.Add("$constitutionPath must preserve eight 3.0.0 approval rows; found $($v3Approvals.Count)")
}
$v4Approvals = [regex]::Matches(
    $constitution,
    '(?m)^\|[^\r\n]+\|\s*Repository owner / task requester\s*\|\s*2026-10-31\s*\|[^\r\n]+\|$'
)
if ($v4Approvals.Count -ne 5) {
    $violations.Add("$constitutionPath must preserve five 4.0.0 cooked-byte approval rows; found $($v4Approvals.Count)")
}
$v5Approvals = [regex]::Matches(
    $constitution,
    '(?m)^\|[^\r\n]+\|\s*Repository owner / task requester\s*\|\s*2026-11-20\s*\|[^\r\n]+\|$'
)
if ($v5Approvals.Count -ne 8) {
    $violations.Add("$constitutionPath must record eight 5.0.0 approval rows; found $($v5Approvals.Count)")
}

# 2. Accepted proposals 0001 and 0002
$amendment1Path = '.specify/memory/proposals/0001-cooked-content-byte-source.md'
$amendment1 = Read-RepositoryFile $amendment1Path
Require-Pattern $amendment1 '(?m)^- Status:\s*Accepted on 2026-10-31;' 'accepted 4.0.0 amendment' $amendment1Path
Require-Literal $amendment1 'Constitution 4.0.0' $amendment1Path

$amendment2Path = '.specify/memory/proposals/0002-filament-platform-core-math.md'
$amendment2 = Read-RepositoryFile $amendment2Path
Require-Pattern $amendment2 '(?m)^- Status:\s*Accepted on 2026-11-20;' 'accepted 5.0.0 amendment' $amendment2Path
Require-Literal $amendment2 'Constitution 5.0.0' $amendment2Path

# 3. Historical ADR bodies remain semantically unaltered
$lineageHashes = [ordered]@{
    'Docs/Architecture/Decisions/0002-isolate-the-forge-behind-a-backend.md' = 'daaa4fb037b8bed4fb7497b29883fd94819f5e9d5df11269ba7f357179cc927c'
    'Docs/Architecture/Decisions/0004-use-foundation-application-host.md' = '449532714203c6f80f4af1b0e4dd2cff4236605baac6ae703cddf2022c1baf70'
    'Docs/Architecture/Decisions/0005-foundation-android-host.md' = 'eeec28e0a4e01b75461feb4cd835b1032a4728dd8394c13f06c89ab990fdd274'
}
foreach ($lineage in $lineageHashes.GetEnumerator()) {
    $content = Read-RepositoryFile $lineage.Key
    $actualHash = Get-DecisionBodyHash $content
    if ($actualHash -ne $lineage.Value) {
        $violations.Add("$($lineage.Key) accepted decision body changed; expected $($lineage.Value), found $actualHash")
    }
}

# 4. Accepted ADR-0029..0032 and index lineage
$indexPath = 'Docs/Architecture/Decisions/README.md'
$index = Read-RepositoryFile $indexPath
Require-Pattern $index '\[0006\][^\r\n]+\|\s*Accepted;[^\r\n]+0030' 'accepted ADR-0006 index entry with ADR-0030 supersession' $indexPath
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

# 5. Core/Public/Math.h owns JetEngine::Math with 0 external dependencies (Constitution III, ADR-0030)
$mathHeaderContent = Read-RepositoryFile $gateway
if ($mathHeaderContent) {
    $codeOnly = [Text.RegularExpressions.Regex]::Replace($mathHeaderContent, '/\*.*?\*/', '', [Text.RegularExpressions.RegexOptions]::Singleline)
    $codeOnly = [Text.RegularExpressions.Regex]::Replace($codeOnly, '//.*$', '', [Text.RegularExpressions.RegexOptions]::Multiline)
    foreach ($match in [Text.RegularExpressions.Regex]::Matches($codeOnly, '(?im)^\s*#\s*include\s*(?<Delim>[<"])(?<Target>[^>"]+)[>"]')) {
        $delim = $match.Groups['Delim'].Value
        $target = $match.Groups['Target'].Value.Replace('\', '/')
        if ($delim -eq '"' -or $target -match '(?i)(?:Common_3|TheForge|filament|backend|utils|vulkan|windows|android|jni|d3d)') {
            $violations.Add("$gateway must depend only on pure C++ STL headers (0 external dependencies); found include '$target'")
        }
    }
    Require-Literal $mathHeaderContent 'namespace JetEngine::Math' $gateway
    Require-Literal $mathHeaderContent 'static_assert(sizeof(Mat4) == 64' $gateway
}

# 6. Pinned Filament revision manifest exists and TheForge submodule is absent
$filamentPinPath = 'Engine/Foundation/Revisions/filament.psd1'
$filamentPinContent = Read-RepositoryFile $filamentPinPath
Require-Literal $filamentPinContent 'ExpectedNdkRevision' $filamentPinPath
Require-Literal $filamentPinContent 'FILAMENT_SUPPORTS_VULKAN=ON' $filamentPinPath
if (Test-Path -LiteralPath (Join-Path $repoRoot 'Engine/Foundation/TheForge')) {
    $violations.Add('Engine/Foundation/TheForge must be completely removed at M6.2/M6.3.')
}

if ($violations.Count -gt 0) {
    $violations | ForEach-Object { Write-Error $_ }
    exit 1
}

Write-Host 'Foundation governance validation passed: Constitution 5.0.0, preserved 3.0.0 & 4.0.0 histories, ADR-0029..0032, pure C++ Core/Math.h, and Filament pin agree.'
