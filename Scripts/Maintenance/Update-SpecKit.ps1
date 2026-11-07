[CmdletBinding()]
param(
    [ValidateSet('Stage','Apply')][string]$Mode='Stage',
    [string]$RepositoryRoot,
    [string]$Receipt,
    [string]$Tag='v1.3.2',
    [string]$Commit='55264c2f2f2d1146f02abc543cb913dcdf1f9342',
    [string]$StageParent,
    [int]$FailAfter=0
)
$ErrorActionPreference='Stop'
if(!$RepositoryRoot){$RepositoryRoot=Join-Path $PSScriptRoot '../..'}
$RepositoryRoot=[IO.Path]::GetFullPath($RepositoryRoot).TrimEnd('\','/')
function Safe([string]$Root,[string]$Relative) {
    if([IO.Path]::IsPathRooted($Relative) -or $Relative -match '(^|[\\/])\.\.([\\/]|$)'){throw "Unsafe path: $Relative"}
    $full=[IO.Path]::GetFullPath((Join-Path $Root $Relative))
    if(!$full.StartsWith($Root.TrimEnd('\','/')+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)){throw "Path escape: $Relative"}
    $probe=$full
    while($probe){
        if((Test-Path -LiteralPath $probe) -and ((Get-Item -Force -LiteralPath $probe).Attributes -band [IO.FileAttributes]::ReparsePoint)){throw "Reparse point: $probe"}
        $probe=Split-Path -Parent $probe
    }
    return $full
}
function Hash([string]$Path){if(Test-Path -LiteralPath $Path -PathType Leaf){return (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant()};return $null}
function WriteJson([string]$Path,$Value){[IO.File]::WriteAllText($Path,($Value|ConvertTo-Json -Depth 40),[Text.UTF8Encoding]::new($false))}
function Map($Object){$map=@{};if($Object){foreach($p in $Object.PSObject.Properties){$map[$p.Name]=$p.Value}};return $map}
function Owned([string]$Root){
    $result=@{}
    foreach($manifest in Get-ChildItem -LiteralPath (Join-Path $Root '.specify/integrations') -Filter '*.manifest.json'){
        $m=Get-Content -Raw -LiteralPath $manifest.FullName|ConvertFrom-Json
        foreach($p in $m.files.PSObject.Properties){$null=Safe $Root $p.Name;$result[$p.Name]=$p.Value}
    };return $result
}
function Allowed([string]$Path){
    return $Path -match '^\.specify/(scripts/|templates/|integrations/|workflows/|extensions/|\.gitignore$|integration.json$|init-options.json$|extensions.yml$)' -or $Path -match '^\.(agents|claude)/skills/speckit-[^/]+/'
}
function Invoke-SpecKit([string[]]$Arguments){
    & uv tool run --from "git+https://github.com/github/spec-kit.git@$Commit" specify @Arguments
    if($LASTEXITCODE -ne 0){throw "Official CLI failed ($LASTEXITCODE): $Arguments"}
}
$savedEnvironment=@{}
foreach($item in Get-ChildItem Env:SPECIFY_*){$savedEnvironment[$item.Name]=$item.Value;[Environment]::SetEnvironmentVariable($item.Name,$null,'Process')}
try {
if($Mode -eq 'Stage'){
    $old=Owned $RepositoryRoot
    foreach($p in $old.Keys){
        $file=Safe $RepositoryRoot $p
        if(!(Test-Path -LiteralPath $file)){throw "Missing old managed file: $p"}
        $normalized=[Text.Encoding]::UTF8.GetString([IO.File]::ReadAllBytes($file)).Replace("`r`n","`n")
        $sha=[Security.Cryptography.SHA256]::Create()
        try{$lf=([BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($normalized)))).Replace('-','').ToLowerInvariant()}finally{$sha.Dispose()}
        if((Hash $file) -ne $old[$p] -and $lf -ne $old[$p]){throw "Modified old owned content: $p"}
    }
    $release=Invoke-RestMethod 'https://api.github.com/repos/github/spec-kit/releases/latest'
    if($release.draft -or $release.prerelease -or $release.tag_name -ne $Tag){throw 'Target must be the verified latest stable release.'}
    $remote=@(& git ls-remote https://github.com/github/spec-kit.git "refs/tags/$Tag" "refs/tags/$Tag^{}")
    if($LASTEXITCODE -ne 0 -or !($remote -match "^$Commit\s")){throw 'Release commit does not match pin.'}
    if(!$StageParent){$StageParent=Join-Path ([IO.Path]::GetTempPath()) ('JetEngine-SpecKitUpgrade-'+[guid]::NewGuid().ToString('N'))}
    $StageParent=[IO.Path]::GetFullPath($StageParent)
    if(Test-Path -LiteralPath $StageParent){throw 'StageParent must be new.'}
    if($StageParent.StartsWith($RepositoryRoot+'\',[StringComparison]::OrdinalIgnoreCase)){throw 'Staging must be outside the repository.'}
    New-Item -ItemType Directory -Path $StageParent|Out-Null
    $null=Safe $StageParent 'reference'
    foreach($name in @('reference','candidate')){
        $dest=Safe $StageParent $name
        Invoke-SpecKit @('init',$dest,'--integration','claude','--script','ps','--non-interactive','--ignore-agent-tools','--integration-options=--events false')
        Push-Location $dest
        try {
            Invoke-SpecKit @('integration','install','codex','--script','ps','--integration-options=--skills --events false')
            Invoke-SpecKit @('extension','add','github','--version','1.0.5')
            Invoke-SpecKit @('integration','use','codex'); Invoke-SpecKit @('integration','use','claude')
        } finally {Pop-Location}
    }
    $candidate=Safe $StageParent 'candidate';$reference=Safe $StageParent 'reference'
    # Memory is authored project input, never a scaffold replacement target.
    foreach($file in Get-ChildItem -Force -Recurse -File (Join-Path $RepositoryRoot '.specify/memory')){
        $relative=$file.FullName.Substring($RepositoryRoot.Length+1)
        $dest=Safe $candidate $relative;New-Item -ItemType Directory -Force (Split-Path -Parent $dest)|Out-Null
        Copy-Item -LiteralPath $file.FullName -Destination $dest -Force
    }
    $new=Owned $candidate
    foreach($p in $new.Keys){if((Hash (Safe $candidate $p)) -ne $new[$p] -or (Hash (Safe $reference $p)) -ne $new[$p]){throw "Official manifest/reference drift: $p"}}
    $writes=@{}
    foreach($file in Get-ChildItem -Force -Recurse -File $candidate){
        $p=$file.FullName.Substring($candidate.Length+1).Replace('\','/')
        if(!(Allowed $p) -or $p -match '/\.cache/'){continue}
        $writes[$p]=Hash $file.FullName
    }
    $baseline=@{};foreach($p in @($writes.Keys)+@($old.Keys)){$baseline[$p]=Hash (Safe $RepositoryRoot $p)}
    $protected=@{}
    foreach($p in @('.specify/memory','.claude/settings.local.json','AGENTS.md','CLAUDE.md')){
        $path=Safe $RepositoryRoot $p
        if(Test-Path -LiteralPath $path){foreach($file in Get-ChildItem -Force -Recurse -File -LiteralPath $path){$rel=$file.FullName.Substring($RepositoryRoot.Length+1).Replace('\','/');$protected[$rel]=Hash $file.FullName}}
    }
    $record=@{Schema=1;Root=$RepositoryRoot;Tag=$Tag;Commit=$Commit;Release=$release.html_url;Published=$release.published_at;Candidate=$candidate;Reference=$reference;Writes=$writes;Baseline=$baseline;Protected=$protected;Obsolete=@($old.Keys|Where-Object{!$writes.ContainsKey($_)});Complete=$true}
    $Receipt=Join-Path $StageParent 'receipt.json';WriteJson $Receipt $record
    [IO.File]::WriteAllText($Receipt+'.sha256',(Hash $Receipt))
    Write-Output "Receipt: $Receipt"
} else {
    $Receipt=[IO.Path]::GetFullPath($Receipt);$stage=Split-Path -Parent $Receipt
    $null=Safe $stage (Split-Path -Leaf $Receipt)
    if((Hash $Receipt) -ne ([IO.File]::ReadAllText($Receipt+'.sha256')).Trim()){throw 'Tampered receipt.'}
    $r=Get-Content -Raw -LiteralPath $Receipt|ConvertFrom-Json
    if(!$r.Complete -or $r.Schema -ne 1 -or $r.Root -ne $RepositoryRoot){throw 'Incomplete/wrong destination receipt.'}
    $candidate=Safe $stage 'candidate'
    if($r.Candidate -ne $candidate){throw 'Candidate escape.'}
    $writes=Map $r.Writes;$baseline=Map $r.Baseline;$protected=Map $r.Protected
    foreach($p in $writes.Keys){
        if(!(Allowed $p)){throw "Unapproved write: $p"}
        if((Hash (Safe $candidate $p)) -ne $writes[$p]){throw "Missing/tampered candidate: $p"}
    }
    foreach($p in $protected.Keys){if((Hash (Safe $RepositoryRoot $p)) -ne $protected[$p]){throw "Protected input changed: $p"}}
    $already=$true
    foreach($p in $writes.Keys){if((Hash (Safe $RepositoryRoot $p)) -ne $writes[$p]){$already=$false}}
    foreach($p in $r.Obsolete){if(Test-Path -LiteralPath (Safe $RepositoryRoot $p)){$already=$false}}
    if($already){Write-Output 'Already applied; verified no-op.';return}
    foreach($p in $baseline.Keys){if((Hash (Safe $RepositoryRoot $p)) -ne $baseline[$p]){throw "Stale destination baseline: $p"}}
    $backup=Safe $stage ('backup-'+[guid]::NewGuid().ToString('N'));New-Item -ItemType Directory $backup|Out-Null
    $changed=@();$count=0
    try {
        foreach($p in @($writes.Keys|Sort-Object)+@($r.Obsolete)){
            if(!(Allowed $p) -or !$baseline.ContainsKey($p)){throw "Unapproved mutation: $p"}
            $dest=Safe $RepositoryRoot $p;$copy=Safe $backup $p
            if(Test-Path -LiteralPath $dest){New-Item -ItemType Directory -Force (Split-Path -Parent $copy)|Out-Null;Copy-Item -LiteralPath $dest -Destination $copy}
            $changed+=,$p
            if($writes.ContainsKey($p)){New-Item -ItemType Directory -Force (Split-Path -Parent $dest)|Out-Null;Copy-Item -LiteralPath (Safe $candidate $p) -Destination $dest -Force}
            elseif(Test-Path -LiteralPath $dest){Remove-Item -LiteralPath $dest}
            $count++;if($FailAfter -and $count -ge $FailAfter){throw 'Injected apply failure.'}
        }
        foreach($p in $writes.Keys){if((Hash (Safe $RepositoryRoot $p)) -ne $writes[$p]){throw "Post-apply drift: $p"}}
        foreach($p in $protected.Keys){if((Hash (Safe $RepositoryRoot $p)) -ne $protected[$p]){throw "Protected input changed: $p"}}
    } catch {
        foreach($p in $changed){$dest=Safe $RepositoryRoot $p;$copy=Safe $backup $p;if(Test-Path -LiteralPath $copy){Copy-Item -LiteralPath $copy -Destination $dest -Force}elseif(Test-Path -LiteralPath $dest){Remove-Item -LiteralPath $dest}}
        WriteJson (Join-Path $backup 'failure.json') @{Reason=$_.Exception.Message;Changed=$changed};throw
    }
    WriteJson (Join-Path $backup 'applied.json') @{Receipt=$Receipt;Changed=$changed;Version=$r.Tag;Commit=$r.Commit}
    Write-Output "Applied $($r.Tag) / $($r.Commit); exact recovery bytes: $backup"
}
} finally {
    foreach($item in Get-ChildItem Env:SPECIFY_*){[Environment]::SetEnvironmentVariable($item.Name,$null,'Process')}
    foreach($key in $savedEnvironment.Keys){[Environment]::SetEnvironmentVariable($key,$savedEnvironment[$key],'Process')}
}
