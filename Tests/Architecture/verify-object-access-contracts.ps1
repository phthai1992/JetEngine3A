[CmdletBinding()]
param([ValidateSet('Windows','Android','All')][string]$Platform='All',[string]$BaselineRoot,[string]$OutputDirectory)
$ErrorActionPreference='Stop'
$repoRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
if(-not $OutputDirectory){$OutputDirectory=Join-Path $repoRoot 'Saved/Validation/object-api-contracts'}
New-Item -ItemType Directory -Force $OutputDirectory|Out-Null
$includeRoot=if($BaselineRoot){[IO.Path]::GetFullPath($BaselineRoot)}else{$repoRoot}
$includes=@('Core','ObjectRuntime','Application','Asset','RenderCore','World','EngineRuntime')|ForEach-Object {Join-Path $includeRoot "Engine/Source/Runtime/$_/Public"}
$fixtureRoot=Join-Path $repoRoot 'Engine/Source/Runtime/ObjectRuntime/Tests/Contracts'
$fixtures=if($BaselineRoot){@('baseline-unrestricted.cpp')}else{@('positive.cpp','forbidden-flush.cpp','forbidden-control.cpp','forbidden-unregister.cpp','forbidden-scope.cpp')}
$platforms=if($Platform -eq 'All'){@('Windows','Android')}else{@($Platform)}
foreach($selected in $platforms){
    $headerCases=@{}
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
    }
    if($selected -eq 'Windows'){
        $vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
        $vs=& $vswhere -products * -latest -property installationPath
        $developer=Join-Path $vs 'Common7/Tools/VsDevCmd.bat'
        if(-not(Test-Path -LiteralPath $developer)){throw '[ObjectContracts.Toolchain] MSVC unavailable.'}
    }else{
        $graph=& (Join-Path $repoRoot 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -Platform Android
        $sdk=if($env:ANDROID_SDK_ROOT){$env:ANDROID_SDK_ROOT}else{$env:ANDROID_HOME}
        $prebuilt=Join-Path $sdk "ndk/$($graph.Target.NdkRevision)/toolchains/llvm/prebuilt/windows-x86_64"
        $clang=Join-Path $prebuilt 'bin/clang++.exe'
        if(-not(Test-Path -LiteralPath $clang)){throw '[ObjectContracts.Toolchain] NDK Clang unavailable.'}
    }
    foreach($fixture in $selectedFixtures){
        $path=if($headerCases.ContainsKey($fixture)){$headerCases[$fixture].Path}else{Join-Path $fixtureRoot $fixture}
        $caseIncludes=if($headerCases.ContainsKey($fixture)){$headerCases[$fixture].Includes}else{$includes}
        $previous=$ErrorActionPreference;$ErrorActionPreference='Continue'
        try {
            if($selected -eq 'Windows'){
                $arguments=@('/nologo','/std:c++17','/EHsc','/c',('"'+$path+'"'),('/Fo"'+(Join-Path $OutputDirectory ($fixture+'.obj'))+'"'))+@($caseIncludes|ForEach-Object {'/I"'+$_+'"'})
                $batch=Join-Path $OutputDirectory 'compile.cmd'
                [IO.File]::WriteAllText($batch,'@call "'+$developer+'" -no_logo -arch=amd64 -host_arch=amd64 -vcvars_ver=14.29'+"`r`n"+'@if errorlevel 1 exit /b %errorlevel%'+"`r`n"+'@cl /I"%UniversalCRTSdkDir%Include\%UCRTVersion%\ucrt" '+($arguments -join ' ')+"`r`n"+'@exit /b %errorlevel%'+"`r`n")
                $output=(& $env:ComSpec /d /c ('"'+$batch+'"') 2>&1|Out-String);$code=$LASTEXITCODE
            }else{
                $arguments=@('--target=aarch64-none-linux-android30',"--sysroot=$prebuilt/sysroot","--gcc-toolchain=$prebuilt",'-DANDROID_ARM_NEON','-D_HAS_EXCEPTIONS=0','-std=c++17','-fsyntax-only',('-I'+(Join-Path $sdk "ndk/$($graph.Target.NdkRevision)/sources/android/native_app_glue")),$path)+@($caseIncludes|ForEach-Object {if($_ -match '[\\/]Core[\\/]Public$'){'-iquote'+$_}else{'-I'+$_}})
                $output=(& $clang @arguments 2>&1|Out-String);$code=$LASTEXITCODE
            }
        }finally{$ErrorActionPreference=$previous}
        [IO.File]::WriteAllText((Join-Path $OutputDirectory "$selected-$fixture.log"),$output)
        if($fixture -in @('positive.cpp','baseline-unrestricted.cpp') -or $headerCases.ContainsKey($fixture)){
            if($code -ne 0){throw "[ObjectContracts.Positive] $selected $fixture failed: $output"}
        }elseif($code -eq 0 -or $output -notmatch 'C2039|C2248|C266[0145]|no member named|no matching constructor' -or
            $output -match 'file not found|cannot open include|unknown type name'){
            throw "[ObjectContracts.Negative] $selected $fixture failed for the wrong reason or compiled: $output"
        }
        Write-Host "[PASS] $selected compile contract: $fixture (exit=$code)"
    }
}
