$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
$graph=& (Join-Path $root 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -Platform Android
if('ENABLE_GRAPHICS_RUNTIME_CHECK' -notin $graph.Configurations.Release.Defines){
    throw '[Graphics.Preset] Release omits the upstream runtime-check gate containing default GPU preset fallback.'
}
$generator=[IO.File]::ReadAllText((Join-Path $root 'Scripts/Build/Android/GenerateJetEngineAndroidProject.ps1'))
foreach($target in @('FoundationOS','FoundationRenderer')){
    $pattern='target_compile_definitions\('+[regex]::Escape($target)+' PRIVATE `\$\{JETENGINE_FOUNDATION_DEFINITIONS\} `\$\{JETENGINE_CONFIGURATION_DEFINITIONS\}\)'
    if($generator -notmatch $pattern){throw "[Graphics.Preset] $target does not compile with the matching private configuration ABI."}
}
Write-Host '[PASS] Android Release retains real runtime checks and default preset fallback across the native ABI'
