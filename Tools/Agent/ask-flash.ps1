[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$Prompt,
    [ValidateSet("read", "exec")][string]$Mode = "read",
    [ValidateSet("low", "medium", "high")][string]$Effort = "high",
    [string]$Cwd = "",
    [string]$Task = "",
    [string]$Model = "",
    [switch]$ResetTask,
    [switch]$ResetQuotaCache,
    [switch]$StreamConsole,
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
$liveLogFile = Join-Path $quotaDir "flash_live.log"
$today = (Get-Date).ToString("yyyy-MM-dd")

# Rotate live log only if > 5 MB so Get-Content -Wait keeps tailing cleanly across tasks
if ((Test-Path -LiteralPath $liveLogFile) -and ((Get-Item -LiteralPath $liveLogFile).Length -gt 5MB)) {
    $backupLog = Join-Path $quotaDir "flash_live.prev.log"
    Move-Item -LiteralPath $liveLogFile -Destination $backupLog -Force
}

$utf8NoBom = New-Object System.Text.UTF8Encoding($false)
function Write-LiveLog([string]$Text) {
    try {
        [System.IO.File]::AppendAllText($script:liveLogFile, $Text + [Environment]::NewLine, $script:utf8NoBom)
    } catch {}
    if ($script:StreamConsole) {
        [Console]::Error.WriteLine($Text)
        [Console]::Error.Flush()
    }
}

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
    @{ Id = "google/gemini-3.1-flash-lite"; SupportsEffort = $false; Name = "Gemini 3.1 Flash Lite" }
)

if ($Model) {
    $supportsEffort = ($Model -notmatch 'gemma') -and ($Model -notmatch '3\.1-flash-lite') -and ($Model -notmatch '2\.5-flash-lite')
    $modelCascade = @(@{ Id = $Model; SupportsEffort = $supportsEffort; Name = $Model })
    $exhausted = @()
}

$agent = if ($Mode -eq "read") { "plan" } else { "build" }
$finalPrompt = if ($Raw) { $Prompt } else {
    "$Prompt`n`n[Output rules: Be concise and dense. Cite exact relative path:start-end. Do NOT paste full files. Do NOT spawn subagents. Batch Read/Grep/Glob calls in parallel (<= 5 turns). Environment is Windows PowerShell 5.1: never use &&, ||, head, tail, or Unix grep.]"
}

$dailyLimitPattern = '(?i)(requests per day|per_day|PerDay|daily limit|Quota exceeded|Model unavailable|model not found|no longer available)'

