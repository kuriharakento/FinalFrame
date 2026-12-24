# キー・パッドのボタンのアイコンを作る。使い方（リポジトリ直下で）: powershell -ExecutionPolicy Bypass -File tools/make_input_icons.ps1
# 大きさを変えたら application/ui/InputIcons.h の縦横比も直す。
Add-Type -AssemblyName System.Drawing
$out = Join-Path $PSScriptRoot "..\application\Resources\textures\input"
New-Item -ItemType Directory -Force $out | Out-Null

$H = 96
$ink = [System.Drawing.Color]::FromArgb(255, 16, 20, 28)
$face = [System.Drawing.Color]::FromArgb(255, 238, 234, 224)
$side = [System.Drawing.Color]::FromArgb(255, 132, 128, 122)
$dark = [System.Drawing.Color]::FromArgb(255, 44, 50, 64)
$accent = [System.Drawing.Color]::FromArgb(255, 64, 208, 232)

function New-Brush($color) { New-Object System.Drawing.SolidBrush $color }
function New-Line($color, $width) { New-Object System.Drawing.Pen $color, $width }

function New-Round($x, $y, $w, $h, $r)
{
	$p = New-Object System.Drawing.Drawing2D.GraphicsPath
	$d = $r * 2
	$p.AddArc($x, $y, $d, $d, 180, 90)
	$p.AddArc($x + $w - $d, $y, $d, $d, 270, 90)
	$p.AddArc($x + $w - $d, $y + $h - $d, $d, $d, 0, 90)
	$p.AddArc($x, $y + $h - $d, $d, $d, 90, 90)
	$p.CloseFigure()
	return $p
}

function Write-Label($g, $text, $size, $color, $x, $y, $w, $h)
{
	$font = New-Object System.Drawing.Font "Segoe UI", $size, ([System.Drawing.FontStyle]::Bold), ([System.Drawing.GraphicsUnit]::Pixel)
	$format = New-Object System.Drawing.StringFormat
	$format.Alignment = [System.Drawing.StringAlignment]::Center
	$format.LineAlignment = [System.Drawing.StringAlignment]::Center
	$g.DrawString($text, $font, (New-Brush $color), (New-Object System.Drawing.RectangleF $x, $y, $w, $h), $format)
	$font.Dispose()
}

function Save-Icon($name, $width, $draw)
{
	$bitmap = New-Object System.Drawing.Bitmap $width, $H
	$g = [System.Drawing.Graphics]::FromImage($bitmap)
	$g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
	$g.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::AntiAliasGridFit
	& $draw $g $width
	$g.Dispose()
	$bitmap.Save((Join-Path $out "$name.png"), [System.Drawing.Imaging.ImageFormat]::Png)
	$bitmap.Dispose()
}

# キーの形: 下の側面を見せて、押せる札にする
function Write-Keycap($g, $width)
{
	$g.FillPath((New-Brush $ink), (New-Round 1 1 ($width - 2) ($H - 2) 16))
	$g.FillPath((New-Brush $side), (New-Round 6 6 ($width - 12) ($H - 12) 12))
	$g.FillPath((New-Brush $face), (New-Round 10 8 ($width - 20) ($H - 24) 10))
}

foreach ($key in "W", "A", "S", "D", "J", "K", "E", "F", "Q", "R")
{
	Save-Icon "key_$($key.ToLower())" 96 { param($g, $w) Write-Keycap $g $w; Write-Label $g $key 48 $ink 0 2 $w 76 }
}
foreach ($key in @(@("space", "SPACE"), @("tab", "TAB"), @("shift", "SHIFT")))
{
	Save-Icon "key_$($key[0])" 192 { param($g, $w) Write-Keycap $g $w; Write-Label $g $key[1] 36 $ink 0 2 $w 76 }
}

# マウス: 押すほうのボタンだけ色を付ける
foreach ($button in "left", "right")
{
	Save-Icon "mouse_$button" 96 {
		param($g, $w)
		$body = New-Round 18 3 60 90 29
		$g.FillPath((New-Brush $face), $body)
		$g.SetClip($body)
		$x = if ($button -eq "left") { 18 } else { 48 }
		$g.FillRectangle((New-Brush $accent), $x, 3, 30, 40)
		$g.ResetClip()
		$g.DrawLine((New-Line $ink 4), 48, 3, 48, 43)
		$g.DrawLine((New-Line $ink 4), 18, 43, 78, 43)
		$g.FillPath((New-Brush $ink), (New-Round 43 14 10 20 4))
		$g.DrawPath((New-Line $ink 5), $body)
	}
}

