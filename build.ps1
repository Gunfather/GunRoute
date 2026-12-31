# Compila o GunRoute e prepara dist\ (Windows, w64devkit + SDL2 + NanoVG)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $root
$devkit = if ($env:GR_DEVKIT) { $env:GR_DEVKIT } else { "D:\Master\tools\w64devkit\bin" }
$sdlRoot = if ($env:GR_SDL2) { $env:GR_SDL2 } else { "D:\Master\tools\sdl2\SDL2-2.30.10\x86_64-w64-mingw32" }
if (!(Test-Path "$devkit\g++.exe")) { throw "w64devkit nao encontrado em $devkit" }
if (!(Test-Path "$sdlRoot\include\SDL2\SDL.h")) { throw "SDL2 nao encontrado em $sdlRoot" }
$env:PATH = "$devkit;$env:PATH"
$build = Join-Path $root "build"
$dist = Join-Path $root "dist"
New-Item -ItemType Directory -Force $build | Out-Null
New-Item -ItemType Directory -Force $dist | Out-Null

Push-Location (Join-Path $root "src")
try {
    & windres.exe resources.rc -o "$build\resources.o" -I .
    if ($LASTEXITCODE -ne 0) { throw "windres falhou" }
    & gcc.exe -O2 -c "$root\third_party\nanovg\nanovg.c" -o "$build\nanovg.o" -I "$root\third_party\nanovg"
    if ($LASTEXITCODE -ne 0) { throw "gcc (nanovg) falhou" }
    $srcs = @("util.cpp","socks.cpp","upnp.cpp","torcontrol.cpp","geo.cpp","proxypool.cpp","router.cpp","app.cpp","gl_loader.cpp","ui.cpp","main.cpp")
    & g++.exe -std=c++17 -O2 -s -mwindows -DUNICODE -D_UNICODE -I "$sdlRoot\include\SDL2" -I "$sdlRoot\include" -I "$root\third_party\nanovg" @srcs "$build\nanovg.o" "$build\resources.o" -L "$sdlRoot\lib" -o "$build\GunRoute.exe" "-Wl,--whole-archive" -lSDL2main "-Wl,--no-whole-archive" -lSDL2 -lopengl32 -lole32 -lws2_32 -lwinhttp -lwininet -lshell32 -lshlwapi -ladvapi32 -liphlpapi -luser32 -static-libgcc -static-libstdc++
    if ($LASTEXITCODE -ne 0) { throw "g++ falhou" }
} finally {
    Pop-Location
}

Copy-Item "$build\GunRoute.exe" "$dist\GunRoute.exe" -Force
if (Test-Path "$sdlRoot\bin\SDL2.dll") { Copy-Item "$sdlRoot\bin\SDL2.dll" "$dist\SDL2.dll" -Force }
New-Item -ItemType Directory -Force "$dist\fonts" | Out-Null
Copy-Item "$root\assets\fonts\*" "$dist\fonts\" -Force -ErrorAction SilentlyContinue
$torSrc = "D:\Master\tools\tor-expert"
if (Test-Path "$torSrc\tor\tor.exe") {
    New-Item -ItemType Directory -Force "$dist\tor" | Out-Null
    Copy-Item "$torSrc\tor\tor.exe" "$dist\tor\tor.exe" -Force
    New-Item -ItemType Directory -Force "$dist\data" | Out-Null
    if (Test-Path "$torSrc\data\geoip") { Copy-Item "$torSrc\data\geoip" "$dist\data\geoip" -Force }
    if (Test-Path "$torSrc\data\geoip6") { Copy-Item "$torSrc\data\geoip6" "$dist\data\geoip6" -Force }
} else {
    Write-Host "AVISO: tor-expert nao encontrado em $torSrc"
}
Write-Host "OK: $dist\GunRoute.exe"
