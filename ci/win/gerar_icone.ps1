# Gera o ícone do VxCardBinder (src/app/VxCardBinder.ico): fichário cinza
# com argolas e uma carta dourada. Desenhado aqui, sem imagens de terceiros.
# Uso: powershell -ExecutionPolicy Bypass -File ci\win\gerar_icone.ps1

Add-Type -AssemblyName System.Drawing

$raiz = Resolve-Path (Join-Path $PSScriptRoot '..\..')
$saida = Join-Path $raiz 'src\app\VxCardBinder.ico'
$tamanhos = 16, 24, 32, 48, 64, 128, 256

function Novo-Retangulo([System.Drawing.RectangleF]$r, [single]$raio) {
    $p = New-Object System.Drawing.Drawing2D.GraphicsPath
    $d = $raio * 2
    $p.AddArc($r.X, $r.Y, $d, $d, 180, 90)
    $p.AddArc($r.Right - $d, $r.Y, $d, $d, 270, 90)
    $p.AddArc($r.Right - $d, $r.Bottom - $d, $d, $d, 0, 90)
    $p.AddArc($r.X, $r.Bottom - $d, $d, $d, 90, 90)
    $p.CloseFigure()
    return $p
}

function Desenhar-Icone([int]$n) {
    $bmp = New-Object System.Drawing.Bitmap($n, $n, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = 'AntiAlias'
    $g.Clear([System.Drawing.Color]::Transparent)
    $u = $n / 32.0

    # Capa do fichário: cinza grafite com borda
    $capa = New-Object System.Drawing.RectangleF((2 * $u), (1.5 * $u), (28 * $u), (29 * $u))
    $pCapa = Novo-Retangulo $capa (4 * $u)
    $grad = New-Object System.Drawing.Drawing2D.LinearGradientBrush($capa,
        [System.Drawing.Color]::FromArgb(0x4A, 0x4D, 0x55), [System.Drawing.Color]::FromArgb(0x25, 0x26, 0x2A), 90)
    $g.FillPath($grad, $pCapa)
    $g.DrawPath((New-Object System.Drawing.Pen([System.Drawing.Color]::FromArgb(0x60, 0x64, 0x6E), [single][Math]::Max(1, $u))), $pCapa)

    # Carta dourada, levemente à direita
    $carta = New-Object System.Drawing.RectangleF((11 * $u), (5 * $u), (15 * $u), (21 * $u))
    $pCarta = Novo-Retangulo $carta (2 * $u)
    $gradCarta = New-Object System.Drawing.Drawing2D.LinearGradientBrush($carta,
        [System.Drawing.Color]::FromArgb(0xFF, 0xE0, 0x6E), [System.Drawing.Color]::FromArgb(0xF2, 0xA9, 0x1E), 90)
    $g.FillPath($gradCarta, $pCarta)
    $g.DrawPath((New-Object System.Drawing.Pen([System.Drawing.Color]::FromArgb(0xB9, 0x7A, 0x00), [single][Math]::Max(1, $u * 0.8))), $pCarta)
    if ($n -ge 32) {
        # Janela da arte da carta
        $arte = New-Object System.Drawing.RectangleF((13 * $u), (7.5 * $u), (11 * $u), (9 * $u))
        $g.FillPath((New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(0x2A, 0x2B, 0x30))), (Novo-Retangulo $arte (1 * $u)))
    }

    # Argolas do fichário, à esquerda
    $penArgola = New-Object System.Drawing.Pen([System.Drawing.Color]::FromArgb(0xC8, 0xCB, 0xD2), [single][Math]::Max(1, 1.8 * $u))
    foreach ($y in 8, 16, 24) {
        $g.DrawEllipse($penArgola, (4 * $u), (($y - 2) * $u), (5 * $u), (4 * $u))
    }

    $g.Dispose()
    return $bmp
}

# ICO com imagens PNG (aceito pelo Windows Vista em diante)
$pngs = foreach ($n in $tamanhos) {
    $bmp = Desenhar-Icone $n
    $ms = New-Object System.IO.MemoryStream
    $bmp.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
    , $ms.ToArray()
}

$fs = [System.IO.File]::Create($saida)
$w = New-Object System.IO.BinaryWriter($fs)
$w.Write([UInt16]0); $w.Write([UInt16]1); $w.Write([UInt16]$tamanhos.Count)
$offset = 6 + 16 * $tamanhos.Count
for ($i = 0; $i -lt $tamanhos.Count; $i++) {
    $n = $tamanhos[$i]
    $b = if ($n -ge 256) { 0 } else { $n }
    $w.Write([byte]$b); $w.Write([byte]$b); $w.Write([byte]0); $w.Write([byte]0)
    $w.Write([UInt16]1); $w.Write([UInt16]32)
    $w.Write([UInt32]$pngs[$i].Length); $w.Write([UInt32]$offset)
    $offset += $pngs[$i].Length
}
foreach ($png in $pngs) { $w.Write($png) }
$w.Dispose()
Write-Host "Icone gerado: $saida"
