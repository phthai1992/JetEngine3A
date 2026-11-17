[CmdletBinding()]
param(
    [string]$OutputDirectory,
    [switch]$CaptureScreenshots,
    [switch]$SkipNegative
)

$ErrorActionPreference = 'Stop'

$repoRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
if (-not $OutputDirectory) {
    $OutputDirectory = Join-Path $repoRoot ('Saved/Validation/mesh-sections-optin-' + [guid]::NewGuid().ToString('N'))
}
$OutputDirectory = [IO.Path]::GetFullPath($OutputDirectory)
$repoPrefix = $repoRoot.TrimEnd('\', '/') + [IO.Path]::DirectorySeparatorChar
if (-not $OutputDirectory.StartsWith($repoPrefix, [StringComparison]::OrdinalIgnoreCase) -or
    $OutputDirectory.Substring($repoPrefix.Length).Replace('\', '/') -notmatch '^(Saved|Intermediate|DerivedData|Captures|Build)/') {
    throw '[MeshSections.Output] ignored repository output directory required.'
}
if (Test-Path -LiteralPath (Join-Path $OutputDirectory 'report.json')) {
    throw '[MeshSections.Output] existing receipt is immutable.'
}
New-Item -ItemType Directory -Force $OutputDirectory | Out-Null

. (Join-Path $PSScriptRoot 'LevelStreamingEvidence.ps1')
. (Join-Path $repoRoot 'Tests/Validation/ValidationEvidence.ps1')

function Get-MSBuildExe {
    $cmd = Get-Command 'msbuild.exe' -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path -LiteralPath $vswhere -PathType Leaf) {
        $found = & $vswhere -products * -latest -requires Microsoft.Component.MSBuild `
            -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
        if ($found -and (Test-Path -LiteralPath $found -PathType Leaf)) { return $found }
    }
    throw '[MeshSections.Build] MSBuild.exe could not be located.'
}

function Invoke-NativeChecked([string]$Executable, [string[]]$Arguments, [string]$LogPath) {
    $old = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
        $text = (& $Executable @Arguments 2>&1 | Out-String)
        $code = $LASTEXITCODE
    } finally {
        $ErrorActionPreference = $old
    }
    if ($LogPath) { [IO.File]::WriteAllText($LogPath, $text) }
    return [pscustomobject]@{ ExitCode = $code; Output = $text }
}

function New-MergedOptInStage([string]$RepoRoot, [string]$Project, [string]$Destination) {
    if (Test-Path -LiteralPath $Destination) { Remove-Item -LiteralPath $Destination -Recurse -Force }
    New-Item -ItemType Directory -Force $Destination | Out-Null
    foreach ($part in @('Content', 'Config', 'Project.psd1')) {
        Copy-Item -LiteralPath (Join-Path $RepoRoot "Projects/$Project/$part") -Destination $Destination -Recurse -Force
    }
    $metadataPath = Join-Path $Destination 'Project.psd1'
    $data = Import-PowerShellDataFile -Path $metadataPath
    if (-not $data.OptInSectionedCookSources -or -not $data.OptInSectionedLevelRoots) {
        throw "[MeshSections.Stage] $Project Project.psd1 is missing OptInSectionedCookSources or OptInSectionedLevelRoots."
    }
    $allCook = [ordered]@{}
    foreach ($item in (@($data.LevelStreamingCookSources) + @($data.OptInSectionedCookSources))) {
        if ($item -is [hashtable] -and $item.Key -and $item.Source) {
            $allCook[[string]$item.Key] = [string]$item.Source
        }
    }
    $levelRoots = @($data.AdditionalLevelRoots) + @($data.OptInSectionedLevelRoots) | Where-Object { $_ } | Select-Object -Unique
    $text = [IO.File]::ReadAllText($metadataPath)
    $cookEntries = @($allCook.GetEnumerator() | ForEach-Object { "@{Key='$($_.Key)';Source='$($_.Value)'}" })
    $cookLiteral = "@(`r`n        " + ($cookEntries -join ",`r`n        ") + "`r`n    )"
    $rootsLiteral = '@(' + (($levelRoots | ForEach-Object { "'$_'" }) -join ',') + ')'
    $text = [regex]::Replace($text, '(?s)LevelStreamingCookSources\s*=\s*@\([^)]*\)', "LevelStreamingCookSources = $cookLiteral")
    $text = [regex]::Replace($text, '(?s)AdditionalLevelRoots\s*=\s*@\([^)]*\)', "AdditionalLevelRoots = $rootsLiteral")
    [IO.File]::WriteAllText($metadataPath, $text)

    $reloaded = Import-PowerShellDataFile -Path $metadataPath
    if (@($reloaded.AdditionalLevelRoots) -notcontains 'Content/Levels/MeshSectionsEntry.jetlevel') {
        throw "[MeshSections.Stage] Failed to merge OptInSectionedLevelRoots into $metadataPath."
    }
    if (@($reloaded.LevelStreamingCookSources).Count -ne $allCook.Count) {
        throw "[MeshSections.Stage] Failed to merge OptInSectionedCookSources into $metadataPath (expected $($allCook.Count), got $(@($reloaded.LevelStreamingCookSources).Count))."
    }

    $iniPath = Join-Path $Destination 'Config/DefaultEngine.ini'
    [IO.File]::WriteAllText($iniPath, "[Levels]`r`nGameDefaultLevel=Content/Levels/MeshSectionsEntry.jetlevel`r`nEditorStartupLevel=Content/Levels/MeshSectionsEntry.jetlevel`r`n")
}

$expected = @{
    Sandbox = @{
        EntryId = '435840de-a068-4f83-b173-22f4af7622a7'
        ShellId = '71b70d5a-30b8-49dc-bb48-97cc3c310401'
        LegacyMeshId = '71b70d5a-30b8-49dc-bb48-97cc3c300001'
        UnusedNonZeroId = '71b70d5a-30b8-49dc-bb48-97cc3c300203'
        MaterialIds = @(
            '71b70d5a-30b8-49dc-bb48-97cc3c310103',
            '71b70d5a-30b8-49dc-bb48-97cc3c310203',
            '71b70d5a-30b8-49dc-bb48-97cc3c310303'
        )
    }
    ContentValidation = @{
        EntryId = 'f0909419-44c1-45fd-bfc7-43d8ae9a3253'
        ShellId = '4f649258-f969-451e-96b9-e7b7f3110401'
        LegacyMeshId = '4f649258-f969-451e-96b9-e7b7f3100001'
        UnusedNonZeroId = '4f649258-f969-451e-96b9-e7b7f3100203'
        MaterialIds = @(
            '4f649258-f969-451e-96b9-e7b7f3110103',
            '4f649258-f969-451e-96b9-e7b7f3110203',
            '4f649258-f969-451e-96b9-e7b7f3110303'
        )
    }
}

$cookScript = Join-Path $repoRoot 'Scripts/Build/CookLevelStreamingContent.ps1'
$composeScript = Join-Path $repoRoot 'Scripts/Build/GenerateLevelStreamingComposition.ps1'
$buildCookerScript = Join-Path $repoRoot 'Scripts/Build/BuildAssetCooker.ps1'
$cases = @()

foreach ($project in @('Sandbox', 'ContentValidation')) {
    $spec = $expected[$project]
    $stage = Join-Path $OutputDirectory "stage-$project"
    New-MergedOptInStage $repoRoot $project $stage

    $checker = & $buildCookerScript -RepositoryRoot $repoRoot -Target ($project + 'LevelStreamingContentCheck')
    $platformResults = @{}
    $winShellRelative = $null
    $winLegacyRelative = $null

    foreach ($platform in @('Windows', 'Android')) {
        $cookedDir = Join-Path $OutputDirectory "cooked-$project-$platform"
        if (Test-Path -LiteralPath $cookedDir) { Remove-Item -LiteralPath $cookedDir -Recurse -Force }
        & $cookScript -Project $project -ProjectRoot $stage -RepositoryRoot $repoRoot -Platform $platform -OutputDirectory $cookedDir | Out-Null
        if ($LASTEXITCODE) { throw "[MeshSections.Cook] CookLevelStreamingContent failed for $project ($platform)." }

        $manifestPath = Join-Path $cookedDir 'manifest.json'
        $manifest = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
        if ($manifest.SchemaVersion -ne 2 -or $manifest.StartupLevel -cne $spec.EntryId) {
            throw "[MeshSections.Manifest] Unexpected schema/startup level for $project ($platform): $($manifest.StartupLevel)"
        }
        $assetIds = @($manifest.Assets | ForEach-Object { $_.Id })
        $shellAsset = @($manifest.Assets | Where-Object { $_.Id -ceq $spec.ShellId })
        if ($shellAsset.Count -ne 1) {
            throw "[MeshSections.Manifest] Missing sectioned mesh $($spec.ShellId) in $project ($platform)."
        }
        $legacyAsset = @($manifest.Assets | Where-Object { $_.Id -ceq $spec.LegacyMeshId })
        if ($legacyAsset.Count -ne 1) {
            throw "[MeshSections.Manifest] Missing legacy mesh $($spec.LegacyMeshId) in $project ($platform)."
        }
        foreach ($matId in $spec.MaterialIds) {
            if ($matId -notin $assetIds) {
                throw "[MeshSections.Manifest] Missing used material $matId in $project ($platform)."
            }
        }
        $shellRel = [string]$shellAsset[0].Path
        $legacyRel = [string]$legacyAsset[0].Path
        if ($platform -eq 'Windows') {
            $winShellRelative = $shellRel
            $winLegacyRelative = $legacyRel
        }
        $shellBytes = [IO.File]::ReadAllBytes((Join-Path $cookedDir $shellRel))
        if ($shellBytes.Length -lt 8 -or [Text.Encoding]::ASCII.GetString($shellBytes, 0, 8) -cne 'JETCOOK3') {
            throw "[MeshSections.Format] Expected JETCOOK3 header in $project ($platform) shell payload ($shellRel)."
        }
        $platformResults[$platform] = @{
            CookedDirectory = $cookedDir
            ManifestHash = (Get-FileHash -LiteralPath $manifestPath -Algorithm SHA256).Hash
            AssetCount = @($manifest.Assets).Count
            LevelRoots = @($manifest.LevelRoots)
            ShellPath = $shellRel
            ShellBytes = $shellBytes.Length
        }
    }

    $winCooked = Join-Path $OutputDirectory "cooked-$project-Windows"
    $checkLog = Join-Path $OutputDirectory "$project-content-check.log"
    $checkRun = Invoke-NativeChecked $checker @($winCooked, '--level-roots-only') $checkLog
    if ($checkRun.ExitCode -ne 0 -or $checkRun.Output -notmatch 'gameplayConstructors=0') {
        throw "[MeshSections.Checker] $project opt-in checker failed (exit=$($checkRun.ExitCode)):`n$($checkRun.Output)"
    }

    $negativeResults = @()
    if (-not $SkipNegative) {
        # 1) Valid-digest legacy JETCOOK1 payload substituted for JETCOOK3 shell while referenced by v4 jet.mesh v2
        $negLegacyDir = Join-Path $OutputDirectory "neg-$project-legacy-mesh"
        if (Test-Path -LiteralPath $negLegacyDir) { Remove-Item -LiteralPath $negLegacyDir -Recurse -Force }
        Copy-Item -LiteralPath $winCooked -Destination $negLegacyDir -Recurse -Force
        $negShellFile = Join-Path $negLegacyDir $winShellRelative
        Copy-Item -LiteralPath (Join-Path $negLegacyDir $winLegacyRelative) -Destination $negShellFile -Force
        $negManifestPath = Join-Path $negLegacyDir 'manifest.json'
        $negManifest = Get-Content -LiteralPath $negManifestPath -Raw | ConvertFrom-Json
        $legacyHash = (Get-FileHash -LiteralPath $negShellFile -Algorithm SHA256).Hash.ToLowerInvariant()
        $legacySize = (Get-Item -LiteralPath $negShellFile).Length
        foreach ($entry in $negManifest.Assets) {
            if ($entry.Id -ceq $spec.ShellId) {
                $entry.Digest = $legacyHash
                $entry.ByteSize = $legacySize
            }
        }
        $negManifest | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $negManifestPath -Encoding UTF8
        $negIndexPath = Join-Path $negLegacyDir 'index.txt'
        if (Test-Path -LiteralPath $negIndexPath -PathType Leaf) {
            $idxLines = [IO.File]::ReadAllLines($negIndexPath) | ForEach-Object {
                $parts = $_ -split ' '
                if ($parts.Length -eq 6 -and $parts[2] -ceq $spec.ShellId) {
                    "$($parts[0]) $($parts[1]) $($parts[2]) $($parts[3]) $legacyHash $legacySize"
                } else { $_ }
            }
            [IO.File]::WriteAllLines($negIndexPath, $idxLines)
        }
        $negLegacyRun = Invoke-NativeChecked $checker @($negLegacyDir, '--level-roots-only') (Join-Path $OutputDirectory "$project-neg-legacy.log")
        if ($negLegacyRun.ExitCode -eq 0 -or $negLegacyRun.Output -match 'gameplayConstructors=[1-9]') {
            throw "[MeshSections.Negative] $project checker accepted JETCOOK1 shell for v4 jet.mesh v2."
        }
        $negativeResults += @{ Case = 'LegacyShellRejected'; ExitCode = $negLegacyRun.ExitCode; ZeroConstructors = ($negLegacyRun.Output -notmatch 'gameplayConstructors=[1-9]') }

        # 2) Corrupt JETCOOK3 magic header in shell .jec
        $negMagicDir = Join-Path $OutputDirectory "neg-$project-bad-magic"
        if (Test-Path -LiteralPath $negMagicDir) { Remove-Item -LiteralPath $negMagicDir -Recurse -Force }
        Copy-Item -LiteralPath $winCooked -Destination $negMagicDir -Recurse -Force
        $badShellPath = Join-Path $negMagicDir $winShellRelative
        $badBytes = [IO.File]::ReadAllBytes($badShellPath)
        [byte[]]$badMagic = [Text.Encoding]::ASCII.GetBytes('BADCOOK3')
        [Array]::Copy($badMagic, 0, $badBytes, 0, 8)
        [IO.File]::WriteAllBytes($badShellPath, $badBytes)
        $negMagicRun = Invoke-NativeChecked $checker @($negMagicDir, '--level-roots-only') (Join-Path $OutputDirectory "$project-neg-magic.log")
        if ($negMagicRun.ExitCode -eq 0 -or $negMagicRun.Output -match 'gameplayConstructors=[1-9]') {
            throw "[MeshSections.Negative] $project checker accepted corrupt JETCOOK3 header."
        }
        $negativeResults += @{ Case = 'CorruptHeader'; ExitCode = $negMagicRun.ExitCode; ZeroConstructors = ($negMagicRun.Output -notmatch 'gameplayConstructors=[1-9]') }

        # 3) Unknown material slot key in Level v4 jet.mesh v2 fails cook/preflight before admission
        $negSlotStage = Join-Path $OutputDirectory "neg-$project-bad-slot-stage"
        New-MergedOptInStage $repoRoot $project $negSlotStage
        $entryPath = Join-Path $negSlotStage 'Content/Levels/MeshSectionsEntry.jetlevel'
        $entryText = [IO.File]::ReadAllText($entryPath)
        $matId0 = $spec.MaterialIds[0]
        $mutatedText = $entryText + "`r`n        materials = { missing_slot_us1 = '$matId0' }`r`n"
        [IO.File]::WriteAllText($entryPath, $mutatedText)
        $negSlotCook = Join-Path $OutputDirectory "neg-$project-bad-slot-cooked"
        $slotRejected = $false
        try {
            & $cookScript -Project $project -ProjectRoot $negSlotStage -RepositoryRoot $repoRoot -Platform Windows -OutputDirectory $negSlotCook | Out-Null
            if ($LASTEXITCODE -ne 0) { $slotRejected = $true }
        } catch {
            $slotRejected = $true
        }
        if (-not $slotRejected) {
            throw "[MeshSections.Negative] $project cook accepted unknown mesh slot key."
        }
        $negativeResults += @{ Case = 'UnknownSlotRejected'; ExitCode = 1; ZeroConstructors = $true }

        # 4) Missing material dependency in Level v4 fails cook/preflight
        $negMatStage = Join-Path $OutputDirectory "neg-$project-missing-mat-stage"
        New-MergedOptInStage $repoRoot $project $negMatStage
        $matSrcName = if ($project -eq 'Sandbox') { 'Content/Source/HouseMatGlass.jetsrc' } else { 'Content/Source/AssemblyMatBeacon.jetsrc' }
        Remove-Item -LiteralPath (Join-Path $negMatStage $matSrcName) -Force
        $negMatCook = Join-Path $OutputDirectory "neg-$project-missing-mat-cooked"
        $matRejected = $false
        try {
            & $cookScript -Project $project -ProjectRoot $negMatStage -RepositoryRoot $repoRoot -Platform Windows -OutputDirectory $negMatCook | Out-Null
            if ($LASTEXITCODE -ne 0) { $matRejected = $true }
        } catch {
            $matRejected = $true
        }
        if (-not $matRejected) {
            throw "[MeshSections.Negative] $project cook accepted missing material override asset."
        }
        $negativeResults += @{ Case = 'MissingMaterialRejected'; ExitCode = 1; ZeroConstructors = $true }
    }

    $cases += @{
        Project = $project
        Stage = $stage
        CheckerOutput = $checkRun.Output.Trim()
        Platforms = $platformResults
        NegativeChecks = $negativeResults
        VisualCapture = $null
    }
}

if ($CaptureScreenshots) {
    Add-Type -AssemblyName System.Drawing
    $msbuild = Get-MSBuildExe
    $sln = Join-Path $repoRoot 'Build/Windows/LevelStreaming/JetEngine.sln'
    $binAuto = Join-Path $repoRoot 'Binaries/Win64/LevelStreaming/Automation'
    $selectionRoot = Join-Path $repoRoot 'Intermediate/Windows/ProjectSelection/LevelStreaming'
    $backupRoot = Join-Path $OutputDirectory 'backup-selection'
    New-Item -ItemType Directory -Force $backupRoot | Out-Null
    foreach ($project in @('Sandbox', 'ContentValidation')) {
        $srcSel = Join-Path $selectionRoot $project
        if (Test-Path -LiteralPath $srcSel) {
            Copy-Item -LiteralPath $srcSel -Destination (Join-Path $backupRoot $project) -Recurse -Force
        }
    }

    $envKeys = @('JETENGINE_INPUT_TRACE', 'JETENGINE_GPU_PROBE', 'JETENGINE_LEVEL_STREAMING_PROBE', 'JETENGINE_COMPONENT_PROBE', 'JETENGINE_LEVEL_LIFECYCLE_PROBE')
    $savedEnv = @{}
    foreach ($k in $envKeys) { $savedEnv[$k] = [Environment]::GetEnvironmentVariable($k, 'Process') }

    try {
        [Environment]::SetEnvironmentVariable('JETENGINE_INPUT_TRACE', '1', 'Process')
        [Environment]::SetEnvironmentVariable('JETENGINE_GPU_PROBE', '1', 'Process')
        [Environment]::SetEnvironmentVariable('JETENGINE_LEVEL_STREAMING_PROBE', '0', 'Process')
        [Environment]::SetEnvironmentVariable('JETENGINE_COMPONENT_PROBE', '0', 'Process')
        [Environment]::SetEnvironmentVariable('JETENGINE_LEVEL_LIFECYCLE_PROBE', '0', 'Process')

        foreach ($case in $cases) {
            $project = $case.Project
            $stage = $case.Stage
            $projSel = Join-Path $selectionRoot $project
            & $composeScript -Project $project -OutputDirectory $projSel -ProjectRoot $stage -RepositoryRoot $repoRoot -Platform Windows | Out-Null
            if ($LASTEXITCODE) { throw "[MeshSections.Compose] Opt-in composition generation failed for $project." }

            $targetName = "JetEngine$project"
            $buildLog = Join-Path $OutputDirectory "$project-msbuild.log"
            $buildRun = Invoke-NativeChecked $msbuild @($sln, '/m', '/p:Configuration=Automation;Platform=x64', "/t:$targetName", '/p:SkipRuntimeStaging=true', '/nologo', '/v:minimal') $buildLog
            if ($buildRun.ExitCode -ne 0) {
                throw "[MeshSections.Build] MSBuild $targetName opt-in Automation build failed:`n$($buildRun.Output)"
            }

            $runtimeDir = Join-Path $OutputDirectory "runtime-$project"
            if (Test-Path -LiteralPath $runtimeDir) { Remove-Item -LiteralPath $runtimeDir -Recurse -Force }
            New-Item -ItemType Directory -Force $runtimeDir | Out-Null
            New-Item -ItemType Directory -Force (Join-Path $runtimeDir 'Captures') | Out-Null
            Get-ChildItem -LiteralPath $binAuto -Filter '*.dll' -File | Copy-Item -Destination $runtimeDir -Force
            foreach ($fileName in @("$targetName.exe", 'gpu.data', 'PathStatement.txt')) {
                $itemPath = Join-Path $binAuto $fileName
                if (Test-Path -LiteralPath $itemPath) { Copy-Item -LiteralPath $itemPath -Destination $runtimeDir -Force }
            }
            foreach ($subDir in @('CompiledShaders', 'Content')) {
                $dirPath = Join-Path $binAuto $subDir
                if (Test-Path -LiteralPath $dirPath) { Copy-Item -LiteralPath $dirPath -Destination (Join-Path $runtimeDir $subDir) -Recurse -Force }
            }
            Copy-Item -LiteralPath (Join-Path $projSel 'cooked') -Destination (Join-Path $runtimeDir 'Cooked') -Recurse -Force

            $exePath = Join-Path $runtimeDir "$targetName.exe"
            $stdout = Join-Path $OutputDirectory "$project-runtime.log"
            $stderr = Join-Path $OutputDirectory "$project-runtime.stderr.log"
            $process = $null
            $settledPattern = "event=settled;meshes=1;materials=3;textures=3;claims=1;unusedResidency=0;gpu=\d+;stage=$project\.MeshSections"
            try {
                $process = Start-LevelStreamingProcess @{
                    FilePath = $exePath
                    ArgumentList = @('--automation', '--capture-triangle')
                    WorkingDirectory = $runtimeDir
                    PassThru = $true
                    RedirectStandardOutput = $stdout
                    RedirectStandardError = $stderr
                }
                $exited = $process.WaitForExit(30000)
                if (-not $exited) {
                    $outTail = Read-LevelStreamingLog $stdout
                    $snippet = $outTail.Substring([Math]::Max(0, $outTail.Length - 2000))
                    throw "[MeshSections.Run] $project automation run exceeded 30s timeout.`n$snippet"
                }
                $process.Refresh()
                if ($process.ExitCode -ne 0) {
                    $errTail = Read-LevelStreamingLog $stderr
                    $outTail = Read-LevelStreamingLog $stdout
                    throw "[MeshSections.Shutdown] $project failed clean exit (code=$($process.ExitCode)):`n$outTail`n$errTail"
                }

                $finalLog = Read-LevelStreamingLog $stdout
                $hasSection = [regex]::IsMatch($finalLog, $settledPattern)
                $hasRes = [regex]::IsMatch($finalLog, 'JetEngineResources profile=')
                if (-not ($hasSection -and $hasRes)) {
                    $snippet = $finalLog.Substring([Math]::Max(0, $finalLog.Length - 2000))
                    throw "[MeshSections.Run] $project automation log missing expected witnesses (section=$hasSection;res=$hasRes):`n$snippet"
                }

                $rawCapture = Join-Path $runtimeDir 'Captures/JetEngineSandbox_triangle.png'
                if (-not (Test-Path -LiteralPath $rawCapture -PathType Leaf)) {
                    $foundPng = Get-ChildItem -LiteralPath (Join-Path $runtimeDir 'Captures') -Filter '*.png' -File -ErrorAction SilentlyContinue | Select-Object -First 1
                    if ($foundPng) { $rawCapture = $foundPng.FullName }
                }
                if (-not (Test-Path -LiteralPath $rawCapture -PathType Leaf)) {
                    throw "[MeshSections.Capture] Swapchain screenshot missing for $project under $runtimeDir/Captures."
                }
                $capturePath = Join-Path $OutputDirectory "$project-us1.png"
                Copy-Item -LiteralPath $rawCapture -Destination $capturePath -Force
                $img = [Drawing.Image]::FromFile($capturePath)
                try {
                    if ($img.Width -lt 64 -or $img.Height -lt 64) {
                        throw "[MeshSections.Capture] Invalid swapchain capture dimensions for $project ($($img.Width)x$($img.Height))."
                    }
                    $clientSize = "$($img.Width)x$($img.Height)"
                } finally {
                    $img.Dispose()
                }

                $lifecyclePath = Join-Path $runtimeDir 'Lifecycle/entry-lifecycle.json'
                if (-not (Test-Path -LiteralPath $lifecyclePath -PathType Leaf)) {
                    throw "[MeshSections.Lifecycle] Missing entry-lifecycle.json for $project."
                }
                $lifecycle = Get-Content -LiteralPath $lifecyclePath -Raw | ConvertFrom-Json
                if ($lifecycle.ordinaryDropped -ne 0 -or $lifecycle.criticalDropped -ne 0) {
                    throw "[MeshSections.Lifecycle] Host dropped diagnostic events for $project (ordinary=$($lifecycle.ordinaryDropped);critical=$($lifecycle.criticalDropped))."
                }
                if ($lifecycle.firstTrianglePresentationMs -lt 0) {
                    throw "[MeshSections.Lifecycle] No rendered presentation recorded for $project (firstTrianglePresentationMs=$($lifecycle.firstTrianglePresentationMs))."
                }
                $meshDiag = @($lifecycle.gameDiagnostics | Where-Object { $_.stage -eq "$project.MeshSections" })
                $setupDiag = @($meshDiag | Where-Object { $_.message -match '^event=setup;' })
                $settledDiag = @($meshDiag | Where-Object { $_.message -match '^event=settled;' })
                if (-not $setupDiag.Count -or -not $settledDiag.Count) {
                    throw "[MeshSections.Lifecycle] Missing setup/settled $project.MeshSections markers in entry-lifecycle.json."
                }

                $renderMatches = [regex]::Matches($finalLog, 'items=1;rendered=1;loading=0;batches=\d+;stage=Render\.Content')
                $resMatches = [regex]::Matches($finalLog, 'JetEngineResources [^\r\n]+')
                $memMatches = [regex]::Matches($finalLog, 'JetEngineLevelMemory [^\r\n]+')
                $renderWitness = if ($renderMatches.Count) { $renderMatches[$renderMatches.Count - 1].Value } else { "firstTrianglePresentationMs=$($lifecycle.firstTrianglePresentationMs);swapchainCapture=true" }

                $case.VisualCapture = @{
                    CapturePath = $capturePath
                    CaptureHash = (Get-FileHash -LiteralPath $capturePath -Algorithm SHA256).Hash
                    ClientSize = $clientSize
                    ExecutableHash = (Get-FileHash -LiteralPath $exePath -Algorithm SHA256).Hash
                    RuntimeLog = $stdout
                    LifecycleReport = $lifecyclePath
                    MeshSectionsSetupWitness = $setupDiag[0].message
                    MeshSectionsSettledWitness = $settledDiag[-1].message
                    RenderWitness = $renderWitness
                    FirstPresentationMs = [int64]$lifecycle.firstTrianglePresentationMs
                    ResourceSample = if ($resMatches.Count) { $resMatches[$resMatches.Count - 1].Value } else { '' }
                    LevelMemorySample = if ($memMatches.Count) { $memMatches[$memMatches.Count - 1].Value } else { '' }
                    VisualStatus = 'Pending inspection'
                }
            } finally {
                if ($process -and -not $process.HasExited) {
                    $process.Kill()
                    $process.WaitForExit()
                }
            }
        }
    } finally {
        foreach ($k in $envKeys) { [Environment]::SetEnvironmentVariable($k, $savedEnv[$k], 'Process') }
        foreach ($project in @('Sandbox', 'ContentValidation')) {
            $dstSel = Join-Path $selectionRoot $project
            $bakSel = Join-Path $backupRoot $project
            if (Test-Path -LiteralPath $bakSel) {
                if (Test-Path -LiteralPath $dstSel) { Remove-Item -LiteralPath $dstSel -Recurse -Force }
                Copy-Item -LiteralPath $bakSel -Destination $dstSel -Recurse -Force
                $hdr = Join-Path $dstSel 'JetEngineProjectSelection.h'
                if (Test-Path -LiteralPath $hdr) { (Get-Item -LiteralPath $hdr).LastWriteTimeUtc = [DateTime]::UtcNow }
            } else {
                & $composeScript -Project $project -OutputDirectory $dstSel -RepositoryRoot $repoRoot -Platform Windows | Out-Null
            }
        }
        $restoreAutoLog = Join-Path $OutputDirectory 'restore-automation-msbuild.log'
        $restoreAutoRun = Invoke-NativeChecked $msbuild @($sln, '/m', '/p:Configuration=Automation;Platform=x64', '/t:JetEngineSandbox,JetEngineContentValidation', '/p:SkipRuntimeStaging=true', '/nologo', '/v:minimal') $restoreAutoLog
        if ($restoreAutoRun.ExitCode -ne 0) {
            Write-Warning "Failed to restore default 9/9/9 LevelStreaming Automation executables: $($restoreAutoRun.Output)"
        }
        $restoreDbgLog = Join-Path $OutputDirectory 'restore-msbuild.log'
        $restoreDbgRun = Invoke-NativeChecked $msbuild @($sln, '/m', '/p:Configuration=Debug;Platform=x64', '/t:JetEngineSandbox,JetEngineContentValidation', '/p:SkipRuntimeStaging=true', '/nologo', '/v:minimal') $restoreDbgLog
        if ($restoreDbgRun.ExitCode -ne 0) {
            Write-Warning "Failed to restore default 9/9/9 LevelStreaming Debug executables: $($restoreDbgRun.Output)"
        }
    }
}

$report = @{
    Status = 'Passed'
    Source = Get-JetSourceIdentity $repoRoot
    CaptureScreenshots = [bool]$CaptureScreenshots
    Cases = $cases
}
$reportPath = Join-Path $OutputDirectory 'report.json'
$report | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath $reportPath -Encoding UTF8
Write-Host "[PASS] MeshSections US1 opt-in verification complete: $OutputDirectory"
