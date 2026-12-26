# Builds the English portable WinForms converter (OpenSK.exe) with the C# compiler
# that ships with Windows .NET Framework 4.x. The GUI does not
# depend on the older tools\ctr-converter sources, app.manifest or build.ps1.
#
# Usage:
#   powershell -ExecutionPolicy Bypass -File tools\ctr-converter\build-simple.ps1
#   powershell -ExecutionPolicy Bypass -File tools\ctr-converter\build-simple.ps1 -Screenshot
#   powershell -ExecutionPolicy Bypass -File tools\ctr-converter\build-simple.ps1 -Screenshot -Demo done
param(
    [switch]$Screenshot,
    [ValidateSet('running', 'done', 'error', 'cancelled', 'idle')]
    [string]$Demo = 'running',
    [string]$ScreenshotPath = '',
    [string]$OutputDirectory = ''
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

$here = $PSScriptRoot
$root = Split-Path (Split-Path $here -Parent) -Parent
$outDir = Join-Path $root 'build\portable93'
if ($OutputDirectory) { $outDir = [IO.Path]::GetFullPath($OutputDirectory) }
New-Item -ItemType Directory -Force $outDir | Out-Null

$csc = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
if (-not (Test-Path $csc)) {
    $csc = Join-Path $env:WINDIR 'Microsoft.NET\Framework\v4.0.30319\csc.exe'
}
if (-not (Test-Path $csc)) {
    throw 'C# compiler (csc.exe, .NET Framework 4.x) not found. Windows 10/11 with .NET Framework 4.8 is required.'
}

$source = Join-Path $here 'Simple.cs'
if (-not (Test-Path $source)) {
    throw "Source not found: $source"
}

# Temporary build inputs live outside the distribution folder so build\portable93 stays clean.
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) 'OpenSK-portable93-build'
if ($OutputDirectory) { $tmp = Join-Path $outDir '.build' }
New-Item -ItemType Directory -Force $tmp | Out-Null

function New-RoundedPath([System.Drawing.RectangleF]$r, [single]$radius) {
    $p = New-Object System.Drawing.Drawing2D.GraphicsPath
    $d = $radius * 2
    if ($d -gt $r.Width) { $d = $r.Width }
    if ($d -gt $r.Height) { $d = $r.Height }
    $p.AddArc($r.X, $r.Y, $d, $d, 180, 90)
    $p.AddArc($r.Right - $d, $r.Y, $d, $d, 270, 90)
    $p.AddArc($r.Right - $d, $r.Bottom - $d, $d, $d, 0, 90)
    $p.AddArc($r.X, $r.Bottom - $d, $d, $d, 90, 90)
    $p.CloseFigure()
    return $p
}

function New-IconPng([int]$size) {
    $bmp = New-Object System.Drawing.Bitmap($size, $size, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $g.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::AntiAliasGridFit
    $g.Clear([System.Drawing.Color]::Transparent)

    $pad = [single]($size * 0.045)
    $rect = New-Object System.Drawing.RectangleF($pad, $pad, ($size - 2 * $pad), ($size - 2 * $pad))
    $bgPath = New-RoundedPath $rect ([single]($size * 0.20))
    $bgBrush = New-Object System.Drawing.Drawing2D.LinearGradientBrush($rect,
        [System.Drawing.Color]::FromArgb(255, 17, 32, 60),
        [System.Drawing.Color]::FromArgb(255, 37, 99, 235), 45.0)
    $g.FillPath($bgBrush, $bgPath)

    # Same mark as the header: small handheld with two screens and two buttons.
    $screenW = [single]($size * 0.56)
    $screenH = [single]($size * 0.25)
    $screenX = [single](($size - $screenW) / 2)
    $topY = [single]($size * 0.19)
    $botY = [single]($size * 0.51)
    $cyan = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 56, 189, 248))
    $white = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 255, 255, 255))
    $topRect = New-Object System.Drawing.RectangleF($screenX, $topY, $screenW, $screenH)
    $botRect = New-Object System.Drawing.RectangleF($screenX, $botY, $screenW, $screenH)
    $topPath = New-RoundedPath $topRect ([single]($size * 0.055))
    $botPath = New-RoundedPath $botRect ([single]($size * 0.055))
    $g.FillPath($white, $topPath)
    $g.FillPath($cyan, $botPath)

    $btnBrush = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(235, 224, 242, 254))
    $dot = [single]($size * 0.085)
    $dotY = [single]($size * 0.82)
    $g.FillEllipse($btnBrush, [single]($size * 0.31), $dotY, $dot, $dot)
    $g.FillEllipse($btnBrush, [single]($size * 0.57), ($dotY - [single]($size * 0.02)), $dot, $dot)

    $bgBrush.Dispose(); $bgPath.Dispose(); $cyan.Dispose(); $white.Dispose(); $btnBrush.Dispose(); $topPath.Dispose(); $botPath.Dispose()
    $g.Dispose()

    $ms = New-Object System.IO.MemoryStream
    $bmp.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
    $bytes = $ms.ToArray()
    $ms.Dispose(); $bmp.Dispose()
    return ,$bytes
}

