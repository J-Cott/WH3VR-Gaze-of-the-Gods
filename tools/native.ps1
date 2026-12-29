param([switch]$Tests,[switch]$StereoBench)
$ErrorActionPreference = 'Stop'
Set-Location (Split-Path -Parent $PSScriptRoot)
function Invoke-Compiler([string]$exe, [string[]]$arguments) {
    & $exe @arguments
    if ($LASTEXITCODE -ne 0) {throw "$exe exited with $LASTEXITCODE"}
}
$x86 = [Environment]::GetFolderPath('ProgramFilesX86')
$vswhere = Join-Path $x86 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) {throw "Visual Studio C++ tools required"}
$vc = Get-ChildItem "$vs\VC\Tools\MSVC" -Directory | Sort-Object { [version]$_.Name } -Descending | Select-Object -First 1 -ExpandProperty FullName
$kit = Join-Path $x86 'Windows Kits\10'
$ver = Get-ChildItem "$kit\Include" -Directory | Where-Object {Test-Path "$kit\bin\$($_.Name)\x64\fxc.exe"} | Sort-Object { [version]$_.Name } -Descending | Select-Object -First 1 -ExpandProperty Name
if (!$ver) {throw 'Install a Windows SDK with fxc.exe'}
$env:INCLUDE = "$vc\include;$kit\Include\$ver\um;$kit\Include\$ver\shared;$kit\Include\$ver\ucrt;$kit\Include\$ver\winrt"
$env:LIB = "$vc\lib\x64;$kit\Lib\$ver\um\x64;$kit\Lib\$ver\ucrt\x64"
$cl = "$vc\bin\Hostx64\x64\cl.exe"
$fxc = "$kit\bin\$ver\x64\fxc.exe"
Invoke-Compiler $fxc @('/nologo','/T','ps_5_0','/E','DesktopPS','/Vn','bvr_desktop','/Fh','build\desktop.h','src\project.hlsl')
Invoke-Compiler $fxc @('/nologo','/T','cs_5_0','/E','CS','/Vn','bvr_late','/Fh','build\late.h','src\lateview.hlsl')
Invoke-Compiler $fxc @('/nologo','/T','ps_5_0','/E','TracePS','/Vn','bvr_trace','/Fh','build\trace.h','src\trace.hlsl')
Invoke-Compiler $fxc @('/nologo','/T','ps_5_0','/E','PaintPS','/Vn','bvr_paint','/Fh','build\paint.h','src\trace.hlsl')
foreach ($stage in 'vs','ps') {
    Invoke-Compiler $fxc @('/nologo','/T',"$($stage)_5_0",'/E',$stage.ToUpper(),'/Vn',"bvr_$stage",'/Fh',"build\$stage.h",'src\project.hlsl')
    Invoke-Compiler $fxc @('/nologo','/T',"$($stage)_5_0",'/E',$stage.ToUpper(),'/Vn',"bvr_tracked_$stage",'/Fh',"build\tracked_$stage.h",'src\tracked.hlsl')
}
Invoke-Compiler $fxc @('/nologo','/T','ps_5_0','/E','ReticlePS','/Vn','bvr_marker','/Fh','build\marker.h','src\tracked.hlsl')
Invoke-Compiler $fxc @('/nologo','/T','ps_5_0','/E','MistPS','/Vn','bvr_mist','/Fh','build\mist.h','src\tracked.hlsl')
Invoke-Compiler $fxc @('/nologo','/T','ps_5_0','/E','PortalPS','/Vn','bvr_portal','/Fh','build\portal.h','src\tracked.hlsl')
Invoke-Compiler $fxc @('/nologo','/T','vs_5_0','/E','VS','/Vn','bvr_mesh_vs','/Fh','build\mesh_vs.h','src\mesh.hlsl')
Invoke-Compiler $fxc @('/nologo','/T','ps_5_0','/E','ControllerPS','/Vn','bvr_controller','/Fh','build\controller_ps.h','src\mesh.hlsl')
Invoke-Compiler $fxc @('/nologo','/T','ps_5_0','/E','BonePS','/Vn','bvr_bone','/Fh','build\bone_ps.h','src\mesh.hlsl')
Invoke-Compiler $fxc @('/nologo','/T','ps_5_0','/D','BVR_PLAIN=1','/E','PS','/Vn','bvr_plain','/Fh','build\plain.h','src\project.hlsl')
Invoke-Compiler $fxc @('/nologo','/T','ps_5_0','/D','BVR_SYNC=1','/E','PS','/Vn','bvr_sync','/Fh','build\sync_ps.h','src\project.hlsl')
Invoke-Compiler $fxc @('/nologo','/T','vs_5_0','/D','BVR_SYNC=1','/E','VS','/Vn','bvr_sync_vs','/Fh','build\sync_vs.h','src\project.hlsl')
Invoke-Compiler $fxc @('/nologo','/T','ps_5_0','/D','BVR_SYNC=1','/E','CheckPS','/Vn','bvr_check','/Fh','build\check.h','src\project.hlsl')
Invoke-Compiler $fxc @('/nologo','/T','ps_5_0','/D','BVR_REACH=1','/E','DepthCopyPS','/Vn','bvr_copy_depth','/Fh','build\copy_depth.h','src\project.hlsl')
Invoke-Compiler $fxc @('/nologo','/T','ps_5_0','/D','BVR_REACH=1','/E','ReachPS','/Vn','bvr_reach','/Fh','build\reach.h','src\project.hlsl')
Invoke-Compiler $fxc @('/nologo','/T','ps_5_0','/D','BVR_REACH=1','/E','SpreadPS','/Vn','bvr_spread','/Fh','build\spread.h','src\project.hlsl')
Invoke-Compiler $fxc @('/nologo','/T','ps_5_0','/D','BVR_SYNC=1','/E','MaskPS','/Vn','bvr_mask','/Fh','build\mask.h','src\project.hlsl')
Invoke-Compiler $fxc @('/nologo','/T','ps_5_0','/E','ScenePS','/Vn','bvr_scene','/Fh','build\scene.h','src\project.hlsl')
Invoke-Compiler $fxc @('/nologo','/T','ps_5_0','/E','SplitCheckPS','/Vn','bvr_split_check','/Fh','build\split_check.h','src\project.hlsl')
Invoke-Compiler $fxc @('/nologo','/T','ps_5_0','/E','SplitAlphaPS','/Vn','bvr_split_alpha','/Fh','build\split_alpha.h','src\project.hlsl')
Invoke-Compiler $fxc @('/nologo','/T','ps_5_0','/E','DepthPS','/Vn','bvr_depth','/Fh','build\depth.h','src\project.hlsl')
$common = @('/nologo','/MD','/O2','/std:c++17','/EHsc','/DNOMINMAX','/DWIN32_LEAN_AND_MEAN','/D_WIN32_WINNT=0x0A00','/Ibuild','/Isrc','/Ibuild\deps\OpenXR-SDK-release-1.1.47\include','/Ibuild\deps\reshade-6.8.0\include')
if ($StereoBench) {
    Invoke-Compiler $cl ($common + @('tests\stereo-bench.cpp','/Fobuild\','/Febuild\stereo-bench.exe','/link','gdi32.lib','user32.lib','d3d11.lib','dxgi.lib','d3dcompiler.lib'))
    return
}
Invoke-Compiler $cl ($common + @('/LD','src\addon.cpp','/Fobuild\addon.obj','/link','gdi32.lib','user32.lib','xinput.lib','/OUT:build\BattlefieldVR.addon64','/IMPLIB:build\BattlefieldVR.lib','build\static\src\loader\Release\openxr_loader.lib','advapi32.lib','shell32.lib','ole32.lib','dxgi.lib','d3d11.lib','shlwapi.lib','cfgmgr32.lib','version.lib'))
if ($Tests) {
    $sources=Get-ChildItem 'build\deps\lua-5.1.5\src' -Filter '*.c' | Where-Object Name -NotIn 'luac.c','print.c' | Select-Object -ExpandProperty FullName
    Invoke-Compiler $cl (@('/nologo','/MT','/w','/Fobuild\','/Febuild\lua.exe') + $sources)
    Invoke-Compiler $cl ($common + @('tests\render.cpp','tests\session.cpp','tests\partial.cpp','/Fobuild\','/Febuild\render-test.exe','/link','gdi32.lib','user32.lib','d3d11.lib','dxgi.lib'))
    Invoke-Compiler $cl ($common + @('tests\sync.cpp','/Fobuild\','/Febuild\sync-test.exe','/link','gdi32.lib','user32.lib','d3d11.lib','dxgi.lib','d3dcompiler.lib'))
    Invoke-Compiler $cl ($common + @('tests\app.cpp','/Fobuild\','/Febuild\app-test.exe','/link','gdi32.lib','user32.lib','xinput.lib','d3d11.lib','dxgi.lib','d3dcompiler.lib','advapi32.lib','shell32.lib','ole32.lib'))
}
