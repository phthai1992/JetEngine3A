[CmdletBinding()]
param(
    [string]$ApkPath, [string]$CookedArchiveOnly, [string]$AaptPath,
    [string]$BadgingText, [string]$ManifestText,
    [ValidateSet('Debug', 'Release')][string]$Configuration = 'Debug'
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
$repoRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))

function Assert-True([bool]$Condition, [string]$Message) { if (-not $Condition) { throw "Package.Inspect: $Message" } }

function Assert-AndroidSourceComposition {
    $sourcePaths = @(git -C $repoRoot ls-files --cached --others --exclude-standard -- Engine Framework Projects Scripts) | Where-Object { $_ }
    foreach ($relative in @($sourcePaths | Where-Object { $_ -match '(?i)\.(?:h|hpp|c|cc|cpp|cxx)$' })) {
        $abs = Join-Path $repoRoot $relative
        if ((Test-Path -LiteralPath $abs -PathType Leaf) -and (Get-Content -Raw -LiteralPath $abs) -match '\bDEFINE_APPLICATION_MAIN\s*\(') {
            throw "Package.Inspect: retired DEFINE_APPLICATION_MAIN is forbidden: $relative"
        }
    }
    $launcherSource = Get-Content -Raw -LiteralPath (Join-Path $repoRoot 'Engine/Source/Programs/Launcher/Private/LauncherApp.cpp')
    Assert-True ($launcherSource -match 'CreateLauncherPlatformHooks\s*\(\s*\)' -and $launcherSource -match 'JetEngineLifecycle ') 'LauncherApp.cpp Android hooks or lifecycle logging missing.'
    $androidEntrySource = Get-Content -Raw -LiteralPath (Join-Path $repoRoot 'Engine/Source/Runtime/Platform/Private/Android/AndroidApplication.cpp')
    Assert-True ($androidEntrySource -match 'extern\s+"C"\s+void\s+android_main\s*\(') 'Platform AndroidApplication.cpp must define android_main.'
    $rendererSource = Get-Content -Raw -LiteralPath (Join-Path $repoRoot 'Engine/Source/Runtime/Renderer/Private/SceneRenderer.cpp')
    Assert-True ($rendererSource -match 'contentStore_->Ensure' -and $rendererSource -match 'SubmitScene') 'Renderer must consume declared content and SubmitScene.'
    $javaOrKotlin = @($sourcePaths | Where-Object { $_ -match '(?i)\.(?:java|kt)$' })
    Assert-True ($javaOrKotlin.Count -eq 0) "JetEngine-authored Java/Kotlin is forbidden: $($javaOrKotlin -join ', ')"

    $manifestSource = Get-Content -Raw -LiteralPath (Join-Path $repoRoot 'Scripts\Build\Android\Packaging\app\src\main\AndroidManifest.xml')
    Assert-True ($manifestSource -match 'android:name="android\.app\.NativeActivity"' -and $manifestSource -match 'android:hasCode="false"' -and
        $manifestSource -match 'android:name="android\.app\.lib_name"' -and $manifestSource -match 'android:value="JetEngine"' -and
        $manifestSource -match 'android\.hardware\.vulkan\.version' -and $manifestSource -match 'android:version="4198400"' -and
        $manifestSource -match 'android\.hardware\.vulkan\.level') 'Authored AndroidManifest.xml contract violated.'

    $expectedNdk = [regex]::Escape([string](Import-PowerShellDataFile (Join-Path $repoRoot 'Engine/Foundation/Revisions/filament.psd1')).ExpectedNdkRevision)
    $gradleSource = Get-Content -Raw -LiteralPath (Join-Path $repoRoot 'Scripts\Build\Android\Packaging\app\build.gradle')
    foreach ($req in @(
        'compileSdkVersion\s+31','applicationId\s+[''"]com\.jetengine\.sandbox[''"]','minSdkVersion\s+31','targetSdkVersion\s+31',
        'abiFilters\s+[''"]arm64-v8a[''"]','signingConfig\s+signingConfigs\.debugOnly',"ndkVersion\s+['""]$expectedNdk['""]",
        'externalNativeBuild\s*\{','cmake\s*\{','version\s+[''"]3\.22\.1[''"]','targets\s+[''"]JetEngine[''"]',
        'debug\s*\{','applicationIdSuffix\s+[''"]\.debug[''"]','release\s*\{','debuggable\s+false','jniDebuggable\s+false'
    )) { Assert-True ($gradleSource -match $req) "Gradle contract missing: $req" }
    Assert-True ($gradleSource -notmatch '(?m)^\s*(?:profile|automation)\s*\{' -and $gradleSource -notmatch '(?i)bundleRelease|\.aab') 'Forbidden Gradle profile/AAB detected.'

    $genCMake = Join-Path $repoRoot 'Build\Android'
    if (Test-Path -LiteralPath $genCMake -PathType Container) {
        Assert-True (@(Get-ChildItem -LiteralPath $genCMake -Recurse -File | Where-Object { $_.Extension -in @('.sln','.vcxproj','.filters') }).Count -eq 0) 'Android build tree must not contain VS project files.'
        $cmakeFiles = @(Get-ChildItem -LiteralPath $genCMake -Recurse -File | Where-Object { $_.Name -eq 'CMakeLists.txt' -or $_.Extension -eq '.cmake' })
        if ($cmakeFiles.Count -gt 0) {
            Assert-True ((($cmakeFiles | ForEach-Object { Get-Content -Raw -LiteralPath $_.FullName }) -join "`n") -notmatch '(?i)Examples_3[\\/]Unit_Tests[\\/]src|[\\/]Art[\\/]|ReloadServer|TheForge') 'Generated CMake includes forbidden legacy sources.'
        }
    }
}

