@echo off
rem Gera o instalador do VxCardBinder para Windows (Inno Setup).
rem Uso: ci\win\create_installer.cmd [numero_do_build] [semente]
rem  1. Compila o preset "release" (CMake + Ninja, MSVC): programa, atualizador
rem     e VxSeedBuilder; gera a semente (catálogo + imagens) se faltar ou se
rem     pedida com "semente"
rem  2. Refaz installer_contents\app: os dois .exe + windeployqt (DLLs e
rem     plugins do Qt), README e LICENSE
rem  3. Junta a LICENSE e o Visual C++ Redistributable ao lado do .iss
rem  4. Chama o ISCC com installer_contents\VxCardBinder.iss; o instalador sai
rem     em ci\win\Output
rem installer_contents guarda arquivos versionados (VxCardBinder.iss, ícone e
rem imagens): o script só apaga e recria a subpasta app\ (ignorada pelo git).
rem Rode num "x64 Native Tools Command Prompt" ou deixe o script achar o vcvars64.

setlocal enableextensions

set "BUILD_NUMBER=%~1"
if "%BUILD_NUMBER%"=="" set "BUILD_NUMBER=0"

set "SCRIPT_DIR=%~dp0"
for %%i in ("%SCRIPT_DIR%..\..") do set "SRC_DIR=%%~fi"
set "QT_DIR=C:\Qt\6.12.0\msvc2022_64"
set "BIN_DIR=%SRC_DIR%\build\release\bin"
set "STAGE=%SCRIPT_DIR%installer_contents"
set "APP=%STAGE%\app"

if not exist "%STAGE%\VxCardBinder.iss" (
    echo %STAGE%\VxCardBinder.iss nao encontrado.
    exit /b 1
)

rem --- Ambiente do MSVC ---
if not defined VCToolsRedistDir (
    for /f "usebackq delims=" %%v in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath 2^>nul`) do set "VS_DIR=%%v"
)
if not defined VCToolsRedistDir if not defined VS_DIR (
    for /d %%v in ("%ProgramFiles%\Microsoft Visual Studio\*") do (
        for /d %%e in ("%%v\*") do if exist "%%e\VC\Auxiliary\Build\vcvars64.bat" set "VS_DIR=%%e"
    )
)
if not defined VCToolsRedistDir (
    if not defined VS_DIR (
        echo Visual Studio nao encontrado.
        exit /b 1
    )
    call "%VS_DIR%\VC\Auxiliary\Build\vcvars64.bat" >nul
)
if not defined VCToolsRedistDir (
    echo Nao foi possivel carregar o ambiente do MSVC ^(vcvars64.bat^).
    exit /b 1
)

rem --- Build release ---
pushd "%SRC_DIR%"
cmake --preset release || (popd & exit /b 1)
cmake --build --preset release --target VxCardBinder VxCardBinderUpdater VxSeedBuilder || (popd & exit /b 1)
popd

rem --- Semente: catálogo e pacote de imagens de cada jogo (installer_contents\seed) ---
rem Gerada a partir da biblioteca deste computador; as imagens que faltam são
rem baixadas (a primeira vez leva horas; depois só o que é novo). Refeita só
rem quando falta ou com o argumento "semente".
set "SEED=%STAGE%\seed"
set "SEED_REBUILD="
if /i "%~2"=="semente" set "SEED_REBUILD=1"
if not exist "%SEED%\pokemon\catalog.db" set "SEED_REBUILD=1"
if not exist "%SEED%\magic\catalog.db" set "SEED_REBUILD=1"
if defined SEED_REBUILD (
    set "PATH=%QT_DIR%\bin;%PATH%"
    "%BIN_DIR%\VxSeedBuilder.exe" "%SEED%" || exit /b 1
)

rem --- Pasta app\ refeita do zero (só ela; o resto de installer_contents fica) ---
if exist "%APP%" rmdir /s /q "%APP%"
if exist "%APP%" (
    echo Nao foi possivel limpar %APP%: feche programas ou janelas abertos nessa pasta.
    exit /b 1
)
mkdir "%APP%" || exit /b 1
copy /y "%BIN_DIR%\VxCardBinder.exe" "%APP%\" >nul || exit /b 1
copy /y "%BIN_DIR%\VxCardBinderUpdater.exe" "%APP%\" >nul || exit /b 1
"%QT_DIR%\bin\windeployqt.exe" --release --no-compiler-runtime --no-system-d3d-compiler --no-opengl-sw "%APP%\VxCardBinder.exe" "%APP%\VxCardBinderUpdater.exe" || exit /b 1
copy /y "%SRC_DIR%\README.md" "%APP%\" >nul
copy /y "%SRC_DIR%\LICENSE" "%APP%\LICENSE.txt" >nul

rem --- Licença e Visual C++ Redistributable ao lado do .iss ---
copy /y "%SRC_DIR%\LICENSE" "%STAGE%\LICENSE.txt" >nul || exit /b 1
copy /y "%VCToolsRedistDir%vc_redist.x64.exe" "%STAGE%\" >nul || (
    echo vc_redist.x64.exe nao encontrado em %VCToolsRedistDir%
    exit /b 1
)

set /p VERSION=<"%SRC_DIR%\VERSION"
echo VxCardBinder %VERSION%.%BUILD_NUMBER%

rem --- Compilador do Inno Setup ---
set "ISCC="
for /f "delims=" %%i in ('where iscc 2^>nul') do if not defined ISCC set "ISCC=%%i"
if not defined ISCC if exist "%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe" set "ISCC=%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe"
if not defined ISCC if exist "%ProgramFiles%\Inno Setup 6\ISCC.exe" set "ISCC=%ProgramFiles%\Inno Setup 6\ISCC.exe"
if not defined ISCC if exist "%LOCALAPPDATA%\Programs\Inno Setup 6\ISCC.exe" set "ISCC=%LOCALAPPDATA%\Programs\Inno Setup 6\ISCC.exe"
if not defined ISCC (
    echo Inno Setup 6 nao encontrado. Instale em https://jrsoftware.org/isdl.php
    exit /b 1
)

"%ISCC%" /DVERSION=%VERSION% /DBUILD_NUMBER=%BUILD_NUMBER% /O"%SCRIPT_DIR%Output" "%STAGE%\VxCardBinder.iss" || exit /b 1
echo Instalador em %SCRIPT_DIR%Output
endlocal
