@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d %~dp0
if not exist out mkdir out
cl /nologo /std:c++20 /EHsc /O2 /W4 /I..\src /Fo:out\ /Fe:out\%1.exe %1.cpp