function Invoke-OpenCodeLogged {
    param(
        [string]$WorkingDir,
        [string[]]$Arguments
    )

    $opencodeCmd = (Get-Command opencode.exe -ErrorAction SilentlyContinue)
    if (-not $opencodeCmd) {
        $npmOpencode = Join-Path $env:APPDATA "npm\node_modules\@opencode\cli\bin\opencode.exe"
        if (Test-Path -LiteralPath $npmOpencode) {
            $exePath = $npmOpencode
        } else {
            $exePath = "opencode.cmd"
        }
    } else {
        $exePath = $opencodeCmd.Source
    }

    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = $exePath
    $psi.WorkingDirectory = $WorkingDir
    $psi.UseShellExecute = $false
    $psi.RedirectStandardInput = $true
    $psi.RedirectStandardOutput = $true
    $psi.RedirectStandardError = $true
    $psi.StandardOutputEncoding = [System.Text.Encoding]::UTF8
    $psi.StandardErrorEncoding = [System.Text.Encoding]::UTF8

    $escapedArgs = foreach ($a in $Arguments) {
        if ($a -match '[\s"`]' -or $a -eq "") {
            '"' + ($a -replace '(\\*)"', '$1$1\"' -replace '(\\+)$', '$1$1') + '"'
        } else {
            $a
        }
    }
    $psi.Arguments = ($escapedArgs -join " ")

    $proc = New-Object System.Diagnostics.Process
    $proc.StartInfo = $psi

    [void]$proc.Start()
    $proc.StandardInput.Close()

    $rawErrors = New-Object System.Collections.Generic.List[string]
    $stepTexts = New-Object System.Collections.Generic.List[string]
    $lastReport = ""
    $hitDaily = $false
    $stepNum = 0

    $outTask = $proc.StandardOutput.ReadLineAsync()
    $errTask = $proc.StandardError.ReadLineAsync()

    while (-not $proc.HasExited -or $null -ne $outTask -or $null -ne $errTask) {
        $progressed = $false

        if ($null -ne $outTask -and $outTask.IsCompleted) {
            $line = $outTask.Result
            if ($null -eq $line) {
                $outTask = $null
            } else {
                if ($line -match $dailyLimitPattern) { $hitDaily = $true }
                $ts = (Get-Date).ToString("HH:mm:ss")
                $parsed = $null
                if ($line.TrimStart().StartsWith("{")) {
                    try { $parsed = $line | ConvertFrom-Json } catch { $parsed = $null }
                }

                if ($null -ne $parsed -and $parsed.type) {
                    switch ($parsed.type) {
                        "step_start" {
                            $stepNum++
                            $stepTexts.Clear()
                            Write-LiveLog "[$ts] --- Step $stepNum ---"
                        }
                        "tool_use" {
                            $toolName = $parsed.part.tool
                            $status = if ($parsed.part.state) { $parsed.part.state.status } else { "" }
                            $title = if ($parsed.part.state -and $parsed.part.state.title) { $parsed.part.state.title } else { "" }
                            if (-not $title -and $parsed.part.state -and $parsed.part.state.input) {
                                $inp = $parsed.part.state.input
                                if ($inp.filePath) { $title = $inp.filePath }
                                elseif ($inp.path) { $title = $inp.path }
                                elseif ($inp.pattern) { $title = $inp.pattern }
                                elseif ($inp.command) { $title = $inp.command }
                            }
                            Write-LiveLog "[$ts] [tool:$toolName] $status $title"
                        }
                        "text" {
                            $txt = $parsed.part.text
                            if ($txt) {
                                $stepTexts.Add($txt)
                                $lastReport = ($stepTexts -join "`n")
                                Write-LiveLog "[$ts] [text]`n$txt"
                            }
                        }
                        "step_finish" {
                            $reason = $parsed.part.reason
                            $tok = $parsed.part.tokens
                            if ($tok) {
                                Write-LiveLog "[$ts] [finish:$reason] in=$($tok.input) out=$($tok.output)"
                            } else {
                                Write-LiveLog "[$ts] [finish:$reason]"
                            }
                        }
                        "error" {
                            $errMsg = if ($parsed.error -and $parsed.error.message) { $parsed.error.message } else { $line }
                            $rawErrors.Add($errMsg)
                            Write-LiveLog "[$ts] [ERROR] $errMsg"
                            if ($errMsg -match $dailyLimitPattern) { $hitDaily = $true }
                        }
                        default {
                            Write-LiveLog "[$ts] [$($parsed.type)] $line"
                        }
                    }
                } elseif ($line.Trim().Length -gt 0) {
                    Write-LiveLog "[$ts] $line"
                    $rawErrors.Add($line)
                }
                $outTask = $proc.StandardOutput.ReadLineAsync()
            }
            $progressed = $true
        }

        if ($null -ne $errTask -and $errTask.IsCompleted) {
            $line = $errTask.Result
            if ($null -eq $line) {
                $errTask = $null
            } else {
                $ts = (Get-Date).ToString("HH:mm:ss")
                Write-LiveLog "[$ts] [stderr] $line"
                if ($line.Trim().Length -gt 0) { $rawErrors.Add($line) }
                if ($line -match $dailyLimitPattern) { $hitDaily = $true }
                $errTask = $proc.StandardError.ReadLineAsync()
            }
            $progressed = $true
        }

        if ($hitDaily -and -not $proc.HasExited) {
            try { $proc.Kill() } catch {}
            break
        }

        if (-not $progressed) {
            Start-Sleep -Milliseconds 50
        }
    }
    try { $proc.WaitForExit(3000) | Out-Null } catch {}

    return [pscustomobject]@{
        ExitCode      = if ($hitDaily) { 429 } else { $proc.ExitCode }
        HitDailyLimit = [bool]$hitDaily
        Report        = $lastReport
        Errors        = ($rawErrors -join "`n")
    }
}

foreach ($entry in $modelCascade) {
    $mId = $entry.Id
    if ($exhausted -contains $mId) {
        Write-LiveLog "[$(Get-Date -Format 'HH:mm:ss')] [ask-flash] Skipping $($entry.Name) ($mId) - cached as exhausted for $today."
        continue
    }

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

    $argsList = @("run", "--archived", "--auto", "--format", "json", "--agent", $agent, "--title", $title, "-m", $modelSpec)
    if ($effectiveSession) { $argsList += @("--session", $effectiveSession) }
    $argsList += $finalPrompt

    $stamp = (Get-Date).ToString("yyyy-MM-dd HH:mm:ss")
    Write-LiveLog ""
    Write-LiveLog "========== [$stamp] START $($entry.Name) ($modelSpec) [mode=$Mode, agent=$agent] =========="
    $result = Invoke-OpenCodeLogged -WorkingDir $Cwd -Arguments $argsList
    $hitDailyOrMissing = $result.HitDailyLimit -or ($result.Errors -match $dailyLimitPattern)

    if ($result.ExitCode -eq 0 -and -not $hitDailyOrMissing) {
        Write-LiveLog "========== [$(Get-Date -Format 'HH:mm:ss')] DONE via $($entry.Name) =========="
        Write-Output "[ask-flash] Completed via $($entry.Name) ($modelSpec)"
        if ($result.Report) {
            Write-Output $result.Report
        }
        exit 0
    }

    if ($hitDailyOrMissing) {
        Write-LiveLog "[$(Get-Date -Format 'HH:mm:ss')] [ask-flash] $($entry.Name) ($mId) unavailable or hit daily quota. Switching..."
        if (-not $Model) {
            Save-ExhaustedModel -modelId $mId -reason "daily_quota_or_unavailable"
        }
        continue
    }

    Write-LiveLog "========== [$(Get-Date -Format 'HH:mm:ss')] FAILED exit=$($result.ExitCode) via $($entry.Name) =========="
    [Console]::Error.WriteLine("[ask-flash] Failed (exit=$($result.ExitCode)) via $($entry.Name). Full log: $liveLogFile")
    if ($result.Errors) { Write-Output $result.Errors }
    elseif ($result.Report) { Write-Output $result.Report }
    exit $result.ExitCode
}

[Console]::Error.WriteLine("[ask-flash] All fallback models exhausted for $today. Run with -ResetQuotaCache if quota was refreshed.")
exit 4
