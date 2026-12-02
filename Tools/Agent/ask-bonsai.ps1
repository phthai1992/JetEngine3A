[CmdletBinding()]
param(
    [string]$Prompt = "",

    [ValidateSet("read", "exec")]
    [string]$Mode = "read",

    [ValidateSet("low", "medium", "xhigh")]
    [string]$Effort = "low",

    [string]$Cwd = (Get-Location).Path,

    [string]$Model = "llamacpp/bonsai-2.5-27b",

    [string]$Task = "",

    [switch]$ResetTask,

    [string]$Session = "",

    [string]$HealthUrl = "http://127.0.0.1:8080/health",

    [switch]$Raw,

    [switch]$Standalone
)

$ErrorActionPreference = "Stop"

# Resolve deterministic task-scoped session ID if -Task is specified
$effectiveSession = $Session
$title = "bonsai: oneshot"
if ($Task) {
    $slug = ($Task.ToLowerInvariant() -replace '[^a-z0-9_-]+', '_').Trim('_')
    if (-not $slug) {
        [Console]::Error.WriteLine("[ask-bonsai] Invalid -Task name: '$Task'")
        exit 2
    }
    $effectiveSession = "ses_bonsai_$slug"
    $title = "bonsai: $slug"
}
elseif ($effectiveSession) {
    $title = "bonsai: $effectiveSession"
}

# Handle -ResetTask (delete existing task session; exit cleanly if no prompt given)
if ($ResetTask) {
    if (-not $effectiveSession) {
        [Console]::Error.WriteLine("[ask-bonsai] -ResetTask requires -Task or -Session.")
        exit 2
    }
    Push-Location $Cwd
    try {
        & opencode session delete $effectiveSession 2>$null | Out-Null
    }
    finally {
        Pop-Location
    }
    if (-not $Prompt) {
        exit 0
    }
}

if (-not $Prompt) {
    [Console]::Error.WriteLine("[ask-bonsai] -Prompt is required unless using -ResetTask alone.")
    exit 2
}

# 1. Fast health check so we never hang if local llama-server is offline
try {
    $health = Invoke-RestMethod -Uri $HealthUrl -TimeoutSec 2 -ErrorAction Stop
    if ($health.status -and $health.status -ne "ok") {
        [Console]::Error.WriteLine("[ask-bonsai] Local LLM server unhealthy: $($health | ConvertTo-Json -Compress)")
        exit 3
    }
}
catch {
    [Console]::Error.WriteLine("[ask-bonsai] Local LLM server unreachable at $HealthUrl. Start llama-server and retry.")
    exit 3
}

# 2. Map mode to OpenCode agent
$agent = if ($Mode -eq "read") { "plan" } else { "build" }
$modelSpec = "$Model#$Effort"

# 3. Build compact output instruction unless -Raw
$finalPrompt = $Prompt
if (-not $Raw) {
    $suffix = "`n`n[Output rules for parent agent: Be concise and dense. Cite exact relative paths with line ranges (path:start-end). Do not paste full files; include only essential signatures/snippets/errors. Do NOT spawn subagents (no task/explore/general delegation); execute directly with your own tools. Environment is Windows PowerShell: prefer built-in Read/Grep/Glob tools; if running shell commands, use PowerShell syntax only (never Unix grep/head/tail/&&).]"
    $finalPrompt = $Prompt + $suffix
}

# 4. Build argument list (--title avoids extra local title-gen LLM call)
$argsList = @("run", "--archived", "--auto", "--agent", $agent, "--title", $title, "-m", $modelSpec)
if ($Standalone) {
    $argsList += "--standalone"
}
if ($effectiveSession) {
    $argsList += @("--session", $effectiveSession)
}
$argsList += $finalPrompt

# 5. Execute inside target directory with closed stdin (prevents non-TTY hang)
Push-Location $Cwd
try {
    "" | & opencode @argsList
    $exitCode = $LASTEXITCODE
}
finally {
    Pop-Location
}

exit $exitCode
