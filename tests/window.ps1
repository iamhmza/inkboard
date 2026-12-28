# Smoke test a private instance. It opens the real Save As dialog and cancels it.
$ErrorActionPreference='Stop'
Add-Type -TypeDefinition @"
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class InkboardProbe {
    delegate bool WindowProc(IntPtr handle,IntPtr data);
    [DllImport("user32.dll")] static extern bool EnumWindows(WindowProc callback, IntPtr data);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr window, out int pid);
    [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr window);
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr window, StringBuilder buf,int max);
    [DllImport("user32.dll")] public static extern uint GetDpiForWindow(IntPtr window);
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr window, [Out] int[] rect);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr window, int msg, int key, int data);
    public static IntPtr Find(int pid,string name,bool visible) {
        IntPtr found=IntPtr.Zero;
        EnumWindows((hwnd,_)=>{
            int owner; GetWindowThreadProcessId(hwnd,out owner);
            if(owner==pid && IsWindowVisible(hwnd)==visible) {
                var cls=new StringBuilder(100); GetClassName(hwnd,cls,100);
                if(cls.ToString()==name) {found=hwnd;return false;}
            }
            return true;
        },IntPtr.Zero);
        return found;
    }
}
"@
function Get-ProbeWindow($name,$visible=$true) {
    for($i=0;$i -lt 80;$i++){
        $handle=[InkboardProbe]::Find($proc.Id,$name,$visible)
        if($handle -ne [IntPtr]::Zero){return $handle}
        if($proc.HasExited){throw "Exited with code $($proc.ExitCode)"}
        Start-Sleep -Milliseconds 60
    }
    throw "No window of class $name"
}
function Send-ProbeEvent($handle,$msg,$key=0,$data=0){
    if(![InkboardProbe]::PostMessage($handle,$msg,$key,$data)){throw 'Message failed'}
}
$exe=Join-Path (Split-Path $PSScriptRoot) 'Inkboard.exe'
foreach($mode in 'direct','--tray'){
    $proc=Start-Process -FilePath $exe -ArgumentList $mode -WindowStyle Hidden -PassThru
    try {
        if($mode -eq '--tray'){
            $hidden=Get-ProbeWindow InkboardCanvas $false
            Send-ProbeEvent $hidden 0x312 1
        }
        $board=Get-ProbeWindow InkboardCanvas
        $rect=[int[]]::new(4)
        if(![InkboardProbe]::GetClientRect($board,$rect)){throw 'No bounds'}
        $width=$rect[2]
        $scale=[Math]::Min([InkboardProbe]::GetDpiForWindow($board)/96.0,$width/922.0)
        $x=[int]($width/2+363*$scale)
        $y=[int](48*$scale)
        $pt=$x+65536*$y
        Send-ProbeEvent $board 0x201 1 $pt
        Send-ProbeEvent $board 0x202 0 $pt
        $dialog=Get-ProbeWindow '#32770'
        Send-ProbeEvent $dialog 0x10
        Start-Sleep -Milliseconds 400
        Send-ProbeEvent $board 0x10
        if($mode -eq '--tray'){
            $hidden=Get-ProbeWindow InkboardCanvas $false
            Send-ProbeEvent $hidden 0x10
        }
        if(!$proc.WaitForExit(4000)){throw 'Window did not exit'}
        if($proc.ExitCode){throw "Failure $($proc.ExitCode)"}
        "$mode passed, $width x $($rect[3]), Save dialog canceled, clean exit"
    } finally {if(!$proc.HasExited){$proc.Kill()}}
}
