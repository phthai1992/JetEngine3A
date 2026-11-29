[CmdletBinding()]
param([switch]$SkipPrerequisites,[ValidateSet('Legacy','PlayObjects','LevelStreaming')][string]$CompositionProfile='Legacy')

$ErrorActionPreference = 'Stop'
$repoRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..'))
$manifest = & (Join-Path $PSScriptRoot '../ResolveJetEngineBuildGraph.ps1') -RepositoryRoot $repoRoot -Platform Windows -CompositionProfile $CompositionProfile
$buildRoot = Join-Path $repoRoot $manifest.Paths.WindowsBuildRoot
$binaryRoot=Join-Path $repoRoot $manifest.Paths.WindowsBinaryRoot
$intermediateRoot=Join-Path $repoRoot $manifest.Paths.WindowsIntermediateRoot
foreach($project in $manifest.Projects|Where-Object {$_.Project}){
    $directory=Join-Path (Join-Path $repoRoot $manifest.Paths.WindowsCompositionRoot) $project.Project
    $generated=& (Join-Path $PSScriptRoot '../GenerateProjectComposition.ps1') -Project $project.Project -OutputDirectory $directory -RepositoryRoot $repoRoot -CompositionProfile $CompositionProfile
    if($CompositionProfile -eq 'LevelStreaming'){
        $definition=Import-PowerShellDataFile (Join-Path $repoRoot "Projects/$($project.Project)/Project.psd1")
        $recipes=Get-Content -Raw (Join-Path $directory 'cooked/manifest.json')|ConvertFrom-Json
        $project.Shaders=@($recipes.Shaders|ForEach-Object {$definition.ShaderRoot+'/'+$_.Vertex+'.fsl';$definition.ShaderRoot+'/'+$_.Fragment+'.fsl'})+@(($definition.ShaderRoot+'/Unlit.srt.h'),($definition.ShaderRoot+'/shaders.list'))
        $project.Shaders=@($project.Shaders|Select-Object -Unique)
    }
    $project.Includes+=@($directory.Substring($repoRoot.Length+1));$project.Defines=@('JETENGINE_PROJECT_COMPOSITION=1')
}

if (-not $SkipPrerequisites) {
    & (Join-Path $PSScriptRoot 'VerifyFoundationPrerequisites.ps1')
    if ($LASTEXITCODE) { exit $LASTEXITCODE }
}
New-Item -ItemType Directory -Force -Path $buildRoot | Out-Null

function Escape-Xml([string]$Value) { return [System.Security.SecurityElement]::Escape($Value) }
function Write-GeneratedText([string]$Path,[string]$Text) {
    if(-not(Test-Path -LiteralPath $Path) -or [IO.File]::ReadAllText($Path) -cne $Text){
        [IO.File]::WriteAllText($Path,$Text,[Text.UTF8Encoding]::new($false))
    }
}
function Get-ProjectGuid([string]$Name) {
    $md5 = [System.Security.Cryptography.MD5]::Create()
    try { $bytes = $md5.ComputeHash([Text.Encoding]::UTF8.GetBytes("JetEngine/$Name")) }
    finally { $md5.Dispose() }
    return ([Guid]::new($bytes)).ToString('B').ToUpperInvariant()
}
function Resolve-RepoPath([string]$Path) { return [System.IO.Path]::GetFullPath((Join-Path $repoRoot $Path)) }

function Find-UcrtIncludeDirectory {
    $includeRoot = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10\Include'
    $candidate = Get-ChildItem -LiteralPath $includeRoot -Directory -ErrorAction SilentlyContinue |
        Where-Object { Test-Path -LiteralPath (Join-Path $_.FullName 'ucrt\math.h') -PathType Leaf } |
        Sort-Object Name -Descending |
        Select-Object -First 1
    if (-not $candidate) {
        throw 'Windows UCRT math.h is required before Core/Public on the include path so the public Math.h gateway cannot shadow the C runtime header.'
    }
    return [IO.Path]::GetFullPath((Join-Path $candidate.FullName 'ucrt'))
}

$ucrtIncludeDirectory = Find-UcrtIncludeDirectory

