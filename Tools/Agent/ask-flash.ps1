[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$Prompt,
    [ValidateSet("read", "exec")][string]$Mode = "read",
    [ValidateSet("low", "medium", "high")][string]$Effort = "high",
    [string]$Cwd = "",
    [string]$Task = "",
    [switch]$ResetTask,
    [switch]$ResetQuotaCache,
    [switch]$Raw
)

$ErrorActionPreference = "Stop"
if (-not $Cwd) {
    $Cwd = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path
}
$quotaDir = Join-Path $Cwd "DerivedData\AgentIndex"
if (-not (Test-Path -LiteralPath $quotaDir)) {
    New-Item -ItemType Directory -Path $quotaDir -Force | Out-Null
}
$quotaFile = Join-Path $quotaDir "opencode_daily_quota.json"
$today = (Get-Date).ToString("yyyy-MM-dd")

$exhausted = @()
if ($ResetQuotaCache -and (Test-Path -LiteralPath $quotaFile)) {
    Remove-Item -LiteralPath $quotaFile -Force
}
elseif (Test-Path -LiteralPath $quotaFile) {
    try {
        $state = Get-Content -LiteralPath $quotaFile -Raw | ConvertFrom-Json
        if ($state.date -eq $today -and $state.exhausted) {
            $exhausted = @($state.exhausted)
        }
    } catch { $exhausted = @() }
}

function Save-ExhaustedModel([string]$modelId, [string]$reason) {
    if ($script:exhausted -notcontains $modelId) {
        $script:exhausted += $modelId
    }
    @{ date = $today; exhausted = $script:exhausted; lastReason = $reason } |
        ConvertTo-Json -Compress | Set-Content -LiteralPath $quotaFile -Encoding UTF8
}

$modelCascade = @(
    @{ Id = "google/gemini-3.5-flash-lite"; SupportsEffort = $true;  Name = "Gemini 3.5 Flash Lite" },
    @{ Id = "google/gemini-3.1-flash-lite"; SupportsEffort = $true;  Name = "Gemini 3.1 Flash Lite" },
    @{ Id = "google/gemma-4-31b-it";        SupportsEffort = $false; Name = "Gemma 4 31B" },
    @{ Id = "google/gemma-4-26b-a4b-it";    SupportsEffort = $false; Name = "Gemma 4 26B" }
)

$agent = if ($Mode -eq "read") { "plan" } else { "build" }
$finalPrompt = if ($Raw) { $Prompt } else {
    "$Prompt`n`n[Output rules: Be concise and dense. Cite exact relative path:start-end. Do NOT paste full files. Do NOT spawn subagents. Batch Read/Grep/Glob calls in parallel (<= 5 turns). Environment is Windows PowerShell 5.1: never use &&, ||, head, tail, or Unix grep.]"
}

foreach ($entry in $modelCascade) {
    $mId = $entry.Id
    if ($exhausted -contains $mId) { continue }

    $modelSpec = if ($entry.SupportsEffort) { "$mId#$Effort" } else { $mId }
    $effectiveSession = ""
    $title = "oc: $Mode ($($entry.Name))"
    if ($Task) {
        $slug = (($Task + "_" + $mId).ToLowerInvariant() -replace '[^a-z0-9_-]+', '_').Trim('_')
        $effectiveSession = "ses_$slug"
    }
    if ($ResetTask -and $effectiveSession) {
        Push-Location $Cwd
        try { & opencode session delete $effectiveSession 2>$null | Out-Null } finally { Pop-Location }
    }

    $argsList = @("run", "--archived", "--auto", "--agent", $agent, "--title", $title, "-m", $modelSpec)
    if ($effectiveSession) { $argsList += @("--session", $effectiveSession) }
    $argsList += $finalPrompt

    Push-Location $Cwd
    $prevEap = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    try {
        $outputLines = "" | & opencode @argsList 2>&1
        $exitCode = $LASTEXITCODE
    }
    finally {
        $ErrorActionPreference = $prevEap
        Pop-Location
    }

    $joined = (($outputLines | ForEach-Object { "$_" }) -join "`n")
    $hitDailyOrMissing = $joined -match '(?i)(requests per day|per_day|PerDay|daily limit|Quota exceeded|Model unavailable|model not found)'

    if ($exitCode -eq 0 -and -not $hitDailyOrMissing) {
        Write-Host "[ask-flash] Completed via $($entry.Name) ($modelSpec)"
        Write-Output $joined
        exit 0
    }

    if ($hitDailyOrMissing) {
        [Console]::Error.WriteLine("[ask-flash] $($entry.Name) ($mId) unavailable or hit daily quota. Switching to next fallback model...")
        Save-ExhaustedModel -modelId $mId -reason "daily_quota_or_unavailable"
        continue
    }

    # Lỗi thực thi khác không phải daily limit thì dừng và trả kết quả ngay
    Write-Output $joined
    exit $exitCode
}

[Console]::Error.WriteLine("[ask-flash] All 4 fallback models exhausted for $today. Run with -ResetQuotaCache if quota was refreshed.")
exit 4
