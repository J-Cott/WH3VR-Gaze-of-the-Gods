$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
$oldInclude=$env:INCLUDE
$oldLib=$env:LIB
try {
    function Get-BuildSource([string]$name,[string]$url,[string]$hash,[string]$directory) {
        $path = Join-Path 'build\deps' $name
        if (!(Test-Path -LiteralPath $path)) {
            & curl.exe -fLsS --retry 2 --max-time 240 -o "$path.partial" $url
            if ($LASTEXITCODE) {throw "Download failed for $name"}
            Move-Item -LiteralPath "$path.partial" -Destination $path
        }
        if ((Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -ne $hash) {
            throw "Incorrect SHA-256 for $path. Check the download before continuing."
        }
        if (!(Test-Path "build\deps\$directory\.bvr-extracted")) {
            & tar.exe -xf $path -C build\deps
            if ($LASTEXITCODE) {throw "Extraction failed for $name"}
            Set-Content "build\deps\$directory\.bvr-extracted" $hash
        }
    }
    New-Item -ItemType Directory -Force build\deps,build\test\BattlefieldVR | Out-Null
    function Get-OpenVRFile([string]$relative,[string]$name,[string]$hash) {
        $path = Join-Path 'build\deps' $name
        if (!(Test-Path -LiteralPath $path)) {
            & curl.exe -fLsS --retry 2 --max-time 90 -o "$path.partial" "https://raw.githubusercontent.com/ValveSoftware/openvr/v2.12.14/$relative"
            if ($LASTEXITCODE) { throw "Download failed for $name" }
            if ((Get-FileHash -LiteralPath "$path.partial").Hash -ne $hash) { throw "Incorrect SHA-256 for $name" }
            Move-Item -LiteralPath "$path.partial" -Destination $path
        }
        if ((Get-FileHash -LiteralPath $path).Hash -ne $hash) { throw "Incorrect SHA-256 for $name" }
    }
    Get-OpenVRFile 'headers/openvr.h' 'openvr_2_12_14.h' '0C217387163B6E2B7712A9BB650085F4DC8546041270BB3E2D726901A025DC93'
    Get-OpenVRFile 'LICENSE' 'openvr-LICENSE' 'F56FF606104D4EF18E617921A75C73AD73B5A1A1D70C69590C29DE16919E04AD'
    Get-BuildSource 'xr.zip' 'https://codeload.github.com/KhronosGroup/OpenXR-SDK/zip/refs/tags/release-1.1.47' '811C6D41E39C35A8DCB88EDF202114ACA2C99019EA5483D6396A1FAB9EB7D510' 'OpenXR-SDK-release-1.1.47'
    Get-BuildSource 'reshade.zip' 'https://codeload.github.com/crosire/reshade/zip/refs/tags/v6.8.0' '936D3E9CC0506F16E635266299F43A6B9DB49023AF1573FAE572195506E5B764' 'reshade-6.8.0'
    Get-BuildSource 'lua.tar.gz' 'https://www.lua.org/ftp/lua-5.1.5.tar.gz' '2640FC56A795F29D28EF15E13C34A47E223960B0240E8CB0A82D9B0738695333' 'lua-5.1.5'
    if (!(Test-Path 'build\static\src\loader\Release\openxr_loader.lib')) {
        cmake -S build/deps/OpenXR-SDK-release-1.1.47 -B build/static -G "Visual Studio 17 2022" -A x64 -DBUILD_TESTS=OFF -DBUILD_API_LAYERS=OFF -DDYNAMIC_LOADER=OFF "-DCMAKE_POLICY_VERSION_MINIMUM=3.5"
        if ($LASTEXITCODE) {throw 'CMake configure failed'}
        cmake --build build/static --config Release --target openxr_loader --parallel 4
        if ($LASTEXITCODE) {throw 'OpenXR build failed'}
    }
    & .\tools\native.ps1 -Tests
    & python tools\pack.py
    if ($LASTEXITCODE) {throw 'Mod pack build failed'}
    Push-Location build\test
    try {
        & ..\lua.exe ..\..\tests\camera.lua
        if ($LASTEXITCODE) {throw 'Camera test failed'}
        & ..\lua.exe ..\..\tests\campaign.lua
        if ($LASTEXITCODE) {throw 'Campaign camera test failed'}
    } finally {Pop-Location}
    & .\build\render-test.exe
    if ($LASTEXITCODE) {throw 'Rendering test failed'}
    & .\build\sync-test.exe
    if ($LASTEXITCODE) {throw 'Rebuilt eye test failed'}
    & .\build\app-test.exe
    if ($LASTEXITCODE) {throw 'Frame loop test failed'}
    & .\tools\setup.ps1
    & python tools\package.py
    if ($LASTEXITCODE) {throw 'Packaging failed'}
    Write-Host "Build and tests complete. See dist\"
} finally {
    $env:INCLUDE=$oldInclude
    $env:LIB=$oldLib
    Pop-Location
}
