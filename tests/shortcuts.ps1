# This test needs a fresh profile. Never overwrite existing shortcuts.
param([switch]$Preview)
$ErrorActionPreference='Stop'
. "$PSScriptRoot/probe.ps1"
$exe=Join-Path (Split-Path $PSScriptRoot) 'Inkboard.exe'
$prefs=Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'Inkboard\shortcuts-v1.dat'
if(Test-Path -LiteralPath $prefs){throw "Existing preferences found. Use a fresh Windows profile."}
if(![InkboardProbe]::ShortcutAvailable() -or ![InkboardProbe]::ShortcutAvailable(0,0x78)){
    throw 'Quit Inkboard and free Ctrl+Shift+F8 and F9 before testing.'
}
function Invoke-EditorButton($id) {
    $child=[InkboardProbe]::GetDlgItem($editor,$id)
    if(!$child){throw "Missing control $id"}
    Send-ProbeEvent $child 0xf5
    Start-Sleep -Milliseconds 180
}
function Stop-ProbeApp {
    $board=Get-ProbeWindow InkboardCanvas $false
    Send-ProbeEvent $board 0x10
    if(!$proc.WaitForExit(3000) -or $proc.ExitCode){throw 'Test app did not exit successfully'}
}
try {
    $proc=Start-Process $exe -ArgumentList '--shortcuts' -WindowStyle Hidden -PassThru
    $editor=Get-ProbeWindow InkboardShortcuts
    Start-Sleep -Milliseconds 350
    if($Preview){
        Add-Type -AssemblyName System.Drawing
        $r=[int[]]::new(4)
        [void][InkboardProbe]::GetClientRect($editor,$r)
        $bmp=[Drawing.Bitmap]::new($r[2],$r[3])
        $g=[Drawing.Graphics]::FromImage($bmp)
        $dc=$g.GetHdc()
        $printed=[InkboardProbe]::PrintWindow($editor,$dc,1)
        $g.ReleaseHdc($dc)
        if($printed){$bmp.Save("$PWD\..\inkboard-qa\editor.png",[Drawing.Imaging.ImageFormat]::Png)}
        $g.Dispose(); $bmp.Dispose()
    }
    Invoke-EditorButton 30
    Send-ProbeEvent $editor 0x100 0x78
    Invoke-EditorButton 2
    if((Test-Path $prefs) -or [InkboardProbe]::ShortcutAvailable()){throw 'Cancel changed the active shortcuts'}
    $board=Get-ProbeWindow InkboardCanvas $false
    Send-ProbeEvent $board 0x8003
    $editor=Get-ProbeWindow InkboardShortcuts
    Start-Sleep -Milliseconds 250
    if([InkboardProbe]::HoldF10()){
        try {
            Invoke-EditorButton 30
            Send-ProbeEvent $editor 0x100 0x79
            Invoke-EditorButton 1
            if((Test-Path $prefs) -or [InkboardProbe]::ShortcutAvailable()){
                throw 'Unavailable shortcut displaced the registered global shortcut'
            }
        } finally {[InkboardProbe]::FreeF10()}
    }
    Invoke-EditorButton 30
    Send-ProbeEvent $editor 0x100 0x78
    Invoke-EditorButton 31
    Send-ProbeEvent $editor 0x100 0x50
    Send-ProbeEvent $editor 0x100 0x4b
    Invoke-EditorButton 1
    Start-Sleep -Milliseconds 250
    if(![InkboardProbe]::ShortcutAvailable() -or [InkboardProbe]::ShortcutAvailable(0,0x78)){
        throw 'F9 did not replace the default global shortcut'
    }
    if([BitConverter]::ToInt32([IO.File]::ReadAllBytes($prefs),21*4) -ne 0x4b){throw 'Save binding missing'}
    Stop-ProbeApp
    $proc=Start-Process $exe -ArgumentList '--tray' -WindowStyle Hidden -PassThru
    $board=Get-ProbeWindow InkboardCanvas $false
    Start-Sleep -Milliseconds 200
    if([InkboardProbe]::ShortcutAvailable(0,0x78)){throw 'Global shortcut did not persist'}
    Send-ProbeEvent $board 0x312 1
    $board=Get-ProbeWindow InkboardCanvas
    Send-ProbeEvent $board 0x100 0x4b
    $dialog=Get-ProbeWindow '#32770'
    Send-ProbeEvent $dialog 0x10
    Start-Sleep -Milliseconds 400
    Send-ProbeEvent $board 0x10
    $board=Get-ProbeWindow InkboardCanvas $false
    Send-ProbeEvent $board 0x8003
    $editor=Get-ProbeWindow InkboardShortcuts
    Invoke-EditorButton 40
    Invoke-EditorButton 1
    Start-Sleep -Milliseconds 250
    if((Test-Path $prefs) -or [InkboardProbe]::ShortcutAvailable() -or ![InkboardProbe]::ShortcutAvailable(0,0x78)){
        throw 'Reset did not restore original keys'
    }
    Stop-ProbeApp
    'Passed cancel, conflicting binding, global remap, restart, remapped Save dialog and reset'
} finally {
    if($proc -and !$proc.HasExited){$proc.Kill()}
}
