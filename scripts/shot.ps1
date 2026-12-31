param([string]$Out = "docs\screen.png", [string]$Panel = "", [string]$Lang = "", [switch]$AutoConnect, [int]$Wait = 4)
# Dev helper: arranca o GunRoute (opcionalmente com painel aberto) e captura a janela.
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class W {
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint flags);
    [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int cx, int cy, uint flags);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
}
"@
Get-Process GunRoute -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep -Milliseconds 400
if ($Panel -ne "") { $env:GUNROUTE_PANEL = $Panel } else { Remove-Item Env:GUNROUTE_PANEL -ErrorAction SilentlyContinue }
if ($AutoConnect) { $env:GUNROUTE_AUTOCONNECT = "1" } else { Remove-Item Env:GUNROUTE_AUTOCONNECT -ErrorAction SilentlyContinue }
if ($Lang -ne "") {
    $cfg = Join-Path $env:LOCALAPPDATA "GunRoute\config.ini"
    New-Item -ItemType Directory -Force (Split-Path $cfg) | Out-Null
    $t = if (Test-Path $cfg) { Get-Content $cfg -Raw } else { "" }
    if ($t -match "lang=\d+") { $t = $t -replace "lang=\d+", "lang=$Lang" } else { $t = $t + "`nlang=$Lang`n" }
    Set-Content -Path $cfg -Value $t -Encoding ASCII
}
Start-Process -FilePath "dist\GunRoute.exe"
Start-Sleep -Seconds $Wait
$p = Get-Process GunRoute -ErrorAction SilentlyContinue | Select-Object -First 1
if (-not $p) { Write-Output "NOT RUNNING"; exit 1 }
$h = $p.MainWindowHandle
[W]::SetWindowPos($h, [IntPtr](-1), 0, 0, 0, 0, 0x0003) | Out-Null
Start-Sleep -Milliseconds 600
$r = New-Object W+RECT
[W]::GetWindowRect($h, [ref]$r) | Out-Null
$w = $r.R - $r.L; $hh = $r.B - $r.T
$bmp = New-Object System.Drawing.Bitmap $w, $hh
$g = [System.Drawing.Graphics]::FromImage($bmp)
$hdc = $g.GetHdc()
$ok = [W]::PrintWindow($h, $hdc, 2)
$g.ReleaseHdc($hdc); $g.Dispose()
$bmp.Save((Join-Path (Get-Location) $Out), [System.Drawing.Imaging.ImageFormat]::Png)
Write-Output "captured ${w}x${hh} ok=$ok -> $Out"
