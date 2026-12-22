@echo off
if "%OUT%"=="" set OUT=DevIsland.exe
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
if not exist build mkdir build
fxc /nologo /O3 /T vs_4_0 /E vs /Vn g_vs /Fh build\vs.h src\glass.hlsl >nul || exit /b 1
fxc /nologo /O3 /T ps_4_0 /E blur /Vn g_blur /Fh build\blur.h src\glass.hlsl >nul || exit /b 1
fxc /nologo /O3 /T ps_4_0 /E ps /Vn g_ps /Fh build\ps.h src\glass.hlsl >nul || exit /b 1
rc /nologo /fo build\app.res res\app.rc || exit /b 1
cl /nologo /MP /std:c++17 /utf-8 /DUNICODE /D_UNICODE /EHsc /O2 /GL /Gy /MT /W3 /Fobuild\ /Fe%OUT% src\main.cpp src\gfx.cpp src\data.cpp src\agents.cpp src\media.cpp src\extra.cpp src\lang.cpp build\app.res /link /LTCG /OPT:REF /OPT:ICF /SUBSYSTEM:WINDOWS d3d11.lib dxgi.lib d2d1.lib dwrite.lib dcomp.lib windowscodecs.lib user32.lib shell32.lib ole32.lib advapi32.lib gdi32.lib winmm.lib dxguid.lib dwmapi.lib winhttp.lib runtimeobject.lib oleaut32.lib