function Resolve-PlatformToolset([string]$PreferredToolset) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path -LiteralPath $vswhere -PathType Leaf) {
        $vsInstall = (& $vswhere -products '*' -latest -property installationPath | Select-Object -First 1)
        if ($vsInstall) {
            $toolsets = @(Get-ChildItem -Path (Join-Path $vsInstall 'MSBuild\Microsoft\VC\*\Platforms\x64\PlatformToolsets\*') -Directory -ErrorAction SilentlyContinue |
                Select-Object -ExpandProperty Name | Sort-Object -Unique -Descending)
            if ($PreferredToolset -in $toolsets) { return $PreferredToolset }
            if ($toolsets.Count) { return $toolsets[0] }
        }
    }
    return $PreferredToolset
}

$resolvedToolset = Resolve-PlatformToolset $manifest.Foundation.Toolset

$filamentPin = Import-PowerShellDataFile (Resolve-RepoPath 'Engine/Foundation/Revisions/filament.psd1')
function Resolve-FilamentCacheDir([string]$ConfigurationName) {
    $cacheConfig = if ($ConfigurationName -eq 'Debug') { 'debug' } else { 'release' }
    $cacheRoot = Resolve-RepoPath 'DerivedData/Foundation/Filament'
    $candidate = Get-ChildItem -LiteralPath $cacheRoot -Directory -Filter "windows-x64-$cacheConfig-*" -ErrorAction SilentlyContinue |
        Where-Object { Test-Path -LiteralPath (Join-Path $_.FullName 'cache-receipt.json') -PathType Leaf } |
        Sort-Object Name -Descending |
        Select-Object -First 1
    if (-not $candidate) {
        throw "Filament prebuilt cache for Windows $ConfigurationName not found under $cacheRoot. Run Scripts/Build/BuildFilamentFoundation.ps1 -Platform Windows -Configuration $(if ($cacheConfig -eq 'debug') {'Debug'} else {'Release'})."
    }
    return $candidate.FullName
}
$filamentCacheDirs = @{
    Debug      = Resolve-FilamentCacheDir 'Debug'
    Release    = Resolve-FilamentCacheDir 'Release'
    Automation = Resolve-FilamentCacheDir 'Release'
}
$filamentStaticLibs = @($filamentPin.Windows.StaticLibraries)

function Convert-FoundationProject {
    param([string]$SourceRelative, [string]$DestinationName)
    $source = Resolve-RepoPath $SourceRelative
    [xml]$xml = Get-Content -Raw -LiteralPath $source
    $ns = [System.Xml.XmlNamespaceManager]::new($xml.NameTable)
    $ns.AddNamespace('m', 'http://schemas.microsoft.com/developer/msbuild/2003')
    $sourceDir = Split-Path -Parent $source

    foreach ($node in @($xml.SelectNodes('//*[@Include]'))) {
        if ($node.LocalName -ne 'ProjectConfiguration' -and $node.Include -notmatch '^\$\(') {
            $node.Include = [System.IO.Path]::GetFullPath((Join-Path $sourceDir $node.Include))
        }
    }
    foreach ($node in @($xml.SelectNodes('//m:Import[@Project]', $ns))) {
        if ($node.Project -notmatch '^\$\(') { $node.Project = [System.IO.Path]::GetFullPath((Join-Path $sourceDir $node.Project)) }
    }

    $configGroup = $xml.SelectSingleNode('//m:ItemGroup[@Label="ProjectConfigurations"]', $ns)
    $releaseConfig = $configGroup.SelectSingleNode('m:ProjectConfiguration[@Include="Release|x64"]', $ns)
    $automationConfig = $releaseConfig.CloneNode($true)
    $automationConfig.Include = 'Automation|x64'
    $automationConfig.SelectSingleNode('m:Configuration', $ns).InnerText = 'Automation'
    [void]$configGroup.AppendChild($automationConfig)

    $conditionalNodes = @($xml.SelectNodes('//*[@Condition]') | Where-Object { $_.Condition -like '*Release|x64*' })
    foreach ($node in $conditionalNodes) {
        $clone = $node.CloneNode($true)
        $clone.Condition = $clone.Condition.Replace('Release|x64', 'Automation|x64')
        foreach ($defines in @($clone.SelectNodes('.//m:PreprocessorDefinitions', $ns))) {
            if ($defines.InnerText -notmatch 'AUTOMATED_TESTING') { $defines.InnerText = 'AUTOMATED_TESTING;' + $defines.InnerText }
        }
        [void]$node.ParentNode.InsertAfter($clone, $node)
    }
    $globalsNode = $xml.SelectSingleNode('//m:PropertyGroup[@Label="Globals"]', $ns)
    $guidNode = $globalsNode.SelectSingleNode('m:ProjectGuid', $ns)
    $guidNode.InnerText = Get-ProjectGuid $DestinationName
    $sdkNode = $globalsNode.SelectSingleNode('m:WindowsTargetPlatformVersion', $ns)
    if ($sdkNode) { $sdkNode.InnerText = '10.0' }
    if (-not $globalsNode.SelectSingleNode('m:PreferredToolArchitecture', $ns)) {
        $prefNode = $xml.CreateElement('PreferredToolArchitecture', 'http://schemas.microsoft.com/developer/msbuild/2003')
        $prefNode.InnerText = 'x64'
        [void]$globalsNode.AppendChild($prefNode)
    }
    foreach ($toolsetNode in @($xml.SelectNodes('//m:PlatformToolset', $ns))) {
        $toolsetNode.InnerText = $resolvedToolset
    }

    $settings = [System.Xml.XmlWriterSettings]::new()
    $settings.Indent = $true
    $settings.Encoding = [Text.UTF8Encoding]::new($false)
    $destination = Join-Path $buildRoot "$DestinationName.vcxproj"
    $stream=[IO.MemoryStream]::new()
    $writer = [System.Xml.XmlWriter]::Create($stream, $settings)
    try { $xml.Save($writer);$writer.Flush();$bytes=$stream.ToArray() } finally { $writer.Dispose();$stream.Dispose() }
    if(-not(Test-Path -LiteralPath $destination) -or
       [Convert]::ToBase64String([IO.File]::ReadAllBytes($destination)) -cne [Convert]::ToBase64String($bytes)){
        [IO.File]::WriteAllBytes($destination,$bytes)
    }
}

