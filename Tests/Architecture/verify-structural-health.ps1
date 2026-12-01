[CmdletBinding()]
param(
    [int]$MaxCppLines = 1200,
    [int]$MaxHeaderLines = 350,
    [int]$MaxFunctionLines = 180,
    [int]$MaxInterfaceVirtuals = 15,
    [int]$MaxFriendsPerHeader = 3,
    [int]$MaxPublicIncludes = 12
)

Set-StrictMode -Version 3.0
$ErrorActionPreference = 'Stop'

$repoRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))

# Scan production C++ source only (exclude Tests, ThirdParty, generated dirs)
$scanRoots = @(
    (Join-Path $repoRoot 'Engine\Source'),
    (Join-Path $repoRoot 'Framework\Source'),
    (Join-Path $repoRoot 'Projects')
)

$excludedPathRegex = '(?i)[\\/](?:Tests|ThirdParty|External|Build|Binaries|Intermediate|DerivedData|Saved|Captures|Content|SourceAssets|Config|Tools)[\\/]'

$cppFiles = [System.Collections.Generic.List[IO.FileInfo]]::new()
$headerFiles = [System.Collections.Generic.List[IO.FileInfo]]::new()

foreach ($root in $scanRoots) {
    if (-not (Test-Path -LiteralPath $root)) { continue }
    $items = Get-ChildItem -LiteralPath $root -Recurse -File -Include '*.cpp', '*.h', '*.hpp' -ErrorAction SilentlyContinue
    foreach ($f in $items) {
        if ($f.FullName -match $excludedPathRegex) { continue }
        if ($f.Extension -eq '.cpp') {
            $cppFiles.Add($f)
        } else {
            $headerFiles.Add($f)
        }
    }
}

