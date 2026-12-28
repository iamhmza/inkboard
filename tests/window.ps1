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
    [DllImport("user32.dll")] static extern bool RegisterHotKey(IntPtr hwnd, int id, uint mods, uint key);
    [DllImport("user32.dll")] static extern bool UnregisterHotKey(IntPtr hwnd, int id);
    public static bool ShortcutAvailable() {
        if(!RegisterHotKey(IntPtr.Zero,91,6,0x77)) return false;
        UnregisterHotKey(IntPtr.Zero,91);
        return true;
    }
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
if(!( [InkboardProbe]::ShortcutAvailable() )) {throw 'Quit any existing Inkboard instance and free Ctrl+Shift+F8 first.'}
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
        if([InkboardProbe]::ShortcutAvailable()){throw 'Global shortcut not registered'}
        $scale=[Math]::Min([InkboardProbe]::GetDpiForWindow($board)/96.0,$width/960.0)
        $x=[int]($width/2+344*$scale)
        $y=[int](48*$scale)
        $pt=$x+65536*$y
        Send-ProbeEvent $board 0x201 1 $pt
        Send-ProbeEvent $board 0x202 0 $pt
        $dialog=Get-ProbeWindow '#32770'
        Send-ProbeEvent $dialog 0x10
        Start-Sleep -Milliseconds 400
        # Commit a dot. It must survive two minimize cycles and a second launch.
        $dot=[int]($width/2)+65536*[int]($rect[3]/2)
        Send-ProbeEvent $board 0x201 1 $dot
        Send-ProbeEvent $board 0x202 0 $dot
        $minimize=[int]($width/2+405*$scale)+65536*$y
        Send-ProbeEvent $board 0x201 1 $minimize
        Send-ProbeEvent $board 0x202 0 $minimize
        $hidden=Get-ProbeWindow InkboardCanvas $false
        Send-ProbeEvent $hidden 0x312 1
        $board=Get-ProbeWindow InkboardCanvas
        Send-ProbeEvent $board 0x312 1
        $hidden=Get-ProbeWindow InkboardCanvas $false
        Send-ProbeEvent $hidden 0x10
        $prompt=Get-ProbeWindow '#32770'
        Send-ProbeEvent $prompt 0x111 7
        Start-Sleep -Milliseconds 200
        $duplicate=Start-Process -FilePath $exe -WindowStyle Hidden -PassThru
        if(!$duplicate.WaitForExit(4000)){ $duplicate.Kill(); throw 'Second launch did not forward to first instance' }
        if($duplicate.ExitCode){throw 'Could not open the existing drawing'}
        $board=Get-ProbeWindow InkboardCanvas
        Send-ProbeEvent $board 0x10
        $prompt=Get-ProbeWindow '#32770'
        Send-ProbeEvent $prompt 0x111 6
        $hidden=Get-ProbeWindow InkboardCanvas $false
        Send-ProbeEvent $hidden 0x312 1
        $board=Get-ProbeWindow InkboardCanvas
        Send-ProbeEvent $board 0x10
        $hidden=Get-ProbeWindow InkboardCanvas $false
        Send-ProbeEvent $hidden 0x10
        if(!$proc.WaitForExit(4000)){throw 'Window did not exit'}
        if($proc.ExitCode){throw "Failure $($proc.ExitCode)"}
        if(![InkboardProbe]::ShortcutAvailable()){throw 'Shortcut was not released'}
        "$mode passed at $width x $($rect[3]): hotkey, minimize, resume, quit prompt, single instance, recapture and exit"
    } finally {if(!$proc.HasExited){$proc.Kill()}}
}
