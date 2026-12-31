param([Parameter(Mandatory)][string]$Icon, [Parameter(Mandatory)][string]$Output)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
# Same paper, rules and typography as the original wizard, with the current instrument artwork.
$plate = [Drawing.Bitmap]::new(328, 628, [Drawing.Imaging.PixelFormat]::Format24bppRgb)
$g = [Drawing.Graphics]::FromImage($plate)
$art = [Drawing.Icon]::new($Icon, 256, 256)
$font = [Drawing.Font]::new('Consolas', 16, [Drawing.FontStyle]::Regular, [Drawing.GraphicsUnit]::Pixel)
$ink = [Drawing.SolidBrush]::new([Drawing.ColorTranslator]::FromHtml('#545B50'))
$rule = [Drawing.Pen]::new([Drawing.ColorTranslator]::FromHtml('#AFB0A3'), 2)
try {
    $g.Clear([Drawing.ColorTranslator]::FromHtml('#EAE7DC'))
    $g.TextRenderingHint = [Drawing.Text.TextRenderingHint]::AntiAliasGridFit
    $g.InterpolationMode = [Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $g.DrawString('HYBRID SYNTHESIS', $font, $ink, 24, 28)
    $g.DrawLine($rule, 24, 66, 304, 66)
    $g.DrawIcon($art, [Drawing.Rectangle]::new(44, 194, 240, 240))
    $g.DrawLine($rule, 24, 556, 304, 556)
    $g.DrawString('VST3  /  1.1.0', $font, $ink, 24, 580)
    $plate.Save($Output, [Drawing.Imaging.ImageFormat]::Bmp)
} finally {
    $g.Dispose(); $plate.Dispose(); $art.Dispose(); $font.Dispose(); $ink.Dispose(); $rule.Dispose()
}
