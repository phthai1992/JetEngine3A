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
$foundationHeader = 'Common_3/Utilities/Math/MathTypes.h'
$aliases = @('Vec2', 'Vec3', 'Vec4', 'Quaternion', 'Mat3', 'Mat4', 'MatrixTransform', 'Transform')
$forbiddenPatterns = [ordered]@{
    graphics = '\bgraphics\b'
    renderer = '\brenderer\b'
    resource = '\bresource\b'
    command = '\bcommand\b'
    swapchain = '\bswapchain\b'
    window = '\bwindow\b'
    'Android-native' = 'Android(?:-|\s+)native'
    'application-host' = 'application(?:-|\s+)host'
}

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
    $foundationHeader,
    'Engine/Source/Runtime/FilamentBackend/Private/**',
    'Engine/Source/Runtime/Platform/Private/**'
)) {
    Require-Literal $constitution $literal $constitutionPath
}
if ($constitution -match 'NON-AUTHORITATIVE|DO NOT MERGE|Awaiting affected-owner approval|\| Pending \|') {
    $violations.Add("$constitutionPath still contains a proposal-only or pending governance marker")
}
$constitutionApprovals = [regex]::Matches(
    $constitution,
    '(?m)^\|[^\r\n]+\|\s*Codex task requester\s*\|\s*2026-08-06\s*\|[^\r\n]*`approve`[^\r\n]*\|$'
)
if ($constitutionApprovals.Count -ne 8) {
    $violations.Add("$constitutionPath must record eight affected-owner approval rows; found $($constitutionApprovals.Count)")
}
# Prior 4.0.0 cooked-byte amendment and historical 3.0.0 math-gateway approvals
# must both remain preserved verbatim when versions advance.
$cookedByteApprovals = [regex]::Matches($constitution,
    '(?m)^\|[^\r\n]+\|\s*Repository owner / task requester\s*\|\s*2026-10-31\s*\|[^\r\n]+\|$')
if ($cookedByteApprovals.Count -ne 5) {
    $violations.Add("$constitutionPath must preserve five 4.0.0 cooked-byte approval rows; found $($cookedByteApprovals.Count)")
}
$currentApprovals = [regex]::Matches($constitution,
    '(?m)^\|[^\r\n]+\|\s*Repository owner / task requester\s*\|\s*2026-11-20\s*\|[^\r\n]+\|$')
if ($currentApprovals.Count -ne 8) {
    $violations.Add("$constitutionPath must record eight 5.0.0 approval rows; found $($currentApprovals.Count)")
}
Require-Literal $constitution 'Common_3/Utilities/Interfaces/IFileSystem.h' $constitutionPath
Require-Literal $constitution 'read-only' $constitutionPath
$amendmentPath = '.specify/memory/proposals/0001-cooked-content-byte-source.md'
$amendment = Read-RepositoryFile $amendmentPath
Require-Pattern $amendment '(?m)^- Status:\s*Accepted on 2026-10-31;' 'accepted 4.0.0 amendment' $amendmentPath
Require-Literal $amendment 'Constitution 4.0.0' $amendmentPath
Require-Literal $amendment 'Approval evidence:' $amendmentPath
$amendment2Path = '.specify/memory/proposals/0002-filament-platform-core-math.md'
$amendment2 = Read-RepositoryFile $amendment2Path
Require-Pattern $amendment2 '(?m)^- Status:\s*Accepted on 2026-11-20;' 'accepted 5.0.0 amendment' $amendment2Path
Require-Literal $amendment2 'Constitution 5.0.0' $amendment2Path
Require-Literal $amendment2 'Approval evidence:' $amendment2Path
foreach ($alias in $aliases) { Require-Literal $constitution $alias $constitutionPath }
foreach ($entry in $forbiddenPatterns.GetEnumerator()) {
    Require-Pattern $constitution $entry.Value $entry.Key $constitutionPath
}

