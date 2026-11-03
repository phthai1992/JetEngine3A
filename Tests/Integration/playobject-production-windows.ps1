[CmdletBinding()]
param([ValidateSet('Sandbox','ContentValidation')][string]$Project='Sandbox',
    [ValidateSet('Debug','Release')][string]$Configuration='Debug',
    [ValidateRange(1,30)][int]$SurfaceCycles=1,[string]$OutputDirectory,[switch]$RunSelfTests)
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
. (Join-Path $PSScriptRoot 'PlayObjectEvidence.ps1')
. (Join-Path $root 'Tests/Validation/ValidationEvidence.ps1')
if($RunSelfTests){Test-PlayEvidence;return}
$graph=& (Join-Path $root 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -Platform Windows -Project $Project -CompositionProfile PlayObjects
$receipt=Assert-JetBuildReceipt $root Windows $Configuration $graph
if(!$OutputDirectory){$OutputDirectory=Join-Path $root ('Saved/Validation/011-managed-consumers/windows-'+[guid]::NewGuid().ToString('N'))}
$OutputDirectory=[IO.Path]::GetFullPath($OutputDirectory)
if(Test-Path (Join-Path $OutputDirectory 'report.json')){throw '[Play.Output] immutable report already exists.'}
New-Item -ItemType Directory -Force $OutputDirectory|Out-Null
$receipt|ConvertTo-Json -Depth 12|Set-Content (Join-Path $OutputDirectory 'build-receipt.json')
Add-Type -AssemblyName System.Drawing
if(!('PlayWindow' -as [type])){Add-Type @'
using System;using System.Text;using System.Runtime.InteropServices;
public static class PlayWindow {
 delegate bool Visit(IntPtr w,IntPtr p);
 [DllImport("user32.dll")]static extern bool EnumWindows(Visit f,IntPtr p);
 [DllImport("user32.dll")]static extern uint GetWindowThreadProcessId(IntPtr w,out uint p);
 [DllImport("user32.dll")]static extern int GetClassName(IntPtr w,StringBuilder s,int n);
 [DllImport("user32.dll")]public static extern bool ShowWindow(IntPtr w,int n);
 [DllImport("user32.dll")]public static extern bool SetForegroundWindow(IntPtr w);
 [DllImport("user32.dll")]public static extern IntPtr GetForegroundWindow();
 [DllImport("kernel32.dll")]static extern uint GetCurrentThreadId();
 [DllImport("user32.dll")]static extern bool AttachThreadInput(uint a,uint b,bool attach);
 [DllImport("user32.dll")]static extern IntPtr SetFocus(IntPtr window);
 [DllImport("user32.dll")]public static extern bool PostMessage(IntPtr w,uint m,IntPtr a,IntPtr b);
 [DllImport("user32.dll")]public static extern bool MoveWindow(IntPtr w,int x,int y,int width,int height,bool repaint);
 [DllImport("user32.dll")]public static extern bool SetCursorPos(int x,int y);
 [DllImport("user32.dll")]public static extern void mouse_event(uint flags,uint x,uint y,uint data,UIntPtr extra);
 [StructLayout(LayoutKind.Sequential)]struct KeyboardInput {public ushort key,scan;public uint flags,time;public UIntPtr extra;}
 [StructLayout(LayoutKind.Explicit,Size=32)]struct InputUnion {[FieldOffset(0)]public KeyboardInput keyboard;}
 [StructLayout(LayoutKind.Sequential)]struct Input {public uint type;public InputUnion data;}
 [DllImport("user32.dll",SetLastError=true)]static extern uint SendInput(uint count,Input[] input,int size);
 public static void Space(bool up){var input=new Input();input.type=1;input.data.keyboard.scan=0x39;input.data.keyboard.flags=8u|(up?2u:0u);if(SendInput(1,new[]{input},Marshal.SizeOf(typeof(Input)))!=1)throw new InvalidOperationException("Scoped scan-key injection rejected.");}
 [StructLayout(LayoutKind.Sequential)]public struct Rect {public int left,top,right,bottom;}
 [StructLayout(LayoutKind.Sequential)]public struct Point {public int x,y;}
 [DllImport("user32.dll")]public static extern bool GetClientRect(IntPtr w,out Rect r);
 [DllImport("user32.dll")]public static extern bool ClientToScreen(IntPtr w,ref Point p);
 public static IntPtr Find(int pid){IntPtr found=IntPtr.Zero;EnumWindows((w,p)=>{uint owner;GetWindowThreadProcessId(w,out owner);var name=new StringBuilder(128);GetClassName(w,name,128);if(owner==pid&&name.ToString()=="The Forge"){found=w;return false;}return true;},IntPtr.Zero);return found;}
 public static void Focus(IntPtr window){uint ignored;uint current=GetCurrentThreadId();uint target=GetWindowThreadProcessId(window,out ignored);uint foreground=GetWindowThreadProcessId(GetForegroundWindow(),out ignored);bool a=false,b=false;try{if(foreground!=0&&foreground!=current)a=AttachThreadInput(current,foreground,true);if(target!=current&&target!=foreground)b=AttachThreadInput(current,target,true);ShowWindow(window,5);SetForegroundWindow(window);SetFocus(window);}finally{if(b)AttachThreadInput(current,target,false);if(a)AttachThreadInput(current,foreground,false);}}
}
'@}
function Read-PlayLog([string]$Path){if(!(Test-Path $Path)){return ''};$stream=[IO.File]::Open($Path,'Open','Read','ReadWrite');$reader=[IO.StreamReader]::new($stream);try{$reader.ReadToEnd()}finally{$reader.Dispose()}}
function Capture-PlayWindow([IntPtr]$Window,[string]$Path){
    $rect=New-Object PlayWindow+Rect;$point=New-Object PlayWindow+Point
    if(![PlayWindow]::GetClientRect($Window,[ref]$rect) -or ![PlayWindow]::ClientToScreen($Window,[ref]$point)){throw '[Play.Capture] client bounds unavailable.'}
    $bitmap=[Drawing.Bitmap]::new($rect.right,$rect.bottom);$graphics=[Drawing.Graphics]::FromImage($bitmap)
    try{$graphics.CopyFromScreen($point.x,$point.y,0,0,$bitmap.Size);$bitmap.Save($Path,[Drawing.Imaging.ImageFormat]::Png)}finally{$graphics.Dispose();$bitmap.Dispose()}
}
$names=@('JETENGINE_INPUT_TRACE','JETENGINE_INPUT_DROP','JETENGINE_LIFECYCLE_ACTION','JETENGINE_GPU_PROBE')
$previous=@{};foreach($name in $names){$previous[$name]=[Environment]::GetEnvironmentVariable($name,'Process')}
$cases=@();$failure=$null
try{
    $env:JETENGINE_INPUT_TRACE='1';$env:JETENGINE_GPU_PROBE='1'
    foreach($mode in @('positive','drop','world','reset')){
        $env:JETENGINE_INPUT_DROP=if($mode -eq 'drop'){'1'}else{'0'}
        $env:JETENGINE_LIFECYCLE_ACTION=if($mode -in @('world','reset')){$mode+':'+[guid]::NewGuid().ToString('N')}else{''}
        $stdout=Join-Path $OutputDirectory ($mode+'.log');$stderr=Join-Path $OutputDirectory ($mode+'-stderr.log');$process=$null
        try{
            $process=Start-Process -FilePath $receipt.ProductionArtifact.Path -WorkingDirectory (Split-Path $receipt.ProductionArtifact.Path) -WindowStyle Hidden -PassThru -RedirectStandardOutput $stdout -RedirectStandardError $stderr
            $timer=[Diagnostics.Stopwatch]::StartNew();$window=[IntPtr]::Zero
            do{
                if($process.HasExited){throw '[Play.Process] app exited before readiness.'}
                $window=[PlayWindow]::Find($process.Id)
                if($window -ne [IntPtr]::Zero){[void][PlayWindow]::ShowWindow($window,5);[void][PlayWindow]::SetForegroundWindow($window)}
                $text=Read-PlayLog $stdout
                if($window -ne [IntPtr]::Zero -and ($Configuration -eq 'Release' -or ($text -match 'state=Ready;.*;stage=Play.Visual' -and $text -match 'loading=0;batches=[2-9]'))){break}
                Start-Sleep -Milliseconds 100
            }while($timer.Elapsed.TotalSeconds -lt 25)
            if($window -eq [IntPtr]::Zero -or ($Configuration -eq 'Debug' -and $text -notmatch 'state=Ready;.*;stage=Play.Visual')){throw '[Play.Readiness] qualified resident scene unavailable.'}
            Start-Sleep -Milliseconds 500
            [PlayWindow]::Focus($window);Start-Sleep -Milliseconds 150
            if([PlayWindow]::GetForegroundWindow() -ne $window){throw '[Play.Input] refusing injection outside the selected game window.'}
            [PlayWindow]::Space($false)
            try{Start-Sleep -Milliseconds 160}finally{[PlayWindow]::Space($true)}
            [void][PlayWindow]::PostMessage($window,0x200,[IntPtr]0,[IntPtr](180+180*65536));Start-Sleep -Milliseconds 80
            [void][PlayWindow]::PostMessage($window,0x201,[IntPtr]1,[IntPtr](180+180*65536));Start-Sleep -Milliseconds 80
            try{foreach($step in 1..8){[void][PlayWindow]::PostMessage($window,0x200,[IntPtr]1,[IntPtr]((180+6*$step)+(180+2*$step)*65536));Start-Sleep -Milliseconds 60}}
            finally{[void][PlayWindow]::PostMessage($window,0x202,[IntPtr]0,[IntPtr](228+196*65536))}
            $cycles=if($mode -eq 'positive'){$SurfaceCycles}else{0}
            for($cycle=0;$cycle -lt $cycles;++$cycle){
                [void][PlayWindow]::MoveWindow($window,40,40,(680+32*($cycle%2)),(540+16*($cycle%2)),$true)
                Start-Sleep -Milliseconds 220
            }
            Start-Sleep -Milliseconds 900
            $capture=Join-Path $OutputDirectory ($mode+'.png');Capture-PlayWindow $window $capture
            [void][PlayWindow]::PostMessage($window,0x10,[IntPtr]::Zero,[IntPtr]::Zero)
            if(!$process.WaitForExit(10000) -or $process.ExitCode -ne 0){throw '[Play.Shutdown] app did not complete normal shutdown.'}
            $text=Read-PlayLog $stdout
            if($Configuration -eq 'Debug'){
                $worlds=if($mode -in @('world','reset')){2}else{1};$sessions=if($mode -eq 'reset'){2}else{1}
                $observed=Assert-PlayProduction $text $Project ($mode -eq 'drop') $true $worlds $sessions $cycles
                if($text -notmatch 'JetEngineGpuLifetimeProbe outcome=Success;' -or $text -notmatch 'JetEngineGpuUploadProbe outcome=Success;'){throw '[Play.Gpu] actual fence/upload completion probes missing.'}
            }else{$observed=@{Status='Passed';Observability='Release omits debug diagnostics; native Release suites certify behavior. This leg certifies launch, OS actions, capture and clean exit only.';InputControlStatus='Unavailable';ScopeCounters='Unavailable'}}
            $cases+=@{Mode=$mode;Status='Passed';Observed=$observed;SurfaceCommands=$cycles;Capture=$capture;CaptureHash=(Get-FileHash $capture).Hash;VisualStatus='Pending inspection';Log=$stdout}
        }finally{if($process -and !$process.HasExited){$process.Kill();$process.WaitForExit()}}
    }
}catch{$failure=$_.Exception.Message}
finally{foreach($name in $previous.Keys){[Environment]::SetEnvironmentVariable($name,$previous[$name],'Process')}}
@{Status=$(if($failure){'Failed'}else{'Passed'});Reason=$failure;Platform='Windows';Configuration=$Configuration;Project=$Project;CompositionProfile='PlayObjects';Source=(Get-JetSourceIdentity $root);Composition=$receipt.Composition;Artifact=$receipt.ProductionArtifact;Cases=$cases;VisualStatus='Pending inspection'}|ConvertTo-Json -Depth 14|Set-Content (Join-Path $OutputDirectory 'report.json')
if($failure){throw $failure};Write-Host "Managed Windows production passed: $OutputDirectory"
