# Private validation tooling under ADR-0017. Callers load ValidationEvidence.ps1 first.
function Get-JetValidationDigest([string[]]$Records) {
    $sha=[Security.Cryptography.SHA256]::Create()
    try { ([BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes(($Records -join "`n"))))).Replace('-','') }
    finally { $sha.Dispose() }
}

function Get-JetFileRecords([string[]]$Paths) {
    foreach($path in @($Paths|Sort-Object -Unique)) {
        if(-not(Test-Path -LiteralPath $path -PathType Leaf)){throw "[Validation.Input] missing file: $path"}
        @{Path=[IO.Path]::GetFullPath($path);Hash=(Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash}
    }
}

function Test-JetFileRecords($Records) {
    if(-not @($Records|Where-Object {$_}).Count){return $false}
    foreach($record in $Records) {
        if(-not $record.Path -or -not $record.Hash -or
           -not(Test-Path -LiteralPath $record.Path -PathType Leaf) -or
           (Get-FileHash -LiteralPath $record.Path -Algorithm SHA256).Hash -cne $record.Hash){return $false}
    }
    return $true
}

function Get-JetValidationTools([string]$Root,[string]$Platform) {
    $vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
    if(-not(Test-Path -LiteralPath $vswhere)){throw '[Validation.Toolchain] vswhere unavailable.'}
    $installation=(& $vswhere -products * -latest -property installationPath|Select-Object -First 1)
    $msbuild=(& $vswhere -products * -latest -find 'MSBuild/**/Bin/MSBuild.exe'|Select-Object -First 1)
    $compiler=(& $vswhere -products * -latest -find 'VC/Tools/MSVC/14.29.*/bin/Hostx64/x64/cl.exe'|Select-Object -First 1)
    if(-not $compiler){$compiler=(& $vswhere -products * -latest -find 'VC/Tools/MSVC/*/bin/Hostx64/x64/cl.exe'|Sort-Object -Descending|Select-Object -First 1)}
    if(-not $compiler -or -not $msbuild){throw '[Validation.Toolchain] MSVC/MSBuild unavailable.'}
    $developer=Join-Path $installation 'Common7/Tools/VsDevCmd.bat'
    $paths=@($msbuild,$compiler,$developer)
    $compilerDirectory=Split-Path -Parent $compiler
    $paths+=@(Get-ChildItem -LiteralPath $compilerDirectory -File|Where-Object Extension -in @('.exe','.dll')|ForEach-Object FullName)
    $sdkInclude=Join-Path ${env:ProgramFiles(x86)} 'Windows Kits/10/Include'
    $sdkVersions=@(Get-ChildItem -LiteralPath $sdkInclude -Directory|Sort-Object Name|ForEach-Object Name)
    $clang=$null
    if($Platform -eq 'Android') {
        $graph=& (Join-Path $Root 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -Platform Android
        $sdk=if($env:ANDROID_SDK_ROOT){$env:ANDROID_SDK_ROOT}else{$env:ANDROID_HOME}
        $clang=Join-Path $sdk "ndk/$($graph.Target.NdkRevision)/toolchains/llvm/prebuilt/windows-x86_64/bin/clang++.exe"
        $paths+=$clang
        $paths+=@((Join-Path $sdk "ndk/$($graph.Target.NdkRevision)/source.properties"),
            (Join-Path $sdk "cmake/$($graph.Target.CMakeVersion)/source.properties"),
            (Join-Path $sdk "cmake/$($graph.Target.CMakeVersion)/bin/cmake.exe"),
            (Join-Path $sdk "cmake/$($graph.Target.CMakeVersion)/bin/ninja.exe"))
        if($env:JAVA_HOME){$paths+=@((Join-Path $env:JAVA_HOME 'release'),(Join-Path $env:JAVA_HOME 'bin/java.exe'))}
    }
    $artifacts=@(Get-JetFileRecords $paths)
    $environment=@('PATH','INCLUDE','LIB','LIBPATH','CL','_CL_','LINK','_LINK_',
        'WindowsSDKVersion','WindowsSdkDir','VCToolsVersion','VCToolsInstallDir',
        'ANDROID_SDK_ROOT','ANDROID_HOME','JAVA_HOME')|ForEach-Object {
        $_+'='+[Environment]::GetEnvironmentVariable($_,'Process')
    }
    @{MSBuild=$msbuild;Compiler=$compiler;Developer=$developer;Clang=$clang;Artifacts=$artifacts
      Key=(Get-JetValidationDigest (@($artifacts|ForEach-Object {$_.Path+'='+$_.Hash})+$environment+$sdkVersions+@($PSVersionTable.PSVersion.ToString())))}
}

function Get-JetTrackedCompilerFiles([string[]]$Roots) {
    $paths=[Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
    foreach($directory in $Roots){
        foreach($log in Get-ChildItem -LiteralPath $directory -Recurse -File -Filter 'CL.read.1.tlog' -ErrorAction SilentlyContinue){
            foreach($line in [IO.File]::ReadAllLines($log.FullName)){
                $candidate=$line.Trim()
                if($candidate -match '^[A-Za-z]:[\\/]' -and (Test-Path -LiteralPath $candidate -PathType Leaf)){[void]$paths.Add($candidate)}
            }
        }
    }
    return @($paths)
}

function Get-JetValidationKey($Source,[string[]]$Selection) {
    Get-JetValidationDigest (@('ValidationReuseV1',$Source.Revision,$Source.BuildFingerprint)+$Selection)
}

function Assert-JetValidationOutput([string]$Root,[string]$Path) {
    $full=[IO.Path]::GetFullPath($Path)
    $prefix=[IO.Path]::GetFullPath($Root).TrimEnd('\','/')+[IO.Path]::DirectorySeparatorChar
    if(-not $full.StartsWith($prefix,[StringComparison]::OrdinalIgnoreCase) -or
       $full.Substring($prefix.Length).Replace('\','/') -notmatch '^(Saved|Intermediate|DerivedData)/') {
        throw '[Validation.Output] use an ignored repository Saved, Intermediate or DerivedData directory.'
    }
    $parent=$full
    while($parent -and $parent.StartsWith($prefix,[StringComparison]::OrdinalIgnoreCase)) {
        if((Test-Path -LiteralPath $parent) -and ((Get-Item -LiteralPath $parent).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw '[Validation.Output] output must not traverse a reparse point.'
        }
        $parent=Split-Path -Parent $parent
    }
    return $full
}

function Find-JetValidationCache([string]$Root,[string]$Kind,[string]$Key) {
    $directory=Join-Path $Root "$Kind/$($Key.Substring(0,16))"
    if(-not(Test-Path -LiteralPath $directory)){return $null}
    foreach($attempt in Get-ChildItem -LiteralPath $directory -Directory|Sort-Object CreationTimeUtc -Descending) {
        $path=Join-Path $attempt.FullName 'cache.json'
        try {
            $started=Read-JetJson (Join-Path $attempt.FullName 'attempt.json')
            if($started.Key -cne $Key){continue}
            # A newer failed, interrupted or damaged attempt supersedes an older
            # success. It must be executed again before evidence can be reused.
            if(-not(Test-Path -LiteralPath $path)){return $null}
            $receipt=Read-JetJson $path
            if($receipt.SchemaVersion -ne 1 -or $receipt.Key -cne $Key -or $receipt.Status -ne 'Passed' -or
               -not(Test-JetFileRecords $receipt.Artifacts)){return $null}
            if($receipt.Result.Status -and $receipt.Result.Status -ne 'Passed'){return $null}
            return @{Directory=$attempt.FullName;Path=$path;Hash=(Get-FileHash -LiteralPath $path).Hash;Result=$receipt.Result;Artifacts=$receipt.Artifacts}
        } catch { return $null }
    }
    return $null
}

function New-JetValidationCacheAttempt([string]$Root,[string]$Kind,[string]$Key) {
    $directory=Join-Path $Root ("$Kind/$($Key.Substring(0,16))/"+[guid]::NewGuid().ToString('N').Substring(0,12))
    New-Item -ItemType Directory -Path $directory -Force|Out-Null
    @{SchemaVersion=1;Key=$Key;UtcTimestamp=[DateTime]::UtcNow.ToString('o')}|ConvertTo-Json|Set-Content -LiteralPath (Join-Path $directory 'attempt.json') -Encoding UTF8
    return $directory
}

function Complete-JetValidationCache([string]$Directory,[string]$Key,$Result,[string[]]$AdditionalInputs=@()) {
    if($Result.Status -and $Result.Status -ne 'Passed'){throw '[Validation.Cache] a non-passing result cannot publish reusable evidence.'}
    $path=Join-Path $Directory 'cache.json'
    if(Test-Path -LiteralPath $path){throw '[Validation.Cache] completed cache receipts are immutable.'}
    $outputs=@(Get-ChildItem -LiteralPath $Directory -Recurse -File|Where-Object Name -ne 'attempt.json')
    if(-not $outputs.Count){throw '[Validation.Cache] cannot publish an attempt without observed output.'}
    $files=@(Get-ChildItem -LiteralPath $Directory -Recurse -File|ForEach-Object FullName)+$AdditionalInputs
    $artifacts=@(Get-JetFileRecords $files)
    if(-not $artifacts.Count){throw '[Validation.Cache] cannot publish empty evidence.'}
    @{SchemaVersion=1;Status='Passed';Key=$Key;Result=$Result;Artifacts=$artifacts}|ConvertTo-Json -Depth 24|Set-Content -LiteralPath $path -Encoding UTF8
    return @{Directory=$Directory;Path=$path;Hash=(Get-FileHash -LiteralPath $path).Hash;Result=$Result;Artifacts=$artifacts}
}

function Assert-JetValidationSource([string]$Root,$Expected) {
    $actual=Get-JetSourceIdentity $Root
    if($actual.Revision -cne $Expected.Revision -or $actual.BuildFingerprint -cne $Expected.BuildFingerprint) {
        throw '[Validation.Source] native inputs changed during validation; choose a fresh run after edits finish.'
    }
}

function Select-JetValidationSuites($Inventory,$Graph,[string[]]$SuiteIds,[string[]]$Module) {
    if($SuiteIds -and $Module){throw '[Validation.Selection] select SuiteIds or Module, not both.'}
    $all=@($Inventory.Suites)
    if($SuiteIds) {
        if(@($SuiteIds|Select-Object -Unique).Count -ne $SuiteIds.Count -or @($SuiteIds|Where-Object {$_ -notin $all.Id}).Count){throw '[Validation.Selection] duplicate or unknown suite ID.'}
        return @($all|Where-Object Id -in $SuiteIds)
    }
    if($Module) {
        if(@($Module|Where-Object {$_ -notin $Graph.Modules.Name}).Count){throw '[Validation.Selection] unknown module owner.'}
        $owners=@($Module)
        do {
            $before=$owners.Count
            foreach($candidate in $Graph.Modules) {
                if($candidate.Name -notin $owners -and @(@($candidate.PublicDependencies)+@($candidate.PrivateDependencies)|Where-Object {$_ -in $owners}).Count){$owners+=$candidate.Name}
            }
        }while($owners.Count -ne $before)
        $selected=@($all|Where-Object Owner -in $owners)
        if(-not $selected.Count){throw '[Validation.Selection] selected owners have no registered suites.'}
        return $selected
    }
    return $all
}

# Store exact observed bytes before another build can relink shared outputs.
function Save-JetValidationSnapshot([string]$ReportPath,[string]$ArtifactDirectory) {
    $report=Read-JetJson $ReportPath
    if($report.Status -ne 'Passed'){throw '[Validation.Snapshot] only completed Passed reports can be selected.'}
    $directory=Split-Path -Parent $ReportPath
    $files=@(Get-ChildItem -LiteralPath $directory -Recurse -File|Where-Object {$_.Name -ne 'snapshot.json'}|ForEach-Object FullName)
    $files+=@($report.Suites|Where-Object Artifact|ForEach-Object Artifact)
    if($report.ProductionArtifact){$files+=$report.ProductionArtifact.Path}
    if($report.CompilerIncludes){$files+=$report.CompilerIncludes.Artifact}
    $files+=@($report.InputArtifacts|ForEach-Object Path)
    if($report.ObjectCompileEvidence -and (Test-Path -LiteralPath $report.ObjectCompileEvidence -PathType Container)) {
        $files+=@(Get-ChildItem -LiteralPath $report.ObjectCompileEvidence -Recurse -File|ForEach-Object FullName)
    }
    foreach($reuse in @($report.Reuse|Where-Object {$_})) {
        $files+=$reuse.Path
        $entry=Read-JetJson $reuse.Path
        if((Get-FileHash -LiteralPath $reuse.Path).Hash -cne $reuse.Hash -or -not(Test-JetFileRecords $entry.Artifacts)){throw '[Validation.Snapshot] stale reused evidence.'}
        $files+=@($entry.Artifacts|ForEach-Object Path)
    }
    $records=@(Get-JetFileRecords $files)
    $manifest=@()
    foreach($record in $records) {
        $blob=Join-Path $ArtifactDirectory ($record.Hash+'/'+[IO.Path]::GetFileName($record.Path))
        New-Item -ItemType Directory -Force (Split-Path -Parent $blob)|Out-Null
        if(-not(Test-Path -LiteralPath $blob)){Copy-Item -LiteralPath $record.Path -Destination $blob}
        if((Get-FileHash -LiteralPath $blob).Hash -cne $record.Hash){throw '[Validation.Snapshot] artifact archive hash mismatch.'}
        $manifest+=@{Path=$record.Path;Hash=$record.Hash;ArchivedPath=$blob}
    }
    $snapshot=Join-Path $directory 'snapshot.json'
    @{SchemaVersion=1;ReportHash=(Get-FileHash -LiteralPath $ReportPath).Hash;Artifacts=$manifest}|ConvertTo-Json -Depth 8|Set-Content -LiteralPath $snapshot -Encoding UTF8
}

function Test-JetValidationSnapshot([string]$ReportPath,$Source,[string]$Platform,[string]$Configuration,[string]$Project,[string]$Profile,[string]$Scope,[string]$ToolchainKey) {
    try {
        $snapshot=Read-JetJson (Join-Path (Split-Path -Parent $ReportPath) 'snapshot.json')
        if($snapshot.SchemaVersion -ne 1 -or $snapshot.ReportHash -cne (Get-FileHash -LiteralPath $ReportPath).Hash){return $false}
        $report=Read-JetJson $ReportPath
        foreach($field in @('Revision','BuildFingerprint')){if($report[$field] -cne $Source[$field]){return $false}}
        if($report.Status -ne 'Passed' -or $report.Coverage -ne 'Full' -or $report.Platform -ne $Platform -or
           $report.Configuration -ne $Configuration -or $report.Project -ne $Project -or
           $report.CompositionProfile -ne $Profile -or $report.Scope -ne $Scope -or
           $report.ValidationToolchainKey -cne $ToolchainKey){return $false}
        if(-not @($snapshot.Artifacts|Where-Object {$_}).Count){return $false}
        foreach($record in $snapshot.Artifacts) {
            if(-not(Test-JetFileRecords @(@{Path=$record.ArchivedPath;Hash=$record.Hash}))){return $false}
        }
        if($Scope -ne 'Fixtures') {
            # Toolchain changes invalidate resumption even when archived outputs survive.
            $buildPath=Join-Path (Split-Path -Parent $ReportPath) 'build-receipt.json'
            $buildRecord=@($snapshot.Artifacts|Where-Object Path -eq $buildPath)
            if($buildRecord.Count -ne 1){return $false}
            $build=Read-JetJson $buildRecord[0].ArchivedPath
            if(-not(Test-JetFileRecords $build.ToolchainArtifacts)){return $false}
            if(@($build.CompilerInputs|Where-Object {$_}).Count -and -not(Test-JetFileRecords $build.CompilerInputs)){return $false}
        }
        return $true
    } catch { return $false }
}
