@echo off
REM Gera, na pasta dist:
REM   PSTudo-Setup-<versao>.exe      instalador (Inno Setup 6)
REM   PSTudo-<versao>-Portatil.zip   versao portatil (descompacte e abra o PSTudo.exe; guarda tudo na pasta "dados")
REM   PSTudo\                        a pasta do programa (a mesma das duas versoes)
REM Precisa do Python 3.12, do Visual Studio com C++ (motor da tela cheia) e do Inno Setup 6.
setlocal
cd /d "%~dp0"

python -m pip install -r requirements.txt pyinstaller==6.22.3
if errorlevel 1 goto erro

for /f "usebackq delims=" %%v in (`python -c "import re;t=open('pstudo.py',encoding='utf-8').read();print(re.search('APP_VERSAO = .([0-9.]+)',t).group(1))"`) do set "VERSAO=%%v"
if not defined VERSAO goto erro
echo Versao %VERSAO%

REM Motor DirectX 12 da tela cheia
call tela\build.bat
if errorlevel 1 goto erro

REM Programa em pasta (abre mais rapido que um .exe unico e serve para o instalador e para o portatil)
python -m PyInstaller --noconfirm --onedir --noconsole --name PSTudo --icon assets\icon.ico --add-data "assets\som_envio.wav;." --add-data "assets\rife46.bin;." --add-data "assets\icon.png;." --add-data "assets\idiomas;idiomas" --add-data "tela\bin\PSTudoTela.exe;." --add-data "third_party\ps3iso-utils\bin\makeps3iso.exe;." --add-data "third_party\ps3iso-utils\LICENSE;LICENSES\ps3iso-utils" --add-data "LICENSE;LICENSES\PSTudo" --add-data "THIRD_PARTY_NOTICES.md;LICENSES" --collect-data customtkinter --collect-submodules glcontext --collect-submodules moderngl pstudo.py
if errorlevel 1 goto erro
copy /y LICENSE dist\PSTudo\LICENSE.txt >nul

REM Instalador
set "ISCC=%LOCALAPPDATA%\Programs\Inno Setup 6\ISCC.exe"
if exist "%ISCC%" goto tem_iscc
set "ISCC=%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe"
if exist "%ISCC%" goto tem_iscc
echo Inno Setup 6 nao encontrado: instale em https://jrsoftware.org/isdl.php
goto erro
:tem_iscc
"%ISCC%" /Q /DMyAppVersion=%VERSAO% installer\PSTudo.iss
if errorlevel 1 goto erro

REM Portatil: a mesma pasta + portable.txt (configuracoes e backups ficam em PSTudo\dados)
set "PORT=dist\portatil\PSTudo"
if exist dist\portatil rmdir /s /q dist\portatil
xcopy /e /i /q /y dist\PSTudo "%PORT%" >nul
if errorlevel 1 goto erro
copy /y README.md "%PORT%\README.md" >nul
> "%PORT%\portable.txt" echo Versao portatil do PSTudo: as configuracoes, o registro, o ffmpeg e os backups ficam na pasta "dados" ao lado do PSTudo.exe. Apague este arquivo para usar a pasta do usuario (%%USERPROFILE%%\PSTudo).
if exist "dist\PSTudo-%VERSAO%-Portatil.zip" del /q "dist\PSTudo-%VERSAO%-Portatil.zip"
REM zip com "/" nos caminhos (o Compress-Archive do Windows PowerShell grava com "\")
python -c "import shutil;shutil.make_archive(r'dist\PSTudo-%VERSAO%-Portatil','zip',r'dist\portatil','PSTudo')"
if errorlevel 1 goto erro
rmdir /s /q dist\portatil

echo.
echo Pronto! Em dist:
echo   PSTudo-Setup-%VERSAO%.exe
echo   PSTudo-%VERSAO%-Portatil.zip
if not defined SEM_PAUSA pause
exit /b 0

:erro
echo.
echo Algo deu errado. Veja as mensagens acima.
if not defined SEM_PAUSA pause
exit /b 1
