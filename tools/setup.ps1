$ErrorActionPreference = 'Stop'
$compiler = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
$xr = 'build\deps\OpenXR-SDK-release-1.1.47'
$notices = @(
    'OpenVR header 2.12.14  /  https://github.com/ValveSoftware/openvr'
    (Get-Content -Raw 'build\deps\openvr-LICENSE')
    'ReShade headers 6.8.0  /  https://github.com/crosire/reshade'
    (Get-Content -Raw 'build\deps\reshade-6.8.0\LICENSE.md')
    'OpenXR SDK loader 1.1.47  /  https://github.com/KhronosGroup/OpenXR-SDK'
    'Copyright (c) 2017-2025 The Khronos Group Inc.'
    'Copyright (c) 2017-2019 Valve Corporation'
    'Copyright (c) 2017-2019 LunarG, Inc.'
    'Copyright (c) 2019, 2020-2021 Collabora, Ltd.'
    (Get-Content -Raw "$xr\LICENSE")
    'JsonCpp  /  bundled in the OpenXR loader'
    (Get-Content -Raw "$xr\src\external\jsoncpp\LICENSE")
    'Quest 3 controller models, simplified  /  https://github.com/immersive-web/webxr-input-profiles'
    (Get-Content -Raw 'installer\controller-models-LICENSE.txt')
)
# Keep notices byte-identical across Windows PowerShell and PowerShell 7.
[IO.File]::WriteAllText((Join-Path $PWD 'build\THIRD-PARTY.txt'), ($notices -join "`r`n") + "`r`n", [Text.UTF8Encoding]::new($false))
New-Item -ItemType Directory -Force dist | Out-Null
$argsCommon = @('/nologo','/platform:x64','/optimize+','/resource:build\BattlefieldVR.addon64,Addon',
    '/resource:build\BattlefieldVR.pack,Pack','/resource:mod\settings.ini,Settings',
    '/resource:build\THIRD-PARTY.txt,Notices','/r:System.Windows.Forms.dll','/r:System.Drawing.dll',
    'installer\Package.cs','installer\Graphics.cs','installer\Setup.cs')
& $compiler /target:winexe /out:dist\WH3VR-Gaze-of-the-Gods-Setup.exe @argsCommon
if ($LASTEXITCODE) {throw 'Setup compilation failed'}
& $compiler /target:exe /main:InstallTest /out:build\install-test.exe @argsCommon tests\Installer.cs
if ($LASTEXITCODE) {throw 'Installer tests did not compile'}
& .\build\install-test.exe
if ($LASTEXITCODE) {throw 'Installer test failed'}
