[CmdletBinding()]
param([ValidateSet('Debug','Automation')][string]$Configuration='Debug')
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
$directory=Join-Path $root ('Saved/Validation/input-production-windows-'+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force $directory|Out-Null
$executable=Join-Path $root "Binaries/Win64/$Configuration/JetEngineSandbox.exe"
function Read-LiveLog([string]$Path){
    if(!(Test-Path -LiteralPath $Path)){return ''}
    $stream=[IO.File]::Open($Path,[IO.FileMode]::Open,[IO.FileAccess]::Read,[IO.FileShare]::ReadWrite)
    $reader=[IO.StreamReader]::new($stream)
    try{return $reader.ReadToEnd()}finally{$reader.Dispose()}
}
Add-Type -TypeDefinition @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class InputProductionWindow {
    private delegate bool EnumCallback(IntPtr window,IntPtr data);
    [DllImport("user32.dll")] private static extern bool EnumWindows(EnumCallback callback,IntPtr data);
    [DllImport("user32.dll")] private static extern uint GetWindowThreadProcessId(IntPtr window,out uint process);
    [DllImport("user32.dll")] private static extern bool IsWindowVisible(IntPtr window);
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] private static extern int GetClassName(IntPtr window,StringBuilder name,int maximum);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr window);
    [DllImport("kernel32.dll")] private static extern uint GetCurrentThreadId();
    [DllImport("user32.dll")] private static extern bool AttachThreadInput(uint first,uint second,bool attach);
    [DllImport("user32.dll")] private static extern IntPtr SetFocus(IntPtr window);
    public static void FocusTestWindow(IntPtr window) {
        uint ignored;uint current=GetCurrentThreadId();
        uint target=GetWindowThreadProcessId(window,out ignored);
        uint foreground=GetWindowThreadProcessId(GetForegroundWindow(),out ignored);
        bool joinedTarget=false,joinedForeground=false;
        try {
            if(foreground!=0 && foreground!=current)joinedForeground=AttachThreadInput(current,foreground,true);
            if(target!=current && target!=foreground)joinedTarget=AttachThreadInput(current,target,true);
            ShowWindow(window,5);SetForegroundWindow(window);SetFocus(window);
        }finally {
            if(joinedTarget)AttachThreadInput(current,target,false);
            if(joinedForeground)AttachThreadInput(current,foreground,false);
        }
    }
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr window,int command);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr window,uint message,IntPtr wparam,IntPtr lparam);
    [DllImport("user32.dll")] public static extern void keybd_event(byte key,byte scan,uint flags,UIntPtr extra);
    [StructLayout(LayoutKind.Sequential)] private struct KeyboardInput {public ushort key,scan;public uint flags,time;public UIntPtr extra;}
    [StructLayout(LayoutKind.Explicit,Size=32)] private struct InputUnion {[FieldOffset(0)] public KeyboardInput keyboard;}
    [StructLayout(LayoutKind.Sequential)] private struct Input {public uint type;public InputUnion data;}
    [DllImport("user32.dll",SetLastError=true)] private static extern uint SendInput(uint count,Input[] input,int size);
    // Space is unchanged by the desktop text utility; injected W is rewritten
    // into Unicode before OS raw delivery. Game effect is proven with mouse.
    public static void ScanKey(bool up) {
        var input=new Input();input.type=1;input.data.keyboard.scan=0x39;input.data.keyboard.flags=8u|(up?2u:0u);
        if(SendInput(1,new[]{input},Marshal.SizeOf(typeof(Input)))!=1)throw new InvalidOperationException("Scoped scan-key injection rejected.");
    }
    public static IntPtr Find(int process) {
        IntPtr result=IntPtr.Zero;
        EnumWindows((window,data)=>{uint owner;GetWindowThreadProcessId(window,out owner);
            var name=new StringBuilder(256);GetClassName(window,name,256);
            if(owner==(uint)process && name.ToString()=="The Forge") {result=window;return false;}return true;
        },IntPtr.Zero);return result;
    }
}
'@
Add-Type -AssemblyName System.Windows.Forms
$cases=@()
foreach($drop in @($false,$true)){
    $label=if($drop){'negative'}else{'positive'}
    $stdout=Join-Path $directory ($label+'.log');$stderr=Join-Path $directory ($label+'-stderr.log')
    $oldTrace=$env:JETENGINE_INPUT_TRACE;$oldDrop=$env:JETENGINE_INPUT_DROP
    $env:JETENGINE_INPUT_TRACE='1';$env:JETENGINE_INPUT_DROP=if($drop){'1'}else{'0'}
    $process=$null;$window=[IntPtr]::Zero;$other=$null
    try{
        $process=Start-Process -FilePath $executable -WorkingDirectory (Split-Path $executable) -WindowStyle Hidden -PassThru -RedirectStandardOutput $stdout -RedirectStandardError $stderr
        $timer=[Diagnostics.Stopwatch]::StartNew()
        do{
            if($process.HasExited){throw 'Production app exited before input readiness.'}
            $window=[InputProductionWindow]::Find($process.Id)
            $text=Read-LiveLog $stdout
            if($window -ne [IntPtr]::Zero -and $text -match 'JetEngineInputReady'){break}
            Start-Sleep -Milliseconds 100
        }while($timer.Elapsed.TotalSeconds -lt 15)
        if($text -notmatch 'JetEngineInputReady' -or $window -eq [IntPtr]::Zero){throw 'Actual host input source was not ready.'}
        [void][InputProductionWindow]::ShowWindow($window,5)
        [InputProductionWindow]::FocusTestWindow($window);Start-Sleep -Milliseconds 200
        if([InputProductionWindow]::GetForegroundWindow() -ne $window){throw 'Refusing input injection outside the test game window.'}
        [InputProductionWindow]::ScanKey($false)
        Start-Sleep -Milliseconds 120
        [InputProductionWindow]::ScanKey($true)
        [void][InputProductionWindow]::PostMessage($window,0x201,[IntPtr]1,[IntPtr](200+200*65536))
        [void][InputProductionWindow]::PostMessage($window,0x200,[IntPtr]1,[IntPtr](230+200*65536))
        [void][InputProductionWindow]::PostMessage($window,0x202,[IntPtr]0,[IntPtr](230+200*65536))
        if(!$drop){
            # Focus loss deliberately discards uncommitted native input. Wait
            # for this gesture's real consumer effect before the separate
            # interruption scenario; a fixed sleep can race a blocked frame.
            $effectTimer=[Diagnostics.Stopwatch]::StartNew()
            do{
                $committed=Read-LiveLog $stdout
                if($committed -match 'JetEngineInputConsumer sample=\d+;epoch=\d+;events=\d+;writes=[1-9][0-9]*;'){break}
                Start-Sleep -Milliseconds 50
            }while($effectTimer.Elapsed.TotalSeconds -lt 5)
            if($committed -notmatch 'JetEngineInputConsumer sample=\d+;epoch=\d+;events=\d+;writes=[1-9][0-9]*;'){throw 'Actual gesture was not consumed before the focus-loss scenario.'}
            [InputProductionWindow]::ScanKey($false);Start-Sleep -Milliseconds 50
            $other=New-Object System.Windows.Forms.Form;$other.Text='Scoped focus test';$other.Show()
            [InputProductionWindow]::FocusTestWindow($other.Handle);Start-Sleep -Milliseconds 100
            if([InputProductionWindow]::GetForegroundWindow() -ne $other.Handle){throw 'Scoped focus window did not become active.'}
            [InputProductionWindow]::ScanKey($true)
            [InputProductionWindow]::FocusTestWindow($window);Start-Sleep -Milliseconds 200
            $other.Close();$other.Dispose();$other=$null
        }
        Start-Sleep -Milliseconds 1300
        [void][InputProductionWindow]::PostMessage($window,0x10,[IntPtr]0,[IntPtr]0)
        if(!$process.WaitForExit(5000)){throw 'Production host did not shut down normally.'}
        $text=[IO.File]::ReadAllText($stdout)
        if($text -notmatch 'JetEngineInputSource .*kind=0;code=2;' -or $text -notmatch 'JetEngineInputSource .*kind=1;code=2;'){throw 'Actual source key Down/Up missing.'}
        if($text -notmatch 'JetEngineInputSource .*kind=0;code=11;' -or $text -notmatch 'JetEngineInputSource .*kind=1;code=11;'){throw 'Actual short mouse click source transitions missing.'}
        $frames=@([regex]::Matches($text,'JetEngineInputFrame phase=committed;sample=(\d+);epoch=(\d+);events=(\d+)'))
        $consumers=@([regex]::Matches($text,'JetEngineInputConsumer sample=(\d+);epoch=(\d+);events=(\d+);writes=(\d+)'))
        if(!$frames.Count -or !$consumers.Count){throw 'Missing committed/consumer production observations.'}
        if($drop){
            if(@($frames|Where-Object {[int]$_.Groups[3].Value -ne 0}).Count -or @($consumers|Where-Object {[uint64]$_.Groups[4].Value -ne 0}).Count){throw 'Disconnected source negative control affected gameplay.'}
        }else{
            if(!@($consumers|Where-Object {[uint64]$_.Groups[4].Value -gt 0}).Count){throw 'Actual committed input did not change the game consumer.'}
            $match=$false
            foreach($frame in $frames){foreach($consumer in $consumers){if($frame.Groups[1].Value -eq $consumer.Groups[1].Value -and $frame.Groups[2].Value -eq $consumer.Groups[2].Value -and [int]$frame.Groups[3].Value -gt 0){$match=$true}}}
            if(!$match){throw 'No sample/epoch correlation from commitment to actual consumer.'}
            $epochs=@($frames|ForEach-Object {$_.Groups[2].Value}|Select-Object -Unique)
            if($epochs.Count -lt 3){throw 'Actual focus loss/regain did not change input epochs.'}
            $lastWrites=$consumers[-1].Groups[4].Value
            if($consumers.Count -lt 2 -or $consumers[-2].Groups[4].Value -ne $lastWrites){throw 'Movement did not settle after release/focus reconciliation.'}
        }
        $cases+=@{Case=$label;Status='Passed';ArtifactHash=(Get-FileHash $executable).Hash;Log=$stdout}
    }finally{
        [InputProductionWindow]::ScanKey($true)
        if($other){$other.Close();$other.Dispose()}
        if($process -and !$process.HasExited){$process.Kill();$process.WaitForExit()}
        $env:JETENGINE_INPUT_TRACE=$oldTrace;$env:JETENGINE_INPUT_DROP=$oldDrop
    }
}
. (Join-Path $root 'Tests/Validation/ValidationEvidence.ps1')
@{Status='Passed';Configuration=$Configuration;Source=Get-JetSourceIdentity $root;ProfileHash=(Get-FileHash (Join-Path $root 'specs/010-architecture-remediation/p1-resource-budgets.md')).Hash;Cases=$cases}|ConvertTo-Json -Depth 7|Set-Content -Encoding UTF8 (Join-Path $directory 'report.json')
Write-Host "Actual Windows source/translation/commitment/consumer and disconnected control passed: $directory"
