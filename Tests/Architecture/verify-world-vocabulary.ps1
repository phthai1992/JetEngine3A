[CmdletBinding()]
param(
    [string]$FixtureRoot,
    [switch]$RunFixtureTests
)

# Fails if the Engine ObjectRuntime, World, RenderCore, or Renderer module
# introduces the reserved gameplay vocabulary. ADR-0007 and ADR-0008 both
# describe this ban as enforced validation for World; ADR-0009 extends it to
# the render modules -- RenderCore and Renderer consume extracted snapshot
# data and must not grow a gameplay viewpoint concept of their own; ADR-0011
# extends it to ObjectRuntime, which supplies identity and class-level type
# and must stay free of what a type *means* in a game.
#
# Gameplay semantics -- actor, pawn, controller, game mode, camera -- belong to
# Framework/Source/GameFramework, which depends downward on World's public
# contract. World owns identity, lifecycle phase, time, and entity/transform
# storage, and nothing that interprets what an entity *means* in a game.
#
# Follows the conventions of verify-foundation-boundary.ps1: same parameter
# shape, same fixture-driven self-test, same violation-list-then-exit-1 flow.

$ErrorActionPreference = 'Stop'
$repoRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
# The production scan roots. A fixture invocation replaces the whole list
# with the one fixture directory; the multi-root fixtures under
# fixtures/world-vocabulary/roots-* mimic this layout so the self-test proves
# each production root is genuinely visited rather than trusting this list.
$moduleRoots = @(
    'Engine\Source\Runtime\ObjectRuntime'
    'Engine\Source\Runtime\World'
    'Engine\Source\Runtime\RenderCore'
    'Engine\Source\Runtime\Renderer'
)
$scanRoots = if ($FixtureRoot) {
    $fixtureFull = [System.IO.Path]::GetFullPath($FixtureRoot)
    $fixtureModuleDirectories = @($moduleRoots | ForEach-Object {
        [System.IO.Path]::GetFullPath((Join-Path $fixtureFull $_))
    } | Where-Object { Test-Path -LiteralPath $_ -PathType Container })
    if ($fixtureModuleDirectories.Count) {
        # A repo-shaped fixture: scan it exactly as the production list does.
        $fixtureModuleDirectories
    } else {
        @($fixtureFull)
    }
} else {
    @($moduleRoots | ForEach-Object { [System.IO.Path]::GetFullPath((Join-Path $repoRoot $_)) })
}
$violations = [System.Collections.Generic.List[string]]::new()
$extensions = @('.h','.hpp','.c','.cc','.cpp','.cxx','.md')

# Word-boundary patterns. 'GameMode' and 'game mode' are both spellings of the
# same banned concept, so the pattern accepts an optional separator. Plural and
# possessive forms are covered by allowing a trailing 's.
$reservedWords = @{
    'actor' = 'actor'; 'actors' = 'actor'
    'pawn' = 'pawn'; 'pawns' = 'pawn'
    'controller' = 'controller'; 'controllers' = 'controller'
    'camera' = 'camera'; 'cameras' = 'camera'
}
# Two-token concept: GameMode, "game mode", game_mode and gameModes all split
# to an adjacent 'game' + 'mode' pair.
$reservedPairs = @(
    @{ First = 'game'; Second = 'mode'; Name = 'game mode' }
)

# Splits a line into lowercase word tokens, breaking on any non-alphanumeric
# character and at case transitions. `activeCameraIndex` becomes
# active/camera/index; `GAME_MODE` becomes game/mode; `refactor` stays one
# token, so it never collides with `actor`.
function Get-IdentifierTokens([string]$Line) {
    $tokens = [System.Collections.Generic.List[string]]::new()
    foreach ($raw in [regex]::Split($Line, '[^A-Za-z0-9]+')) {
        if (-not $raw) { continue }
        $split = [regex]::Replace($raw, '(?<=[a-z0-9])(?=[A-Z])', ' ')
        $split = [regex]::Replace($split, '(?<=[A-Z])(?=[A-Z][a-z])', ' ')
        foreach ($part in $split.Split(' ')) {
            if ($part) { [void]$tokens.Add($part.ToLowerInvariant()) }
        }
    }
    return $tokens
}