function Resolve-Aapt([string]$Requested) {
    if ($Requested) { Assert-True (Test-Path -LiteralPath $Requested -PathType Leaf) "aapt not found: $Requested"; return [IO.Path]::GetFullPath($Requested) }
    $sdkRoot = if ($env:ANDROID_SDK_ROOT) { $env:ANDROID_SDK_ROOT } else { $env:ANDROID_HOME }
    if ($sdkRoot) {
        $cand = Get-ChildItem -LiteralPath (Join-Path $sdkRoot 'build-tools') -Filter 'aapt.exe' -File -Recurse -ErrorAction SilentlyContinue | Sort-Object FullName -Descending | Select-Object -First 1 -ExpandProperty FullName
        if ($cand) { return $cand }
    }
    throw 'Package.Inspect: aapt.exe not found.'
}

function Get-ApkCompressionMethods([string]$Path) {
    $stream = [IO.File]::OpenRead($Path); $reader = [IO.BinaryReader]::new($stream)
    try {
        $tailLen = [int][Math]::Min(65557, $stream.Length); [void]$stream.Seek(-$tailLen, [IO.SeekOrigin]::End)
        $tail = $reader.ReadBytes($tailLen); $end = -1
        for ($i = $tail.Length - 22; $i -ge 0; --$i) { if ([BitConverter]::ToUInt32($tail, $i) -eq 0x06054b50) { $end = $i; break } }
        Assert-True ($end -ge 0) 'ZIP EOCD missing.'
        $count = [BitConverter]::ToUInt16($tail, $end + 10); $offset = [BitConverter]::ToUInt32($tail, $end + 16)
        Assert-True ($count -lt 65535 -and $offset -lt $stream.Length) 'Invalid ZIP central directory.'
        [void]$stream.Seek($offset, [IO.SeekOrigin]::Begin); $methods = @{}
        for ($e = 0; $e -lt $count; ++$e) {
            $h = $reader.ReadBytes(46); Assert-True ($h.Length -eq 46 -and [BitConverter]::ToUInt32($h, 0) -eq 0x02014b50) 'Invalid ZIP central entry.'
            $name = [Text.Encoding]::UTF8.GetString($reader.ReadBytes([BitConverter]::ToUInt16($h, 28)))
            Assert-True (-not $methods.ContainsKey($name)) "Duplicate package entry: $name"
            $methods[$name] = [BitConverter]::ToUInt16($h, 10)
            [void]$stream.Seek([BitConverter]::ToUInt16($h, 30) + [BitConverter]::ToUInt16($h, 32), [IO.SeekOrigin]::Current)
        }
        return $methods
    } finally { $reader.Dispose(); $stream.Dispose() }
}

