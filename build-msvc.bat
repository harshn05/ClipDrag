@echo off
setlocal

where cl >nul 2>nul
if errorlevel 1 (
  echo ERROR: cl.exe not found.
  echo Open an MSVC Developer Command Prompt or load your portable MSVC environment first.
  exit /b 1
)

where powershell >nul 2>nul
if errorlevel 1 (
  where pwsh >nul 2>nul
  if errorlevel 1 (
    echo ERROR: PowerShell not found. PowerShell is required to decode the application icon resource.
    exit /b 1
  )
  set "POWERSHELL=pwsh"
) else (
  set "POWERSHELL=powershell"
)

set "SCRIPT_DIR=%~dp0"
set "ICON_BASE64=%SCRIPT_DIR%assets\ClipDrag.ico.base64"
set "BUILD_DIR=%SCRIPT_DIR%build-msvc"
set "ICON_FILE=%BUILD_DIR%\ClipDrag.ico"
set "RESOURCE_FILE=%BUILD_DIR%\ClipDrag.rc"
set "RESOURCE_OBJ=%BUILD_DIR%\ClipDrag.res"

if not exist "%ICON_BASE64%" (
  echo ERROR: Icon source not found: "%ICON_BASE64%"
  exit /b 1
)

if not exist "%BUILD_DIR%" mkdir "%BUILD_DIR%"
if errorlevel 1 (
  echo ERROR: Could not create build directory.
  exit /b 1
)

"%POWERSHELL%" -NoProfile -NonInteractive -ExecutionPolicy Bypass -Command "$bytes = [Convert]::FromBase64String((Get-Content -Raw -LiteralPath '%ICON_BASE64%')); [IO.File]::WriteAllBytes('%ICON_FILE%', $bytes)"
if errorlevel 1 (
  echo ERROR: Could not generate ClipDrag.ico.
  exit /b 1
)

> "%RESOURCE_FILE%" echo #define IDI_APP_ICON 101
>> "%RESOURCE_FILE%" echo IDI_APP_ICON ICON "%ICON_FILE%"
if errorlevel 1 (
  echo ERROR: Could not generate ClipDrag.rc.
  exit /b 1
)

rc /nologo /fo "%RESOURCE_OBJ%" "%RESOURCE_FILE%"
if errorlevel 1 (
  echo ERROR: Resource compilation failed.
  exit /b 1
)

cl /nologo /std:c++17 /EHsc /W4 /O2 /DNDEBUG /DUNICODE /D_UNICODE ClipDrag.cpp "%RESOURCE_OBJ%" /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib shell32.lib msimg32.lib
if errorlevel 1 exit /b 1

echo Build successful: ClipDrag.exe
