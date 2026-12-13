# Builds build\ddraw.dll (32-bit). Needs Visual Studio 2022 Build Tools with the C++ workload.
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$out = "$root\build"
New-Item -ItemType Directory -Force $out | Out-Null
$bytes = [IO.File]::ReadAllBytes("$root\src\shaders.hlsl")
[IO.File]::WriteAllText("$out\shader_src.cpp", "extern const char* kShaderSrc; static const char src[]={" + ($bytes -join ',') + ",0}; const char* kShaderSrc=src;")
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath
$bat = @"
@echo off
call "$vs\VC\Auxiliary\Build\vcvars32.bat" >nul
cd /d "$out"
cl /nologo /utf-8 /O2 /MT /EHsc /std:c++17 /DUNICODE /D_UNICODE /DNOMINMAX /W3 /wd4312 /wd4311 /wd4244 /wd4996 /LD /MP ..\src\*.cpp shader_src.cpp /Fe:ddraw.dll /link /DEF:..\src\ddraw.def user32.lib gdi32.lib comctl32.lib shell32.lib advapi32.lib delayimp.lib /DELAYLOAD:mfplat.dll /DELAYLOAD:mfreadwrite.dll
"@
[IO.File]::WriteAllText("$out\cl.bat", $bat)
cmd /c "$out\cl.bat"
if ($LASTEXITCODE) { throw 'build failed' }
