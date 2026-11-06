[CmdletBinding()]
param(
    [ValidateSet('Windows','Android','All')][string]$Platform='Windows',
    [ValidateSet('Debug','Release','Automation','All')][string]$Configuration='Debug',
    [ValidateSet('Fixtures','Native','Device','P1','P2')][string]$Scope='Fixtures',
    [ValidateSet('Sandbox','ContentValidation')][string]$Project='Sandbox',
    [ValidateSet('Legacy','PlayObjects','LevelStreaming')][string]$CompositionProfile='Legacy',
    [string]$DeviceSerial,
    [ValidateRange(0,65535)][int]$AdbServerPort=0,
    [string]$MilestoneEvidencePath,
    [ValidateRange(20,7200)][int]$P2DurationSeconds=1800,
    [ValidateSet('NativeArm64','MuMu')][string]$DeviceKind='NativeArm64',
    [switch]$SkipBuild,
    [string]$OutputDirectory
)
$ErrorActionPreference='Stop'
$repoRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
. (Join-Path $PSScriptRoot 'ValidationEvidence.ps1')
$inventory=Import-PowerShellDataFile (Join-Path $PSScriptRoot 'JetEngineValidation.psd1')
if($inventory.SchemaVersion -ne 1){throw '[Validation.Schema] expected inventory schema 1.'}
if(-not $OutputDirectory){$OutputDirectory=Join-Path $repoRoot ('Saved/Validation/'+[DateTime]::UtcNow.ToString('yyyyMMddTHHmmss')+'-'+[guid]::NewGuid().ToString('N').Substring(0,8))}
$OutputDirectory=[IO.Path]::GetFullPath($OutputDirectory)
New-Item -ItemType Directory -Force $OutputDirectory | Out-Null
$platforms=if($Platform -eq 'All'){@('Windows','Android')}else{@($Platform)}
if($Scope -eq 'P2'){
    if(Test-Path (Join-Path $OutputDirectory 'summary.json')){throw '[P2.Output] Existing summary is immutable; choose a fresh evidence directory.'}
    if($MilestoneEvidencePath){
        $legs=@(Assert-JetMilestoneEvidence $MilestoneEvidencePath $repoRoot $inventory.P2RequiredLegs)
        @{SchemaVersion=1;Scope='P2';Status='Passed';Source=(Get-JetSourceIdentity $repoRoot);RequiredLegs=$legs;BundleHash=(Get-FileHash $MilestoneEvidencePath).Hash}|ConvertTo-Json -Depth 16|Set-Content -Encoding UTF8 (Join-Path $OutputDirectory 'summary.json')
        Write-Host "P2 reviewed evidence passed: $OutputDirectory"
        exit 0
    }
    if($Configuration -ne 'Debug'){throw '[P2.Configuration] Live capture currently supports Debug only; use explicit reviewed evidence for complete contribution coverage.'}
    $outcomes=@()
    foreach($selectedPlatform in $platforms){
        $liveOutput=Join-Path $OutputDirectory ($selectedPlatform+'-Live')
        try{& (Join-Path $PSScriptRoot 'run-p2-live.ps1') -Platform $selectedPlatform -Project $Project -DurationSeconds $P2DurationSeconds -DeviceSerial $DeviceSerial -OutputDirectory $liveOutput}catch{Write-Host $_.Exception.Message}
        if(Test-Path (Join-Path $liveOutput 'report.json')){& (Join-Path $PSScriptRoot 'assess-p2-live.ps1') -EvidenceDirectory $liveOutput}
        $reportPath=Join-Path $liveOutput 'report.json'
        if(Test-Path $reportPath){$outcomes+=Read-JetJson $reportPath}else{$outcomes+=@{Platform=$selectedPlatform;Status='Failed';Reason='Live runner produced no report.'}}
    }
    # This is an executable partial acceptance path. Missing legs never inherit
    # a Passed status from old P1 or isolated Core-only soak reports.
    @{SchemaVersion=1;Scope='P2';Status=$(if(@($outcomes|Where-Object {$_.Status -eq 'Failed'}).Count){'Failed'}else{'Inconclusive'});Reports=$outcomes;Remaining=@('Complete approved workload curves','Race capability assessment','Full GPU/frame budgets','Selected-device thermal accommodation')}|ConvertTo-Json -Depth 16|Set-Content -Encoding UTF8 (Join-Path $OutputDirectory 'summary.json')
    Write-Host "P2 evidence: $OutputDirectory; milestone remains Inconclusive pending all required legs."
    exit 2
}
$allPassed=$true
$reports=@()
$verifiedHeaderPlatforms=@{}
function Run-Command([string]$Executable,[string[]]$Arguments,[string]$Log,[hashtable]$Environment=@{}) {
    $previous=$ErrorActionPreference;$ErrorActionPreference='Continue'
    $oldEnvironment=@{}
    try {
        foreach($key in $Environment.Keys){$oldEnvironment[$key]=[Environment]::GetEnvironmentVariable($key,'Process');[Environment]::SetEnvironmentVariable($key,$Environment[$key],'Process')}
        $output=(& $Executable @Arguments 2>&1|Out-String);$code=$LASTEXITCODE
    } finally {
        foreach($key in $oldEnvironment.Keys){[Environment]::SetEnvironmentVariable($key,$oldEnvironment[$key],'Process')}
        $ErrorActionPreference=$previous
    }
    [IO.File]::WriteAllText($Log,$output)
    return @{Output=$output;ExitCode=$code}
}
foreach($selectedPlatform in $platforms) {
    $graph=& (Join-Path $repoRoot 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -Platform $selectedPlatform -Project $Project -CompositionProfile $CompositionProfile
    $configs=if($Configuration -eq 'All'){@($inventory.Configurations[$selectedPlatform])}else{@($Configuration)}
    if(@($configs|Where-Object {$_ -notin $inventory.Configurations[$selectedPlatform]}).Count){throw '[Validation.Configuration] unsupported platform/configuration pair.'}
    foreach($config in $configs){
        $runDirectory=Join-Path $OutputDirectory "$selectedPlatform-$config"
        New-Item -ItemType Directory -Force $runDirectory | Out-Null
        $source=Get-JetSourceIdentity $repoRoot
        $report=@{SchemaVersion=1;UtcTimestamp=[DateTime]::UtcNow.ToString('o');Platform=$selectedPlatform;Configuration=$config
            Revision=$source.Revision;DirtyFingerprint=$source.DirtyFingerprint;CatalogHash=$graph.GraphProvenance.CatalogHash
            BuildFingerprint=$source.BuildFingerprint
            Scope=$Scope;Project=$Project;CompositionProfile=$CompositionProfile;Suites=@();Status='Failed'}
        try {
            if($Scope -eq 'Fixtures') {
                foreach($check in $inventory.FixtureChecks|Where-Object {-not $_.Platforms -or $selectedPlatform -in $_.Platforms}){
                    $argsList=@('-NoProfile','-ExecutionPolicy','Bypass','-File',(Join-Path $repoRoot $check.Script))+@($check.Arguments)
                    if($check.Id -in @('ModuleDependencies','ModuleDocumentation')){$argsList+=@('-Platform',$selectedPlatform)}
                    if($check.Id -eq 'ModuleDependencies'){$argsList+=@('-CompositionProfile',$CompositionProfile,'-Project',$Project)}
                    $timer=[Diagnostics.Stopwatch]::StartNew()
                    $result=Run-Command powershell.exe $argsList (Join-Path $runDirectory ($check.Id+'.log'))
                    $script=Join-Path $repoRoot $check.Script
                    $report.Suites+=@{Id=$check.Id;Status=$(if($result.ExitCode -eq 0){'Passed'}else{'Failed'});Kind='Script';ExitCode=$result.ExitCode
                        Artifact=$script;ArtifactHash=(Get-FileHash -LiteralPath $script -Algorithm SHA256).Hash;DurationMilliseconds=$timer.ElapsedMilliseconds}
                }
                $report.Toolchain=@{PowerShell=$PSVersionTable.PSVersion.ToString()}
            } else {
                $active=@($inventory.Suites|Where-Object {$_[$selectedPlatform]})
                if(@(Compare-Object @($active|ForEach-Object {$_[$selectedPlatform]}|Sort-Object) @($graph.NativeSuites|Sort-Object)).Count){throw '[Validation.Inventory] catalog and validation native inventories differ.'}
                foreach($suite in $active){
                    $ownedTarget=@($graph.Projects|Where-Object Name -eq $suite[$selectedPlatform])
                    if($ownedTarget.Count -ne 1 -or $ownedTarget[0].Owner -ne $suite.Owner){throw "[Validation.Owner] suite/target owner mismatch: $($suite.Id)"}
                }
                $artifactRecords=@()
                foreach($targetName in $graph.NativeSuites){
                    $target=@($graph.Projects|Where-Object Name -eq $targetName)[0]
                    $artifact=if($selectedPlatform -eq 'Windows'){
                        $outputName=if($target.OutputName){$target.OutputName}else{$target.Name}
                        Join-Path $repoRoot "$($graph.Paths.WindowsBinaryRoot)/$config/$outputName.exe"
                    }else{Join-Path $repoRoot $graph.Outputs[$target.StableOutputKey][$config]}
                    $artifactRecords+=@{Target=$targetName;Path=$artifact}
                }
                if(-not $SkipBuild){
                    $prototypeCook=Run-Command powershell.exe @('-NoProfile','-ExecutionPolicy','Bypass','-File',(Join-Path $repoRoot 'Tests/Integration/prepare-world-level-prototypes.ps1'),'-OutputDirectory',(Join-Path $repoRoot 'DerivedData/WorldLevelPrototypes')) (Join-Path $runDirectory 'prototype-cook.log')
                    if($prototypeCook.ExitCode -ne 0){throw '[Validation.Prototype] project-owned host cook failed.'}
                    $fixtureDirectory=Join-Path $runDirectory 'cooked-fixtures'
                    $fixtures=Run-Command powershell.exe @('-NoProfile','-ExecutionPolicy','Bypass','-File',(Join-Path $repoRoot 'Tests/Content/GenerateCookedFixtures.ps1'),'-OutputDirectory',$fixtureDirectory,'-IncludeWorldLevelPrototypes','-IncludeLevelStartup','-StartupPlatform',$selectedPlatform) (Join-Path $runDirectory 'generate-cooked-fixtures.log')
                    if($fixtures.ExitCode -ne 0){throw '[Validation.Content] fixture generation failed.'}
                    $entryFixtures=Run-Command powershell.exe @('-NoProfile','-ExecutionPolicy','Bypass','-File',(Join-Path $repoRoot 'Tests/Integration/prepare-level-entry-prototypes.ps1'),'-FixtureDirectory',$fixtureDirectory,'-OutputDirectory',$fixtureDirectory,'-EvidenceDirectory',(Join-Path $runDirectory 'entry-preparation')) (Join-Path $runDirectory 'entry-preparation.log')
                    if($entryFixtures.ExitCode -ne 0){throw '[Validation.LevelEntry] independent real-codec Level-entry preparation failed.'}
                    if($selectedPlatform -eq 'Windows'){
                        $generate=Run-Command powershell.exe @('-NoProfile','-ExecutionPolicy','Bypass','-File',(Join-Path $repoRoot 'Scripts/Build/Windows/GenerateJetEngineSolution.ps1'),'-CompositionProfile',$CompositionProfile) (Join-Path $runDirectory 'generate.log')
                        if($generate.ExitCode -ne 0){throw '[Validation.Build] Windows generation failed.'}
                        $vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
                        $msbuild=& $vswhere -products * -latest -find 'MSBuild/**/Bin/MSBuild.exe'|Select-Object -First 1
                        if(-not $msbuild){throw '[Validation.Build] MSBuild unavailable.'}
                        $build=Run-Command $msbuild @((Join-Path $repoRoot "$($graph.Paths.WindowsBuildRoot)/JetEngine.sln"),"/p:Configuration=$config;Platform=x64",'/m','/nologo') (Join-Path $runDirectory 'build.log')
                        $compiler=& $vswhere -products * -latest -find 'VC/Tools/MSVC/14.29.*/bin/Hostx64/x64/cl.exe'|Select-Object -First 1
                        $toolchain=@{MSBuild=$msbuild;Version=(& $msbuild -version -nologo|Out-String).Trim();PlatformToolset=$graph.Foundation.Toolset
                            Compiler=$compiler;CompilerVersion=$(if($compiler){[Diagnostics.FileVersionInfo]::GetVersionInfo($compiler).FileVersion}else{'Unavailable'})}
                    }else{
                        $build=Run-Command powershell.exe @('-NoProfile','-ExecutionPolicy','Bypass','-File',(Join-Path $repoRoot 'Scripts/Build/Android/BuildJetEngineAndroid.ps1'),'-RepositoryRoot',$repoRoot,'-Configuration',$config,'-Project',$Project,'-CompositionProfile',$CompositionProfile) (Join-Path $runDirectory 'build.log')
                        $sdk=if($env:ANDROID_SDK_ROOT){$env:ANDROID_SDK_ROOT}else{$env:ANDROID_HOME}
                        $clang=Join-Path $sdk "ndk/$($graph.Target.NdkRevision)/toolchains/llvm/prebuilt/windows-x86_64/bin/clang++.exe"
                        $toolchain=@{Clang=$clang;Version=(& $clang --version|Out-String).Trim();Ndk=$graph.Target.NdkRevision}
                    }
                    if($build.ExitCode -ne 0){throw '[Validation.Build] native build failed; inspect build.log.'}
                    foreach($record in $artifactRecords){$record.Hash=(Get-FileHash -LiteralPath $record.Path -Algorithm SHA256).Hash}
                    $fixtureInputs=@(Get-ChildItem -LiteralPath $fixtureDirectory -Recurse -File|ForEach-Object {
                        @{Path=$_.FullName;Hash=(Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash}
                    })
                    $toolFiles=if($selectedPlatform -eq 'Windows'){@($compiler,$msbuild)}else{@($clang)}
                    $toolArtifacts=@($toolFiles|ForEach-Object {@{Path=$_;Hash=(Get-FileHash -LiteralPath $_).Hash}})
                    $receipt=@{Revision=$source.Revision;DirtyFingerprint=$source.DirtyFingerprint;CatalogHash=$graph.GraphProvenance.CatalogHash
                        BuildFingerprint=$source.BuildFingerprint
                        Platform=$selectedPlatform;Configuration=$config;Project=$Project;Composition=(Get-JetCompositionIdentity $repoRoot $selectedPlatform $graph)
                        ProductionArtifact=(Get-JetProductionArtifact $repoRoot $selectedPlatform $config $graph);ToolchainArtifacts=$toolArtifacts
                        Artifacts=$artifactRecords;InputArtifacts=$fixtureInputs;FixtureDirectory=$fixtureDirectory;Toolchain=$toolchain}
                    $receiptPath=Get-JetBuildReceiptPath $repoRoot $selectedPlatform $config $graph
                    $receiptDir=Split-Path -Parent $receiptPath
                    New-Item -ItemType Directory -Force $receiptDir|Out-Null
                    $receipt|ConvertTo-Json -Depth 10|Set-Content -Encoding UTF8 $receiptPath
                    if($selectedPlatform -eq 'Windows' -and $CompositionProfile -ne 'Legacy'){
                        # The Windows solution builds every production project,
                        # and CombinedTests executes both independent games.
                        # Bind each built application to its own selection and
                        # artifact rather than pretending Android builds both.
                        foreach($builtProject in @($graph.Projects|Where-Object {$_.Project}|ForEach-Object Project|Sort-Object -Unique)){
                            $projectGraph=& (Join-Path $repoRoot 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -Platform Windows -Project $builtProject -CompositionProfile $CompositionProfile
                            $projectReceipt=$receipt.Clone();$projectReceipt.Project=$builtProject
                            $projectReceipt.Composition=Get-JetCompositionIdentity $repoRoot Windows $projectGraph
                            $projectReceipt.ProductionArtifact=Get-JetProductionArtifact $repoRoot Windows $config $projectGraph
                            $projectPath=Get-JetBuildReceiptPath $repoRoot Windows $config $projectGraph
                            New-Item -ItemType Directory -Force (Split-Path $projectPath -Parent)|Out-Null
                            $projectReceipt|ConvertTo-Json -Depth 10|Set-Content -Encoding UTF8 $projectPath
                            $projectReceipt|ConvertTo-Json -Depth 10|Set-Content -Encoding UTF8 (Join-Path $runDirectory "build-receipt-$builtProject.json")
                        }
                        $report.BuiltProjects=@($graph.Projects|Where-Object {$_.Project}|ForEach-Object Project|Sort-Object -Unique)
                    }
                }
                $receipt=Assert-JetBuildReceipt $repoRoot $selectedPlatform $config $graph
                $receipt|ConvertTo-Json -Depth 10|Set-Content -Encoding UTF8 (Join-Path $runDirectory 'build-receipt.json')
                if($receipt.Project -ne $Project){throw '[Validation.Project] Receipt belongs to another selected project.'}
                $report.Toolchain=$receipt.Toolchain
                $report.Composition=$receipt.Composition
                $report.ProductionArtifact=$receipt.ProductionArtifact
                $report.InputArtifacts=$receipt.InputArtifacts
                if(-not $verifiedHeaderPlatforms.ContainsKey($selectedPlatform)){
                    $contracts=Run-Command powershell.exe @('-NoProfile','-ExecutionPolicy','Bypass','-File',(Join-Path $repoRoot 'Tests/Architecture/verify-object-access-contracts.ps1'),'-Platform',$selectedPlatform,'-OutputDirectory',(Join-Path $runDirectory 'object-contracts')) (Join-Path $runDirectory 'object-contracts.log')
                    if($contracts.ExitCode -ne 0){throw '[Validation.Contracts] public object access compile contracts failed.'}
                    $verifiedHeaderPlatforms[$selectedPlatform]=Join-Path $runDirectory 'object-contracts'
                }
                $report.ObjectCompileContracts='Passed'
                $report.ObjectCompileEvidence=$verifiedHeaderPlatforms[$selectedPlatform]
                $includesPath=Join-Path $runDirectory 'compiler-includes.txt'
                $extraction=Run-Command powershell.exe @('-NoProfile','-ExecutionPolicy','Bypass','-File',(Join-Path $repoRoot 'Tests/Validation/export-compiler-includes.ps1'),'-Platform',$selectedPlatform,'-Configuration',$config,'-CompositionProfile',$CompositionProfile,'-Project',$Project,'-OutputPath',$includesPath) (Join-Path $runDirectory 'compiler-includes.log')
                if($extraction.ExitCode -ne 0){throw '[Validation.Extraction] required compiler includes unavailable or incomplete.'}
                $report.CompilerIncludes=@{Status='Passed';Artifact=$includesPath;Hash=(Get-FileHash -LiteralPath $includesPath -Algorithm SHA256).Hash}
                $profile=Join-Path $repoRoot 'specs/010-architecture-remediation/p1-resource-budgets.md'
                $report.Profile=@{Id='010-initial-20261031';Hash=(Get-FileHash -LiteralPath $profile -Algorithm SHA256).Hash}
                if($selectedPlatform -eq 'Android'){
                    if(-not $DeviceSerial){throw '[Validation.Device] explicit authorized device serial required for Android execution.'}
                    if($AdbServerPort -and $DeviceSerial -match '^127\.0\.0\.1:\d+$'){
                        # A build/header pass can outlive an emulator transport.
                        # Start the selected local server with redirected handles
                        # so a spawned daemon cannot hold Run-Command's pipe open,
                        # then reconnect only the explicitly selected local serial.
                        $deviceSdk=if($env:ANDROID_SDK_ROOT){$env:ANDROID_SDK_ROOT}else{$env:ANDROID_HOME}
                        $adb=Join-Path $deviceSdk 'platform-tools/adb.exe'
                        $server=Start-Process -FilePath $adb -ArgumentList @('-P',[string]$AdbServerPort,'start-server') -WindowStyle Hidden -PassThru -RedirectStandardOutput (Join-Path $runDirectory 'adb-start.stdout.log') -RedirectStandardError (Join-Path $runDirectory 'adb-start.stderr.log')
                        $null=$server.Handle;$server.WaitForExit();$server.Refresh()
                        if($server.ExitCode -ne 0){throw '[Validation.Device] selected local ADB server failed to start.'}
                        $connection=Run-Command $adb @('-P',[string]$AdbServerPort,'connect',$DeviceSerial) (Join-Path $runDirectory 'adb-connect.log')
                        if($connection.ExitCode -ne 0){throw '[Validation.Device] selected local emulator reconnect failed.'}
                    }
                    $deviceEnvironment=if($AdbServerPort){@{ADB_SERVER_SOCKET="tcp:localhost:$AdbServerPort"}}else{@{}}
                    $deviceRun=Run-Command powershell.exe @('-NoProfile','-ExecutionPolicy','Bypass','-File',(Join-Path $repoRoot 'Tests/Integration/android-runtime-contracts.ps1'),'-DeviceSerial',$DeviceSerial,'-DeviceKind',$DeviceKind,'-Configuration',$config,'-CompositionProfile',$CompositionProfile,'-Project',$Project,'-OutputDirectory',$runDirectory) (Join-Path $runDirectory 'device.log') $deviceEnvironment
                    $deviceReport=Join-Path $runDirectory 'report.json'
                    if(-not(Test-Path -LiteralPath $deviceReport)){throw '[Validation.Device] device harness produced no report.'}
                    $native=Read-JetJson $deviceReport
                    $report.Suites=@($native.Suites);$report.Device=$native.Device
                    if($deviceRun.ExitCode -ne 0){throw '[Validation.Device] device native suites failed.'}
                }else{
                    foreach($suite in $active){
                        $artifact=@($artifactRecords|Where-Object Target -eq $suite.Windows)[0].Path
                        $timer=[Diagnostics.Stopwatch]::StartNew()
                        $result=Run-Command $artifact @() (Join-Path $runDirectory ($suite.Id+'.log')) @{JETENGINE_COOKED_FIXTURES=$receipt.FixtureDirectory}
                        $record=@{Id=$suite.Id;Kind=$suite.Kind;Status='Failed';ExitCode=$result.ExitCode;Artifact=$artifact;ArtifactHash=(Get-FileHash -LiteralPath $artifact -Algorithm SHA256).Hash
                            DurationMilliseconds=$timer.ElapsedMilliseconds;CaseCount=0;PassedCount=0}
                        if($suite.Kind -eq 'Tests' -and $result.Output -match '(?m)^(\d+)/(\d+) tests passed\s*$'){
                            $record.PassedCount=[int]$Matches[1];$record.CaseCount=[int]$Matches[2]
                        }
                        if($result.ExitCode -eq 0 -and ($suite.Kind -eq 'Compile' -or ($record.CaseCount -gt 0 -and $record.CaseCount -eq $record.PassedCount))){$record.Status='Passed'}
                        $report.Suites+=$record
                    }
                }
                foreach($suite in $inventory.Suites|Where-Object {-not $_[$selectedPlatform]}){
                    $reason=$suite[$selectedPlatform+'NotApplicable']
                    if(-not $reason){throw '[Validation.Applicability] missing declared exclusion rule.'}
                    $report.Suites+=@{Id=$suite.Id;Status='NotApplicable';Reason=$reason}
                }
                if($selectedPlatform -eq 'Android'){
                    $inspect=Run-Command powershell.exe @('-NoProfile','-ExecutionPolicy','Bypass','-File',(Join-Path $repoRoot 'Tests/Integration/android-package-validation.ps1'),'-Configuration',$config,'-Project',$Project,'-CompositionProfile',$CompositionProfile) (Join-Path $runDirectory 'package.log')
                    if($inspect.ExitCode -ne 0){throw '[Validation.Package] APK inspection failed.'}
                    $apk=Join-Path $repoRoot $graph.Outputs.Apks[$config]
                    $report.Package=@{Path=$apk;Hash=(Get-FileHash -LiteralPath $apk -Algorithm SHA256).Hash;Status='Passed'}
                }
            }
            $expected=@{Revision=$source.Revision;DirtyFingerprint=$source.DirtyFingerprint;CatalogHash=$graph.GraphProvenance.CatalogHash;Platform=$selectedPlatform;Configuration=$config
                Suites=$(if($Scope -eq 'Fixtures'){@($inventory.FixtureChecks|Where-Object {-not $_.Platforms -or $selectedPlatform -in $_.Platforms}|ForEach-Object Id)}else{@($inventory.Suites.Id)})}
            $rules=@{};foreach($suite in $inventory.Suites){if($suite[$selectedPlatform+'NotApplicable']){$rules[$suite.Id]=$suite[$selectedPlatform+'NotApplicable']}}
            Assert-JetEvidence $report $expected $rules
            if($Scope -in @('Device','P1')){
                $report.RequiredLegs=@(Assert-JetMilestoneEvidence $MilestoneEvidencePath $repoRoot @($inventory.P1RequiredLegs.Id))
                $report.MilestoneEvidence=@{Path=$MilestoneEvidencePath;Hash=(Get-FileHash -LiteralPath $MilestoneEvidencePath).Hash}
            }
            $report.Status='Passed'
        }catch{$report.Reason=$_.Exception.Message;$allPassed=$false}
        $reports+=$report
        $report|ConvertTo-Json -Depth 16|Set-Content -Encoding UTF8 (Join-Path $runDirectory 'report.json')
        Write-Host "$selectedPlatform/$config/$Scope : $($report.Status) $($report.Reason)"
    }
}
@{SchemaVersion=1;Status=$(if($allPassed){'Passed'}else{'Failed'});Reports=$reports}|ConvertTo-Json -Depth 18|Set-Content -Encoding UTF8 (Join-Path $OutputDirectory 'summary.json')
Write-Host "Validation evidence: $OutputDirectory"
if(-not $allPassed){exit 1}