if ($RunFixtureTests) {
    $fixtureBase = Join-Path $PSScriptRoot 'fixtures\world-vocabulary'
    foreach ($valid in @('valid', 'valid-ban-statement', 'valid-genuine-ban')) {
        & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $PSCommandPath `
            -FixtureRoot (Join-Path $fixtureBase $valid)
        if ($LASTEXITCODE -ne 0) { throw "The valid fixture '$valid' was rejected." }
    }
    # Repo-shaped fixtures: a violation planted beneath each production scan
    # root proves that root is genuinely visited (T039). The valid one proves
    # the multi-root walk itself passes clean content.
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $PSCommandPath `
        -FixtureRoot (Join-Path $fixtureBase 'roots-valid')
    if ($LASTEXITCODE -ne 0) { throw "The valid fixture 'roots-valid' was rejected." }
    foreach ($invalid in @(
        'invalid-actor-type',
        'invalid-camera-member',
        'invalid-controller-parameter',
        'invalid-game-mode-comment',
        'invalid-negated-trailing-comment',
        'invalid-negated-code',
        'roots-invalid-objectruntime',
        'roots-invalid-world',
        'roots-invalid-rendercore',
        'roots-invalid-renderer'
    )) {
        $savedErrorActionPreference = $ErrorActionPreference
        $ErrorActionPreference = 'Continue'
        & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $PSCommandPath `
            -FixtureRoot (Join-Path $fixtureBase $invalid) 2>$null
        $fixtureExitCode = $LASTEXITCODE
        $ErrorActionPreference = $savedErrorActionPreference
        if ($fixtureExitCode -eq 0) { throw "The forbidden fixture '$invalid' was not rejected." }
    }
    Write-Host 'World vocabulary fixture tests passed.'
}

$files = [System.Collections.Generic.List[System.IO.FileInfo]]::new()
foreach ($scanRoot in $scanRoots) {
    if (-not (Test-Path -LiteralPath $scanRoot -PathType Container)) {
        Write-Error "Module scan root does not exist: $scanRoot"
        exit 1
    }
    $rootFiles = @(Get-ChildItem -LiteralPath $scanRoot -Recurse -File | Where-Object {
        $extensions -contains $_.Extension.ToLowerInvariant() -and
        ($FixtureRoot -or $_.FullName -notmatch '[\\/]Tests[\\/]Architecture[\\/]fixtures[\\/]')
    })
    if ($rootFiles.Count -eq 0) {
        Write-Error "No source or documentation files were found beneath $scanRoot; the scan would pass vacuously."
        exit 1
    }
    foreach ($file in $rootFiles) { [void]$files.Add($file) }
}

# A line that *states* the prohibition is not a line that introduces the
# vocabulary. Without this, the module's own README and the class comment on
# World -- both of which name the banned words in order to forbid them -- would
# fail the very rule they document, and the honest fix would be to delete the
# documentation.
#
# The marker must appear on the SAME line as the reserved word. That is a
# deliberate limit, not an oversight: looking at neighbouring lines would let
# any violation hide behind an unrelated negated sentence above it. The cost is
# that a ban statement has to be written on one line; the module's README and
# World.h already are.
$negationPattern = '(?i)\b(?:no|not|never|non|none|without|nothing|forbidden|forbids?|prohibit(?:s|ed)?|ban(?:s|ned)?|reserved|must\s+not|may\s+not|cannot|excludes?|exclud(?:ing|ed)|remain[s]?\s+in|belongs?\s+(?:to|in)|stay[s]?\s+in|outside|rejects?)\b'

function Test-IsBanStatement([string]$Line) {
    return [regex]::IsMatch($Line, $negationPattern)
}

foreach ($file in $files) {
    $path = [System.IO.Path]::GetFullPath($file.FullName)
    $lines = [System.IO.File]::ReadAllLines($path)
    $inBlockComment = $false
    for ($index = 0; $index -lt $lines.Length; ++$index) {
        $line = $lines[$index]
        if (-not $line) { continue }
        # Code cannot inherit a comment's ban exemption. Respect quoted strings
        # while separating comments, including a block continued across lines.
        $parts = @()
        if ($file.Extension -eq '.md') {
            $parts = @(@{ Text=$line; Documentation=$true })
        } else {
            $code = [Text.StringBuilder]::new()
            $comment = [Text.StringBuilder]::new()
            $quote = [char]0
            for ($pos = 0; $pos -lt $line.Length; ++$pos) {
                $ch = $line[$pos]
                $next = if ($pos + 1 -lt $line.Length) { $line[$pos + 1] } else { [char]0 }
                if ($inBlockComment) {
                    if ($ch -eq '*' -and $next -eq '/') {
                        $inBlockComment = $false; ++$pos
                        $parts += @{ Text=$comment.ToString(); Documentation=$true }
                        [void]$comment.Clear()
                    } else { [void]$comment.Append($ch) }
                } elseif ($quote -ne [char]0) {
                    [void]$code.Append($ch)
                    if ($ch -eq '\' -and $next -ne [char]0) {
                        [void]$code.Append($next); ++$pos
                    } elseif ($ch -eq $quote) { $quote = [char]0 }
                } elseif ($ch -eq '/' -and $next -eq '/') {
                    $parts += @{ Text=$line.Substring($pos + 2); Documentation=$true }
                    break
                } elseif ($ch -eq '/' -and $next -eq '*') {
                    $inBlockComment = $true; ++$pos
                    [void]$code.Append(' ')
                } else {
                    [void]$code.Append($ch)
                    if ($ch -eq '"' -or $ch -eq "'") { $quote = $ch }
                }
            }
            $parts += @{ Text=$code.ToString(); Documentation=$false }
            if ($comment.Length) { $parts += @{ Text=$comment.ToString(); Documentation=$true } }
        }
        foreach ($part in $parts) {
        $line = $part.Text
        $tokens = @(Get-IdentifierTokens $line)
        if ($tokens.Count -eq 0) { continue }

        $found = [System.Collections.Generic.List[string]]::new()
        foreach ($token in $tokens) {
            if ($reservedWords.ContainsKey($token) -and
                -not $found.Contains($reservedWords[$token])) {
                [void]$found.Add($reservedWords[$token])
            }
        }
        foreach ($pair in $reservedPairs) {
            for ($position = 0; $position -lt ($tokens.Count - 1); ++$position) {
                if ($tokens[$position] -eq $pair.First -and
                    ($tokens[$position + 1] -eq $pair.Second -or
                     $tokens[$position + 1] -eq ($pair.Second + 's'))) {
                    if (-not $found.Contains($pair.Name)) { [void]$found.Add($pair.Name) }
                    break
                }
            }
        }
        if ($found.Count -eq 0) { continue }
        if ($part.Documentation -and (Test-IsBanStatement $line)) { continue }
        foreach ($reserved in $found) {
            $violations.Add(
                ("Reserved gameplay vocabulary '{0}' in an Engine render/world module: {1}:{2}: {3}" -f `
                    $reserved, $path, ($index + 1), $line.Trim()))
        }
        }
    }
}

if ($violations.Count) {
    $violations | ForEach-Object { Write-Error $_ }
    exit 1
}
Write-Host "Gameplay-vocabulary validation passed for $($scanRoots.Count) module root(s) ($($files.Count) files)."
# Explicit: the fixture self-test spawns child powershell.exe processes whose
# non-zero exits would otherwise remain in $LASTEXITCODE and make a passing run
# look like a failure to the caller.
exit 0
