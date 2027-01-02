@echo off
setlocal
cd /d "%~dp0..\.."
if not exist build\GameRules mkdir build\GameRules
for /f "usebackq tokens=*" %%v in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -property installationPath`) do call "%%v\Common7\Tools\VsDevCmd.bat" -arch=x86 -no_logo
cl /nologo /std:c++20 /EHsc /O2 /W4 /MT /utf-8 /I FA2sp\GameRules /Fo:build\GameRules\ /Fe:build\GameRules\Replay.exe FA2sp\GameRules\*.cpp Tools\GameRules\Replay.cpp Tools\GameRules\Tests.cpp
exit /b %ERRORLEVEL%
