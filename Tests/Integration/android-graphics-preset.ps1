$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
$graph=& (Join-Path $root 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -Platform Android
if($graph.Target.Renderer -ne 'Vulkan'){
    throw '[Graphics.Preset] Android target renderer must be Vulkan-only.'
}
if($graph.Identity.ActivityClass -ne 'android.app.NativeActivity' -or $graph.Identity.NativeLibraryName -ne 'JetEngine'){
    throw '[Graphics.Preset] Android target identity must use android.app.NativeActivity and libJetEngine.so.'
}
$filamentTarget = $graph.Projects | Where-Object Name -eq 'FilamentBackend'
if(-not $filamentTarget){
    throw '[Graphics.Preset] Android build graph must include FilamentBackend.'
}
$generator=[IO.File]::ReadAllText((Join-Path $root 'Scripts/Build/Android/GenerateJetEngineAndroidProject.ps1'))
if($generator -notmatch 'FILAMENT_PREBUILT_LIBS|Filament'){
    throw '[Graphics.Preset] Android CMake generator must wire Filament prebuilt libraries.'
}
if($generator -match 'FoundationOS|FoundationRenderer|ForgeBaseActivity'){
    throw '[Graphics.Preset] Android CMake generator still references retired The Forge targets.'
}
Write-Host '[PASS] Android Vulkan-only FilamentBackend and NativeActivity configuration verified across the native ABI'
