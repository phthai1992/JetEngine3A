[CmdletBinding()]
param([string]$RepositoryRoot,[ValidateSet('AssetCooker','WorldLevelTool','SandboxLevelStreamingContentCheck','ContentValidationLevelStreamingContentCheck')][string]$Target='AssetCooker')
$ErrorActionPreference='Stop'
if(!$RepositoryRoot){$RepositoryRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))}
$graph=& (Join-Path $PSScriptRoot 'ResolveJetEngineBuildGraph.ps1') -RepositoryRoot $RepositoryRoot -Platform Windows
$selected=@{};function Visit([string]$Name){
    if($selected.ContainsKey($Name)){return};$target=@($graph.Projects|Where-Object Name -eq $Name)
    if($target.Count -ne 1){throw "[Cooker.Build] missing catalog target $Name"}
    if($target[0].Owner -in @('FilamentBackend','Launcher') -or $Name -match '^Foundation'){throw '[Cooker.Build] native foundation dependency forbidden.'}
    $selected[$Name]=$target[0];foreach($reference in @($target[0].References|Where-Object {$_})){Visit $reference}
}
Visit $Target
$sources=@($selected.Values|ForEach-Object {$_.Sources}|Where-Object {$_}|Select-Object -Unique|Sort-Object)
$includes=@($selected.Values|ForEach-Object {$_.Includes}|Where-Object {$_}|Select-Object -Unique|Sort-Object)
$directory=Join-Path $RepositoryRoot ('Intermediate/HostTools/'+$Target);New-Item -ItemType Directory -Force $directory|Out-Null
$output=Join-Path $RepositoryRoot 'Binaries/HostTools';New-Item -ItemType Directory -Force $output|Out-Null
$executable=Join-Path $output ($Target+'.exe')
$projectFile=Join-Path $directory ($Target+'.vcxproj')
function Xml([string]$Value){[Security.SecurityElement]::Escape($Value)}
$sourceItems=(@($sources|ForEach-Object {'<ClCompile Include="'+(Xml (Join-Path $RepositoryRoot $_))+'" />'}) -join "`n")
$sdkIncludes=Join-Path ${env:ProgramFiles(x86)} 'Windows Kits/10/Include'
$ucrt=Get-ChildItem -LiteralPath $sdkIncludes -Directory|Sort-Object Name -Descending|ForEach-Object {Join-Path $_.FullName 'ucrt'}|Where-Object {Test-Path (Join-Path $_ 'math.h')}|Select-Object -First 1
if(!$ucrt){throw '[Cooker.Build] UCRT headers are required before the Core Math.h gateway.'}
$includePaths=(Xml $ucrt)+';'+(@($includes|ForEach-Object {Xml (Join-Path $RepositoryRoot $_)}) -join ';')
$defines=@($selected.Values|ForEach-Object {$_.Defines}|Where-Object {$_}|Select-Object -Unique) -join ';'
if($includes -contains 'Engine/Source/Runtime/Core/Public'){$includePaths+=';'+(Xml (Join-Path $RepositoryRoot 'Engine/Source/Runtime'))}
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$vsInstall=& $vswhere -products '*' -latest -property installationPath|Select-Object -First 1
$msbuild=& $vswhere -products '*' -latest -find 'MSBuild/**/Bin/MSBuild.exe'|Select-Object -First 1
if(!$msbuild -or !$vsInstall){throw '[Cooker.Build] Native MSBuild toolchain required.'}
$toolsets=@(Get-ChildItem -Path (Join-Path $vsInstall 'MSBuild/Microsoft/VC/*/Platforms/x64/PlatformToolsets/*') -Directory -ErrorAction SilentlyContinue|Select-Object -ExpandProperty Name|Sort-Object -Unique -Descending)
$platformToolset=if($toolsets.Count){$toolsets[0]}else{'v143'}
$project=@"
<Project DefaultTargets="Build" xmlns="http://schemas.microsoft.com/developer/msbuild/2003">
<ItemGroup Label="ProjectConfigurations"><ProjectConfiguration Include="Release|x64"><Configuration>Release</Configuration><Platform>x64</Platform></ProjectConfiguration></ItemGroup>
<PropertyGroup Label="Globals"><ProjectGuid>{16730B45-7BFC-4540-A7F3-0DEB06DB1BAE}</ProjectGuid><WindowsTargetPlatformVersion>10.0</WindowsTargetPlatformVersion><PreferredToolArchitecture>x64</PreferredToolArchitecture></PropertyGroup>
<Import Project="`$(VCTargetsPath)\Microsoft.Cpp.Default.props" />
<PropertyGroup Label="Configuration"><ConfigurationType>Application</ConfigurationType><PlatformToolset>$platformToolset</PlatformToolset></PropertyGroup>
<Import Project="`$(VCTargetsPath)\Microsoft.Cpp.props" />
<PropertyGroup><OutDir>$(Xml $output)\</OutDir><IntDir>$(Xml $directory)\obj\</IntDir><TargetName>$Target</TargetName></PropertyGroup>
<ItemDefinitionGroup><ClCompile><LanguageStandard>stdcpp17</LanguageStandard><ExceptionHandling>Sync</ExceptionHandling><RuntimeLibrary>MultiThreadedDLL</RuntimeLibrary><PreprocessorDefinitions>NDEBUG;JETENGINE_RELEASE;JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS=0;$defines;%(PreprocessorDefinitions)</PreprocessorDefinitions><AdditionalIncludeDirectories>$includePaths;%(AdditionalIncludeDirectories)</AdditionalIncludeDirectories></ClCompile><Link><SubSystem>Console</SubSystem><AdditionalOptions>/Brepro %(AdditionalOptions)</AdditionalOptions></Link></ItemDefinitionGroup>
<ItemGroup>$sourceItems</ItemGroup><Import Project="`$(VCTargetsPath)\Microsoft.Cpp.targets" /></Project>
"@
$projectChanged=!(Test-Path $projectFile) -or [IO.File]::ReadAllText($projectFile) -cne $project
if($projectChanged){[IO.File]::WriteAllText($projectFile,$project)}
if(!$projectChanged -and (Test-Path -LiteralPath $executable -PathType Leaf)){
    $exeTime=(Get-Item -LiteralPath $executable).LastWriteTimeUtc
    $stale=$false
    foreach($s in $sources){
        $sp=Join-Path $RepositoryRoot $s
        if((Test-Path -LiteralPath $sp -PathType Leaf) -and (Get-Item -LiteralPath $sp).LastWriteTimeUtc -gt $exeTime){$stale=$true;break}
    }
    if(!$stale){
        foreach($inc in $includes){
            $ip=Join-Path $RepositoryRoot $inc
            if(Test-Path -LiteralPath $ip -PathType Container){
                foreach($hdr in Get-ChildItem -LiteralPath $ip -File -Recurse -Include '*.h','*.hpp' -ErrorAction SilentlyContinue){
                    if($hdr.LastWriteTimeUtc -gt $exeTime){$stale=$true;break}
                }
            }
            if($stale){break}
        }
    }
    if(!$stale){return $executable}
}
$log=Join-Path $directory 'build.log'
$stdoutPath="$log.stdout";$stderrPath="$log.stderr"
$oldNodeReuse=[Environment]::GetEnvironmentVariable('MSBUILDDISABLENODEREUSE','Process')
[Environment]::SetEnvironmentVariable('MSBUILDDISABLENODEREUSE','1','Process')
$code=-1
try{
    $proc=Start-Process -FilePath $msbuild -ArgumentList ('"'+$projectFile+'" /p:Configuration=Release;Platform=x64;PreferredToolArchitecture=x64;TrackFileAccess=false /m:1 /nr:false /nologo /verbosity:minimal') -WorkingDirectory $RepositoryRoot -RedirectStandardOutput $stdoutPath -RedirectStandardError $stderrPath -NoNewWindow -PassThru
    $null=$proc.Handle;$proc.WaitForExit();$code=[int]$proc.ExitCode
}finally{
    [Environment]::SetEnvironmentVariable('MSBUILDDISABLENODEREUSE',$oldNodeReuse,'Process')
}
function Read-Shared([string]$p){if(!(Test-Path -LiteralPath $p -PathType Leaf)){return ''};$s=[IO.File]::Open($p,[IO.FileMode]::Open,[IO.FileAccess]::Read,[IO.FileShare]::ReadWrite);try{$r=New-Object IO.StreamReader($s,[Text.Encoding]::UTF8,$true);try{return $r.ReadToEnd()}finally{$r.Dispose()}}finally{$s.Dispose()}}
$outText=Read-Shared $stdoutPath;$errText=Read-Shared $stderrPath
$result=if($outText -and $errText){$outText.TrimEnd("`r","`n")+"`r`n"+$errText}elseif($errText){$errText}else{$outText}
[IO.File]::WriteAllText($log,$result)
Remove-Item -LiteralPath $stdoutPath,$stderrPath -Force -ErrorAction SilentlyContinue
if($code -ne 0 -or !(Test-Path $executable)){throw "[Cooker.Build] Native host cooker failed; inspect $log"}
return $executable
