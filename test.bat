@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if not exist build mkdir build
if not exist build\t mkdir build\t
cl /nologo /MP /std:c++17 /utf-8 /EHsc /O2 /MT /W3 /Fobuild\t\ /Febuild\test.exe test\test.cpp src\data.cpp src\agents.cpp src\media.cpp src\extra.cpp src\lang.cpp user32.lib gdi32.lib winhttp.lib runtimeobject.lib ole32.lib oleaut32.lib && build\test.exe
