[CmdletBinding()]
param(
    [string]$OutputDirectory,
    [ValidateSet('Windows','Android')][string]$Platform = 'Windows'
)
$ErrorActionPreference = 'Stop'
$repo = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
if (-not $OutputDirectory) {
    $OutputDirectory = Join-Path $repo ('Saved/Validation/mesh-model-cooker-' + [guid]::NewGuid().ToString('N'))
}
$OutputDirectory = [IO.Path]::GetFullPath($OutputDirectory)
if (-not $OutputDirectory.StartsWith($repo + [IO.Path]::DirectorySeparatorChar, [StringComparison]::OrdinalIgnoreCase) -or
    $OutputDirectory.Substring($repo.Length + 1) -notmatch '^(Saved|Intermediate|DerivedData)[\\/]') {
    throw '[ModelCooker.Output] ignored repository output required.'
}
if (Test-Path -LiteralPath $OutputDirectory) {
    throw '[ModelCooker.Output] use a fresh immutable output directory.'
}
New-Item -ItemType Directory -Force -Path $OutputDirectory | Out-Null

$report = @{
    SchemaVersion = 1
    Status = 'Failed'
    CookedPlatform = $Platform
    ExecutionPlatform = 'WindowsHost'
    Cases = @()
    Commands = @()
}

