$ErrorActionPreference='Stop'
$source = Split-Path $PSScriptRoot
$work = Join-Path (Split-Path $source) 'inkboard-qa'
New-Item -ItemType Directory -Force -Path $work | Out-Null
Copy-Item -Path "$source\*.blood","$source\*.h","$source\windows.cpp","$PSScriptRoot\fixture.cpp" -Destination $work
if (Test-Path "$source\inkboard.ico") { Copy-Item "$source\inkboard.ico" $work }
Push-Location $work
try {
    (Get-Content package.blood -Raw).Replace('windows.cpp','fixture.cpp') | Set-Content -Encoding utf8 package.blood
    blood --db "$work-cache" build -o verify.exe
    if($LASTEXITCODE) { throw 'Build failed' }
    $proc=Start-Process -FilePath "$work\verify.exe" -WindowStyle Hidden -PassThru
    if(!$proc.WaitForExit(10000)) { $proc.Kill(); throw 'Timed out' }
    if($proc.ExitCode) { throw "Fixture failed with code $($proc.ExitCode)" }
    Add-Type -AssemblyName System.Drawing
    $png=[Drawing.Bitmap]::FromFile("$work\export.png")
    $ui=[Drawing.Bitmap]::FromFile("$work\preview.png")
    function Assert-PixelColor($x,$y,$rgb) {
        $actual=$png.GetPixel($x,$y).ToArgb() -band 0xffffff
        if($actual -ne $rgb){throw ('Pixel {0},{1} expected {2:X6}, got {3:X6}' -f $x,$y,$rgb,$actual)}
    }
    try {
        if($png.Width -ne 1040 -or $png.Height -ne 420) {throw 'Wrong image size'}
        Assert-PixelColor 254 207 0xff495c
        Assert-PixelColor 350 130 0x40adff
        Assert-PixelColor 140 320 0x39d98a
        Assert-PixelColor 250 320 0xf3f5fa
        Assert-PixelColor 520 48 0xf3f5fa
        if($ui.GetPixel(520,48).ToArgb() -eq $png.GetPixel(520,48).ToArgb()){throw 'Missing toolbar'}
        $mark=$png.GetPixel(632,188)
        if($mark.R -lt 240 -or $mark.B -lt 120 -or $mark.B -gt 200) {throw 'Expected translucent yellow ink'}
        'Passed startup shortcut, drawing and PNG integration checks'
    } finally { $png.Dispose(); $ui.Dispose() }
} finally { Pop-Location }
