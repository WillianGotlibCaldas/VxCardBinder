@echo off
rem Gera o instalador do VxCardBinder para Windows (Inno Setup).
rem Uso: ci\win\create_installer.cmd [numero_do_build]
rem  1. Compila o preset "release" (CMake + Ninja, MSVC)
rem  2. Copia o VxCardBinder.exe e roda o windeployqt (DLLs e plugins do Qt)
rem  3. Junta LICENSE, README e o Visual C++ Redistributable
rem  4. Chama o ISCC com VxCardBinder.iss; o instalador sai em ci\win\Output
rem Rode num "x64 Native Tools Command Prompt" ou deixe o script achar o vcvars64.

setlocal enableextensions

set "BUILD_NUMBER=%~1"
if "%BUILD_NUMBER%"=="" set "BUILD_NUMBER=0"

set "SCRIPT_DIR=%~dp0"
for %%i in ("%SCRIPT_DIR%..\..") do set "SRC_DIR=%%~fi"
set "QT_DIR=C:\Qt\6.12.0\msvc2022_64"
set "CMAKE=C:\Qt\Tools\CMake_64\bin\cmake.exe"
set "BIN_DIR=%SRC_DIR%\build\release\bin"
set "STAGE=%SCRIPT_DIR%installer_contents"

rem --- Ambiente do MSVC ---
if not defined VCToolsRedistDir (
    for /f "usebackq delims=" %%v in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath`) do set "VS_DIR=%%v"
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
"%CMAKE%" --preset release || (popd & exit /b 1)
"%CMAKE%" --build --preset release --target VxCardBinder || (popd & exit /b 1)
popd

rem --- Pasta do instalador ---
if exist "%STAGE%" rmdir /s /q "%STAGE%"
mkdir "%STAGE%\app" || exit /b 1
copy /y "%SCRIPT_DIR%VxCardBinder.iss" "%STAGE%\" >nul || exit /b 1
copy /y "%SRC_DIR%\src\app\VxCardBinder.ico" "%STAGE%\" >nul || exit /b 1
copy /y "%SRC_DIR%\LICENSE" "%STAGE%\LICENSE.txt" >nul || exit /b 1

copy /y "%BIN_DIR%\VxCardBinder.exe" "%STAGE%\app\" >nul || exit /b 1
"%QT_DIR%\bin\windeployqt.exe" --release --no-compiler-runtime --no-system-d3d-compiler --no-opengl-sw "%STAGE%\app\VxCardBinder.exe" || exit /b 1
copy /y "%SRC_DIR%\README.md" "%STAGE%\app\" >nul
copy /y "%SRC_DIR%\LICENSE" "%STAGE%\app\LICENSE.txt" >nul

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
