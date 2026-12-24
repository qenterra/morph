param([Parameter(Mandatory)][string]$Installer,[Parameter(Mandatory)][string]$Output)
$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -ne 'true' -or $env:RUNNER_ENVIRONMENT -ne 'github-hosted') { throw 'Requires disposable hosted Windows CI' }
Add-Type -AssemblyName System.Drawing
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class SetupWindow {
    [StructLayout(LayoutKind.Sequential)] public struct Rect { public int Left,Top,Right,Bottom; }
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr hwnd,out Rect r);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr hwnd,IntPtr hdc,uint flags);
    [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr hwnd,int id);
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr SendMessageTimeout(IntPtr hwnd,uint msg,UIntPtr w,StringBuilder b,uint flags,uint ms,out UIntPtr result);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr hwnd,uint msg,IntPtr w,IntPtr l);
}
'@
function Save-Wizard([IntPtr]$h,[string]$name) {
    $r = New-Object SetupWindow+Rect
    if (![SetupWindow]::GetWindowRect($h,[ref]$r)) { throw 'No installer window rectangle' }
    $bmp = [Drawing.Bitmap]::new(($r.Right-$r.Left),($r.Bottom-$r.Top))
    if ($bmp.Width -lt 300 -or $bmp.Height -lt 200) { throw 'Unexpected wizard dimensions' }
    $gfx = [Drawing.Graphics]::FromImage($bmp); $dc=$gfx.GetHdc()
    try { if (![SetupWindow]::PrintWindow($h,$dc,2)) { throw 'Windows could not draw the setup window' } }
    finally { $gfx.ReleaseHdc($dc); $gfx.Dispose() }
    $colors = [Collections.Generic.HashSet[int]]::new()
    for ($y=0; $y -lt $bmp.Height; $y+=4) { for ($x=0; $x -lt $bmp.Width; $x+=4) { [void]$colors.Add($bmp.GetPixel($x,$y).ToArgb()) } }
    if ($colors.Count -lt 70) { $bmp.Dispose(); throw 'Window capture lacked sufficient content' }
    $bmp.Save((Join-Path $Output $name),[Drawing.Imaging.ImageFormat]::Png); $bmp.Dispose()
}
$p = Start-Process -FilePath $Installer -PassThru
$until = [DateTime]::UtcNow.AddSeconds(45)
do { Start-Sleep -Milliseconds 250; $p.Refresh(); $h = $p.MainWindowHandle } while ($h -eq 0 -and !$p.HasExited -and [DateTime]::UtcNow -lt $until)
if (!$h) { throw 'Interactive installer window did not appear' }
Start-Sleep -Milliseconds 1000
Save-Wizard $h 'morph-windows-installer-welcome.png'
$button = [SetupWindow]::GetDlgItem($h,1)
if (!$button -or ![SetupWindow]::PostMessage($button,0xF5,[IntPtr]::Zero,[IntPtr]::Zero)) { throw 'Cannot press Install on the test wizard' }
$until = [DateTime]::UtcNow.AddSeconds(45)
do {
    Start-Sleep -Milliseconds 250
    $button=[SetupWindow]::GetDlgItem($h,1); $text=[Text.StringBuilder]::new(100)
    $result=[UIntPtr]::Zero
    [void][SetupWindow]::SendMessageTimeout($button,0x000D,[UIntPtr]100,$text,2,500,[ref]$result)
} while ($text.ToString().Replace('&','') -ne 'Finish' -and [DateTime]::UtcNow -lt $until)
if ($text.ToString().Replace('&','') -ne 'Finish') { throw "Installer did not reach Finish: $text" }
Save-Wizard $h 'morph-windows-installer-complete.png'
[void][SetupWindow]::PostMessage($button,0xF5,[IntPtr]::Zero,[IntPtr]::Zero)
if (!$p.WaitForExit(20000) -or $p.ExitCode -ne 0) { throw 'Interactive installation did not complete successfully' }
