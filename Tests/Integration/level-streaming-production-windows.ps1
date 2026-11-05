[CmdletBinding()]
param([string]$OutputDirectory,[switch]$RunSelfTests)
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
$profile=(Get-FileHash -LiteralPath (Join-Path $root 'specs/010-architecture-remediation/p1-resource-budgets.md')).Hash
$cases=@()
try{
    foreach($project in @('Sandbox','ContentValidation')){
        $graph=& (Join-Path $root 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -Platform Windows -Project $project -CompositionProfile LevelStreaming
        $receipt=Assert-JetBuildReceipt $root Windows Debug $graph
        $receipt|ConvertTo-Json -Depth 12|Set-Content -LiteralPath (Join-Path $OutputDirectory ($project+'-build.json')) -Encoding UTF8
        $exe=$receipt.ProductionArtifact.Path;$log=Join-Path $OutputDirectory ($project+'.log');$errorLog=Join-Path $OutputDirectory ($project+'.stderr.log');$process=$null;$resized=$false
        try{
            $process=Start-LevelStreamingProcess @{FilePath=$exe;WorkingDirectory=(Split-Path -Parent $exe);WindowStyle='Hidden';PassThru=$true;RedirectStandardOutput=$log;RedirectStandardError=$errorLog}
            $timer=[Diagnostics.Stopwatch]::StartNew()
            do{
                if($process.HasExited){throw "[LevelProduction.Exit] $project exited before the final resource barrier."}
                $text=Read-LevelStreamingLog $log
                if(!$resized -and $text -match 'event=cycle;n=([0-9]+);'){$window=[LevelProbeWindow]::Find($process.Id);if($window -ne [IntPtr]::Zero){[void][LevelProbeWindow]::SetWindowPos($window,[IntPtr]::Zero,0,0,1024,640,0x16);$resized=$true}}
                if($text -match 'event=final;cycles=120;'){break}
                Start-Sleep -Milliseconds 100
            }while($timer.Elapsed.TotalSeconds -lt 180)
            $window=[LevelProbeWindow]::Find($process.Id);if($window -ne [IntPtr]::Zero){[void][LevelProbeWindow]::PostMessage($window,0x10,[IntPtr]::Zero,[IntPtr]::Zero)}
            $exited=$process.WaitForExit(10000);$process.Refresh()
            if(!$exited -or $process.ExitCode -ne 0){throw "[LevelProduction.Shutdown] graceful native drain failed (exited=$exited; exitCode=$($process.ExitCode))."}
            $text=Read-LevelStreamingLog $log
            $observed=Assert-LevelStreamingEvidence $text $project Windows $profile
            $cases+=@{Project=$project;Status=$observed.Status;Observed=$observed;Artifact=$exe;ArtifactHash=(Get-FileHash -LiteralPath $exe).Hash;Log=$log;LogHash=(Get-FileHash -LiteralPath $log).Hash;SurfaceResizeRequested=$resized}
        }finally{if($process -and !$process.HasExited){$process.Kill();$process.WaitForExit()}}
    }
}finally{foreach($key in $previous.Keys){[Environment]::SetEnvironmentVariable($key,$previous[$key],'Process')}}
$status=if(@($cases|Where-Object Status -ne 'Passed').Count){'Inconclusive'}else{'Passed'}
@{Status=$status;Source=Get-JetSourceIdentity $root;ProfileHash=$profile;Cases=$cases;Limits=@('OS window loss and physical Android evidence are separate from native render-target reloads.')}|ConvertTo-Json -Depth 12|Set-Content -LiteralPath (Join-Path $OutputDirectory 'report.json') -Encoding UTF8
Write-Host "Windows Level streaming production: $status; $OutputDirectory"
