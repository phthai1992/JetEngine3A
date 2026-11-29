[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$FixtureDirectory,
    [string]$OutputDirectory,
    [string]$EvidenceDirectory,
    [switch]$RunNativeProofs,
    [switch]$SkipGeneration
)
$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
function Ignored-Output([string]$Path) {
    $full = [IO.Path]::GetFullPath($Path)
    if (!$full.StartsWith($root + [IO.Path]::DirectorySeparatorChar, [StringComparison]::OrdinalIgnoreCase) -or
        $full.Substring($root.Length + 1).Replace('\', '/') -notmatch '^(Saved|Intermediate|DerivedData)/') {
        throw '[Entry.Output] ignored repository output required.'
    }
    return $full
}
function Invoke-LoggedProcess([string]$Executable, [string[]]$ToolArguments, [string]$Log) {
    $stdoutPath = "$Log.stdout"
    $stderrPath = "$Log.stderr"
    $quotedArgs = @($ToolArguments | ForEach-Object {
        if ($_ -match '[\s"]') { '"' + ($_ -replace '"', '\"') + '"' } else { $_ }
    }) -join ' '
    $oldNodeReuse = [Environment]::GetEnvironmentVariable('MSBUILDDISABLENODEREUSE', 'Process')
    [Environment]::SetEnvironmentVariable('MSBUILDDISABLENODEREUSE', '1', 'Process')
    $code = -1
    try {
        $startParams = @{
            FilePath               = $Executable
            WorkingDirectory       = $root
            RedirectStandardOutput = $stdoutPath
            RedirectStandardError  = $stderrPath
            NoNewWindow            = $true
            PassThru               = $true
        }
        if ($quotedArgs) { $startParams.ArgumentList = $quotedArgs }
        $proc = Start-Process @startParams
        $null = $proc.Handle
        $proc.WaitForExit()
        $code = [int]$proc.ExitCode
    } finally {
        [Environment]::SetEnvironmentVariable('MSBUILDDISABLENODEREUSE', $oldNodeReuse, 'Process')
    }
    $readShared = {
        param([string]$p)
        if (!(Test-Path -LiteralPath $p -PathType Leaf)) { return '' }
        $s = [IO.File]::Open($p, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::ReadWrite)
        try {
            $r = New-Object IO.StreamReader($s, [Text.Encoding]::UTF8, $true)
            try { return $r.ReadToEnd() } finally { $r.Dispose() }
        } finally { $s.Dispose() }
    }
    $outText = & $readShared $stdoutPath
    $errText = & $readShared $stderrPath
    $text = if ($outText -and $errText) { $outText.TrimEnd("`r", "`n") + "`r`n" + $errText } elseif ($errText) { $errText } else { $outText }
    [IO.File]::WriteAllText($Log, $text)
    Remove-Item -LiteralPath $stdoutPath, $stderrPath -Force -ErrorAction SilentlyContinue
    return @{ ExitCode = $code; Output = $text }
}
$FixtureDirectory = [IO.Path]::GetFullPath($FixtureDirectory)
if (!$OutputDirectory) { $OutputDirectory = $FixtureDirectory }
$OutputDirectory = Ignored-Output $OutputDirectory
if (!$EvidenceDirectory) { $EvidenceDirectory = Join-Path $OutputDirectory ('LevelEntry/e-' + [guid]::NewGuid().ToString('N').Substring(0, 8)) }
$EvidenceDirectory = Ignored-Output $EvidenceDirectory
New-Item -ItemType Directory -Force $EvidenceDirectory | Out-Null
if (Test-Path (Join-Path $EvidenceDirectory 'host-receipt.json')) { throw '[Entry.Evidence] fresh receipt directory required.' }
$graph = & (Join-Path $root 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -Platform Windows
function Invoke-Proof([string]$Executable, [string[]]$ToolArguments, [string]$Log) {
    $watch = [Diagnostics.Stopwatch]::StartNew()
    $res = Invoke-LoggedProcess -Executable $Executable -ToolArguments $ToolArguments -Log $Log
    return @{
        Artifact             = $Executable
        ArtifactHash         = (Get-FileHash -LiteralPath $Executable).Hash
        ExitCode             = $res.ExitCode
        Log                  = $Log
        LogHash              = (Get-FileHash -LiteralPath $Log).Hash
        DurationMilliseconds = $watch.ElapsedMilliseconds
        Output               = $res.Output
    }
}
if (-not $SkipGeneration) {
    & (Join-Path $root 'Scripts/Build/Windows/GenerateJetEngineSolution.ps1') *> (Join-Path $EvidenceDirectory 'generate.log')
    if (!$?) { throw '[Entry.Build] Windows host/proof generation failed.' }
}
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$msbuild = & $vswhere -products * -latest -find 'MSBuild/**/Bin/MSBuild.exe' | Select-Object -First 1
if (!$msbuild) { throw '[Entry.Build] MSBuild unavailable.' }
$targets = @('SandboxLevelEntryHost')
if ($RunNativeProofs) { $targets += @('GameFrameworkTests', 'SandboxLevelEntryTests') }
foreach ($target in $targets) {
    $buildRes = Invoke-LoggedProcess -Executable $msbuild -ToolArguments @((Join-Path $root "$($graph.Paths.WindowsBuildRoot)/$target.vcxproj"), '/p:Configuration=Debug;Platform=x64', '/m', '/nr:false', '/nologo') -Log (Join-Path $EvidenceDirectory ('build-' + $target + '.log'))
    if ($buildRes.ExitCode -ne 0) { throw "[Entry.Build] $target failed; no setup/behavior pass is inferred." }
}
$previousFixtures = $env:JETENGINE_COOKED_FIXTURES
try {
    if ($RunNativeProofs) {
        $env:JETENGINE_COOKED_FIXTURES = $FixtureDirectory
        $provider = Invoke-Proof (Join-Path $root "$($graph.Paths.WindowsBinaryRoot)/Debug/JetEngineSandboxGameFrameworkTests.exe") @() (Join-Path $EvidenceDirectory 'leased-provider.log')
        if ($provider.ExitCode -ne 0) { throw '[Entry.Provider] factory/lease/provider suite failed before concrete proof execution.' }
    }
    $hostRecords = @(); $inputs = @(); $outputs = @()
    foreach ($project in @('Sandbox')) {
        $projectInput = Join-Path $FixtureDirectory "LevelStreaming/$project"
        $index = Join-Path $projectInput 'index.txt'
        if (!(Test-Path -LiteralPath $index)) { throw '[Entry.Input] baseline kind-5/technical fixtures are required.' }
        $inputs += @{ Path = $index; Hash = (Get-FileHash -LiteralPath $index).Hash }
        $destination = Ignored-Output (Join-Path $OutputDirectory "LevelEntry/$project")
        $tool = Join-Path $root "$($graph.Paths.WindowsBinaryRoot)/Debug/${project}LevelEntryHost.exe"
        $prepared = Invoke-Proof $tool @('--prepare', $projectInput, $destination) (Join-Path $EvidenceDirectory ($project + '-host.log'))
        $hostRecords += $prepared
        if ($prepared.ExitCode -ne 0) {
            @{ Status = 'Failed'; Inputs = $inputs; Tools = $hostRecords } | ConvertTo-Json -Depth 12 | Set-Content -Encoding UTF8 (Join-Path $EvidenceDirectory 'host-receipt.json')
            throw "[Entry.Host] $project real-codec preparation failed."
        }
        $outputs += @(Get-ChildItem -LiteralPath $destination -Recurse -File | ForEach-Object { @{ Path = $_.FullName; Hash = (Get-FileHash -LiteralPath $_.FullName).Hash } })
    }
    @{ SchemaVersion = 1; Status = 'Passed'; CatalogHash = $graph.GraphProvenance.CatalogHash; Inputs = $inputs; Artifacts = $outputs; Tools = $hostRecords; Kind4Records = 0; GameplayConstructors = 0 } | ConvertTo-Json -Depth 14 | Set-Content -Encoding UTF8 (Join-Path $EvidenceDirectory 'host-receipt.json')
    if ($RunNativeProofs) {
        $env:JETENGINE_COOKED_FIXTURES = $OutputDirectory; $nativeRecords = @(); $passed = $true
        foreach ($project in @('Sandbox')) {
            $binary = Join-Path $root "$($graph.Paths.WindowsBinaryRoot)/Debug/${project}LevelEntryTests.exe"
            $result = Invoke-Proof $binary @() (Join-Path $EvidenceDirectory ($project + '-native.log'))
            $nativeRecords += $result
            if ($result.ExitCode -ne 0 -or $result.Output -notmatch '(?m)^1/1 tests passed\s*$') { $passed = $false }
        }
        @{ SchemaVersion = 1; Status = $(if ($passed) { 'Passed' } else { 'Failed' }); CatalogHash = $graph.GraphProvenance.CatalogHash; Provider = $provider; HostReceiptHash = (Get-FileHash (Join-Path $EvidenceDirectory 'host-receipt.json')).Hash; Native = $nativeRecords } | ConvertTo-Json -Depth 14 | Set-Content -Encoding UTF8 (Join-Path $EvidenceDirectory 'native-receipt.json')
        if (!$passed) { throw '[Entry.Native] independent concrete behavior proof failed; inspect separate native logs.' }
    }
} finally {
    $env:JETENGINE_COOKED_FIXTURES = $previousFixtures
}
Write-Host "Level-entry preparation/proof evidence: $EvidenceDirectory"
