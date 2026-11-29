[CmdletBinding()]
param(
    [string]$ApkPath,
    # Narrow ZIP-assessor fixture mode; does not certify a shipping APK.
    [string]$CookedArchiveOnly,
    [string]$AaptPath,
    [string]$BadgingText,
    [string]$ManifestText,
    [ValidateSet('Debug','Release')]
    [string]$Configuration = 'Debug',
    [switch]$RunSelfTests,
    [ValidateSet('Sandbox','ContentValidation')][string]$Project = 'Sandbox',
    [ValidateSet('Legacy','PlayObjects','LevelStreaming')][string]$CompositionProfile = 'Legacy'
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
$repoRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))

function Assert-True([bool]$Condition, [string]$Message) {
    if (-not $Condition) { throw "Package.Inspect: $Message" }
}

function Assert-AndroidSourceComposition {
    param([string]$RendererSourcePath = (Join-Path $repoRoot `
        'Engine/Source/Runtime/Renderer/Private/SceneRenderer.cpp'))
    $sourcePaths = @(git -C $repoRoot ls-files --cached --others --exclude-standard -- `
        Engine Framework Projects Scripts) | Where-Object { $_ }
    $cppPaths = @($sourcePaths | Where-Object { $_ -match '(?i)\.(?:h|hpp|c|cc|cpp|cxx)$' })

    foreach ($relative in $cppPaths) {
        $absolute = Join-Path $repoRoot $relative
        if (-not (Test-Path -LiteralPath $absolute -PathType Leaf)) { continue }
        $content = Get-Content -Raw -LiteralPath $absolute
        if ($content -match '\bDEFINE_APPLICATION_MAIN\s*\(') {
            throw "Package.Inspect: retired DEFINE_APPLICATION_MAIN is forbidden: $relative"
        }
    }

    $launcherEntry = Join-Path $repoRoot 'Engine/Source/Programs/Launcher/Private/LauncherApp.cpp'
    Assert-True (Test-Path -LiteralPath $launcherEntry -PathType Leaf) `
        'LauncherApp.cpp composition root is missing.'
    $launcherSource = Get-Content -Raw -LiteralPath $launcherEntry
    Assert-True ($launcherSource -match 'CreateLauncherPlatformHooks\s*\(\s*\)') `
        'LauncherApp.cpp must define CreateLauncherPlatformHooks() for Android.'
    Assert-True ($launcherSource -match 'JetEngineLifecycle ') `
        'LauncherApp.cpp must preserve JetEngineLifecycle structured logging.'

    $androidEntry = Join-Path $repoRoot 'Engine/Source/Runtime/Platform/Private/Android/AndroidApplication.cpp'
    Assert-True (Test-Path -LiteralPath $androidEntry -PathType Leaf) `
        'Platform AndroidApplication.cpp is missing.'
    $androidEntrySource = Get-Content -Raw -LiteralPath $androidEntry
    Assert-True ($androidEntrySource -match 'extern\s+"C"\s+void\s+android_main\s*\(') `
        'Platform/Private/Android/AndroidApplication.cpp must define android_main.'

    $rendererSource = Get-Content -Raw -LiteralPath $RendererSourcePath
    Assert-True ($rendererSource -match 'contentStore_->Ensure' -and $rendererSource -match 'SubmitScene') `
        'Renderer must consume declared content and SubmitScene, not built-in geometry.'

    $javaOrKotlin = @($sourcePaths | Where-Object { $_ -match '(?i)\.(?:java|kt)$' })
    Assert-True ($javaOrKotlin.Count -eq 0) `
        "JetEngine-authored Java/Kotlin Activity or game logic is forbidden: $($javaOrKotlin -join ', ')"

    $manifestPath = Join-Path $repoRoot 'Scripts\Build\Android\Packaging\app\src\main\AndroidManifest.xml'
    $manifestSource = Get-Content -Raw -LiteralPath $manifestPath
    Assert-True ($manifestSource -match 'android:name="android\.app\.NativeActivity"') `
        'authored manifest must use android.app.NativeActivity.'
    Assert-True ($manifestSource -match 'android:hasCode="false"') `
        'authored manifest must set android:hasCode="false".'
    Assert-True ($manifestSource -match 'android:name="android\.app\.lib_name"' -and
                 $manifestSource -match 'android:value="JetEngine"') `
        'authored manifest must declare android.app.lib_name = JetEngine.'
    Assert-True ($manifestSource -match 'android\.hardware\.vulkan\.version' -and
        $manifestSource -match 'android:version="4198400"' -and
        $manifestSource -match 'android\.hardware\.vulkan\.level') `
        'authored manifest must require the Android Vulkan 1.1 feature contract.'

    $filamentPin = Import-PowerShellDataFile (Join-Path $repoRoot 'Engine/Foundation/Revisions/filament.psd1')
    $expectedNdkRegex = [regex]::Escape([string]$filamentPin.ExpectedNdkRevision)
    $gradleSource = Get-Content -Raw -LiteralPath `
        (Join-Path $repoRoot 'Scripts\Build\Android\Packaging\app\build.gradle')
    foreach ($requiredGradle in @(
        'compileSdkVersion\s+31', 'applicationId\s+[''"]com\.jetengine\.sandbox[''"]',
        'minSdkVersion\s+31', 'targetSdkVersion\s+31',
        'abiFilters\s+[''"]arm64-v8a[''"]', 'signingConfig\s+signingConfigs\.debugOnly',
        "ndkVersion\s+['""]$expectedNdkRegex['""]", 'externalNativeBuild\s*\{',
        'cmake\s*\{', 'version\s+[''"]3\.22\.1[''"]', 'targets\s+[''"]JetEngine[''"]',
        'debug\s*\{', 'applicationIdSuffix\s+[''"]\.debug[''"]',
        'release\s*\{', 'debuggable\s+false', 'jniDebuggable\s+false'
    )) {
        Assert-True ($gradleSource -match $requiredGradle) `
            "authored Debug/Release ARM64 Gradle contract is missing: $requiredGradle"
    }
    Assert-True ($gradleSource -notmatch '(?m)^\s*(?:profile|automation)\s*\{' -and
        $gradleSource -notmatch '(?i)bundleRelease|\.aab') `
        'Profile/Automation/AAB configuration remains outside the Android target.'

    $generatedCMakeRoot = Join-Path $repoRoot 'Build\Android'
    if (Test-Path -LiteralPath $generatedCMakeRoot -PathType Container) {
        $legacyProjects = @(Get-ChildItem -LiteralPath $generatedCMakeRoot -Recurse -File |
            Where-Object { $_.Extension -in @('.sln','.vcxproj','.filters') })
        Assert-True ($legacyProjects.Count -eq 0) `
            "Android CMake generation must not emit Visual Studio projects: $($legacyProjects.FullName -join ', ')"
        $cmakeFiles = @(Get-ChildItem -LiteralPath $generatedCMakeRoot -Recurse -File |
            Where-Object { $_.Name -eq 'CMakeLists.txt' -or $_.Extension -eq '.cmake' })
        if ($cmakeFiles.Count -gt 0) {
            $cmakeText = ($cmakeFiles | ForEach-Object { Get-Content -Raw -LiteralPath $_.FullName }) -join "`n"
            Assert-True ($cmakeText -notmatch '(?i)Examples_3[\\/]Unit_Tests[\\/]src|[\\/]Art[\\/]|ReloadServer|TheForge') `
                'generated CMake graph includes forbidden legacy/example source content.'
        }
    }
}

function Resolve-Aapt([string]$Requested) {
    if ($Requested) {
        if (-not (Test-Path -LiteralPath $Requested -PathType Leaf)) {
            throw "Package.Inspect: requested aapt does not exist: $Requested"
        }
        return [IO.Path]::GetFullPath($Requested)
    }
    $sdkRoot = if ($env:ANDROID_SDK_ROOT) { $env:ANDROID_SDK_ROOT } else { $env:ANDROID_HOME }
    if ($sdkRoot) {
        $candidate = Get-ChildItem -LiteralPath (Join-Path $sdkRoot 'build-tools') `
            -Filter 'aapt.exe' -File -Recurse -ErrorAction SilentlyContinue |
            Sort-Object FullName -Descending | Select-Object -First 1 -ExpandProperty FullName
        if ($candidate) { return $candidate }
    }
    throw 'Package.Inspect: aapt.exe was not found. Install Android SDK build-tools or pass -AaptPath.'
}

function Get-ApkEntryRecords([string]$Path) {
    $archive = [IO.Compression.ZipFile]::OpenRead($Path)
    try {
        $result = @($archive.Entries | ForEach-Object {
            [pscustomobject]@{
                Name   = $_.FullName.Replace('\','/')
                Length = $_.Length
            }
        })
    } finally { $archive.Dispose() }
    return $result
}

function Read-ApkTextEntry([string]$Path, [string]$Name) {
    $archive = [IO.Compression.ZipFile]::OpenRead($Path)
    try {
        $entry = $archive.GetEntry($Name)
        if (-not $entry) { return $null }
        $reader = [IO.StreamReader]::new($entry.Open(), [Text.Encoding]::UTF8, $true)
        try { return $reader.ReadToEnd() } finally { $reader.Dispose() }
    } finally { $archive.Dispose() }
}

function Test-ApkEntryContainsAscii([string]$Path, [string]$Name, [string]$Needle) {
    $archive = [IO.Compression.ZipFile]::OpenRead($Path)
    try {
        $entry = $archive.GetEntry($Name)
        if (-not $entry) { return $false }
        $entryStream = $entry.Open()
        $memory = [IO.MemoryStream]::new()
        try {
            $entryStream.CopyTo($memory)
            return [Text.Encoding]::ASCII.GetString($memory.ToArray()).Contains($Needle)
        } finally {
            $memory.Dispose()
            $entryStream.Dispose()
        }
    } finally { $archive.Dispose() }
}

function Get-ApkCompressionMethods([string]$Path) {
    $stream = [IO.File]::OpenRead($Path); $reader = [IO.BinaryReader]::new($stream)
    try {
        $tailLength = [int][Math]::Min(65557, $stream.Length); [void]$stream.Seek(-$tailLength, [IO.SeekOrigin]::End)
        $tail = $reader.ReadBytes($tailLength); $end = -1
        for ($index = $tail.Length - 22; $index -ge 0; --$index) { if ([BitConverter]::ToUInt32($tail, $index) -eq 0x06054b50) { $end = $index; break } }
        Assert-True ($end -ge 0) 'ZIP central directory end is missing.'
        $count = [BitConverter]::ToUInt16($tail, $end + 10); $offset = [BitConverter]::ToUInt32($tail, $end + 16)
        Assert-True ($count -lt 65535 -and $offset -lt $stream.Length) 'ZIP64/invalid central directory is outside this APK profile.'
        [void]$stream.Seek($offset, [IO.SeekOrigin]::Begin); $methods = @{}
        for ($entry = 0; $entry -lt $count; ++$entry) {
            $header = $reader.ReadBytes(46); Assert-True ($header.Length -eq 46 -and [BitConverter]::ToUInt32($header, 0) -eq 0x02014b50) 'Invalid ZIP central entry.'
            $nameLength = [BitConverter]::ToUInt16($header, 28); $extraLength = [BitConverter]::ToUInt16($header, 30); $commentLength = [BitConverter]::ToUInt16($header, 32)
            $name = [Text.Encoding]::UTF8.GetString($reader.ReadBytes($nameLength))
            Assert-True (-not $methods.ContainsKey($name)) "Duplicate package entry: $name"
            $methods[$name] = [BitConverter]::ToUInt16($header, 10)
            [void]$stream.Seek($extraLength + $commentLength, [IO.SeekOrigin]::Current)
        }
        return $methods
    } finally { $reader.Dispose(); $stream.Dispose() }
}

function Assert-CookedFixtures([string]$Path) {
    $archive = [IO.Compression.ZipFile]::OpenRead($Path)
    try {
        $manifestText = Read-ApkTextEntry $Path 'assets/Cooked/manifest.json'
        Assert-True ([bool]$manifestText) 'Cooked fixture manifest is missing.'
        $manifest = $manifestText | ConvertFrom-Json

        $streaming = $manifest.Profile -ceq 'LevelStreaming-Android'
        Assert-True (($CompositionProfile -eq 'LevelStreaming' -and $streaming) -or ($CompositionProfile -ne 'LevelStreaming' -and $manifest.Profile -ceq 'cooker-v1-Android') -or ($RunSelfTests -and $manifest.Profile -ceq 'fixture-portable-v1')) 'Cooked content has the wrong target-platform profile.'
        Assert-True ($(if ($streaming) { $manifest.SchemaVersion -in @(1,2,3) -and @($manifest.Assets).Count -gt 0 -and @($manifest.Assets).Count -le 64 } else { $manifest.SchemaVersion -in @(1,2,3) -and @($manifest.Assets).Count -ge 6 })) 'Invalid cooked catalog count/schema.'
        $methods = Get-ApkCompressionMethods $Path; $ids = @{}; $names = @{}
        foreach ($asset in $manifest.Assets) {
            if ($streaming) {
                $technical = '^' + [regex]::Escape($Project) + '/[a-z][a-z0-9_]{0,63}/(mesh|texture|material)\.jec$'
                $definition = '^Definitions/' + [regex]::Escape($asset.Id) + '\.jec$'
                Assert-True (($asset.Kind -in @(1,2,3) -and $asset.Path -cmatch $technical) -or ($asset.Kind -in @(4,5,6) -and $asset.Path -cmatch $definition)) 'Invalid LevelStreaming catalog kind/path.'
            } else {
                Assert-True ($asset.Path -cmatch '^(Sandbox|ContentValidation)/(mesh|texture|material)\.jec$') 'Cooked package path is invalid.'
            }
            Assert-True (-not $ids.ContainsKey($asset.Id) -and -not $names.ContainsKey($asset.Path)) 'Duplicate cooked identity/path.'
            $ids[$asset.Id] = $true; $names[$asset.Path] = $true
            $name = 'assets/Cooked/' + $asset.Path; $entry = $archive.GetEntry($name)
            Assert-True ($entry -and $entry.Length -ge 96 -and $entry.Length -le 16*1024*1024 -and $entry.Length -eq $asset.ByteSize) "Cooked payload size/missing entry: $name"
            Assert-True ($methods[$name] -eq 0) "Cooked range-readable payload must be stored: $name"
            $memory = [IO.MemoryStream]::new(); $input = $entry.Open()
            try { $input.CopyTo($memory); $bytes = $memory.ToArray() } finally { $input.Dispose(); $memory.Dispose() }
            if ($asset.Kind -in @(4,5,6)) {
                Assert-True ($bytes.Length -le 1MB -and [Text.Encoding]::ASCII.GetString($bytes,0,8) -ceq 'JETCOOK2' -and [BitConverter]::ToUInt32($bytes,8) -eq 2) "Invalid definition schema/size: $name"
            } else {
                $magic = [Text.Encoding]::ASCII.GetString($bytes,0,8)
                $ver = [BitConverter]::ToUInt32($bytes,8)
                Assert-True (($magic -ceq 'JETCOOK1' -and $ver -eq 1) -or ($magic -ceq 'JETCOOK3' -and $ver -eq 3)) "Invalid cooked schema: $name"
            }
            $headerId = ([BitConverter]::ToString($bytes,16,16)).Replace('-','').ToLowerInvariant()
            $headerKey = ([BitConverter]::ToString($bytes,32,32)).Replace('-','').ToLowerInvariant()
            Assert-True ($headerId -ceq $asset.Id.Replace('-','') -and $headerKey -ceq $asset.Key -and [BitConverter]::ToUInt64($bytes,64) -eq $bytes.Length) "Invalid cooked identity/key/length: $name"
            Assert-True ([BitConverter]::ToUInt32($bytes,84) -eq $asset.Kind) "Invalid cooked kind: $name"
            $sha = [Security.Cryptography.SHA256]::Create()
            try { $digest = ([BitConverter]::ToString($sha.ComputeHash($bytes))).Replace('-','').ToLowerInvariant() } finally { $sha.Dispose() }
            Assert-True ($digest -ceq $asset.Digest) "Cooked integrity mismatch: $name"
        }
        $matProps = @($manifest.PSObject.Properties.Name)
        if ('Materials' -in $matProps -and @($manifest.Materials).Count -gt 0) {
            foreach ($mat in $manifest.Materials) {
                $matName = 'assets/Cooked/' + $mat.Path
                $matEntry = $archive.GetEntry($matName)
                Assert-True ($matEntry -and $matEntry.Length -gt 0 -and $matEntry.Length -eq $mat.ByteSize) "Cooked .filamat package missing or wrong size: $matName"
                Assert-True ($methods[$matName] -eq 0) "Cooked .filamat package must be stored uncompressed: $matName"
            }
        }
        if ($streaming) {
            foreach ($asset in $manifest.Assets) {
                foreach ($dependency in $asset.Dependencies) {
                    Assert-True ($ids.ContainsKey($dependency)) "Missing declared package dependency: $dependency"
                }
            }
            $properties = @($manifest.PSObject.Properties.Name)
            if ($manifest.SchemaVersion -in @(2,3)) {
                Assert-True ('WorldRoots' -notin $properties -and 'StartupWorld' -notin $properties) 'Mixed root fields.'
                $roots = @($manifest.LevelRoots); $startup = $manifest.StartupLevel; $kind = 5
            } else {
                Assert-True ('LevelRoots' -notin $properties -and 'StartupLevel' -notin $properties) 'Mixed root fields.'
                $roots = @($manifest.WorldRoots); $startup = $manifest.StartupWorld; $kind = 4
            }
            Assert-True ($roots.Count -gt 0 -and $startup -cin $roots) 'Missing packaged startup/root closure.'
            foreach ($root in $roots) {
                Assert-True (@($manifest.Assets | Where-Object { $_.Id -ceq $root -and $_.Kind -eq $kind }).Count -eq 1) 'Root has incorrect catalog identity/kind.'
            }
        }
    } finally { $archive.Dispose() }
}

function Assert-AndroidPackage {
    param(
        [Parameter(Mandatory=$true)][string]$Path,
        [ValidateSet('Debug','Release')][string]$BuildConfiguration = 'Debug',
        [string]$Badging,
        [string]$Manifest,
        [string]$Aapt
    )

    $resolved = [IO.Path]::GetFullPath($Path)
    Assert-True (Test-Path -LiteralPath $resolved -PathType Leaf) "APK does not exist: $resolved"
    try { $entryRecords = @(Get-ApkEntryRecords $resolved) }
    catch { throw "Package.Inspect: APK is not a readable ZIP: $($_.Exception.Message)" }
    $entries = @($entryRecords | Select-Object -ExpandProperty Name)
    Assert-True ($entries.Count -gt 0) 'APK is empty.'
    Assert-CookedFixtures $resolved

    if (-not $Badging -or -not $Manifest) {
        $resolvedAapt = Resolve-Aapt $Aapt
        if (-not $Badging) {
            $Badging = (& $resolvedAapt dump badging $resolved 2>&1 | Out-String)
            Assert-True ($LASTEXITCODE -eq 0) 'aapt dump badging failed.'
        }
        if (-not $Manifest) {
            $Manifest = (& $resolvedAapt dump xmltree $resolved AndroidManifest.xml 2>&1 | Out-String)
            Assert-True ($LASTEXITCODE -eq 0) 'aapt dump xmltree failed.'
        }
    }

    $projectDescriptor = Import-PowerShellDataFile (Join-Path $repoRoot "Projects/$Project/Project.psd1")
    $expectedApplicationId = $projectDescriptor.ApplicationId + $(if ($CompositionProfile -ne 'Legacy') { '.' + $CompositionProfile.ToLowerInvariant() } else { '' }) + $(if ($BuildConfiguration -eq 'Debug') { '.debug' } else { '' })
    Assert-True ($Badging -match ("package:\s+name='" + [regex]::Escape($expectedApplicationId) + "'")) `
        "application id for $BuildConfiguration must be $expectedApplicationId."
    Assert-True ($Badging -match "(?m)^sdkVersion:'31'\s*$") 'minimum SDK must be 31.'
    Assert-True ($Badging -match "(?m)^targetSdkVersion:'31'\s*$") 'target SDK must be 31.'
    Assert-True ($Badging -match "launchable-activity:\s+name='android\.app\.NativeActivity'") `
        'launcher must be android.app.NativeActivity.'
    if ($BuildConfiguration -eq 'Debug') {
        Assert-True ($Badging -match '(?m)^application-debuggable\s*$') 'Debug APK must be debuggable.'
    } else {
        Assert-True ($Badging -notmatch '(?m)^application-debuggable\s*$') 'Release APK must not be debuggable.'
    }
    Assert-True ($Manifest -match 'android\.app\.lib_name' -and $Manifest -match 'JetEngine') `
        'manifest native-library metadata must name JetEngine.'
    Assert-True ($Manifest -match 'android\.hardware\.vulkan\.version' -and
        $Manifest -match '(?i)(?:4198400|0x0*401000)') `
        'manifest must require packed Vulkan 1.1.'

    Assert-True ($entries -contains 'lib/arm64-v8a/libJetEngine.so') `
        'lib/arm64-v8a/libJetEngine.so is missing.'
    Assert-True ($entries -notcontains 'lib/arm64-v8a/libForgeGame.so') `
        'retired libForgeGame.so must not be packaged.'
    Assert-True ((@($entryRecords | Where-Object {
        $_.Name -eq 'lib/arm64-v8a/libJetEngine.so' -and $_.Length -gt 0
    })).Count -eq 1) 'libJetEngine.so must be non-empty.'

    $debugNativeMarkers = @(
        'JetEngineLifecycle ',
        'JetEngineInputReady',
        'JetEngineInputSource',
        'JetEngineInputFrame',
        'JetEngineInputConsumer',
        'JetEngineGameDiagnostic ',
        'JetEngineGpuLifetimeProbe',
        'JetEngineGpuUploadProbe',
        'JetEngineResources profile=',
        'JetEngineLifecycleAction',
        'debug.jetengine.lifecycle_action',
        'debug.jetengine.gpu_probe',
        'debug.jetengine.input_trace',
        'debug.jetengine.input_drop'
    )
    foreach ($marker in $debugNativeMarkers) {
        $present = Test-ApkEntryContainsAscii $resolved 'lib/arm64-v8a/libJetEngine.so' $marker
        if ($BuildConfiguration -eq 'Debug') {
            Assert-True $present "Debug native library is missing diagnostic marker: $marker"
        } else {
            Assert-True (-not $present) "Release native library contains Debug-only marker: $marker"
        }
    }

    $unsupportedAbi = @($entries | Where-Object {
        $_ -match '^lib/[^/]+/' -and $_ -notmatch '^lib/arm64-v8a/'
    })
    Assert-True ($unsupportedAbi.Count -eq 0) `
        "unsupported ABI content found: $($unsupportedAbi -join ', ')"
    $forbidden = @($entries | Where-Object {
        $_ -match '(?i)(^|/)(?:Art|ReloadServer|Automation|Captures?|Screenshots?)(/|$)' -or
        $_ -match '(?i)(?:release\.keystore|\.jks$|\.pem$|\.p12$|credentials?|secrets?)' -or
        $_ -match '(?i)(?:^|/)(?:lib)?(?:vrapi|openxr)[^/]*(?:$|/)' -or
        $_ -match '(?i)(?:^|/)(?:Examples_3|Unit_Tests)(?:/|$)' -or
        $_ -match '(?i)\.(?:c|cc|cpp|cxx|h|hpp|java|kt)$'
    })
    Assert-True ($forbidden.Count -eq 0) "forbidden package content found: $($forbidden -join ', ')"
    Assert-True ($Manifest -notmatch '(?i)usesCleartextTraffic[^\r\n]*(?:true|0xffffffff|-1)') `
        'ReloadServer-only cleartext traffic must not be enabled.'
    Assert-True ($Manifest -notmatch '(?i)android\.permission\.INTERNET') `
        'ReloadServer-only INTERNET permission must not be present.'

    return [pscustomobject]@{
        Apk           = $resolved
        Configuration = $BuildConfiguration
        EntryCount    = $entries.Count
        ApplicationId = $expectedApplicationId
        MinimumSdk    = 31
        TargetSdk     = 31
        Abi           = 'arm64-v8a'
        Activity      = 'android.app.NativeActivity'
        NativeLibrary = 'libJetEngine.so'
    }
}

function Convert-FixtureToStoredZip([string]$Path) {
    if (-not ('JetFixtureCrc32' -as [type])) {
        Add-Type @'
public static class JetFixtureCrc32 {
 public static uint Compute(byte[] bytes) {uint value=0xffffffff;foreach(byte b in bytes){value^=b;for(int i=0;i<8;i++){value=(value>>1)^((value&1)!=0?0xedb88320u:0u);}}return ~value;}
}
'@
    }
    $archive = [IO.Compression.ZipFile]::OpenRead($Path); $entries = @()
    try { foreach ($entry in $archive.Entries) { $memory = [IO.MemoryStream]::new(); $input = $entry.Open(); try { $input.CopyTo($memory); $entries += @{ Name = $entry.FullName; Bytes = $memory.ToArray() } } finally { $input.Dispose(); $memory.Dispose() } } } finally { $archive.Dispose() }
    $stream = [IO.File]::Open($Path, [IO.FileMode]::Create); $writer = [IO.BinaryWriter]::new($stream); $records = @()
    try {
        foreach ($entry in $entries) {
            $name = [Text.Encoding]::UTF8.GetBytes($entry.Name); $crc = [JetFixtureCrc32]::Compute($entry.Bytes)
            $records += @{ Name = $name; Crc = $crc; Size = $entry.Bytes.Length; Offset = $stream.Position }
            $writer.Write([uint32]0x04034b50); foreach ($value in @(20,0,0,0,0)) { $writer.Write([uint16]$value) }
            $writer.Write([uint32]$crc); $writer.Write([uint32]$entry.Bytes.Length); $writer.Write([uint32]$entry.Bytes.Length)
            $writer.Write([uint16]$name.Length); $writer.Write([uint16]0); $writer.Write($name); $writer.Write([byte[]]$entry.Bytes)
        }
        $centralOffset = $stream.Position
        foreach ($entry in $records) {
            $writer.Write([uint32]0x02014b50); foreach ($value in @(20,20,0,0,0,0)) { $writer.Write([uint16]$value) }
            $writer.Write([uint32]$entry.Crc); $writer.Write([uint32]$entry.Size); $writer.Write([uint32]$entry.Size)
            $writer.Write([uint16]$entry.Name.Length); foreach ($value in @(0,0,0,0)) { $writer.Write([uint16]$value) }
            $writer.Write([uint32]0); $writer.Write([uint32]$entry.Offset); $writer.Write([byte[]]$entry.Name)
        }
        $centralSize = $stream.Position - $centralOffset; $writer.Write([uint32]0x06054b50); $writer.Write([uint16]0); $writer.Write([uint16]0)
        $writer.Write([uint16]$records.Count); $writer.Write([uint16]$records.Count); $writer.Write([uint32]$centralSize); $writer.Write([uint32]$centralOffset); $writer.Write([uint16]0)
    } finally { $writer.Dispose(); $stream.Dispose() }
}

function New-FixtureApk([string]$Path, [string[]]$ExtraEntries = @(),
                        [string[]]$OmitEntries = @(), [string[]]$EmptyEntries = @(),
                        [ValidateSet('Debug','Release')][string]$BuildConfiguration = 'Debug',
                        [switch]$CompressCooked) {
    if (Test-Path -LiteralPath $Path) { Remove-Item -LiteralPath $Path -Force }
    $required = @(
        'AndroidManifest.xml',
        'lib/arm64-v8a/libJetEngine.so'
    )
    $cookedRoot = Join-Path $repoRoot 'DerivedData/CookedFixtures'
    $required += @('assets/Cooked/manifest.json')
    $required += @(Get-ChildItem -LiteralPath $cookedRoot -Recurse -File -Filter '*.jec' | ForEach-Object { 'assets/Cooked/' + $_.FullName.Substring($cookedRoot.Length + 1).Replace('\','/') })
    $required += @(Get-ChildItem -LiteralPath $cookedRoot -Recurse -File -Filter '*.filamat' | ForEach-Object { 'assets/Cooked/' + $_.FullName.Substring($cookedRoot.Length + 1).Replace('\','/') })
    $required = @($required | Where-Object { $_ -notin $OmitEntries })
    $stream = [IO.File]::Open($Path, [IO.FileMode]::CreateNew)
    $archive = [IO.Compression.ZipArchive]::new($stream, [IO.Compression.ZipArchiveMode]::Create)
    try {
        foreach ($name in @($required) + @($ExtraEntries)) {
            if ($name.StartsWith('assets/Cooked/')) {
                $level = if ($CompressCooked) { [IO.Compression.CompressionLevel]::Optimal } else { [IO.Compression.CompressionLevel]::NoCompression }
                $entry = $archive.CreateEntry($name, $level); $output = $entry.Open()
                try {
                    if ($name -notin $EmptyEntries) {
                        $srcPath = Join-Path $cookedRoot $name.Substring('assets/Cooked/'.Length)
                        if (Test-Path -LiteralPath $srcPath -PathType Leaf) {
                            $bytes = [IO.File]::ReadAllBytes($srcPath)
                            $output.Write($bytes, 0, $bytes.Length)
                        }
                    }
                } finally { $output.Dispose() }
                continue
            }
            $entry = $archive.CreateEntry($name)
            $writer = [IO.StreamWriter]::new($entry.Open())
            try {
                if ($name -in $EmptyEntries) { continue }
                if ($name -eq 'lib/arm64-v8a/libJetEngine.so' -and $BuildConfiguration -eq 'Debug') {
                    $writer.Write('fixture JetEngineLifecycle JetEngineInputReady JetEngineInputSource JetEngineInputFrame JetEngineInputConsumer JetEngineGameDiagnostic JetEngineGpuLifetimeProbe JetEngineGpuUploadProbe JetEngineResources profile= JetEngineLifecycleAction debug.jetengine.lifecycle_action debug.jetengine.gpu_probe debug.jetengine.input_trace debug.jetengine.input_drop')
                } else { $writer.Write('fixture') }
            } finally { $writer.Dispose() }
        }
    } finally { $archive.Dispose(); $stream.Dispose() }
    if (-not $CompressCooked) { Convert-FixtureToStoredZip $Path }
}

function Invoke-SelfTests {
    Assert-AndroidSourceComposition
    & (Join-Path $repoRoot 'Tests/Content/GenerateCookedFixtures.ps1')
    $temp = Join-Path ([IO.Path]::GetTempPath()) ('JetEngine APK fixture ' + [Guid]::NewGuid())
    New-Item -ItemType Directory -Force -Path $temp | Out-Null
    $validBadging = "package: name='com.jetengine.sandbox.debug'`nsdkVersion:'31'`ntargetSdkVersion:'31'`napplication-debuggable`nlaunchable-activity: name='android.app.NativeActivity'"
    $validReleaseBadging = "package: name='com.jetengine.sandbox'`nsdkVersion:'31'`ntargetSdkVersion:'31'`nlaunchable-activity: name='android.app.NativeActivity'"
    $validManifest = 'android.app.lib_name JetEngine android.hardware.vulkan.version 0x401000 android.hardware.vulkan.level 0x1'
    try {
        foreach ($sourceCase in @(
            @{ Name = 'missing renderer'; Content = $null },
            @{ Name = 'missing content provider'; Content = 'SubmitScene();' },
            @{ Name = 'missing submit call'; Content = 'contentStore_->Ensure();' }
        )) {
            $sourcePath = Join-Path $temp ($sourceCase.Name + '.cpp')
            if ($null -ne $sourceCase.Content) { [IO.File]::WriteAllText($sourcePath, $sourceCase.Content) }
            $rejected = $false
            try { Assert-AndroidSourceComposition -RendererSourcePath $sourcePath }
            catch {
                $rejected = if ($null -eq $sourceCase.Content) {
                    $_.CategoryInfo.Category -eq 'ObjectNotFound'
                } else {
                    $_.Exception.Message -match '^Package\.Inspect: Renderer must consume declared content'
                }
            }
            if (-not $rejected) { throw "Source fixture unexpectedly passed: $($sourceCase.Name)" }
        }

        $valid = Join-Path $temp 'valid.apk'
        New-FixtureApk $valid
        [void](Assert-AndroidPackage -Path $valid -BuildConfiguration Debug -Badging $validBadging -Manifest $validManifest)

        $validRelease = Join-Path $temp 'valid_release.apk'
        New-FixtureApk $validRelease -BuildConfiguration Release
        [void](Assert-AndroidPackage -Path $validRelease -BuildConfiguration Release -Badging $validReleaseBadging -Manifest $validManifest)

        $releaseWithDebugMarkers = Join-Path $temp 'release_with_debug_markers.apk'
        New-FixtureApk $releaseWithDebugMarkers -BuildConfiguration Debug
        $releaseMarkerRejected = $false
        try {
            [void](Assert-AndroidPackage -Path $releaseWithDebugMarkers -BuildConfiguration Release -Badging $validReleaseBadging -Manifest $validManifest)
        } catch { $releaseMarkerRejected = $_.Exception.Message -match '^Package\.Inspect:' }
        if (-not $releaseMarkerRejected) { throw 'Negative Release fixture with Debug diagnostic markers unexpectedly passed.' }

        foreach ($case in @(
            @{ Name = 'missing cooked payload'; Extra = @(); Omit = @('assets/Cooked/Sandbox/mesh.jec'); Badging = $validBadging; Manifest = $validManifest },
            @{ Name = 'compressed cooked payload'; Extra = @(); Omit = @(); CompressCooked = $true; Badging = $validBadging; Manifest = $validManifest },
            @{ Name = 'unsupported ABI'; Extra = @('lib/x86_64/libJetEngine.so'); Omit = @(); Badging = $validBadging; Manifest = $validManifest },
            @{ Name = 'retired ForgeGame lib'; Extra = @('lib/arm64-v8a/libForgeGame.so'); Omit = @(); Badging = $validBadging; Manifest = $validManifest },
            @{ Name = 'ReloadServer content'; Extra = @('assets/ReloadServer/config.json'); Omit = @(); Badging = $validBadging; Manifest = $validManifest },
            @{ Name = 'VR runtime'; Extra = @('lib/arm64-v8a/libvrapi.so'); Omit = @(); Badging = $validBadging; Manifest = $validManifest },
            @{ Name = 'credentials'; Extra = @('assets/release.keystore'); Omit = @(); Badging = $validBadging; Manifest = $validManifest },
            @{ Name = 'example source'; Extra = @('assets/Examples_3/Unit_Tests/src/example.cpp'); Omit = @(); Badging = $validBadging; Manifest = $validManifest },
            @{ Name = 'custom Activity source'; Extra = @('assets/com/jetengine/JetEngineActivity.java'); Omit = @(); Badging = $validBadging; Manifest = $validManifest },
            @{ Name = 'wrong API'; Extra = @(); Omit = @(); Badging = $validBadging.Replace("sdkVersion:'31'","sdkVersion:'30'"); Manifest = $validManifest },
            @{ Name = 'wrong Vulkan'; Extra = @(); Omit = @(); Badging = $validBadging; Manifest = $validManifest.Replace('0x401000','0x400000') },
            @{ Name = 'wrong Activity'; Extra = @(); Omit = @(); Badging = $validBadging.Replace('android.app.NativeActivity','com.forge.unittest.ForgeBaseActivity'); Manifest = $validManifest },
            @{ Name = 'cleartext'; Extra = @(); Omit = @(); Badging = $validBadging; Manifest = ($validManifest + ' usesCleartextTraffic=true') },
            @{ Name = 'internet permission'; Extra = @(); Omit = @(); Badging = $validBadging; Manifest = ($validManifest + ' android.permission.INTERNET') }
        )) {
            $path = Join-Path $temp (($case.Name -replace '[^A-Za-z]','_') + '.apk')
            $fixtureArguments = @{ Path = $path; ExtraEntries = $case.Extra; OmitEntries = $case.Omit }
            if ($case.CompressCooked) { $fixtureArguments.CompressCooked = $true }
            New-FixtureApk @fixtureArguments
            $failed = $false
            try { [void](Assert-AndroidPackage -Path $path -BuildConfiguration Debug -Badging $case.Badging -Manifest $case.Manifest) }
            catch { $failed = $_.Exception.Message -match '^Package\.Inspect:' }
            if (-not $failed) { throw "Negative package fixture unexpectedly passed: $($case.Name)" }
        }
    } finally {
        [GC]::Collect()
        [GC]::WaitForPendingFinalizers()
        if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp -Recurse -Force }
    }
    Write-Host 'Android package inspector self-tests passed.' -ForegroundColor Green
}

if ($RunSelfTests) {
    Invoke-SelfTests
    return
}
if ($CookedArchiveOnly) { Assert-CookedFixtures $CookedArchiveOnly; Write-Host 'Cooked archive fixture inspection passed.'; return }

Assert-AndroidSourceComposition
if (-not $ApkPath) {
    $graph = & (Join-Path $repoRoot 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -Platform Android -Project $Project -CompositionProfile $CompositionProfile
    $ApkPath = Join-Path $repoRoot $graph.Outputs.Apks[$Configuration]
    if (-not (Test-Path -LiteralPath $ApkPath -PathType Leaf) -and -not $PSBoundParameters.ContainsKey('CompositionProfile')) {
        $lsGraph = & (Join-Path $repoRoot 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -Platform Android -Project $Project -CompositionProfile 'LevelStreaming'
        $lsApk = Join-Path $repoRoot $lsGraph.Outputs.Apks[$Configuration]
        if (Test-Path -LiteralPath $lsApk -PathType Leaf) {
            $CompositionProfile = 'LevelStreaming'
            $ApkPath = $lsApk
        }
    }
}
$result = Assert-AndroidPackage -Path $ApkPath -BuildConfiguration $Configuration `
    -Badging $BadgingText -Manifest $ManifestText -Aapt $AaptPath
$result | Format-List
Write-Host 'Android package validation passed.' -ForegroundColor Green