# パッドの丸ボタン（Xbox の色の並び）
$buttons = @(@("a", 78, 176, 74), @("b", 214, 72, 66), @("x", 52, 124, 214), @("y", 222, 170, 36))
foreach ($b in $buttons)
{
	Save-Icon "pad_$($b[0])" 96 {
		param($g, $w)
		$color = [System.Drawing.Color]::FromArgb(255, $b[1], $b[2], $b[3])
		$g.FillEllipse((New-Brush $ink), 2, 2, 92, 92)
		$g.FillEllipse((New-Brush $color), 8, 8, 80, 80)
		Write-Label $g $b[0].ToUpper() 52 ([System.Drawing.Color]::White) 0 1 96 92
	}
}

# 肩のボタン: 外側の角を大きく丸める
foreach ($shoulder in "lb", "rb")
{
	Save-Icon "pad_$shoulder" 144 {
		param($g, $w)
		$p = New-Object System.Drawing.Drawing2D.GraphicsPath
		if ($shoulder -eq "lb")
		{
			$p.AddArc(4, 12, 96, 80, 180, 90)
			$p.AddArc(116, 12, 24, 24, 270, 90)
			$p.AddArc(116, 60, 24, 24, 0, 90)
			$p.AddArc(4, 60, 24, 24, 90, 90)
		}
		else
		{
			$p.AddArc(4, 12, 24, 24, 180, 90)
			$p.AddArc(44, 12, 96, 80, 270, 90)
			$p.AddArc(116, 60, 24, 24, 0, 90)
			$p.AddArc(4, 60, 24, 24, 90, 90)
		}
		$p.CloseFigure()
		$g.FillPath((New-Brush $dark), $p)
		$g.DrawPath((New-Line $face 5), $p)
		Write-Label $g $shoulder.ToUpper() 44 $face 0 6 $w 84
	}
}

# スティック: 二重丸。L3 / R3 は押し込みの矢印を足す
foreach ($stick in @(@("stick_l", "L", $false), @("stick_l3", "L", $true), @("stick_r3", "R", $true)))
{
	Save-Icon "pad_$($stick[0])" 96 {
		param($g, $w)
		$top = if ($stick[2]) { 20 } else { 8 }
		$size = if ($stick[2]) { 74 } else { 80 }
		$x = (96 - $size) / 2
		$g.FillEllipse((New-Brush $dark), $x, $top, $size, $size)
		$g.DrawEllipse((New-Line $face 5), $x, $top, $size, $size)
		$g.DrawEllipse((New-Line $side 3), $x + 12, $top + 12, $size - 24, $size - 24)
		Write-Label $g $stick[1] 36 $face $x $top $size $size
		if ($stick[2])
		{
			$arrow = [System.Drawing.Point[]]@((New-Object System.Drawing.Point 34, 1), (New-Object System.Drawing.Point 62, 1), (New-Object System.Drawing.Point 48, 18))
			$g.FillPolygon((New-Brush $accent), $arrow)
		}
	}
}

# Back（View）ボタン: 重なった四角
Save-Icon "pad_back" 96 {
	param($g, $w)
	$g.FillEllipse((New-Brush $dark), 4, 4, 88, 88)
	$g.DrawEllipse((New-Line $face 5), 4, 4, 88, 88)
	$g.DrawRectangle((New-Line $face 5), 27, 29, 28, 24)
	$g.FillRectangle((New-Brush $dark), 41, 43, 30, 26)
	$g.DrawRectangle((New-Line $face 5), 41, 43, 28, 24)
}

# 十字キー
Save-Icon "pad_dpad" 96 {
	param($g, $w)
	$g.FillPath((New-Brush $face), (New-Round 33 4 30 88 8))
	$g.FillPath((New-Brush $face), (New-Round 4 33 88 30 8))
	$g.FillEllipse((New-Brush $dark), 40, 40, 16, 16)
}

Get-ChildItem $out -Filter *.png | Measure-Object | ForEach-Object { "icons: $($_.Count)" }
