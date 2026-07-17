@echo off
setlocal

set SCRIPT_DIR=%~dp0
set SCRIPT_DIR=%SCRIPT_DIR:~0,-1%
set BUILD_FOLDER=%SCRIPT_DIR%\build
set BUILD_REBUILD=false
set BUILD_FLASH=false

for %%i in (%*) do (
    if /I "%%i"=="rebuild" set BUILD_REBUILD=true
    if /I "%%i"=="flash" set BUILD_FLASH=true
)

if "%BUILD_REBUILD%"=="true" if exist "%BUILD_FOLDER%" rd /s /q "%BUILD_FOLDER%"
if not exist "%BUILD_FOLDER%" mkdir "%BUILD_FOLDER%"

pushd "%BUILD_FOLDER%"
cmake .. -G "Ninja" -DCMAKE_BUILD_TYPE=Release
if errorlevel 1 goto :fail
cmake --build .
if errorlevel 1 goto :fail

if "%BUILD_FLASH%"=="true" (
    JLink -CommanderScript "..\program.jlink"
    if errorlevel 1 goto :fail
)

popd
endlocal
exit /b 0

:fail
popd
endlocal
exit /b 1
