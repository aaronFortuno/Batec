# Render the five strokes used in the title bar at multiple native sizes.
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Drawing
$sizes = 16,24,32,48,64,128,256
$images = foreach ($s in $sizes) {
    $bmp = [Drawing.Bitmap]::new($s,$s)
    $g = [Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode='AntiAlias'
    $g.ScaleTransform($s/64, $s/64)
    $path = [Drawing.Drawing2D.GraphicsPath]::new()
    $path.AddArc(1,1,28,28,180,90)
    $path.AddArc(35,1,28,28,270,90)
    $path.AddArc(35,35,28,28,0,90)
    $path.AddArc(1,35,28,28,90,90)
    $path.CloseFigure()
    $bg = [Drawing.SolidBrush]::new([Drawing.Color]::FromArgb(22,28,32))
    $g.FillPath($bg,$path)
    $pen = [Drawing.Pen]::new([Drawing.Color]::FromArgb(161,247,189),5.2)
    $pen.StartCap = $pen.EndCap = 'Round'
    $x=14
    foreach($a in 5,13,19,10,3) {
        $g.DrawLine($pen,$x,(32-$a),$x,(32+$a))
        $x+=9
    }
    $ms=[IO.MemoryStream]::new()
    $bmp.Save($ms,[Drawing.Imaging.ImageFormat]::Png)
    [PSCustomObject]@{Size=$s%256;Bytes=$ms.ToArray()}
    $g.Dispose();$path.Dispose();$pen.Dispose();$bg.Dispose();$bmp.Dispose();$ms.Dispose()
}
$writer=[IO.BinaryWriter]::new([IO.File]::Create((Join-Path (Split-Path $PSScriptRoot) 'build\Batec.ico')))
try {
    $writer.Write([uint16]0);$writer.Write([uint16]1);$writer.Write([uint16]$images.Count)
    $offset=6+16*$images.Count
    foreach ($im in $images) {
        $writer.Write([byte]$im.Size);$writer.Write([byte]$im.Size);$writer.Write([uint16]0)
        $writer.Write([uint16]1);$writer.Write([uint16]32)
        $writer.Write([int]$im.Bytes.Length);$writer.Write([int]$offset)
        $offset+=$im.Bytes.Length
    }
    foreach ($im in $images) { $writer.Write([byte[]]$im.Bytes) }
} finally { $writer.Dispose() }
