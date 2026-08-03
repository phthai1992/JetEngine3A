[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$repoRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))

$generatedRoots = @(
    'Binaries', 'Intermediate', 'DerivedData', 'Saved', 'Captures', 'Build'
)
$trackedGenerated = @(git -C $repoRoot ls-files -- $generatedRoots)
if ($trackedGenerated.Count) {
    throw "Generated output is tracked: $($trackedGenerated -join ', ')"
}

$probePaths = @(
    'Build/Windows/JetEngine.sln',
    'Binaries/Win64/Automation/JetEngineSandbox.exe',
    'Binaries/Win64/Automation/CompiledShaders/DIRECT3D12/Triangle.vert_0.dxil',
    'Binaries/Win64/Automation/Captures/JetEngineSandbox_triangle.png',
    'Binaries/Win64/Automation/Lifecycle/entry-lifecycle.json'
)
foreach ($relative in $probePaths) {
    $absolute = Join-Path $repoRoot $relative
    if (Test-Path -LiteralPath $absolute) {
        git -C $repoRoot check-ignore -q -- $relative
        if ($LASTEXITCODE -ne 0) { throw "Generated path is not ignored: $relative" }
    }
}

$authoredBuildInputs = @(Get-ChildItem -LiteralPath (Join-Path $repoRoot 'Scripts\Build\Windows') -File)
foreach ($input in $authoredBuildInputs) {
    $relative = $input.FullName.Substring($repoRoot.Length + 1).Replace('\', '/')
    git -C $repoRoot check-ignore -q -- $relative
    if ($LASTEXITCODE -eq 0) { throw "Authored build input is incorrectly ignored: $relative" }
}

$visibleGenerated = @(git -C $repoRoot status --short --untracked-files=all | Where-Object {
    $_ -match '^\?\? (?:Binaries|Intermediate|DerivedData|Saved|Captures|Build)/'
})
if ($visibleGenerated.Count) {
    throw "Generated output escaped ignore rules: $($visibleGenerated -join ', ')"
}

Write-Host 'Generated-output tracking validation passed.'
