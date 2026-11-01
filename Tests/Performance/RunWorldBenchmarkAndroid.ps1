[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$DeviceSerial,
    [string]$RepositoryRoot,
    [string]$OutputDirectory,
    [ValidateRange(100,65536)][int]$EntityCount=2048
)
$ErrorActionPreference='Stop'
if(!$RepositoryRoot){$RepositoryRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))}
$root=$RepositoryRoot
if(!$OutputDirectory){$OutputDirectory=Join-Path $root ('Saved/Validation/world-benchmark-'+[guid]::NewGuid().ToString('N'))}
New-Item -ItemType Directory -Force $OutputDirectory | Out-Null
# The Windows helper resolves the same catalog graph and writes disposable source metadata.
& (Join-Path $PSScriptRoot 'BuildWorldBenchmark.ps1') -RepositoryRoot $root | Out-Null
$ndk="$env:ANDROID_SDK_ROOT/ndk/29.0.14206865/toolchains/llvm/prebuilt/windows-x86_64"
[xml]$proj=Get-Content (Join-Path $root "Intermediate/P2Benchmark/WorldScaleBenchmark.vcxproj")
$sources=@($proj.Project.ItemGroup.ClCompile | ForEach-Object {$_.Include} | Where-Object {$_})
$inc=$proj.Project.ItemDefinitionGroup.ClCompile.AdditionalIncludeDirectories.Split(';') | Where-Object {$_ -notmatch 'Windows Kits|%'}
$argsList=@('--target=aarch64-linux-android31','-std=c++17','-O2','-static-libstdc++','-DANDROID_ARM_NEON','-DANDROID','-DNDEBUG','-DJETENGINE_RELEASE','-DJETENGINE_ENABLE_RUNTIME_DIAGNOSTICS=0')
foreach($i in $inc){$argsList+=@('-iquote',$i)}
$argsList+=@('-I',"$env:ANDROID_SDK_ROOT/ndk/29.0.14206865/sources/android/native_app_glue"); $argsList+=$sources
$argsList+=@('-o',"$OutputDirectory/world-benchmark-android")
& "$ndk/bin/clang++.exe" @argsList 2>&1 | Set-Content "$OutputDirectory/android-build.log"
if($LASTEXITCODE){Get-Content "$OutputDirectory/android-build.log" -Tail 8; exit 1}
$env:ADB_SERVER_SOCKET='tcp:localhost:5061'
$adb="$env:ANDROID_SDK_ROOT/platform-tools/adb.exe"
& $adb -s $DeviceSerial push "$OutputDirectory/world-benchmark-android" /data/local/tmp/jet-p2-world
& $adb -s $DeviceSerial shell chmod 755 /data/local/tmp/jet-p2-world
& $adb -s $DeviceSerial shell /data/local/tmp/jet-p2-world $EntityCount | Tee-Object "$OutputDirectory/results.txt"




if($LASTEXITCODE){throw "[WorldBenchmark.Run] Android oracle or execution failed."}
