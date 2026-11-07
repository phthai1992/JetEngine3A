[CmdletBinding()]
param([ValidateSet('Windows','Android','All')][string]$Platform='All',[string]$BaselineRoot,[string]$OutputDirectory,[switch]$GameplayOnly)
$ErrorActionPreference='Stop'
$repoRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
. (Join-Path $repoRoot 'Tests/Validation/ValidationEvidence.ps1')
. (Join-Path $repoRoot 'Tests/Validation/ValidationReuse.ps1')
if(-not $OutputDirectory){$OutputDirectory=Join-Path $repoRoot 'Saved/Validation/object-api-contracts'}
New-Item -ItemType Directory -Force $OutputDirectory|Out-Null
$includeRoot=if($BaselineRoot){[IO.Path]::GetFullPath($BaselineRoot)}else{$repoRoot}
$includes=@('Core','ObjectRuntime','Application','Asset','RenderCore','World','EngineRuntime')|ForEach-Object {Join-Path $includeRoot "Engine/Source/Runtime/$_/Public"}
$fixtureRoot=Join-Path $repoRoot 'Engine/Source/Runtime/ObjectRuntime/Tests/Contracts'
$fixtures=if($BaselineRoot){@('baseline-unrestricted.cpp')}else{@('positive.cpp','forbidden-flush.cpp','forbidden-control.cpp','forbidden-unregister.cpp','forbidden-scope.cpp','forbidden-source-signature.cpp','forbidden-level-owner.cpp')}
$platforms=if($Platform -eq 'All'){@('Windows','Android')}else{@($Platform)}
foreach($selected in $platforms){
    $watch=[Diagnostics.Stopwatch]::StartNew()
    $records=@()
    $dependencies=[Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
    $headerCases=@{}
    $gameplayCases=@{}
    $selectedFixtures=@($fixtures)
    if(-not $BaselineRoot){
        $headerGraph=& (Join-Path $repoRoot 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -Platform $selected
        $publicIncludes=@($headerGraph.Modules|ForEach-Object {$_.PublicRoots}|ForEach-Object {Join-Path $repoRoot $_})
        foreach($module in $headerGraph.Modules){
            $index=0
            foreach($publicRoot in $module.PublicRoots){
                $fullRoot=Join-Path $repoRoot $publicRoot
                if(-not(Test-Path -LiteralPath $fullRoot)){continue}
                foreach($header in Get-ChildItem -LiteralPath $fullRoot -Recurse -File|Where-Object Extension -in @('.h','.hpp')|Sort-Object FullName){
                    $label="header-$($module.Name)-$index.cpp";$index++
                    $sourcePath=Join-Path $OutputDirectory $label
                    [IO.File]::WriteAllText($sourcePath,'#include "'+$header.FullName.Replace('\','/')+'"'+"`n")
                    $math=$module.Capabilities -contains 'FoundationMath' -or @($headerGraph.Projects|Where-Object {
                        $_.UsesFoundationMath -and @($_.Sources|Where-Object {$_.StartsWith($module.Root+'/')}).Count
                    }).Count -gt 0
                    $roots=@($publicIncludes)
                    if($math){$roots+=@((Join-Path $repoRoot 'Engine/Source/Runtime'),(Join-Path $repoRoot 'Engine/Foundation/TheForge'))}
                    $headerCases[$label]=@{Path=$sourcePath;Includes=$roots}
                    $selectedFixtures+=$label
                }
            }
        }
        if(-not $headerCases.Count){throw '[ObjectContracts.Headers] no public headers discovered.'}
        $gameplayRoot=Join-Path $repoRoot 'Framework/Source/GameFramework/Tests/Contracts'
        $gameplayIncludes=@(
            'Framework/Source/GameFramework/Public','Engine/Source/Runtime/Core/Public',
            'Engine/Source/Runtime/Application/Public','Engine/Source/Runtime/ObjectRuntime/Public',
            'Engine/Source/Runtime/Asset/Public','Engine/Source/Runtime','Engine/Foundation/TheForge'
        )|ForEach-Object {Join-Path $repoRoot $_}
        if($GameplayOnly){$selectedFixtures=@();$headerCases=@{}}
        $contractCatalog=Import-PowerShellDataFile (Join-Path $repoRoot 'Tests/Validation/JetEngineValidation.psd1')
        $managerContracts=$contractCatalog.GameFrameworkCompileContracts
        $positiveGameplay=@('gameplay-positive-authoring.cpp')+@($managerContracts.Positive|ForEach-Object {'gameplay-'+$_})
        foreach($name in (@('positive-authoring.cpp','forbidden-authority.cpp','forbidden-control-recovery.cpp','forbidden-inherited-metadata.cpp')+@($managerContracts.Positive)+@($managerContracts.ExpectedFailure))){
            $label='gameplay-'+$name
            $gameplayCases[$label]=@{Path=(Join-Path $gameplayRoot $name);Includes=$gameplayIncludes}
            $selectedFixtures+=$label
        }
    }
    if($selected -eq 'Windows'){
        $vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
        $vs=& $vswhere -products * -latest -property installationPath
        $developer=Join-Path $vs 'Common7/Tools/VsDevCmd.bat'
        if(-not(Test-Path -LiteralPath $developer)){throw '[ObjectContracts.Toolchain] MSVC unavailable.'}
        $batch=Join-Path $OutputDirectory 'environment.cmd'
        [IO.File]::WriteAllText($batch,'@call "'+$developer+'" -no_logo -arch=amd64 -host_arch=amd64 -vcvars_ver=14.29 >nul'+"`r`n"+'@if errorlevel 1 exit /b %errorlevel%'+"`r`n"+'@set'+"`r`n")
        $environment=(& $env:ComSpec /d /c ('"'+$batch+'"')|Out-String)
        if($LASTEXITCODE -ne 0){throw '[ObjectContracts.Toolchain] developer environment initialization failed.'}
        $savedEnvironment=@{}
        foreach($line in $environment -split '\r?\n'){
            if($line -match '^([^=]+)=(.*)$'){
                $name=$Matches[1];$value=$Matches[2]
                $savedEnvironment[$name]=[Environment]::GetEnvironmentVariable($name,'Process')
                [Environment]::SetEnvironmentVariable($name,$value,'Process')
            }
        }
        $compiler=Join-Path $env:VCToolsInstallDir 'bin/Hostx64/x64/cl.exe'
        if(-not(Test-Path -LiteralPath $compiler)){throw '[ObjectContracts.Toolchain] selected MSVC compiler unavailable.'}
    }else{
        $graph=& (Join-Path $repoRoot 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -Platform Android
        $sdk=if($env:ANDROID_SDK_ROOT){$env:ANDROID_SDK_ROOT}else{$env:ANDROID_HOME}
        $prebuilt=Join-Path $sdk "ndk/$($graph.Target.NdkRevision)/toolchains/llvm/prebuilt/windows-x86_64"
        $clang=Join-Path $prebuilt 'bin/clang++.exe'
        if(-not(Test-Path -LiteralPath $clang)){throw '[ObjectContracts.Toolchain] NDK Clang unavailable.'}
    }
    try { foreach($fixture in $selectedFixtures){
        $path=if($headerCases.ContainsKey($fixture)){$headerCases[$fixture].Path}elseif($gameplayCases.ContainsKey($fixture)){$gameplayCases[$fixture].Path}else{Join-Path $fixtureRoot $fixture}
        $caseIncludes=if($headerCases.ContainsKey($fixture)){$headerCases[$fixture].Includes}elseif($gameplayCases.ContainsKey($fixture)){$gameplayCases[$fixture].Includes}else{$includes}
        if($fixture -eq 'forbidden-level-owner.cpp'){$caseIncludes+=@((Join-Path $repoRoot 'Engine/Source/Runtime'),(Join-Path $repoRoot 'Engine/Foundation/TheForge'))}
        $previous=$ErrorActionPreference;$ErrorActionPreference='Continue'
        try {
            if($selected -eq 'Windows'){
                $arguments=@('/nologo','/std:c++17','/EHsc','/showIncludes','/c',$path,('/Fo'+(Join-Path $OutputDirectory ($fixture+'.obj'))),('/I'+$env:UniversalCRTSdkDir+'Include\'+$env:UCRTVersion+'\ucrt'))+@($caseIncludes|ForEach-Object {'/I'+$_})
                $output=(& $compiler @arguments 2>&1|Out-String);$code=$LASTEXITCODE
            }else{
                $arguments=@('--target=aarch64-none-linux-android30',"--sysroot=$prebuilt/sysroot","--gcc-toolchain=$prebuilt",'-DANDROID_ARM_NEON','-D_HAS_EXCEPTIONS=0','-std=c++17','-fsyntax-only',('-I'+(Join-Path $sdk "ndk/$($graph.Target.NdkRevision)/sources/android/native_app_glue")),$path)+@($caseIncludes|ForEach-Object {if($_ -match '[\\/]Core[\\/]Public$'){'-iquote'+$_}else{'-I'+$_}})
                $arguments+='-H'
                $output=(& $clang @arguments 2>&1|Out-String);$code=$LASTEXITCODE
            }
        }finally{$ErrorActionPreference=$previous}
        [IO.File]::WriteAllText((Join-Path $OutputDirectory "$selected-$fixture.log"),$output)
        [void]$dependencies.Add($path)
        foreach($line in $output -split '\r?\n'){
            # MSVC /showIncludes and Clang -H both retain absolute dependency paths.
            if($line -match '([A-Za-z]:[\\/].*?\.(?:h|hpp|inl|inc))\s*$' -and (Test-Path -LiteralPath $Matches[1] -PathType Leaf)){
                [void]$dependencies.Add([IO.Path]::GetFullPath($Matches[1]))
            }
        }
        # ClassInfo/Object and ObjectTable share one ObjectRuntime public root.
        # Check actual dependencies rather than falsely requiring that sibling
        # header to be undiscoverable through its owning module's public root.
        if($fixture -in $positiveGameplay -and
            $output -match '[\\/](ObjectTable|World|EngineRuntime|IGraphicsDevice|SceneRenderer)\.h'){
            throw "[ObjectContracts.GameplayIncludes] $selected ordinary authoring included a native integration header: $output"
        }
        if($fixture -in @('positive.cpp','baseline-unrestricted.cpp') -or $fixture -in $positiveGameplay -or $headerCases.ContainsKey($fixture)){
            if($code -ne 0){throw "[ObjectContracts.Positive] $selected $fixture failed: $output"}
        }elseif($fixture -eq 'forbidden-source-signature.cpp'){
            if($code -eq 0 -or $output -notmatch 'C2440|incompatible|cannot initialize' -or $output -match 'file not found|cannot open include'){
                throw "[ObjectContracts.SourceSignature] $selected wrong application signature compiled or failed for the wrong reason: $output"
            }
        }elseif($fixture -in @('gameplay-forbidden-inherited-metadata.cpp','gameplay-invalid-component-inherited-metadata.cpp')){
            if($code -eq 0 -or $output -notmatch 'needs its own JET_OBJECT_BODY' -or $output -notmatch 'C2338|static assertion failed|static_assert failed'){
                throw "[ObjectContracts.Metadata] $selected inherited metadata compiled or failed for the wrong reason: $output"
            }
        }elseif($code -eq 0 -or $output -notmatch 'C2039|C2248|C266[0145]|no member named|no matching constructor|private member|private constructor' -or
            $output -match 'file not found|cannot open include|unknown type name'){
            throw "[ObjectContracts.Negative] $selected $fixture failed for the wrong reason or compiled: $output"
        }
        Write-Host "[PASS] $selected compile contract: $fixture (exit=$code)"
        $records+=@{Id=$fixture;Status='Passed';CompilerExitCode=$code;ExpectedFailure=($fixture -notin @('positive.cpp','baseline-unrestricted.cpp') -and $fixture -notin $positiveGameplay -and -not $headerCases.ContainsKey($fixture))}
    }} finally {
        if($selected -eq 'Windows'){
            foreach($name in $savedEnvironment.Keys){[Environment]::SetEnvironmentVariable($name,$savedEnvironment[$name],'Process')}
        }
    }
    @{SchemaVersion=1;Status='Passed';Platform=$selected;EnvironmentInitializations=$(if($selected -eq 'Windows'){1}else{0})
      DurationMilliseconds=$watch.ElapsedMilliseconds;Cases=$records;Dependencies=@(Get-JetFileRecords @($dependencies))}|
        ConvertTo-Json -Depth 8|Set-Content -Encoding UTF8 (Join-Path $OutputDirectory "$selected-contracts.json")
}