function Get-ArtifactRecord([string]$Path) {
    @{ Path = [IO.Path]::GetFullPath($Path); Hash = (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant() }
}

function Snapshot-Package([string]$Dir) {
    $map = [ordered]@{}
    foreach ($file in (Get-ChildItem -LiteralPath $Dir -File -Recurse | Sort-Object FullName)) {
        $rel = $file.FullName.Substring($Dir.Length + 1).Replace('\', '/')
        $map[$rel] = @{
            Hash = (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
            UtcTicks = $file.LastWriteTimeUtc.Ticks
        }
    }
    return $map
}

function Assert-PackageUnchanged([hashtable]$Before, [string]$Dir, [string]$Label, [bool]$CheckTimestamps = $true) {
    $after = Snapshot-Package $Dir
    if ($Before.Count -ne $after.Count) {
        throw "[ModelCooker.$Label] package file count mutated ($($Before.Count) -> $($after.Count))."
    }
    foreach ($k in $Before.Keys) {
        if (-not $after.Contains($k)) { throw "[ModelCooker.$Label] missing file '$k'." }
        if ($after[$k].Hash -cne $Before[$k].Hash) { throw "[ModelCooker.$Label] hash changed on '$k'." }
        if ($CheckTimestamps -and ($after[$k].UtcTicks -ne $Before[$k].UtcTicks)) { throw "[ModelCooker.$Label] timestamp changed on '$k'." }
    }
}

function Invoke-LoggedTool([string]$Tool, [string[]]$Arguments, [int]$ExpectedExit = 0) {
    $old = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
    try {
        $text = (& $Tool @Arguments 2>&1 | Out-String)
        $code = $LASTEXITCODE
    } finally { $ErrorActionPreference = $old }
    $log = Join-Path $OutputDirectory ('cmd-' + [guid]::NewGuid().ToString('N').Substring(0, 8) + '.log')
    [IO.File]::WriteAllText($log, $text)
    $report.Commands += @{ Tool = $Tool; Arguments = $Arguments; ExitCode = $code; Log = (Get-ArtifactRecord $log) }
    if (($ExpectedExit -eq 0 -and $code -ne 0) -or ($ExpectedExit -ne 0 -and $code -eq 0)) {
        throw "[ModelCooker.Command] unexpected exit $code (expected $ExpectedExit) from $Tool; log=$log`n$text"
    }
    return $text
}

try {
    $assetTool = & (Join-Path $repo 'Scripts/Build/BuildAssetCooker.ps1') -RepositoryRoot $repo
    $worldTool = & (Join-Path $repo 'Scripts/Build/BuildWorldLevelTool.ps1') -RepositoryRoot $repo

    # 1. No-flag new-level CLI must still default to schema 2; JETSCENE1 cook remains deterministic.
    $cliProbe = Join-Path $OutputDirectory 'cli-probe'
    New-Item -ItemType Directory -Force -Path $cliProbe | Out-Null
    $null = Invoke-LoggedTool $worldTool @('new-level', '--project-root', $cliProbe, '--path', 'Content/Levels/LegacyDefault.jetlevel', '--name', 'LegacyDefault')
    $cliText = [IO.File]::ReadAllText((Join-Path $cliProbe 'Content/Levels/LegacyDefault.jetlevel'))
    if ($cliText -notmatch '(?m)^version\s*=\s*2\s*$') {
        throw '[ModelCooker.LegacyCli] default new-level no-flag version changed from 2.'
    }
    $legacySrc = Join-Path $repo 'Projects/Sandbox/Content/Source/Scene.jetsrc'
    $materialPlatform = if ($Platform -eq 'Android') { 'Android' } else { 'Windows' }
    $materialRoot = Join-Path $repo "Intermediate/$materialPlatform/CompiledMaterials"
    if (-not (Test-Path (Join-Path $materialRoot 'UnlitColor.filamat'))) {
        & (Join-Path $repo 'Scripts/Build/CompileFilamentMaterials.ps1') -Platform $materialPlatform | Out-Null
        if ($LASTEXITCODE -ne 0) {
            throw "[ModelCooker] CompileFilamentMaterials.ps1 failed for $materialPlatform."
        }
    }
    $jetOutA = Join-Path $OutputDirectory 'jetscene-a'
    $jetOutB = Join-Path $OutputDirectory 'jetscene-b'
    $null = Invoke-LoggedTool $assetTool @('--source', $legacySrc, '--project', 'Sandbox', '--asset-set', 'scene', '--platform', $Platform, '--out', $jetOutA, '--material-root', $materialRoot)
    $snapJetA = Snapshot-Package $jetOutA
    $null = Invoke-LoggedTool $assetTool @('--source', $legacySrc, '--project', 'Sandbox', '--asset-set', 'scene', '--platform', $Platform, '--out', $jetOutB, '--material-root', $materialRoot)
    Assert-PackageUnchanged $snapJetA $jetOutB 'LegacyJetScene1Determinism' $false
    $report.Cases += @{ Id = 'LegacyCliAndJetScene1Freeze'; Status = 'Passed' }

    # 2..5 per-project cooker, codec-receipt, negative & recovery controls (Windows & Android)
    foreach ($project in @('Sandbox', 'ContentValidation')) {
        $checker = & (Join-Path $repo 'Scripts/Build/BuildWorldLevelTool.ps1') -RepositoryRoot $repo -Target ($project + 'LevelStreamingContentCheck')

        # 2. Default profile cook (v1/v2/v3 preserved) + pre-publish VerifyCodec + repeat determinism/timestamps.
        $defSource = Join-Path $repo "Projects/$project"
        $defCook = Join-Path $OutputDirectory ($project + '-default-cooked')
        $defReceipt = Join-Path $OutputDirectory ($project + '-default.codec-receipt.json')
        & (Join-Path $repo 'Scripts/Build/CookLevelStreamingContent.ps1') -Project $project -RepositoryRoot $repo -ProjectRoot $defSource -Platform $Platform -OutputDirectory $defCook -VerifyCodec -CodecReceiptPath $defReceipt | Out-Null
        $defSnap = Snapshot-Package $defCook
        Start-Sleep -Milliseconds 50
        & (Join-Path $repo 'Scripts/Build/CookLevelStreamingContent.ps1') -Project $project -RepositoryRoot $repo -ProjectRoot $defSource -Platform $Platform -OutputDirectory $defCook -VerifyCodec -CodecReceiptPath $defReceipt | Out-Null
        Assert-PackageUnchanged $defSnap $defCook ($project + 'DefaultRepeat')
        $defManifest = Get-Content -Raw (Join-Path $defCook 'manifest.json') | ConvertFrom-Json
        $defKind6 = @($defManifest.Assets | Where-Object { [int]$_.Kind -eq 6 })
        if ($defKind6.Count -ne 0) {
            throw "[ModelCooker.$project] default profile must remain free of ModelDocument (kind 6) assets."
        }
        $defReceiptObj = Get-Content -Raw $defReceipt | ConvertFrom-Json
        if ($defReceiptObj.GameplayConstructors -ne 0 -or $defReceiptObj.IncludeOptInModels -ne $false -or $defReceiptObj.ManifestHash -cne (Get-FileHash -LiteralPath (Join-Path $defCook 'manifest.json') -Algorithm SHA256).Hash) {
            throw "[ModelCooker.$project] default codec receipt binding invalid."
        }
        $report.Cases += @{ Id = ($project + 'DefaultProfileFreeze'); Status = 'Passed'; Assets = @($defManifest.Assets).Count; CodecReceipt = (Get-ArtifactRecord $defReceipt) }

        # 3. Unmodified Project.psd1 opt-in Model + Sectioned cook with pre-publish VerifyCodec, bound receipt, repeat timestamps & determinism!
        $optSource = Join-Path $OutputDirectory ($project + '-optin-source')
        New-Item -ItemType Directory -Force -Path $optSource | Out-Null
        foreach ($part in @('Content', 'Config', 'Project.psd1')) {
            Copy-Item -LiteralPath (Join-Path $repo "Projects/$project/$part") -Destination $optSource -Recurse -Force
        }
        $optCook = Join-Path $OutputDirectory ($project + '-optin-cooked')
        $optReceipt = Join-Path $OutputDirectory ($project + '-optin.codec-receipt.json')
        & (Join-Path $repo 'Scripts/Build/CookLevelStreamingContent.ps1') -Project $project -RepositoryRoot $repo -ProjectRoot $optSource -Platform $Platform -OutputDirectory $optCook -IncludeOptInModels -VerifyCodec -CodecReceiptPath $optReceipt | Out-Null
        $optSnap = Snapshot-Package $optCook
        Start-Sleep -Milliseconds 50
        & (Join-Path $repo 'Scripts/Build/CookLevelStreamingContent.ps1') -Project $project -RepositoryRoot $repo -ProjectRoot $optSource -Platform $Platform -OutputDirectory $optCook -IncludeOptInModels -VerifyCodec -CodecReceiptPath $optReceipt | Out-Null
        Assert-PackageUnchanged $optSnap $optCook ($project + 'OptInRepeat')

        $optManifest = Get-Content -Raw (Join-Path $optCook 'manifest.json') | ConvertFrom-Json
        $kind6Assets = @($optManifest.Assets | Where-Object { [int]$_.Kind -eq 6 })
        if ($kind6Assets.Count -lt 1 -or @($optManifest.Assets).Count -gt 64) {
            throw "[ModelCooker.$project] expected ModelDocument kind=6 asset within 64-entry catalog; count=$($kind6Assets.Count)."
        }
        $optReceiptObj = Get-Content -Raw $optReceipt | ConvertFrom-Json
        if ($optReceiptObj.GameplayConstructors -ne 0 -or $optReceiptObj.IncludeOptInModels -ne $true -or $optReceiptObj.Platform -cne $Platform -or $optReceiptObj.ManifestHash -cne (Get-FileHash -LiteralPath (Join-Path $optCook 'manifest.json') -Algorithm SHA256).Hash) {
            throw "[ModelCooker.$project] opt-in codec receipt binding mismatch."
        }
        $checkOut = Invoke-LoggedTool $checker @($optCook, '--level-roots-only')
        if ($checkOut -notmatch 'gameplayConstructors=0') {
            throw "[ModelCooker.$project] real preflight mutated gameplay constructors: $checkOut"
        }

        # Deferred corrupt cooked ModelDocument payload rejection before upload/residency:
        $corruptCook = Join-Path $OutputDirectory ($project + '-corrupt-cooked')
        Copy-Item -LiteralPath $optCook -Destination $corruptCook -Recurse -Force
        $mJec = Join-Path $corruptCook ($kind6Assets[0].Path)
        $mBytes = [IO.File]::ReadAllBytes($mJec)
        $mBytes[$mBytes.Length - 1] = $mBytes[$mBytes.Length - 1] -bxor 0xFF
        [IO.File]::WriteAllBytes($mJec, $mBytes)
        $null = Invoke-LoggedTool $checker @($corruptCook, '--level-roots-only') 1

        # 4. Stage-separated failures & capacity/shared-dep/interruption guards must preserve previous $optCook bytes & timestamps!
        $modelRel = if ($project -eq 'Sandbox') { 'Content/Models/House.jetmodel' } else { 'Content/Models/Assembly.jetmodel' }
        $modelPath = Join-Path $optSource $modelRel
        $origModelText = [IO.File]::ReadAllText($modelPath)
        $origModelMeta = [IO.File]::ReadAllText($modelPath + '.meta')
        $lvlPath = Join-Path $optSource 'Content/Levels/MeshModelEntry.jetlevel'
        $origLvlText = [IO.File]::ReadAllText($lvlPath)

        # 4a. Unknown Model semantic version 2 -> fail cleanly, previous $optCook intact!
        [IO.File]::WriteAllText($modelPath, ($origModelText -replace '(?m)^version\s*=\s*1\b', 'version = 2'))
        $failedV2 = $false
        try { & (Join-Path $repo 'Scripts/Build/CookLevelStreamingContent.ps1') -Project $project -RepositoryRoot $repo -ProjectRoot $optSource -Platform $Platform -OutputDirectory $optCook -IncludeOptInModels -VerifyCodec | Out-Null } catch { $failedV2 = $true }
        if (-not $failedV2) { throw "[ModelCooker.$project] unknown Model version 2 unexpectedly succeeded." }
        Assert-PackageUnchanged $optSnap $optCook ($project + 'PreserveOnModelV2Failure')
        [IO.File]::WriteAllText($modelPath, $origModelText)

        # 4b. Unknown Level version 5 -> fail cleanly, previous $optCook intact!
        [IO.File]::WriteAllText($lvlPath, ($origLvlText -replace '(?m)^version\s*=\s*4\b', 'version = 5'))
        $failedV5 = $false
        try { & (Join-Path $repo 'Scripts/Build/CookLevelStreamingContent.ps1') -Project $project -RepositoryRoot $repo -ProjectRoot $optSource -Platform $Platform -OutputDirectory $optCook -IncludeOptInModels -VerifyCodec | Out-Null } catch { $failedV5 = $true }
        if (-not $failedV5) { throw "[ModelCooker.$project] unknown Level version 5 unexpectedly succeeded." }
        Assert-PackageUnchanged $optSnap $optCook ($project + 'PreserveOnLevelV5Failure')
        [IO.File]::WriteAllText($lvlPath, $origLvlText)

        # 4c. Missing required metadata (.jetmodel.meta removed) -> fail cleanly, previous $optCook intact!
        Remove-Item -LiteralPath ($modelPath + '.meta')
        $failedMeta = $false
        try { & (Join-Path $repo 'Scripts/Build/CookLevelStreamingContent.ps1') -Project $project -RepositoryRoot $repo -ProjectRoot $optSource -Platform $Platform -OutputDirectory $optCook -IncludeOptInModels -VerifyCodec | Out-Null } catch { $failedMeta = $true }
        if (-not $failedMeta) { throw "[ModelCooker.$project] missing .jetmodel.meta unexpectedly succeeded." }
        Assert-PackageUnchanged $optSnap $optCook ($project + 'PreserveOnMissingMeta')
        [IO.File]::WriteAllText(($modelPath + '.meta'), $origModelMeta)

        # 4d. Interrupted cook transaction marker (.previous.tmp) -> WorldLevelTool refuses overwrite & preserves $optCook!
        $interruptedMarker = "$optCook.previous.tmp"
        New-Item -ItemType Directory -Force -Path $interruptedMarker | Out-Null
        [IO.File]::WriteAllText((Join-Path $interruptedMarker 'stale.txt'), 'preserve')
        $techTmp = Join-Path $OutputDirectory ($project + '-tech-for-interrupt')
        New-Item -ItemType Directory -Force -Path $techTmp | Out-Null
        $sceneSrc = Join-Path $optSource 'Content/Source/Scene.jetsrc'
        $null = Invoke-LoggedTool $assetTool @('--source', $sceneSrc, '--project', $project, '--asset-set', 'scene', '--platform', $Platform, '--out', $techTmp, '--material-root', $materialRoot)
        [IO.File]::WriteAllText($lvlPath, ($origLvlText + "`n# minor comment to force rewrite check`n"))
        $null = Invoke-LoggedTool $worldTool @('cook', '--project-root', $optSource, '--platform', $Platform, '--asset-manifest', (Join-Path $techTmp "$project.scene.manifest.json"), '--out', $optCook, '--include-optin-models') 2
        Assert-PackageUnchanged $optSnap $optCook ($project + 'PreserveOnInterruptedTx')
        [IO.File]::WriteAllText($lvlPath, $origLvlText)
        Remove-Item -LiteralPath $interruptedMarker -Recurse -Force

        # 4e. >64 model node cap exceeded during cook -> fail cleanly, preserve $optCook!
        $capNodes = $origModelText + "`n"
        for ($ni = 0; $ni -lt 62; ++$ni) {
            $capNodes += "[[nodes]]`nkey = 'extra_$ni'`nkind = 'scene'`nparent = 'pivot'`n[nodes.transform]`ntranslation = [0.0,0.0,0.0]`nrotation = [0.0,0.0,0.0,1.0]`nscale = [1.0,1.0,1.0]`n"
        }
        [IO.File]::WriteAllText($modelPath, $capNodes)
        $failedCap = $false
        try { & (Join-Path $repo 'Scripts/Build/CookLevelStreamingContent.ps1') -Project $project -RepositoryRoot $repo -ProjectRoot $optSource -Platform $Platform -OutputDirectory $optCook -IncludeOptInModels -VerifyCodec | Out-Null } catch { $failedCap = $true }
        if (-not $failedCap) { throw "[ModelCooker.$project] >63 model node overflow unexpectedly succeeded." }
        Assert-PackageUnchanged $optSnap $optCook ($project + 'PreserveOnCapacityOverflow')
        [IO.File]::WriteAllText($modelPath, $origModelText)

        # 4f. Conflicting shared dependency descriptor in two-pass technical catalog -> fail cleanly before publish!
        $conflictDir = Join-Path $OutputDirectory ($project + '-shared-conflict-src')
        Copy-Item -LiteralPath $optSource -Destination $conflictDir -Recurse -Force
        $wallKey = if ($project -eq 'Sandbox') { 'HouseMatWall.jetsrc' } else { 'AssemblyMatFrame.jetsrc' }
        $altSetKey = if ($project -eq 'Sandbox') { 'house_wall' } else { 'assembly_frame' }
        $wallCopyRel = "Content/Source/Conflict_$wallKey"
        $wallText = [IO.File]::ReadAllText((Join-Path $conflictDir "Content/Source/$wallKey"))
        # Keep identical AssetIds/texture/material bytes length, mutate material color byte so Key/Digest differs for same shared AssetId!
        $mutatedWallText = $wallText -replace '(?m)^color\s*=.*$', 'color = [250, 10, 10, 255]'
        if ($mutatedWallText -ceq $wallText) { $mutatedWallText = $wallText + "`n# mismatch`n" }
        [IO.File]::WriteAllText((Join-Path $conflictDir $wallCopyRel), $mutatedWallText)
        $psdPath = Join-Path $conflictDir 'Project.psd1'
        $psdText = [IO.File]::ReadAllText($psdPath)
        $psdText = $psdText -replace 'OptInModelCookSources\s*=\s*@\(\)', "OptInModelCookSources = @(@{Key='conflict_mat';Source='$wallCopyRel'})"
        [IO.File]::WriteAllText($psdPath, $psdText)
        $failedConflict = $false
        try { & (Join-Path $repo 'Scripts/Build/CookLevelStreamingContent.ps1') -Project $project -RepositoryRoot $repo -ProjectRoot $conflictDir -Platform $Platform -OutputDirectory $optCook -IncludeOptInModels -VerifyCodec | Out-Null } catch { $failedConflict = $true }
        if (-not $failedConflict) { throw "[ModelCooker.$project] conflicting shared dependency descriptor unexpectedly succeeded ($altSetKey)." }
        Assert-PackageUnchanged $optSnap $optCook ($project + 'PreserveOnSharedDepConflict')

        $report.Cases += @{
            Id = ($project + 'ModelCookerAndFailurePreservation')
            Status = 'Passed'
            CatalogCount = @($optManifest.Assets).Count
            ModelDocuments = $kind6Assets.Count
            CodecReceipt = (Get-ArtifactRecord $optReceipt)
        }
    }

    $report.Status = 'Passed'
} finally {
    [IO.File]::WriteAllText((Join-Path $OutputDirectory 'report.json'), ($report | ConvertTo-Json -Depth 12))
}
$global:LASTEXITCODE = 0
Write-Host "[PASS] mesh-model-cooker ($Platform): freeze, opt-in two-pass + codec receipts, conflicts, caps, interruption & failure-preserved packages verified."
