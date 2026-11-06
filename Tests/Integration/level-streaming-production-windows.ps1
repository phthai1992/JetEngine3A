[CmdletBinding()]
param([string]$OutputDirectory,[switch]$RunSelfTests,[switch]$Lifecycle)
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
. (Join-Path $PSScriptRoot 'LevelStreamingEvidence.ps1')
. (Join-Path $root 'Tests/Validation/ValidationEvidence.ps1')
if($RunSelfTests){Test-LevelStreamingEvidence;return}
if(!$OutputDirectory){$OutputDirectory=Join-Path $root ('Saved/Validation/level-production-windows-'+[guid]::NewGuid().ToString('N'))}
$OutputDirectory=[IO.Path]::GetFullPath($OutputDirectory)
if(Test-Path -LiteralPath (Join-Path $OutputDirectory 'report.json')){throw '[LevelProduction.Output] existing receipt is immutable.'}
New-Item -ItemType Directory -Force $OutputDirectory|Out-Null
Add-Type @'
using System;using System.Text;using System.Runtime.InteropServices;
public static class LevelProbeWindow {
 delegate bool Visitor(IntPtr w,IntPtr p);
 [DllImport("user32.dll")]static extern bool EnumWindows(Visitor v,IntPtr p);
 [DllImport("user32.dll")]static extern uint GetWindowThreadProcessId(IntPtr w,out uint p);
 [DllImport("user32.dll")]static extern int GetClassName(IntPtr w,StringBuilder name,int count);
 [DllImport("user32.dll")]public static extern bool PostMessage(IntPtr w,uint m,IntPtr a,IntPtr b);
 [DllImport("user32.dll")]public static extern bool SetWindowPos(IntPtr w,IntPtr after,int x,int y,int width,int height,uint flags);
 public static IntPtr Find(int pid){IntPtr result=IntPtr.Zero;EnumWindows((w,p)=>{uint owner;GetWindowThreadProcessId(w,out owner);var name=new StringBuilder(128);GetClassName(w,name,128);if(owner==pid&&name.ToString()=="The Forge"){result=w;return false;}return true;},IntPtr.Zero);return result;}
}
'@
$previous=@{};foreach($key in @('JETENGINE_LEVEL_STREAMING_PROBE','JETENGINE_GPU_PROBE','JETENGINE_INPUT_TRACE')){$previous[$key]=[Environment]::GetEnvironmentVariable($key,'Process');[Environment]::SetEnvironmentVariable($key,'1','Process')}
foreach($key in @('JETENGINE_LEVEL_LIFECYCLE_PROBE','JETENGINE_LIFECYCLE_CONTROL','JETENGINE_LIFECYCLE_ACTION')){$previous[$key]=[Environment]::GetEnvironmentVariable($key,'Process')}
[Environment]::SetEnvironmentVariable('JETENGINE_LEVEL_LIFECYCLE_PROBE',$(if($Lifecycle){'1'}else{'0'}),'Process')
[Environment]::SetEnvironmentVariable('JETENGINE_LIFECYCLE_ACTION','','Process')
$profile=(Get-FileHash -LiteralPath (Join-Path $root 'specs/010-architecture-remediation/p1-resource-budgets.md')).Hash
$cases=@()
try{
    foreach($project in @('Sandbox','ContentValidation')){
        $graph=& (Join-Path $root 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -Platform Windows -Project $project -CompositionProfile LevelStreaming
        $receipt=Assert-JetBuildReceipt $root Windows Debug $graph
        $receipt|ConvertTo-Json -Depth 12|Set-Content -LiteralPath (Join-Path $OutputDirectory ($project+'-build.json')) -Encoding UTF8
        $exe=$receipt.ProductionArtifact.Path;$log=Join-Path $OutputDirectory ($project+'.log');$errorLog=Join-Path $OutputDirectory ($project+'.stderr.log');$process=$null;$resized=$false
        $control=Join-Path $OutputDirectory ($project+'-control.txt');[IO.File]::WriteAllText($control,'');[Environment]::SetEnvironmentVariable('JETENGINE_LIFECYCLE_CONTROL',$control,'Process');$reset=$false;$playingReload=$false;$firstText=$null
        try{
            $process=Start-LevelStreamingProcess @{FilePath=$exe;WorkingDirectory=(Split-Path -Parent $exe);WindowStyle='Hidden';PassThru=$true;RedirectStandardOutput=$log;RedirectStandardError=$errorLog}
            $timer=[Diagnostics.Stopwatch]::StartNew()
            do{
                if($process.HasExited){throw "[LevelProduction.Exit] $project exited before the final resource barrier."}
                $text=Read-LevelStreamingLog $log
                if(!$resized -and $text -match 'event=cycle;n=([0-9]+);'){$window=[LevelProbeWindow]::Find($process.Id);if($window -ne [IntPtr]::Zero){[void][LevelProbeWindow]::SetWindowPos($window,[IntPtr]::Zero,0,0,1024,640,0x16);$resized=$true}}
                if($Lifecycle -and !$playingReload -and $text -match 'event=p2;step=shown;'){[IO.File]::WriteAllText($control,('surface:'+([guid]::NewGuid().ToString('N'))));$playingReload=$true}
                if($text -match 'event=final;cycles=120;'){
                    if(!$Lifecycle){break}
                    if(!$reset){$firstText=$text;[IO.File]::WriteAllText($control,('reset:'+([guid]::NewGuid().ToString('N'))));$reset=$true}
                }
                $resetAt=$text.IndexOf('JetEngineLifecycleAction action=reset;outcome=Requested')
                if($Lifecycle -and $resetAt -ge 0 -and $text.Substring($resetAt) -match 'event=p2;step=shown;' -and $text -match 'manager=Cancelled;token=NotFound;sameArena=1'){break}
                Start-Sleep -Milliseconds 100
            }while($timer.Elapsed.TotalSeconds -lt 180)
            if($Lifecycle){[IO.File]::WriteAllText($control,('quit:'+([guid]::NewGuid().ToString('N'))))}
            else{$window=[LevelProbeWindow]::Find($process.Id);if($window -ne [IntPtr]::Zero){[void][LevelProbeWindow]::PostMessage($window,0x10,[IntPtr]::Zero,[IntPtr]::Zero)}}
            $exited=$process.WaitForExit(10000);$process.Refresh()
            if(!$exited -or $process.ExitCode -ne 0){throw "[LevelProduction.Shutdown] graceful native drain failed (exited=$exited; exitCode=$($process.ExitCode))."}
            $text=Read-LevelStreamingLog $log
            $manifestPath=Join-Path (Split-Path -Parent $receipt.Composition.Generated) 'cooked/manifest.json';$manifest=Get-Content -LiteralPath $manifestPath -Raw|ConvertFrom-Json
            $observed=Assert-LevelStreamingEvidence $(if($Lifecycle){$firstText}else{$text}) $project Windows $profile $manifest
            $lifecycleResult=if($Lifecycle){Assert-LevelLifecycle $text}else{$null}
            if($Lifecycle){[IO.File]::WriteAllText((Join-Path $OutputDirectory ($project+'-first-session.log')),$firstText)}
            $cases+=@{Project=$project;Status=$observed.Status;Lifecycle=$lifecycleResult;Observed=$observed;Artifact=$exe;ArtifactHash=(Get-FileHash -LiteralPath $exe).Hash;Manifest=$manifestPath;ManifestHash=(Get-FileHash -LiteralPath $manifestPath).Hash;Log=$log;LogHash=(Get-FileHash -LiteralPath $log).Hash;SurfaceResizeRequested=$resized}
        }finally{if($process -and !$process.HasExited){$process.Kill();$process.WaitForExit()}}
    }
}finally{foreach($key in $previous.Keys){[Environment]::SetEnvironmentVariable($key,$previous[$key],'Process')}}
$status=if(@($cases|Where-Object Status -ne 'Passed').Count){'Inconclusive'}else{'Passed'}
@{Status=$status;Source=Get-JetSourceIdentity $root;ProfileHash=$profile;Cases=$cases;Limits=@('OS window loss and physical Android evidence are separate from native render-target reloads.')}|ConvertTo-Json -Depth 12|Set-Content -LiteralPath (Join-Path $OutputDirectory 'report.json') -Encoding UTF8
Write-Host "Windows Level streaming production: $status; $OutputDirectory"