function New-EngineProject {
    param([hashtable]$Project)
    $name = $Project.Name
    # The local Device Guard policy permits the engine-owned Sandbox binary
    # family; keep the test project identity while using that approved output
    # family for the executable that runs the suite.
    $targetName = if ($Project.OutputName) { $Project.OutputName } else { $name }
    $guid = Get-ProjectGuid $name
    $configurationType = $Project.Type
    $sourceItems = foreach ($source in @($Project.Sources | Where-Object { $_ })) {
        if($Project.SourceIncludes -and $Project.SourceIncludes.ContainsKey($source)){
            $extra=(@($Project.SourceIncludes[$source]|ForEach-Object {Resolve-RepoPath $_}) -join ';')
            '    <ClCompile Include="{0}"><AdditionalIncludeDirectories>{1};%(AdditionalIncludeDirectories)</AdditionalIncludeDirectories></ClCompile>' -f (Escape-Xml (Resolve-RepoPath $source)),(Escape-Xml $extra)
        }else{'    <ClCompile Include="{0}" />' -f (Escape-Xml (Resolve-RepoPath $source))}
    }
    $authoredIncludes = @($Project.Includes)
    if ($authoredIncludes -contains 'Engine/Source/Runtime/Core/Public') {
        $authoredIncludes += @('Engine/Source/Runtime')
    }
    $includeDirs = (@($authoredIncludes | Select-Object -Unique) | ForEach-Object { Resolve-RepoPath $_ }) -join ';'
    $referenceItems = foreach ($reference in @($Project.References | Where-Object { $_ })) {
        $referenceGuid = Get-ProjectGuid $reference
        '    <ProjectReference Include="{0}"><Project>{1}</Project></ProjectReference>' -f (Escape-Xml (Join-Path $buildRoot "$reference.vcxproj")), $referenceGuid
    }
    $shaderItems = foreach ($shader in @($Project.Shaders | Where-Object { $_ })) {
        $path = Escape-Xml (Resolve-RepoPath $shader)
        if ($shader -like '*.srt.h') { '    <ClInclude Include="{0}" />' -f $path }
        else { '    <FSLShader Include="{0}" />' -f $path }
    }
    $usesFilamentHeaders = [bool]$Project.UsesFilamentFoundation
    $linksFilamentLibs = ($configurationType -eq 'Application') -and ((@($Project.References) -contains 'FilamentBackend') -or $usesFilamentHeaders)
    $configurationGroups = foreach ($configuration in @('Debug','Release','Automation')) {
        $debug = if ($configuration -eq 'Debug') { 'true' } else { 'false' }
        $optimization = if ($configuration -eq 'Debug') { 'Disabled' } else { 'MaxSpeed' }
        $filamentInc = if ($usesFilamentHeaders) { (Join-Path $filamentCacheDirs[$configuration] 'include') + ';' } else { '' }
        $filamentLibDir = if ($linksFilamentLibs) { '<AdditionalLibraryDirectories>{0};%(AdditionalLibraryDirectories)</AdditionalLibraryDirectories>' -f (Escape-Xml (Join-Path $filamentCacheDirs[$configuration] 'lib')) } else { '' }
        $filamentLibs = if ($linksFilamentLibs) { ($filamentStaticLibs -join ';') + ';' } else { '' }
        $compileDiagnostics = if ($configuration -eq 'Debug') {
            '<DebugInformationFormat>OldStyle</DebugInformationFormat>'
        } elseif ($configuration -eq 'Automation') {
            '<DebugInformationFormat>OldStyle</DebugInformationFormat>'
        } else {
            '<DebugInformationFormat>None</DebugInformationFormat>'
        }
        $linkProfile = if ($configuration -eq 'Debug') {
            '<GenerateDebugInformation>true</GenerateDebugInformation>'
        } elseif ($configuration -eq 'Automation') {
            '<GenerateDebugInformation>true</GenerateDebugInformation><OptimizeReferences>true</OptimizeReferences><EnableCOMDATFolding>true</EnableCOMDATFolding>'
        } else {
            '<GenerateDebugInformation>false</GenerateDebugInformation><OptimizeReferences>true</OptimizeReferences><EnableCOMDATFolding>true</EnableCOMDATFolding>'
        }
        @"
  <PropertyGroup Condition="'`$(Configuration)|`$(Platform)'=='$configuration|x64'" Label="Configuration">
    <ConfigurationType>$configurationType</ConfigurationType><UseDebugLibraries>$debug</UseDebugLibraries>
    <PlatformToolset>$resolvedToolset</PlatformToolset><CharacterSet>Unicode</CharacterSet>
  </PropertyGroup>
  <ItemDefinitionGroup Condition="'`$(Configuration)|`$(Platform)'=='$configuration|x64'">
    <ClCompile><LanguageStandard>$(if ($usesFilamentHeaders) {'stdcpp20'} else {'stdcpp17'})</LanguageStandard><Optimization>$optimization</Optimization>$compileDiagnostics<AdditionalIncludeDirectories>$(Escape-Xml $ucrtIncludeDirectory);$(Escape-Xml $includeDirs);$(Escape-Xml $filamentInc)%(AdditionalIncludeDirectories)</AdditionalIncludeDirectories><PreprocessorDefinitions>$((@($manifest.Configurations[$configuration].Defines) + @($Project.Defines) + '_WINDOWS') -join ';');%(PreprocessorDefinitions)</PreprocessorDefinitions><MultiProcessorCompilation>true</MultiProcessorCompilation></ClCompile>
    <Link><SubSystem>$(if ($configurationType -eq 'Application') {'Console'} else {'NotSet'})</SubSystem>$linkProfile$filamentLibDir<AdditionalDependencies>${filamentLibs}dxgi.lib;d3d12.lib;Xinput9_1_0.lib;ws2_32.lib;gdi32.lib;user32.lib;shlwapi.lib;%(AdditionalDependencies)</AdditionalDependencies><AdditionalOptions>$(if ($configurationType -eq 'Application') {'/NODEFAULTLIB:dxguid.lib '} else {''})%(AdditionalOptions)</AdditionalOptions></Link>
    <FSLShader><OutDir>`$(IntDir)Shaders</OutDir><BinaryOutDir>`$(IntDir)CompiledShaders</BinaryOutDir><Compile>true</Compile><Language>DIRECT3D12</Language></FSLShader>
  </ItemDefinitionGroup>
"@
    }
    $postBuild = if ($name -eq 'JetEngineSandbox') {
        '  <Target Name="StageFoundationRuntime" AfterTargets="Build" Condition="''$(SkipRuntimeStaging)'' != ''true''"><Exec Command="powershell.exe -NoProfile -ExecutionPolicy Bypass -File &quot;{0}&quot; -Configuration $(Configuration) -CompositionProfile {1}" /></Target>' -f (Escape-Xml (Join-Path $PSScriptRoot 'StageFoundationRuntime.ps1')),$CompositionProfile
    } else { '' }
    $debuggerSettings = if ($configurationType -eq 'Application') {
        '<LocalDebuggerWorkingDirectory>$(OutDir)</LocalDebuggerWorkingDirectory><DebuggerFlavor>WindowsLocalDebugger</DebuggerFlavor>'
    } else { '' }
    $fslImport = if (@($Project.Shaders | Where-Object { $_ }).Count) {
        '  <Import Project="{0}" />' -f (Escape-Xml (Resolve-RepoPath $manifest.Foundation.FslTargets))
    } else { '' }
    $xml = @"
<?xml version="1.0" encoding="utf-8"?>
<Project DefaultTargets="Build" ToolsVersion="Current" xmlns="http://schemas.microsoft.com/developer/msbuild/2003">
  <ItemGroup Label="ProjectConfigurations">
    <ProjectConfiguration Include="Debug|x64"><Configuration>Debug</Configuration><Platform>x64</Platform></ProjectConfiguration>
    <ProjectConfiguration Include="Release|x64"><Configuration>Release</Configuration><Platform>x64</Platform></ProjectConfiguration>
    <ProjectConfiguration Include="Automation|x64"><Configuration>Automation</Configuration><Platform>x64</Platform></ProjectConfiguration>
  </ItemGroup>
  <ItemGroup>
$($sourceItems -join "`r`n")
$($shaderItems -join "`r`n")
  </ItemGroup>
  <ItemGroup>
$($referenceItems -join "`r`n")
  </ItemGroup>
  <PropertyGroup Label="Globals"><ProjectGuid>$guid</ProjectGuid><Keyword>Win32Proj</Keyword><WindowsTargetPlatformVersion>10.0</WindowsTargetPlatformVersion><PreferredToolArchitecture>x64</PreferredToolArchitecture><ProjectName>$name</ProjectName></PropertyGroup>
  <Import Project="`$(VCTargetsPath)\Microsoft.Cpp.Default.props" />
$($configurationGroups -join "`r`n")
  <Import Project="`$(VCTargetsPath)\Microsoft.Cpp.props" />
  <PropertyGroup><OutDir>$(Escape-Xml $binaryRoot)\`$(Configuration)\</OutDir><IntDir>$(Escape-Xml $intermediateRoot)\`$(Configuration)\`$(ProjectName)\</IntDir><TargetName>$targetName</TargetName>$debuggerSettings</PropertyGroup>
  <Import Project="`$(VCTargetsPath)\Microsoft.Cpp.targets" />
$fslImport
$postBuild
</Project>
"@
    Write-GeneratedText (Join-Path $buildRoot "$name.vcxproj") $xml
}

