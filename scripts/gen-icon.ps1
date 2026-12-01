# 生成多尺寸圆角播放图标。
$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Drawing

function New-PlayIcon([int]$size) {
    $bmp = New-Object System.Drawing.Bitmap $size, $size, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $g.Clear([System.Drawing.Color]::FromArgb(0, 0, 0, 0))
    $pad = [Math]::Max(1, [int]($size * 0.08))
    $side = $size - 2 * $pad
    $radius = [Math]::Max(2, [int]($size * 0.22))
    $path = New-Object System.Drawing.Drawing2D.GraphicsPath
    $d = $radius * 2
    $x = $pad
    $y = $pad
    $path.AddArc($x, $y, $d, $d, 180, 90)
    $path.AddArc($x + $side - $d, $y, $d, $d, 270, 90)
    $path.AddArc($x + $side - $d, $y + $side - $d, $d, $d, 0, 90)
    $path.AddArc($x, $y + $side - $d, $d, $d, 90, 90)
    $path.CloseFigure()
    $rect = New-Object System.Drawing.Rectangle $x, $y, $side, $side
    $brush = New-Object System.Drawing.Drawing2D.LinearGradientBrush $rect,
        ([System.Drawing.Color]::FromArgb(255, 142, 170, 255)),
        ([System.Drawing.Color]::FromArgb(255, 78, 104, 214)), 40
    $g.FillPath($brush, $path)
    $brush.Dispose()
    $path.Dispose()
    $tri = New-Object System.Drawing.Drawing2D.GraphicsPath
    $cx = $size * 0.43
    $cy = $size * 0.50
    $r = $size * 0.22
    $p1 = New-Object System.Drawing.PointF ([single]($cx - $r * 0.35)), ([single]($cy - $r))
    $p2 = New-Object System.Drawing.PointF ([single]($cx - $r * 0.35)), ([single]($cy + $r))
    $p3 = New-Object System.Drawing.PointF ([single]($cx + $r)), ([single]$cy)
    $tri.AddPolygon(@($p1, $p2, $p3))
    $white = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::White)
    $g.FillPath($white, $tri)
    $white.Dispose()
    $tri.Dispose()
    $g.Dispose()
    $ms = New-Object System.IO.MemoryStream
    $bmp.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
    $bytes = $ms.ToArray()
    $ms.Dispose()
    $bmp.Dispose()
    return @{ Width = $size; Height = $size; Bytes = $bytes }
}

$root = Split-Path -Parent $PSScriptRoot
$out = Join-Path $root "resources\lumina.ico"
$icons = @(16, 32, 48, 256) | ForEach-Object { New-PlayIcon $_ }
$fs = [System.IO.File]::Open($out, [System.IO.FileMode]::Create)
$bw = New-Object System.IO.BinaryWriter $fs
$bw.Write([UInt16]0)
$bw.Write([UInt16]1)
$bw.Write([UInt16]$icons.Count)
$offset = 6 + 16 * $icons.Count
foreach ($icon in $icons) {
    $bw.Write([byte]($(if ($icon.Width -ge 256) { 0 } else { $icon.Width })))
    $bw.Write([byte]($(if ($icon.Height -ge 256) { 0 } else { $icon.Height })))
    $bw.Write([byte]0)
    $bw.Write([byte]0)
    $bw.Write([UInt16]1)
    $bw.Write([UInt16]32)
    $bw.Write([UInt32]$icon.Bytes.Length)
    $bw.Write([UInt32]$offset)
    $offset += $icon.Bytes.Length
}
foreach ($icon in $icons) { $bw.Write($icon.Bytes) }
$bw.Flush()
$fs.Close()
Write-Host "已写入 $out"
