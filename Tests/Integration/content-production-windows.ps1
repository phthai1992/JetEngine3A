[CmdletBinding()]
param([string]$OutputDirectory)
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
$directory=if($OutputDirectory){[IO.Path]::GetFullPath($OutputDirectory)}else{Join-Path $root ('Saved/Validation/content-production-windows-'+[guid]::NewGuid().ToString('N'))};New-Item -ItemType Directory -Force $directory|Out-Null
Add-Type @'
using System;using System.Text;using System.Runtime.InteropServices;
public static class ContentWindow {
 delegate bool Visit(IntPtr w,IntPtr p);
 [DllImport("user32.dll")]static extern bool EnumWindows(Visit f,IntPtr p);
 [DllImport("user32.dll")]static extern uint GetWindowThreadProcessId(IntPtr w,out uint p);
 [DllImport("user32.dll")]static extern int GetClassName(IntPtr w,StringBuilder s,int n);
 [DllImport("user32.dll")]public static extern bool ShowWindow(IntPtr w,int n);
 [DllImport("user32.dll")]public static extern bool SetForegroundWindow(IntPtr w);
 [DllImport("user32.dll")]public static extern bool PostMessage(IntPtr w,uint m,IntPtr a,IntPtr b);
 [StructLayout(LayoutKind.Sequential)]public struct Rect {public int left,top,right,bottom;}
 [StructLayout(LayoutKind.Sequential)]public struct Point {public int x,y;}
 [DllImport("user32.dll")]public static extern bool GetClientRect(IntPtr w,out Rect r);
 [DllImport("user32.dll")]public static extern bool ClientToScreen(IntPtr w,ref Point p);
 public static IntPtr Find(int pid){IntPtr found=IntPtr.Zero;EnumWindows((w,p)=>{uint owner;GetWindowThreadProcessId(w,out owner);var name=new StringBuilder(128);GetClassName(w,name,128);if(owner==pid&&name.ToString()=="The Forge"){found=w;return false;}return true;},IntPtr.Zero);return found;}
}
'@
Add-Type -AssemblyName System.Drawing
function Log([string]$Path){if(!(Test-Path $Path)){return ''};$stream=[IO.File]::Open($Path,'Open','Read','ReadWrite');$reader=[IO.StreamReader]::new($stream);try{$reader.ReadToEnd()}finally{$reader.Dispose()}}
$oldTrace=$env:JETENGINE_INPUT_TRACE;$cases=@()
. (Join-Path $PSScriptRoot 'ContentBudgetEvidence.ps1')
$profile=(Get-FileHash (Join-Path $root 'specs/010-architecture-remediation/p1-resource-budgets.md')).Hash
try{
 $env:JETENGINE_INPUT_TRACE='1'
 foreach($project in @('Sandbox','ContentValidation')){
    $executable=Join-Path $root "Binaries/Win64/Debug/JetEngine$project.exe";$stdout=Join-Path $directory ($project+'.log');$stderr=Join-Path $directory ($project+'-stderr.log');$process=$null;$window=[IntPtr]::Zero
    try{
        $process=Start-Process -FilePath $executable -WorkingDirectory (Split-Path $executable) -WindowStyle Hidden -PassThru -RedirectStandardOutput $stdout -RedirectStandardError $stderr
        $timer=[Diagnostics.Stopwatch]::StartNew();$witness=$null
        do{
            if($process.HasExited){throw "[Content.Native] $project exited before content residency."}
            $window=[ContentWindow]::Find($process.Id)
            if($window -ne [IntPtr]::Zero){[void][ContentWindow]::ShowWindow($window,5);[void][ContentWindow]::SetForegroundWindow($window)}
            $text=Log $stdout;$samples=[regex]::Matches($text,'items=(\d+);rendered=(\d+);loading=0;batches=(\d+);stage=Render.Content')
            $witness=@($samples|Where-Object {[uint64]$_.Groups[1].Value -gt 128 -and $_.Groups[1].Value -eq $_.Groups[2].Value -and [uint64]$_.Groups[3].Value -ge 2}|Select-Object -Last 1)
            if($witness.Count){break};Start-Sleep -Milliseconds 100
        }while($timer.Elapsed.TotalSeconds -lt 20)
        if(!$witness.Count){throw "[Content.Native] $project did not submit its complete 129+ population."}
        $capture=Join-Path $directory ($project+'.png');$rect=New-Object ContentWindow+Rect;$point=New-Object ContentWindow+Point
        if(![ContentWindow]::GetClientRect($window,[ref]$rect) -or ![ContentWindow]::ClientToScreen($window,[ref]$point)){throw '[Content.Capture] client bounds unavailable.'}
        $bitmap=[Drawing.Bitmap]::new($rect.right,$rect.bottom);$copy=[Drawing.Graphics]::FromImage($bitmap)
        try{$copy.CopyFromScreen($point.x,$point.y,0,0,$bitmap.Size);$bitmap.Save($capture,[Drawing.Imaging.ImageFormat]::Png)}finally{$copy.Dispose();$bitmap.Dispose()}
        [void][ContentWindow]::PostMessage($window,0x10,[IntPtr]::Zero,[IntPtr]::Zero)
        if(!$process.WaitForExit(5000)||$process.ExitCode -ne 0){throw '[Content.Shutdown] App failed to close normally.'}
        $budget=Get-ContentBudgetEvidence (Log $stdout) Windows $profile
        $cases+=@{Project=$project;Status='Passed';ArtifactHash=(Get-FileHash $executable).Hash;Witness=$witness[0].Value;Budget=$budget;Log=$stdout;Capture=$capture;CaptureHash=(Get-FileHash $capture).Hash;VisualStatus='Pending inspection'}
    }finally{if($process -and !$process.HasExited){$process.Kill();$process.WaitForExit()}}
 }
}finally{$env:JETENGINE_INPUT_TRACE=$oldTrace}
. (Join-Path $root 'Tests/Validation/ValidationEvidence.ps1')
@{Status='Passed';Configuration='Debug';Source=Get-JetSourceIdentity $root;Cases=$cases}|ConvertTo-Json -Depth 7|Set-Content -Encoding UTF8 (Join-Path $directory 'report.json')
Write-Host "Both real projects submitted complete 129+ populations: $directory"
