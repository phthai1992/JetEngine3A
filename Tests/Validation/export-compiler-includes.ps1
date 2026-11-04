[CmdletBinding()]
param([ValidateSet('Windows','Android')][string]$Platform,[string]$Configuration,[Parameter(Mandatory=$true)][string]$OutputPath,
    [ValidateSet('Legacy','PlayObjects','LevelStreaming')][string]$CompositionProfile='Legacy',
    [ValidateSet('Sandbox','ContentValidation')][string]$Project='Sandbox')
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
$graph=& (Join-Path $root 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -Platform $Platform -CompositionProfile $CompositionProfile -Project $Project
$chunks=[Collections.Generic.List[string]]::new()
if($Platform -eq 'Windows'){
    foreach($target in $graph.Projects){
        $directory=Join-Path $root "$($graph.Paths.WindowsIntermediateRoot)/$Configuration/$($target.Name)"
        $logs=@(Get-ChildItem -LiteralPath $directory -Recurse -File -Filter 'CL.read.1.tlog' -ErrorAction SilentlyContinue)
        if(-not $logs.Count){throw "[Extraction.Capability] MSVC include tracking unavailable for $($target.Name)."}
        foreach($log in $logs){$chunks.Add([IO.File]::ReadAllText($log.FullName))}
    }
}else{
    $sdk=if($env:ANDROID_SDK_ROOT){$env:ANDROID_SDK_ROOT}else{$env:ANDROID_HOME}
    $ninja=Join-Path $sdk "cmake/$($graph.Target.CMakeVersion)/bin/ninja.exe"
    if(-not(Test-Path -LiteralPath $ninja)){throw '[Extraction.Capability] Ninja/Clang dependency extraction unavailable.'}
    $directories=@((Join-Path $root "$($graph.Paths.AndroidIntermediateRoot)/NativeTests/$Configuration"))
    # Gradle release uses RelWithDebInfo, while standalone native suites use
    # Release. Read actual CMake cache capability rather than guessing folder
    # names or silently accepting evidence from a Debug package build.
    $packageRoot=Join-Path $root "$($graph.Paths.AndroidIntermediateRoot)/NativeShipping"
    $caches=@(Get-ChildItem -LiteralPath $packageRoot -Recurse -File -Filter CMakeCache.txt -ErrorAction SilentlyContinue | Where-Object {
        $cache=[IO.File]::ReadAllText($_.FullName)
        if($Configuration -eq 'Debug'){$cache -match '(?m)^CMAKE_BUILD_TYPE:STRING=Debug\s*$'}
        else{$cache -match '(?m)^CMAKE_BUILD_TYPE:STRING=(?:Release|RelWithDebInfo)\s*$'}
    })
    $packageBuilds=@($caches|ForEach-Object DirectoryName)
    $directories+=@($packageBuilds | Where-Object {Test-Path -LiteralPath (Join-Path $_ 'build.ninja')})
    if($directories.Count -lt 2){throw '[Extraction.Capability] shipping/native compiler dependency graphs required.'}
    foreach($directory in $directories){
        $text=(& $ninja -C $directory -t deps|Out-String)
        if($LASTEXITCODE -ne 0 -or [string]::IsNullOrWhiteSpace($text)){throw '[Extraction.Capability] missing actual compiler dependency data.'}
        $chunks.Add($text)
    }
}
[IO.File]::WriteAllText([IO.Path]::GetFullPath($OutputPath),($chunks -join "`n"))
& (Join-Path $root 'Tests/Architecture/verify-module-dependencies.ps1') -Platform $Platform -Configuration $Configuration -RequireCompilerEvidence -CompilerDependencyFile $OutputPath -CompositionProfile $CompositionProfile -Project $Project
