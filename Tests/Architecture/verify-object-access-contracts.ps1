[CmdletBinding()]
param(
    [ValidateSet('Windows', 'Android', 'All')][string]$Platform = 'All',
    [string]$BaselineRoot, [string]$OutputDirectory, [switch]$GameplayOnly
)
$ErrorActionPreference = 'Stop'
$repoRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
if (-not $OutputDirectory) { $OutputDirectory = Join-Path $repoRoot 'Saved/Validation/object-api-contracts' }
New-Item -ItemType Directory -Force -Path $OutputDirectory | Out-Null

if (-not ('JetParallelCompiler' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Security.Cryptography;
using System.Text;
using System.Threading.Tasks;

public class JetCompileJob {
    public string Executable;
    public string[] Args;
}

public class JetCompileResult {
    public int ExitCode;
    public string Output;
}

public class JetFileHashEntry {
    public string Path;
    public string Hash;
}

public static class JetParallelCompiler {
    private static string QuoteArg(string arg) {
        if (string.IsNullOrEmpty(arg)) return "\"\"";
        bool needsQuote = false;
        foreach (char c in arg) {
            if (char.IsWhiteSpace(c) || c == '"') { needsQuote = true; break; }
        }
        if (!needsQuote) return arg;
        var sb = new StringBuilder();
        sb.Append('"');
        int backslashes = 0;
        foreach (char c in arg) {
            if (c == '\\') {
                backslashes++;
            } else if (c == '"') {
                sb.Append('\\', backslashes * 2 + 1);
                sb.Append('"');
                backslashes = 0;
            } else {
                if (backslashes > 0) { sb.Append('\\', backslashes); backslashes = 0; }
                sb.Append(c);
            }
        }
        if (backslashes > 0) sb.Append('\\', backslashes * 2);
        sb.Append('"');
        return sb.ToString();
    }

    private static string JoinArgs(string[] args) {
        var quoted = new string[args.Length];
        for (int i = 0; i < args.Length; i++) quoted[i] = QuoteArg(args[i]);
        return string.Join(" ", quoted);
    }

    public static JetCompileResult[] RunAll(JetCompileJob[] jobs, int maxDegree) {
        var results = new JetCompileResult[jobs.Length];
        var opts = new ParallelOptions { MaxDegreeOfParallelism = Math.Max(1, maxDegree) };
        Parallel.For(0, jobs.Length, opts, i => {
            var job = jobs[i];
            var psi = new ProcessStartInfo {
                FileName = job.Executable,
                Arguments = JoinArgs(job.Args),
                UseShellExecute = false,
                CreateNoWindow = true,
                RedirectStandardOutput = true,
                RedirectStandardError = true
            };
            using (var proc = new Process { StartInfo = psi }) {
                proc.Start();
                var errTask = Task.Run(() => proc.StandardError.ReadToEnd());
                string stdout = proc.StandardOutput.ReadToEnd();
                proc.WaitForExit();
                string stderr = errTask.Result;
                string combined = string.IsNullOrEmpty(stderr) ? stdout : (string.IsNullOrEmpty(stdout) ? stderr : stdout + "\n" + stderr);
                results[i] = new JetCompileResult { ExitCode = proc.ExitCode, Output = combined };
            }
        });
        return results;
    }

    public static JetFileHashEntry[] ComputeFileHashes(string[] paths) {
        var entries = new JetFileHashEntry[paths.Length];
        Parallel.For(0, paths.Length, i => {
            string p = paths[i];
            if (!File.Exists(p)) return;
            string full = Path.GetFullPath(p);
            using (var sha = SHA256.Create())
            using (var fs = File.OpenRead(full)) {
                byte[] hash = sha.ComputeHash(fs);
                entries[i] = new JetFileHashEntry {
                    Path = full,
                    Hash = BitConverter.ToString(hash).Replace("-", "").ToUpperInvariant()
                };
            }
        });
        var result = new List<JetFileHashEntry>();
        foreach (var e in entries) { if (e != null) result.Add(e); }
        return result.ToArray();
    }
}
'@
}

function Get-ContractFileRecords([string[]]$Paths) {
    $unique = [string[]]@($Paths | Where-Object { $_ } | Sort-Object -Unique)
    if ($unique.Count -eq 0) { return @() }
    @([JetParallelCompiler]::ComputeFileHashes($unique) | ForEach-Object { @{ Path = $_.Path; Hash = $_.Hash } })
}

$includeRoot = if ($BaselineRoot) { [IO.Path]::GetFullPath($BaselineRoot) } else { $repoRoot }
$includes = @('Core','ObjectRuntime','Application','Asset','RenderCore','World','EngineRuntime') | ForEach-Object { Join-Path $includeRoot "Engine/Source/Runtime/$_/Public" }
$fixtureRoot = Join-Path $repoRoot 'Engine/Source/Runtime/ObjectRuntime/Tests/Contracts'
$fixtures = if ($BaselineRoot) { @('baseline-unrestricted.cpp') } else { @('positive.cpp','forbidden-flush.cpp','forbidden-control.cpp','forbidden-unregister.cpp','forbidden-scope.cpp','forbidden-source-signature.cpp','forbidden-level-owner.cpp') }

foreach ($selected in $(if ($Platform -eq 'All') { @('Windows','Android') } else { @($Platform) })) {
    $watch = [Diagnostics.Stopwatch]::StartNew()
    $records = @(); $dependencies = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
    $headerCases = @{}; $gameplayCases = @{}; $positiveGameplay = @(); $selectedFixtures = @($fixtures)
    if (-not $BaselineRoot) {
        $headerGraph = & (Join-Path $repoRoot 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -Platform $selected
        $publicIncludes = @($headerGraph.Modules | ForEach-Object { $_.PublicRoots } | ForEach-Object { Join-Path $repoRoot $_ })
        foreach ($module in $headerGraph.Modules) {
            $index = 0
            foreach ($publicRoot in $module.PublicRoots) {
                $fullRoot = Join-Path $repoRoot $publicRoot
                if (-not (Test-Path -LiteralPath $fullRoot)) { continue }
                foreach ($header in Get-ChildItem -LiteralPath $fullRoot -Recurse -File | Where-Object Extension -in @('.h','.hpp') | Sort-Object FullName) {
                    $label = "header-$($module.Name)-$index.cpp"; $index++
                    $sourcePath = Join-Path $OutputDirectory $label
                    [IO.File]::WriteAllText($sourcePath, '#include "' + $header.FullName.Replace('\','/') + '"' + "`n")
                    $headerCases[$label] = @{ Path = $sourcePath; Includes = @($publicIncludes) + @((Join-Path $repoRoot 'Engine/Source/Runtime')) }
                    $selectedFixtures += $label
                }
            }
        }
        if (-not $headerCases.Count) { throw '[ObjectContracts.Headers] no public headers discovered.' }
        $gameplayRoot = Join-Path $repoRoot 'Framework/Source/GameFramework/Tests/Contracts'
        $gameplayIncludes = @('Framework/Source/GameFramework/Public','Engine/Source/Runtime/Core/Public','Engine/Source/Runtime/Application/Public','Engine/Source/Runtime/ObjectRuntime/Public','Engine/Source/Runtime/Asset/Public','Engine/Source/Runtime') | ForEach-Object { Join-Path $repoRoot $_ }
        if ($GameplayOnly) { $selectedFixtures = @(); $headerCases = @{} }
        $discoveredContracts = @(Get-ChildItem -LiteralPath $gameplayRoot -Filter '*.cpp' -File | Sort-Object Name)
        if ($discoveredContracts.Count -eq 0) { throw "[ObjectContracts.Gameplay] no contract fixtures discovered in $gameplayRoot." }
        foreach ($contractFile in $discoveredContracts) {
            $label = 'gameplay-' + $contractFile.Name
            if ($contractFile.Name -notmatch '^(forbidden|invalid)-') { $positiveGameplay += $label }
            $gameplayCases[$label] = @{ Path = $contractFile.FullName; Includes = $gameplayIncludes }
            $selectedFixtures += $label
        }
        if ($positiveGameplay.Count -eq 0) { throw "[ObjectContracts.Gameplay] no positive gameplay contract fixtures discovered in $gameplayRoot." }
    }
    if ($selected -eq 'Windows') {
        $vs = & (Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe') -products * -latest -property installationPath
        $developer = Join-Path $vs 'Common7/Tools/VsDevCmd.bat'
        if (-not (Test-Path -LiteralPath $developer)) { throw '[ObjectContracts.Toolchain] MSVC unavailable.' }
        $batch = Join-Path $OutputDirectory 'environment.cmd'
        $vcvarsVer = if (@(Get-ChildItem -Path (Join-Path $vs 'VC/Tools/MSVC/14.29.*') -Directory -ErrorAction SilentlyContinue).Count -gt 0) { ' -vcvars_ver=14.29' } else { '' }
        [IO.File]::WriteAllText($batch, '@call "' + $developer + '" -no_logo -arch=amd64 -host_arch=amd64' + $vcvarsVer + " >nul`r`n@if errorlevel 1 exit /b %errorlevel%`r`n@set`r`n")
        $environment = (& $env:ComSpec /d /c ('"' + $batch + '"') | Out-String)
        if ($LASTEXITCODE -ne 0) { throw '[ObjectContracts.Toolchain] developer environment initialization failed.' }
        $savedEnvironment = @{}
        foreach ($line in $environment -split '\r?\n') {
            if ($line -match '^([^=]+)=(.*)$') { $savedEnvironment[$Matches[1]] = [Environment]::GetEnvironmentVariable($Matches[1],'Process'); [Environment]::SetEnvironmentVariable($Matches[1],$Matches[2],'Process') }
        }
        $compiler = Join-Path $env:VCToolsInstallDir 'bin/Hostx64/x64/cl.exe'
        if (-not (Test-Path -LiteralPath $compiler)) { throw '[ObjectContracts.Toolchain] selected MSVC compiler unavailable.' }
    } else {
        $graph = & (Join-Path $repoRoot 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -Platform Android
        $sdk = if ($env:ANDROID_SDK_ROOT) { $env:ANDROID_SDK_ROOT } else { $env:ANDROID_HOME }
        $prebuilt = Join-Path $sdk "ndk/$($graph.Target.NdkRevision)/toolchains/llvm/prebuilt/windows-x86_64"
        $clang = Join-Path $prebuilt 'bin/clang++.exe'
        if (-not (Test-Path -LiteralPath $clang)) { throw '[ObjectContracts.Toolchain] NDK Clang unavailable.' }
    }
    try {
        $jobs = New-Object JetCompileJob[] $selectedFixtures.Count
        $fixturePaths = New-Object string[] $selectedFixtures.Count
        for ($idx = 0; $idx -lt $selectedFixtures.Count; $idx++) {
            $fixture = $selectedFixtures[$idx]
            $path = if ($headerCases.ContainsKey($fixture)) { $headerCases[$fixture].Path } elseif ($gameplayCases.ContainsKey($fixture)) { $gameplayCases[$fixture].Path } else { Join-Path $fixtureRoot $fixture }
            $caseIncludes = if ($headerCases.ContainsKey($fixture)) { $headerCases[$fixture].Includes } elseif ($gameplayCases.ContainsKey($fixture)) { $gameplayCases[$fixture].Includes } else { $includes }
            if ($fixture -eq 'forbidden-level-owner.cpp') { $caseIncludes += @(Join-Path $repoRoot 'Engine/Source/Runtime') }
            $fixturePaths[$idx] = $path
            $job = New-Object JetCompileJob
            if ($selected -eq 'Windows') {
                $job.Executable = $compiler
                $job.Args = [string[]]@('/nologo','/std:c++17','/EHsc','/FS','/showIncludes','/c',$path,('/Fo' + (Join-Path $OutputDirectory ($fixture + '.obj'))),('/I' + $env:UniversalCRTSdkDir + 'Include\' + $env:UCRTVersion + '\ucrt')) + @($caseIncludes | ForEach-Object { '/I' + $_ })
            } else {
                $job.Executable = $clang
                $job.Args = [string[]]@('--target=aarch64-none-linux-android30',"--sysroot=$prebuilt/sysroot","--gcc-toolchain=$prebuilt",'-DANDROID_ARM_NEON','-D_HAS_EXCEPTIONS=0','-std=c++17','-fsyntax-only',('-I' + (Join-Path $sdk "ndk/$($graph.Target.NdkRevision)/sources/android/native_app_glue")),$path) + @($caseIncludes | ForEach-Object { if ($_ -match '[\\/]Core[\\/]Public$') { '-iquote' + $_ } else { '-I' + $_ } }) + @('-H')
            }
            $jobs[$idx] = $job
        }
        $maxDegree = [Math]::Min([Environment]::ProcessorCount, 12)
        $compileResults = [JetParallelCompiler]::RunAll($jobs, $maxDegree)
        for ($idx = 0; $idx -lt $selectedFixtures.Count; $idx++) {
            $fixture = $selectedFixtures[$idx]
            $path = $fixturePaths[$idx]
            $output = $compileResults[$idx].Output
            $code = $compileResults[$idx].ExitCode
            [IO.File]::WriteAllText((Join-Path $OutputDirectory "$selected-$fixture.log"), $output)
            [void]$dependencies.Add($path)
            foreach ($line in $output -split '\r?\n') {
                if ($line -match '([A-Za-z]:[\\/].*?\.(?:h|hpp|inl|inc))\s*$' -and [IO.File]::Exists($Matches[1])) { [void]$dependencies.Add([IO.Path]::GetFullPath($Matches[1])) }
            }
            if ($fixture -in $positiveGameplay -and $output -match '[\\/](ObjectTable|World|EngineRuntime|IRenderBackend|IRenderDevice|SceneRenderer)\.h') {
                throw "[ObjectContracts.GameplayIncludes] $selected ordinary authoring included a native integration header: $output"
            }
            $isPositive = ($fixture -in @('positive.cpp','baseline-unrestricted.cpp') -or $fixture -in $positiveGameplay -or $headerCases.ContainsKey($fixture))
            if ($isPositive) {
                if ($code -ne 0) { throw "[ObjectContracts.Positive] $selected $fixture failed: $output" }
            } elseif ($fixture -eq 'forbidden-source-signature.cpp') {
                if ($code -eq 0 -or $output -notmatch 'C2440|incompatible|cannot initialize' -or $output -match 'file not found|cannot open include') { throw "[ObjectContracts.SourceSignature] $selected wrong application signature compiled or failed for wrong reason: $output" }
            } elseif ($fixture -in @('gameplay-forbidden-inherited-metadata.cpp','gameplay-invalid-component-inherited-metadata.cpp')) {
                if ($code -eq 0 -or $output -notmatch 'needs its own JET_OBJECT_BODY' -or $output -notmatch 'C2338|static assertion failed|static_assert failed') { throw "[ObjectContracts.Metadata] $selected inherited metadata compiled or failed for wrong reason: $output" }
            } elseif ($code -eq 0 -or $output -notmatch 'C2039|C2248|C266[0145]|no member named|no matching constructor|private member|private constructor' -or $output -match 'file not found|cannot open include|unknown type name') {
                throw "[ObjectContracts.Negative] $selected $fixture failed for wrong reason or compiled: $output"
            }
            Write-Host "[PASS] $selected compile contract: $fixture (exit=$code)"
            $records += @{ Id = $fixture; Status = 'Passed'; CompilerExitCode = $code; ExpectedFailure = (-not $isPositive) }
        }
    } finally {
        if ($selected -eq 'Windows') { foreach ($name in $savedEnvironment.Keys) { [Environment]::SetEnvironmentVariable($name,$savedEnvironment[$name],'Process') } }
    }
    @{ SchemaVersion = 1; Status = 'Passed'; Platform = $selected; EnvironmentInitializations = $(if ($selected -eq 'Windows') { 1 } else { 0 }); DurationMilliseconds = $watch.ElapsedMilliseconds; Cases = $records; Dependencies = @(Get-ContractFileRecords @($dependencies)) } |
        ConvertTo-Json -Depth 8 | Set-Content -Encoding UTF8 (Join-Path $OutputDirectory "$selected-contracts.json")
}
