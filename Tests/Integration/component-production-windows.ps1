[CmdletBinding()]
param(
    [ValidateSet('All','Sandbox','ContentValidation')][string]$Project='All',
    [ValidateSet('Debug','Release')][string]$Configuration='Debug',
    [ValidateRange(5,600)][int]$TimeoutSeconds=180,
    [string]$OutputDirectory,
    [switch]$RunSelfTests
)
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
. (Join-Path $PSScriptRoot 'ComponentEvidence.ps1')
if($RunSelfTests){Test-ComponentEvidence;Test-ComponentRunnerControls $root;return}
$OutputDirectory=New-ComponentOutput $root $OutputDirectory 'component-production-windows'
$report=@{SchemaVersion=1;Kind='ComponentProduction';Platform='Windows';Project=$Project;Configuration=$Configuration;
    Status='Failed';Cases=@();Limits=@('Host render-target reload is separate from OS window loss. Visual inspection remains separate. No device/FPS/thermal claim.')}
$failure=$null
try {
    $report.Source=Get-JetSourceIdentity $root
    # Release deliberately disables native probe selection. A launch-only run
    # cannot certify this feature, even when the Release native suites pass.
    if($Configuration -ne 'Debug') {
        $report.Status='Inconclusive'
        throw '[Component.Production.Configuration] Release disables component probe selection/observations; use Debug for this production journey.'
    }
    if(!('ComponentProbeWindow' -as [type])) {Add-Type @'
using System;using System.Text;using System.Runtime.InteropServices;
public static class ComponentProbeWindow {
 delegate bool Visitor(IntPtr w,IntPtr p);
 [DllImport("user32.dll")]static extern bool EnumWindows(Visitor v,IntPtr p);
 [DllImport("user32.dll")]static extern uint GetWindowThreadProcessId(IntPtr w,out uint p);
 [DllImport("user32.dll")]static extern int GetClassName(IntPtr w,StringBuilder name,int count);
 [DllImport("user32.dll")]public static extern bool PostMessage(IntPtr w,uint m,IntPtr a,IntPtr b);
 public static IntPtr Find(int pid){IntPtr result=IntPtr.Zero;EnumWindows((w,p)=>{uint owner;GetWindowThreadProcessId(w,out owner);var name=new StringBuilder(128);GetClassName(w,name,128);if(owner==pid&&name.ToString()=="The Forge"){result=w;return false;}return true;},IntPtr.Zero);return result;}
}
'@}
    $projects=if($Project -eq 'All'){@('Sandbox','ContentValidation')}else{@($Project)}
    foreach($selected in $projects) {
        $caseDirectory=New-ComponentOutput $root (Join-Path $OutputDirectory $selected) 'unused'
        $case=@{Project=$selected;Status='Failed';SurfaceRequested=$false;ForcedTermination=$false;VisualStatus='Pending inspection'}
        $process=$null;$binding=$null
        try {
            $binding=Get-ComponentBinding $root Windows $Configuration $selected
            $binding.Remove('Graph')
            Write-ComponentJson (Join-Path $caseDirectory 'binding.json') $binding
            # An isolated selected runtime keeps earlier Lifecycle exports and
            # caches intact. Copy the selected cooked tree, not the last build's
            # shared staging tree. Every copied input is hash checked.
            $runtime=New-ComponentOutput $root (Join-Path $caseDirectory 'runtime') 'unused'
            $stageRoot=Split-Path -Parent $binding.Artifact.Path
            $inputs=@($binding.Artifact.Path)
            $inputs+=@(Get-ChildItem -LiteralPath $stageRoot -File|Where-Object {$_.Extension -eq '.dll' -or $_.Name -in @('gpu.data','PathStatement.txt')}|ForEach-Object FullName)
            foreach($directory in @('CompiledShaders','Content')) {
                $source=Join-Path $stageRoot $directory
                if(!(Test-Path -LiteralPath $source -PathType Container)){throw "[Component.Stage] missing $directory."}
                $inputs+=@(Get-ChildItem -LiteralPath $source -Recurse -File|ForEach-Object FullName)
            }
            $copies=@()
            foreach($source in $inputs) {
                $relative=$source.Substring($stageRoot.Length+1);$destination=Join-Path $runtime $relative
                [void](New-Item -ItemType Directory -Force -Path (Split-Path -Parent $destination))
                $hash=(Get-FileHash -LiteralPath $source).Hash
                Copy-Item -LiteralPath $source -Destination $destination
                if((Get-FileHash -LiteralPath $destination).Hash -cne $hash){throw '[Component.Stage] runtime copy changed.'}
                $copies+=@{Source=$source;Path=$destination;Hash=$hash}
            }
            $cookedRoot=Split-Path -Parent $binding.Manifest
            foreach($source in @(Get-ChildItem -LiteralPath $cookedRoot -Recurse -File)) {
                $destination=Join-Path $runtime ('Cooked/'+$source.FullName.Substring($cookedRoot.Length+1))
                [void](New-Item -ItemType Directory -Force -Path (Split-Path -Parent $destination))
                $hash=(Get-FileHash -LiteralPath $source.FullName).Hash
                Copy-Item -LiteralPath $source.FullName -Destination $destination
                if((Get-FileHash -LiteralPath $destination).Hash -cne $hash){throw '[Component.Stage] selected cooked copy changed.'}
                $copies+=@{Source=$source.FullName;Path=$destination;Hash=$hash}
            }
            Write-ComponentJson (Join-Path $caseDirectory 'runtime-inputs.json') $copies
            $exe=Join-Path $runtime (Split-Path -Leaf $binding.Artifact.Path)
            $control=Join-Path $caseDirectory 'host-control.txt';[IO.File]::WriteAllText($control,'')
            $log=Join-Path $caseDirectory 'stdout.log';$stderr=Join-Path $caseDirectory 'stderr.log'
            $environment=@{JETENGINE_COMPONENT_PROBE='1';JETENGINE_LEVEL_STREAMING_PROBE='0';JETENGINE_LEVEL_LIFECYCLE_PROBE='0';
                JETENGINE_INPUT_TRACE='1';JETENGINE_INPUT_DROP='0';JETENGINE_GPU_PROBE='1';JETENGINE_LIFECYCLE_ACTION='';JETENGINE_LIFECYCLE_CONTROL=$control}
            Invoke-ComponentEnvironment $environment {
                $process=Start-Process -FilePath $exe -WorkingDirectory $runtime -WindowStyle Hidden -PassThru -RedirectStandardOutput $log -RedirectStandardError $stderr
                $null=$process.Handle # Keep the native exit status after process disappearance.
                $case.ProcessId=$process.Id
                $timer=[Diagnostics.Stopwatch]::StartNew();$done=$false
                try {
                    do {
                        if($process.HasExited){throw '[Component.Process] selected application exited before probe completion.'}
                        $text=Read-ComponentLog $log
                        if($text -match 'Fatal signal|FATAL EXCEPTION|;stage=Play.Failure'){throw '[Component.Process] native or managed failure.'}
                        if(!$case.SurfaceRequested -and $text -match 'event=stream_gone;') {
                            $window=[ComponentProbeWindow]::Find($process.Id)
                            if($window -eq [IntPtr]::Zero){throw '[Component.Surface] selected process window is unavailable.'}
                            [IO.File]::WriteAllText($control,('surface:'+([guid]::NewGuid().ToString('N'))))
                            $case.SurfaceRequested=$true;$case.WindowHandle=$window.ToInt64()
                        }
                        if($text -match 'event=done;cycles=100;surface=1'){$done=$true;break}
                        Start-Sleep -Milliseconds 100
                    } while($timer.Elapsed.TotalSeconds -lt $TimeoutSeconds)
                    if(!$done -or !$case.SurfaceRequested){throw '[Component.Timeout] complete real component/surface journey was not observed.'}
                    [IO.File]::WriteAllText($control,('quit:'+([guid]::NewGuid().ToString('N'))))
                    if(!$process.WaitForExit(15000)){throw '[Component.Shutdown] graceful shutdown timed out.'}
                    $process.Refresh();$case.ExitCode=$process.ExitCode
                    if($process.ExitCode -ne 0){throw '[Component.Shutdown] selected application exited unsuccessfully.'}
                } finally {
                    if(!$process.HasExited){$case.ForcedTermination=$true;$process.Kill();$process.WaitForExit()}
                    $process.Dispose()
                }
            }
            $text=Read-ComponentLog $log
            $exportPath=Join-Path $runtime 'Lifecycle/entry-lifecycle.json'
            if(!(Test-Path -LiteralPath $exportPath -PathType Leaf)){throw '[Component.Evidence.Loss] native critical export is unavailable.'}
            $export=Read-JetJson $exportPath
            Assert-ComponentShutdown $text $export
            Assert-ComponentBinding $binding (Get-JetSourceIdentity $root) (Join-Path $root 'Docs/Validation/resource-budgets.md')
            foreach($copy in $copies) {
                if((Get-FileHash -LiteralPath $copy.Source).Hash -cne $copy.Hash -or (Get-FileHash -LiteralPath $copy.Path).Hash -cne $copy.Hash){throw '[Component.Stage] runtime inputs changed during execution.'}
            }
            $case.Observed=Assert-ComponentProduction $text $selected Windows $binding.ProfileHash $export
            $case.Status=$case.Observed.Status
            $case.SurfaceMechanism='Selected process host control: actual RenderTargetChange unload/load and requalified generations'
        } catch {$case.Error=$_.Exception.Message;$case.Status=Get-ComponentFailureStatus $case.Error}
        finally {
            $case.Files=Get-ComponentFileRecords $caseDirectory
            Write-ComponentJson (Join-Path $caseDirectory 'case.json') $case
            $report.Cases+=,$case
        }
    }
    $report.SourceAfter=Get-JetSourceIdentity $root
    $report.SourceFrozen=($report.Source.Revision -ceq $report.SourceAfter.Revision -and $report.Source.DirtyFingerprint -ceq $report.SourceAfter.DirtyFingerprint)
    $report.Status=if(!$report.SourceFrozen -or @($report.Cases|Where-Object Status -eq 'Failed').Count){'Failed'}elseif(@($report.Cases|Where-Object Status -eq 'Inconclusive').Count){'Inconclusive'}else{'Passed'}
} catch {$failure=$_;$report.Error=$_.Exception.Message}
finally {Write-ComponentJson (Join-Path $OutputDirectory 'report.json') $report}
Write-Host "Windows component production: $($report.Status); $OutputDirectory"
if($failure){throw $failure}
if($report.Status -ne 'Passed'){throw "[Component.Production.$($report.Status)] inspect the preserved report and original logs."}
