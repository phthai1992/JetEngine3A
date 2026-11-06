[CmdletBinding()]
param()
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'LevelStreamingEvidence.ps1')
$lines=@()
for($n=0;$n -lt 120;++$n){$world=100+[int][Math]::Floor($n/10);$main=if($world%2){'00000000-0000-4000-8000-000000000001'}else{'00000000-0000-4000-8000-000000000002'};$stream=if($n%2){'00000000-0000-4000-8000-000000000003'}else{'00000000-0000-4000-8000-000000000004'};if($n%10 -eq 0){$lines+="event=main;asset=$main;world=${world}:1;player=1:${world}:1;history=1;score=$n"};$lines+="event=cycle;n=$n;mesh=$([int][Math]::Floor($n/9)%9);material=$($n%9);tuples=3;claims=3;held=2;submitted=$($n+2);completed=$n;plan=0;main=$main;stream=$stream;world=${world}:1;player=1:${world}:1"}
$lines+='event=final;cycles=120;main=00000000-0000-4000-8000-000000000001;definitions=1;tuples=1;meshes=1;materials=1;textures=0;claims=1;scopes=3;demands=1;requests=1;plan=0;gpu=1024;retiring=0'
$text=($lines -join "`n")+"`n"
$valid=Assert-LevelCentricWorkload $text
if($valid.Cycles -ne 120 -or $valid.MainAssets -ne 2 -or $valid.StreamAssets -ne 2 -or $valid.Worlds -ne 12){throw '[LevelCentric.Fixture] mixed workload census mismatch.'}
foreach($bad in @($text.Replace('00000000-0000-4000-8000-000000000004','00000000-0000-4000-8000-000000000003'),$text.Replace('00000000-0000-4000-8000-000000000002','00000000-0000-4000-8000-000000000001'),$text.Replace('history=1','history=0'),$text.Replace('world=101:1;player=1:101:1','world=100:1;player=1:101:1'),[regex]::Replace($text,'(?m)^event=cycle;n=97;.*\r?\n',''))){$rejected=$false;try{Assert-LevelCentricWorkload $bad|Out-Null}catch{$rejected=$true};if(!$rejected){throw '[LevelCentric.Fixture] invalid identity/history/cycle/target evidence accepted.'}}
Write-Host 'Level-centric mixed-workload assessor fixtures passed; no shipping/GPU observation is implied.'
$p2=@'
event=p2;step=prepared;native=100;plan=32;updates=0;world=100:1
event=p2;step=discarded;native=100;plan=0;updates=0;world=100:1
event=p2;step=prepared;native=100;plan=32;updates=0;world=100:1
event=p2;step=hide-request;native=140;plan=0;updates=0;world=100:1
items=3;rendered=3;loading=0;batches=2
event=p2;step=hidden;native=140;plan=0;updates=60;world=100:1
items=5;rendered=5;loading=0;batches=3
event=p2;step=shown;native=140;plan=0;updates=60;world=100:1
event=p2;step=discarded;native=100;plan=0;updates=0;world=100:1
'@
Assert-LevelPreparationPresentation $p2|Out-Null
foreach($bad in @($p2.Replace('updates=60','updates=0'),$p2.Replace('items=3;rendered=3','items=5;rendered=5'),$p2.Replace('step=prepared;native=100','step=prepared;native=140'),$p2.Replace('step=discarded;native=100;plan=0','step=discarded;native=100;plan=32'))){$rejected=$false;try{Assert-LevelPreparationPresentation $bad|Out-Null}catch{$rejected=$true};if(!$rejected){throw '[LevelCentric.Fixture] invalid P2 construction/update/render/discard evidence accepted.'}}
Write-Host 'P2 preparation/presentation assessor rejection fixtures passed.'
$lifecycle=@'
JetEngineLifecycle {"stage":"session.init","outcome":"success","sessionGeneration":1}
JetEngineLifecyclePreparing session=1;world=0;surface=Requested
JetEngineLifecycle {"stage":"surface.unload","reason":"RenderTargetChange","outcome":"success","sessionGeneration":1,"surfaceGeneration":1,"worldId":0,"worldGeneration":0}
JetEngineLifecycle {"stage":"surface.load","reason":"RenderTargetChange","outcome":"success","sessionGeneration":1,"surfaceGeneration":2,"worldId":0,"worldGeneration":0}
JetEngineLifecycle {"stage":"surface.unload","reason":"RenderTargetChange","outcome":"success","sessionGeneration":1,"surfaceGeneration":2,"worldId":1,"worldGeneration":1}
JetEngineLifecycle {"stage":"surface.load","reason":"RenderTargetChange","outcome":"success","sessionGeneration":1,"surfaceGeneration":3,"worldId":1,"worldGeneration":1}
event=main;world=1:1;player=1:1:1;score=25
JetEngineLifecycleAction action=reset;outcome=Requested
JetEngineLifecycle {"stage":"session.shutdown","outcome":"success","sessionGeneration":1}
JetEngineLifecycle {"stage":"session.init","outcome":"success","sessionGeneration":2}
old=1;next=2;manager=Cancelled;token=NotFound;sameArena=1
event=main;world=2:1;player=2:1:1;score=0
JetEngineLifecycle {"stage":"session.shutdown","outcome":"success","sessionGeneration":2}
'@
Assert-LevelLifecycle $lifecycle|Out-Null
foreach($bad in @($lifecycle.Replace('JetEngineLifecyclePreparing','Missing'),$lifecycle.Replace('manager=Cancelled','manager=Success'),$lifecycle.Replace('world=2:1;player=2:1:1','world=1:1;player=1:1:1'),$lifecycle.Replace('"stage":"session.shutdown","outcome":"success","sessionGeneration":2','"stage":"session.shutdown","outcome":"failure","sessionGeneration":2'))){$rejected=$false;try{Assert-LevelLifecycle $bad|Out-Null}catch{$rejected=$true};if(!$rejected){throw '[LevelCentric.Fixture] unavailable preparation/reset/qualified access/shutdown accepted.'}}
Write-Host 'Lifecycle assessor rejection fixtures passed; no live lifecycle pass is inferred.'