function Get-RelPath([string]$fullPath) {
    $rel = $fullPath.Substring($repoRoot.Length).TrimStart('\', '/')
    return ($rel -replace '\\', '/')
}

$couplingWarnings = [System.Collections.Generic.List[object]]::new()
$sizeWarnings = [System.Collections.Generic.List[object]]::new()

# ---------------------------------------------------------------------------
# 1. Header checks: Public #include fan-out, Interface virtual width, friend count, header LOC
# ---------------------------------------------------------------------------
foreach ($h in $headerFiles) {
    $rel = Get-RelPath $h.FullName
    $lines = [IO.File]::ReadAllLines($h.FullName)
    $lineCount = $lines.Length

    # Advisory header size
    if ($lineCount -gt $MaxHeaderLines) {
        $sizeWarnings.Add([pscustomobject]@{
            Category = 'HeaderLOC'
            Location = "${rel}:1"
            Detail   = "$lineCount LOC (advisory > $MaxHeaderLines)"
        })
    }

    # Public header #include fan-out
    $isPublic = ($rel -match '(^|/)Public/')
    if ($isPublic) {
        $incCount = 0
        foreach ($line in $lines) {
            if ($line -match '^\s*#include\b') { $incCount++ }
        }
        if ($incCount -gt $MaxPublicIncludes) {
            $couplingWarnings.Add([pscustomobject]@{
                Category = 'PublicIncludeFanOut'
                Location = "${rel}:1"
                Detail   = "$incCount #includes (> $MaxPublicIncludes)"
            })
        }
    }

    # Class-level checks: friend count & public I* interface virtual width
    $inClass = $false
    $className = ''
    $classStartLine = 0
    $classDepth = 0
    $braceDepth = 0
    $friendCount = 0
    $virtualCount = 0
    $isPublicInterface = $false

    for ($i = 0; $i -lt $lineCount; $i++) {
        $raw = $lines[$i]
        # Strip // line comment for lightweight structural scanning
        $code = $raw -replace '//.*$', ''

        if (-not $inClass -and $code -match '^\s*(?:class|struct)\s+(?:[A-Z][A-Z0-9_]*_API\s+)?([A-Za-z_][A-Za-z0-9_]*)\b[^;]*\{') {
            $inClass = $true
            $className = $Matches[1]
            $classStartLine = $i + 1
            $classDepth = $braceDepth + 1
            $friendCount = 0
            $virtualCount = 0
            $isPublicInterface = ($isPublic -and ($className -cmatch '^I[A-Z]'))
        } elseif (-not $inClass -and $code -match '^\s*(?:class|struct)\s+(?:[A-Z][A-Z0-9_]*_API\s+)?([A-Za-z_][A-Za-z0-9_]*)\b(?![^;]*;)') {
            # Opening brace on a following line
            $nextIdx = $i + 1
            while ($nextIdx -lt $lineCount -and $nextIdx -le ($i + 4)) {
                $nextCode = $lines[$nextIdx] -replace '//.*$', ''
                if ($nextCode -match '\{') {
                    $inClass = $true
                    $className = $Matches[1]
                    $classStartLine = $i + 1
                    $classDepth = $braceDepth + 1
                    $friendCount = 0
                    $virtualCount = 0
                    $isPublicInterface = ($isPublic -and ($className -cmatch '^I[A-Z]'))
                    break
                }
                if ($nextCode -match ';') { break }
                $nextIdx++
            }
        }

        $opens = ([regex]::Matches($code, '\{')).Count
        $closes = ([regex]::Matches($code, '\}')).Count

        if ($inClass -and $braceDepth -le $classDepth) {
            if ($code -match '^\s*friend\b') {
                $friendCount++
            }
            if ($isPublicInterface -and $code -match '\bvirtual\b' -and $code -notmatch "~\s*$([regex]::Escape($className))\b") {
                $virtualCount++
            }
        }

        $braceDepth += ($opens - $closes)
        if ($braceDepth -lt 0) { $braceDepth = 0 }

        if ($inClass -and $braceDepth -lt $classDepth -and $closes -gt 0) {
            if ($friendCount -gt $MaxFriendsPerHeader) {
                $couplingWarnings.Add([pscustomobject]@{
                    Category = 'FriendSpiderweb'
                    Location = "${rel}:${classStartLine}"
                    Detail   = "$className has $friendCount friend declarations (> $MaxFriendsPerHeader)"
                })
            }
            if ($isPublicInterface -and $virtualCount -gt $MaxInterfaceVirtuals) {
                $couplingWarnings.Add([pscustomobject]@{
                    Category = 'FatInterface'
                    Location = "${rel}:${classStartLine}"
                    Detail   = "$className has $virtualCount virtual methods (> $MaxInterfaceVirtuals)"
                })
            }
            $inClass = $false
        }
    }
}

# ---------------------------------------------------------------------------
# 2. CPP checks: Advisory file LOC & long function bodies
# ---------------------------------------------------------------------------
foreach ($c in $cppFiles) {
    $rel = Get-RelPath $c.FullName
    $lines = [IO.File]::ReadAllLines($c.FullName)
    $lineCount = $lines.Length

    if ($lineCount -gt $MaxCppLines) {
        $sizeWarnings.Add([pscustomobject]@{
            Category = 'CppLOC'
            Location = "${rel}:1"
            Detail   = "$lineCount LOC (advisory > $MaxCppLines)"
        })
    }

    # Track top-level/namespace-level function bodies via brace depth
    $braceDepth = 0
    $inFunc = $false
    $funcDepth = 0
    $funcStart = 0
    $funcSig = ''
    $inBlockComment = $false

    for ($i = 0; $i -lt $lineCount; $i++) {
        $line = $lines[$i]
        if ($inBlockComment) {
            if ($line -match '\*/') {
                $line = $line -replace '^.*?\*/', ''
                $inBlockComment = $false
            } else {
                continue
            }
        }
        $line = $line -replace '/\*.*?\*/', ''
        if ($line -match '/\*') {
            $line = $line -replace '/\*.*$', ''
            $inBlockComment = $true
        }
        $code = ($line -replace '//.*$', '') -replace '"(?:\\.|[^"\\])*"', '""'

        $opens = ([regex]::Matches($code, '\{')).Count
        $closes = ([regex]::Matches($code, '\}')).Count

        if (-not $inFunc -and $opens -gt 0 -and $code -notmatch '^\s*(?:namespace|class|struct|enum|extern)\b') {
            # Heuristic: check current or previous 2 lines for a function signature with ')'
            $sigWindow = $code
            if ($i -ge 1) { $sigWindow = (($lines[$i - 1] -replace '//.*$', '') + ' ' + $sigWindow) }
            if ($sigWindow -match '\)\s*(?:const\b|noexcept\b|override\b|final\b|\s|->[^\{]+|:[^\{]+)*\{') {
                if ($sigWindow -notmatch '^\s*(?:if|for|while|switch|catch)\s*\(') {
                    $inFunc = $true
                    $funcDepth = $braceDepth + 1
                    $funcStart = $i + 1
                    $funcSig = ($sigWindow.Trim() -replace '\s+', ' ')
                    if ($funcSig.Length -gt 72) { $funcSig = $funcSig.Substring(0, 72) + '...' }
                }
            }
        }

        $braceDepth += ($opens - $closes)
        if ($braceDepth -lt 0) { $braceDepth = 0 }

        if ($inFunc -and $braceDepth -lt $funcDepth) {
            $funcLen = ($i + 1) - $funcStart + 1
            if ($funcLen -gt $MaxFunctionLines) {
                $sizeWarnings.Add([pscustomobject]@{
                    Category = 'FunctionLOC'
                    Location = "${rel}:${funcStart}-$($i + 1)"
                    Detail   = "$funcLen LOC (advisory > $MaxFunctionLines): $funcSig"
                })
            }
            $inFunc = $false
        }
    }
}

# ---------------------------------------------------------------------------
# 3. Coordinator Concrete-Type Coupling Check (OCP smell)
# ---------------------------------------------------------------------------
$coordinatorFiles = @(
    'Engine/Source/Runtime/World/Public/World.h',
    'Engine/Source/Runtime/World/Private/World.cpp',
    'Engine/Source/Runtime/EngineRuntime/Public/EngineRuntime.h',
    'Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp',
    'Engine/Source/Runtime/Asset/Public/AssetSessionService.h',
    'Engine/Source/Runtime/Asset/Private/AssetSessionService.cpp',
    'Framework/Source/GameFramework/Private/PlayWorldState.h',
    'Framework/Source/GameFramework/Private/PlayWorldState.cpp',
    'Framework/Source/GameFramework/Private/PlayComponentDispatcher.h',
    'Framework/Source/GameFramework/Private/PlayComponentDispatcher.cpp'
)

$concreteLeafTypes = @(
    'StaticMeshComponent',
    'CameraComponent',
    'DirectionalLightComponent',
    'PointLightComponent',
    'SpotLightComponent',
    'SkyLightComponent',
    'AudioSourceComponent',
    'RigidBodyComponent',
    'SkeletalMeshComponent'
)
$leafRegex = '\b(' + ($concreteLeafTypes -join '|') + ')\b'

foreach ($relCoord in $coordinatorFiles) {
    $absCoord = Join-Path $repoRoot ($relCoord -replace '/', '\')
    if (-not (Test-Path -LiteralPath $absCoord)) { continue }
    $lines = [IO.File]::ReadAllLines($absCoord)
    $found = [System.Collections.Generic.HashSet[string]]::new()
    $firstLine = 0
    for ($i = 0; $i -lt $lines.Length; $i++) {
        $code = $lines[$i] -replace '//.*$', ''
        foreach ($m in [regex]::Matches($code, $leafRegex)) {
            [void]$found.Add($m.Groups[1].Value)
            if ($firstLine -eq 0) { $firstLine = $i + 1 }
        }
    }
    if ($found.Count -gt 0) {
        $typeList = (($found | Sort-Object) -join ', ')
        $couplingWarnings.Add([pscustomobject]@{
            Category = 'CoordinatorCoupling'
            Location = "${relCoord}:${firstLine}"
            Detail   = "References concrete leaf component type(s): $typeList"
        })
    }
}

# ---------------------------------------------------------------------------
# Report (Warning-Only: always exits 0)
# ---------------------------------------------------------------------------
if ($couplingWarnings.Count -gt 0) {
    Write-Output ''
    Write-Output ("[WARN] Structural Coupling Signals ({0}) — High-priority OCP/ISP/Encapsulation smells:" -f $couplingWarnings.Count)
    foreach ($w in $couplingWarnings) {
        Write-Output ("  [WARN][{0}] {1} -- {2}" -f $w.Category, $w.Location, $w.Detail)
    }
}

if ($sizeWarnings.Count -gt 0) {
    Write-Output ''
    Write-Output ("[WARN] Advisory Size Signals ({0}) — Review for SRP (do not artificially shatter cohesive flows):" -f $sizeWarnings.Count)
    foreach ($w in $sizeWarnings) {
        Write-Output ("  [WARN][{0}] {1} -- {2}" -f $w.Category, $w.Location, $w.Detail)
    }
}

Write-Output ''
Write-Output ("Structural Health (Warning-Only): {0} coupling warning(s), {1} advisory size warning(s). Scanned {2} .cpp + {3} .h production files." -f `
    $couplingWarnings.Count, $sizeWarnings.Count, $cppFiles.Count, $headerFiles.Count)

exit 0
