[CmdletBinding()]
param([string]$RepositoryRoot)
$ErrorActionPreference='Stop'
if(!$RepositoryRoot){$RepositoryRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))}
$directory=Join-Path $RepositoryRoot 'Intermediate/P2DiagnosticSoak';New-Item -ItemType Directory -Force $directory|Out-Null
$output=Join-Path $RepositoryRoot 'Saved/Validation/010-p2-policies';New-Item -ItemType Directory -Force $output|Out-Null
function Xml([string]$Value){[Security.SecurityElement]::Escape($Value)}
$ucrt=Get-ChildItem "${env:ProgramFiles(x86)}/Windows Kits/10/Include" -Directory|Sort-Object Name -Descending|ForEach-Object {Join-Path $_.FullName 'ucrt'}|Where-Object {Test-Path (Join-Path $_ 'math.h')}|Select-Object -First 1
$includes=(Xml $ucrt)+';'+(Xml (Join-Path $RepositoryRoot 'Engine/Source/Runtime/Core/Public'))
$items=@('Tests/Validation/Probes/DiagnosticSoakProbe.cpp','Engine/Source/Runtime/Core/Private/RuntimeDiagnostic.cpp')|ForEach-Object {'<ClCompile Include="'+(Xml (Join-Path $RepositoryRoot $_))+'" />'}
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$vsInstall=& $vswhere -products '*' -latest -property installationPath|Select-Object -First 1
$msbuild=& $vswhere -products '*' -latest -find 'MSBuild/**/Bin/MSBuild.exe'|Select-Object -First 1
$toolsets=@(Get-ChildItem -Path (Join-Path $vsInstall 'MSBuild/Microsoft/VC/*/Platforms/x64/PlatformToolsets/*') -Directory -ErrorAction SilentlyContinue|Select-Object -ExpandProperty Name|Sort-Object -Unique -Descending)
$platformToolset=if('v142' -in $toolsets){'v142'}elseif($toolsets.Count){$toolsets[0]}else{'v142'}
$project=@"
<Project DefaultTargets="Build" xmlns="http://schemas.microsoft.com/developer/msbuild/2003">
<ItemGroup Label="ProjectConfigurations"><ProjectConfiguration Include="Release|x64"><Configuration>Release</Configuration><Platform>x64</Platform></ProjectConfiguration></ItemGroup>
<PropertyGroup Label="Globals"><WindowsTargetPlatformVersion>10.0</WindowsTargetPlatformVersion><PreferredToolArchitecture>x64</PreferredToolArchitecture></PropertyGroup>
<Import Project="`$(VCTargetsPath)\Microsoft.Cpp.Default.props" />
<PropertyGroup Label="Configuration"><ConfigurationType>Application</ConfigurationType><PlatformToolset>$platformToolset</PlatformToolset></PropertyGroup>
<Import Project="`$(VCTargetsPath)\Microsoft.Cpp.props" />
<PropertyGroup><OutDir>$(Xml $output)\</OutDir><IntDir>$(Xml $directory)\obj\</IntDir><TargetName>DiagnosticSoakWindows</TargetName></PropertyGroup>
<ItemDefinitionGroup><ClCompile><LanguageStandard>stdcpp17</LanguageStandard><Optimization>MaxSpeed</Optimization><ExceptionHandling>Sync</ExceptionHandling><RuntimeLibrary>MultiThreadedDLL</RuntimeLibrary><PreprocessorDefinitions>NDEBUG;JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS=1;%(PreprocessorDefinitions)</PreprocessorDefinitions><AdditionalIncludeDirectories>$includes;%(AdditionalIncludeDirectories)</AdditionalIncludeDirectories></ClCompile><Link><SubSystem>Console</SubSystem></Link></ItemDefinitionGroup>
<ItemGroup>$($items -join "`n")</ItemGroup><Import Project="`$(VCTargetsPath)\Microsoft.Cpp.targets" /></Project>
"@
$path=Join-Path $directory 'DiagnosticSoak.vcxproj';[IO.File]::WriteAllText($path,$project)
& $msbuild $path '/p:Configuration=Release;Platform=x64;PreferredToolArchitecture=x64;TrackFileAccess=false' /m:1 /nologo /verbosity:minimal | Set-Content (Join-Path $output 'soak-build-windows.log')
if($LASTEXITCODE){throw 'Diagnostic soak build failed.'}
Join-Path $output 'DiagnosticSoakWindows.exe'
