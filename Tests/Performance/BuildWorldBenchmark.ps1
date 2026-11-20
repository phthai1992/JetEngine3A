[CmdletBinding()]
param([string]$RepositoryRoot)
$ErrorActionPreference='Stop'
if(!$RepositoryRoot){$RepositoryRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))}
$graph=& (Join-Path $RepositoryRoot 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -RepositoryRoot $RepositoryRoot -Platform Windows
$selected=@{};function Visit([string]$Name){
    if($selected.ContainsKey($Name)){return};$target=@($graph.Projects|Where-Object Name -eq $Name)
    if($target.Count -ne 1){throw "[WorldBenchmark.Build] missing catalog target $Name"}
    if($target[0].Owner -in @('ForgeBackend','Launcher') -or $Name -match '^Foundation'){throw '[WorldBenchmark.Build] native foundation dependency forbidden.'}
    $selected[$Name]=$target[0];foreach($reference in @($target[0].References|Where-Object {$_})){Visit $reference}
}
Visit 'World'
$sources=@($selected.Values|ForEach-Object {$_.Sources}|Where-Object {$_}|Select-Object -Unique|Sort-Object)
$sources+= 'Engine/Source/Runtime/World/Tests/WorldScaleBenchmark.cpp'; $includes=@($selected.Values|ForEach-Object {$_.Includes}|Where-Object {$_}|Select-Object -Unique|Sort-Object)
$directory=Join-Path $RepositoryRoot 'Intermediate/P2Benchmark';New-Item -ItemType Directory -Force $directory|Out-Null
$output=Join-Path $RepositoryRoot 'Binaries/P2Benchmark';New-Item -ItemType Directory -Force $output|Out-Null
$executable=Join-Path $output 'WorldScaleBenchmark.exe'
$projectFile=Join-Path $directory 'WorldScaleBenchmark.vcxproj'
function Xml([string]$Value){[Security.SecurityElement]::Escape($Value)}
$sourceItems=(@($sources|ForEach-Object {'<ClCompile Include="'+(Xml (Join-Path $RepositoryRoot $_))+'" />'}) -join "`n")
$sdkIncludes=Join-Path ${env:ProgramFiles(x86)} 'Windows Kits/10/Include'
$ucrt=Get-ChildItem -LiteralPath $sdkIncludes -Directory|Sort-Object Name -Descending|ForEach-Object {Join-Path $_.FullName 'ucrt'}|Where-Object {Test-Path (Join-Path $_ 'math.h')}|Select-Object -First 1
if(!$ucrt){throw '[WorldBenchmark.Build] UCRT headers are required before the Core Math.h gateway.'}
$includes+= @('Engine/Source/Runtime','Engine/Foundation/TheForge'); $includes+= 'Engine/Source/Runtime/World/Tests'; $includePaths=(Xml $ucrt)+';'+(@($includes|ForEach-Object {Xml (Join-Path $RepositoryRoot $_)}) -join ';')
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$vsInstall=& $vswhere -products '*' -latest -property installationPath|Select-Object -First 1
$msbuild=& $vswhere -products '*' -latest -find 'MSBuild/**/Bin/MSBuild.exe'|Select-Object -First 1
if(!$msbuild -or !$vsInstall){throw '[WorldBenchmark.Build] Native MSBuild toolchain required.'}
$toolsets=@(Get-ChildItem -Path (Join-Path $vsInstall 'MSBuild/Microsoft/VC/*/Platforms/x64/PlatformToolsets/*') -Directory -ErrorAction SilentlyContinue|Select-Object -ExpandProperty Name|Sort-Object -Unique -Descending)
$platformToolset=if('v142' -in $toolsets){'v142'}elseif($toolsets.Count){$toolsets[0]}else{'v142'}
$project=@"
<Project DefaultTargets="Build" xmlns="http://schemas.microsoft.com/developer/msbuild/2003">
<ItemGroup Label="ProjectConfigurations"><ProjectConfiguration Include="Release|x64"><Configuration>Release</Configuration><Platform>x64</Platform></ProjectConfiguration></ItemGroup>
<PropertyGroup Label="Globals"><ProjectGuid>{16730B45-7BFC-4540-A7F3-0DEB06DB1BAE}</ProjectGuid><WindowsTargetPlatformVersion>10.0</WindowsTargetPlatformVersion><PreferredToolArchitecture>x64</PreferredToolArchitecture></PropertyGroup>
<Import Project="`$(VCTargetsPath)\Microsoft.Cpp.Default.props" />
<PropertyGroup Label="Configuration"><ConfigurationType>Application</ConfigurationType><PlatformToolset>$platformToolset</PlatformToolset></PropertyGroup>
<Import Project="`$(VCTargetsPath)\Microsoft.Cpp.props" />
<PropertyGroup><OutDir>$(Xml $output)\</OutDir><IntDir>$(Xml $directory)\obj\</IntDir><TargetName>WorldScaleBenchmark</TargetName></PropertyGroup>
<ItemDefinitionGroup><ClCompile><Optimization>MaxSpeed</Optimization><LanguageStandard>stdcpp17</LanguageStandard><ExceptionHandling>Sync</ExceptionHandling><RuntimeLibrary>MultiThreadedDLL</RuntimeLibrary><PreprocessorDefinitions>NDEBUG;JETENGINE_RELEASE;JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS=0;%(PreprocessorDefinitions)</PreprocessorDefinitions><AdditionalIncludeDirectories>$includePaths;%(AdditionalIncludeDirectories)</AdditionalIncludeDirectories></ClCompile><Link><SubSystem>Console</SubSystem><AdditionalOptions>/Brepro %(AdditionalOptions)</AdditionalOptions></Link></ItemDefinitionGroup>
<ItemGroup>$sourceItems</ItemGroup><Import Project="`$(VCTargetsPath)\Microsoft.Cpp.targets" /></Project>
"@
if(!(Test-Path $projectFile) -or [IO.File]::ReadAllText($projectFile) -cne $project){[IO.File]::WriteAllText($projectFile,$project)}
$log=Join-Path $directory 'build.log';$oldError=$ErrorActionPreference;$ErrorActionPreference='Continue'
try{$result=(& $msbuild $projectFile '/p:Configuration=Release;Platform=x64;PreferredToolArchitecture=x64;TrackFileAccess=false' /m:1 /nologo /verbosity:minimal 2>&1|Out-String);$code=$LASTEXITCODE}finally{$ErrorActionPreference=$oldError}
[IO.File]::WriteAllText($log,$result)
if($code -ne 0 -or !(Test-Path $executable)){throw "[WorldBenchmark.Build] Native World benchmark failed; inspect $log"}
return $executable
