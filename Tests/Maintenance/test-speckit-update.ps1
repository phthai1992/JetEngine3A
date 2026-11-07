[CmdletBinding()]
param()
$ErrorActionPreference='Stop'
$updater=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../Scripts/Maintenance/Update-SpecKit.ps1'))
$scratch=Join-Path ([IO.Path]::GetTempPath()) ('JetEngine-UpdaterFixtures-'+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory $scratch|Out-Null
function Put($Path,$Text){New-Item -ItemType Directory -Force (Split-Path -Parent $Path)|Out-Null;[IO.File]::WriteAllText($Path,$Text)}
function Hash($Path){(Get-FileHash -LiteralPath $Path).Hash.ToLowerInvariant()}
function Seal($Path,$Record){Put $Path ($Record|ConvertTo-Json -Depth 12);Put ($Path+'.sha256') (Hash $Path)}
function Fixture($Name){
    $dir=Join-Path $scratch $Name;$root=Join-Path $dir 'repo';$candidate=Join-Path $dir 'candidate'
    $p='.specify/scripts/powershell/example.ps1';$obsolete='.agents/skills/speckit-taskstoissues/SKILL.md'
    Put (Join-Path $root $p) 'old';Put (Join-Path $root $obsolete) 'legacy'
    Put (Join-Path $candidate $p) 'official-new';Put (Join-Path $root '.specify/memory/constitution.md') 'protected'
    Put (Join-Path $root '.agents/skills/unrelated/SKILL.md') 'user'
    $r=@{Schema=1;Complete=$true;Root=$root;Candidate=$candidate;Tag='v1.3.1';Commit='fixture';Writes=@{};Baseline=@{};Protected=@{};Obsolete=@($obsolete)}
    $r.Writes[$p]=Hash (Join-Path $candidate $p);$r.Baseline[$p]=Hash (Join-Path $root $p);$r.Baseline[$obsolete]=Hash (Join-Path $root $obsolete)
    $r.Protected['.specify/memory/constitution.md']=Hash (Join-Path $root '.specify/memory/constitution.md')
    $receipt=Join-Path $dir 'receipt.json';Seal $receipt $r
    return @{Root=$root;Record=$r;Receipt=$receipt;Path=$p;Candidate=$candidate;Obsolete=$obsolete}
}
function Run($f,[bool]$Pass,[int]$FailAfter=0){
    $ErrorActionPreference='Continue'
    $output=& powershell.exe -NoProfile -ExecutionPolicy Bypass -File $updater -Mode Apply -RepositoryRoot $f.Root -Receipt $f.Receipt -FailAfter $FailAfter 2>&1
    $code=$LASTEXITCODE
    $ErrorActionPreference='Stop'
    if(($code -eq 0) -ne $Pass){throw "Unexpected fixture result $code : $output"}
    if([IO.File]::ReadAllText((Join-Path $f.Root '.agents/skills/unrelated/SKILL.md')) -ne 'user'){throw 'Unowned file changed.'}
}
$f=Fixture 'apply';Run $f $true;Run $f $true
if(Test-Path (Join-Path $f.Root $f.Obsolete)){throw 'Obsolete file retained.'}
$f=Fixture 'modified-old'
$manifest=@{files=@{}};$manifest.files[$f.Path]=Hash (Join-Path $f.Root $f.Path)
Put (Join-Path $f.Root '.specify/integrations/speckit.manifest.json') ($manifest|ConvertTo-Json -Depth 5)
Put (Join-Path $f.Root $f.Path) 'user core modification'
$ErrorActionPreference='Continue'
$output=& powershell.exe -NoProfile -ExecutionPolicy Bypass -File $updater -Mode Stage -RepositoryRoot $f.Root 2>&1
$code=$LASTEXITCODE;$ErrorActionPreference='Stop'
if($code -eq 0 -or ($output|Out-String) -notmatch 'Modified old owned content'){throw 'Modified old ownership audit failed.'}
Write-Output 'PASS modified-old-owned-content (rejected before network/staging)'
foreach($name in @('candidate-missing','candidate-modified','protected','tampered-receipt','stale-baseline','path-escape','protected-write','rollback')){
    $f=Fixture $name
    switch($name){
        candidate-missing {Remove-Item -LiteralPath (Join-Path $f.Candidate $f.Path)}
        candidate-modified {Put (Join-Path $f.Candidate $f.Path) 'tampered'}
        protected {Put (Join-Path $f.Root '.specify/memory/constitution.md') 'user edit'}
        tampered-receipt {Add-Content -LiteralPath $f.Receipt 'invalid'}
        stale-baseline {Put (Join-Path $f.Root $f.Path) 'new user edit'}
        path-escape {$f.Record.Writes['../outside']='hash';Seal $f.Receipt $f.Record}
        protected-write {$f.Record.Writes['.specify/memory/constitution.md']='hash';Seal $f.Receipt $f.Record}
    }
    Run $f $false $(if($name -eq 'rollback'){1}else{0})
    if($name -eq 'rollback' -and [IO.File]::ReadAllText((Join-Path $f.Root $f.Path)) -ne 'old'){throw 'Rollback failed.'}
    Write-Output "PASS $name"
}
# A reparse escape must be rejected even when its relative path looks contained.
$f=Fixture 'junction';$outside=Join-Path $scratch 'outside';New-Item -ItemType Directory $outside|Out-Null
$junction=Join-Path $f.Root '.specify/templates';New-Item -ItemType Junction -Path $junction -Target $outside|Out-Null
$f.Record.Writes['.specify/templates/x.md']='hash';Seal $f.Receipt $f.Record;Run $f $false
Write-Output "PASS ownership, unknown preservation, memory, tampering, stale content, obsolete removal, containment, idempotence and rollback. Fixtures: $scratch"