function Assert-CookedFixtures([string]$Path) {
    $archive = [IO.Compression.ZipFile]::OpenRead($Path)
    try {
        $mEntry = $archive.GetEntry('assets/Cooked/manifest.json')
        Assert-True ($null -ne $mEntry) 'Cooked fixture manifest missing.'
        $sr = [IO.StreamReader]::new($mEntry.Open(), [Text.Encoding]::UTF8, $true)
        try { $manifest = $sr.ReadToEnd() | ConvertFrom-Json } finally { $sr.Dispose() }
        Assert-True ($manifest.Profile -ceq 'LevelStreaming-Android') "Wrong cooked profile: '$($manifest.Profile)'."
        Assert-True ($manifest.SchemaVersion -in @(1,2,3) -and @($manifest.Assets).Count -gt 0 -and @($manifest.Assets).Count -le 16384) 'Invalid cooked catalog count/schema.'
        $methods = Get-ApkCompressionMethods $Path; $ids = @{}; $names = @{}
        foreach ($asset in $manifest.Assets) {
            $idEsc = [regex]::Escape($asset.Id)
            $tech = switch ([int]$asset.Kind) {
                1 { '^(?:Meshes/' + $idEsc + '|Sandbox/[a-z][a-z0-9_]{0,63}/mesh)\.jec$' }
                2 { '^(?:Textures/' + $idEsc + '|Sandbox/[a-z][a-z0-9_]{0,63}/texture)\.jec$' }
                3 { '^(?:Materials/' + $idEsc + '|Sandbox/[a-z][a-z0-9_]{0,63}/material)\.jec$' }
                default { '^$' }
            }
            $def = '^Definitions/' + $idEsc + '\.jec$'
            Assert-True (($asset.Kind -in @(1,2,3) -and $asset.Path -cmatch $tech) -or ($asset.Kind -in @(4,5,6) -and $asset.Path -cmatch $def)) "Invalid catalog kind/path: $($asset.Path)"
            Assert-True (-not $ids.ContainsKey($asset.Id) -and -not $names.ContainsKey($asset.Path)) "Duplicate cooked asset: $($asset.Path)"
            $ids[$asset.Id] = $true; $names[$asset.Path] = $true
            $name = 'assets/Cooked/' + $asset.Path; $entry = $archive.GetEntry($name)
            Assert-True ($entry -and $entry.Length -ge 96 -and $entry.Length -le 16MB -and $entry.Length -eq $asset.ByteSize -and $methods[$name] -eq 0) "Invalid/compressed cooked entry: $name"
            $mem = [IO.MemoryStream]::new(); $in = $entry.Open(); try { $in.CopyTo($mem); $bytes = $mem.ToArray() } finally { $in.Dispose(); $mem.Dispose() }
            $magic = [Text.Encoding]::ASCII.GetString($bytes,0,8); $ver = [BitConverter]::ToUInt32($bytes,8)
            if ($asset.Kind -in @(4,5,6)) { Assert-True ($bytes.Length -le 1MB -and $magic -ceq 'JETCOOK2' -and $ver -eq 2) "Invalid definition header: $name" }
            else { Assert-True (($magic -ceq 'JETCOOK1' -and $ver -eq 1) -or ($magic -ceq 'JETCOOK3' -and $ver -eq 3)) "Invalid cooked header: $name" }
            $hid = ([BitConverter]::ToString($bytes,16,16)).Replace('-','').ToLowerInvariant()
            $hkey = ([BitConverter]::ToString($bytes,32,32)).Replace('-','').ToLowerInvariant()
            Assert-True ($hid -ceq $asset.Id.Replace('-','') -and $hkey -ceq $asset.Key -and [BitConverter]::ToUInt64($bytes,64) -eq $bytes.Length -and [BitConverter]::ToUInt32($bytes,84) -eq $asset.Kind) "Header mismatch: $name"
            $sha = [Security.Cryptography.SHA256]::Create(); try { $digest = ([BitConverter]::ToString($sha.ComputeHash($bytes))).Replace('-','').ToLowerInvariant() } finally { $sha.Dispose() }
            Assert-True ($digest -ceq $asset.Digest) "Cooked digest mismatch: $name"
        }
        if ('Materials' -in @($manifest.PSObject.Properties.Name)) {
            foreach ($mat in @($manifest.Materials)) {
                $mn = 'assets/Cooked/' + $mat.Path; $me = $archive.GetEntry($mn)
                Assert-True ($me -and $me.Length -gt 0 -and $me.Length -eq $mat.ByteSize -and $methods[$mn] -eq 0) "Invalid/compressed .filamat: $mn"
            }
        }
        foreach ($asset in $manifest.Assets) { foreach ($dep in $asset.Dependencies) { Assert-True ($ids.ContainsKey($dep)) "Missing cooked dependency: $dep" } }
        $props = @($manifest.PSObject.Properties.Name)
        if ($manifest.SchemaVersion -in @(2,3)) { Assert-True ('WorldRoots' -notin $props -and 'StartupWorld' -notin $props) 'Mixed roots.'; $roots = @($manifest.LevelRoots); $startup = $manifest.StartupLevel; $rk = 5 }
        else { Assert-True ('LevelRoots' -notin $props -and 'StartupLevel' -notin $props) 'Mixed roots.'; $roots = @($manifest.WorldRoots); $startup = $manifest.StartupWorld; $rk = 4 }
        Assert-True ($roots.Count -gt 0 -and $startup -cin $roots) 'Missing startup root closure.'
        foreach ($r in $roots) { Assert-True (@($manifest.Assets | Where-Object { $_.Id -ceq $r -and $_.Kind -eq $rk }).Count -eq 1) 'Invalid root identity/kind.' }
    } finally { $archive.Dispose() }
}