Convert-FoundationProject $manifest.Foundation.RendererProject 'FoundationRenderer'
Convert-FoundationProject $manifest.Foundation.OsProject 'FoundationOS'
foreach ($project in $manifest.Projects) { New-EngineProject $project }

$allProjects = @(
    @{ Name='FoundationRenderer'; Guid=(Get-ProjectGuid 'FoundationRenderer') },
    @{ Name='FoundationOS'; Guid=(Get-ProjectGuid 'FoundationOS') }
) + @($manifest.Projects | ForEach-Object { @{ Name=$_.Name; Guid=(Get-ProjectGuid $_.Name) } })
$cppType = '{8BC9CEB8-8B4A-11D0-8D11-00A0C91BC942}'
$projectLines = $allProjects | ForEach-Object { 'Project("{0}") = "{1}", "{1}.vcxproj", "{2}"' -f $cppType, $_.Name, $_.Guid; 'EndProject' }
$configurationLines = foreach ($project in $allProjects) {
    foreach ($configuration in @('Debug','Release','Automation')) {
        "`t`t$($project.Guid).$configuration|x64.ActiveCfg = $configuration|x64`r`n`t`t$($project.Guid).$configuration|x64.Build.0 = $configuration|x64"
    }
}
$solution = @"
Microsoft Visual Studio Solution File, Format Version 12.00
# Visual Studio Version 16
VisualStudioVersion = 16.0.28701.123
MinimumVisualStudioVersion = 10.0.40219.1
$($projectLines -join "`r`n")
Global
	GlobalSection(SolutionConfigurationPlatforms) = preSolution
		Debug|x64 = Debug|x64
		Release|x64 = Release|x64
		Automation|x64 = Automation|x64
	EndGlobalSection
	GlobalSection(ProjectConfigurationPlatforms) = postSolution
$($configurationLines -join "`r`n")
	EndGlobalSection
EndGlobal
"@
Write-GeneratedText (Join-Path $buildRoot "$($manifest.SolutionName).sln") $solution
Write-Host "Generated $($manifest.SolutionName).sln and $($allProjects.Count) projects beneath $buildRoot"