function New-AppIcon([string]$path) {
    $sizes = @(16, 24, 32, 48, 64, 128, 256)
    $images = @()
    foreach ($s in $sizes) { $images += ,(New-IconPng $s) }
    $fs = [System.IO.File]::Create($path)
    $bw = New-Object System.IO.BinaryWriter($fs)
    $bw.Write([uint16]0)
    $bw.Write([uint16]1)
    $bw.Write([uint16]$sizes.Count)
    $offset = 6 + 16 * $sizes.Count
    for ($i = 0; $i -lt $sizes.Count; $i++) {
        $s = $sizes[$i]
        $len = $images[$i].Length
        $bw.Write([byte]($(if ($s -ge 256) { 0 } else { $s })))
        $bw.Write([byte]($(if ($s -ge 256) { 0 } else { $s })))
        $bw.Write([byte]0)
        $bw.Write([byte]0)
        $bw.Write([uint16]1)
        $bw.Write([uint16]32)
        $bw.Write([uint32]$len)
        $bw.Write([uint32]$offset)
        $offset += $len
    }
    foreach ($img in $images) { $bw.Write($img) }
    $bw.Dispose(); $fs.Dispose()
}

$icon = Join-Path $tmp 'OpenSK.ico'
New-AppIcon $icon

$manifest = Join-Path $tmp 'OpenSK.exe.manifest'
$manifestText = @'
<?xml version="1.0" encoding="utf-8"?>
<assembly manifestVersion="1.0" xmlns="urn:schemas-microsoft-com:asm.v1">
  <assemblyIdentity version="1.0.0.0" name="OpenSK.PortableConverter" type="win32"/>
  <description>OpenSK 3DS Portable Converter</description>
  <trustInfo xmlns="urn:schemas-microsoft-com:asm.v2">
    <security>
      <requestedPrivileges xmlns="urn:schemas-microsoft-com:asm.v3">
        <requestedExecutionLevel level="asInvoker" uiAccess="false"/>
      </requestedPrivileges>
    </security>
  </trustInfo>
  <compatibility xmlns="urn:schemas-microsoft-com:compatibility.v1">
    <application>
      <supportedOS Id="{8e0f7a12-bfb3-4fe8-b9a5-48fd50a15a9a}"/>
      <supportedOS Id="{1f676c76-80e1-4239-95bb-83d0f6d0da78}"/>
      <supportedOS Id="{4a2f28e3-53b9-4441-ba9c-d69d4a4a6e38}"/>
      <supportedOS Id="{35138b9a-5d96-4fbd-8e2d-a2440225f93a}"/>
    </application>
  </compatibility>
  <application xmlns="urn:schemas-microsoft-com:asm.v3">
    <windowsSettings>
      <dpiAware xmlns="http://schemas.microsoft.com/SMI/2005/WindowsSettings">true</dpiAware>
    </windowsSettings>
  </application>
  <dependency>
    <dependentAssembly>
      <assemblyIdentity type="win32" name="Microsoft.Windows.Common-Controls" version="6.0.0.0"
                        processorArchitecture="*" publicKeyToken="6595b64144ccf1df" language="*"/>
    </dependentAssembly>
  </dependency>
</assembly>
'@
[System.IO.File]::WriteAllText($manifest, $manifestText, (New-Object System.Text.UTF8Encoding($false)))

$exe = Join-Path $outDir 'OpenSK.exe'
$cscArgs = @(
    '/nologo', '/target:winexe', '/platform:anycpu', '/optimize+', '/warn:4', '/codepage:65001',
    "/win32icon:$icon", "/win32manifest:$manifest", "/out:$exe",
    '/r:System.dll', '/r:System.Core.dll', '/r:System.Drawing.dll', '/r:System.Windows.Forms.dll',
    $source, (Join-Path $here 'options95.cs')
)
& $csc @cscArgs
if ($LASTEXITCODE -ne 0) {
    Write-Host "csc failed with exit code $LASTEXITCODE"
    exit $LASTEXITCODE
}
Write-Host "built: $exe ($((Get-Item $exe).Length) bytes)"

if ($Screenshot) {
    if ([string]::IsNullOrWhiteSpace($ScreenshotPath)) {
        $shot = Join-Path $root 'build\portable93-screenshot.png'
    } else {
        $shot = $ScreenshotPath
    }
    if (-not [System.IO.Path]::IsPathRooted($shot)) { $shot = Join-Path (Get-Location).Path $shot }
    $shot = [System.IO.Path]::GetFullPath($shot)
    $outFull = [System.IO.Path]::GetFullPath($outDir).TrimEnd('\') + '\'
    if ($shot.StartsWith($outFull, [System.StringComparison]::OrdinalIgnoreCase)) {
        throw "Screenshot must be saved outside the distribution folder: $outFull"
    }
    $shotDir = Split-Path $shot -Parent
    if (-not (Test-Path $shotDir)) { New-Item -ItemType Directory -Force $shotDir | Out-Null }
    if (Test-Path $shot) { Remove-Item -Force $shot }
    $argLine = '--screenshot "' + $shot + '" --demo ' + $Demo
    $p = Start-Process -FilePath $exe -ArgumentList $argLine -Wait -PassThru
    if ($p.ExitCode -ne 0) {
        throw "Screenshot mode failed with exit code $($p.ExitCode)"
    }
    if (-not (Test-Path $shot)) {
        throw "Screenshot was not created: $shot"
    }
    Write-Host "screenshot ($Demo): $shot ($((Get-Item $shot).Length) bytes)"
}
