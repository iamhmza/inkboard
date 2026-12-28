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
    public static bool HoldF10() {return RegisterHotKey(IntPtr.Zero,92,0,0x79);}
    public static void FreeF10(){UnregisterHotKey(IntPtr.Zero,92);}
    public static bool ShortcutAvailable(uint mods=6,uint key=0x77) {
        if(!RegisterHotKey(IntPtr.Zero,91,mods,key)) return false;
        UnregisterHotKey(IntPtr.Zero,91);
        return true;
    }
    [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr parent,int id);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h,IntPtr hdc,uint flags);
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
    $proc.Refresh()
    throw "No window of class $name. Title $($proc.MainWindowTitle), responding $($proc.Responding), hidden $([InkboardProbe]::Find($proc.Id,$name,$false)). Caller $($MyInvocation.ScriptLineNumber)"
}
function Send-ProbeEvent($handle,$msg,$key=0,$data=0){
    if(![InkboardProbe]::PostMessage($handle,$msg,$key,$data)){throw "Message $msg failed from $($MyInvocation.ScriptLineNumber) $((Get-PSCallStack).ScriptLineNumber)"}
}
