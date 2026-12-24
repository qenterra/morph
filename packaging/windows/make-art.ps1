param([Parameter(Mandatory)][string]$Root,[Parameter(Mandatory)][string]$Output)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
New-Item $Output -ItemType Directory -Force | Out-Null
$scale = 2
$paper = [Drawing.ColorTranslator]::FromHtml('#EAE7DC')
$ink = [Drawing.SolidBrush]::new([Drawing.ColorTranslator]::FromHtml('#33352F'))
$muted = [Drawing.SolidBrush]::new([Drawing.ColorTranslator]::FromHtml('#545B50'))
$rule = [Drawing.Pen]::new([Drawing.ColorTranslator]::FromHtml('#AFB0A3'),1)
$art = [Drawing.Bitmap]::new(164*$scale,314*$scale,[Drawing.Imaging.PixelFormat]::Format24bppRgb)
$g = [Drawing.Graphics]::FromImage($art)
$g.Clear($paper)
$g.InterpolationMode = [Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
$g.PixelOffsetMode = [Drawing.Drawing2D.PixelOffsetMode]::HighQuality
$g.TextRenderingHint = [Drawing.Text.TextRenderingHint]::AntiAliasGridFit
$g.ScaleTransform($scale,$scale)
$small = [Drawing.Font]::new('Segoe UI',8,[Drawing.FontStyle]::Regular,[Drawing.GraphicsUnit]::Pixel)
$mono = [Drawing.Font]::new('Consolas',8,[Drawing.FontStyle]::Regular,[Drawing.GraphicsUnit]::Pixel)
$logo = [Drawing.Image]::FromFile("$Root/src/ui/assets/blender/badge.png")
$detail = [Drawing.Image]::FromFile("$Root/docs/assets/morph-detail.png")
# An original engraved product badge and a macro view of its actual Blender faceplate.
$g.DrawString('SPECTRAL MORPHING', $mono, $muted, 12, 12)
$g.DrawImage($logo,[Drawing.Rectangle]::new(9,28,144,51))
$g.DrawLine($rule,12,93,152,93)
$g.DrawImage($detail,[Drawing.Rectangle]::new(0,103,164,162),[Drawing.Rectangle]::new(110,0,648,640),[Drawing.GraphicsUnit]::Pixel)
$g.DrawString('QenTerra', $small, $ink, 12, 278)
$g.DrawString('VST3  /  1.0.0', $mono, $muted, 12, 294)
$art.Save("$Output/morph-plate.bmp",[Drawing.Imaging.ImageFormat]::Bmp)
$g.Dispose(); $art.Dispose(); $logo.Dispose(); $detail.Dispose()
$small.Dispose(); $mono.Dispose(); $rule.Dispose(); $muted.Dispose(); $ink.Dispose()
# Write a multiresolution ICO using the exact project brand mark. PNG entries preserve alpha.
$logo = [Drawing.Image]::FromFile("$Root/website/assets/qenterra-touch-icon.png")
$sizes = @(16,24,32,48,64,128,180)
$blocks = @()
foreach ($size in $sizes) {
    $bmp = [Drawing.Bitmap]::new($size,$size)
    $d = [Drawing.Graphics]::FromImage($bmp)
    $d.InterpolationMode = [Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $d.DrawImage($logo,0,0,$size,$size)
    # Standard 32-bit DIB entries work for Windows icon resources at every size.
    $ms = [IO.MemoryStream]::new(); $w = [IO.BinaryWriter]::new($ms)
    $w.Write([uint32]40); $w.Write([int32]$size); $w.Write([int32]($size*2))
    $w.Write([uint16]1); $w.Write([uint16]32); $w.Write([uint32]0)
    $w.Write([uint32]($size*$size*4)); 1..4 | ForEach-Object { $w.Write([uint32]0) }
    for ($y=$size-1; $y -ge 0; $y--) {
        for ($x=0; $x -lt $size; $x++) {
            $c=$bmp.GetPixel($x,$y); $w.Write([byte]$c.B); $w.Write([byte]$c.G)
            $w.Write([byte]$c.R); $w.Write([byte]$c.A)
        }
    }
    $w.Write([byte[]]::new([int]([Math]::Ceiling($size/32)*4*$size)))
    $w.Flush(); $blocks += ,$ms.ToArray(); $w.Dispose()
    $ms.Dispose(); $d.Dispose(); $bmp.Dispose()
}
$writer = [IO.BinaryWriter]::new([IO.File]::Create("$Output/qenterra.ico"))
try {
    $writer.Write([uint16]0); $writer.Write([uint16]1); $writer.Write([uint16]$sizes.Count)
    $offset = 6 + 16 * $sizes.Count
    for ($i=0; $i -lt $sizes.Count; $i++) {
        $writer.Write([byte]$sizes[$i]); $writer.Write([byte]$sizes[$i])
        $writer.Write([byte]0); $writer.Write([byte]0)
        $writer.Write([uint16]1); $writer.Write([uint16]32)
        $writer.Write([uint32]$blocks[$i].Length); $writer.Write([uint32]$offset)
        $offset += $blocks[$i].Length
    }
    foreach ($b in $blocks) { $writer.Write([byte[]]$b) }
} finally { $writer.Dispose(); $logo.Dispose() }