$adrPath = 'Docs/Architecture/Decisions/0006-public-forge-math-gateway.md'
$adr = Read-RepositoryFile $adrPath
Require-Pattern $adr '(?m)^- Status:\s*Accepted\s*$' 'Accepted status' $adrPath
foreach ($literal in @(
    $gateway,
    $foundationHeader,
    '7443530ef7e888771f307de74b7872becfd64450',
    'translation * rotation * scale',
    'parentWorld * childLocal',
    '1e-5f',
    'Migration or removal strategy',
    'Revision compatibility and revalidation'
)) {
    Require-Literal $adr $literal $adrPath
}
$aliasMappings = [ordered]@{
    Vec2 = 'vec2'
    Vec3 = 'vec3'
    Vec4 = 'vec4'
    Quaternion = 'Quat'
    Mat3 = 'mat3'
    Mat4 = 'mat4'
    MatrixTransform = 'Transform3'
    Transform = 'AffineTransform'
}
foreach ($mapping in $aliasMappings.GetEnumerator()) {
    $pattern = '`' + [regex]::Escape($mapping.Key) + '`\s*\|\s*`::' + [regex]::Escape($mapping.Value) + '`'
    Require-Pattern $adr $pattern "exact alias mapping $($mapping.Key) -> ::$($mapping.Value)" $adrPath
}
$adrApprovals = [regex]::Matches(
    $adr,
    '(?m)^\|[^\r\n]+\|\s*Codex task requester\s*\|\s*2026-08-06\s*\|[^\r\n]*`approve`[^\r\n]*\|$'
)
if ($adrApprovals.Count -ne 8) {
    $violations.Add("$adrPath must record eight affected-owner approval rows; found $($adrApprovals.Count)")
}
foreach ($entry in $forbiddenPatterns.GetEnumerator()) {
    Require-Pattern $adr $entry.Value $entry.Key $adrPath
}

$lineageHashes = [ordered]@{
    'Docs/Architecture/Decisions/0002-isolate-the-forge-behind-a-backend.md' = 'daaa4fb037b8bed4fb7497b29883fd94819f5e9d5df11269ba7f357179cc927c'
    'Docs/Architecture/Decisions/0004-use-foundation-application-host.md' = '449532714203c6f80f4af1b0e4dd2cff4236605baac6ae703cddf2022c1baf70'
    'Docs/Architecture/Decisions/0005-foundation-android-host.md' = 'eeec28e0a4e01b75461feb4cd835b1032a4728dd8394c13f06c89ab990fdd274'
}
foreach ($lineage in $lineageHashes.GetEnumerator()) {
    $content = Read-RepositoryFile $lineage.Key
    Require-Literal $content 'ADR-0006' $lineage.Key
    Require-Literal $content $gateway $lineage.Key
    $actualHash = Get-DecisionBodyHash $content
    if ($actualHash -ne $lineage.Value) {
        $violations.Add("$($lineage.Key) accepted decision body changed; expected $($lineage.Value), found $actualHash")
    }
}

$synchronizedDocs = @(
    'Docs/Architecture/Decisions/README.md',
    'Docs/Architecture/01-architecture-overview.md',
    'Docs/Architecture/02-module-map.md',
    'Docs/Architecture/03-dependency-rules.md',
    'Engine/Foundation/README.md',
    'Engine/Source/Runtime/Core/README.md',
    'Engine/Source/Runtime/README.md',
    'Framework/README.md',
    'Tests/README.md'
)
foreach ($relativePath in $synchronizedDocs) {
    $content = Read-RepositoryFile $relativePath
    Require-Literal $content $gateway $relativePath
    Require-Literal $content $foundationHeader $relativePath
    foreach ($alias in $aliases) { Require-Literal $content $alias $relativePath }
    foreach ($entry in $forbiddenPatterns.GetEnumerator()) {
        Require-Pattern $content $entry.Value $entry.Key $relativePath
    }
}

$indexPath = 'Docs/Architecture/Decisions/README.md'
$index = Read-RepositoryFile $indexPath
Require-Pattern $index '\[0006\][^\r\n]+\|\s*Accepted;[^\r\n]+0030' 'accepted ADR-0006 index entry with ADR-0030 supersession' $indexPath
foreach ($number in @('0002', '0004', '0005')) {
    Require-Pattern $index ('\[' + $number + '\][^\r\n]+partially superseded[^\r\n]+0006') "ADR-$number partial-supersession lineage" $indexPath
}
foreach ($number in @('0029', '0030', '0031', '0032')) {
    Require-Pattern $index ('\[' + $number + '\][^\r\n]+\|\s*Accepted\b') "accepted ADR-$number index entry" $indexPath
}

if ($violations.Count -gt 0) {
    $violations | ForEach-Object { Write-Error $_ }
    exit 1
}

Write-Host 'Forge math governance validation passed: Constitution 5.0.0, preserved ADR-0006 math and 4.0.0 cooked-byte histories, accepted ADR-0029..0032 lineage, and synchronized boundary documentation agree.'
