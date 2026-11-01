[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$Destination,[string]$RepositoryRoot,[ValidateSet('Windows','Android')][string]$Platform='Windows')
$ErrorActionPreference='Stop'
if(-not $RepositoryRoot){$RepositoryRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))}
$RepositoryRoot=[IO.Path]::GetFullPath($RepositoryRoot);$Destination=[IO.Path]::GetFullPath($Destination)
if(-not $Destination.StartsWith($RepositoryRoot+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)){throw 'Cooked staging must stay in the repository.'}
$relative=$Destination.Substring($RepositoryRoot.Length).TrimStart('\','/')
if($relative -notmatch '^(?:Binaries|Intermediate|Saved)[\\/]'){throw 'Cooked fixture staging must remain under generated outputs.'}
$sha=[Security.Cryptography.SHA256]::Create()
try{$key=([BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($Destination.ToLowerInvariant())))).Replace('-','').Substring(0,24)}finally{$sha.Dispose()}
$source=Join-Path $RepositoryRoot "Intermediate/ContentCooked/$Platform/$key"
$mutex=[Threading.Mutex]::new($false,"Local\JetEngineCookedStage$key");$locked=$false
try{
    $locked=$mutex.WaitOne([TimeSpan]::FromSeconds(30));if(-not $locked){throw 'Cooked fixture staging is busy.'}
& (Join-Path $RepositoryRoot 'Scripts/Build/CookProjectContent.ps1') -Platform $Platform -RepositoryRoot $RepositoryRoot -OutputDirectory $source|Out-Null
foreach($project in @('Sandbox','ContentValidation')){
    $target=Join-Path $Destination "Cooked/$project"
    New-Item -ItemType Directory -Force $target|Out-Null
    Get-ChildItem -LiteralPath (Join-Path $source $project) -Filter '*.jec' -File|ForEach-Object {Copy-Item -LiteralPath $_.FullName -Destination (Join-Path $target $_.Name) -Force}
}
Copy-Item -LiteralPath (Join-Path $source 'manifest.json') -Destination (Join-Path $Destination 'Cooked/manifest.json') -Force
}finally{if($locked){$mutex.ReleaseMutex()};$mutex.Dispose()}
