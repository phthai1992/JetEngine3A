[CmdletBinding()]
param(
    [switch]$SkipCompileContracts
)

Set-StrictMode -Version 3.0
$ErrorActionPreference = 'Stop'

$repoRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$results = [System.Collections.Generic.List[object]]::new()
$totalWatch = [Diagnostics.Stopwatch]::StartNew()

function Invoke-Gate {
    param(
        [Parameter(Mandatory = $true)][string]$Name,
        [Parameter(Mandatory = $true)][string]$Command,
        [string[]]$Arguments = @(),
        [switch]$Skip
    )

    if ($Skip) {
        $results.Add([pscustomobject]@{
            Gate      = $Name
            Status    = 'SKIP'
            Seconds   = '0.00'
            ExitCode  = 0
        })
        Write-Host ("[SKIP] {0}" -f $Name) -ForegroundColor Yellow
        return $true
    }

    $watch = [Diagnostics.Stopwatch]::StartNew()
    Write-Host ("==> [{0}]" -f $Name) -ForegroundColor Cyan
    $previous = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
        Push-Location $repoRoot
        try {
            & $Command @Arguments
            $code = $LASTEXITCODE
        } finally {
            Pop-Location
        }
    } finally {
        $ErrorActionPreference = $previous
    }
    $watch.Stop()

    $passed = ($code -eq 0)
    $results.Add([pscustomobject]@{
        Gate     = $Name
        Status   = if ($passed) { 'PASS' } else { 'FAIL' }
        Seconds  = ('{0:N2}' -f $watch.Elapsed.TotalSeconds)
        ExitCode = $code
    })
    if ($passed) {
        Write-Host ("[PASS] {0} ({1:N2}s)" -f $Name, $watch.Elapsed.TotalSeconds) -ForegroundColor Green
    } else {
        Write-Host ("[FAIL] {0} (exit={1}, {2:N2}s)" -f $Name, $code, $watch.Elapsed.TotalSeconds) -ForegroundColor Red
    }
    return $passed
}

$psExe = (Get-Command 'powershell.exe' -ErrorAction Stop).Source
$pyExe = (Get-Command 'python' -ErrorAction Stop).Source
$psBase = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File')

$gates = @(
    @{ Name = '1. ADR Status';                 Cmd = $pyExe; Args = @('Tests/Documentation/test_adr_status.py') },
    @{ Name = '2. Documentation';              Cmd = $pyExe; Args = @('Tests/Documentation/verify-documentation.py') },
    @{ Name = '3. Query Engine Tests';         Cmd = $pyExe; Args = @('-m', 'unittest', 'Tests/Tools/test_je_query.py') },
    @{ Name = '4. Foundation Governance';      Cmd = $psExe; Args = $psBase + @('Tests/Architecture/verify-foundation-governance.ps1') },
    @{ Name = '5. Foundation Boundary';        Cmd = $psExe; Args = $psBase + @('Tests/Architecture/verify-foundation-boundary.ps1', '-RunFixtureTests', '-RequireProductionEntry') },
    @{ Name = '6. World Vocabulary';           Cmd = $psExe; Args = $psBase + @('Tests/Architecture/verify-world-vocabulary.ps1', '-RunFixtureTests') },
    @{ Name = '7. Module Deps (Windows)';      Cmd = $psExe; Args = $psBase + @('Tests/Architecture/verify-module-dependencies.ps1', '-Platform', 'Windows', '-RunFixtureTests') },
    @{ Name = '8. Module Deps (Android)';      Cmd = $psExe; Args = $psBase + @('Tests/Architecture/verify-module-dependencies.ps1', '-Platform', 'Android') },
    @{ Name = '9. Generated Output';           Cmd = $psExe; Args = $psBase + @('Tests/Architecture/verify-generated-output.ps1') },
    @{ Name = '10. Object Access Contracts';   Cmd = $psExe; Args = $psBase + @('Tests/Architecture/verify-object-access-contracts.ps1', '-Platform', 'Windows'); Skip = [bool]$SkipCompileContracts },
    @{ Name = '11. Structural Health (Warn)';  Cmd = $psExe; Args = $psBase + @('Tests/Architecture/verify-structural-health.ps1') }
)

$allPassed = $true
foreach ($gate in $gates) {
    $shouldSkip = $gate.ContainsKey('Skip') -and [bool]$gate['Skip']
    $ok = Invoke-Gate -Name $gate.Name -Command $gate.Cmd -Arguments $gate.Args -Skip:$shouldSkip
    if (-not $ok) { $allPassed = $false }
}

$totalWatch.Stop()
Write-Host ''
Write-Host '=== Architecture Verification Summary ===' -ForegroundColor Cyan
$results | Format-Table -AutoSize
Write-Host ("Total elapsed: {0:N2}s" -f $totalWatch.Elapsed.TotalSeconds)

if (-not $allPassed) {
    $failedNames = @($results | Where-Object Status -eq 'FAIL' | Select-Object -ExpandProperty Gate)
    throw ("Architecture verification failed: {0}" -f ($failedNames -join ', '))
}
Write-Host 'All architecture verification gates passed.' -ForegroundColor Green
