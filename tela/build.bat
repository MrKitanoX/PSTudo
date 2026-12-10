@echo off
REM Compila o motor DirectX 12 da aba Tela (PSTudoTela.exe) na pasta tela\bin.
REM Precisa do Visual Studio 2022 (ou Build Tools) com "Desenvolvimento para desktop com C++" e o Windows SDK.
setlocal
cd /d "%~dp0"

if defined VSCMD_VER goto compilar
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
if not defined VS goto sem_vs
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul
goto compilar

:sem_vs
echo Nao achei o Visual Studio com C++.
exit /b 1

:compilar
if not exist src\gerado mkdir src\gerado
if not exist bin mkdir bin
if not exist obj mkdir obj

set FXC=fxc /nologo /O3 /Qstrip_reflect /Qstrip_debug
%FXC% /T cs_5_0 /E Desempacota /Vn g_desempacota /Fh src\gerado\desempacota.h shaders\processa.hlsl || goto erro
%FXC% /T cs_5_0 /E Simples /Vn g_simples /Fh src\gerado\simples.h shaders\processa.hlsl || goto erro
%FXC% /T cs_5_0 /E Easu /Vn g_easu /Fh src\gerado\easu.h shaders\processa.hlsl || goto erro
%FXC% /T cs_5_0 /E Rcas /Vn g_rcas /Fh src\gerado\rcas.h shaders\processa.hlsl || goto erro
%FXC% /T vs_5_0 /E Vs /Vn g_compoe_vs /Fh src\gerado\compoe_vs.h shaders\compoe.hlsl || goto erro
%FXC% /T ps_5_0 /E Ps /Vn g_compoe_ps /Fh src\gerado\compoe_ps.h shaders\compoe.hlsl || goto erro

rc /nologo /fo obj\recursos.res src\recursos.rc || goto erro
cl /nologo /O2 /MT /EHsc /std:c++20 /utf-8 /W3 /DUNICODE /D_UNICODE /Fo"obj\\" src\main.cpp src\motor.cpp src\rtx.cpp obj\recursos.res /Fe"bin\PSTudoTela.exe" /link d3d12.lib dxgi.lib d3d11.lib user32.lib gdi32.lib winmm.lib avrt.lib || goto erro

echo.
echo Pronto: tela\bin\PSTudoTela.exe
exit /b 0

:erro
echo.
echo A compilacao falhou.
exit /b 1