function Assert-AndroidPackage([string]$Path, [string]$BuildConfiguration, [string]$Badging, [string]$Manifest, [string]$Aapt) {
    $resolved = [IO.Path]::GetFullPath($Path)
    Assert-True (Test-Path -LiteralPath $resolved -PathType Leaf) "APK does not exist: $resolved"
    $archive = [IO.Compression.ZipFile]::OpenRead($resolved)
    try {
        $entryRecords = @($archive.Entries | ForEach-Object { [pscustomobject]@{ Name = $_.FullName.Replace('\','/'); Length = $_.Length } })
        $soEntry = $archive.GetEntry('lib/arm64-v8a/libJetEngine.so')
        $soAscii = ''
        if ($soEntry) {
            $mem = [IO.MemoryStream]::new(); $in = $soEntry.Open()
            try { $in.CopyTo($mem); $soAscii = [Text.Encoding]::ASCII.GetString($mem.ToArray()) } finally { $in.Dispose(); $mem.Dispose() }
        }
    } finally { $archive.Dispose() }
    $entries = @($entryRecords | Select-Object -ExpandProperty Name)
    Assert-True ($entries.Count -gt 0) 'APK is empty.'
    Assert-CookedFixtures $resolved

    if (-not $Badging -or -not $Manifest) {
        $aaptBin = Resolve-Aapt $Aapt
        if (-not $Badging) { $Badging = (& $aaptBin dump badging $resolved 2>&1 | Out-String); Assert-True ($LASTEXITCODE -eq 0) 'aapt dump badging failed.' }
        if (-not $Manifest) { $Manifest = (& $aaptBin dump xmltree $resolved AndroidManifest.xml 2>&1 | Out-String); Assert-True ($LASTEXITCODE -eq 0) 'aapt dump xmltree failed.' }
    }
    $appId = (Import-PowerShellDataFile (Join-Path $repoRoot 'Projects/Sandbox/Project.psd1')).ApplicationId + $(if ($BuildConfiguration -eq 'Debug') { '.debug' } else { '' })
    Assert-True ($Badging -match ("package:\s+name='" + [regex]::Escape($appId) + "'")) "ApplicationId must be $appId."
    Assert-True ($Badging -match "(?m)^sdkVersion:'31'\s*$" -and $Badging -match "(?m)^targetSdkVersion:'31'\s*$") 'SDK must be 31.'
    Assert-True ($Badging -match "launchable-activity:\s+name='android\.app\.NativeActivity'") 'Launcher must be NativeActivity.'
    if ($BuildConfiguration -eq 'Debug') { Assert-True ($Badging -match '(?m)^application-debuggable\s*$') 'Debug APK must be debuggable.' }
    else { Assert-True ($Badging -notmatch '(?m)^application-debuggable\s*$') 'Release APK must not be debuggable.' }
    Assert-True ($Manifest -match 'android\.app\.lib_name' -and $Manifest -match 'JetEngine' -and $Manifest -match 'android\.hardware\.vulkan\.version' -and $Manifest -match '(?i)(?:4198400|0x0*401000)') 'Manifest lib_name/Vulkan 1.1 contract failed.'
    Assert-True ($entries -contains 'lib/arm64-v8a/libJetEngine.so' -and $entries -notcontains 'lib/arm64-v8a/libForgeGame.so' -and $soAscii.Length -gt 0) 'libJetEngine.so missing or invalid.'

    foreach ($marker in @('JetEngineLifecycle ','JetEngineInputReady','JetEngineInputSource','JetEngineInputFrame','JetEngineInputConsumer','JetEngineGameDiagnostic ','JetEngineGpuLifetimeProbe','JetEngineGpuUploadProbe','JetEngineResources profile=','JetEngineLifecycleAction','debug.jetengine.lifecycle_action','debug.jetengine.gpu_probe','debug.jetengine.input_trace','debug.jetengine.input_drop')) {
        $present = $soAscii.Contains($marker)
        if ($BuildConfiguration -eq 'Debug') { Assert-True $present "Debug libJetEngine.so missing marker: $marker" }
        else { Assert-True (-not $present) "Release libJetEngine.so contains Debug marker: $marker" }
    }
    Assert-True (@($entries | Where-Object { $_ -match '^lib/[^/]+/' -and $_ -notmatch '^lib/arm64-v8a/' }).Count -eq 0) 'Unsupported ABI packaged.'
    $forbidden = @($entries | Where-Object { $_ -match '(?i)(^|/)(?:Art|ReloadServer|Automation|Captures?|Screenshots?)(/|$)|(?:release\.keystore|\.jks$|\.pem$|\.p12$|credentials?|secrets?)|(?:^|/)(?:lib)?(?:vrapi|openxr)[^/]*(?:$|/)|(?:^|/)(?:Examples_3|Unit_Tests)(?:/|$)|\.(?:c|cc|cpp|cxx|h|hpp|java|kt)$' })
    Assert-True ($forbidden.Count -eq 0) "Forbidden package content: $($forbidden -join ', ')"
    Assert-True ($Manifest -notmatch '(?i)usesCleartextTraffic[^\r\n]*(?:true|0xffffffff|-1)' -and $Manifest -notmatch '(?i)android\.permission\.INTERNET') 'Cleartext/INTERNET permission forbidden.'

    return [pscustomobject]@{ Apk = $resolved; Configuration = $BuildConfiguration; EntryCount = $entries.Count; ApplicationId = $appId; MinimumSdk = 31; TargetSdk = 31; Abi = 'arm64-v8a'; Activity = 'android.app.NativeActivity'; NativeLibrary = 'libJetEngine.so' }
}

if ($CookedArchiveOnly) { Assert-CookedFixtures $CookedArchiveOnly; Write-Host 'Cooked archive fixture inspection passed.'; return }
Assert-AndroidSourceComposition
if (-not $ApkPath) { $ApkPath = Join-Path $repoRoot (& (Join-Path $repoRoot 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -Platform Android).Outputs.Apks[$Configuration] }
$result = Assert-AndroidPackage $ApkPath $Configuration $BadgingText $ManifestText $AaptPath
$result | Format-List
Write-Host 'Android package validation passed.' -ForegroundColor Green
