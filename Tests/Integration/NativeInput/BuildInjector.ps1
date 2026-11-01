[CmdletBinding()]
param([string]$SdkRoot=$env:ANDROID_SDK_ROOT,[string]$JavaRoot=$env:JAVA_HOME)
$ErrorActionPreference='Stop'
$output=Join-Path $PSScriptRoot '../../../Intermediate/Tests/NativeInput/injector'
New-Item -ItemType Directory -Force $output|Out-Null
$android=Join-Path $SdkRoot 'platforms/android-31/android.jar'
& (Join-Path $JavaRoot 'bin/javac.exe') -source 8 -target 8 -Xlint:-options -classpath $android -d $output (Join-Path $PSScriptRoot 'AndroidInputInjector.java')
if($LASTEXITCODE -ne 0){throw 'OS injector compile failed.'}
& (Join-Path $JavaRoot 'bin/java.exe') -cp (Join-Path $SdkRoot 'build-tools/31.0.0/lib/d8.jar') com.android.tools.r8.D8 --release --min-api 31 --lib $android --output (Join-Path $output 'injector.jar') (Join-Path $output 'AndroidInputInjector.class')
if($LASTEXITCODE -ne 0){throw 'OS injector dex failed.'}
