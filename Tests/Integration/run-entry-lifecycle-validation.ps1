[CmdletBinding()]
param([ValidateRange(30, 600)][int]$TimeoutSeconds = 180)

$ErrorActionPreference = 'Stop'
$repoRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$scripts = Join-Path $repoRoot 'Scripts\Build\Windows'
$solution = Join-Path $repoRoot 'Build\Windows\JetEngine.sln'

function Invoke-Step([string]$Name, [scriptblock]$Action) {
    Write-Host "[RUN] $Name"
    & $Action
    if ($LASTEXITCODE -ne 0) { throw "$Name failed with exit code $LASTEXITCODE." }
    Write-Host "[PASS] $Name"
}

function Get-MSBuildPath {
    $command = Get-Command msbuild.exe -ErrorAction SilentlyContinue
    if ($command) { return $command.Source }
    $vswhere = Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) `
        'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path -LiteralPath $vswhere) {
        $candidate = & $vswhere -products * -latest -find 'MSBuild\**\Bin\MSBuild.exe' |
            Select-Object -First 1
        if ($candidate) { return $candidate }
    }
    throw 'MSBuild was not found.'
}

Invoke-Step 'Strict prerequisites and one-entry boundary' {
    & powershell.exe -NoProfile -ExecutionPolicy Bypass `
        -File (Join-Path $scripts 'VerifyFoundationPrerequisites.ps1')
}
Invoke-Step 'Generate solution' {
    & powershell.exe -NoProfile -ExecutionPolicy Bypass `
        -File (Join-Path $scripts 'GenerateJetEngineSolution.ps1')
}

$msbuild = Get-MSBuildPath
foreach ($configuration in @('Debug', 'Release', 'Automation')) {
    Invoke-Step "$configuration build" {
        & $msbuild $solution '/t:JetEngineSandbox;JetEngineTests;JetEngineRuntimeTests;ForgeBackendTests;FoundationHostTests;SandboxPublicContractCompile' `
            "/p:Configuration=$configuration;Platform=x64" '/m' '/nologo' '/v:minimal'
    }
}

# Unit tests use the diagnostics-rich Debug profile. Automation-specific behavior
# is exercised by the production Sandbox integration runs below.
Invoke-Step 'Unit tests' { & (Join-Path $repoRoot 'Binaries\Win64\Debug\JetEngineSandboxTests.exe') }
Invoke-Step 'Runtime surface lifecycle tests' {
    & (Join-Path $repoRoot 'Binaries\Win64\Debug\JetEngineSandboxRuntimeTests.exe')
}
Invoke-Step 'ForgeBackend surface binding tests' {
    & (Join-Path $repoRoot 'Binaries\Win64\Debug\JetEngineSandboxForgeBackendTests.exe')
}
Invoke-Step 'Foundation host policy tests' {
    & (Join-Path $repoRoot 'Binaries\Win64\Debug\JetEngineSandboxFoundationHostTests.exe')
}
Invoke-Step 'Three clean triangle/timing launches' {
    & powershell.exe -NoProfile -ExecutionPolicy Bypass `
        -File (Join-Path $PSScriptRoot 'entry-lifecycle-smoke.ps1') `
        -SkipBuild -RunCount 3 -TimeoutSeconds $TimeoutSeconds
}
Invoke-Step 'Startup failures and device reset' {
    & powershell.exe -NoProfile -ExecutionPolicy Bypass `
        -File (Join-Path $PSScriptRoot 'startup-failure-lifecycle.ps1') `
        -SkipBuild -TimeoutSeconds $TimeoutSeconds
}
Invoke-Step 'Twenty resize/minimize/restore cycles' {
    & powershell.exe -NoProfile -ExecutionPolicy Bypass `
        -File (Join-Path $PSScriptRoot 'render-surface-reload.ps1') `
        -SkipBuild -Configuration Debug -CycleCount 20 -TimeoutSeconds $TimeoutSeconds
}
Invoke-Step 'Public boundary fixtures and sole entry' {
    & powershell.exe -NoProfile -ExecutionPolicy Bypass `
        -File (Join-Path $repoRoot 'Tests\Architecture\verify-foundation-boundary.ps1') `
        -RequireProductionEntry -RunFixtureTests
}
Invoke-Step 'Generated output remains untracked' {
    & powershell.exe -NoProfile -ExecutionPolicy Bypass `
        -File (Join-Path $repoRoot 'Tests\Architecture\verify-generated-output.ps1')
}

Write-Host 'Complete entry/lifecycle validation matrix passed.' -ForegroundColor Green
